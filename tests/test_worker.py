import json
import os
import subprocess
import sys
from pathlib import Path

import pytest
from rdkit import Chem
from rdkit.Chem import rdMolDescriptors


WORKER = Path(__file__).parents[1] / "engines" / "chemistry" / "worker.py"


@pytest.fixture()
def worker():
    process = subprocess.Popen(
        [sys.executable, "-u", str(WORKER)],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        encoding="utf-8",
        bufsize=1,
    )
    try:
        yield process
    finally:
        if process.stdin and not process.stdin.closed:
            process.stdin.close()
        process.wait(timeout=5)


def request(worker, payload):
    assert worker.stdin and worker.stdout
    worker.stdin.write(json.dumps(payload) + "\n")
    worker.stdin.flush()
    line = worker.stdout.readline()
    assert line, "worker exited without a response"
    return json.loads(line)


def test_ethanol_returns_rdkit_derived_properties(worker):
    response = request(worker, {"id": "ethanol", "smiles": "CCO"})

    assert response == {
        "id": "ethanol",
        "ok": True,
        "input_smiles": "CCO",
        "canonical_smiles": "CCO",
        "formula": "C2H6O",
        "molecular_weight_g_mol": pytest.approx(46.069, abs=0.01),
    }


def test_benzene_returns_rdkit_derived_properties(worker):
    response = request(worker, {"id": "benzene", "smiles": "c1ccccc1"})

    assert response["id"] == "benzene"
    assert response["ok"] is True
    assert response["input_smiles"] == "c1ccccc1"
    assert response["canonical_smiles"] == "c1ccccc1"
    assert response["formula"] == "C6H6"
    assert response["molecular_weight_g_mol"] == pytest.approx(78.114, abs=0.01)


def test_pyridine_import_preserves_heteroatom_ring(worker):
    response = request(worker, {"id": "pyridine", "smiles": "c1ccncc1", "include_molblock": True})
    assert response["ok"] is True
    assert response["formula"] == "C5H5N"
    mol = Chem.MolFromMolBlock(response["molblock"])
    assert mol is not None
    assert mol.GetNumAtoms() == 6
    assert mol.GetNumBonds() == 6
    assert sum(atom.GetSymbol() == "N" for atom in mol.GetAtoms()) == 1


def test_pyramidane_is_a_graph_regression(worker):
    response = request(worker, {"id": "pyramidane", "smiles": "C12C3C4C1C234", "include_molblock": True})
    assert response["ok"] is True
    assert response["formula"] == "C5H4"
    mol = Chem.MolFromMolBlock(response["molblock"])
    assert mol is not None
    assert mol.GetNumAtoms() == 5
    assert mol.GetNumBonds() == 8
    assert sorted(atom.GetDegree() for atom in mol.GetAtoms()) == [3, 3, 3, 3, 4]


def test_naphthalene_import_keeps_fused_aromatic_graph(worker):
    response = request(worker, {"id": "naphthalene", "smiles": "c1ccc2ccccc2c1", "include_molblock": True})
    assert response["ok"] is True
    assert response["formula"] == "C10H8"
    mol = Chem.MolFromMolBlock(response["molblock"])
    assert mol is not None
    assert mol.GetNumAtoms() == 10
    assert mol.GetNumBonds() == 11
    assert len(Chem.GetSymmSSSR(mol)) == 2


def test_explicit_hydrogens_survive_smiles_import(worker):
    response = request(worker, {"id": "explicit-h", "smiles": "[H]O[H]", "include_molblock": True})
    assert response["ok"] is True
    assert response["formula"] == "H2O"
    mol = Chem.MolFromMolBlock(response["molblock"], removeHs=False)
    assert mol is not None
    assert mol.GetNumAtoms() == 3
    assert sum(atom.GetSymbol() == "H" for atom in mol.GetAtoms()) == 2


def test_disconnected_fragments_survive_smiles_import(worker):
    response = request(worker, {"id": "fragments", "smiles": "C.O", "include_molblock": True})
    assert response["ok"] is True
    mol = Chem.MolFromMolBlock(response["molblock"])
    assert mol is not None
    assert len(Chem.GetMolFrags(mol)) == 2


def test_invalid_valence_is_rejected(worker):
    response = request(worker, {"id": "valence", "smiles": "C(C)(C)(C)(C)C"})
    assert response["ok"] is False
    assert response["error"]["code"] == "invalid_smiles"


@pytest.mark.parametrize(
    ("payload", "error_code"),
    [
        ({"id": "bad-smiles", "smiles": "C1CC"}, "invalid_smiles"),
        ({"id": "missing-smiles"}, "missing_field"),
        ({"id": "blank", "smiles": "  "}, "invalid_input"),
    ],
)
def test_invalid_requests_return_structured_errors(worker, payload, error_code):
    response = request(worker, payload)

    assert response["id"] == payload["id"]
    assert response["ok"] is False
    assert response["error"]["code"] == error_code
    assert response["error"]["message"]


def test_malformed_request_does_not_crash_worker(worker):
    assert worker.stdin and worker.stdout
    worker.stdin.write("{not json}\n")
    worker.stdin.flush()
    malformed_response = json.loads(worker.stdout.readline())

    valid_response = request(worker, {"id": "after-malformed", "smiles": "O"})

    assert malformed_response["id"] is None
    assert malformed_response["ok"] is False
    assert malformed_response["error"]["code"] == "invalid_json"
    assert valid_response["id"] == "after-malformed"
    assert valid_response["ok"] is True
    assert valid_response["formula"] == "H2O"


def test_worker_handles_sequential_requests(worker):
    first = request(worker, {"id": "first", "smiles": "CCO"})
    second = request(worker, {"id": "second", "smiles": "O"})
    third = request(worker, {"id": "third", "smiles": "N"})

    assert [first["id"], second["id"], third["id"]] == ["first", "second", "third"]
    assert [first["formula"], second["formula"], third["formula"]] == ["C2H6O", "H2O", "H3N"]


ETHANOL_MOLBLOCK = """\
ethanol
     RDKit          2D

  3  2  0  0  0  0  0  0  0  0999 V2000
    0.0000    0.0000    0.0000 C   0  0  0  0  0  0  0  0  0  0  0  0
    1.5000    0.0000    0.0000 C   0  0  0  0  0  0  0  0  0  0  0  0
    3.0000    0.0000    0.0000 O   0  0  0  0  0  0  0  0  0  0  0  0
  1  2  1  0  0  0  0
  2  3  1  0  0  0  0
M  END
"""

BENZENE_MOLBLOCK = """\
benzene
     RDKit          2D

  6  6  0  0  0  0  0  0  0  0999 V2000
    0.0000    1.5000    0.0000 C   0  0  0  0  0  0  0  0  0  0  0  0
    1.2990    0.7500    0.0000 C   0  0  0  0  0  0  0  0  0  0  0  0
    1.2990   -0.7500    0.0000 C   0  0  0  0  0  0  0  0  0  0  0  0
    0.0000   -1.5000    0.0000 C   0  0  0  0  0  0  0  0  0  0  0  0
   -1.2990   -0.7500    0.0000 C   0  0  0  0  0  0  0  0  0  0  0  0
   -1.2990    0.7500    0.0000 C   0  0  0  0  0  0  0  0  0  0  0  0
  1  2  2  0  0  0  0
  2  3  1  0  0  0  0
  3  4  2  0  0  0  0
  4  5  1  0  0  0  0
  5  6  2  0  0  0  0
  6  1  1  0  0  0  0
M  END
"""

TRANS_2_BUTENE_MOLBLOCK = """\
trans-2-butene
     RDKit          2D

  4  3  0  0  0  0  0  0  0  0999 V2000
   -1.5000    1.0000    0.0000 C   0  0  0  0  0  0  0  0  0  0  0  0
    0.0000    0.0000    0.0000 C   0  0  0  0  0  0  0  0  0  0  0  0
    1.5000    0.0000    0.0000 C   0  0  0  0  0  0  0  0  0  0  0  0
    3.0000   -1.0000    0.0000 C   0  0  0  0  0  0  0  0  0  0  0  0
  1  2  1  0  0  0  0
  2  3  2  0  0  0  0
  3  4  1  0  0  0  0
M  END
"""

ACETATE_MOLBLOCK = """\
acetate
     RDKit          2D

  4  3  0  0  0  0  0  0  0  0999 V2000
    0.0000    0.0000    0.0000 C   0  0  0  0  0  0  0  0  0  0  0  0
    1.5000    0.0000    0.0000 C   0  0  0  0  0  0  0  0  0  0  0  0
    2.7000    0.9000    0.0000 O   0  0  0  0  0  0  0  0  0  0  0  0
    2.7000   -0.9000    0.0000 O   0  0  0  0  0  0  0  0  0  0  0  0
  2  1  1  0  0  0  0
  2  3  2  0  0  0  0
  2  4  1  0  0  0  0
M  CHG  1   4  -1
M  END
"""

WEDGE_STEREO_MOLBLOCK = """\
bromochlorofluoromethane
     RDKit          2D

  4  3  0  0  0  0  0  0  0  0999 V2000
    0.0000    0.0000    0.0000 C   0  0  0  0  0  0  0  0  0  0  0  0
    1.5000    0.0000    0.0000 F   0  0  0  0  0  0  0  0  0  0  0  0
   -0.7500    1.3000    0.0000 Cl  0  0  0  0  0  0  0  0  0  0  0  0
   -0.7500   -1.3000    0.0000 Br  0  0  0  0  0  0  0  0  0  0  0  0
  1  2  1  1  0  0  0
  1  3  1  0  0  0  0
  1  4  1  0  0  0  0
M  END
"""


def test_molblock_ethanol_returns_rdkit_derived_properties(worker):
    response = request(worker, {"id": "ethanol-molblock", "molblock": ETHANOL_MOLBLOCK})

    assert response["id"] == "ethanol-molblock"
    assert response["ok"] is True
    assert response["input_molblock"] == ETHANOL_MOLBLOCK
    assert response["canonical_smiles"] == "CCO"
    assert response["formula"] == "C2H6O"
    assert response["molecular_weight_g_mol"] == pytest.approx(46.069, abs=0.01)


def test_molblock_benzene_kekule_is_aromatized(worker):
    response = request(worker, {"id": "benzene-molblock", "molblock": BENZENE_MOLBLOCK})

    assert response["ok"] is True
    assert response["canonical_smiles"] == "c1ccccc1"
    assert response["formula"] == "C6H6"
    assert response["molecular_weight_g_mol"] == pytest.approx(78.114, abs=0.01)


@pytest.mark.parametrize(
    ("smiles", "atom_count", "aromatic_bond_count"),
    [("c1ccccc1", 6, 6), ("c1ccncc1", 6, 6), ("c1ccc2ccccc2c1", 10, 11),
     ("C1CCCCC1", 6, 0), ("C1=CC=CCC1", 6, 0), ("C12C3C4C1C234", 5, 0)],
)
def test_optional_aromaticity_matches_imported_graph(worker, smiles, atom_count, aromatic_bond_count):
    response = request(worker, {"id": "aromatic-import", "smiles": smiles,
                                "include_molblock": True, "include_aromaticity": True})
    assert response["ok"] is True
    aromaticity = response["aromaticity"]
    assert aromaticity["atom_count"] == atom_count
    assert len(aromaticity["bonds"]) == aromatic_bond_count
    mol = Chem.MolFromMolBlock(response["molblock"], removeHs=False)
    actual_pairs = {tuple(sorted(pair)) for pair in aromaticity["bonds"]}
    expected_pairs = {tuple(sorted((bond.GetBeginAtomIdx(), bond.GetEndAtomIdx())))
                      for bond in mol.GetBonds() if bond.GetIsAromatic()}
    assert actual_pairs == expected_pairs


def test_aromatic_indices_preserve_explicit_hydrogen_positions(worker):
    parser = Chem.SmilesParserParams()
    parser.removeHs = False
    mol = Chem.MolFromSmiles("[H]c1ccccc1", parser)
    block = Chem.MolToMolBlock(mol)
    response = request(worker, {"id": "aromatic-h", "molblock": block,
                                "include_aromaticity": True})
    assert response["ok"] is True
    assert response["aromaticity"]["atom_count"] == 7
    assert {i for pair in response["aromaticity"]["bonds"] for i in pair} == set(range(1, 7))
    assert response["canonical_smiles"] == "c1ccccc1"
    assert response["formula"] == "C6H6"
    assert response["molecular_weight_g_mol"] == pytest.approx(78.114, abs=0.01)


def test_aromaticity_is_optional_and_flag_is_validated(worker):
    legacy = request(worker, {"id": "legacy", "molblock": BENZENE_MOLBLOCK})
    assert "aromaticity" not in legacy
    invalid = request(worker, {"id": "bad-aromatic-flag", "smiles": "CCO", "include_aromaticity": "yes"})
    assert invalid["ok"] is False
    assert invalid["error"]["code"] == "invalid_input"


@pytest.mark.parametrize("smiles", ["CCO", "c1ccccc1", "F[C@](Cl)(Br)I"])
def test_conformer_has_finite_coordinates_and_preserves_graph(worker, smiles):
    import math
    response = request(worker, {"id": "3d", "smiles": smiles, "include_conformer": True})
    assert response["ok"], response
    conformer = response["conformer"]
    assert conformer["units"] == "angstrom"
    assert conformer["method"] == "ETKDGv3"
    molecule = Chem.AddHs(Chem.MolFromSmiles(smiles))
    assert len(conformer["atoms"]) == molecule.GetNumAtoms()
    assert len(conformer["bonds"]) == molecule.GetNumBonds()
    assert all(math.isfinite(atom[axis]) for atom in conformer["atoms"] for axis in ("x", "y", "z"))
    assert conformer["optimization"] in ("converged", "iteration_limit", "unsupported")
    assert conformer["seed"] == 42


def test_conformer_invalid_request_recovers(worker):
    invalid = request(worker, {"id": "bad-3d", "smiles": "C1CC", "include_conformer": True})
    assert not invalid["ok"]
    wrong_flag = request(worker, {"id": "bad-flag", "smiles": "CCO", "include_conformer": "yes"})
    assert not wrong_flag["ok"]
    large = request(worker, {"id": "large-3d", "smiles": "C" * 201, "include_conformer": True})
    assert not large["ok"]
    recovered = request(worker, {"id": "recovered", "smiles": "CCO"})
    assert recovered["ok"] and "conformer" not in recovered


def test_molblock_double_bond_stereo_is_perceived_from_geometry(worker):
    response = request(worker, {"id": "trans-butene", "molblock": TRANS_2_BUTENE_MOLBLOCK})

    assert response["ok"] is True
    assert response["canonical_smiles"] == "C/C=C/C"


def test_molblock_formal_charge_is_read_from_charges_block(worker):
    response = request(worker, {"id": "acetate", "molblock": ACETATE_MOLBLOCK})

    assert response["ok"] is True
    assert response["formula"] == "C2H3O2-"
    assert response["canonical_smiles"] == "CC(=O)[O-]"


def test_molblock_wedge_bond_yields_tetrahedral_stereo(worker):
    response = request(worker, {"id": "stereo", "molblock": WEDGE_STEREO_MOLBLOCK})

    assert response["ok"] is True
    assert "@" in response["canonical_smiles"]
    assert response["formula"] == "CHBrClF"


@pytest.mark.parametrize(
    ("payload", "error_code"),
    [
        ({"id": "bad-molblock", "molblock": "not a molblock"}, "invalid_molblock"),
        ({"id": "blank-molblock", "molblock": "  "}, "invalid_input"),
        ({"id": "no-input"}, "missing_field"),
        ({"id": "both", "smiles": "CCO", "molblock": ETHANOL_MOLBLOCK}, "invalid_request"),
        ({"id": "bad-flag", "smiles": "CCO", "include_molblock": "yes"}, "invalid_input"),
    ],
)
def test_invalid_molblock_requests_return_structured_errors(worker, payload, error_code):
    response = request(worker, payload)

    assert response["id"] == payload["id"]
    assert response["ok"] is False
    assert response["error"]["code"] == error_code
    assert response["error"]["message"]


def test_include_molblock_returns_rdkit_layout_for_editor_import(worker):
    response = request(worker, {"id": "import", "smiles": "CCO", "include_molblock": True})

    assert response["ok"] is True
    assert "V2000" in response["molblock"]
    reparsed = Chem.MolFromMolBlock(response["molblock"])
    assert reparsed is not None
    assert rdMolDescriptors.CalcMolFormula(reparsed) == "C2H6O"


def test_molblock_invalid_then_valid_recovers(worker):
    invalid = request(worker, {"id": "first", "molblock": "garbage"})
    valid = request(worker, {"id": "second", "molblock": ETHANOL_MOLBLOCK})

    assert invalid["ok"] is False
    assert invalid["error"]["code"] == "invalid_molblock"
    assert valid["ok"] is True
    assert valid["formula"] == "C2H6O"


def test_protocol_uses_utf8_when_host_console_encoding_differs():
    environment = os.environ.copy()
    environment["PYTHONIOENCODING"] = "cp949"
    process = subprocess.Popen(
        [sys.executable, "-u", str(WORKER)],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        env=environment,
    )
    assert process.stdin and process.stdout

    request_bytes = (json.dumps({"id": "식별자", "smiles": "O"}, ensure_ascii=False) + "\n").encode("utf-8")
    process.stdin.write(request_bytes)
    process.stdin.close()
    response = json.loads(process.stdout.read().decode("utf-8"))
    process.wait(timeout=5)

    assert response["id"] == "식별자"
    assert response["ok"] is True

def test_physics_and_chemistry_share_correlated_worker(worker):
    bad = request(worker, {"id": "invalid", "physics": {"operation": []}})
    assert bad["id"] == "invalid" and bad["error"]["code"] == "invalid_physics"
    for operation in ("nuclide", "decaySingle", "particle_catalog"):
        reply = request(worker, {"id": operation, "physics": {"operation": operation}})
        assert reply["ok"] and reply["id"] == operation
        assert reply["physics"]["operation"] == operation
    assert request(worker, {"id": "ethanol", "smiles": "CCO"})["formula"] == "C2H6O"
