"""Multi-seed provenance, partial sampling, and persistent worker framing."""

import json
from pathlib import Path
import subprocess
import sys

import pytest
from rdkit import rdBase

from engines.chemistry import worker


def sample(smiles="CCCC", **options):
    return worker.analyze_request({"id": "sample", "smiles": smiles, "sampling": options})


def test_project_provenance_records_embedding_runtime_and_effective_settings():
    from rdkit.Chem import AllChem

    settings = {"seed_count": 2, "candidates_per_seed": 1, "base_seed": 91}
    response = worker.analyze_request({"id": "project", "smiles": "CCCC", "sampling": settings,
                                       "include_provenance": True})
    assert response["ok"] and response["rdkit_version"] == rdBase.rdkitVersion
    p = response["provenance"]
    params = AllChem.ETKDGv3()
    params.maxIterations = 200
    assert p["embedding_parameters"] == json.loads(AllChem.EmbedParametersToJSON(params))
    assert p["python_version"] and p["platform"]
    assert p["optimization_parameters"]["maxIts"] == 200
    assert p["optimization_preference"] == ["MMFF94", "UFF"]
    assert response["ensemble"]["sampling"]["seeds"] == [91, 131]
    assert "provenance" not in sample(seed_count=1, candidates_per_seed=1)


def test_batches_are_reproducible_and_preserve_prefixes_when_resized():
    options = dict(seed_count=2, candidates_per_seed=3, base_seed=2147483647,
                   prune_rms=0, temperature=298.15)
    result = sample(**options)
    assert result == sample(**options)
    ensemble = result["ensemble"]
    data = ensemble["sampling"]
    assert data["rdkit_version"] == rdBase.rdkitVersion
    assert data["source"] == {"input_smiles": "CCCC", "canonical_smiles": "CCCC"}
    assert data["method"] == "ETKDGv3"
    assert data["seeds"] == [2147483647, 39]
    assert [c["seed"] for c in data["candidates"]] == [2147483647, 0, 1, 39, 40, 41]
    assert [c["member_id"] for c in data["candidates"]] == list(range(6))
    assert [m["geometry"]["seed"] for m in ensemble["members"]] == [c["seed"] for c in data["candidates"]]
    assert data["counts"]["optimized"] == data["counts"]["embedded"] == 6
    assert data["history"][-1]["cumulative_attempted"] == 6
    assert data["history"][-1]["cumulative_clusters"] == len(data["clusters"])
    assert data["history"][-1]["cumulative_best_energy"] == min(m["energy"] for m in ensemble["members"])
    assert "rdkit_version" in data["csv"] and "2147483647" in data["csv"]
    smaller = sample(**{**options, "candidates_per_seed": 2})["ensemble"]
    assert [m["geometry"]["atoms"] for m in smaller["members"]] == [
        ensemble["members"][i]["geometry"]["atoms"] for i in (0, 1, 3, 4)]


def test_pruning_is_global_and_includes_diagnostics_for_pruned_attempts():
    data = sample("O", seed_count=3, candidates_per_seed=2)["ensemble"]["sampling"]
    assert data["counts"]["retained"] == 1
    assert data["counts"]["pruned"] == 5
    assert data["counts"]["optimized"] == 6
    assert all(c["energy"] is not None for c in data["candidates"])
    assert [row["new_clusters"] for row in data["history"]] == [1, 0, 0]
    assert all(row["cumulative_clusters"] == 1 for row in data["history"])
    assert data["history"][-1]["cumulative_best_energy"] == min(c["energy"] for c in data["candidates"])
    assert data["counts"]["warning_count"] == len(data["warnings"])
    assert data["counts"]["candidate_warning_count"] == sum(len(c["warnings"]) for c in data["candidates"])


def test_partial_failures_keep_attempt_ids_and_preserve_unsupported_results(monkeypatch):
    embed = worker.embed_geometry
    def fail_second(mol, seed, deadline):
        if seed == 43:
            raise ValueError("synthetic failure")
        return embed(mol, seed, deadline)
    monkeypatch.setattr(worker, "embed_geometry", fail_second)
    data = sample("[He]", seed_count=2, candidates_per_seed=2, prune_rms=0)["ensemble"]["sampling"]
    assert data["counts"]["unsupported"] == data["counts"]["embedded"] == 3
    assert data["counts"]["optimized"] == 0
    assert data["counts"]["failed"] == 1
    assert [c["member_id"] for c in data["candidates"]] == [0, None, 1, 2]
    assert data["candidates"][1]["error"] == "synthetic failure"
    assert data["history"][-1]["cumulative_best_energy"] is None
    assert data["unscored_member_ids"] == [0, 1, 2]


def test_all_failed_attempts_have_diagnostics(monkeypatch):
    def fail(*args):
        raise ValueError("embedding failure")
    monkeypatch.setattr(worker, "embed_geometry", fail)
    error = sample(seed_count=1, candidates_per_seed=2)["error"]
    assert error["code"] == "conformer_failed"
    assert [c["error"] for c in error["candidates"]] == ["embedding failure"] * 2


def test_deadline_keeps_partial_batch_history(monkeypatch):
    now = [0.]
    embed = worker.embed_geometry
    def advance(mol, seed, deadline):
        start = embed(mol, seed, deadline)
        now[0] += 23
        return start
    monkeypatch.setattr(worker, "monotonic", lambda: now[0])
    monkeypatch.setattr(worker, "embed_geometry", advance)
    data = sample(seed_count=3, candidates_per_seed=2, prune_rms=0)["ensemble"]["sampling"]
    assert len(data["history"]) == 1
    assert data["counts"]["unattempted"] == 4
    assert data["counts"]["failed"] == data["counts"]["retained"] == 1
    assert data["candidates"][-1]["error"] == "Sampling deadline reached."


@pytest.mark.parametrize("options", [None, [], {"seed_count": True}, {"seed_count": 41},
    {"candidates_per_seed": 0}, {"seed_count": 6, "candidates_per_seed": 7},
    {"base_seed": -1}, {"base_seed": 2**31}, {"prune_rms": -1}, {"cluster_rms": 5.1},
    {"cluster_rms": float("nan")}, {"temperature": 0}, {"temperature": float("inf")},
    {"temperature": False}, {"optimize": 1}, {"extra": 1}])
def test_invalid_settings(options):
    result = worker.analyze_request({"id": "bad", "smiles": "O", "sampling": options})
    assert result["error"]["code"] == "invalid_input"


def test_sampling_preserves_explicit_h_and_rejects_ambiguous_modes():
    result = sample("[H]OC", seed_count=1, candidates_per_seed=1, optimize=False)
    ensemble = result["ensemble"]
    assert ensemble["sampling"]["counts"]["not_requested"] == 1
    assert [a["element"] for a in ensemble["members"][0]["geometry"]["atoms"][:3]] == ["H", "O", "C"]
    for extra in ({"ensemble": {}}, {"include_conformer": True}):
        result = worker.analyze_request({"id": "bad", "smiles": "O", "sampling": {}, **extra})
        assert result["error"]["code"] == "invalid_input"


def test_cli_progress_frames_only_for_sampling_and_recovers():
    requests = [{"id": "s", "smiles": "O", "sampling": {"seed_count": 1, "candidates_per_seed": 2}},
                {"id": "bad", "smiles": "C1", "sampling": {}},
                {"id": "legacy", "smiles": "CCO", "ensemble": {"count": 1}}]
    proc = subprocess.run([sys.executable, str(Path(worker.__file__).resolve())],
                          input="".join(json.dumps(req) + "\n" for req in requests),
                          capture_output=True, encoding="utf-8", check=True, timeout=30)
    events = [json.loads(line) for line in proc.stdout.splitlines()]
    assert events[:2] == [{"id": "s", "event": "sampling_progress", "attempted": i, "total": 2}
                          for i in (1, 2)]
    assert [(r["id"], r["ok"]) for r in events[2:]] == [("s", True), ("bad", False), ("legacy", True)]
