import {$, all, errorText, fmt, handleError, language, storage, svg, tr} from "./dom.mjs";
import {editor} from "./editor.mjs";
import {geometryViewer} from "./geometry.mjs";
import {nuclideExplorer} from "./nuclides.mjs";
import {particleAtlas} from "./particles.mjs";
import {balanceEquation, decay, kinetics, stoichiometry} from "./science.mjs";

const root = document.documentElement;
const pages = all("[data-page]");
const query = new URLSearchParams(location.search);
root.dataset.theme = storage("theme") ?? (matchMedia("(prefers-color-scheme: light)").matches ? "light" : "dark");
$("theme").setAttribute("aria-pressed", root.dataset.theme === "light");
let catalog, molecule, redrawGeometry, redrawParticles, redrawNuclides;

function switchPage(id, focus = true) {
  const active = pages.find(button => button.dataset.page === id) ?? pages[0];
  for (const button of pages) {
    if (button === active) button.setAttribute("aria-current", "page");
    else button.removeAttribute("aria-current");
    $(button.dataset.page).hidden = button !== active;
  }
  if (focus) $("workspace").focus();
}
for (const button of pages) button.onclick = () => switchPage(button.dataset.page);
function mode(pro) {
  root.dataset.mode = pro ? "pro" : "basic";
  $("basic").setAttribute("aria-pressed", !pro);
  $("pro").setAttribute("aria-pressed", pro);
  storage("mode", root.dataset.mode);
}
$("basic").onclick = () => mode(false);
$("pro").onclick = () => mode(true);
mode(storage("mode") === "pro");
$("theme").onclick = () => {
  root.dataset.theme = root.dataset.theme === "dark" ? "light" : "dark";
  $("theme").setAttribute("aria-pressed", root.dataset.theme === "light");
  storage("theme", root.dataset.theme);
};
$("search").onclick = () => { $("global").showModal(); $("global-query").focus(); };
$("help").onclick = () => $("tour").showModal();
$("tour").addEventListener("close", () => storage("tour", "seen"));

function translate(ko) {
  root.lang = ko ? "ko" : "en";
  $("language").textContent = ko ? "English" : "한국어";
  for (const item of all("[data-ko]")) {
    item.dataset.en ??= item.textContent;
    item.textContent = ko ? item.dataset.ko : item.dataset.en;
  }
  for (const item of all("[data-ko-label]")) {
    item.dataset.enLabel ??= item.getAttribute("aria-label");
    item.setAttribute("aria-label", ko ? item.dataset.koLabel : item.dataset.enLabel);
    if (item.hasAttribute("title")) item.title = item.getAttribute("aria-label");
  }
  molecule?.localize();
  redrawGeometry?.();
  redrawParticles?.();
  redrawNuclides?.();
  if (catalog) updateCatalog();
  runForms();
}
$("language").onclick = () => {
  translate(language() !== "ko");
  storage("language", language());
};

const val = id => $(id).valueAsNumber;
function graphPlot(id, samples) {
  const canvas = $(id), xEnd = samples.at(-1)[0];
  const max = Math.max(...samples.map(row => Math.max(row[1], row[2]))) || 1;
  const [x, y, width, height] = [70, 12, 407, 160];
  const axes = svg("path", {d: "M" + x + " " + y + "v" + height + "h" + width, class: "axis", fill: "none"});
  const points = i => samples.map(row => (x + width * row[0] / xEnd) + "," + (y + height * (1 - row[i] / max))).join(" ");
  canvas.replaceChildren(axes, svg("text", {x: x - 7, y: y + 5, "text-anchor": "end", class: "tick"}, fmt(max, 4)),
    svg("text", {x, y: 195, class: "tick"}, "0 s"),
    svg("text", {x: x + width, y: 195, class: "tick", "text-anchor": "end"}, fmt(xEnd, 4) + " s"),
    svg("polyline", {points: points(1), class: "series-a"}), svg("polyline", {points: points(2), class: "series-b"}));
}
const fields = value => value.split(/\s*,\s*/).map(item => item.trim());
function bind(form, output, execute) {
  $(form).onsubmit = event => {
    event?.preventDefault();
    try { execute(); }
    catch (error) {
      $(output).textContent = errorText(error.message);
      $(output).setAttribute("data-level", "error");
    }
  };
}
function output(id, text) {
  $(id).textContent = text;
  $(id).removeAttribute("data-level");
}
bind("equation-form", "equation-result", () => {
  if (!catalog) throw Error("catalogUnavailable");
  const left = fields($("reactants").value), right = fields($("products").value);
  const result = balanceEquation(left, right, catalog.elements.map(row => row[0]));
  const terms = [...left, ...right].map((item, i) => (result[i] === 1 ? "" : result[i] + " ") + item);
  const equation = terms.slice(0, left.length).join(" + ") + " → " + terms.slice(left.length).join(" + ");
  let text = equation + "\n" + tr("Atoms and charge conserved.", "원자와 전하가 보존됩니다.");
  if ($("amounts").value.trim()) {
    const amounts = fields($("amounts").value);
    if (amounts.length !== left.length || amounts.some(item => !/^\+?(?:\d+(?:\.\d*)?|\.\d+)(?:e[+-]?\d+)?$/i.test(item))) {
      throw Error("invalidNumber");
    }
    const yieldInfo = stoichiometry(result, amounts.map(Number));
    text += "\n" + tr("Limiting reactants", "한계 반응물") + " · " + yieldInfo.limiting.map(i => left[i]).join(", ");
    text += "\n" + tr("Theoretical products", "이론 생성량") + " · " + right.map((item, i) => fmt(yieldInfo.yields[i]) + " mol " + item).join(", ");
  }
  output("equation-result", text);
});
bind("kinetic-form", "kinetic-result", () => {
  $("kinetic-plot").replaceChildren();
  const result = kinetics(Object.fromEntries(["a0", "b0", "forward", "reverse", "duration"].map(id => [id, val(id)])));
  graphPlot("kinetic-plot", result.samples);
  const [, a, b] = result.samples.at(-1);
  output("kinetic-result", "A " + fmt(a) + " mol/L · B " + fmt(b) + " mol/L · " +
    (val("reverse") ? tr("Relaxation half-time", "평형 접근 반감기") : tr("Half-life", "반감기")) +
    " " + fmt(result.halfLife) + (result.halfLife === null ? "" : " s") +
    (result.equilibrium === null ? "" : " · K = " + fmt(result.equilibrium)));
});
bind("decay-form", "decay-result", () => {
  $("decay-plot").replaceChildren();
  const result = decay(val("n0"), val("half"), val("decay-duration"));
  graphPlot("decay-plot", result.samples);
  output("decay-result", tr("Remaining", "잔존 기대값") + " " + fmt(result.samples.at(-1)[1]) +
    " · " + tr("Activity", "방사능") + " " + fmt(result.activity) + " Bq");
});
function runForms() {
  if (catalog) $("equation-form").onsubmit();
  $("kinetic-form").onsubmit();
  $("decay-form").onsubmit();
}

function resultRow(text, action) {
  const li = document.createElement("li");
  if (!action) { li.textContent = text; return li; }
  const button = document.createElement("button");
  button.type = "button";
  button.textContent = text;
  button.onclick = action;
  li.append(button);
  return li;
}
const match = (items, search) => items.some(item => String(item).toLowerCase().includes(search.trim().toLowerCase()));
function openCompound(smiles) {
  if ($("global").open) $("global").close();
  switchPage("molecule");
  molecule.importSmiles(smiles);
}
function compounds(filter, limit) {
  return (catalog?.compounds ?? []).filter(row => match(row, filter)).slice(0, limit).map(
    ([id, ko, en, , smiles]) => resultRow(tr(en, ko) + " · " + smiles + " · CID " + id, () => openCompound(smiles)));
}
function globalSearch() {
  const search = $("global-query").value;
  const workspaceItems = pages.filter(button => match([button.title, button.dataset.enLabel, button.dataset.koLabel], search))
    .map(button => resultRow(button.title, () => { $("global").close(); switchPage(button.dataset.page); }));
  $("global-results").replaceChildren(...workspaceItems, ...compounds(search, 8));
}
function updateCatalog() {
  const name = $("element-search").value;
  $("elements").replaceChildren(...catalog.elements.map(([symbol, en, ko], i) => [i + 1, symbol, en, ko])
    .filter(row => match(row, name)).map(([z, symbol, en, ko]) => resultRow(z + " · " + symbol + " · " + tr(en, ko))));
  $("compounds").replaceChildren(...compounds($("compound-search").value));
  globalSearch();
}
$("global-query").oninput = globalSearch;
$("element-search").oninput = () => { if (catalog) updateCatalog(); };
$("compound-search").oninput = () => { if (catalog) updateCatalog(); };

$("pubchem").onsubmit = async event => {
  event.preventDefault();
  const container = $("pubchem-result"), button = event.submitter;
  const name = $("compound-query").value.trim();
  if (!name || !molecule) return;
  const kind = /^\d+$/.test(name) ? "cid" : "name";
  if (button) button.disabled = true;
  container.textContent = tr("Querying PubChem…", "PubChem 검색 중…");
  try {
    const url = "https://pubchem.ncbi.nlm.nih.gov/rest/pug/compound/" + kind + "/" +
      encodeURIComponent(name) + "/property/SMILES,Title/JSON";
    const response = await fetch(url, {signal: AbortSignal.timeout(10000), credentials: "omit"});
    if (response.status === 404) throw Error("noCompound");
    if (!response.ok) throw Error("networkError");
    const record = (await response.json()).PropertyTable?.Properties?.[0];
    const smiles = record?.SMILES ?? record?.IsomericSMILES;
    if (!smiles || !Number.isSafeInteger(record.CID)) throw Error("noCompound");
    const source = document.createElement("a");
    source.href = "https://pubchem.ncbi.nlm.nih.gov/compound/" + record.CID;
    source.textContent = "PubChem CID " + record.CID;
    const item = resultRow((record.Title ?? record.CID) + " · " + smiles, () => openCompound(smiles));
    const list = document.createElement("ul");
    list.className = "catalog";
    list.append(item);
    container.replaceChildren(source, list);
  } catch (error) {
    container.textContent = errorText(error.message === "noCompound" ? "noCompound" : "networkError");
  } finally { if (button) button.disabled = false; }
};

try {
  const response = await fetch("./catalog.json");
  if (!response.ok) throw Error("catalogUnavailable");
  catalog = await response.json();
  molecule = editor(catalog);
  redrawGeometry = geometryViewer(catalog.geometry);
  redrawParticles = particleAtlas(catalog.particles);
  redrawNuclides = nuclideExplorer(catalog);
} catch { handleError(Error("catalogUnavailable")); }
translate((query.get("lang") ?? storage("language")) === "ko");
if (query.has("workspace")) switchPage(query.get("workspace"), false);
if (!storage("tour") && !query.has("workspace")) $("tour").showModal();
