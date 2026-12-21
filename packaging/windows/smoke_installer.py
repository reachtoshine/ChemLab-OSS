"""Check a real per-user installation and portable archive against the staged payload."""
import argparse
import ctypes
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time
import winreg
from zipfile import ZipFile
from hashlib import file_digest

from make_distributions import NAME
from release_inventory import VERSION, digest

PRODUCT = f"ChemLab-{VERSION}"
KEY = rf"Software\Microsoft\Windows\CurrentVersion\Uninstall\{PRODUCT}"


def install_location():
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, KEY, access=winreg.KEY_READ | winreg.KEY_WOW64_64KEY) as key:
            return Path(winreg.QueryValueEx(key, "InstallLocation")[0])
    except FileNotFoundError:
        return None


def programs_shortcut():
    path = ctypes.create_unicode_buffer(32768)
    if ctypes.windll.shell32.SHGetFolderPathW(None, 2, None, 0, path):
        raise OSError("Could not resolve the current user's Start Menu.")
    return Path(path.value) / f"{PRODUCT}.lnk"


def verify(payload, artifacts):
    setup = artifacts / f"{NAME}-setup.exe"
    zip_path = artifacts / f"{NAME}-portable.zip"
    with ZipFile(zip_path) as archive:
        files = [p for p in payload.rglob("*") if p.is_file()]
        members = archive.namelist()
        if len(members) != len(files) or set(members) != {f"{NAME}/{p.relative_to(payload).as_posix()}" for p in files}:
            raise RuntimeError("Portable archive file list differs from staging")
        for p in files:
            with archive.open(f"{NAME}/{p.relative_to(payload).as_posix()}") as item:
                if file_digest(item, "sha256").hexdigest() != digest(p):
                    raise RuntimeError(f"Archive data mismatch: {p.name}")
    print(f"Portable ZIP verified against {len(files)} staged files.", flush=True)

    shortcut = programs_shortcut()
    if install_location() is not None or shortcut.exists():
        raise RuntimeError("This version already has a user installation or shortcut. Use an unused test profile.")
    clean = {k: v for k, v in os.environ.items() if not k.upper().startswith(
        ("CHEMLAB_", "PYTHON", "QT_", "QML", "QSG_", "QTDIR", "VIRTUAL_ENV", "CONDA_"))}
    windows = Path(os.environ["SystemRoot"])
    clean["PATH"] = os.pathsep.join(map(str, [windows / "System32", windows]))
    with tempfile.TemporaryDirectory(prefix="ChemLab-setup-") as temp:
        target = Path(temp) / "설치 확인"
        # NSIS parses everything after the final /D= literally, including spaces.
        declined = subprocess.run(f'"{setup}" /S /D={target}', timeout=30, cwd=temp, env=clean)
        if declined.returncode != 2 or target.exists() or install_location() is not None:
            raise RuntimeError("Silent installation did not reject missing Microsoft runtime consent")
        subprocess.run(f'"{setup}" /S /ACCEPT-MICROSOFT-RUNTIME=1 /D={target}',
                       check=True, timeout=300, cwd=temp, env=clean)
        try:
            if install_location() != target or not shortcut.is_file():
                raise RuntimeError("Install registration or Start Menu shortcut missing")
            for p in files:
                if digest(target / p.relative_to(payload)) != digest(p):
                    raise RuntimeError(f"Installed file mismatch: {p.name}")
            if not (target / "licenses/NSIS-COPYING.txt").is_file():
                raise RuntimeError("Installer license missing")
            if not (target / "licenses/MICROSOFT-RUNTIME-TERMS.txt").is_file():
                raise RuntimeError("Microsoft runtime terms missing")
            request = '{"id":"setup","smiles":"CCO"}\n'
            worker = subprocess.run([target / "worker/ChemLabWorker.exe"], input=request.encode(),
                                    stdout=subprocess.PIPE, check=True, cwd=temp, env=clean, timeout=30)
            if json.loads(worker.stdout)["formula"] != "C2H6O":
                raise RuntimeError("Installed worker did not analyze ethanol")
            powershell = windows / "System32/WindowsPowerShell/v1.0/powershell.exe"
            env = dict(clean, INSTALLED_CHEMLAB=str(target / "ChemLab.exe"))
            probe = """
$p=Start-Process -FilePath $env:INSTALLED_CHEMLAB -PassThru
try {
    $deadline=[DateTime]::UtcNow.AddSeconds(30)
    do {Start-Sleep -Milliseconds 100; $p.Refresh()}
    until ($p.MainWindowHandle -ne 0 -or $p.HasExited -or [DateTime]::UtcNow -ge $deadline)
    if (!$p.MainWindowHandle -or !$p.CloseMainWindow() -or !$p.WaitForExit(10000) -or $p.ExitCode -ne 0) {
        throw 'Installed application did not open and close normally.'
    }
} finally {if (!$p.HasExited) {$p.Kill()}}
"""
            subprocess.run([powershell, "-NoProfile", "-NonInteractive", "-Command", probe],
                           cwd=temp, env=env, timeout=50, check=True)
            user_project = target / "학생의 실험.chemlab"
            user_project.write_text("user project sentinel", encoding="utf-8")
        finally:
            if install_location() == target:
                subprocess.run([target / "Uninstall.exe", "/S"], timeout=120, check=True, env=clean, cwd=temp)
                deadline = time.monotonic() + 60
                while (target / "Uninstall.exe").exists() and time.monotonic() < deadline:
                    time.sleep(.1)
        if install_location() is not None or shortcut.exists() or list(target.iterdir()) != [user_project]:
            raise RuntimeError("Uninstaller left application files or registration")
        if user_project.read_text(encoding="utf-8") != "user project sentinel":
            raise RuntimeError("Uninstaller changed a user project")
        print("Installed payload, worker, real GUI startup/exit, shortcut, uninstall and project retention verified.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("payload", type=Path, nargs="?", default=Path("dist") / NAME)
    parser.add_argument("artifacts", type=Path, nargs="?", default=Path("dist") / f"ChemLab-{VERSION}-artifacts")
    args = parser.parse_args()
    verify(args.payload.resolve(), args.artifacts.resolve())
