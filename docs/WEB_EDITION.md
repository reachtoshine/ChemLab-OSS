# ChemLab Web Edition

[Launch ChemLab Web](https://reachtoshine.github.io/ChemLab-OSS/app/) · [Website](https://reachtoshine.github.io/ChemLab-OSS/) · [Desktop guide](USER_GUIDE.md)

ChemLab Web is a browser-local preview. Basic and Pro are free. Pro adds
descriptors and Molfile export. Korean and English are available. PubChem
receives an exact name or CID only when you ask for a lookup. Molecules,
projects, and the optional nuclide input stay in the browser. Saving a
molecule creates a `.chemlab` download and retains one molecular drawing in
browser storage for restoration. Keep the downloaded file for a durable copy.

## Workflows

1. In **Molecule**, import `CCO` or use the atom and bond tools. Select an atom
   to set charge or isotope. Analyze to get a molecular formula, average molar
   mass and canonical SMILES. Pro adds exact mass, TPSA and logP.
2. In **Reactions**, enter comma-separated formulas. Try `H2, O2` and `H2O`,
   with `3, 1` mol. The solution is 2 H₂ + O₂ → 2 H₂O and the theoretical
   product is 2 mol H₂O. Enter ionic charges as `+`, `-`, or `^3+`. The
   calculator requires a unique, strictly positive coefficient vector.
3. In **Physics**, enter an initial population, half-life and duration.
   Import the original NUBASE2020 file from the linked IAEA page to explore
   evaluated states. The browser verifies its pinned SHA-256 locally.
   Search `C-14`, select a nuclide, and apply its half-life to the decay model.
4. In **Particles**, inspect PDG masses, spin, charge, antiparticles and
   valence composition. Select a teaching diagram to examine exact charge,
   baryon and lepton bookkeeping. The diagrams describe selected
   contributions and do not model amplitude or probability.
5. In **3D examples**, rotate generated conformers of ethanol or butane by
   dragging or using the arrow keys. Select 2, 3, or 4 atoms in order to
   measure distance, angle, or signed dihedral. Energies use MMFF94 in
   kcal/mol. The browser measures the imported coordinates in Å.

## Native projects

The browser opens the molecular graph from desktop schemas 1–6 and exports a
schema 2 molecule project. The graph wins over any cached SMILES input. The
import may open only a molecular drawing even if the original file includes
analysis history, simulation states, or physics. The interface reports that
scope, and the original file remains intact. Export saves the drawing and
available SMILES, with empty analysis history. The Web Edition uses the
desktop graph limits. RDKit Web Analysis accepts at most 120 identified atoms.
Some radicals and other structures that fail an editable graph identity
round trip can be analyzed without importing an editable structure.

## Architecture

| Approach | Decision |
| --- | --- |
| Qt for WebAssembly | The Qt/QML interface could be ported, but the native JSON Lines worker runs through `QProcess`. Browser access to native Python and desktop Qt deployment does not carry over. |
| Shared application C++ in WASM | The current C++ owns desktop state and file models. General chemistry is already shared through RDKit, and a separate custom ABI needs its own maintenance and port. |
| RDKit.js MinimalLib | Selected. A pinned, same-version WebAssembly package runs in a dedicated Web Worker. It provides identity, coordinates, descriptors and SMARTS without a server. |
| Python in the browser | Standard Pyodide does not include the required RDKit native extension. Existing engines also use NumPy and filesystem/network APIs. This remains a possible targeted option for pure-Python modules. |
| Python worker backend | Reuses desktop algorithms including arbitrary conformers. It would need capacity limits, request validation, resource management and a deployment owner. No backend is required for the preview. |
| Dedicated frontend and hybrid execution | Selected as a static ES module application with no runtime UI framework. Python exports the existing catalogs, model metadata, particle diagrams and a small conformer corpus at build time. Interactive math is compared with the desktop worker. |

Official references: [RDKit MinimalLib](https://github.com/rdkit/rdkit/tree/Release_2026_09_1/Code/MinimalLib) · [Qt WebAssembly](https://doc.qt.io/qt-6/wasm.html) · [Pyodide packages](https://pyodide.org/en/stable/usage/packages-in-pyodide.html)

### Build, test and update

Install Node 22 or later and Python 3.11. From the repository root:

```sh
npm ci --ignore-scripts
python -m pip install -r requirements.txt -c requirements-build.txt
python engines/nuclear/prepare_nuclides.py
node website/build.mjs build-website
node --test website/*.test.mjs
npx playwright install chromium firefox webkit
npx playwright test --config website/playwright.config.mjs
node website/serve.mjs build-website
```

The preview server serves `http://127.0.0.1:8766/`. The build downloads the
checksum-pinned PDG table if the generated desktop table is missing. The
NUBASE download command is for parity tests. Neither the raw NUBASE file nor
derived evaluated rows are copied into the site output.

GitHub Pages builds and deploys static assets on updates to `main` and on
published release changes. The download metadata comes from GitHub Releases.
The site lists Windows assets after a stable release has the expected setup
EXE, portable ZIP and SHA256SUMS with GitHub-provided SHA-256 digests.
Preview builds can run the browser suite against an HTTPS deployment with
`CHEMLAB_WEB_URL`. For Edge installed on Windows, set `CHEMLAB_TEST_EDGE=1`.

## Scientific verification

The automated suite re-evaluates 9 molecules on desktop RDKit. Canonical
isomeric SMILES and formula agree exactly. Average molar mass uses a
0.00051 g/mol absolute allowance for desktop rounding to 0.001 g/mol.
Exact mass and TPSA use 1×10⁻⁹ relative tolerance with an absolute floor of
1×10⁻⁹ at magnitudes below one. Formula combines isotope counts under their
element symbol, while the graph and canonical SMILES retain isotope information.
SMARTS definitions and the 118 element identities come from desktop definitions.

Balancing compares exact integer coefficients, including a charged equation.
Kinetics compares 101 samples per case, and decay compares final expected
population and activity. Both use a 1×10⁻¹² relative tolerance with a
1×10⁻¹² absolute floor. Nuclear binding uses a 1×10⁻⁹ relative tolerance
with a 1×10⁻⁹ MeV absolute floor, accounting for mass subtraction.
Nuclear mass and half-life provenance remains NUBASE2020. Measured, estimated,
and calculated quantities are identified in the nuclide view.
Particle rows and diagrams compare directly with the desktop dictionaries.
3D coordinates use ETKDGv3 seed 42 and the converged MMFF94 examples produced
by the pinned desktop RDKit. Energies are force-field estimates.

See the [feature matrix](WEB_FEATURE_PARITY.md) and [release checkpoint](PUBLIC_LAUNCH.md).
