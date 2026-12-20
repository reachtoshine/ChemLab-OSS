"""Record build-input hashes and produce a CycloneDX 1.6 payload inventory."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile


ROOT = Path(__file__).resolve().parents[2]
VERSION = (ROOT / "CHEMLAB_VERSION.txt").read_text(encoding="ascii").strip()


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def dump(path, value):
    path.write_text(json.dumps(value, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")


def source_manifest(root):
    paths = {p for p in root.iterdir() if p.name in
             {"CMakeLists.txt", "CHEMLAB_VERSION.txt", "requirements.txt", "requirements-build.txt", "THIRD_PARTY_NOTICES.md", "LICENSE"}}
    paths.update(root / rel for rel in ("docs/physics-data.md", "docs/publication.md", f"docs/release-{VERSION}.md",
                                      "docs/licenses/GPL-3.0.txt") if (root / rel).is_file())
    for folder in ("app", "ui", "engines", "packaging", "assets", "resources", "tests"):
        for p in (root / folder).rglob("*"):
            if p.is_file() and p.name != "nubase2020.txt" and "__pycache__" not in p.parts and p.suffix.lower() in {
                ".cpp", ".h", ".py", ".qml", ".js", ".mjs", ".ts", ".svg", ".ico", ".rc", ".qrc", ".conf",
                ".json", ".txt", ".ps1", ".nsi", ".md", ".mol", ".csv",
            }:
                paths.add(p)
    for name in ("r10-butane", "r11-history", "r11-mapped", "r11-xenon", "r12-accepted", "r13-simulation",
                 "r14-exploration", "r15-physics", "web-ethanol"):
        fixture = root / "tests/fixtures" / (name + ".chemlab")
        if fixture.exists():
            paths.add(fixture)
    hashes = {p.relative_to(root).as_posix(): digest(p) for p in sorted(paths)}
    identity = hashlib.sha256(json.dumps(hashes, sort_keys=True).encode()).hexdigest()
    try:
        commit = subprocess.check_output(["git", "rev-parse", "--verify", "HEAD"], cwd=root,
                                         text=True, stderr=subprocess.DEVNULL).strip()
    except (OSError, subprocess.CalledProcessError):
        commit = None
    return {"release": VERSION, "working_tree_sha256": identity,
            "head_at_build": commit, "files_sha256": hashes}


def preserve_source(source, directory):
    directory.mkdir(parents=True, exist_ok=True)
    archive = directory / (source["working_tree_sha256"] + ".zip")
    with tempfile.TemporaryDirectory(dir=directory) as tmp:
        pending = Path(tmp) / archive.name
        with ZipFile(pending, "w", ZIP_DEFLATED) as package:
            for name, expected in source["files_sha256"].items():
                data = (ROOT / name).read_bytes()
                if hashlib.sha256(data).hexdigest() != expected:
                    raise ValueError(f"Build input changed during snapshot: {name}")
                package.writestr(name, data)
            package.writestr("build-inputs.json", json.dumps(source, indent=2))
        if not archive.exists():
            pending.rename(archive)


def generate(payload, snapshot_dir=None):
    licenses = payload / "licenses"
    report = json.loads((licenses / "payload-inventory.json").read_text(encoding="utf-8"))
    source = source_manifest(ROOT)
    if snapshot_dir:
        preserve_source(source, snapshot_dir)
    dump(licenses / "build-inputs.json", source)
    binaries = {p["path"]: p for p in report["binaries"]}
    components = []
    for path in sorted(payload.rglob("*")):
        if not path.is_file() or path == licenses / "bom.cdx.json":
            continue
        name = path.relative_to(payload).as_posix()
        binary = binaries.get(name, {})
        info = {"type": "file", "name": name, "bom-ref": "file:" + name,
                "hashes": [{"alg": "SHA-256", "content": digest(path)}]}
        if binary.get("version"):
            info["version"] = binary["version"]
        if binary.get("qt_spdx"):
            info["properties"] = [{"name": "chemlab:qt-spdx", "value": binary["qt_spdx"]},
                                  {"name": "chemlab:license-evidence", "value": binary["license_concluded"] or "NOASSERTION"}]
        components.append(info)
    for package in report["dependencies"]:
        components.append({"type": "library", "name": package["name"], "version": package["version"],
                           "purl": f"pkg:pypi/{package['name']}@{package['version']}"})
    dump(licenses / "bom.cdx.json", {
        "bomFormat": "CycloneDX", "specVersion": "1.6", "version": 1,
        "metadata": {"component": {"type": "application", "name": "ChemLab", "version": VERSION},
                     "properties": [{"name": "chemlab:build-inputs-sha256", "value": source["working_tree_sha256"]}]},
        "components": components})
    return source["working_tree_sha256"]


def verify_payload(payload, files):
    bom_path = "licenses/bom.cdx.json"
    bom = json.loads((payload / bom_path).read_text(encoding="utf-8"))
    if bom["metadata"]["component"]["version"] != VERSION:
        raise ValueError("Payload inventory version does not match the candidate.")
    expected = {
        item["name"]: next(entry["content"] for entry in item["hashes"] if entry["alg"] == "SHA-256")
        for item in bom["components"] if item["type"] == "file"
    }
    actual = {path.as_posix() for path in files if path.as_posix() != bom_path}
    unexpected = sorted(actual - expected.keys())
    missing = sorted(expected.keys() - actual)
    if unexpected or missing:
        raise ValueError(f"Payload inventory mismatch. Extra files: {unexpected}. Missing files: {missing}.")
    for name, checksum in expected.items():
        if digest(payload / name) != checksum:
            raise ValueError(f"Payload changed after inventory: {name}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", action="version", version=VERSION)
    parser.add_argument("payload", type=Path)
    parser.add_argument("--source-hash-only", action="store_true")
    parser.add_argument("--snapshot-dir", type=Path)
    args = parser.parse_args()
    print(source_manifest(ROOT)["working_tree_sha256"] if args.source_hash_only else generate(args.payload, args.snapshot_dir))
