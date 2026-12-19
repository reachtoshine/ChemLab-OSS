"""Bounded ensemble generation, energy provenance and SDF round trips."""

import io
import json
import math
from pathlib import Path
import subprocess
import sys

import pytest
from rdkit import Chem
from rdkit.Chem import AllChem, rdMolTransforms

from engines.chemistry import worker


def analyze(smiles="CCCC", **settings):
    return worker.analyze_request({"id": "ensemble", "smiles": smiles, "ensemble": settings})


def read_sdf(sdf):
    return list(Chem.ForwardSDMolSupplier(io.BytesIO(sdf.encode()), removeHs=False))


@pytest.mark.parametrize("smiles,formula,count", [
    ("O", "H2O", 3), ("CCO", "C2H6O", 9), ("CCCC", "C4H10", 14),
    ("C1CCCCC1", "C6H12", 18), ("c1ccccc1", "C6H6", 12),
    ("c1ccncc1", "C5H5N", 11), ("c1ccc2ccccc2c1", "C10H8", 18),
    ("CCCCOCC", "C6H14O", 21), ("C[NH3+]", "CH6N+", 8)])
def test_ensemble_exports_original_geometries_and_comparable_energies(smiles, formula, count):
    result = analyze(smiles, count=4, prune_rms=0)
    assert result["ok"] and result["formula"] == formula
    data = result["ensemble"]
    members = data["members"]
    assert len(members) == data["requested"] == 4
    records = read_sdf(data["sdf"])
    assert len(records) == 4
    energies = [m["energy"] for m in members]
    assert all(math.isfinite(value) for value in energies)
    assert sorted(m["rank"] for m in members) == list(range(1, 5))
    assert [m["rank"] for m in sorted(members, key=lambda m: (m["energy"], m["id"]))] == list(range(1, 5))
    for index, (record, member) in enumerate(zip(records, members)):
        assert record.GetNumAtoms() == count
        assert Chem.MolToSmiles(Chem.RemoveHs(record)) == Chem.MolToSmiles(Chem.MolFromSmiles(smiles))
        assert member["id"] == index == int(record.GetProp("conformer_id"))
        g = member["geometry"]
        assert g["optimization"] in ("converged", "iteration_limit")
        assert record.GetProp("optimization") == g["optimization"]
        assert record.GetProp("force_field") == "MMFF94"
        assert record.GetProp("energy_units") == "kcal/mol"
        assert int(record.GetProp("rank")) == member["rank"]
        assert float(record.GetProp("energy")) == member["energy"] == g["final_energy"]
        assert member["relative_energy"] == float(record.GetProp("relative_energy"))
        assert member["relative_energy"] == pytest.approx(member["energy"] - min(energies))
        props = AllChem.MMFFGetMoleculeProperties(record)
        field = AllChem.MMFFGetMoleculeForceField(record, props)
        assert field.CalcEnergy() == pytest.approx(member["energy"], abs=1e-6)
        assert all(tuple(record.GetConformer().GetAtomPosition(i)) == tuple(a[d] for d in "xyz")
                   for i, a in enumerate(g["atoms"]))
    assert len({repr(m["geometry"]["initial_atoms"]) for m in members}) == 4


def test_deterministic_butane_retains_trans_and_gauche_and_prunes_duplicates():
    first = analyze()
    assert first == analyze()
    data = first["ensemble"]
    assert data["attempted"] == data["requested"] == 20
    assert 1 < len(data["members"]) < data["requested"]
    assert data["pruned"] == 20 - len(data["members"]) and data["failed"] == 0
    angles = [abs(rdMolTransforms.GetDihedralDeg(mol.GetConformer(), 0, 1, 2, 3))
              for mol in read_sdf(data["sdf"])]
    assert any(x > 170 for x in angles) and any(50 < x < 80 for x in angles)
    assert any("prun" in x.lower() for x in data["warnings"])


def test_unsupported_parameters_and_disabled_optimization_keep_geometry_without_ranking():
    for smiles, settings, status in [("[He]", {}, "unsupported"), ("CCO", {"optimize": False}, "not_requested")]:
        data = analyze(smiles, count=2, prune_rms=0, **settings)["ensemble"]
        for member, record in zip(data["members"], read_sdf(data["sdf"])):
            assert member["energy"] is member["relative_energy"] is member["rank"] is None
            assert member["geometry"]["optimization"] == status == record.GetProp("optimization")
            assert member["geometry"]["initial_atoms"] == member["geometry"]["atoms"]


@pytest.mark.parametrize("molblock", [False, True])
def test_explicit_hydrogen_indices_stay_identical_across_ensemble(molblock):
    smiles = "[H]OC([H])([H])C"
    params = Chem.SmilesParserParams()
    params.removeHs = False
    mol = Chem.MolFromSmiles(smiles, params)
    source = {"molblock": Chem.MolToMolBlock(mol)} if molblock else {"smiles": smiles}
    result = worker.analyze_request({"id": "mapping", **source, "ensemble": {"count": 2, "prune_rms": 0}})
    assert result["ok"], result
    for member in result["ensemble"]["members"]:
        atoms = member["geometry"]["atoms"]
        assert [a["element"] for a in atoms[:6]] == ["H", "O", "C", "H", "H", "C"]
        assert [a["source_index"] for a in atoms] == [0, 1, 2, 3, 4, 5, None, None, None]


@pytest.mark.parametrize("settings", [None, [], {"count": 0}, {"count": 41}, {"count": True},
    {"count": 3.1}, {"prune_rms": -0.1}, {"prune_rms": 5.01}, {"prune_rms": float("nan")},
    {"prune_rms": True}, {"optimize": 1}, {"counts": 1}])
def test_invalid_ensemble_settings_report_input_error(settings):
    result = worker.analyze_request({"id": "bad", "smiles": "CC", "ensemble": settings})
    assert result["error"]["code"] == "invalid_input"


@pytest.mark.parametrize("smiles,code", [("C1CC", "invalid_smiles"), ("C.O", "unsupported_conformer"),
    ("*" , "unsupported_conformer"), ("C"*67, "unsupported_conformer")])
def test_invalid_structures_return_structured_errors(smiles, code):
    assert analyze(smiles)["error"]["code"] == code


def test_partial_embedding_failure_preserves_members_and_counters(monkeypatch):
    original = AllChem.EmbedMolecule
    def fail_second(molecule, parameters):
        return -1 if parameters.randomSeed == 43 else original(molecule, parameters)
    monkeypatch.setattr(AllChem, "EmbedMolecule", fail_second)
    data = analyze("CCO", count=3, prune_rms=0)["ensemble"]
    assert (data["attempted"], data["failed"], len(data["members"])) == (3, 1, 2)
    assert any("fail" in msg.lower() for msg in data["warnings"])


def test_deadline_keeps_completed_members(monkeypatch):
    now = [0.]
    original = AllChem.EmbedMolecule
    def slow_embed(molecule, params):
        result = original(molecule, params)
        now[0] += 23.
        return result
    monkeypatch.setattr(worker, "monotonic", lambda: now[0])
    monkeypatch.setattr(AllChem, "EmbedMolecule", slow_embed)
    data = analyze("CCO", count=4, prune_rms=0)["ensemble"]
    assert 0 < len(data["members"]) < 4
    assert any("budget" in msg.lower() for msg in data["warnings"])


def test_protocol_recovers_and_serves_analysis_and_descriptors_together():
    lines = [
        {"id": "bad", "smiles": "C1CC", "ensemble": {}},
        {"id": "good", "smiles": "CCO", "ensemble": {"count": 2}, "include_descriptors": True},
        {"id": "analysis", "smiles": "O", "include_descriptors": True},
    ]
    script = Path(worker.__file__).resolve()
    run = subprocess.run([sys.executable, str(script)], cwd=script.parent.parent,
                         input="".join(json.dumps(line) + "\n" for line in lines),
                         capture_output=True, encoding="utf-8", check=True, timeout=20)
    bad, good, ordinary = map(json.loads, run.stdout.splitlines())
    assert bad["error"]["code"] == "invalid_smiles"
    assert good["ensemble"]["members"]
    assert good["descriptors"]["formula"]["value"] == "C2H6O"
    assert "ensemble" not in ordinary and ordinary["descriptors"]["formula"]["value"] == "H2O"


def test_partial_optimizer_failure_keeps_coordinates_and_ranks_only_evaluated_members(monkeypatch):
    constructor = AllChem.MMFFGetMoleculeForceField
    attempts = 0
    def sometimes_fail(mol, props):
        nonlocal attempts
        attempts += 1
        if attempts == 2:
            raise RuntimeError("unavailable force field")
        return constructor(mol, props)
    monkeypatch.setattr(AllChem, "MMFFGetMoleculeForceField", sometimes_fail)
    data = analyze("CCO", count=3, prune_rms=0)["ensemble"]
    missing = data["members"][1]
    assert missing["geometry"]["optimization"] == "failed"
    assert missing["geometry"]["initial_atoms"] == missing["geometry"]["atoms"]
    assert missing["energy"] is missing["rank"] is missing["relative_energy"] is None
    assert sorted(m["rank"] for m in data["members"] if m["rank"] is not None) == [1, 2]


def test_uff_fallback_ranks_only_uff_energies():
    data = analyze("B", count=3, prune_rms=0)["ensemble"]
    for member in data["members"]:
        assert member["geometry"]["force_field"] == "UFF"
        assert member["relative_energy"] >= 0
