import {$, fmt, option, svg, tr} from "./dom.mjs";

const english = {
  annihilation: "Electron–positron annihilation", "annihilation-exchange": "Annihilation · photon exchange term",
  pair: "Two-photon pair production", muon: "Muon decay", beta: "Beta minus · quark vertex",
  betaplus: "Beta plus · quark vertex", pion: "Charged pion decay", scattering: "Electron–muon scattering",
  strong: "Different-flavor quark scattering"
};

export function particleAtlas({rows, diagrams}) {
  const select = $("particle"), process = $("particle-process");
  function renderParticle() {
    const entry = rows[select.value];
    $("antiparticle").disabled = entry.anti === entry.id;
    const evaluated = (value, plus, minus, unit) => value === null ? tr("No single evaluated value", "단일 평가값 없음") :
      fmt(value, 15) + " " + unit + (plus === null || minus === null ? "" :
        " (+" + fmt(plus, 15) + " / −" + fmt(Math.abs(minus), 15) + ")");
    const mass = evaluated(entry.mass_gev, entry.mass_plus, entry.mass_minus, "GeV/c²");
    const entries = [
      [tr("Particle", "입자"), entry.symbol + " · " + tr(entry.english, entry.name)],
      [tr("Spin", "스핀"), entry.spin + " ℏ"], [tr("Charge", "전하"), entry.charge + " e"],
      [tr("PDG mass", "PDG 질량"), mass], [tr("PDG Monte Carlo ID", "PDG 몬테카를로 ID"), entry.pdg_id],
      [tr("Mass classification", "질량 분류"), tr({"모형값": "Model value", "맛 상태": "Flavor state", "평가값": "Evaluated value"}[entry.mass_status], entry.mass_status)],
      [tr("Valence constituents", "원자가 구성"), entry.valence.map(id => rows[id].symbol).join(" + ") || "—"],
    ];
    if (entry.width_gev !== null) entries.push([tr("PDG decay width", "PDG 붕괴 폭"),
      evaluated(entry.width_gev, entry.width_plus, entry.width_minus, "GeV")]);
    $("particle-properties").replaceChildren(...entries.flatMap(([name, value]) => {
      const label = document.createElement("dt"), result = document.createElement("dd");
      label.textContent = name;
      result.textContent = value;
      return [label, result];
    }));
  }
  function renderProcess() {
    const diagram = diagrams[Number(process.value)];
    $("particle-diagram").replaceChildren(...diagram.lines.flatMap(line => {
      const a = diagram.nodes[line.start], b = diagram.nodes[line.end];
      return [svg("line", {class: line.virtual ? "series-b" : "series-a", x1: a.x * 500, x2: b.x * 500,
        y1: a.y * 260, y2: b.y * 260}),
      svg("text", {class: "tick", x: (a.x + b.x) * 250, y: (a.y + b.y) * 130 - 8,
        "text-anchor": "middle"}, rows[line.particle].symbol)];
    }), ...diagram.vertices.map(vertex => svg("circle", {cx: vertex.x * 500, cy: vertex.y * 260, r: 4, fill: "currentColor"})));
    const names = [tr("Charge", "전하"), tr("Baryon", "바리온 수"), tr("Lepton", "렙톤 수")];
    $("particle-balance").textContent = Object.values(diagram.balance).map((value, i) =>
      names[i] + " " + value.before + (value.conserved ? " = " : " ≠ ") + value.after).join(" · ");
  }
  $("antiparticle").onclick = () => { select.value = rows[select.value].anti; renderParticle(); };
  select.onchange = renderParticle;
  process.onchange = renderProcess;
  return () => {
    const particle = select.value || "e", index = process.value || "0";
    select.replaceChildren(...Object.values(rows).map(entry => option(entry.id, entry.symbol + " · " + tr(entry.english, entry.name))));
    process.replaceChildren(...diagrams.map((diagram, i) => option(i, tr(english[diagram.id], diagram.name))));
    select.value = particle;
    process.value = index;
    renderParticle();
    renderProcess();
  };
}
