export const emptyGraph = () => ({atoms: [], bonds: [], next_atom_id: 1, next_bond_id: 1});
const between = (value, min, max) => Number.isInteger(value) && value >= min && value <= max;
const field = (value, width) => String(value).padStart(width, " ");
const coord = value => field(value.toFixed(4), 10);
const units = {editor: "canvas", coordinates: "angstrom", energy: "kcal/mol", temperature: "K", angle: "degree"};
const object = value => value !== null && typeof value === "object" && !Array.isArray(value);
const isoDate = value => typeof value === "string" && /^\d{4}-\d\d-\d\dT/.test(value) && Number.isFinite(Date.parse(value));

export function validateGraph(graph, symbols) {
  if (!Array.isArray(graph?.atoms) || !Array.isArray(graph.bonds) ||
      graph.atoms.length > 999 || graph.bonds.length > 999 ||
      !between(graph.next_atom_id, 1, 1e9) || !between(graph.next_bond_id, 1, 1e9)) {
    throw Error("invalidGraph");
  }
  const atoms = new Set(), bonds = new Set(), pairs = new Set();
  for (const atom of graph.atoms) {
    if (!atom || !between(atom.id, 1, graph.next_atom_id - 1) || atoms.has(atom.id) ||
        !symbols.includes(atom.element) || !between(atom.charge, -4, 4) ||
        !between(Object.hasOwn(atom, "isotope") ? atom.isotope : 0, 0, 999) ||
        !between(Object.hasOwn(atom, "atomMap") ? atom.atomMap : 0, 0, 999) ||
        ![atom.x, atom.y].every(value => Number.isFinite(value) && coord(value).length === 10)) {
      throw Error("invalidGraph");
    }
    atoms.add(atom.id);
  }
  for (const bond of graph.bonds) {
    if (!bond || !between(bond.id, 1, graph.next_bond_id - 1) || bonds.has(bond.id) ||
        bond.from === bond.to || !atoms.has(bond.from) || !atoms.has(bond.to) ||
        !between(bond.order, 1, 3) || ![0, 1, 6].includes(bond.stereo) ||
        (bond.stereo && bond.order !== 1)) throw Error("invalidGraph");
    const pair = [bond.from, bond.to].sort().join("/");
    if (pairs.has(pair)) throw Error("invalidGraph");
    pairs.add(pair);
    bonds.add(bond.id);
  }
  return graph;
}

export function molblock(graph) {
  const {atoms, bonds} = graph;
  const indices = new Map(atoms.map((atom, i) => [atom.id, i + 1]));
  const rows = atoms.map(atom => {
    const positions = [atom.x, atom.y, 0].map(coord);
    if (positions.some(value => value.length > 10)) throw Error("invalidGraph");
    return positions.join("") + " " + atom.element.padEnd(3) +
      " 0  0  0  0  0  0  0  0  0" + field(atom.atomMap ?? 0, 3) + "  0  0";
  });
  const edges = bonds.map(bond => [
    indices.get(bond.from), indices.get(bond.to), bond.order, bond.stereo
  ].map(value => field(value, 3)).join("") + "  0  0  0");
  const properties = [];
  for (const [key, name] of [["charge", "CHG"], ["isotope", "ISO"]]) {
    const entries = atoms.flatMap((atom, i) => atom[key] ? [[i + 1, atom[key]]] : []);
    for (let i = 0; i < entries.length; i += 8) {
      const chunk = entries.slice(i, i + 8);
      properties.push("M  " + name + field(chunk.length, 3) +
        chunk.flat().map(value => field(value, 4)).join(""));
    }
  }
  return ["ChemLab editor structure", "  ChemLab          2D", "",
    field(atoms.length, 3) + field(bonds.length, 3) + "  0  0  0  0  0  0  0  0999 V2000",
    ...rows, ...edges, ...properties, "M  END", ""].join("\n");
}

// RDKit chooses a Kekulé form and writes chirality as directed single bonds.
export function depictedGraph(block, symbols) {
  const rows = block.split(/\r?\n/);
  if (!rows[3]?.endsWith("V2000")) throw Error("unsupportedGraph");
  const count = Number(rows[3].slice(0, 3)), links = Number(rows[3].slice(3, 6));
  const atoms = rows.slice(4, 4 + count).map((row, i) => ({
    id: i + 1, element: row.slice(31, 34).trim(), x: Number(row.slice(0, 10)) * 36,
    y: Number(row.slice(10, 20)) * 36, charge: 0, isotope: 0,
    atomMap: Number(row.slice(60, 63))
  }));
  const bonds = rows.slice(4 + count, 4 + count + links).map((row, i) => ({
    id: i + 1, from: Number(row.slice(0, 3)), to: Number(row.slice(3, 6)),
    order: Number(row.slice(6, 9)), stereo: Number(row.slice(9, 12))
  }));
  for (const row of rows.slice(4 + count + links)) {
    if (!row || row === "M  END") continue;
    const [, type, length, ...entries] = row.trim().split(/\s+/);
    const key = {CHG: "charge", ISO: "isotope"}[type];
    if (!key || entries.length !== Number(length) * 2) throw Error("unsupportedGraph");
    for (let i = 0; i < entries.length; i += 2) atoms[Number(entries[i]) - 1][key] = Number(entries[i + 1]);
  }
  return validateGraph({atoms, bonds, next_atom_id: count + 1, next_bond_id: links + 1}, symbols);
}

export function projectGraph(text, symbols) {
  const root = JSON.parse(text);
  const session = root?.session;
  const metadata = root?.metadata;
  const ws = session?.workspace;
  if (root?.format !== "ChemLab" || !between(root.schema_version, 1, 6) ||
      root.min_reader_version !== root.schema_version || !Array.isArray(session?.runs) ||
      !object(ws) || session.runs.length > 32 ||
      ((root.schema_version === 6) !== Object.hasOwn(session, "physics")) ||
      !metadata || typeof metadata.chemlab_version !== "string" || !metadata.chemlab_version ||
      !isoDate(metadata.created_utc) || !isoDate(metadata.modified_utc) || !Array.isArray(metadata.rdkit_versions) ||
      metadata.rdkit_versions.some(value => typeof value !== "string") || !object(metadata.units) ||
      Object.keys(metadata.units).length !== Object.keys(units).length ||
      !Object.entries(units).every(([key, value]) => metadata.units[key] === value) ||
      typeof ws.smiles !== "string" || typeof ws.aromatic !== "boolean" || typeof ws.viewer_open !== "boolean" ||
      !object(ws.view) || !between(ws.tab, 0, root.schema_version === 6 ? 5 : 4) ||
      !between(ws.active_run, -1, session.runs.length - 1)) throw Error("invalidProject");
  let count = 0;
  const remaining = [[root, 0]];
  while (remaining.length) {
    const [item, depth] = remaining.pop();
    if (++count > 1e6 || depth > 64) throw Error("invalidProject");
    if (item !== null && typeof item === "object") {
      for (const child of Object.values(item)) remaining.push([child, depth + 1]);
    }
  }
  return {
    graph: nativeGraph(validateGraph(session.graph, symbols)),
    graphOnly: Boolean(session.runs.length || Object.hasOwn(session, "physics") ||
      Object.hasOwn(session, "exploration") || Object.hasOwn(session, "mechanism") ||
      session.reaction?.reactants?.length || session.reaction?.products?.length ||
      session.reaction?.provenance || session.reaction?.simulation || ws.tab || ws.viewer_open ||
      ws.depiction_link || Object.keys(ws.view).length)
  };
}

function nativeGraph({atoms, bonds, next_atom_id, next_bond_id}) {
  return {atoms: atoms.map(({id, element, x, y, charge, isotope, atomMap}) => ({
    id, element, x, y, charge, ...(isotope ? {isotope} : {}), ...(atomMap ? {atomMap} : {})
  })), bonds: bonds.map(({id, from, to, order, stereo}) => ({id, from, to, order, stereo})),
  next_atom_id, next_bond_id};
}

export function nativeProject(graph, smiles = "", now = new Date().toISOString()) {
  return {format: "ChemLab", schema_version: 2, min_reader_version: 2,
    metadata: {chemlab_version: "Web Preview", created_utc: now, modified_utc: now, rdkit_versions: [],
      units},
    session: {graph: nativeGraph(graph), runs: [], reaction: {reactants: [], products: []}, workspace: {
      tab: 0, smiles, aromatic: false, viewer_open: false, view: {},
      active_run: -1, active_conformer: -1, reference_conformer: -1
    }}};
}
