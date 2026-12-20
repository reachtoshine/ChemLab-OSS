"""Copy installed dependency notices verbatim; this is not a legal audit."""
import argparse
import hashlib
import importlib.metadata as metadata
import json
from pathlib import Path
import re
import shutil
import sys

from packaging.requirements import Requirement
from packaging.utils import canonicalize_name
from release_inventory import VERSION


def is_notice(path):
    if path.suffix.lower() in {".py", ".pyc", ".cpp", ".h"}:
        return False
    name = path.name.lower()
    return (any(word in name for word in ("license", "licence", "copying", "copyright", "notice"))
            or name == "qt_attribution.json"
            or any(part.lower() == "licenses" for part in path.parts[:-1]))


def copy_notice(source, destination, relative, records, source_root):
    if relative.anchor or ".." in relative.parts:
        raise ValueError("Notice destination must be a safe relative path")
    source_relative = source.resolve().relative_to(source_root.resolve())
    target = destination / relative
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, target)
    records.append({"path": relative.as_posix(), "source": source_relative.as_posix(),
                    "sha256": hashlib.sha256(target.read_bytes()).hexdigest()})


def check_pins(requirements):
    for line in requirements.read_text(encoding="utf-8").splitlines():
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        requirement = Requirement(line)
        version = metadata.version(requirement.name)
        if version not in requirement.specifier:
            raise RuntimeError(f"{requirement.name}=={version} does not match {requirement}")


def dependency_closure():
    pending = ["rdkit", "pyinstaller"]
    found = {}
    while pending:
        name = canonicalize_name(pending.pop())
        if name in found:
            continue
        distribution = metadata.distribution(name)
        found[name] = distribution
        for entry in distribution.requires or []:
            requirement = Requirement(entry)
            if requirement.marker is None or requirement.marker.evaluate({"extra": ""}):
                pending.append(requirement.name)
    return found


def collect(destination, qt_prefix, qt_sources, qt_version):
    if destination.exists():
        raise RuntimeError(f"Notice output already exists: {destination}")
    qt_config = qt_sources / "qtbase/.cmake.conf"
    if not qt_config.is_file() or not re.search(
            rf'QT_REPO_MODULE_VERSION\s+"{re.escape(qt_version)}"', qt_config.read_text()):
        raise RuntimeError("Qt source version must match the deployed Qt version")
    sboms = sorted((qt_prefix / "sbom").glob("*.spdx.json"))
    if not sboms:
        raise RuntimeError("Qt SDK SBOM files are required to inventory installed modules")
    records = []
    packages = []
    for name, distribution in sorted(dependency_closure().items()):
        count = 0
        installed_root = Path(distribution.locate_file(""))
        for entry in distribution.files or []:
            relative = Path(str(entry))
            if ".." not in relative.parts and is_notice(relative):
                source = Path(distribution.locate_file(entry))
                if source.is_file():
                    copy_notice(source, destination, Path("python-packages") / name / relative, records, installed_root)
                    count += 1
        if not count:
            raise RuntimeError(f"No installed license notice found for {name}")
        packages.append({"name": name, "version": distribution.version, "notices": count})
    python_license = Path(sys.base_prefix) / "LICENSE.txt"
    if not python_license.is_file():
        raise RuntimeError(f"Python runtime notice is missing: {python_license}")
    copy_notice(python_license, destination, Path("Python/LICENSE.txt"), records, python_license.parent)
    modules = set()
    for sbom in sboms:
        module = sbom.name.split("-", 1)[0]
        modules.add(module)
        copy_notice(sbom, destination, Path("Qt/sbom") / sbom.name, records, qt_prefix)
    for module in sorted(modules):
        source_root = qt_sources / module
        if not source_root.is_dir():
            raise RuntimeError(f"Installed Qt module has no local source notices: {module}")
        count = 0
        for source in sorted(source_root.rglob("*")):
            if source.is_file() and is_notice(source.relative_to(source_root)):
                copy_notice(source, destination, Path("Qt/sources") / source.relative_to(qt_sources), records, qt_sources)
                count += 1
        if not count:
            raise RuntimeError(f"No Qt source notices found for {module}")
    root = Path(__file__).resolve().parents[2]
    for relative in ("THIRD_PARTY_NOTICES.md", "docs/physics-data.md"):
        copy_notice(root / relative, destination, Path("science") / Path(relative).name, records, root)
    for relative in ("LICENSE", "docs/licenses/GPL-3.0.txt", "docs/publication.md", f"docs/release-{VERSION}.md"):
        copy_notice(root / relative, destination, Path("ChemLab") / Path(relative).name, records, root)
    scientific_data = [{"edition": edition, "input_sha256": digest} for edition, digest in (
        ("NUBASE2020", "1585a5eea86c5e17e90307c7e6e786d060049c4039e392a261ff6db977df9859"),
        ("PDG 2025", "24df41d7db48d8be875dbc8f69aab95fdf26a0512cd8c033cef2d73cc92c24ef"))]
    manifest = {"scientific_data": scientific_data, "scope": "Installed Python dependency closure and Qt SDK module notices; may include unused components. Not a license-compliance certification.",
                "python": sys.version, "qt": qt_version, "qt_modules": sorted(modules),
                "python_packages": packages, "files": records}
    (destination / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"Collected {len(records)} notice and SBOM files")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--requirements", type=Path, required=True)
    parser.add_argument("--check-only", action="store_true")
    parser.add_argument("--output", type=Path)
    parser.add_argument("--qt-prefix", type=Path)
    parser.add_argument("--qt-sources", type=Path)
    parser.add_argument("--qt-version")
    args = parser.parse_args()
    check_pins(args.requirements)
    if not args.check_only:
        if not all((args.output, args.qt_prefix, args.qt_sources, args.qt_version)):
            parser.error("Collection requires --output, --qt-prefix, --qt-sources and --qt-version")
        collect(args.output, args.qt_prefix, args.qt_sources, args.qt_version)
