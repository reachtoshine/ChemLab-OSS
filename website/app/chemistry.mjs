import {depictedGraph, molblock} from "./graph.mjs";

export function analyze(rdkit, input, dataset, depict = false) {
  if (!input.trim() || input.length > 32768) throw Error("invalidMolecule");
  const molecule = rdkit.get_mol(input, '{"removeHs":false,"parseName":false,"allowCXSMILES":false}');
  if (!molecule) throw Error("invalidMolecule");
  try {
    const data = JSON.parse(molecule.get_json());
    const [structure] = data.molecules;
    const atoms = structure.atoms.map(atom => ({...data.defaults.atom, ...atom}));
    if (!atoms.length || atoms.length > 120 || atoms.some(atom => !dataset.elements[atom.z - 1])) {
      throw Error("invalidMolecule");
    }
    const counts = new Map();
    const add = (symbol, count) => { if (count) counts.set(symbol, (counts.get(symbol) ?? 0) + count); };
    let charge = 0;
    for (const atom of atoms) {
      add(dataset.elements[atom.z - 1][0], 1);
      add("H", atom.impHs);
      charge += atom.chg;
    }
    const ordered = [...counts.keys()].sort();
    const hill = counts.has("C") ? ["C", "H", ...ordered.filter(symbol => !["C", "H"].includes(symbol))] : ordered;
    const formula = hill.filter(symbol => counts.has(symbol)).map(symbol => {
      const count = counts.get(symbol);
      return symbol + (count === 1 ? "" : count);
    }).join("") + (charge ? (charge > 0 ? "+" : "-") + (Math.abs(charge) === 1 ? "" : Math.abs(charge)) : "");
    const groups = [];
    for (const [id, name, pattern] of dataset.patterns) {
      const query = rdkit.get_qmol(pattern);
      if (!query) throw Error("invalidPattern");
      try {
        const sites = JSON.parse(molecule.get_substruct_matches(query));
        if (sites.length) groups.push({id, name, count: sites.length});
      } finally { query.delete(); }
    }
    const representation = structure.extensions?.find(extension => extension.name === "rdkitRepresentation");
    const aromatic = representation?.atomRings?.filter(ring => ring.every((atom, i) => {
      const next = ring[(i + 1) % ring.length];
      const index = structure.bonds.findIndex(bond => bond.atoms.includes(atom) && bond.atoms.includes(next));
      return representation.aromaticBonds?.includes(index);
    })).length ?? 0;
    if (aromatic) groups.push({id: "aromatic", name: "방향족 고리", count: aromatic});
    const smiles = molecule.get_smiles(), descriptors = JSON.parse(molecule.get_descriptors());
    const output = {smiles, formula, charge, counts: Object.fromEntries(counts), groups,
      version: rdkit.version(), descriptors};
    if (depict) {
      molecule.set_new_coords();
      try {
        if (atoms.some(atom => atom.nRad)) throw Error("unsupportedGraph");
        const graph = depictedGraph(molecule.get_v2Kmolblock(), dataset.elements.map(row => row[0]));
        const roundTrip = rdkit.get_mol(molblock(graph), '{"removeHs":false}');
        if (roundTrip) {
          try { if (smiles === roundTrip.get_smiles()) output.graph = graph; }
          finally { roundTrip.delete(); }
        }
      } catch {
        // Analysis remains usable when the native editor cannot represent the molecule.
      }
    }
    return output;
  } finally { molecule.delete(); }
}
