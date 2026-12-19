import assert from "node:assert/strict";
import {readFileSync} from "node:fs";
import {spawnSync} from "node:child_process";
import {join} from "node:path";
import test from "node:test";
import initRDKit from "@rdkit/rdkit";
import {analyze} from "./app/chemistry.mjs";
import {measure} from "./app/geometry.mjs";
import {molblock, nativeProject, projectGraph} from "./app/graph.mjs";
import {parseNuclides} from "./app/nuclides.mjs";
import {balanceEquation, decay, kinetics, stoichiometry} from "./app/science.mjs";
import {releaseMetadata} from "./release-metadata.mjs";

const catalog = JSON.parse(readFileSync(join(process.env.CHEMLAB_WEB_BUILD ?? "build-website", "app/catalog.json"), "utf8"));
const python = spawnSync(process.env.CHEMLAB_PYTHON ?? "python", ["-m", "website.desktop_reference"], {encoding: "utf8"});
assert.equal(python.status, 0, python.stderr ?? python.error?.message);
const reference = JSON.parse(python.stdout);
const symbols = catalog.elements.map(row => row[0]);
const rdkit = await initRDKit();

function close(value, expected, tolerance = 1e-12) {
  assert.ok(Math.abs(value - expected) <= tolerance * Math.max(1, Math.abs(expected)), [value, expected].join(" vs "));
}
for (const [input, source] of Object.entries(reference.molecules)) {
  test("RDKit / desktop identity and descriptors: " + input, () => {
    const actual = analyze(rdkit, input, catalog, true);
    assert.equal(actual.formula, source.formula);
    assert.equal(actual.smiles, source.smiles);
    assert.ok(Math.abs(actual.descriptors.amw - source.mass) <= .00051);
    close(actual.descriptors.exactmw, source.exact, 1e-9);
    close(actual.descriptors.tpsa, source.tpsa, 1e-9);
    assert.deepEqual(Object.fromEntries(actual.groups.map(group => [group.id, group.count])), source.groups);
    if (actual.graph) {
      assert.equal(analyze(rdkit, molblock(actual.graph), catalog).smiles, source.smiles);
    } else {
      assert.match(input, /^\[Fe\+2\]$/, "Representative structures must retain editable identity");
    }
  });
}
test("invalid structures fail and the same RDKit instance recovers", () => {
  assert.throws(() => analyze(rdkit, "C(", catalog), /invalidMolecule/);
  assert.equal(analyze(rdkit, "O", catalog).formula, "H2O");
});
test("native graph export and rich-project import preserve the molecular graph", () => {
  const original = JSON.parse(readFileSync("tests/fixtures/r11-xenon.chemlab", "utf8"));
  const opened = projectGraph(JSON.stringify(original), symbols);
  assert.equal(opened.graphOnly, true);
  assert.equal(opened.graph.atoms[0].element, "Xe");
  assert.deepEqual(projectGraph(JSON.stringify(nativeProject(opened.graph)), symbols), {graph: opened.graph, graphOnly: false});
  original.session.graph.atoms[0].id = original.session.graph.next_atom_id;
  assert.throws(() => projectGraph(JSON.stringify(original), symbols), /invalidGraph/);
  const browserFixture = JSON.parse(readFileSync("tests/fixtures/web-ethanol.chemlab", "utf8"));
  const fresh = analyze(rdkit, "CCO", catalog, true);
  const exported = JSON.stringify(nativeProject(fresh.graph, fresh.smiles, browserFixture.metadata.created_utc));
  assert.deepEqual(browserFixture, JSON.parse(exported));
});
test("balancing uses the desktop's exact minimal coefficients", () => {
  for (const [left, right, expected] of reference.equations) {
    assert.deepEqual(balanceEquation(left, right, symbols), expected);
  }
  assert.throws(() => balanceEquation(["H2"], ["H2O"], symbols), /unbalancedEquation/);
  assert.throws(() => balanceEquation(["C", "O2"], ["CO", "CO2"], symbols), /ambiguousEquation/);
  assert.throws(() => balanceEquation(["Na^2+"], ["Na+"], symbols), /unbalancedEquation/);
});
test("reaction extent, limiting reagent, and theoretical product agree with desktop", () => {
  const result = stoichiometry([2, 1, 2], [3, 1]);
  assert.deepEqual(result.limiting, reference.yields.limiting_indices);
  close(result.extent, reference.yields.extent_mol);
  close(result.yields[0], reference.yields.products[0].theoretical_mol);
});
test("reversible, irreversible, stationary and near-zero kinetics agree with desktop", () => {
  for (const [[a0, b0, forward, reverse, duration], half, eq, samples] of reference.rates) {
    const actual = kinetics({a0, b0, forward, reverse, duration});
    if (half === null) assert.equal(actual.halfLife, null); else close(actual.halfLife, half);
    if (eq === null) assert.equal(actual.equilibrium, null); else close(actual.equilibrium, eq);
    for (const [i, row] of actual.samples.entries()) {
      row.forEach((value, j) => close(value, samples[i][j]));
      close(row[1] + row[2], a0 + b0);
    }
  }
});
test("single-nuclide decay agrees with desktop activity and population", () => {
  for (const [[initial, half, duration], expected] of reference.decays) {
    const actual = decay(initial, half, duration);
    close(actual.samples.at(-1)[1], expected.population);
    close(actual.activity, expected.activity_bq);
    close(actual.samples.at(-1)[1] + actual.samples.at(-1)[2], initial);
  }
});
test("3D reference geometry follows native measurement conventions", () => {
  const a = [0, 1, 0], b = [0, 0, 0], c = [1, 0, 0], d = [1, 0, 1];
  assert.deepEqual(measure([a, b]), {value: 1, unit: "Å"});
  assert.deepEqual(measure([a, b, c]), {value: 90, unit: "°"});
  assert.deepEqual(measure([a, b, c, d]), {value: 90, unit: "°"});
  assert.throws(() => measure([a, b, c, [2, 0, 0]]), /invalidMeasurement/);
  for (const example of catalog.geometry.examples) {
    assert.ok(example.members.length);
    assert.ok(example.members.every(member => member.points.length === example.atoms.length));
  }
});
test("the particle table and diagrams match the desktop engine output", () => {
  assert.deepEqual(catalog.particles.rows, reference.particles);
  assert.deepEqual(catalog.particles.diagrams, reference.diagrams);
  assert.ok(catalog.particles.diagrams.every(diagram =>
    Object.values(diagram.balance).every(quantity => quantity.conserved)));
});
test("local NUBASE import matches desktop evaluated rows and binding energy", {skip: !reference.nuclides.size}, () => {
  const records = parseNuclides(readFileSync("engines/nuclear/nubase2020.txt", "utf8"), catalog);
  assert.equal(records.length, reference.nuclides.size);
  for (const row of reference.nuclides.examples) {
    const actual = records.find(item => item.id === row.id);
    assert.equal(actual.seconds, row.half_life_s);
    assert.equal(actual.excess, row.mass_excess_kev);
    assert.equal(actual.sigma, row.mass_sigma_kev);
    assert.equal(actual.stable, row.stable);
    // Different libm pow implementations can amplify rounding in mass subtraction.
    close(actual.binding, row.binding_mev, 1e-9);
  }
});
test("download metadata exposes only stable releases with a verified asset set", () => {
  const rc = {tag_name: "v1.0.0-rc.2", draft: false, prerelease: true, assets: []};
  const tag = "v1.0.0";
  const asset = name => ({name, size: 10, digest: "sha256:" + "a".repeat(64),
    browser_download_url: "https://github.com/reachtoshine/ChemLab-OSS/releases/download/" + tag + "/" + name});
  const stable = {tag_name: tag, draft: false, prerelease: false, assets: [
    asset("ChemLab-1.0.0-win-x64-setup.exe"), asset("ChemLab-1.0.0-win-x64-portable.zip"), asset("SHA256SUMS")
  ]};
  assert.equal(releaseMetadata([rc]).assets, null);
  assert.equal(releaseMetadata([{...stable, draft: true}, rc]).source, rc.tag_name);
  assert.equal(releaseMetadata([{...stable, assets: stable.assets.slice(1)}, rc]).assets, null);
  assert.equal(releaseMetadata([stable, rc]).assets.installer.bytes, 10);
});
