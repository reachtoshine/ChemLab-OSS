# User guide

## Optional Windows nuclide data

In PowerShell opened in the application directory, run
`.\worker\ChemLabWorker.exe --install-nubase` and restart ChemLab.
The command retrieves the original NUBASE2020 table, verifies the pinned
SHA-256 and saves it in `%LOCALAPPDATA%\ChemLab\data`. For an offline
installation, pass the original file path after `--install-nubase`.
Chemistry workflows are available without this data.

## Install an internal Windows candidate

Obtain the assets and `SHA256SUMS` from the maintainer. Compare each filename's entry with `Get-FileHash -Algorithm SHA256 <path-to-exe-or-zip>`. Confirm provenance through the distribution channel. The internal candidates are unsigned.

Install the official Microsoft Visual C++ x64 v14 runtime if required. Run the per-user setup or extract the full portable ZIP and run `ChemLab.exe`. Both work without a separate Qt or Python installation. 3D needs a compatible graphics driver. Uninstall through Windows Installed Apps and save projects in a documents directory outside the install folder. [Microsoft runtime](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist?view=msvc-170)

## Explore a structure

Open **분자 편집** (Molecule Editor), import ethanol as `CCO`, and analyze it. Look for `C2H6O`, an average molecular weight near `46.069 g/mol`, and canonical SMILES. Select a bond to inspect it. Use **3D 생성** (Generate 3D) where available. The geometry and energies are computed models. Save the structure and supported run settings as a `.chemlab` project.

## Compare a reaction or decay exercise

Open **화학 반응** (Chemical Reactions) and the classroom simulator's water-formation example. Enter `3 mol` hydrogen and `1 mol` oxygen. The balanced equation gives `2 mol` theoretical water and `1 mol` hydrogen remaining. In the rate model, set a comparison run and change the rate constant to see how time behavior changes.

In **원자핵** (Nuclear), open the carbon-14 example and compare the remaining fraction at one and two half-lives. The ideal single-isotope model gives `1/2` and `1/4`. [Scientific background](SCIENTIFIC_BACKGROUND.md)

## Offline use and saved work

Opening projects and classroom calculations work locally. Submitting a compound lookup or searching from the editor can send the query or structure to PubChem. Disable the network lookup in Settings to use the built-in catalog. Share synthetic reproductions in bug reports. Saved projects and exported tables can contain private structures and calculation history. [Project format](native-project-format.md) · [Privacy and disclosures](../SECURITY.md)

## Additional exercises

- Import butane (`CCCC`) and generate a conformer ensemble. Compare relative energies within the same field and inspect the displayed geometries. Export SDF or XYZ when available.
- Search for ethanol by name or compound ID in **물질 탐색** (Compound Exploration) and compare a calculated descriptor with a sourced property. Check the displayed origin and experimental conditions. [Compound exploration](exploration.md)
- In a new reaction workspace, use the ethyl acetate and water teaching rule and inspect the mapped product preview before applying it. [Rules and reaction mechanisms](mechanisms.md)
- Open a curated particle diagram and inspect the displayed charge and conservation bookkeeping. [Particle data and models](particle-data.md)
