# Build and verify ChemLab

## Windows source build

Install Visual Studio 2022 Desktop development with C++ and the Windows SDK, CMake 3.21+, PowerShell 7.3+, CPython 3.11 x64 and Qt 6.12.0 for **MSVC 2022 x64**. Install Qt Quick 3D for full 3D features and matching Qt Sources for packaging. CMake declares a Qt 6.4 floor. Qt 6.12.0 is the documented build and the floor still needs separate verification.

In a shell with CMake on PATH, set `QTDIR` to your Qt kit directory. The setup script creates `.venv`. Add `-Package` for packaging dependencies or `-PythonPath` to select the interpreter for a new environment. Preparation downloads pinned files from AMDC and PDG. For offline preparation, each `prepare_*.py` accepts a local input file with the expected SHA-256. [Data sources and digests](physics-data.md)

```powershell
./packaging/windows/setup-dev.ps1 -Package
$python = (Resolve-Path .venv/Scripts/python.exe).Path
$env:CHEMLAB_PYTHON = $python
$env:PATH = "$env:QTDIR/bin;$env:PATH"
cmake -S . -B build -G 'Visual Studio 17 2022' -A x64 "-DCMAKE_PREFIX_PATH=$env:QTDIR" "-DCHEMLAB_TEST_PYTHON=$python"
cmake --build build --config Debug
& $python -m pytest -v
ctest --test-dir build -C Debug --output-on-failure
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

To exercise 2D fallback, configure with `-DCMAKE_DISABLE_FIND_PACKAGE_Qt6Quick3D=ON`. The GUI test then skips 3D cases. Inspect Qt test totals in `build/Testing/Temporary/LastTest.log`. Verify RDKit is importable to ensure the worker round trips execute. Use trusted local `CHEMLAB_WORKER` overrides only.

Run `npm ci --ignore-scripts`, `npm run lint` and `npm audit --audit-level=high` with Node 22. CI runs Ruff's Python error checks. The Qt module generates the optional `ChemLab_qmllint` target.

## Internal Windows candidate

Use the reviewed CPython 3.11.9, matching Qt sources and NSIS 3.11. Qt deployment and PyInstaller stage the runtime, worker and license inventory. Choose new directories on retries using `-BuildDirectory` and `-OutputDirectory`. Override tools using `-PythonPath`, `-QtSources` or `-CMakePath`.

```powershell
$version = & $python packaging/windows/release_inventory.py --version
$payload = "dist/ChemLab-$version-win-x64"
./packaging/windows/build-release.ps1 -QtPrefix $env:QTDIR
ctest --test-dir build-release/cmake -C Release --output-on-failure
& $python packaging/windows/smoke_package.py $payload build-release/cmake/Release/ChemistryGuiTests.exe "$env:QTDIR/bin/Qt6Test.dll" build-release/evidence/relocated
& $python packaging/windows/make_distributions.py --nsis (Get-Command makensis.exe).Source
& $python packaging/windows/smoke_installer.py
```

The ZIP and installer have a `SHA256SUMS` file. Run package probes on a disposable 3D-capable Windows desktop without a same-version install. Repeat on an independent Windows installation without developer tools.

Hosted CI builds the 2D configuration and runs model, controller, QML and selected worker-driven GUI tests. The full native GUI suite runs on the manually dispatched GPU workflow. Its trusted Windows runner requires `QTDIR`, matching Qt Sources, `CHEMLAB_NSIS` and CMake/CTest on PATH. A private repository can use an isolated repository runner. For public workflows, configure required reviewers on the `public-release` environment and restrict the organization runner group to this trusted workflow before setting `CHEMLAB_PUBLIC_CANDIDATES_APPROVED`. Optional draft creation also requires `CHEMLAB_DRAFT_RELEASES_APPROVED` and an existing matching tag on the candidate commit. [Publication gates](publication.md)
