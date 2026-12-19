# Redistribution review

Original ChemLab software, artwork and teaching material are licensed under GPL-3.0-only. Third-party terms apply to their respective components. The private repository and its history are separate from the public source snapshot.

| Material | Public source decision | Windows package decision |
| --- | --- | --- |
| NUBASE2020 | Use pinned upstream downloads for local builds. Omit raw ASCII and evaluated fixture snapshots. | The paper and Table I carry CC BY 3.0. The standalone AMDC mirror carries citation instructions. Either package the clearly licensed article data with attribution and validate it against the pinned table, or obtain confirmation covering the distributed raw file. [Paper](https://cpc.ihep.ac.cn/article/doi/10.1088/1674-1137/abddae) · [AMDC](https://www-nds.iaea.org/amdc/) |
| PDG 2025 | Keep the transformation script and attribution. Generate the 25 selected mass and width rows from pinned upstream data. | The publisher identifies the machine-readable file on its CC BY 4.0 download page. Retain the author citation, license and changes when distributing the transformed subset. [PDG](https://pdg.lbl.gov/2025/html/computer_read.html) |
| NIST SRD 69 | Remove the two numerical records from the offline catalog and the exploration fixture. Keep the directory of structures and descriptors. | Build from the public tree so the removed values stay outside the package. [NIST license policy](https://www.nist.gov/open/license) |
| Qt and Windows runtime | Source build instructions identify the Qt kit. | Supply the exact Corresponding Source with the binaries, including modifications and applicable scripts. Inventory the MSVC DLLs and the two graphics fallbacks before redistribution. Validate any removed fallback on representative hardware. [Qt terms](https://doc.qt.io/qt-6/licensing.html) · [GPL distribution conditions](https://www.gnu.org/licenses/gpl-3.0.html) · [Microsoft terms](https://learn.microsoft.com/en-us/cpp/windows/redistributing-visual-cpp-files) |

The prior internal build used Qt 6.12.0. Its official [source archive](https://download.qt.io/archive/qt/6.12/6.12.0/single/qt-everywhere-src-6.12.0.tar.xz) has upstream SHA-256 `98ff4f44bac6ec3e1e62ee2a4316ae0e3d15badb015d753cc0268a20db52f165`. A public package must be built from the public tag with reviewed data, applicable patched runtimes and verified Corresponding Source. Existing private artifacts carry a different source fingerprint.

The r15 regression fixture retains the legacy schema and removes captured evaluated data. The r14 regression fixture retains structure, descriptors and project state. Local checks should cover source preparation, both fixture round trips, real GUI and worker launch on the public candidate, installer and uninstaller behavior, and both SHA-256 files.

## Runtime security review

The internal build uses CPython 3.11.9. Later source-only releases contain security fixes, including the certificate policy and Expat changes in 3.11.18. The current Qt 6.12 release directory also lists patches for qtbase and qtdeclarative, both shipped modules. Select and verify patched runtimes before distributing Windows binaries. Python wheel auditing does not assess these embedded native components. [Python security release](https://www.python.org/downloads/release/python-31118/) · [Qt 6.12 patch directory](https://download.qt.io/official_releases/qt/6.12/)
