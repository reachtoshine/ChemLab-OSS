# Native ChemLab project schemas 1–5 (Windows r14)

A .chemlab file is a single UTF-8 JSON object containing an editor document
and its analysis history. The reader uses local file I/O, builds temporary
models to validate the entire session and commits a successful open in the UI.
It does not resolve external files, import code, deserialize executable objects,
or run chemistry. JSON/CSV scientific reports and SDF/XYZ coordinates remain
separate exports. An exported report alone lacks a complete editor workspace.

## Required envelope

- `format` is `"ChemLab"`. The r14 reader accepts matching
  `schema_version` and `min_reader_version` pairs 1/1 through 5/5.
  The writer selects 5/5 for the r14 features described below. Otherwise
  simulation state requires 4/4, accepted rule provenance requires 3/3,
  and other sessions use 2/2.
- metadata contains chemlab_version, created_utc, modified_utc (ISO 8601),
  rdkit_versions (distinct versions of cached runs), and units (editor canvas,
  3D angstrom, kcal/mol, kelvin, degrees).
- session.graph holds atoms, bonds, next_atom_id and next_bond_id. Atom IDs and
  positions survive deletions and serialization. Each bond uses atom IDs,
  bond order, a stable bond ID and the supported stereo code. Array order also
  matters: worker source indices map back to entries in the calculation graph.
- Atom records can also contain isotope (absolute mass number) and atomMap
  (explicit reaction mapping label). Each is an integer from 1 through 999;
  omission or zero means unspecified. Charge is a separate signed field.
- session.reaction contains reactants and products arrays (12 participants total).
  A participant stores a positive 32-bit integer coefficient and either formula
  (up to 256 characters) or both graph and molblock. The graph preserves native
  atom/bond IDs and exact canvas coordinates. The reader regenerates the
  V2000 text locally from the graph to check agreement with the stored text.
  Incomplete equations and unverified formula text can be saved as drafts.
  Conservation results are derived on explicit request. Workspace tab 2
  reopens the reaction page. A missing reaction defaults to empty lists.
- Accepting a template candidate adds `session.reaction.provenance` to its
  saved reactant and product structures. It contains nonblank strings
  `rule_id` and `name`, a positive 32-bit integer `version`, and
  `mapping_scope` equal to `partial` or `complete`. Each side must contain
  at least one structure, and every participant must carry its graph and
  matching Molblock. Opening the project restores the saved snapshots and
  rule metadata even when the rule is absent from the installed catalog.
  No template execution is needed. Candidate previews are transient.
- session.runs stores records in chronological insertion order. Each carries its
  graph, result, label, created_at and replay_of (-1 or an earlier run index).
  The result contains the successful scientific payload for that operation.
  Ensemble members include original coordinates and energies, IDs, atom mappings,
  force-field status and alignment matrices. Sampling records add candidate seeds,
  settings, cluster assignments, energy groups, convergence history and weights.
  Imported version strings describe the calculation that produced those values.
- session.workspace holds active_run, active_conformer, reference_conformer and
  presentation settings. The active run must refer to its matching editor graph.
  The saved viewer can use the cached geometry while the Python worker is absent.

## Reaction simulator (schema 4)

`session.reaction.simulation` stores the simulator draft and up to three
calculation records. It can coexist with the accepted rule provenance above.
An unused simulator has no saved state. Opening a project restores the
saved values and curves without asking the scientific worker to run again.

- `preset_id`, `amounts`, `measured`, `gas` and `kinetics` contain the
  editable controls. Number entry fields preserve their text (up to 64
  characters), including unfinished entries. Amounts are ordered by reactant,
  with unit `mol` or `g` and purity in percent. Measured yield selects a
  product. Gas markings are Boolean lists for each side, with a selected
  `side` (`reactant` or `product`) and zero-based `index`. An index of -1
  indicates no gas is marked. Temperatures use kelvin and pressure uses atm.
- `stoich_result` holds the submitted equation, numeric inputs, limiting
  indices, extent, consumed and remaining reactants, theoretical products
  and any measured yield or ideal-gas calculation. A gas record identifies
  the selected participant and uses its initial pure moles for a reactant
  or theoretical moles for a product. Missing molar masses and yields
  with zero theoretical product are JSON null.
- `kinetic_result` and `comparison` hold the current and pinned runs. Each
  stores its label, model, inputs, effective rate constants, summaries and
  2–1001 ordered samples. Each sample contains time in s, A/B concentrations
  in mol/L, and forward/reverse rates in mol/(L s). The first and last
  times correspond to zero and the requested duration. When both directions
  are stationary, the half-life is null. The equilibrium constant is null
  for an irreversible model or a zero reverse rate.
- Each completed record includes explicit units, assumptions, source text and
  CSV output. An empty object means that result is absent. The reader checks
  cached result shapes, bounds, units and selections before applying the session.
  `tests/fixtures/r13-simulation.chemlab` covers measured yield, product gas
  and two distinct kinetic records including a stationary case.

## Limits and evolution

The reader supports at most 32 MiB, 32 run records, nesting depth 64 and one
million structural items counted by the parser guard. Each editor graph supports
up to 999 atoms and 999 bonds; existing computation limits of 200 atoms including
hydrogen and 40 conformer attempts apply to the relevant results. Saves use
QSaveFile in the destination directory. A failed load or failed atomic save leaves
the current document and last committed file available.

Persisted graph and result numbers are JSON numbers. No coordinate formatting,
Molfile rounding or minimization is applied when saving the native graph or
reopening results. Regression checks compare native double values after a
Qt JSON round trip; exported Molblock/SDF precision is independent. Replaying
may produce different coordinates or energy across environments or time budgets.

Loading schema 1 adds empty reaction lists in memory. It leaves the original
file, native graph, cached results, coordinates and replay links intact until
the user saves. Schema 2 requires reader 2 so r10 cannot silently drop a
reaction when resaving. Schema 3 requires reader 3 so r11 cannot silently
drop an accepted rule's provenance when resaving. Schema 4 requires reader
4 to retain simulation state during a save. Schema 2 sessions open
without creating a rule record. Opening a project leaves its file intact.
`tests/fixtures/r10-butane.chemlab` covers schema 1 migration. The r11
fixtures preserve the two Windows package smoke captures (xenon and the
five-run sampling history) and the schema 2 output of the original r11
`mappedReactionFromSmiles` GUI test (isotope 13 and atom maps 7 and 8).
Future optional fields should have defined defaults. Unsupported
schema/minimum-reader versions and incompatible units are rejected before live
state changes. A format-breaking change needs an explicit migration that keeps
the original file intact. Undo stacks, pointers and worker process state are
transient.

## Chemistry workspaces in schema 5

`session.exploration` stores query and mode, library/isomer/assessment results,
selected rows, source and retrieval metadata, and bounded PNG structure previews.
`session.mechanism` stores the example, input drafts, current and reference
trajectories (101 points each), and the independent standard-state equilibrium
result. The validators check shapes, limits, units, concentration conservation
and selections before replacing the live workspace. Opening uses the stored
records and performs no network, depiction or RDKit calculation.

Workspace tabs 3 and 4 select molecular exploration and reaction steps. A
simulation draft may record an assumed isolated product yield under
`reaction.simulation.measured.assumed`; the numeric result and basis are in
`stoich_result.recovery`. Measured yield remains a separate field.

A verified cleanup keeps the original run and its input graph. When the
active drawing differs only by accepted depiction edits, `workspace.depiction_link`
holds SHA-256 over the compact Qt JSON array of the original and edited graphs.
On load, both the digest and connectivity must match. This detects accidental
inconsistency and does not authenticate externally edited files. Atom order,
IDs, isotope, charge, mapping, directed endpoints, bond order and which bonds
carry wedges are checked. Ordinary chemical edits detach the active run.

## Physics workspace, schema 6

The root schema_version and min_reader_version are both 6 for a project carrying session.physics. Chemistry-only sessions retain the earliest applicable reader version. Physics contains version (1), used, pro, the selected section (0–2), and nuclides, decay and particles objects. Each page captures its inputs and results. Changing sections preserves the molecular graph. Restore cancels pending physics work and reinstates saved data. Recalculation uses the installed dataset. The existing atomic file replacement, parser bounds, Unicode paths and old-schema readers apply.

## ChemLab 1.0 desktop preferences

The home page, theme, text scale, navigation density, inspector width and complexity preference belong to the local application profile. Project files retain their scientific workspace selection and complete saved advanced results in both modes. The recent list keeps up to ten local paths and small summaries from successful saves/opens. Renaming through the application moves the existing file in its directory and updates its recent entry. Forgetting a recent entry removes the cached summary as well.

The RC continues to use atomic manual saves. A failed write preserves the last committed file. A terminated process can lose newer in-memory edits. An automatic crash-recovery design would require separately owned drafts per open window, cleanup after successful saves and an explicit recovery choice. This release has no implicit recovery write to the primary file.
