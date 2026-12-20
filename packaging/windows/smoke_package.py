"""Exercise a relocated release candidate with only its packaged Qt and worker."""

import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("package", type=Path)
    parser.add_argument("gui_tests", type=Path)
    parser.add_argument("qt_test_dll", type=Path)
    parser.add_argument("evidence", type=Path)
    args = parser.parse_args()
    evidence = args.evidence.resolve()
    evidence.mkdir(parents=True, exist_ok=True)
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith(
        ("CHEMLAB_", "PYTHON", "QT_", "QML", "QSG_", "QTDIR", "VIRTUAL_ENV", "CONDA_"))}
    windows = Path(os.environ["SystemRoot"])
    env["PATH"] = os.pathsep.join(map(str, [windows / "System32", windows]))

    # The candidate itself never receives test-only binaries. Run from an
    # unrelated working directory so lookup cannot accidentally use source files.
    with tempfile.TemporaryDirectory(prefix="ChemLab-smoke-") as tmp:
        env["LOCALAPPDATA"] = str(Path(tmp) / "local-data")
        folder = Path(tmp) / "ChemLab 배포"
        shutil.copytree(args.package, folder)
        shutil.copy2(args.gui_tests, folder / "ChemistryGuiTests.exe")
        shutil.copy2(args.qt_test_dll, folder / "Qt6Test.dll")
        worker = folder / "worker" / "ChemLabWorker.exe"
        requests = [
            "malformed",
            {"id": "invalid", "smiles": "C1CC"},
            {"id": "geometry", "smiles": "CCO", "include_conformer": True},
            {"id": "unsupported", "smiles": "[He]", "include_conformer": True},
            {"id": "fragment", "smiles": "C.O", "include_conformer": True},
            {"id": "ensemble", "smiles": "CCCC", "ensemble": {}, "include_descriptors": True},
            {"id": "ensemble-invalid", "smiles": "C.O", "ensemble": {}},
            {"id": "sampling", "smiles": "CCCC", "sampling": {"seed_count": 2,
             "candidates_per_seed": 3, "temperature": 298.15}},
            {"id": "ions", "reaction": {"reactants": [{"formula": "Fe^3+", "coefficient": 1},
                {"formula": "OH-", "coefficient": 1}], "products": [{"formula": "Fe(OH)3", "coefficient": 1}], "solve": True}},
            {"id": "bad-reaction", "reaction": {"reactants": [], "products": []}},
            {"id": "rules", "reaction_rules": {"operation": "catalog"}},
            {"id": "recovery", "smiles": "c1ccccc1"},
        ]
        water = {"reactants": [{"formula": "H2", "coefficient": 2}, {"formula": "O2", "coefficient": 1}],
                 "products": [{"formula": "H2O", "coefficient": 2}]}
        requests.append({"id": "amounts", "simulation": {"operation": "amounts", "reaction": water,
                         "amounts": [{"value": 3, "unit": "mol"}, {"value": 1, "unit": "mol"}]}})
        payload = "\n".join(r if isinstance(r, str) else json.dumps(r) for r in requests) + "\n"
        run = subprocess.run([worker], input=payload.encode(), capture_output=True,
                             cwd=tmp, env=env, timeout=60, check=True)
        (evidence / "worker.jsonl").write_bytes(run.stdout)
        (evidence / "worker-stderr.txt").write_bytes(run.stderr)
        results = [json.loads(line) for line in run.stdout.splitlines()]
        progress = [row for row in results if row.get("event") == "sampling_progress"]
        if not progress or progress[-1]["attempted"] != 6 or any(
                row["id"] != "sampling" or row["total"] != 6 for row in progress):
            raise RuntimeError("Packaged sampling progress mismatch")
        results = [row for row in results if "event" not in row]
        if len(results) != len(requests):
            raise RuntimeError("Missing or extra JSON Lines worker responses")
        bad_json, invalid, geometry, unsupported, fragment, sample, sample_invalid, multi, ions, bad_reaction, catalog, recovered, amount_reply = results
        data = geometry["conformer"]
        ensemble = sample["ensemble"]
        members = ensemble["members"]
        amounts = amount_reply["simulation"]
        checks = [
            amounts["limiting_indices"] == [1] and amounts["products"][0]["theoretical_mol"] == 2,
            amounts["reactants"][0]["remaining_mol"] == 1,
            bad_json["error"]["code"] == "invalid_json", invalid["error"]["code"] == "invalid_smiles",
            geometry["id"] == "geometry" and geometry["formula"] == "C2H6O",
            len(data["atoms"]) == len(data["initial_atoms"]) == 9,
            data["force_field"] == "MMFF94" and data["energy_units"] == "kcal/mol",
            abs(data["energy_delta"] - (data["final_energy"] - data["initial_energy"])) < 1e-9,
            "V3000" in data["sdf"] and data["xyz"].splitlines()[0].strip() == "9",
            unsupported["conformer"]["optimization"] == "unsupported",
            unsupported["conformer"]["final_energy"] is None,
            fragment["error"]["code"] == "unsupported_conformer", recovered["formula"] == "C6H6",
            sample["descriptors"]["rotatable_bonds"]["value"] == 1,
            ensemble["requested"] == 20 and 1 < len(members) < 20,
            ensemble["sdf"].count("$$$$") == len(members),
            len(ensemble["comparison"]["rmsd"]) == len(members),
            min(m["relative_energy"] for m in members) == 0,
            multi["ensemble"]["sampling"]["settings"]["seed_count"] == 2,
            ions["reaction"]["coefficients"] == [1, 3, 1],
            any(rule["id"] == "ester-hydrolysis" and rule["version"] == 1
                for rule in catalog["reaction_rules"]["rules"]),
            bad_reaction["error"]["code"] == "invalid_reaction",
            bool(multi["ensemble"]["sampling"]["csv"]),
            sample_invalid["error"]["code"] == "unsupported_conformer",
        ]
        if not all(checks):
            raise RuntimeError("Packaged chemistry mismatch, see worker.jsonl")
        print(f"{len(results)} packaged worker responses verified.", flush=True)
        table = Path(__file__).resolve().parents[2] / "engines/nuclear/nubase2020.txt"
        missing = subprocess.run([worker], input=b'{"id":"missing","physics":{"operation":"nuclide","query":"C-14"}}\n',
                                 capture_output=True, cwd=tmp, env=env, check=True, timeout=30)
        if json.loads(missing.stdout).get("ok") is not False:
            raise RuntimeError("Nuclide data was available before installation.")
        subprocess.run([worker, "--install-nubase", table], cwd=tmp, env=env, check=True, timeout=30)
        env["CHEMLAB_TEST_CAPTURE"] = str(evidence / "viewport.png")
        env["CHEMLAB_ENSEMBLE_CAPTURE"] = str(evidence / "ensemble.png")
        env["CHEMLAB_SAMPLING_CAPTURE"] = str(evidence / "sampling.png")
        project = evidence / "재현 실험.chemlab"
        env["CHEMLAB_PROJECT_CAPTURE"] = str(project)
        reaction_project = evidence / "제논 반응.chemlab"
        env["CHEMLAB_REACTION_CAPTURE"] = str(reaction_project)
        rule_project = evidence / "교육 반응 후보.chemlab"
        env["CHEMLAB_RULE_CAPTURE"] = str(rule_project)
        simulator_project = evidence / "모의실험 비교.chemlab"
        env["CHEMLAB_SIM_CAPTURE"] = str(simulator_project)
        env["CHEMLAB_CHEMISTRY_CAPTURE"] = str(evidence)
        exploration_project = evidence / "물질과 반응 단계.chemlab"
        log = evidence / "packaged-gui.txt"
        subprocess.run([folder / "ChemistryGuiTests.exe", "-o", f"{log},txt"],
                       cwd=tmp, env=env, timeout=180, check=True)
        output = log.read_text(encoding="utf-8-sig")
        totals = re.search(r"Totals: (\d+) passed, 0 failed, 0 skipped, 0 blacklisted", output)
        if not totals or not all("PASS   : ChemistryGuiTest::" + case + "()" in output
                                 for case in ("navigate200AtomConformer", "ensembleBrowserAndExports",
                                              "multiSeedSamplingWorkflow", "nativeProjectRestoreAndReplay",
                                              "reactionWorkspaceRoundTrip", "mappedReactionFromSmiles", "educationalRuleWorkflow", "simulatorWorkflow",
                                              "cleanupWorkflow", "cancelledCleanupPreservesNewEdits",
                                              "chemistryExplorationAndMechanismWorkflow", "nuclearPhysicsWorkflow",
                                              "closingDirtyDocumentRequiresChoice", "cancelledEnsembleDoesNotReplaceNewDocument")):
            raise RuntimeError(f"Packaged GUI suite did not fully pass, see {log}")
        print(totals.group(0))
        if not project.is_file():
            raise RuntimeError("GUI suite did not produce a native project")
        clean = {k: v for k, v in env.items() if not k.startswith("CHEMLAB_")}
        saved = json.loads(rule_project.read_text(encoding="utf-8"))["session"]["reaction"]
        provenance = saved["provenance"]
        if provenance["rule_id"] != "ester-hydrolysis" or provenance["version"] != 1 or len(saved["products"]) != 2:
            raise RuntimeError("GUI capture lost the applied rule or coproduct")
        operations = [
            ("ester-hydrolysis", "reactants", ["CC(=O)O", "CCO"]),
            ("ethyl-acetate-formation", "products", ["CCOC(C)=O", "O"]),
        ]
        queries = [{"id": rule_id, "reaction_rules": {
            "operation": "generate", "rule_id": rule_id, "version": 1,
            "reactants": [{k: p[k] for k in ("coefficient", "molblock")} for p in saved[side]]}}
            for rule_id, side, _ in operations]
        payload = "".join(json.dumps(q) + "\n" for q in queries)
        replay = subprocess.run([worker], input=payload.encode(), cwd=tmp, env=clean,
                                capture_output=True, timeout=30, check=True)
        (evidence / "rule-worker.jsonl").write_bytes(replay.stdout)
        for line, (rule_id, _, expected) in zip(replay.stdout.splitlines(), operations, strict=True):
            response = json.loads(line)
            generated = response["reaction_rules"]
            if response["id"] != rule_id or generated["status"] != "ok":
                raise RuntimeError(f"Bundled rule failed: {rule_id}")
            candidate, = generated["candidates"]
            if not candidate["balance"]["balanced"] or sorted(p["smiles"] for p in candidate["products"]) != expected:
                raise RuntimeError(f"Incorrect bundled products for {rule_id}")
        print("Both bundled rules verified using the captured reaction structures.")
        probes = [
            {"operation": "nuclide", "query": "¹⁴₆C"},
            {"operation": "decayChain", "example": "silicon32"},
            {"operation": "particle_catalog"},
            {"operation": "nuclide_reaction", "example": "pp1"},
        ]
        frames = [dict(id=f"physics-{i}", physics=op) for i, op in enumerate(probes)]
        physical = subprocess.run([worker], cwd=tmp, env=clean, capture_output=True, check=True,
                                  input="".join(json.dumps(q) + "\n" for q in frames).encode(), timeout=30)
        (evidence / "physics-worker.jsonl").write_bytes(physical.stdout)
        replies = [json.loads(line) for line in physical.stdout.splitlines()]
        for req, reply in zip(frames, replies, strict=True):
            if not reply["ok"] or req["id"] != reply["id"]:
                raise RuntimeError("Bundled physics worker request failed")
        record, chain, particles, pp1 = [r["physics"] for r in replies]
        if (record["selected"]["n"] != 8 or chain["nodes"][-1]["id"] != "S-32"
                or "beta" not in {r["id"] for r in particles["processes"]}
                or not 0.41 < pp1["q_mev"] < 0.43):
            raise RuntimeError("Bundled physics data or numerical result mismatch")
        print("Four offline physics worker responses verified.")
        # PowerShell observes the real main window and delivers a normal WM_CLOSE.
        clean.update(CANDIDATE_EXE=str(folder / "ChemLab.exe"), SAMPLE_PROJECT=str(project))
        probe = r"""
$p = Start-Process -PassThru -FilePath $env:CANDIDATE_EXE -ArgumentList ('"'+$env:SAMPLE_PROJECT+'"')
try {
    $stem = [IO.Path]::GetFileNameWithoutExtension($env:SAMPLE_PROJECT)
    $until = [DateTime]::UtcNow.AddSeconds(30)
    do {
        Start-Sleep -Milliseconds 100
        $p.Refresh()
        if ($p.HasExited) {throw "Premature application exit"}
    } until ($p.MainWindowTitle.Contains($stem) -or [DateTime]::UtcNow -ge $until)
    if (!$p.MainWindowTitle.Contains($stem)) {throw "Project title did not appear"}
    Write-Output $p.MainWindowTitle
    if (!$p.CloseMainWindow() -or !$p.WaitForExit(10000) -or $p.ExitCode -ne 0) {throw "Shutdown failed"}
} finally {if (!$p.HasExited) {$p.Kill()}}
"""
        powershell = windows / "System32/WindowsPowerShell/v1.0/powershell.exe"
        for path in (project, reaction_project, rule_project, simulator_project, exploration_project, evidence / "핵과 입자.chemlab"):
            if not path.is_file():
                raise RuntimeError(f"Missing captured project: {path}")
            clean["SAMPLE_PROJECT"] = str(path)
            subprocess.run([powershell, "-NoProfile", "-NonInteractive", "-Command", probe],
                           cwd=tmp, env=clean, timeout=50, check=True)
        print("Real packaged ChemLab restored six Unicode projects and exited normally.")


if __name__ == "__main__":
    main()
