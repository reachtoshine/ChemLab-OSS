# Scientific background and validation

ChemLab models classroom and exploratory problems. Interpret results using the units, model assumptions and data editions shown. Use the cited scientific references for decisions requiring experimental validation.

## Structures and conformers

RDKit sanitizes molecular graphs, normalizes representations and computes descriptors. An average molecular weight uses elemental atomic weights and differs from an isotope-specific mass. Editor element coverage exceeds RDKit valence and force-field coverage.

ChemLab embeds candidate 3D coordinates using RDKit distance geometry (ETKDG). It optimizes using MMFF94 or supported UFF parameters. Energies in kcal/mol depend on the model and settings. Unsupported optimization and nonconvergence are explicit outcomes. Seeds and pruning can affect sampled conformers. Quantum electronic structure, solvent effects and experimentally measured populations require other models. [RDKit reference](https://www.rdkit.org/docs/RDKit_Book.html)

[Worker](../tests/test_worker.py) and [conformer](../tests/test_conformers.py) tests compare ethanol and benzene average molecular weights to `46.069` and `78.114 g/mol` with absolute tolerance `0.01 g/mol`. Water and methane geometries use approximate `0.96 Å` and `1.09 Å` bond-length references within `0.05 Å`, and `104.5°` and `109.47°` angle references within `5°`. Same-force-field energy recalculation uses absolute tolerance `1e-6 kcal/mol` as a consistency check for exported geometries.

## Chemical reactions and rates

Equation balancing solves integer stoichiometry subject to element and formal-charge conservation. Conservation alone cannot establish feasibility, mechanism or yield. Curated structure rules cover a small set of examples. Classroom concentration curves use chosen parameters and simplified first-order or teaching models. Ideal-gas volume assumes an ideal gas at an absolute temperature and pressure. [Mechanisms and thermodynamics](mechanisms.md)

[Simulator tests](../tests/test_simulator.py) exercise the analytical water example (2 mol water and 1 mol excess hydrogen) and ideal-gas molar volume near `22.41396954 L` at `273.15 K` and `101325 Pa` (pytest default approximate comparison, relative tolerance `1e-6` at this magnitude). First-order tests use `k = ln(2) s⁻¹` and check concentrations of `1, 0.5, 0.25 mol/L` at `0, 1, 2 s`.

## Nuclides and particles

NUBASE2020 supplies evaluated masses, half-lives and other available fields. Use the cited edition and uncertainty. Activity is reported in Bq and energy in MeV where applicable. Decay calculations use single-isotope or curated chain assumptions. Particle views present selected classifications, diagrams and conservation bookkeeping. [Data editions and sources](physics-data.md)

[Decay tests](../tests/test_nuclear_decays.py) check activity, normalized populations and the analytic equal-rate two-stage daughter fraction `ln(2)/2` at one half-life. [Nuclide tests](../tests/test_nuclides.py) check notation and dataset-derived values. These regressions establish consistency within the documented models.
