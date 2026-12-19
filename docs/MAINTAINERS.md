# Maintaining ChemLab

## Repository profile

**About:** Desktop chemistry and introductory physics workbench for molecule editing, model-based calculations, and reproducible educational projects.

**Topics:** `chemistry`, `chemistry-education`, `scientific-computing`, `molecular-modeling`, `rdkit`, `qt`, `qml`, `cpp`, `python`, `windows`.

Maintainers own permission, triage, review, scientific release gates and disclosure. Contributors provide scoped fixes, data sources, reviews and reproducible examples. Acknowledge issues, confirm scope, give a next step, and link the fixing PR or explain closure. Apply release and security changes through a reviewed branch. Keep real user or adoption evidence attributable and opt-in.

| Proposed label | Use |
| --- | --- |
| `bug`, `enhancement`, `documentation` | Request category |
| `science`, `data-provenance` | Numerical models, units or data rights |
| `windows`, `ci`, `packaging` | Build and distribution scope |
| `good first issue`, `help wanted`, `needs reproduction` | Onboarding and triage |

## Candidate starter issues

- **Documentation** — Add English label equivalents for the ethanol workflow and verify each step in a real Windows candidate. Include a screenshot with no personal data.
- **Projection fallback** — Add a small traceable 2D test for opening a saved conformer project when Qt Quick 3D is disabled. Verify the editor remains usable.
- **Install diagnostics** — Describe how to locate and compare the VC runtime minimum in the portable build report and validate the directions on a disposable Windows profile.
- **Numerical fixture** — Add one ideal-gas regression at a second pressure and absolute temperature using the analytic ideal-gas result, with units and explicit tolerance.

These candidates are proposals. Create actual issues when an authorized maintainer opens the public baseline.
