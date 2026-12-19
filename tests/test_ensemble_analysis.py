"""Check numerical alignment independently of atom order and the 3D viewport."""

import numpy as np
import pytest
from rdkit import Chem

from engines.chemistry import ensemble_analysis as analysis


def positioned(smiles, positions):
    molecule = Chem.MolFromSmiles(smiles)
    conformer = Chem.Conformer(molecule.GetNumAtoms())
    assert len(positions) == molecule.GetNumAtoms()
    for index, position in enumerate(positions):
        conformer.SetAtomPosition(index, position)
    molecule.AddConformer(conformer)
    return molecule


def transform(matrix, coords):
    matrix = np.asarray(matrix)
    return coords @ matrix[:3, :3].T + matrix[:3, 3]


def test_rigid_transform_maps_target_into_reference_and_preserves_inputs():
    original = np.array([[0., 0., 0.], [1., 0., 0.], [1., 2., 0.], [1., 2., 1.]])
    rotated = original[:, [2, 0, 1]] + [3., 2., -4.]
    reference, target = [positioned("CCNO", coords) for coords in (original, rotated)]
    result = analysis.comparisons([reference, target])
    np.testing.assert_allclose(result["rmsd"], [[0, 0], [0, 0]], atol=1e-10)
    forward, reverse = result["transforms"][0][1], result["transforms"][1][0]
    np.testing.assert_allclose(transform(forward, rotated), original, atol=1e-10)
    np.testing.assert_allclose(np.matmul(reverse, forward), np.eye(4), atol=1e-10)
    np.testing.assert_array_equal(reference.GetConformer().GetPositions(), original)
    np.testing.assert_array_equal(target.GetConformer().GetPositions(), rotated)


def test_symmetry_finds_a_swapped_pair_of_equivalent_methyl_groups():
    points = np.array([[1., 0., 0.], [0., 0., 0.], [0., -1., 0.], [0., 0., 1.2]])
    ref = positioned("CC(C)F", points)
    target = positioned("CC(C)F", points[[2, 1, 0, 3]])
    result = analysis.comparisons([ref, target, ref])
    assert result["rmsd"][0][1] == pytest.approx(0, abs=1e-10)
    assert result["rmsd"][0][2] == pytest.approx(0, abs=1e-10)


def test_alignment_cannot_reflect_a_tetrahedron():
    coords = np.array([[0., 0., 0.], [1., 0., 0.], [1., 2., 0.], [1., 2., 1.]])
    ref, target = [positioned("CCNO", pts) for pts in (coords, coords * [-1, 1, 1])]
    result = analysis.comparisons([ref, target])
    assert result["rmsd"][0][1] > 0.1
    assert np.linalg.det(np.array(result["transforms"][0][1])[:3, :3]) == pytest.approx(1)


def test_heavy_atom_fit_excludes_hydrogens():
    ref = Chem.AddHs(positioned("CO", [(0, 0, 0), (1.4, 0, 0)]), addCoords=True)
    target = Chem.Mol(ref)
    target.GetConformer().SetAtomPosition(2, (8., 7., -3.))
    assert analysis.comparisons([ref, target])["rmsd"][0][1] == pytest.approx(0)


def test_zero_one_and_two_heavy_atoms():
    hydrogen = positioned("[H][H]", [(0, 0, 0), (0.74, 0, 0)])
    result = analysis.comparisons([hydrogen])
    assert result["rmsd"] == result["transforms"] == [[None]]
    assert result["warnings"]
    for smiles, points, shifted in [
        ("O", [(0, 0, 0)], [(4, -2, 3)]),
        ("CO", [(0, 0, 0), (1, 0, 0)], [(2, 0, 0), (2, 1, 0)]),
    ]:
        result = analysis.comparisons([positioned(smiles, pts) for pts in (points, shifted)])
        np.testing.assert_allclose(transform(result["transforms"][0][1], np.array(shifted)),
                                   points, atol=1e-10)


@pytest.mark.parametrize("other", ["OCC", "COC", "C=CO", "[13CH3]CO", "[CH3:1]CO"])
def test_incompatible_mapped_graph_is_rejected(other):
    pts = [(0, 0, 0), (1, 0, 0), (1, 1, 0)]
    with pytest.raises(ValueError, match="mapped graph"):
        analysis.comparisons([positioned("CCO", pts), positioned(other, pts)])


def test_changed_connectivity_with_same_atom_signatures_is_rejected():
    pts = [(0, 0, 0), (1, 0, 0), (1, 1, 0), (2, 0, 0)]
    original = positioned("CCCC", pts)
    reordered = Chem.RenumberAtoms(original, [3, 1, 2, 0])
    with pytest.raises(ValueError, match="mapped graph"):
        analysis.comparisons([original, reordered])


def test_expired_comparison_budget_returns_null_only_for_unfinished_pairs():
    mol = positioned("CO", [(0, 0, 0), (1, 0, 0)])
    result = analysis.comparisons([mol, mol], deadline=0)
    assert result["rmsd"] == [[0, None], [None, 0]]
    assert result["transforms"][0][1] is None
    assert any("time" in warning.lower() for warning in result["warnings"])


def test_invalid_coordinates_are_unavailable_and_count_is_bounded():
    good = positioned("CO", [(0, 0, 0), (1, 0, 0)])
    bad = positioned("CO", [(0, 0, 0), (0, 0, 0)])
    result = analysis.comparisons([good, bad])
    assert result["rmsd"] == [[0, None], [None, None]]
    assert result["warnings"]
    with pytest.raises(ValueError, match="40"):
        analysis.comparisons([good] * 41)


def test_ethanol_descriptor_values_and_units_are_explicit_h_invariant():
    mol = Chem.MolFromSmiles("CCO")
    rows = analysis.descriptors(mol)
    assert rows == analysis.descriptors(Chem.AddHs(mol))
    assert {key: row["value"] for key, row in rows.items()} == {
        "formula": "C2H6O", "molecular_weight": pytest.approx(46.069),
        "exact_mass": pytest.approx(46.0418648), "logp": pytest.approx(-0.0014),
        "tpsa": pytest.approx(20.23), "hbd": 1, "hba": 1,
        "rotatable_bonds": 0, "ring_count": 0, "fraction_csp3": 1.0,
    }
    assert rows["molecular_weight"]["unit"] == "g/mol"
    assert rows["exact_mass"]["unit"] == "Da"
    assert rows["tpsa"]["unit"] == "Å²"
    assert all(row["method"] and row["error"] is None for row in rows.values())


@pytest.mark.parametrize("smiles,rings,rotatable,sp3", [
    ("c1ccccc1", 1, 0, 0.), ("CCCC", 0, 1, 1.), ("CC(=O)NC", 0, 0, 2 / 3)])
def test_ring_count_strict_rotatable_bonds_and_sp3_fraction(smiles, rings, rotatable, sp3):
    rows = analysis.descriptors(Chem.MolFromSmiles(smiles))
    assert rows["ring_count"]["value"] == rings
    assert rows["rotatable_bonds"]["value"] == rotatable
    assert rows["fraction_csp3"]["value"] == pytest.approx(sp3)


def test_descriptor_failure_is_local(monkeypatch):
    def unavailable(_mol):
        raise ValueError("unavailable for this molecule")
    monkeypatch.setattr(analysis.rdMolDescriptors, "CalcNumHBA", unavailable)
    rows = analysis.descriptors(Chem.MolFromSmiles("CCO"))
    assert rows["hba"]["value"] is None and rows["hba"]["error"]
    assert rows["hbd"]["value"] == 1 and rows["formula"]["value"] == "C2H6O"


def test_pruning_and_matrix_agree_for_symmetry_and_different_bond_lengths():
    pts = np.array([[1., 0., 0.], [0., 0., 0.], [0., -1., 0.], [0., 0., 1.2]])
    ref = positioned("CC(C)F", pts)
    swapped = positioned("CC(C)F", pts[[2, 1, 0, 3]])
    elongated = positioned("CC(C)F", pts * 1.8)
    pruner = analysis.HeavyAtomPruner(ref)
    assert pruner.is_duplicate(swapped, [ref], .001)
    rmsd = analysis.comparisons([ref, elongated])["rmsd"][0][1]
    assert rmsd > .1
    assert not pruner.is_duplicate(elongated, [ref], rmsd - 1e-6)
    assert pruner.is_duplicate(elongated, [ref], rmsd + 1e-6)
    with pytest.raises(TimeoutError):
        pruner.is_duplicate(swapped, [ref], .5, deadline=0.)


def test_terminal_resonance_atoms_stay_distinct():
    pts = np.array([[-1., 0., 1.], [0., 0., 0.], [0., -1., 0.], [0., 0., 1.4]])
    result = analysis.comparisons([positioned("CC(=O)[O-]", a) for a in
                                  [pts, pts[[0, 1, 3, 2]]]])
    assert result["rmsd"][0][1] > .1


def test_capped_search_is_flagged_and_unchanged_by_reference_order():
    smiles = "CC(C)(C)C(C)(C)C(C)(C)C(C)(C)C(C)(C)C"
    mol = Chem.MolFromSmiles(smiles)
    rng = np.random.default_rng(1942)
    ref, target = [positioned(smiles, rng.normal(size=(mol.GetNumAtoms(), 3))) for _ in range(2)]
    forward, backward = [analysis.comparisons(order) for order in [[ref, target], [target, ref]]]
    assert any("upper bound" in warn for warn in forward["warnings"])
    assert forward["rmsd"][0][1] == pytest.approx(backward["rmsd"][0][1], abs=1e-10)
