# ChemLab

ChemLab is a Windows desktop workbench for learning chemistry and introductory nuclear and particle physics through editable structures, repeatable calculations and visual models. Students and instructors can connect molecular drawings to descriptors, compare classroom reaction models, and revisit the inputs that produced a result.

[![Source verification](https://github.com/reachtoshine/ChemLab-OSS/actions/workflows/verify.yml/badge.svg)](https://github.com/reachtoshine/ChemLab-OSS/actions/workflows/verify.yml)

**Status:** Public source candidate `1.0.0-rc.2`. Windows packages are awaiting redistribution review. The Web Edition preview is free in Basic and Pro. [Launch Web App](https://reachtoshine.github.io/ChemLab-OSS/app/) · [Official website](https://reachtoshine.github.io/ChemLab-OSS/) · [Web guide and feature comparison](docs/WEB_EDITION.md)

![ChemLab workstation-03 on Windows with ethanol and its oxygen atom selected](website/workstation-03.png)

## What you can do

- Draw molecules, import SMILES or V2000 Molfiles, inspect formula and molecular weight, and generate or compare 3D conformers.
- Balance supported reactions and compare limiting reactants, theoretical yields and elementary reaction curves.
- Look up compounds in PubChem or the offline catalog. Explore evaluated nuclides, decay curves and particle diagrams.
- Save inputs, model settings and supported results in local `.chemlab` projects. Export molecular geometry and numerical tables where supported.

## Install or build

For a locally built or maintainer-supplied candidate, verify it against `SHA256SUMS`, then run the per-user installer or extract the entire portable ZIP and run `ChemLab.exe`. Both bundle Qt and the Python/RDKit worker. Use Windows x64, the official Microsoft Visual C++ v14 x64 Redistributable at the package's stated minimum or above, and a compatible driver for 3D. [Install and verify](docs/USER_GUIDE.md)

For an authorized source checkout, use Visual Studio 2022 C++ tools, CMake, CPython 3.11 x64 and Qt 6.12.0 for MSVC 2022 x64. Install Qt Quick 3D for the full app. In PowerShell 7 with CMake on PATH and `QTDIR` pointing to the SDK:

```powershell
./packaging/windows/setup-dev.ps1
$env:CHEMLAB_PYTHON = (Resolve-Path .venv/Scripts/python.exe).Path
$env:PATH = "$env:QTDIR/bin;$env:PATH"
cmake -S . -B build -G 'Visual Studio 17 2022' -A x64 "-DCMAKE_PREFIX_PATH=$env:QTDIR"
cmake --build build --config Debug
./build/Debug/ChemLab.exe
```

Setup downloads checksum-pinned educational data from AMDC and PDG. [Build, test and package](docs/BUILD.md)

## Architecture and scope

Qt Quick/QML renders the workspaces. C++17 owns editing, project storage and process orchestration. A Python/RDKit worker exchanges JSON Lines with the desktop, and Qt Quick 3D renders conformers when available. [Architecture](docs/ARCHITECTURE.md) · [Worker protocol](docs/interfaces.md)

Conformer energies are force-field estimates, reaction balancing checks conservation, and rate curves use chosen model parameters. Nuclear and particle views explain evaluated data and selected models. Windows x64 is the reviewed target. Linux, macOS and Windows ARM64 have no supported distribution here. [Scientific scope and validation](docs/SCIENTIFIC_BACKGROUND.md)

## Contributing and licensing

Start with the [contribution guide](CONTRIBUTING.md) and [roadmap](ROADMAP.md). Report vulnerabilities using the [security policy](SECURITY.md). [한국어 안내](README.ko.md)

**Project license.** Original ChemLab work is available under GPL-3.0-only. Third-party terms apply independently. [GPL-3.0-only](LICENSE) · [Third-party notices](THIRD_PARTY_NOTICES.md)
