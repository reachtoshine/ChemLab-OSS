# ChemLab Interfaces

Module contracts and the inter-process protocol. Values are UTF-8 JSON;
`stdout` carries only protocol data, `stderr` only diagnostics.

## Chemistry worker protocol (JSON Lines)

Transport: the worker process is persistent; one JSON object per line in
both directions. Every response echoes the request `id`; requests with
malformed JSON receive `id: null`. Unknown or failing requests never
terminate the worker.

### Requests

| Field | Type | Meaning |
|---|---|---|
| `id` | string, required, non-empty | Correlation ID chosen by the controller (UUID) |
| `smiles` | string | SMILES to analyze; mutually exclusive with `molblock` |
| `molblock` | string | MDL Molfile V2000 to analyze; mutually exclusive with `smiles` |
| `include_molblock` | boolean | When true, the response gains a `molblock` with RDKit-computed 2D coordinates |

Exactly one of `smiles` or `molblock` must be present. `include_molblock`
is valid with either form. The current worker ignores unknown extra
fields for backward-compatible protocol extensibility; clients should
send only documented fields. This describes observed Phase 1 behavior.

```json
{"id":"a-uuid","smiles":"CCO"}
{"id":"a-uuid","molblock":"<V2000 text>"}
{"id":"a-uuid","smiles":"c1ccccc1","include_molblock":true}
```

### Successful response

```json
{"id":"a-uuid","ok":true,"input_smiles":"CCO","canonical_smiles":"CCO","formula":"C2H6O","molecular_weight_g_mol":46.069}
```

| Field | Type | Meaning |
|---|---|---|
| `id` | string | Echoed request ID |
| `ok` | true | Success marker |
| `input_smiles` / `input_molblock` | string | The parsed input, verbatim (exactly one is present) |
| `canonical_smiles` | string | `Chem.MolToSmiles(mol, canonical=True)` |
| `formula` | string | `rdMolDescriptors.CalcMolFormula` (includes charge suffixes, e.g. `C2H3O2-`) |
| `molecular_weight_g_mol` | number | `Descriptors.MolWt`, rounded to 3 decimals |
| `molblock` | string | Only when requested; RDKit-generated V2000 with 2D coordinates |

For SMILES requests with `include_molblock: true`, explicit hydrogen
atoms in the input survive in the returned editor Molblock. Ordinary
SMILES analysis can still remove explicit H during RDKit normalization.

### Failure response

```json
{"id":"a-uuid","ok":false,"error":{"code":"invalid_smiles","message":"RDKit could not parse the SMILES string."}}
```

| Code | Condition |
|---|---|
| `invalid_json` | Line is not valid JSON (id is null) |
| `invalid_request` | Payload is not an object, or both/either of `smiles`/`molblock` rules are violated |
| `missing_field` | `id` missing/empty, or neither `smiles` nor `molblock` present |
| `invalid_input` | Blank `smiles`/`molblock`, or non-boolean `include_molblock` |
| `invalid_smiles` | RDKit cannot parse the SMILES |
| `invalid_molblock` | RDKit cannot parse the Molfile (includes bad valences, e.g. pentavalent carbon) |
| `calculation_error` | Unexpected RDKit failure during property calculation |

## ChemistryController (QML invokables and properties)

| Member | Kind | Meaning |
|---|---|---|
| `analyze(smiles)` | invokable | Existing SMILES analysis request |
| `analyzeMolblock(molblock)` | invokable | Editor-structure analysis (V2000 text) |
| `importSmiles(smiles)` | invokable | SMILES import: analysis plus `include_molblock` |
| `busy`, `statusText`, `errorText` | property | Request lifecycle state |
| `formula`, `molecularWeight`, `canonicalSmiles` | property | Latest successful analysis |
| `structureImported(molblock)` | signal | Emitted only for imports, carries the RDKit-laid-out Molfile |

Blank inputs fail fast with UI-visible errors and no worker round trip.
All worker interactions are asynchronous; a 15-second timeout fails the
request and clears protocol state.

## MoleculeEditorModel (QML invokables and properties)

Properties: `atomCount`, `bondCount`, `empty`, `errorString` (last
import failure), `atoms` and `bonds` (QVariantList of QVariantMap for
canvas painting: atoms `{id, element, x, y, charge}`, bonds
`{id, from, to, order, stereo, x1, y1, x2, y2}`), `canUndo`, `canRedo`,
`dirty`, and `filePath`.

| Invokable | Meaning |
|---|---|
| `addAtom(element, x, y[, charge])` | Append atom; returns id or -1 |
| `setAtomElement(id, element)` / `setAtomCharge(id, charge)` | Mutate atom |
| `moveAtom(id, x, y)` | Reposition atom |
| `removeAtom(id)` | Remove atom and incident bonds |
| `connectAtoms(from, to, order)` | Create bond; an existing pair is re-ordered instead |
| `setBondOrder(id, order)` | Order 1–3; non-single orders clear wedge state |
| `setBondStereo(id, stereo)` | 0 = none, 1 = wedge up, 6 = hash down; single bonds only |
| `removeBond(id)` | Remove bond |
| `addBenzeneRing(x, y[, attachAtomId])` | Kekulé six-ring template, optionally attached to an atom |
| `fuseBenzeneRing(bondId, side)` | Add a six-ring on side -1/+1 of a non-stereo single/double bond, reusing that bond and its endpoints; rejects colliding placement |
| `beginEdit()` / `endEdit()` | Group multiple mutations as one undo step |
| `undo()` / `redo()` | Restore graph snapshot and stable IDs; at most 100 undo steps |
| `newDocument()` | Clear graph, path, dirty state, and history |
| `openFile(url)` / `saveFile(url)` / `saveCurrent()` | Read/write local V2000 `.mol` documents; save is atomic, failed open preserves the current graph |
| `atomAt(x, y[, tol])` / `bondAt(x, y[, tol])` | Hit tests; a miss is an invalid QVariant (undefined in QML) |
| `atomById(id)` / `bondById(id)` | Lookups; misses are invalid variants |
| `loadFromMolblock(text)` | Parse V2000 (rejects V3000 and malformed text); normalizes display geometry |
| `toMolblock()` | Serialize V2000 (charges via `M  CHG`, wedges via bond stereo column) |
| `clear()` | Remove everything |

Hit-test misses are invalid variants rather than empty maps because
JavaScript treats `{}` as truthy; QML `if (atom)` must work.

## Molfile V2000 contract

- Written atom lines use the element field layout RDKit expects (a
  three-column element field shifts the numeric columns and is misread
  by RDKit as atom-mapping data).
- Charges are written as `M  CHG` records; wedges as bond stereo codes
  1 (up) / 6 (down) on single bonds only.
- Parsing reads counts, finite atom coordinates, elements, supported
  V2000 atom charge codes, bond order/stereo, and `M  CHG`. It rejects
  unsupported atom/bond attributes, duplicate bond endpoints, malformed
  or duplicate charge entries, unsupported records, missing `M  END`,
  and V3000. The current document remains intact after a failed import.
  This is a supported subset rather than a lossless general Molfile
  editor.

## Environment variables (development configuration)

| Variable | Meaning |
|---|---|
| `CHEMLAB_WORKER` | Override worker script path; when unset in a package, use `worker/ChemLabWorker.exe` beside the app |
| `CHEMLAB_PYTHON` | Python interpreter that has RDKit |
| `QML2_IMPORT_PATH` | Only for Qt installs missing runtime QML modules (container workaround) |
| `CHEMLAB_EXTRA_QML_IMPORT_PATH` | CMake option feeding the above into the GUI test environment |

## Derived display data (2026-11-02)

Requests may add boolean `include_aromaticity` and/or `include_conformer`.
Existing requests and result fields remain supported. Nonboolean flags fail with
`invalid_input`. Optional metadata is absent unless requested.

`aromaticity` contains `atom_count` and `bonds`, an array of zero-based endpoint
pairs. Indices refer to the input Molblock or returned import Molblock with
explicit H retained. Only RDKit aromatic bonds are listed, including fused bonds.
The controller rejects invalid indices, duplicate pairs and malformed metadata.
This is a display annotation, not a replacement for the stored Kekule graph.

Requesting `include_conformer: true` returns the following additive fields inside
`conformer`. Ordinary SMILES analysis still returns its existing property response.

| Fields | Meaning |
|---|---|
| `method`, `seed`, `rdkit_version`, `units`, `embedding_start` | ETKDGv3, 42, runtime RDKit version, angstrom, and either distance_matrix or random_coordinates |
| `atoms`, `initial_atoms` | Final available and initial ETKDG coordinates respectively. Both arrays have identical atom identities and ordering. Coordinates are centered and rounded to six decimal places. |
| Atom fields | `id` is the zero-based array index. `source_index` is the original input atom index, including explicit H, or null for an H added by RDKit. `element`, `atomic_number`, `formal_charge`, `x/y/z`, `covalent_radius`, and `vdw_radius` describe the atom. Both radii are in Å. `radii_source` describes their RDKit origin. |
| `bonds` | Zero-based `from/to` endpoints refer to both coordinate arrays. `order` comes from the molecular graph, including aromatic 1.5 where applicable. |
| `force_field`, `optimization`, `converged` | MMFF94, UFF, or none. Status is converged, iteration_limit, failed, or unsupported. Only converged sets the boolean true. Iteration limits can yield usable coordinates with a warning. Failure or unavailable parameters retain the embedding. |
| `initial_energy`, `final_energy`, `energy_delta`, `energy_units` | Finite energies evaluated with the same field and system, in kcal/mol. Delta is final minus initial. Unavailable values are JSON null. An initial energy may survive optimization failure. |
| `warnings` | List of scientific qualifications and any optimization limitations. A single local minimum does not establish the global minimum or thermodynamic stability. |
| `initial_sdf`, `sdf`, `initial_xyz`, `xyz` | RDKit export text for the corresponding displayed coordinates, generated once. SDF uses V3000 and includes connectivity, charges, coordinate units, source mapping and available geometry energy. XYZ contains atom count, comment, elements and coordinates. It does not encode connectivity or bond order. |

Embedding accepts one connected structure of at most 200 atoms after adding H.
Wildcard atoms, disconnected input and oversize structures return
`unsupported_conformer`. ETKDG allows 200 attempts and a 10-second native
budget across the default start and one optional seeded random-coordinate retry.
Embedding failure returns `conformer_failed`. Optimization allows
200 iterations. The controller also enforces its 15-second request watchdog.

`analyzeMolblock(molblock, true)` requests the preview. The `conformer` QML property
uses `resultChanged`; ordinary analysis clears it. The optional Quick 3D viewport
shows only current-document data. Its sticks represent connectivity, not bond order.
A successful response or convergence is not an experimental/stability assertion.

The editor captures input atoms and document revision at generation. ConformerModel
checks identities, bonds and energy metadata before exposing either geometry.
`editor_id` is a local mapping added by C++ using `source_index`. UI labels start
at 1. Changing the document or starting another analysis clears the result and
selection. Camera/style changes never alter the molecular graph.

Measurements follow click order. Distance uses two positions in Å. The angle
uses the second of three positions as its vertex. Signed dihedral uses the planes
ABC and BCD about B→C in [-180°,180°]. The model returns a value and unit on
success, or a reason on invalid, incomplete or degenerate geometry. Collapsed
distances at or below 1e-12 Å and undefined dihedral planes with normalized
cross-product magnitude at or below 1e-12 are rejected.

An explicit invalid CHEMLAB_WORKER path fails rather than choosing a fallback.
On timeout the worker is killed and busy remains true until process exit, preventing
an immediate retry from writing to the dying process.

## Phase 4 optional JSON Lines fields

For example, send one line:

```json
{"id":"ensemble-1","smiles":"CCCC","ensemble":{"count":20,"prune_rms":0.35,"optimize":true},"include_descriptors":true}
```

`molblock` can replace `smiles`. An empty `ensemble` object uses the defaults.
Count is an integer in [1,40], pruning is finite in [0,5] Å, and optimization is
boolean. Zero disables pruning. Unknown options, invalid types and simultaneous
single-conformer/ensemble requests fail. The ordinary response fields and
`include_conformer` remain available. Omitting the new flags does not generate
an ensemble or descriptors.

- `ensemble.requested/attempted/pruned/failed` are counts. `members` contains
  retained candidates in generation order, each with a local zero-based `id`,
  Phase 3 `geometry` including source indices/seed, and `energy`,
  `relative_energy`, `rank`. Rank starts at one. Missing numerical values are
  JSON null. An optimizer failure can retain coordinates with no energy.
  A sampled candidate reaching its iteration limit can retain a nonconverged energy.
- `comparison.rmsd[reference][target]` gives the symmetric heavy-atom RMSD (Å).
  `comparison.transforms[reference][target]` is a row-major rigid 4×4 transform
  multiplying the original target homogeneous column vector. Unavailable pairs
  are null. `definition` and `warnings` explain symmetry and time limits.
- `ensemble.sdf` contains consecutive V3000 SDF records for original retained
  geometries, with conformer ID, force field, status, energy, relative energy and
  rank. The C++ browser writes UTF-8 CSV with CRLF records, quoting as needed,
  invariant decimal points and empty cells for unavailable values. It includes
  conformer_id, reference_id, force_field, energy_kcal_mol, relative_energy_kcal_mol,
  rmsd_to_reference_angstrom, optimization and rank.
- A request for `include_descriptors: true` can be made by itself. Each descriptor
  row contains `value`, `unit`, `method` and `error`. On a local calculation
  failure the value is null and the error explains the missing result. RDKit
  computes these properties on an H-normalized graph without embedding.

| Field | Unit | RDKit calculation |
|---|---|---|
| formula | none | CalcMolFormula |
| molecular_weight | g/mol | Descriptors.MolWt, average atomic weights |
| exact_mass | Da | CalcExactMolWt, exact molecular mass |
| logp | dimensionless | Crippen.MolLogP, Wildman–Crippen |
| tpsa | Å² | CalcTPSA, default Ertl N/O contributions |
| hbd / hba | count | CalcNumHBD / CalcNumHBA |
| rotatable_bonds | count | CalcNumRotatableBonds, Strict |
| ring_count | count | CalcNumRings |
| fraction_csp3 | fraction | CalcFractionCSP3 |

See the [ensemble decision](ARCHITECTURE.md) for
sampling, force-field compatibility, alignment and cancellation limits.

## Phase 5 multi-seed protocol

Send a SMILES string or Molblock and a sampling object. For example:

    {"id":"s1","smiles":"CCCC","sampling":{"seed_count":4,"candidates_per_seed":5,"base_seed":42,"optimize":true,"prune_rms":0.35,"cluster_rms":0.5,"temperature":298.15}}

An empty object uses those settings except temperature, which defaults to null
(weighting off). Each batch dimension is a positive integer and the product is
at most 40. Both RMSD thresholds are in [0,5] angstrom. The nonnegative base
seed fits a signed 32-bit integer. With zero-based batch b and attempt j the
RDKit seed is (base_seed + 40*b + j) modulo 2^31. Each attempt is embedded
independently. Repeatability assumes the same graph, settings, RDKit/runtime
and enough wall time to finish. The single-ensemble and sampling options are
mutually exclusive.

Only sampling requests emit intermediate JSON Lines. Each carries the same id,
event="sampling_progress", attempted and total. Continue reading through the
single terminal response with ok. A successful ensemble has its usual members,
alignment and SDF plus ensemble.sampling, the report for this run. Candidate
records map seed and attempt to retained member ID or a pruning/failure outcome.
The report includes settings, RDKit version, history by batch, energy groups,
cluster assignments, representative comparisons, limitations and warnings.
JSON export writes this report without its embedded CSV. The UTF-8 CSV uses
section, field and value columns with indexed field paths.

## Phase 6 provenance and local storage

The controller requests include_provenance=true. Successful replies then carry
rdkit_version and provenance with Python/platform identity. Geometry requests
also include ETKDG preset parameters, seed/retry overrides, time budgets and
force-field preferences/optimizer settings. Existing requests remain supported.
The project store uses local JSON and emits loaded/saved/failed asynchronously.
Opening a saved file restores the cached response without sending a request.
An explicit sampling replay sends the recorded Molblock and sampling settings
and records a separate result. See native-project-format.md.

## Reaction request (r11)

Single JSON Lines request, using a separate controller and the same worker:

```json
{"id":"rx","reaction":{"reactants":[{"formula":"CaCO3","coefficient":1}],"products":[{"formula":"CaO","coefficient":1},{"formula":"CO2","coefficient":1}],"solve":true}}
```

Each side must contain at least one participant, at most 12 combined. A
participant supplies exactly one of formula or molblock and an integer
coefficient 1–2147483647. A formula accepts case-sensitive element symbols,
positive ASCII counts, nested parentheses, and an optional trailing charge
(`+`, `-`, `^2+`, etc.). Write `Fe^3+` for a single tripositive iron ion.
Unsupported hydrate dots, isotope prefixes, radicals and electron-only
participants produce a participant-specific invalid_reaction error.
A 256-character limit and 32-bit per-element counts bound formula parsing.
Structures use sanitized RDKit molecules and count graph hydrogens plus
atom hydrogen counts once. Isotopes contribute to their element total.

Success returns id, ok and reaction. Its rows contain element (or charge),
reactants, products and difference (products minus reactants), all counts as
decimal strings. balanced verifies the supplied coefficients. solution_status
is unchecked, unique, ambiguous or impossible. coefficients contains the
primitive positive integral solution in input order when it fits the editor;
solution_message explains limitations including larger exact solutions.
mapping has status none/valid/invalid, message and formed/broken/changed
arrays with mapped endpoints a,b and before/after bond orders (null for
absence). Explicit labels must appear once on each side, on the same element
and isotope. Mapped copies need their own entries with distinct labels.
Only bonds between explicitly corresponding atoms are compared. Balance
remains independently available when a mapping is absent or inconsistent.

## Rule-based reaction candidates (r12)

The dedicated reaction controller sends one operation per JSON Lines request.
A catalog request needs only the operation; generate also specifies the exact
rule version and the existing Phase 7 reactant records.

```json
{"id":"list","reaction_rules":{"operation":"catalog"}}
```

The catalog returns `reaction_rules.rules` entries with `id`, integer
`version`, Korean `name`, `requirements` and `explanation`. For generation
send `{operation:"generate",rule_id,version,reactants}` under the same key.
Each reactant uses `{coefficient,molblock}` or `{coefficient,formula}`.
Current rules require complete structural inputs with coefficient 1.
Responses echo the request ID and operation. A well-formed request returns
a status (ok, missing_structure, no_match or rejected), a message, truncated
and a candidate array. Malformed requests return a protocol error.

Each candidate contains all products (coefficient, mapped V2000 molblock,
map-free canonical isomeric smiles), reactant_maps in input atom order,
mapping_scope and the existing balance response. The latter checks the actual
candidate equation, including charge and mapped bond differences. A valid
mapped heavy-atom correspondence can still have partial scope because implicit
hydrogen transfers lack atom IDs. A preview exists only in memory. Apply saves
the product structures, corresponding reactant labels and the selected rule's
ID, version, name and mapping scope. Reading a saved project does not invoke
catalog lookup or candidate generation.

## Classroom simulator (r13)

An independent controller sends a JSON Lines request with id and simulation.
The simulation object selects presets, amounts or kinetics. An ok response
echoes the ID and nests the operation and results under simulation. Invalid
inputs return a worker error and leave the reaction draft editable.

An example request for the water benchmark:

```json
{"id":"water","simulation":{"operation":"amounts","reaction":{"reactants":[{"formula":"H2","coefficient":2},{"formula":"O2","coefficient":1}],"products":[{"formula":"H2O","coefficient":2}]},"amounts":[{"unit":"mol","value":3},{"unit":"mol","value":1}]}}
```

Use the same molblock participant representation as the equation balancer
for accepted product candidates. Amounts are ordered like the reactants.
Purity is a percentage; a measured product uses its product index and mol or g.
Results identify limiting reactants by zero-based index and report the molar
mass in g/mol used for conversion. Unsupported atomic weights leave mass
outputs unavailable. Gas calculations use K, atm and L.

```json
{"id":"curve","simulation":{"operation":"kinetics","model":"reversible","run_label":"비교 1","a0_m":0.2,"b0_m":0.8,"kf_s":0.1,"kr_s":0.3,"duration_s":20,"points":101}}
```

Concentrations are mol/L, duration is s, rate constants are inverse seconds,
and fluxes are mol/(L s). Optional arrhenius metadata specifies reference_k,
temperature_k, ea_forward_kj_mol and (for a reversible model) ea_reverse_kj_mol.
Curves are analytic samples across the requested time range. CSV exports
carry the run label, units and parameters. Native storage retains each run's
original inputs, calculated summaries and curve, independently of the worker.

For an ideal-gas projection, pass gas_reactant_indices and/or gas_product_indices
and select one marked reactant_index or product_index in gas. A reactant volume
uses its pure initial amount. A product volume uses its theoretical amount.
Gas assumptions and the basis accompany the result. Select the amount panel
to export its table; select the kinetic panel to export the reference and
current time series under one header. The native project format specifies
the saved draft, cached results and compatibility with the r12 reader.

## r14 chemistry worker extensions

Each request has an `id` and exactly one object named `depiction`, `exploration`
or `mechanism`. The reply echoes the ID and returns either `ok: true` with
that result object, or the existing structured error. Separate controller
instances isolate cancellation and results from the editor analysis worker.

- `depiction` takes a model snapshot with graph, exact V2000, revision, selected
  IDs and scope. The returned ID-keyed positions and wedge codes are applied
  in one undo step after a native revision and graph check. [Depiction contract](depiction.md).
- `exploration.operation=pubchem` accepts one of `query`, `smiles` or `molblock`. The desktop uses it for both submitted text and editor lookup. Its response carries at most five rows and a source or failure status. `offline_fallback` indicates a local search after disconnection. Existing `library` IPC remains available to older clients. Other operations cover isomer selection and structure assessment. Records include names, SMILES, formula, mass, data
  source and calculation method. [Search and assessment](exploration.md).
- `mechanism` accepts a curated trajectory or standard-state equilibrium
  calculation. Its v1 payload contains parameters, units and source information.
  [Examples and model equations](mechanisms.md).
- The existing `simulation` amounts request also accepts `recovery` with
  `product_index` and `percent` (0–100). The result includes expected isolated
  mol for that product. The theoretical amount and measured yield remain separate.

## Nuclear and particle requests

Send a single physics object alongside id. Supported operation families are nuclide*, decay* and particle*. For example, {"id":"c14","physics":{"operation":"nuclide","query":"C-14"}} returns the matching evaluated record under physics.selected, including Z, N, the state identifier, units in field names and the dataset version. {"id":"run1","physics":{"operation":"decaySingle","half_life_s":10,"duration_s":10,"amount":1000}} returns a time series with a final expected population of 500. A malformed or unknown operation returns a correlated error. Project restoration reads saved outputs locally.
