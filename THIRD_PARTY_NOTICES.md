# Third-party notices

The Web Edition distributes the official RDKit MinimalLib JavaScript and WebAssembly package
`@rdkit/rdkit@2026.9.1` under BSD-3-Clause. The published site includes the
[upstream notice](website/licenses/rdkit.txt). See the [matching source](https://github.com/rdkit/rdkit/tree/Release_2026_09_1/Code/MinimalLib).
Browser analysis runs locally. PubChem receives explicit public database queries only.

**Web particle data.** Selected evaluated values from S. Navas et al.
(Particle Data Group), *Phys. Rev. D* 110, 030001 (2024), 2025 update.
ChemLab parses the linked mass and width table, selects entries, converts
units in presentation, and adds calculated lifetimes, particle annotations,
and original example diagrams. The evaluated values retain [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
[Download and license](https://pdg.lbl.gov/2025/html/computer_read.html)

For each Windows candidate, the `licenses/` directory contains upstream notices and their hashes, a PE import inventory, source fingerprints and a file-level CycloneDX inventory. Review the precise shipped runtime and embedded components against their terms. Development dependencies have their own terms.

| Component | License and distribution considerations |
| --- | --- |
| Qt Core, Gui, QML, Quick, Controls and plugins | Review the license of each deployed module and embedded component. Many modules offer LGPL or GPL options. For an LGPL route, document the terms, notices, corresponding library source and replacement/relinking rights that apply. [Qt licensing](https://doc.qt.io/qt-6.12/licensing.html) |
| Qt Quick 3D | Available under GPLv3 or applicable commercial Qt terms. The full open-source candidate requires GPLv3-compatible application terms and a corresponding-source plan. [Qt Quick 3D](https://doc.qt.io/qt-6/qtquick3d-index.html) |
| CPython and RDKit | CPython is covered by the PSF and bundled-component licenses. RDKit uses BSD-3-Clause and includes separately licensed components. Preserve the actual wheel and interpreter notices. [CPython](https://docs.python.org/3.11/license.html) · [RDKit](https://github.com/rdkit/rdkit/blob/master/license.txt) |
| NumPy and Pillow | NumPy uses BSD-3-Clause. Pillow uses HPND. Their wheels include additional licenses, including licenses of native libraries in the selected build. [NumPy](https://numpy.org/doc/stable/license.html) · [Pillow](https://github.com/python-pillow/Pillow/blob/main/LICENSE) |
| PyInstaller, NSIS and MSVC runtime | Review PyInstaller's GPL bootloader exception and the exact bundle it produces. NSIS uses zlib and other notices preserved with the installer. Microsoft has separate redistribution terms. The installer checks for the official x64 VC runtime. Review VC DLLs included by Python and wheels. [PyInstaller](https://pyinstaller.org/en/stable/license.html) · [NSIS](https://nsis.sourceforge.io/License) · [MSVC redistribution](https://learn.microsoft.com/en-us/cpp/windows/redistributing-visual-cpp-files) |

## Data and educational material

- **NUBASE2020.** F. G. Kondev, M. Wang, W. J. Huang, S. Naimi and G. Audi, Chinese Physics C 45, 030001 (2021). The article is CC BY 3.0. The packager currently includes the separately hosted machine-readable Table I. Confirm that the grant covers those exact bytes and preserve the original attribution, edition, digest and transformed units. [Article](https://doi.org/10.1088/1674-1137/abddae) · [AMDC](https://www-nds.iaea.org/amdc/)
- **PDG 2025.** S. Navas et al. (Particle Data Group), Phys. Rev. D 110, 030001 (2024) and 2025 update. ChemLab transforms a subset of the mass and width table. Review the scope and exceptions of the CC BY 4.0 grant for the machine-readable dataset and retain change and source attribution. [PDG data](https://pdg.lbl.gov/2025/html/computer_read.html)
- **NIST CODATA and SRD.** Cite the 2022 adjustment for physical constants. The public source omits two SRD 69 boiling-point records. The WebBook is an external reference. [CODATA](https://physics.nist.gov/cuu/Constants/) · [NIST terms](https://www.nist.gov/open/license)
- **PubChem, CIAAW and evaluated nuclear references.** User-initiated compound lookups query PubChem. Check provider terms for any future redistribution of responses. CIAAW, ENSDF/NuDat and IAEA LiveChart are referenced as additional sources. [PubChem terms and data](https://pubchem.ncbi.nlm.nih.gov/docs/downloads) · [CIAAW](https://ciaaw.org/isotopic-abundances.htm) · [NuDat](https://www.nndc.bnl.gov/ensdf/) · [IAEA LiveChart](https://www-nds.iaea.org/relnsd/vcharthtml/VChartHTML.html)
- Original ChemLab software, icons and educational material are licensed under GPL-3.0-only. Fonts use system installations. The local custom lint bundle has unresolved provenance and is excluded from new source checkouts. Core Oxlint and its pinned tooling remain development dependencies. [Oxlint](https://github.com/oxc-project/oxc/blob/main/LICENSE)
