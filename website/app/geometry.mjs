import {$, fmt, handleError, option, svg, tr} from "./dom.mjs";

const delta = (a, b) => a.map((value, i) => value - b[i]);
const cross = ([x, y, z], [a, b, c]) => [y*c - z*b, z*a - x*c, x*b - y*a];
const dot = (a, b) => a.reduce((sum, value, i) => sum + value*b[i], 0);
function unit(vector) {
  const size = Math.hypot(...vector);
  if (!Number.isFinite(size) || size <= 1e-12) throw Error("invalidMeasurement");
  return vector.map(value => value / size);
}

export function measure(points) {
  const [a, b, c, d] = points;
  const ab = delta(b, a), length = Math.hypot(...ab);
  if (points.length === 2) {
    unit(ab);
    return {value: length, unit: "Å"};
  }
  const first = unit(ab), middle = unit(delta(c, b));
  if (points.length === 3) {
    return {value: Math.atan2(Math.hypot(...cross(first, middle)), -dot(first, middle)) * 180 / Math.PI, unit: "°"};
  }
  const last = unit(delta(d, c)), n1 = unit(cross(first, middle)), n2 = unit(cross(middle, last));
  return {value: Math.atan2(dot(cross(n1, n2), middle), dot(n1, n2)) * 180 / Math.PI, unit: "°"};
}

export function geometryViewer(geometry) {
  const viewport = $("geometry-view"), examples = $("geometry-example"), members = $("geometry-member");
  const selection = [];
  let yaw = -.38, pitch = .37, last, dragging = false;
  function updateOptions() {
    selection.length = 0;
    const current = geometry.examples[Number(examples.value)];
    members.replaceChildren(...current.members.map((member, i) =>
      option(i, (i + 1) + " · " + fmt(member.energy) + " kcal/mol")));
    render();
  }
  function render(focus) {
    const current = geometry.examples[Number(examples.value)];
    const member = current.members[Number(members.value)];
    const mean = [0, 1, 2].map(axis => member.points.reduce((acc, point) => acc + point[axis], 0) / member.points.length);
    const scale = 115 / Math.max(...member.points.map(point => Math.hypot(...delta(point, mean))));
    const coordinates = member.points.map((point, i) => {
      const [x, y, z] = delta(point, mean);
      const x2 = x * Math.cos(yaw) + z * Math.sin(yaw), z2 = z * Math.cos(yaw) - x * Math.sin(yaw);
      return {i, x: 250 + x2 * scale, y: 170 - (y * Math.cos(pitch) - z2 * Math.sin(pitch)) * scale,
        z: y * Math.sin(pitch) + z2 * Math.cos(pitch)};
    });
    const drawing = document.createDocumentFragment();
    for (const [a, b] of current.bonds) {
      drawing.append(svg("line", {class: "bond", x1: coordinates[a].x, y1: coordinates[a].y,
        x2: coordinates[b].x, y2: coordinates[b].y}));
    }
    for (const {i, x, y} of [...coordinates].sort((a, b) => a.z - b.z)) {
      const node = svg("g", {class: "atom", transform: "translate(" + x + " " + y + ")", "data-index": i,
        role: "button", tabindex: 0, "aria-label": current.atoms[i] + " " + (i + 1),
        "aria-pressed": selection.includes(i)});
      node.append(svg("circle", {r: current.atoms[i] === "H" ? 10 : 15}),
        svg("text", {"text-anchor": "middle", "dominant-baseline": "central", "font-size": 11}, current.atoms[i]));
      drawing.append(node);
    }
    viewport.replaceChildren(drawing);
    if (focus !== undefined) viewport.querySelector('[data-index="' + focus + '"]')?.focus();
    $("energy").textContent = tr("MMFF94 energy", "MMFF94 에너지") + " " + fmt(member.energy) + " kcal/mol · ΔE " +
      fmt(member.energy - current.members[0].energy) + " kcal/mol";
    $("geometry-source").textContent = "RDKit " + geometry.version + " · " + geometry.model + " · seed " + geometry.seed;
    $("measurement").textContent = "—";
    if (selection.length >= 2) {
      try {
        const {value, unit: unitLabel} = measure(selection.map(i => member.points[i]));
        $("measurement").textContent = selection.map(i => current.atoms[i] + (i + 1)).join(" / ") +
          " · " + fmt(value, 6) + " " + unitLabel;
      } catch (error) { handleError(error); }
    }
  }
  function pick(event, focus = false) {
    const node = event.target.closest("[data-index]");
    if (!node) return;
    const index = Number(node.dataset.index), saved = selection.indexOf(index);
    if (saved >= 0) selection.splice(saved, 1);
    else {
      if (selection.length >= 4) selection.shift();
      selection.push(index);
    }
    render(focus ? index : undefined);
  }
  viewport.addEventListener("pointerdown", event => {
    if (event.button !== 0) return;
    last = [event.clientX, event.clientY];
    dragging = false;
  });
  viewport.addEventListener("pointermove", event => {
    if (!last || !event.buttons) return;
    const x = event.clientX - last[0], y = event.clientY - last[1];
    if (!dragging && Math.hypot(x, y) < 4) return;
    if (!viewport.hasPointerCapture(event.pointerId)) viewport.setPointerCapture(event.pointerId);
    dragging = true;
    yaw += x / 90;
    pitch += y / 90;
    last = [event.clientX, event.clientY];
    render();
  });
  for (const type of ["pointerup", "pointercancel"]) viewport.addEventListener(type, () => { last = undefined; });
  viewport.addEventListener("click", event => { if (!dragging) pick(event); });
  viewport.addEventListener("keydown", event => {
    const offsets = {ArrowLeft: [-.12, 0], ArrowRight: [.12, 0], ArrowUp: [0, -.12], ArrowDown: [0, .12]};
    if (offsets[event.key]) {
      event.preventDefault();
      const [x, y] = offsets[event.key];
      yaw += x;
      pitch += y;
      const node = event.target.closest("[data-index]");
      render(node ? Number(node.dataset.index) : undefined);
    } else if (["Enter", " "].includes(event.key)) {
      event.preventDefault();
      pick(event, true);
    }
  });
  examples.onchange = updateOptions;
  members.onchange = () => render();
  examples.replaceChildren(...geometry.examples.map((item, i) => option(i, item.smiles)));
  updateOptions();
  return render;
}
