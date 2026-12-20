"""Focused checks for notice collection without building the application."""
import hashlib
import importlib.util
import json
from pathlib import Path

import pytest

spec = importlib.util.spec_from_file_location(
    "collect_licenses", Path(__file__).with_name("collect_licenses.py")
)
collector = importlib.util.module_from_spec(spec)
spec.loader.exec_module(collector)


def test_notice_selection_keeps_nested_notices_and_ignores_python_code():
    assert collector.is_notice(Path("numpy/LICENSES/MIT.txt"))
    assert collector.is_notice(Path("rdkit/Data/Fonts/roboto_regular_license.txt"))
    assert collector.is_notice(Path("qtbase/qt_attribution.json"))
    assert not collector.is_notice(Path("packaging/licenses/__init__.py"))
    assert not collector.is_notice(Path("COPYING.cpp"))


def test_copy_preserves_bytes_and_records_digest(tmp_path):
    source = tmp_path / "original.txt"
    source.write_bytes(b"Copyright\r\nOriginal notice\r\n")
    records = []
    collector.copy_notice(source, tmp_path / "out", Path("Python/LICENSE.txt"), records, tmp_path)
    assert (tmp_path / "out/Python/LICENSE.txt").read_bytes() == source.read_bytes()
    assert records[0]["sha256"] == hashlib.sha256(source.read_bytes()).hexdigest()
    assert records[0]["path"] == "Python/LICENSE.txt"
    assert records[0]["source"] == "original.txt"


def test_copy_rejects_path_escape(tmp_path):
    source = tmp_path / "original.txt"
    source.write_text("notice")
    with pytest.raises(ValueError, match="relative"):
        collector.copy_notice(source, tmp_path / "out", Path("../outside.txt"), [], tmp_path)


def test_copy_rejects_source_outside_declared_origin(tmp_path):
    source = tmp_path / "private.txt"
    source.write_text("private content")
    root = tmp_path / "sdk"
    root.mkdir()
    out = tmp_path / "out"
    with pytest.raises(ValueError):
        collector.copy_notice(source, out, Path("Qt/LICENSE.txt"), [], root)
    assert not out.exists()


def test_manifest_identifies_all_origins_without_build_paths(tmp_path, monkeypatch):
    python = tmp_path / "private-machine" / "runtime"
    site = python / "site-packages"
    sdk = tmp_path / "private-machine" / "sdk"
    src = tmp_path / "private-machine" / "sources"
    wheel_notice = Path("pkg-1.dist-info/licenses/LICENSE")
    for path in [site / wheel_notice, python / "LICENSE.txt", sdk / "sbom/qtbase-1.spdx.json",
                 src / "qtbase/LICENSES/GPL.txt"]:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("notice")
    (src / "qtbase/.cmake.conf").write_text('set(QT_REPO_MODULE_VERSION "1")')

    class Package:
        version = "1"
        files = [wheel_notice]
        locate_file = staticmethod(site.joinpath)

    monkeypatch.setattr(collector, "dependency_closure", lambda: {"pkg": Package()})
    monkeypatch.setattr(collector.sys, "base_prefix", str(python))
    out = tmp_path / "out"
    collector.collect(out, sdk, src, "1")
    manifest = json.loads((out / "manifest.json").read_text(encoding="utf-8"))
    assert "private-machine" not in json.dumps(manifest)
    assert {f["path"]: f["source"] for f in manifest["files"]} == {
        "python-packages/pkg/pkg-1.dist-info/licenses/LICENSE": wheel_notice.as_posix(),
        "Python/LICENSE.txt": "LICENSE.txt",
        "science/THIRD_PARTY_NOTICES.md": "THIRD_PARTY_NOTICES.md",
        "science/physics-data.md": "docs/physics-data.md",
        "ChemLab/LICENSE": "LICENSE",
        "ChemLab/GPL-3.0.txt": "docs/licenses/GPL-3.0.txt",
        "ChemLab/publication.md": "docs/publication.md",
        f"ChemLab/release-{collector.VERSION}.md": f"docs/release-{collector.VERSION}.md",
        "Qt/sbom/qtbase-1.spdx.json": "sbom/qtbase-1.spdx.json",
        "Qt/sources/qtbase/LICENSES/GPL.txt": "qtbase/LICENSES/GPL.txt",
    }


def test_pins_reject_version_mismatch(tmp_path):
    requirements = tmp_path / "requirements.txt"
    requirements.write_text("packaging==0.0.0\n")
    with pytest.raises(RuntimeError, match="packaging"):
        collector.check_pins(requirements)
