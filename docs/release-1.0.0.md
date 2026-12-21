# ChemLab 1.0.0

ChemLab is a free scientific workbench. Windows x64 includes the molecular
editor, RDKit analysis and conformers, reaction and kinetics workspaces,
nuclide tools, a particle atlas and native projects. Basic and Pro are free.
The [web edition](https://reachtoshine.github.io/ChemLab-OSS/app/) covers
browser-local workflows documented in the [feature matrix](WEB_FEATURE_PARITY.md).

The Windows installer is per-user and requires a compatible Microsoft Visual C++
x64 Redistributable. The installer asks users to agree to the terms for the
bundled Microsoft Distributable Code. For unattended installation, review
`packaging/windows/ms-runtime-terms.txt` and pass `/S /ACCEPT-MICROSOFT-RUNTIME=1`
only after accepting those terms. Compare its SHA-256 with the release's SHA256SUMS
before running it. See the [installation and nuclide data instructions](USER_GUIDE.md).
The optional NUBASE file is installed separately from its distributor and
verified before use.

For licensing and scientific data attribution, see [third-party notices](../THIRD_PARTY_NOTICES.md).
