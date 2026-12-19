# ChemLab Architecture

## Current components

- `ui/` contains the Qt Quick/QML desktop workspaces. Structure, reaction, compound, project, and physics views request work through C++ models. Qt Quick 3D is optional at build time and enables conformer and nucleus rendering.
- `app/` contains the C++ editor, worker lifecycle, workspace state, measurements, and project persistence. `ProjectStore` owns the versioned project format. `MoleculeEditorModel` owns the editable graph and coordinate state.
- `engines/` contains the RDKit-backed Python worker and supporting chemistry, nuclear, and particle modules. Science inputs and their units cross the [JSON Lines protocol](interfaces.md). Request IDs associate responses and progress with the initiating operation. Diagnostics use stderr.
- `packaging/windows/` stages a standalone worker and Qt components, tracks the source and dependency versions, and produces internal Windows packages. The [build guide](BUILD.md) documents the development and packaged launch paths.

The following sections record how those interfaces developed and give detailed behavior for individual workflows.

## Molecular editor and analysis path

```text
QML (ui/)                        C++ (app/)                     Python (engines/chemistry/)
┌──────────────────┐  Molfile   ┌────────────────────┐  JSON   ┌──────────────────────┐
│ EditorPage       │ ─────────► │ ChemistryController│ ──────► │ worker.py (RDKit)    │
│  + MoleculeCanvas│  V2000     │  QProcess, IDs,    │  Lines  │  Molblock/SMILES in  │
│  via MoleculeEdi-│            │  timeouts, state   │  UTF-8  │  canonical SMILES,   │
│  torModel        │ ◄───────── │                    │ ◄────── │  formula, weight out │
└──────────────────┘  signals   └────────────────────┘  result  └──────────────────────┘
   SmilesInputPage (existing manual SMILES workflow, unchanged protocol)
```

- `ui/` owns presentation and input only. `ui/Main.qml` is a shell with a
  tab bar: the Korean editor page (분자 편집기) and the existing English
  SMILES input page (SMILES 직접 입력) share a common result panel
  component (`AnalysisResultPanel.qml`).
- `app/MoleculeEditorModel` owns the edited structure: atoms (element,
  2D position, formal charge), bonds (order, wedge/hash stereo),
  hit-testing, editing operations, bounded undo/redo snapshots, document
  dirty/path state, and MDL Molfile V2000 import/export.
  It performs no chemistry; RDKit validates and interprets every
  structure.
- `app/ChemistryController` owns worker lifecycle, request kinds
  (`smiles` analysis, `molblock` analysis, SMILES import), JSON Lines
  framing, request correlation, the 15-second timeout, and QML state.
- `engines/chemistry/worker.py` owns all chemistry: parsing (SMILES or
  Molfile), sanitization, aromaticity, stereo perception, canonical
  SMILES, formula, and average molecular weight. It also generates
  2D coordinates for imports (`include_molblock`). Explicit H atoms in
  SMILES are retained when a Molblock is requested for editor import.

## Worker protocol

One UTF-8 JSON object per line over the worker's stdin/stdout. The
worker is persistent. Its stdout carries only response JSON; RDKit and
worker diagnostics go to stderr, which the controller logs but never
parses. The full protocol is documented in `docs/interfaces.md`.

Request forms:

```json
{"id":"…","smiles":"CCO"}
{"id":"…","molblock":"…V2000…"}
{"id":"…","smiles":"c1ccccc1","include_molblock":true}
```

Successful responses always carry `canonical_smiles`, `formula`, and
`molecular_weight_g_mol`; they echo `input_smiles` (SMILES requests) or
`input_molblock` (Molfile requests), and include `molblock` when
requested. Failures return `{"ok":false,"error":{"code","message"}}`
with codes `invalid_json`, `invalid_request`, `missing_field`,
`invalid_input`, `invalid_smiles`, `invalid_molblock`, and
`calculation_error`.

## Editor data flow

1. The canvas converts mouse input into `MoleculeEditorModel` calls
   (`addAtom`, `connectAtoms`, `setBondOrder`, `setBondStereo`,
   `setAtomCharge`, `removeAtom`, `removeBond`, `addBenzeneRing`,
   `moveAtom`).
2. 분석 serializes the model to a Molfile (`toMolblock()`) and calls
   `ChemistryController.analyzeMolblock()`.
3. The worker parses the Molfile with RDKit; invalid valences or
   unreadable structures become `invalid_molblock`, which the UI shows
   as an error banner without clearing recovery paths.
4. SMILES 불러오기 calls `importSmiles()`; the worker returns an
   RDKit-laid-out Molfile (`include_molblock`), and the
   `structureImported` signal loads it into the editor model with
   display-normalized coordinates (fixed bond length).
5. The original user input is preserved: the editor keeps the drawn
   structure, the SMILES page keeps the typed text, and normalized
   forms (`canonical_smiles`) are displayed separately.
6. Editor-only selection and viewport state live in QML. Every pointer
   position is mapped through the inverse pan/zoom transform before hit
   testing or mutation. Neither selection nor viewport enters Molfile or
   undo history. The editor result panel displays a worker result only
   while its analyzed Molfile still matches the current structure.

## History and document state

The editor stores up to 100 graph snapshots (atoms, bonds, stable IDs,
and next-ID counters). Snapshots are simpler to audit than inverse
commands for the limited V2000 graph; drag and ring operations use
`beginEdit`/`endEdit` to commit one step. Rejected and unchanged edits
do not enter history. New edits discard redo. Saving does not change
history; dirty state compares current V2000 serialization with the last
saved serialization, so undo back to a saved state clears the dirty flag.
New Document clears history and the file path.

Local `.mol` save uses `QSaveFile` for atomic replacement. Open parses
into temporary graph data before replacing the current graph, and a
failed open preserves the document. A successful file open preserves
V2000 coordinates; SMILES import scales RDKit's generated coordinates
to the display bond length. QML dialogs confirm before replacing an
unsaved document, including window close. File operations run
synchronously with a 2 MiB input
limit; typical educational structures are small.

## Process behavior

The controller starts one worker on first request and reuses it. Each
request gets a UUID and a 15-second timeout. Partial lines are
buffered; malformed, unmatched, or incomplete responses are rejected;
stderr is never treated as protocol data. Worker startup failures,
crashes, and timeouts surface as QML error text and clear request state,
so a failed request never blocks the next one. On shutdown the
controller closes stdin, asks the worker to terminate, then force-stops
it.

When `worker/ChemLabWorker.exe` is present beside the packaged app and
`CHEMLAB_WORKER` is unset, the controller starts that executable. The
development script path and Python interpreter remain available as
overrides. In `main.cpp`, the QML engine is destroyed before its C++
context objects so bindings cannot evaluate against destroyed objects
during shutdown.

## Rendering notes

- `MoleculeCanvas` is a `Canvas` that repaints on every
  `structureChanged`. Atom labels use a font stack with portable
  fallbacks because Qt Canvas silently drops text when the primary
  family is unavailable. A shared bond geometry calculation trims line
  ends near atom labels without changing model coordinates. Single,
  double, triple, wedge, and hashed bonds share these endpoints.
- Aromatic rings are shown in their Kekulé bond representation. The
  editor has no aromatic bond flag, so the canvas does not infer
  aromaticity from geometry. RDKit perceives aromaticity during analysis.
  Explicit H atoms can be drawn or imported; calculated implicit H
  counts are not displayed.
- `:/qtquickcontrols2.conf` selects the customizable Basic Controls
  style on Windows and other supported platforms.
- Tool-rail buttons and result rows are static items. Repeater-driven
  models were deliberately avoided: a binding-driven Repeater model
  regenerates delegates on every result change, and the resulting
  deferred deletes can race Qt Quick layout engines (see the 2026-10-27
  progress entry).

## Development and packaging boundary

For development, CMake copies the worker beside the build output and
tracks its source for reconfiguration.
`CHEMLAB_WORKER` overrides the worker location and `CHEMLAB_PYTHON`
selects a Python interpreter containing RDKit. The CMake option
`CHEMLAB_EXTRA_QML_IMPORT_PATH` exists only for stripped-down Qt
installations whose runtime QML modules live outside the default
import path (for example the minimized container image); normal Qt
installations leave it unset. The Windows portable candidate contains
Release `ChemLab.exe`, the Qt libraries/plugins/QML imports selected by
`windeployqt`, and `worker/ChemLabWorker.exe` with its private Python,
RDKit, and dependent files. The package is built with
`packaging/windows/build-release.ps1` into a separate build directory.
Clean Windows machine validation remains pending.

## Current limitations

- One request is active at a time; the UI presents calculated RDKit
  properties, not experimental reference data.
- The editor supports C/H/N/O/F/P/S/Cl/Br/I, bond orders 1–3,
  formal charges ±4, benzene attachment/fusion, and wedge/hash bonds.
  It has no S-groups, query features, calculated implicit-H display, or separate
  RDKit-backed aromatic bond state. Kekulé alternating bonds remain
  the displayed representation; RDKit perceives aromaticity on analysis.
- Unsupported V2000 records and malformed charge/stereo fields are
  rejected without changing the current document. Imported structures are scaled to a fixed display
  bond length; very large structures may need Fit View.
- SMILES import relies on the worker round trip; there is no
  client-side SMILES parser by design.

## Derived aromatic and 3D display

The editor still owns only the 2D graph. Optional RDKit aromatic endpoint metadata
is exposed by ChemistryController and shown as solid/dashed bond pairs on request.
The canvas applies it only when the analysis snapshot matches the current Molblock;
editing invalidates it. Undo may restore the exact analyzed snapshot.

A delayed SMILES import carries the document revision from its start. A response
for an older revision is discarded with a visible explanation, preserving new edits.

The optional Qt Quick 3D SDK enables a lazily loaded ConformerView.qml resource.
Its View3D stays registered until the QML engine destroys the window. This lets
Qt invalidate GPU resources with a live render context. Closing the dialog only
hides it. The application constructs its context objects before the engine.

The worker embeds one connected structure with explicit hydrogens and returns
initial/final coordinates and exports. ChemistryController owns the worker and
request timeout. EditorPage snapshots the editor IDs, Molblock and revision.
ConformerModel validates the returned coordinates, bonds, charge mapping and
same-field energy comparison. It owns the derived selection independently of
the document. GeometryMeasurements calculates ordered distance, angle and signed
dihedral in double precision and reports degeneracy explicitly.

The viewport reuses sphere and cylinder delegates for camera and style changes.
Picking resolves a rendered atom to its conformer index. The atom chooser also
supports occluded atoms and keyboard interaction. Switching initial/final
coordinates preserves selection and recalculates the measurement. File export
uses the selected worker snapshot and QSaveFile after native save confirmation.
See the 3D geometry ADR and interface contract for units, limits and field names.

Release packaging pins the installed Python dependency closure, discovers CMake
via PATH/vswhere, takes the Qt SDK as a parameter/QTDIR, restores PATH, configures
CTest with the project interpreter, and collects installed dependency notices.
See dependency-licenses.md and the aromatic/conformer ADR for scientific and
public-distribution limits (in particular Quick 3D's commercial/GPLv3 terms).

## Phase 4 ensemble workspace

ChemistryController sends a new request ID over the persistent JSON Lines channel.
The Python process owns ETKDG sampling, energy evaluation and RMS pruning. Its
sibling ensemble_analysis.py implements bounded symmetry maps, Kabsch fits and
2D descriptors using the already bundled RDKit and NumPy. The desktop process
keeps handling input during sampling. Cancellation clears queued data and the
current request ID before terminating the process. The controller waits for
process exit before accepting a new job.

EditorPage snapshots source atom IDs, Molblock and document revision. EnsembleModel
validates candidate geometries and mappings, rank arithmetic and pair dimensions.
Selecting a member loads its original coordinates into ConformerModel and
preserves ordered atom selection and camera orientation. The rigidly aligned view
and reference markers are derived data. Export reads original coordinates;
CSV RMSD is evaluated against the currently selected reference.

CMake copies both worker modules next to the development build. PyInstaller
packages them into the private Windows runtime. The deployment smoke suite runs
from an unrelated directory with development overrides removed.

## Multi-seed sampling

Sampling uses the persistent ensemble process, its 45-second calculation budget
and its 60-second controller watchdog. Progress lines pass the same active-ID
check as the terminal result. A timeout can return completed members; explicit
cancellation invalidates the ID and terminates the worker. Editor revisions
guard the link between the current drawing and the ensemble. Phase 5 adds a
Python statistics module using the existing heavy-atom alignment matrix. C++
saves the worker report through QSaveFile and the existing 3D model displays
each selected member without modifying its graph.

## Phase 6 native workspaces

ProjectStore validates bounded JSON on a dedicated thread using detached models.
Only validated documents reach the workspace. QSaveFile commits complete saves.
MoleculeEditorModel reconstructs native IDs and coordinates; ChemistryController
exposes the saved result to the existing geometry and ensemble models without
starting its worker. ProjectWorkspace owns chronological run records, replay
parent indices, presentation state, dirty protection and recent-file actions.
See native-project-format.md and decisions/2026-11-12-native-projects.md.

## Phase 7 editor and reaction workspace

ElementCatalog.h supplies canonical atomic numbers, symbols, bilingual names,
chart positions and visual defaults for the editor. A regression compares
all 118 identities to RDKit's periodic table. Worker radii come from RDKit.
Native atoms record ordinary element identity separately from isotope, charge
and mapping label. Replacement preserves ID, position, charge and map, clears
the old element's isotope assignment, records an undo step and invalidates
dependent analysis through the existing structure-change signal.

ReactionWorkspace captures editor graphs and V2000 strings by value. Changing
a coefficient replaces only that scalar. A dedicated ChemistryController uses
asynchronous JSON Lines and revision matching, keeping stale replies and
reaction results out of molecular history. ProjectStore validates snapshots
before applying them. Opening restores cached molecular work without Python.

The worker forms an integer matrix with one row per element plus total charge.
Fraction-based row reduction gives the null space. A one-dimensional positive
solution is scaled by denominator LCM and divided by coefficient GCD. For a
higher-dimensional null space the solver tests feasibility of x >= 1 by
enumerating basic solutions of A*y = -A*1 with y >= 0. A feasible positive
point admits multiple ratios in this case. The 12-participant cap bounds
basis enumeration. Conservation supplies no evidence of reaction feasibility,
yield, kinetics or product identity. No product prediction or automatic mapping.

## Educational rule execution

The worker owns a finite, versioned catalog. The UI sends a catalog key and
the user's structural snapshots; a project cannot provide executable SMARTS.
Each classroom transform checks molecular roles, uses bounded RDKit product
enumeration, sanitizes every coproduct and traces its atoms to their reactant
indices. Equivalent sets share a key built from a sorted list of map-free
isomeric SMILES. This retains multiplicity and isotope labels.

The preview carries a balance check from the Phase 7 worker. The controller
checks request IDs, and the workspace associates replies with its equation
revision. Dismissal and subsequent edits invalidate a pending preview.
Accept converts all coproducts of the selected candidate into temporary editor
models and prepares mapped copies of the original reactants before changing
the equation. Opening a product in the main editor is a separate user action.
The rule version records which graph transform produced the accepted result.

The hydrolysis example models transfer of the water oxygen to the acid under
the chosen acyl–oxygen cleavage rule. Implicit hydrogens have no individual
correspondence. The example describes the listed graphs and the atom balance;
reaction rate, yields, isotope exchange and conditions require other evidence.
[Columbia University teaching experiment](https://www.columbia.edu/~leonard/CHESite/hyd.html)
and [RDKit reaction API](https://www.rdkit.org/docs/source/rdkit.Chem.rdChemReactions.html).

## Phase 9 classroom calculations

The simulator has an independent asynchronous controller. Molecular analysis,
rule previews and simulation responses have separate request IDs and result
objects. The Python calculator checks the current reactants and products with
the reaction conservation code before using any applied coefficient. For pure
available amounts n_i and positive reactant coefficients v_i, the limiting
extent is min(n_i / v_i). Multiplication by a coefficient gives consumption
or theoretical production. Percent yield uses measured / theoretical product
in matching units. The ideal-gas projection V = nRT/P uses an explicitly
marked gaseous species and absolute temperature and pressure.

The kinetic experiment uses a closed, constant-volume two-species model at
constant temperature for each run. For A → B, A(t) = A0 exp(-kf t).
For A ⇌ B with kf + kr > 0, Aeq = (A0 + B0) kr / (kf + kr) and
A(t) = Aeq + (A0 - Aeq) exp(-(kf + kr)t). B(t) follows from conservation.
Fluxes are kf A and kr B. Adjusting a rate by temperature uses
k(T) = k(Tref) exp[(Ea/R)(1/Tref - 1/T)] using consistent energy units.
These first-order models require explicit parameters. A balanced classroom
equation or an applied ester candidate supplies no measured rate constants.
[First-order integrated rate laws](https://openstax.org/books/chemistry-2e/pages/12-4-integrated-rate-laws).
[Arrhenius equation](https://goldbook.iupac.org/terms/view/A00446).

## r14 editing and chemistry learning

The native editor owns the graph, stable IDs and undo history. A dedicated
worker computes depiction proposals. Re-reading the proposed V2000 verifies
chemical identity and supported stereochemistry before the native transaction.
Edits during the request invalidate it. Verified geometry-only edits preserve
descriptors, 3D coordinates and the original analysis record. Canvas overlays
repaint using the current atom positions.

The basic editor exposes both cleanup commands. The separate Korean learning
tabs keep lookup, structure assessment, worked mechanisms, kinetics and
standard-state thermodynamics out of the drawing tool rail. Each page uses
an independent lazy worker and persists a bounded declarative snapshot.
Submitted compound searches use PubChem by default. Editor lookup sends isomeric SMILES. Only loss of internet connectivity triggers a local catalog search. See the [depiction](depiction.md),
[exploration](exploration.md), [mechanism](mechanisms.md) and [project](native-project-format.md) contracts.

## Physics workspaces

Science requests use one additional JSON Lines key, physics. The payload operation selects the nuclear catalogue, decay model or particle atlas. The response echoes the request id. Each workspace uses a separate lazily started worker controller so cancellation or chart loading cannot replace a result in another workspace. Core calculations and pinned data are offline. Physics modules live under engines/nuclear and engines/particles; the chemistry worker provides their transport.

PhysicsWorkspace.qml owns navigation among the physics pages. Main.qml owns the global Basic/Pro preference. Basic entry points cover isotope notation, nucleus diagrams and stellar element formation. Advanced topics such as decay networks and the particle atlas extend the classroom curriculum. These are product classifications. The official curriculum source is the Ministry of Education notice 2022-33, Annex 9 (science), particularly integrated science and the formation of elements in stars. https://www.moe.go.kr/boardCnts/viewRenew.do?boardID=141&boardSeq=93458


## Desktop shell and learning

Main.qml hosts home, navigation and user preferences. ChemTheme.qml supplies common colors, contrast and typography. LearningHub.qml routes offline search, curriculum activities, contextual help and onboarding. LearningLauncher accepts fixed tour/lesson arguments and launches a separate local process with its own editor, history and controllers. LearningCatalog.mjs and the generated LearningIndex.mjs are bundled resources.

The reaction mechanism page is created on first visit. Until that visit its loader retains validated project state, so saving a project from Basic Mode retains its stored curves. The 3D molecular and nuclear views and scientific workers initialize on demand. Nuclide chart hit testing uses an index of ground states by horizontal coordinate rebuilt when the chart data or axis changes. Zoom, pan and pointer movement reuse it. Dataset file checks and calculation precision remain in the worker.

Worker diagnostics remain in the application's local data folder in worker-diagnostics.log. The controller clips each entry to 2,048 characters and starts a fresh log after the size reaches 256 KiB. Worker messages can contain an invalid input fragment. They are local and are not submitted automatically. No lookup or calculation is needed to display validated scientific results from a project file.
