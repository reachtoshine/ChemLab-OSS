import {emptyGraph, molblock, nativeProject, projectGraph, validateGraph} from "./graph.mjs";
import {$, all, fmt, handleError, option, status, storage, svg, tr} from "./dom.mjs";

function download(name, text) {
  const url = URL.createObjectURL(new Blob([text], {type: "application/octet-stream"}));
  const link = document.createElement("a");
  link.href = url;
  link.download = name;
  link.click();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
}

export function editor(catalog) {
  const canvas = $("drawing");
  const symbols = catalog.elements.map(row => row[0]);
  const undo = [], redo = [];
  let graph = emptyGraph(), selected, tool = "select", result, revision = 0, drag;
  let view = [-280, -190, 560, 380], task = 0, worker, request, queued;

  function setView(box) {
    view = box;
    canvas.setAttribute("viewBox", view.join(" "));
  }
  function fit() {
    if (!graph.atoms.length) { setView([-280, -190, 560, 380]); return; }
    const xs = graph.atoms.map(atom => atom.x), ys = graph.atoms.map(atom => atom.y);
    const width = Math.max(320, Math.max(...xs) - Math.min(...xs) + 70);
    const height = Math.max(230, Math.max(...ys) - Math.min(...ys) + 70);
    setView([(Math.max(...xs) + Math.min(...xs) - width) / 2,
      (Math.max(...ys) + Math.min(...ys) - height) / 2, width, height]);
  }
  function renderResult() {
    const d = result?.descriptors;
    const parts = result?.formula.match(/[A-Z][a-z]?|\d+|[+-]\d*/g) ?? ["—"];
    $("formula").replaceChildren(...parts.map(part => {
      if (!/^[\d+-]/.test(part)) return part;
      const label = document.createElement(/^\d/.test(part) ? "sub" : "sup");
      label.textContent = part;
      return label;
    }));
    $("mass").textContent = d ? fmt(d.amw, 8) + " g/mol" : "—";
    $("canonical").textContent = result?.smiles ?? "—";
    $("groups").textContent = result?.groups.map(group =>
      tr(group.id === "aromatic" ? "aromatic ring" : group.id, group.name) + " × " + group.count
    ).join(", ") || (result ? tr("None matched", "일치 항목 없음") : "—");
    $("exact").textContent = d ? fmt(d.exactmw, 8) + " Da" : "—";
    $("tpsa").textContent = d ? fmt(d.tpsa) + " Å²" : "—";
    $("logp").textContent = d ? fmt(d.CrippenClogP) : "—";
    $("engine").textContent = "RDKit" + (result ? " " + result.version : "");
  }
  function render(focusId) {
    const items = new Map(graph.atoms.map(atom => [atom.id, atom]));
    const fragment = document.createDocumentFragment();
    for (const bond of graph.bonds) {
      const a = items.get(bond.from), b = items.get(bond.to);
      const length = Math.hypot(b.x - a.x, b.y - a.y) || 1;
      const dx = (b.y - a.y) / length, dy = (a.x - b.x) / length;
      if (bond.stereo === 1) {
        fragment.append(svg("polygon", {points: [a.x + "," + a.y, (b.x + dx * 6) + "," + (b.y + dy * 6),
          (b.x - dx * 6) + "," + (b.y - dy * 6)].join(" "), fill: "currentColor"}));
      } else if (bond.stereo === 6) {
        for (let i = 1; i <= 8; i++) {
          const t = i / 8, x = a.x + (b.x - a.x) * t, y = a.y + (b.y - a.y) * t;
          fragment.append(svg("line", {class: "bond", x1: x - dx * t * 6, y1: y - dy * t * 6,
            x2: x + dx * t * 6, y2: y + dy * t * 6}));
        }
      } else {
        for (let i = 0; i < bond.order; i++) {
          const offset = (i - (bond.order - 1) / 2) * 4;
          fragment.append(svg("line", {class: "bond", x1: a.x + dx * offset, y1: a.y + dy * offset,
            x2: b.x + dx * offset, y2: b.y + dy * offset}));
        }
      }
      fragment.append(svg("line", {class: "bond-hit", "data-bond": bond.id, x1: a.x, y1: a.y, x2: b.x, y2: b.y,
        tabindex: 0, role: "button", "aria-label": tr("Bond ", "결합 ") + bond.id}));
    }
    for (const atom of graph.atoms) {
      const label = (atom.isotope || "") + atom.element + (atom.charge ?
        (Math.abs(atom.charge) === 1 ? "" : Math.abs(atom.charge)) + (atom.charge > 0 ? "+" : "−") : "");
      const node = svg("g", {class: "atom", "data-atom": atom.id, tabindex: 0, role: "button",
        "aria-label": label + " " + atom.id, "aria-pressed": selected === atom.id,
        transform: "translate(" + atom.x + " " + atom.y + ")"});
      node.append(svg("circle", {r: Math.max(10, label.length * 3 + 2)}));
      node.append(svg("text", {"text-anchor": "middle", "dominant-baseline": "central", "font-size": 12}, label));
      fragment.append(node);
    }
    canvas.replaceChildren(fragment);
    if (focusId) canvas.querySelector('[data-atom="' + focusId + '"]')?.focus();
    const active = items.get(selected);
    $("atom-inspector").hidden = !active;
    if (active) {
      $("charge").value = active.charge;
      $("isotope").value = active.isotope ?? 0;
    }
    $("undo").disabled = !undo.length;
    $("redo").disabled = !redo.length;
    $("save").disabled = !graph.atoms.length;
    $("analyze").disabled = !graph.atoms.length;
    $("cleanup").disabled = !graph.atoms.length;
    $("mol-export").disabled = !graph.atoms.length;
    renderResult();
  }
  function update(next, previous = graph) {
    validateGraph(next, symbols);
    if (undo.length === 40) undo.shift();
    undo.push(previous);
    redo.length = 0;
    restore(next);
  }
  function restore(next) {
    graph = next;
    revision++;
    result = undefined;
    render();
  }
  function moveHistory(from, to) {
    if (!from.length) return;
    to.push(graph);
    restore(from.pop());
  }
  function selectTool(name) {
    tool = name;
    selected = undefined;
    for (const button of all("[data-tool]")) button.setAttribute("aria-pressed", button.dataset.tool === name);
    render();
    status(({select: tr("Click or drag an atom to select or move it.", "원자를 클릭하거나 끌어 이동하세요."),
      atom: tr("Click the canvas to add the selected element.", "그리기 영역을 클릭해 선택한 원소를 추가하세요."),
      bond: tr("Choose two atoms to connect, or choose an existing bond to change it.", "원자 두 개를 연결하거나 기존 결합을 선택해 변경하세요."),
      erase: tr("Choose an atom or bond to erase.", "지울 원자나 결합을 선택하세요."),
      pan: tr("Drag the canvas to pan.", "그리기 영역을 끌어 이동하세요.")})[name]);
  }
  function position(event) {
    const point = new DOMPoint(event.clientX, event.clientY).matrixTransform(canvas.getScreenCTM().inverse());
    return {x: point.x, y: point.y};
  }
  function changeBond(next, bond, from, to) {
    const mode = $("bond").value;
    const order = /^[123]$/.test(mode) ? Number(mode) : 1;
    const stereo = mode === "w" ? 1 : mode === "h" ? 6 : 0;
    if (!bond) next.bonds.push({id: next.next_bond_id++, from, to, order, stereo});
    else Object.assign(bond, {from, to, order, stereo});
  }
  function activate(event, atomId, bondId) {
    const next = structuredClone(graph);
    if (tool === "select") { selected = atomId; render(event.type === "keydown" ? atomId : undefined); return; }
    if (tool === "atom" && !atomId && !bondId) {
      const point = event.type === "keydown" ? {x: view[0] + view[2] / 2, y: view[1] + view[3] / 2} : position(event);
      const id = next.next_atom_id++;
      next.atoms.push({id, element: $("element").value, ...point, charge: 0, isotope: 0, atomMap: 0});
      selected = id;
    } else if (tool === "bond" && bondId) {
      const bond = next.bonds.find(item => item.id === bondId);
      changeBond(next, bond, bond.from, bond.to);
    } else if (tool === "bond" && atomId) {
      if (!selected || selected === atomId) { selected = atomId; render(event.type === "keydown" ? atomId : undefined); return; }
      const from = selected, to = atomId;
      const bond = next.bonds.find(item => (item.from === from && item.to === to) || (item.from === to && item.to === from));
      changeBond(next, bond, from, to);
      selected = undefined;
    } else if (tool === "erase" && (atomId || bondId)) {
      next.atoms = next.atoms.filter(item => item.id !== atomId);
      next.bonds = next.bonds.filter(item => item.id !== bondId && item.from !== atomId && item.to !== atomId);
      selected = undefined;
    } else return;
    update(next);
    if (event.type === "keydown") render(atomId ?? selected);
  }
  const target = event => [Number(event.target.closest("[data-atom]")?.dataset.atom) || undefined,
    Number(event.target.closest("[data-bond]")?.dataset.bond) || undefined];
  const protect = action => event => {
    try { action(event); } catch (error) { handleError(error); }
  };
  canvas.addEventListener("click", protect(event => {
    if (drag?.moved) { drag = undefined; return; }
    activate(event, ...target(event));
  }));
  canvas.addEventListener("keydown", protect(event => {
    if (!["Enter", " "].includes(event.key)) return;
    event.preventDefault();
    activate(event, ...target(event));
  }));
  canvas.addEventListener("pointerdown", event => {
    drag = undefined;
    if (event.button !== 0) return;
    const [id] = target(event);
    if (tool !== "pan" && !(tool === "select" && id)) return;
    drag = {id, point: position(event), view: [...view], previous: graph, moved: false,
      pixels: [event.clientX, event.clientY]};
    if (tool === "pan") canvas.setPointerCapture(event.pointerId);
  });
  canvas.addEventListener("pointermove", event => {
    if (!drag || !event.buttons) return;
    if (!drag.moved && Math.hypot(event.clientX - drag.pixels[0], event.clientY - drag.pixels[1]) < 4) return;
    if (!canvas.hasPointerCapture(event.pointerId)) canvas.setPointerCapture(event.pointerId);
    const {x, y} = position(event);
    if (tool === "pan") {
      setView([view[0] - x + drag.point.x, view[1] - y + drag.point.y, ...view.slice(2)]);
    } else {
      graph = structuredClone(drag.previous);
      const atom = graph.atoms.find(item => item.id === drag.id);
      atom.x += x - drag.point.x;
      atom.y += y - drag.point.y;
      selected = drag.id;
      render();
    }
    drag.moved = true;
  });
  canvas.addEventListener("pointerup", protect(() => {
    if (!drag?.moved || tool === "pan") return;
    const next = graph;
    graph = drag.previous;
    try { update(next); } catch (error) { render(); throw error; }
  }));
  canvas.addEventListener("pointercancel", () => {
    if (!drag) return;
    if (tool === "pan") setView(drag.view);
    else { graph = drag.previous; render(); }
    drag = undefined;
  });
  function zoom(factor) {
    const [x, y, w, h] = view;
    if (w * factor < 25 || w * factor > 1e6) return;
    setView([x + w * (1 - factor) / 2, y + h * (1 - factor) / 2, w * factor, h * factor]);
  }
  $("zoom-in").onclick = () => zoom(.8);
  $("zoom-out").onclick = () => zoom(1.25);
  $("fit").onclick = fit;
  for (const button of all("[data-tool]")) button.onclick = () => selectTool(button.dataset.tool);
  $("undo").onclick = () => moveHistory(undo, redo);
  $("redo").onclick = () => moveHistory(redo, undo);
  $("new").onclick = () => { selected = undefined; update(emptyGraph()); fit(); };
  $("open").onclick = () => $("file").click();
  $("save").onclick = () => {
    const encoded = JSON.stringify(nativeProject(graph, result?.smiles), null, 2);
    storage("project", encoded);
    download("ChemLab-molecule.chemlab", encoded);
    status(tr("Molecular project exported.", "분자 프로젝트를 내보냈습니다."));
  };
  $("mol-export").onclick = protect(() => download("ChemLab-molecule.mol", molblock(graph)));
  for (const key of ["charge", "isotope"]) $(key).onchange = protect(() => {
    if (!$(key).validity.valid || !Number.isInteger($(key).valueAsNumber)) { render(); throw Error("invalidNumber"); }
    const next = structuredClone(graph);
    const atom = next.atoms.find(item => item.id === selected);
    if (!atom) return;
    atom[key] = $(key).valueAsNumber;
    update(next);
  });

  function compute(input, depict) {
    if (request) return Promise.reject(Error("engineUnavailable"));
    return new Promise((resolve, reject) => {
      worker ??= new Worker(new URL("./chemistry-worker.js", import.meta.url));
      const id = ++task;
      const finish = () => { clearTimeout(timer); request = undefined; };
      const timer = setTimeout(() => {
        finish(); worker.terminate(); worker = undefined; reject(Error("engineUnavailable"));
      }, 25000);
      request = id;
      worker.onmessage = ({data}) => {
        if (data.id !== request) return;
        finish();
        if (data.error) reject(Error(data.error));
        else resolve(data.result);
      };
      worker.onerror = () => {
        finish(); worker.terminate(); worker = undefined; reject(Error("engineUnavailable"));
      };
      worker.postMessage({id, input, depict});
    });
  }

  async function run(input, action) {
    if (request) { queued = [input, action]; return; }
    const before = revision;
    $("analysis-only").hidden = true;
    status(tr("Running RDKit…", "RDKit 계산 중…"));
    try {
      const analyzed = await compute(input, action !== "analyze");
      if (queued) return;
      if (before !== revision) { status(tr("Drawing changed. Run analysis again.", "그림이 바뀌었습니다. 다시 분석하세요.")); return; }
      if (action === "import" && !analyzed.graph) {
        $("analysis-only").hidden = false;
        $("analysis-only-values").textContent = analyzed.formula + " · " + fmt(analyzed.descriptors.amw, 8) +
          " g/mol · " + analyzed.smiles + " · RDKit " + analyzed.version;
        throw Error("unsupportedGraph");
      }
      if (action === "import" && analyzed.graph) {
        selected = undefined;
        update(analyzed.graph);
        fit();
      }
      if (action === "cleanup") {
        if (!analyzed.graph || analyzed.graph.atoms.length !== graph.atoms.length) throw Error("unsupportedGraph");
        const next = structuredClone(graph);
        next.atoms.forEach((atom, i) => {
          const {x, y} = analyzed.graph.atoms[i];
          Object.assign(atom, {x, y});
        });
        const verified = await compute(molblock(next), false);
        if (queued) return;
        if (before !== revision) return;
        if (verified.smiles !== analyzed.smiles) throw Error("unsupportedGraph");
        update(next);
        fit();
      }
      result = analyzed;
      renderResult();
      status(tr("Analysis ready", "분석 완료") + " · RDKit " + analyzed.version);
    } catch (error) {
      if (!queued) handleError(error);
    } finally {
      if (queued) {
        const next = queued;
        queued = undefined;
        void run(...next);
      }
    }
  }
  $("smiles-form").onsubmit = event => { event.preventDefault(); void run($("smiles").value, "import"); };
  $("analyze").onclick = protect(() => { void run(molblock(graph), "analyze"); });
  $("cleanup").onclick = protect(() => { void run(molblock(graph), "cleanup"); });
  $("file").onchange = async () => {
    const [file] = $("file").files;
    $("file").value = "";
    if (!file) return;
    try {
      if (file.size > 32 * 1024 * 1024) throw Error("invalidProject");
      const text = await file.text();
      if (file.name.toLowerCase().endsWith(".mol")) { await run(text, "import"); return; }
      const opened = projectGraph(text, symbols);
      selected = undefined;
      update(opened.graph);
      fit();
      if (opened.graphOnly) handleError(Error("graphOnly"));
      else status(tr("Project opened.", "프로젝트를 열었습니다."));
    } catch (error) { handleError(error); }
  };
  function localize() {
    const element = $("element");
    const value = element.value || "C";
    element.replaceChildren(...catalog.elements.map(([symbol, en, ko]) => option(symbol, symbol + " · " + tr(en, ko))));
    element.value = value;
    render();
  }
  document.addEventListener("keydown", event => {
    if ($("molecule").hidden || document.querySelector("dialog[open]") || event.altKey ||
        event.target.closest?.("input, select, textarea")) return;
    const key = event.key.toLowerCase();
    if ((event.ctrlKey || event.metaKey) && ["z", "y"].includes(key)) {
      event.preventDefault();
      if (key === "y" || event.shiftKey) moveHistory(redo, undo);
      else moveHistory(undo, redo);
      return;
    }
    if (event.ctrlKey || event.metaKey) return;
    const name = {v: "select", a: "atom", b: "bond", e: "erase", h: "pan"}[key];
    if (name) selectTool(name);
  });

  localize();
  const saved = storage("project");
  if (saved) {
    try {
      graph = projectGraph(saved, symbols).graph;
      fit();
      render();
      status(tr("Local molecular project restored.", "로컬 분자 프로젝트를 복원했습니다."));
    } catch (error) { handleError(error); }
  } else void run($("smiles").value, "import");
  return {localize, importSmiles(smiles) { $("smiles").value = smiles; void run(smiles, "import"); }};
}
