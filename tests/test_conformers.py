"""Geometry contracts, independent scientific checks, and failure recovery."""

import importlib.util
import io
import math
from pathlib import Path

import pytest
from rdkit import Chem
from rdkit.Chem import AllChem, rdMolTransforms


SPEC = importlib.util.spec_from_file_location(
    "chemistry_worker", Path(__file__).parents[1] / "engines/chemistry/worker.py"
)
worker_module = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(worker_module)


def analyze(smiles, **kwargs):
    return worker_module.analyze_request(
        {"id": "geometry", "smiles": smiles, "include_conformer": True, **kwargs}
    )


def distance(a, b):
    return math.sqrt(sum((a[axis] - b[axis]) ** 2 for axis in ("x", "y", "z")))


@pytest.mark.parametrize(
    "smiles,formula,count,charge",
    [("O", "H2O", 3, 0), ("C", "CH4", 5, 0), ("CCO", "C2H6O", 9, 0),
     ("c1ccccc1", "C6H6", 12, 0), ("c1ccncc1", "C5H5N", 11, 0),
     ("C1CCCCC1", "C6H12", 18, 0), ("CCCC", "C4H10", 14, 0),
     ("c1ccc2ccccc2c1", "C10H8", 18, 0), ("C[NH3+]", "CH6N+", 8, 1)],
)
def test_geometry_suite_keeps_identity_finite_radii_and_same_field_energy(smiles, formula, count, charge):
    response = analyze(smiles)
    assert response["ok"], response
    assert response["formula"] == formula
    conformer = response["conformer"]
    initial, final = conformer["initial_atoms"], conformer["atoms"]
    assert len(initial) == len(final) == count
    assert sum(atom["formal_charge"] for atom in final) == charge
    assert conformer["force_field"] == "MMFF94"
    assert conformer["energy_units"] == "kcal/mol"
    assert conformer["converged"] is True
    assert conformer["optimization"] == "converged"
    assert any("global minimum" in warning for warning in conformer["warnings"])
    assert math.isfinite(conformer["initial_energy"])
    assert conformer["final_energy"] <= conformer["initial_energy"] + 1e-6
    assert conformer["energy_delta"] == pytest.approx(
        conformer["final_energy"] - conformer["initial_energy"], abs=1e-10)
    periodic = Chem.GetPeriodicTable()
    source = Chem.MolFromSmiles(smiles)
    for atoms in (initial, final):
        for axis in ("x", "y", "z"):
            assert abs(sum(atom[axis] for atom in atoms) / count) <= 1e-6
        for index, atom in enumerate(atoms):
            assert atom["id"] == index
            assert atom["source_index"] == (index if index < source.GetNumAtoms() else None)
            assert atom["atomic_number"] == periodic.GetAtomicNumber(atom["element"])
            assert atom["covalent_radius"] == periodic.GetRcovalent(atom["atomic_number"])
            assert atom["vdw_radius"] == periodic.GetRvdw(atom["atomic_number"])
            assert all(math.isfinite(atom[axis]) for axis in ("x", "y", "z"))
    for before, after in zip(initial, final):
        assert {key: value for key, value in before.items() if key not in ("x", "y", "z")} == {
            key: value for key, value in after.items() if key not in ("x", "y", "z")}
    for bond in conformer["bonds"]:
        assert 0.8 < distance(final[bond["from"]], final[bond["to"]]) < 1.8


@pytest.mark.parametrize("as_molblock", [False, True])
def test_original_explicit_hydrogens_keep_input_indices(as_molblock):
    smiles = "[H]OC([H])([H])C"
    parser = Chem.SmilesParserParams()
    parser.removeHs = False
    mol = Chem.MolFromSmiles(smiles, parser)
    payload = {"molblock": Chem.MolToMolBlock(mol)} if as_molblock else {"smiles": smiles}
    response = worker_module.analyze_request({"id": "explicit", "include_conformer": True, **payload})
    assert response["ok"], response
    atoms = response["conformer"]["atoms"]
    assert [atom["element"] for atom in atoms[:6]] == ["H", "O", "C", "H", "H", "C"]
    assert [atom["source_index"] for atom in atoms] == [0, 1, 2, 3, 4, 5, None, None, None]
    input_pairs = {(bond.GetBeginAtomIdx(), bond.GetEndAtomIdx()) for bond in mol.GetBonds()}
    output_pairs = {(bond["from"], bond["to"]) for bond in response["conformer"]["bonds"]}
    assert input_pairs <= output_pairs


def test_geometry_is_repeatable_and_does_not_replace_import_coordinates():
    first = analyze("CCO", include_molblock=True)
    second = analyze("CCO", include_molblock=True)
    assert first == second
    imported = Chem.MolFromMolBlock(first["molblock"], removeHs=False)
    assert imported.GetNumAtoms() == 3
    assert not imported.GetConformer().Is3D()
    assert first["conformer"]["initial_atoms"] != first["conformer"]["atoms"]


def test_200_atom_flexible_chain_recovers_from_initial_embedding_failure():
    # C66H134 reaches the limit exactly. RDKit 2026.09.1 fails to embed it
    # from the default distance matrix but succeeds from seeded random positions.
    response = analyze("C" * 66)
    assert response["ok"], response
    data = response["conformer"]
    assert len(data["atoms"]) == 200
    assert data["embedding_start"] == "random_coordinates"
    assert [a["source_index"] for a in data["atoms"][:66]] == list(range(66))


@pytest.mark.parametrize("smiles", ["CCO", "C[NH3+]", "c1ccccc1", "F[C@](Cl)(Br)I"])
def test_exports_round_trip_displayed_coordinates_graph_charge_and_metadata(smiles):
    conformer = analyze(smiles)["conformer"]
    for prefix, geometry in (("initial_", "initial"), ("", "final")):
        atoms = conformer[prefix + "atoms"]
        sdf = conformer[prefix + "sdf"]
        mol = next(Chem.ForwardSDMolSupplier(io.BytesIO(sdf.encode()), removeHs=False))
        assert mol is not None
        assert mol.GetNumAtoms() == len(atoms)
        assert mol.GetNumBonds() == len(conformer["bonds"])
        assert mol.GetProp("geometry") == geometry
        assert mol.GetProp("coordinate_units") == "angstrom"
        assert mol.GetProp("energy_units") == "kcal/mol"
        assert mol.GetProp("force_field") == conformer["force_field"]
        assert float(mol.GetProp("energy")) == pytest.approx(conformer[geometry + "_energy"])
        assert Chem.MolToSmiles(Chem.RemoveHs(mol)) == Chem.MolToSmiles(Chem.MolFromSmiles(smiles))
        xyz = conformer[prefix + "xyz"].splitlines()
        assert int(xyz[0]) == len(atoms)
        assert "angstrom" in xyz[1]
        assert len(xyz) == len(atoms) + 2
        for index, atom in enumerate(atoms):
            point = mol.GetConformer().GetAtomPosition(index)
            assert (point.x, point.y, point.z) == tuple(atom[axis] for axis in ("x", "y", "z"))
            assert xyz[index + 2].split()[0] == atom["element"]
            assert tuple(map(float, xyz[index + 2].split()[1:])) == (point.x, point.y, point.z)
        properties = AllChem.MMFFGetMoleculeProperties(mol, mmffVariant="MMFF94")
        field = AllChem.MMFFGetMoleculeForceField(mol, properties)
        assert field.CalcEnergy() == pytest.approx(conformer[geometry + "_energy"], abs=1e-6)


def test_no_parameters_retains_embedding_and_reports_missing_energy():
    response = analyze("[He]")
    assert response["ok"], response
    conformer = response["conformer"]
    assert conformer["atoms"] == conformer["initial_atoms"]
    assert conformer["force_field"] == "none"
    assert conformer["optimization"] == "unsupported"
    assert not conformer["converged"]
    assert conformer["warnings"]
    assert all(conformer[key] is None for key in ("initial_energy", "final_energy", "energy_delta"))


def test_uff_fallback_has_comparable_energies():
    # Borane has UFF parameters but not MMFF94 parameters.
    conformer = analyze("B")["conformer"]
    assert conformer["force_field"] == "UFF"
    assert conformer["converged"]
    assert conformer["final_energy"] < conformer["initial_energy"]


@pytest.mark.parametrize("failure", ["exception", "nonfinite", "coincident"])
def test_failed_minimization_discards_partial_coordinates(monkeypatch, failure):
    constructor = AllChem.MMFFGetMoleculeForceField
    def failing_field(molecule, properties):
        field = constructor(molecule, properties)
        class InterruptedField:
            def Initialize(self):
                field.Initialize()
            def CalcEnergy(self, *args):
                return field.CalcEnergy(*args)
            def Minimize(self, **kwargs):
                field.Minimize(**kwargs)
                if failure == "exception":
                    raise RuntimeError("Interrupted after coordinate mutation")
                point = (float("nan"), 0, 0) if failure == "nonfinite" else molecule.GetConformer().GetAtomPosition(1)
                molecule.GetConformer().SetAtomPosition(0, point)
                return 0
        return InterruptedField()
    monkeypatch.setattr(AllChem, "MMFFGetMoleculeForceField", failing_field)
    response = analyze("CCO")
    assert response["ok"], response
    conformer = response["conformer"]
    assert conformer["atoms"] == conformer["initial_atoms"]
    assert conformer["optimization"] == "failed"
    assert math.isfinite(conformer["initial_energy"])
    assert conformer["final_energy"] is None
    assert conformer["energy_delta"] is None
    assert not conformer["converged"]
    sdf = next(Chem.ForwardSDMolSupplier(io.BytesIO(conformer["sdf"].encode()), removeHs=False))
    assert not sdf.HasProp("energy")


def test_iteration_limit_retains_partial_result_without_claiming_convergence(monkeypatch):
    constructor = AllChem.MMFFGetMoleculeForceField
    def limited_field(molecule, properties):
        field = constructor(molecule, properties)
        class LimitedField:
            def Initialize(self):
                field.Initialize()
            def CalcEnergy(self, *args):
                return field.CalcEnergy(*args)
            def Minimize(self, **kwargs):
                return field.Minimize(maxIts=1)
        return LimitedField()
    monkeypatch.setattr(AllChem, "MMFFGetMoleculeForceField", limited_field)
    conformer = analyze("CCO")["conformer"]
    assert conformer["optimization"] == "iteration_limit"
    assert not conformer["converged"]
    assert conformer["final_energy"] < conformer["initial_energy"]
    assert any("without convergence" in warning for warning in conformer["warnings"])


def test_optimization_exception_retains_embedding_and_worker_recovers(monkeypatch):
    def fail(*args, **kwargs):
        raise RuntimeError("forced unavailable force field")
    with monkeypatch.context() as patch:
        patch.setattr(AllChem, "MMFFGetMoleculeForceField", fail)
        response = analyze("CCO")
    assert response["ok"], response
    conformer = response["conformer"]
    assert conformer["optimization"] == "failed"
    assert conformer["atoms"] == conformer["initial_atoms"]
    assert conformer["final_energy"] is None
    assert conformer["energy_delta"] is None
    assert conformer["warnings"]
    assert analyze("O")["conformer"]["converged"]


def test_invalid_embedding_is_rejected_and_following_request_recovers(monkeypatch):
    real_embed = AllChem.EmbedMolecule
    def degenerate(molecule, parameters):
        result = real_embed(molecule, parameters)
        for index in range(molecule.GetNumAtoms()):
            molecule.GetConformer().SetAtomPosition(index, (0, 0, 0))
        return result
    with monkeypatch.context() as patch:
        patch.setattr(AllChem, "EmbedMolecule", degenerate)
        response = analyze("CCO")
    assert response["ok"] is False
    assert response["error"]["code"] == "conformer_failed"
    assert analyze("O")["ok"]


def test_pyramidane_keeps_graph_mapping_without_claiming_experimental_stability():
    imported = worker_module.analyze_request(
        {"id": "pyramidane", "smiles": "C12C3C4C1C234", "include_molblock": True})
    mol = Chem.MolFromMolBlock(imported["molblock"], removeHs=False)
    assert [atom.GetDegree() for atom in mol.GetAtoms()] == [3, 3, 3, 3, 4]
    response = analyze("C12C3C4C1C234")
    assert response["ok"], response
    conformer = response["conformer"]
    assert [atom["source_index"] for atom in conformer["atoms"]] == [0, 1, 2, 3, 4, None, None, None, None]
    assert len(conformer["bonds"]) == 12
    assert "not experimental" in " ".join(conformer["warnings"])


def test_embedding_failure_explains_limitations_and_recovers(monkeypatch):
    with monkeypatch.context() as patch:
        patch.setattr(AllChem, "EmbedMolecule", lambda molecule, parameters: -1)
        response = analyze("C12C3C4C1C234")
    assert response["error"]["code"] == "conformer_failed"
    assert "strained" in response["error"]["message"]
    assert analyze("CCO")["ok"]


@pytest.mark.parametrize("smiles", ["O", "C"])
def test_small_molecule_angles_and_lengths_are_physically_plausible(smiles):
    # Broad geometry checks for these force-field models, not experimental validation.
    atoms = analyze(smiles)["conformer"]["atoms"]
    for hydrogen in atoms[1:]:
        assert distance(atoms[0], hydrogen) == pytest.approx(0.96 if smiles == "O" else 1.09, abs=0.05)
    for left in range(1, len(atoms)):
        for right in range(left + 1, len(atoms)):
            a, b, c = distance(atoms[0], atoms[left]), distance(atoms[0], atoms[right]), distance(atoms[left], atoms[right])
            angle = math.degrees(math.acos((a*a + b*b - c*c) / (2*a*b)))
            assert angle == pytest.approx(104.5 if smiles == "O" else 109.47, abs=5)


@pytest.mark.parametrize("smiles,count", [("c1ccccc1", 6), ("c1ccncc1", 6), ("c1ccc2ccccc2c1", 10)])
def test_aromatic_rings_remain_planar_with_plausible_bond_lengths(smiles, count):
    conformer = analyze(smiles)["conformer"]
    mol = next(Chem.ForwardSDMolSupplier(io.BytesIO(conformer["sdf"].encode()), removeHs=False))
    position = mol.GetConformer()
    origin = position.GetAtomPosition(0)
    normal = (position.GetAtomPosition(1) - origin).CrossProduct(position.GetAtomPosition(2) - origin)
    normal.Normalize()
    for index in range(count):
        assert abs((position.GetAtomPosition(index) - origin).DotProduct(normal)) < 0.03
    for bond in conformer["bonds"]:
        if bond["from"] < count and bond["to"] < count:
            assert 1.30 < distance(conformer["atoms"][bond["from"]], conformer["atoms"][bond["to"]]) < 1.46


@pytest.mark.parametrize("smiles", ["C1CCCCC1", "CCCC"])
def test_saturated_carbon_geometry_is_nonplanar_or_staggered(smiles):
    conformer = analyze(smiles)["conformer"]
    mol = next(Chem.ForwardSDMolSupplier(io.BytesIO(conformer["sdf"].encode()), removeHs=False))
    torsion = abs(rdMolTransforms.GetDihedralDeg(mol.GetConformer(), 0, 1, 2, 3))
    if smiles == "C1CCCCC1":
        # A single seeded embedding can converge to a local non-chair minimum.
        assert 15 < torsion < 90
    else:
        assert min(abs(torsion - reference) for reference in (60, 180)) < 20
