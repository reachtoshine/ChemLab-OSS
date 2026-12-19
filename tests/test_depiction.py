import copy
import math

import pytest
from rdkit import Chem
from rdkit.Chem import rdDepictor

from engines.chemistry.depiction import cleanup_2d


def snapshot(smiles, positions=None, selected=None):
    parser = Chem.SmilesParserParams()
    parser.removeHs = False
    mol = Chem.MolFromSmiles(smiles, parser)
    rdDepictor.Compute2DCoords(mol)
    for i, (x, y, _) in enumerate(mol.GetConformer().GetPositions()):
        x, y = positions[i] if positions else (x * 35 + 120, y * 47 + 200)
        mol.GetConformer().SetAtomPosition(i, (x, y, 0))
    block = Chem.MolToMolBlock(mol)
    original = Chem.MolFromMolBlock(block, removeHs=False)
    atoms = []
    for i, a in enumerate(original.GetAtoms()):
        p = original.GetConformer().GetAtomPosition(i)
        x, y = positions[i] if positions else (p.x, p.y)
        atoms.append({"id": 3*i+2, "element": a.GetSymbol(), "charge": a.GetFormalCharge(),
                      "isotope": a.GetIsotope(), "atomMap": a.GetAtomMapNum(), "x": x, "y": y})
    bonds = []
    lines = block.splitlines()
    for i in range(original.GetNumBonds()):
        row = lines[4+len(atoms)+i]
        bonds.append({"id": 5*i+7, "from": atoms[int(row[:3])-1]["id"],
                      "to": atoms[int(row[3:6])-1]["id"], "order": int(row[6:9]), "stereo": int(row[9:12])})
    return {"graph": {"atoms": atoms, "bonds": bonds}, "molblock": block, "selected_only": selected is not None,
            "selected_atom_ids": [atoms[i]["id"] for i in selected or []]}


def apply(request, result):
    """Reproduce editor V2000 serialization without using the worker's writer."""
    updated = copy.deepcopy(request)
    graph = updated["graph"]
    rows = updated["molblock"].splitlines()
    for i, atom in enumerate(graph["atoms"]):
        coords = result["atoms"][i]
        assert coords["id"] == atom["id"]
        atom.update(coords)
        rows[4+i] = "%10.4f%10.4f" % (atom["x"], atom["y"]) + rows[4+i][20:]
    for i, bond in enumerate(graph["bonds"]):
        wedge = result["bonds"][i]
        assert wedge["id"] == bond["id"]
        bond.update(wedge)
        k = 4+len(graph["atoms"])+i
        rows[k] = rows[k][:9] + "%3d" % bond["stereo"] + rows[k][12:]
    updated["molblock"] = "\n".join(rows) + "\n"
    return updated


def metrics(request):
    graph = request["graph"]
    coords = {a["id"]: complex(a["x"], a["y"]) for a in graph["atoms"]}
    return [abs(coords[b["from"]] - coords[b["to"]]) for b in graph["bonds"]]


@pytest.mark.parametrize("smiles", ["CCO", "CC(C)CC", "c1ccccc1", "c1ccc2ccccc2c1", "[NH3+:42]CC(=O)[O-]",
                                    "[H][13C@:8](F)(Cl)Br", "F/C=C/Cl", "F/C=C\\Cl", "CCO.[Na+].[Cl-]"])
def test_whole_structure_geometry_and_chemistry(smiles):
    req = snapshot(smiles)
    out = cleanup_2d(req)
    cleaned = apply(req, out)
    assert max(abs(length-70) for length in metrics(cleaned)) < 0.002
    assert max(abs(length-70) for length in metrics(req)) > 1
    source, after = [Chem.MolFromMolBlock(r["molblock"], removeHs=False) for r in (req, cleaned)]
    assert Chem.MolToSmiles(source) == Chem.MolToSmiles(after)
    assert Chem.GetMolFrags(source) == Chem.GetMolFrags(after)
    assert [(a.GetSymbol(), a.GetAtomMapNum(), a.GetIsotope(), a.GetChiralTag()) for a in source.GetAtoms()] == [
        (a.GetSymbol(), a.GetAtomMapNum(), a.GetIsotope(), a.GetChiralTag()) for a in after.GetAtoms()]
    assert cleanup_2d(cleaned) == out


def test_badly_drawn_ethanol_gets_regular_angle_and_lengths():
    req = snapshot("CCO", [(10, 40), (25, 40), (175, 40)])
    cleaned = apply(req, cleanup_2d(req))
    a, b, c = [complex(p["x"], p["y"]) for p in cleaned["graph"]["atoms"]]
    angle = math.degrees(math.acos(((a-b)/(c-b)).real * abs(c-b)/abs(a-b)))
    assert angle == pytest.approx(120, abs=0.01)
    assert metrics(cleaned) == pytest.approx([70, 70], abs=0.001)


def test_regenerates_the_wedge_when_the_layout_changes_handedness():
    req = snapshot("F[C@](Cl)(Br)I")
    for a in req["graph"]["atoms"]:
        a["x"] = -a["x"]
    req = apply(req, req["graph"])
    fixed = apply(req, cleanup_2d(req))
    assert [b["stereo"] for b in req["graph"]["bonds"]] != [b["stereo"] for b in fixed["graph"]["bonds"]]
    assert Chem.MolToSmiles(Chem.MolFromMolBlock(req["molblock"])) == Chem.MolToSmiles(Chem.MolFromMolBlock(fixed["molblock"]))


def test_terminal_selection_pins_framework_and_other_fragment_at_full_precision():
    req = snapshot("CCCC.[Na+]", [(22.1234567, 80), (92.1234567, 80), (105, 83), (118, 85), (500.01234567, 200)], [2, 3])
    cleaned = apply(req, cleanup_2d(req))
    assert [cleaned["graph"]["atoms"][i] for i in (0, 1, 4)] == [req["graph"]["atoms"][i] for i in (0, 1, 4)]
    assert metrics(cleaned)[1:] == pytest.approx([70, 70], abs=0.001)
    assert cleanup_2d(cleaned)["atoms"] == cleanup_2d(req)["atoms"]


def test_cannot_bridge_impossibly_separated_pins():
    req = snapshot("CCC", [(0, 0), (5, 2), (600, 0)], [1])
    with pytest.raises(ValueError, match="고정"):
        cleanup_2d(req)


def test_refuses_undefined_wedge_and_coincident_single_anchor():
    req = snapshot("CCO")
    req["graph"]["bonds"][0]["stereo"] = 1
    with pytest.raises(ValueError, match="입체"):
        cleanup_2d(apply(req, req["graph"]))
    with pytest.raises(ValueError, match="방향"):
        cleanup_2d(snapshot("CCC", [(0, 0), (0, 0), (0, 20)], [1, 2]))


def test_refuses_invalid_valence_or_mismatching_identity_without_mutation():
    req = snapshot("C(F)(F)(F)F")
    atom = req["graph"]["atoms"][0]
    atom["element"] = "N"
    req["molblock"] = req["molblock"].replace(" C  ", " N  ", 1)
    before = copy.deepcopy(req)
    with pytest.raises(ValueError, match="검증"):
        cleanup_2d(req)
    assert req == before
    req = snapshot("CCO")
    req["graph"]["atoms"][1]["atomMap"] = 25
    with pytest.raises(ValueError, match="일치"):
        cleanup_2d(req)
