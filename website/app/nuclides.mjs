import {$, fmt, option, svg, tr} from "./dom.mjs";

export function parseNuclides(text, {elements, nuclides: constants}) {
  const prefixes = ["m", "u", "n", "p", "f", "a", "z", "y"];
  const large = ["k", "M", "G", "T", "P", "E", "Z", "Y"];
  const units = {s: 1, m: 60, h: 3600, d: 86400, y: constants.year};
  prefixes.forEach((prefix, i) => { units[prefix + "s"] = 10 ** (-3 * (i + 1)); });
  large.forEach((prefix, i) => { units[prefix + "y"] = constants.year * 10 ** (3 * (i + 1)); });
  const rows = [];
  for (const line of text.split(/\r?\n/)) {
    if (!line || line.startsWith("#")) continue;
    const a = Number(line.slice(0, 3)), z = Number(line.slice(4, 7)), level = Number(line[7]);
    if (!z || line.slice(42, 54).trim() === "non-exist") continue;
    const [symbol, en, ko] = elements[z - 1];
    const state = line.slice(16, 17).trim();
    const value = field => {
      const clean = field.replace("#", "").trim();
      return clean && clean !== "non-exist" ? Number(clean) : null;
    };
    const half = line.slice(69, 78).trim(), unit = line.slice(78, 80).trim();
    const seconds = /^\d/.test(half) ? value(half) * units[unit] : null;
    const excess = line.slice(18, 31), mass = value(excess), sigma = value(line.slice(31, 42));
    const atomic = mass === null ? null : a + mass / (1000 * constants.uMeV);
    const electronicEV = 14.4381 * z ** 2.39 + 1.55468e-6 * z ** 5.35;
    const nucleus = atomic === null ? null : z === 1 && a === 1 ? constants.proton :
      atomic - z * constants.electron + electronicEV / (1e6 * constants.uMeV);
    const binding = nucleus === null ? null : (z * constants.proton + (a - z) * constants.neutron - nucleus) * constants.uMeV;
    rows.push({id: symbol + "-" + a + (state === "n" ? "m2" : state), a, z, n: a-z, level, symbol, en, ko,
      half, unit, seconds, stable: half === "stbl", halfError: line.slice(81, 88).trim(),
      excess: mass, sigma, estimated: excess.includes("#"), binding,
      branches: line.slice(119).trim(), spin: line.slice(88, 102).trim()});
  }
  return rows;
}

export function nuclideExplorer(catalog) {
  const results = $("nuclide-result"), search = $("nuclide-search"), chart = $("nuclide-chart");
  let rows = [], byId = new Map(), request = 0;
  function show() {
    const row = byId.get(results.value);
    const list = $("nuclide-properties");
    const button = $("nuclide-decay");
    button.disabled = !row?.seconds;
    list.replaceChildren();
    chart.replaceChildren();
    if (!row) return;
    const entries = [
      [tr("Protons / neutrons", "양성자 / 중성자"), row.z + " / " + row.n],
      [tr("Tabulated half-life", "표에 기록된 반감기"), row.stable ? tr("Stable", "안정") :
        [row.half, row.unit, row.halfError ? "(" + row.halfError + ")" : ""].filter(Boolean).join(" ") || "—"],
      [tr("Spin and parity", "스핀과 패리티"), row.spin || "—"],
      [tr("Mass excess", "질량 과잉"), row.excess === null ? "—" :
        fmt(row.excess, 15) + (row.sigma === null ? "" : " ± " + fmt(row.sigma, 15)) + " keV" +
        (row.estimated ? " · " + tr("estimated", "추정값") : "")],
      [tr("Calculated binding energy", "계산한 결합 에너지"), row.binding === null ? "—" : fmt(row.binding) + " MeV"],
      [tr("Listed branches", "표에 기록된 붕괴 분기"), row.branches || "—"],
    ];
    for (const [name, value] of entries) {
      const label = document.createElement("dt"), cell = document.createElement("dd");
      label.textContent = name;
      cell.textContent = value;
      list.append(label, cell);
    }
    const neighbors = rows.filter(item => Math.abs(item.n - row.n) <= 10 && Math.abs(item.z - row.z) <= 4 && (item.level === 0 || item.id === row.id));
    for (const item of neighbors) {
      const x = 42 + 20 * (item.n - row.n + 10), y = 14 + 19 * (row.z - item.z + 4);
      const block = svg("rect", {x, y, width: 18, height: 17, rx: 2,
        fill: item.id === row.id ? "var(--accent)" : item.stable ? "var(--warning)" : "var(--edge)"});
      block.append(svg("title", {}, item.id));
      chart.append(block);
    }
    chart.append(svg("text", {class: "tick", x: 440, y: 192}, "N →"),
      svg("text", {class: "tick", x: 20, y: 15}, "Z ↑"),
      svg("text", {class: "tick", x: 240, y: 192}, row.id));
  }
  function filter() {
    const term = search.value.toLowerCase().trim();
    const previous = results.value;
    const matches = rows.filter(row => [row.id, row.symbol, row.en, row.ko].some(str => str.toLowerCase() === term));
    results.replaceChildren(...matches.map(row => option(row.id, row.id)));
    if (matches.some(row => row.id === previous)) results.value = previous;
    results.disabled = !matches.length;
    show();
  }
  $("nuclide-file").onchange = async () => {
    const [file] = $("nuclide-file").files;
    if (!file) return;
    const id = ++request;
    try {
      if (file.size > 1000000) throw Error("size");
      const bytes = await file.arrayBuffer();
      const hash = Array.from(new Uint8Array(await crypto.subtle.digest("SHA-256", bytes)),
        byte => byte.toString(16).padStart(2, "0")).join("");
      if (hash !== catalog.nuclides.digest) throw Error("digest");
      if (id !== request) return;
      rows = parseNuclides(new TextDecoder().decode(bytes), catalog);
      byId = new Map(rows.map(row => [row.id, row]));
      search.disabled = false;
      $("nuclide-status").textContent = "NUBASE2020 · SHA-256 ✓ · " + rows.length;
      filter();
    } catch {
      if (id !== request) return;
      rows = [];
      byId.clear();
      search.disabled = true;
      filter();
      $("nuclide-status").textContent = tr("File does not match the pinned NUBASE2020 download.", "선택한 파일이 확인된 NUBASE2020 원본과 일치하지 않습니다.");
    }
  };
  $("nuclide-decay").onclick = () => {
    const value = byId.get(results.value)?.seconds;
    if (!value) return;
    $("half").value = value;
    $("decay-duration").value = Math.min(value * 4, 1e100);
    $("decay-form").requestSubmit();
  };
  search.oninput = filter;
  results.onchange = show;
  return show;
}
