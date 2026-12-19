"""Inventory the specific staged PE binaries; match Qt attributions by file digest."""
import argparse
import hashlib
import importlib.metadata as metadata
import json
from collections import Counter
from pathlib import Path

import pefile


def audit(root, sdk):
    licenses = root / "licenses"
    manifest = json.loads((licenses / "manifest.json").read_text(encoding="utf-8"))
    qt = {}
    sdk_paths = {}
    for path in sorted((licenses / "Qt/sbom").glob("*.spdx.json")):
        doc = json.loads(path.read_text(encoding="utf-8"))
        for file in doc.get("files", []):
            sdk_name = file["fileName"].removeprefix("./")
            sdk_paths[sdk_name.lower()] = (doc["name"], file["licenseConcluded"])
            for checksum in file.get("checksums", []):
                if checksum["algorithm"] == "SHA1":
                    qt[checksum["checksumValue"].lower()] = (doc["name"], file["licenseConcluded"])
    rows = []
    for path in sorted(root.rglob("*")):
        if path.suffix.lower() not in {".exe", ".dll", ".pyd"}:
            continue
        content = path.read_bytes()
        pe = pefile.PE(data=content, fast_load=True)
        pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_IMPORT"],
                                               pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_RESOURCE"]])
        version = getattr(pe, "VS_FIXEDFILEINFO", [])
        version_text = None
        if version:
            ms, ls = version[0].FileVersionMS, version[0].FileVersionLS
            version_text = ".".join(map(str, (ms >> 16, ms & 65535, ls >> 16, ls & 65535)))
        imports = sorted(x.dll.decode("ascii") for x in getattr(pe, "DIRECTORY_ENTRY_IMPORT", []))
        pe.close()
        module, license_name = qt.get(hashlib.sha1(content).hexdigest(), (None, None))
        evidence = "SPDX digest" if module else None
        relative = path.relative_to(root)
        if module is None and relative.parts[0] != "worker":
            for source in (relative, Path("bin") / relative, Path("plugins") / relative):
                entry = sdk_paths.get(source.as_posix().lower())
                if entry and (sdk / source).is_file() and (sdk / source).read_bytes() == content:
                    module, license_name = entry
                    evidence = "installed SDK byte match and SPDX path"
                    break
        rows.append(dict(qt_match=evidence, path=path.relative_to(root).as_posix(), version=version_text,
                         sha256=hashlib.sha256(content).hexdigest(), qt_spdx=module,
                         license_concluded=license_name, imports=imports))
    packages = []
    for dep in manifest["python_packages"]:
        meta = metadata.metadata(dep["name"])
        label = meta.get("License-Expression") or meta.get("License") or ""
        packages.append({**dep, "license_metadata": label.splitlines()[0][:300] if label else None,
                         "license_classifiers": [s for s in meta.get_all("Classifier", []) if s.startswith("License ::")]})
    report = dict(scope="PE payload, Qt SDK digest matches, Python packaging dependency closure. Null indicates missing evidence.",
                  python=manifest["python"], qt=manifest["qt"], dependencies=packages, binaries=rows,
                  qt_license_counts=dict(Counter(r["license_concluded"] for r in rows if r["qt_spdx"])))
    (licenses / "payload-inventory.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(f"Inventoried {len(rows)} PE binaries; {sum(report['qt_license_counts'].values())} Qt SPDX matches.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("--qt-prefix", type=Path, required=True)
    args = parser.parse_args()
    audit(args.root, args.qt_prefix)
