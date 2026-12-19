# Offline physics data

The Windows candidate pins NUBASE2020 and the 2025 PDG mass/width table. Sources, authors and license links accompany the binary in licenses/science/THIRD_PARTY_NOTICES.md. Preparation is an explicit developer operation. Normal application startup and project restore require no network access.

From the project root, run:

```powershell
.venv/Scripts/python.exe engines/nuclear/prepare_nuclides.py
.venv/Scripts/python.exe engines/particles/prepare_pdg.py
.venv/Scripts/python.exe -m pytest tests/test_nuclides.py tests/test_particles.py tests/test_nuclear_decays.py
```

Each preparation script also accepts a local original data file as its sole argument. The expected SHA-256 digest is verified before writing generated output. The nuclide table is checked again at runtime. Pinned sources reviewed on 2026-11-24:

- NUBASE ASCII input 1585a5eea86c5e17e90307c7e6e786d060049c4039e392a261ff6db977df9859. Original field definitions are in the file header. Nuclear element names derive from the editor catalogue. The imported 5,826 ground and excited state records cover Z=1 through 118. Nonexistent assignments and free neutrons are excluded from the element chart. State flags and original half-life text are retained. A limit or unknown half-life is not a decay constant. Estimated mass excesses retain their flag. NUBASE IS is an evaluated abundance, not a measurement of the material in the editor.
- PDG input 24df41d7db48d8be875dbc8f69aab95fdf26a0512cd8c033cef2d73cc92c24ef. The preparation script selects the listed Monte Carlo identifiers and stores asymmetric mass/width errors in GeV. Particle properties in the interface are assembled from that subset and exact additive quantum numbers. Flavor-state neutrinos have no single tabulated mass. The dataset edition is stored inside returned snapshots.

Neutral atomic mass in u is A plus mass excess divided by the energy equivalent of u. The bare nuclear mass subtracts Z electron masses and adds an approximate electronic binding energy divided by c². Binding energy uses free proton and neutron masses minus that nuclear mass. Atomic-mass uncertainty uses the mass-excess error; the electron binding approximation contributes unquantified systematic error. Radius and density use a uniform sphere of radius 1.2 A^(1/3) fm. Light nuclei and individual nucleon positions do not follow this classical picture exactly.

Single-species decay uses an exponential survival probability; activity is its decay constant times the expected number remaining. Seeded stochastic experiments draw independent exponential event times. The finite network propagates populations using its transition-rate matrix. Branches with unavailable daughters or unspecified probability feed the untracked population. Educational rate networks can differ from evaluated branches; the selected example identifies its assumptions. See engines/nuclear/decays.py for numeric bounds.

Reaction examples calculate the difference in initial and final rest energies using bare nuclei, explicitly including participating leptons. Numerical Q neglects neutrino rest masses. Positive Q alone does not determine reaction probability. Diagram vertices illustrate allowed coupling types and the displayed additive quantum numbers. A virtual internal W in beta decay is not an on-shell particle.
