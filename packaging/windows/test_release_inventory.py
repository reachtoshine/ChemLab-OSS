import hashlib
import json
from zipfile import ZipFile

import pytest

import release_inventory as inventory


def test_source_snapshot_hashes_actual_inputs_and_excludes_personal_projects(tmp_path, monkeypatch):
    monkeypatch.setattr(inventory, "ROOT", tmp_path)
    (tmp_path / "app").mkdir()
    source = tmp_path / "app/main.cpp"
    source.write_bytes(b"int main() {}\n")
    (tmp_path / "app/draft.chemlab").write_text("private")
    manifest = inventory.source_manifest(tmp_path)
    assert manifest["files_sha256"] == {"app/main.cpp": hashlib.sha256(source.read_bytes()).hexdigest()}
    destination = tmp_path / "snapshots"
    inventory.preserve_source(manifest, destination)
    archive = destination / (manifest["working_tree_sha256"] + ".zip")
    with ZipFile(archive) as z:
        assert z.read("app/main.cpp") == source.read_bytes()
        assert json.loads(z.read("build-inputs.json")) == manifest
    source.write_bytes(b"changed\n")
    with pytest.raises(ValueError, match="changed"):
        inventory.preserve_source(manifest, destination)
    assert inventory.source_manifest(tmp_path)["working_tree_sha256"] != manifest["working_tree_sha256"]


def test_bom_enumerates_final_payload_and_hashes(tmp_path):
    directory = tmp_path / "licenses"
    directory.mkdir()
    (tmp_path / "BUILD-REPORT.txt").write_bytes(b"build")
    (directory / "payload-inventory.json").write_text(json.dumps({"binaries": [], "dependencies": []}))
    inventory.generate(tmp_path)
    bom = json.loads((directory / "bom.cdx.json").read_text(encoding="utf-8"))
    components = {item["name"]: item for item in bom["components"]}
    assert bom["specVersion"] == "1.6"
    assert set(components) == {"BUILD-REPORT.txt", "licenses/build-inputs.json", "licenses/payload-inventory.json"}
    for name, entry in components.items():
        assert entry["hashes"] == [{"alg": "SHA-256", "content": inventory.digest(tmp_path / name)}]


def test_payload_verification_rejects_changes(tmp_path):
    directory = tmp_path / "licenses"
    directory.mkdir()
    report = tmp_path / "BUILD-REPORT.txt"
    report.write_bytes(b"verified build")
    (directory / "payload-inventory.json").write_text('{"binaries": [], "dependencies": []}')
    inventory.generate(tmp_path)
    files = [p.relative_to(tmp_path) for p in tmp_path.rglob("*") if p.is_file()]
    inventory.verify_payload(tmp_path, files)
    with pytest.raises(ValueError, match="Extra files"):
        inventory.verify_payload(tmp_path, files + [report.with_name("extra.txt").relative_to(tmp_path)])
    with pytest.raises(ValueError, match="Missing files"):
        inventory.verify_payload(tmp_path, [p for p in files if p.name != report.name])
    report.write_bytes(b"changed build")
    with pytest.raises(ValueError, match="Payload changed"):
        inventory.verify_payload(tmp_path, files)
