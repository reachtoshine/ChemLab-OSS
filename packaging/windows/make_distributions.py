"""Produce fresh internal Windows distribution artifacts from one verified payload."""
import argparse
from hashlib import file_digest
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile

from release_inventory import VERSION, verify_payload

NAME = f"ChemLab-{VERSION}-win-x64"


def quote(path):
    text = str(path)
    if any(c in text for c in ('"', '\n', '\r')):
        raise ValueError("Unsupported path in NSIS input")
    return text.replace("$", "$$")


def build(payload, output, nsis):
    payload, output, nsis = (p.resolve() for p in (payload, output, nsis))
    if payload == output or payload in output.parents:
        raise ValueError("Choose a separate artifact destination.")
    for item in ("ChemLab.exe", "worker/ChemLabWorker.exe", "licenses/manifest.json", "licenses/bom.cdx.json"):
        if not (payload / item).is_file():
            raise ValueError(f"Missing payload file: {item}")
    report = (payload / "BUILD-REPORT.txt").read_text(encoding="utf-8-sig")
    runtime = re.search(r"^VC runtime minimum: (14\.\d+\.\d+)$", report, re.MULTILINE)
    if not runtime:
        raise ValueError("The build report lacks the verified compiler runtime version.")
    zipname, exename = NAME+"-portable.zip", NAME+"-setup.exe"
    output.mkdir(parents=True, exist_ok=True)
    for name in (zipname, exename, "SHA256SUMS"):
        if (output / name).exists():
            raise FileExistsError(output / name)
    entries = sorted(payload.rglob("*"))
    if any(p.is_symlink() or os.stat(p, follow_symlinks=False).st_file_attributes & 0x400 for p in entries):
        raise ValueError("Reparse points are not distributable payload files.")
    files = [p.relative_to(payload) for p in entries if p.is_file()]
    verify_payload(payload, files)
    dirs = sorted((p.relative_to(payload) for p in entries if p.is_dir()), key=lambda p: -len(p.parts))
    script = Path(__file__).with_name("setup.nsi").resolve()
    with tempfile.TemporaryDirectory(dir=output) as temp:
        stage = Path(temp)
        # Delete only packaged names. Extra projects and unknown directories survive removal.
        manifest = stage / "remove.nsh"
        lines = [f'Delete "$INSTDIR\\{quote(p)}"' for p in files]
        lines.extend(f'RMDir "$INSTDIR\\{quote(p)}"' for p in dirs)
        manifest.write_text("\n".join(lines)+"\n", encoding="utf-8-sig")
        subprocess.run([nsis, "/V2", f"/DVERSION={VERSION}", f"/DVC_MIN={runtime[1]}", f"/DPAYLOAD={quote(payload)}",
                        f"/DOUTPUT_EXE={quote(stage / exename)}", f"/DREMOVE_MANIFEST={quote(manifest)}",
                        script], check=True)
        with ZipFile(stage / zipname, "w", ZIP_DEFLATED, compresslevel=6) as archive:
            for relative in files:
                archive.write(payload / relative, f"{NAME}/{relative.as_posix()}")
        with ZipFile(stage / zipname) as archive:
            if archive.testzip() is not None:
                raise ValueError("ZIP verification failed.")
        sums = []
        for name in (zipname, exename):
            with (stage / name).open("rb") as f:
                sums.append(file_digest(f, "sha256").hexdigest()+"  "+name)
        (stage / "SHA256SUMS").write_text("\n".join(sums)+"\n", encoding="ascii")
        for name in (zipname, exename, "SHA256SUMS"):
            (stage / name).rename(output / name)
    print("\n".join(sums))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("payload", type=Path, nargs="?", default=Path("dist") / NAME)
    parser.add_argument("output", type=Path, nargs="?", default=Path("dist") / f"ChemLab-{VERSION}-artifacts")
    parser.add_argument("--nsis", type=Path, default=Path(shutil.which("makensis") or
                        "build-release/installer-tools/nsis-3.11/makensis.exe"))
    args = parser.parse_args()
    build(args.payload, args.output, args.nsis)
