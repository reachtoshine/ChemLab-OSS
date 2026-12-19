# Desktop and Web feature parity

**A** = available in the Web Edition, **P** = partial workflow, **—** = no web implementation.
Evidence uses the browser suite (`website/browser`), desktop comparison (`website/parity.test.mjs`),
the fixture round trip (`tests/tst_projectstore.cpp`), and generated data
(`website/export_catalog.py`).

| Workflow | Desktop | Web | Reuse, limits and evidence |
| --- | --- | --- | --- |
| 2D molecular editor | Yes | A | Native atom and bond model interoperable through graph fixtures and Molfile parity. |
| 118 elements | Yes | A | Shared desktop names and symbols. Browser checks Xe and Og. |
| Bond order, charges, isotopes and stereochemistry | Yes | A | V2000 single/double/triple and wedge/hash. Charged, isotope, tetrahedral and E/Z import checks. |
| Structure cleanup | Yes | A | RDKit depiction with identity check and stable existing IDs. Browser tests ethanol. |
| Selection, undo, redo, pan and zoom | Yes | P | Single atom selection, move, erase, undo, redo, zoom and fit. Multi-selection unavailable. |
| SMILES and Molfile conversion | Yes | A | RDKit MinimalLib and compatible V2000. Some graphs cannot represent a parsed species. |
| Formula, molecular mass and descriptors | Yes | A | Same RDKit release. Nine-molecule parity set. Desktop conformer-derived properties remain separate. |
| Interactive 3D view and measurements | Yes | P | Rotatable two-example viewer with distance, angle and dihedral. Native math conventions tested. |
| Conformer generation, optimization and comparison | Yes | P | Generated, converged example conformers with energy and selection. Custom generation absent. |
| Energy analysis and sampling statistics | Yes | P | Example MMFF94 and ΔE. Sampling, clustering, alignment and statistical summaries absent. |
| Functional groups | Yes | A | Shared desktop SMARTS with RDKit. Group counts tested. |
| Structural isomer enumeration | Yes | — | Desktop exploration supports bounded input families; no web generator. |
| Offline compound library | Yes | A | Shared catalog and browser search/import. |
| PubChem search and retrieval | Yes | P | Exact name or CID returns structure. No external experimental-property dashboard. Browser tests recovery. |
| Equation editing, balancing and conservation | Yes | P | Exact formula-based atom and charge balance for uniquely solvable equations. No structure participants. |
| Reaction rules, candidates and product preview | Yes | — | Desktop-only. |
| Atom mapping and bond-change inspection | Yes | — | Molfile mapping labels survive identity-checked conversion. No analysis UI. |
| Stoichiometry, limiting reactants and yield | Yes | P | Initial amounts in mol and theoretical product in mol. No input masses, purity, measured or recovered yield, or gas correction. |
| Reaction kinetics and mechanisms | Yes | P | Reversible and irreversible first-order concentration curves. No Arrhenius controls, run comparison, or mechanism diagrams. |
| Equilibrium and thermodynamics | Scoped | P | First-order reversible model's equilibrium constant. No general thermodynamics solver. |
| Periodic table, nuclide chart and isotope data | Yes | P | Searchable element reference and local NUBASE import with neighborhood chart. No full periodic-table layout or global nuclide map navigation. |
| 3D nucleus | Yes | — | Desktop Qt Quick 3D. |
| Nuclear binding, uncertainties and provenance | Yes | A | Calculated binding energy, mass-excess uncertainty and estimate flags from verified local data. |
| Radioactive decay curves and activity | Yes | A | Single-nuclide expected population and activity. |
| Stochastic decay | Yes | — | Desktop seeded experiments only. |
| Decay chains and branching | Yes | P | Tabulated branch strings. No dynamic chain evolution or branching experiment. |
| Educational nuclear reactions | Yes | — | No web reaction examples or conservation checker. |
| Standard Model and antiparticles | Yes | A | Shared transformed PDG 2025 subset and ChemLab annotations. Browser tests electron and positron. |
| Composite particles and quarks | Yes | P | Valence constituents listed, no interactive composite particle model. |
| Fundamental interactions and Feynman diagrams | Yes | P | Nine shared teaching diagrams and exact charge, baryon and lepton sums. No custom vertex editor. |
| Basic and Pro | Yes | A | Free modes. Browser verifies extra results and preference restoration. |
| Learning gallery, guided examples, first launch | Yes | P | First-launch guide and preloaded working experiments. No desktop lesson progression. |
| Global search | Yes | P | Workspace and compound search. No full experiment or project index. |
| Create, save, open and restore projects | Yes | P | Native graph interchange, downloaded schema 2, and one local restored molecular drawing. No multi-workspace save or rich session restoration. |
| Import and export | Yes | P | SMILES, V2000 and molecular `.chemlab`. No CSV, SDF, XYZ, or diagram image export. |
| Dark/light, English/Korean | Mostly Korean | A | Shared color values with translated web navigation, controls and results. |
