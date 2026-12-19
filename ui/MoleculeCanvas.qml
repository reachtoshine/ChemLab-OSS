import QtQuick

// 2D molecular structure drawing surface. All structure data and chemistry
// editing operations live in moleculeModel (C++). This canvas only renders
// model state and converts mouse input into model operations; RDKit remains
// the sole chemistry authority.
Canvas {
    id: canvas
    required property QtObject theme
    property string tool: "select" // select | element:<Sym> | bond:<1|2|3> | wedge:up|down | charge:+|- | ring | erase
    property bool skeletal: false
    property int selectedBondId: -1
    onSkeletalChanged: requestPaint()
    property string chainElement: "C"
    property var aromaticity: ({})
    property bool aromaticDisplay: false
    onAromaticityChanged: requestPaint()
    onAromaticDisplayChanged: requestPaint()

    function isAromaticBond(bond) {
        if (!aromaticDisplay || aromaticity.atom_count !== moleculeModel.atomCount)
            return false
        var a = moleculeModel.atomById(bond.from)
        var b = moleculeModel.atomById(bond.to)
        if (!a || !b) return false
        var pairs = aromaticity.bonds || []
        for (var i = 0; i < pairs.length; ++i)
            if ((pairs[i][0] === a.index && pairs[i][1] === b.index)
                || (pairs[i][1] === a.index && pairs[i][0] === b.index)) return true
        return false
    }
    property var pressedAtom: null
    property var hoveredAtom: null
    property var hoveredBond: null
    property bool moving: false
    property point cursorPosition: Qt.point(-1, -1)
    property bool suppressClick: false
    property real zoom: 1.0
    readonly property real minimumZoom: 0.02
    property real panX: 0
    property real panY: 0
    property real topInset: 0
    property real bottomInset: 0
    property bool panning: false
    property point panStart: Qt.point(0, 0)
    property var selectedIds: []
    property bool selecting: false
    property point selectionStart: Qt.point(0, 0)
    property point selectionEnd: Qt.point(0, 0)
    property point dragLast: Qt.point(0, 0)

    function clearSelection() { selectedBondId = -1; selectedIds = []; requestPaint() }
    function deleteSelection() {
        if (!selectedIds.length) return
        var ids = selectedIds.slice()
        moleculeModel.beginEdit()
        for (var i = 0; i < ids.length; ++i)
            moleculeModel.removeAtom(ids[i])
        moleculeModel.endEdit()
        clearSelection()
    }

    function toModel(x, y) { return Qt.point((x - panX) / zoom, (y - panY) / zoom) }
    function toScreen(x, y) { return Qt.point(x * zoom + panX, y * zoom + panY) }
    function zoomAt(x, y, factor) {
        var point = toModel(x, y)
        zoom = Math.max(minimumZoom, Math.min(4, zoom * factor))
        panX = x - point.x * zoom
        panY = y - point.y * zoom
        requestPaint()
    }
    function resetView() { zoom = 1; panX = 0; panY = 0; requestPaint() }
    function fitView() { fitDrawing(moleculeModel.atomCount >= 8 ? 1.6 : 4) }
    function fitDrawing(maxZoom) {
        var atoms = moleculeModel.atoms
        if (!atoms.length) { resetView(); return }
        var minX = atoms[0].x, maxX = minX, minY = atoms[0].y, maxY = minY
        for (var i = 1; i < atoms.length; ++i) {
            minX = Math.min(minX, atoms[i].x); maxX = Math.max(maxX, atoms[i].x)
            minY = Math.min(minY, atoms[i].y); maxY = Math.max(maxY, atoms[i].y)
        }
        // Include atom labels in the bounds and keep them clear of the toolbars.
        var availableHeight = height - topInset - bottomInset
        zoom = Math.max(minimumZoom, Math.min(maxZoom, (width - 80) / Math.max(70, maxX - minX + 40), (availableHeight - 80) / Math.max(70, maxY - minY + 40)))
        panX = width / 2 - (minX + maxX) * zoom / 2
        panY = topInset + availableHeight / 2 - (minY + maxY) * zoom / 2
        requestPaint()
    }
    onZoomChanged: requestPaint()
    onPanXChanged: requestPaint()
    onPanYChanged: requestPaint()

    readonly property color bondColor: theme.mutedInk
    Connections {
        target: canvas.theme
        function onCanvasChanged() { canvas.requestPaint() }
        function onLightChanged() { canvas.requestPaint() }
        function onHighContrastChanged() { canvas.requestPaint() }
    }
    // Qt Canvas drops text entirely when the primary family is unavailable,
    // so the font string always carries portable fallbacks.
    readonly property string canvasFont: "'%1', 'Segoe UI', 'DejaVu Sans Mono', monospace".arg(theme.dataFont)

    onToolChanged: {
        if (moving)
            moleculeModel.endEdit();
        pressedAtom = null;
        moving = false;
        requestPaint();
    }
    onVisibleChanged: if (visible) requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()

    onPaint: {
        var ctx = getContext("2d");
        ctx.reset();
        ctx.fillStyle = theme.canvas;
        ctx.fillRect(0, 0, width, height);
        ctx.translate(panX, panY);
        ctx.scale(zoom, zoom);

        var bonds = moleculeModel.bonds;
        var atoms = moleculeModel.atoms
        var hidden = {}, neighbors = {}
        if (skeletal) {
            var connected = {}
            for (var bond of bonds) {
                connected[bond.from] = true; connected[bond.to] = true
                if (!neighbors[bond.from]) neighbors[bond.from] = []
                if (!neighbors[bond.to]) neighbors[bond.to] = []
                neighbors[bond.from].push(Qt.point(bond.x2-bond.x1,bond.y2-bond.y1))
                neighbors[bond.to].push(Qt.point(bond.x1-bond.x2,bond.y1-bond.y2))
            }
            for (var atom of atoms)
                hidden[atom.id] = connected[atom.id] && atom.element === "C" && !atom.charge && !atom.isotope && !atom.atomMap
        }
        for (var b = 0; b < bonds.length; ++b) {
            drawBond(ctx, bonds[b], hidden, neighbors);
        }

        if (pressedAtom && tool.indexOf("bond:") === 0 && cursorPosition.x >= 0) {
            ctx.strokeStyle = theme.accent;
            ctx.lineWidth = 2;
            ctx.setLineDash([5, 5]);
            ctx.beginPath();
            ctx.moveTo(pressedAtom.x, pressedAtom.y);
            ctx.lineTo(cursorPosition.x, cursorPosition.y);
            ctx.stroke();
            ctx.setLineDash([]);
        }

        for (var a = 0; a < atoms.length; ++a) {
            drawAtom(ctx, atoms[a], hidden[atoms[a].id]);
        }
        if (selecting) {
            ctx.strokeStyle = theme.accent
            ctx.lineWidth = 1 / zoom
            ctx.setLineDash([4 / zoom, 4 / zoom])
            ctx.strokeRect(selectionStart.x, selectionStart.y,
                           selectionEnd.x - selectionStart.x, selectionEnd.y - selectionStart.y)
            ctx.setLineDash([])
        }
    }

    function bondGeometry(bond, hidden) {
        var dx = bond.x2 - bond.x1, dy = bond.y2 - bond.y1
        var length = Math.sqrt(dx * dx + dy * dy)
        if (length < 2) return null
        var ux = dx / length, uy = dy / length
        var trim = Math.min(skeletal ? 9 : 16, (length - 2) / 2)
        var t1 = hidden[bond.from] ? 0 : trim, t2 = hidden[bond.to] ? 0 : trim
        return {
            x1: bond.x1 + ux * t1, y1: bond.y1 + uy * t1,
            x2: bond.x2 - ux * t2, y2: bond.y2 - uy * t2,
            nx: -uy, ny: ux, length: length - t1 - t2
        }
    }

    function drawBond(ctx, bond, hidden, neighbors) {
        var geometry = bondGeometry(bond, hidden)
        if (!geometry) return
        var x1 = geometry.x1, y1 = geometry.y1, x2 = geometry.x2, y2 = geometry.y2
        var dx = x2 - x1, dy = y2 - y1
        var nx = geometry.nx, ny = geometry.ny
        var hovered = hoveredBond && hoveredBond.id === bond.id;
        var selected = selectedIds.indexOf(bond.from) >= 0 && selectedIds.indexOf(bond.to) >= 0
        ctx.strokeStyle = hovered || selected ? theme.accent : bondColor;
        ctx.lineWidth = hovered ? 4 : 2;
        ctx.lineCap = "round"

        if (bond.stereo === 1 && bond.order === 1) {
            // Solid wedge from the first atom.
            var halfWidth = Math.min(8, geometry.length * 0.16);
            ctx.fillStyle = hovered || selected ? theme.accent : bondColor;
            ctx.beginPath();
            ctx.moveTo(x1, y1);
            ctx.lineTo(x2 + nx * halfWidth, y2 + ny * halfWidth);
            ctx.lineTo(x2 - nx * halfWidth, y2 - ny * halfWidth);
            ctx.closePath();
            ctx.fill();
            return;
        }
        if (bond.stereo === 6 && bond.order === 1) {
            // Hashed wedge from the first atom.
            var steps = 5;
            for (var s = 1; s <= steps; ++s) {
                var t = s / (steps + 1);
                var w = (t * 0.9 + 0.1) * 8;
                var cx = x1 + dx * t, cy = y1 + dy * t;
                ctx.beginPath();
                ctx.moveTo(cx + nx * w, cy + ny * w);
                ctx.lineTo(cx - nx * w, cy - ny * w);
                ctx.stroke();
            }
            return;
        }

        function line(ox1, oy1, ox2, oy2) {
            ctx.beginPath();
            ctx.moveTo(ox1, oy1);
            ctx.lineTo(ox2, oy2);
            ctx.stroke();
        }

        if (skeletal && (bond.order === 2 || isAromaticBond(bond))) {
            // Keep the main stroke continuous at the vertex. Inset the second
            // stroke on the substituted side, inside simple ring polygons.
            var side = 0
            for (var v of neighbors[bond.from].concat(neighbors[bond.to]))
                side += (v.x * nx + v.y * ny) / Math.max(1, Math.hypot(v.x, v.y))
            var offset = side < -0.01 ? -4 : 4
            var inset = Math.min(5, geometry.length * 0.18)
            line(x1,y1,x2,y2)
            if (isAromaticBond(bond)) ctx.setLineDash([5,4])
            line(x1 + nx*offset + ny*inset, y1 + ny*offset - nx*inset,
                 x2 + nx*offset - ny*inset, y2 + ny*offset + nx*inset)
            ctx.setLineDash([])
            return
        }

        if (isAromaticBond(bond)) {
            line(x1 + nx * 3, y1 + ny * 3, x2 + nx * 3, y2 + ny * 3)
            ctx.setLineDash([5, 4])
            line(x1 - nx * 3, y1 - ny * 3, x2 - nx * 3, y2 - ny * 3)
            ctx.setLineDash([])
            return
        }
        switch (bond.order) {
            case 1:
                line(x1, y1, x2, y2);
                break;
            case 2:
                line(x1 + nx * 4, y1 + ny * 4, x2 + nx * 4, y2 + ny * 4);
                line(x1 - nx * 4, y1 - ny * 4, x2 - nx * 4, y2 - ny * 4);
                break;
            case 3:
                line(x1, y1, x2, y2);
                line(x1 + nx * 6, y1 + ny * 6, x2 + nx * 6, y2 + ny * 6);
                line(x1 - nx * 6, y1 - ny * 6, x2 - nx * 6, y2 - ny * 6);
                break;
        }
    }

    function drawAtom(ctx, atom, hidden) {
        const active = selectedIds.includes(atom.id) || hoveredAtom?.id === atom.id
        if (hidden) {
            if (active) {
                ctx.beginPath(); ctx.arc(atom.x, atom.y, 6, 0, 2 * Math.PI)
                ctx.strokeStyle = theme.accent; ctx.lineWidth = 2; ctx.stroke()
            }
            return
        }
        ctx.beginPath();
        ctx.fillStyle = theme.canvas;
        ctx.arc(atom.x, atom.y, 14, 0, Math.PI * 2);
        if (!skeletal || active) ctx.fill();
        ctx.strokeStyle = selectedIds.indexOf(atom.id) >= 0 || (hoveredAtom && hoveredAtom.id === atom.id) ? theme.accent : theme.rule;
        ctx.lineWidth = selectedIds.indexOf(atom.id) >= 0 || (hoveredAtom && hoveredAtom.id === atom.id) ? 2 : 1;
        if (!skeletal || active) ctx.stroke();

        var elementColor = moleculeModel.elementColor(atom.element);
        ctx.fillStyle = theme.light ? Qt.darker(elementColor, 1.9) : elementColor;
        ctx.font = "600 15px " + canvasFont;
        ctx.textAlign = "center";
        ctx.textBaseline = "middle";
        var labelWidth = ctx.measureText(atom.element).width;
        if (skeletal && !active) {
            const ink = ctx.fillStyle
            ctx.fillStyle = theme.canvas
            ctx.fillRect(atom.x-labelWidth/2-2,atom.y-8,labelWidth+4,16)
            ctx.fillStyle = ink
        }
        ctx.fillText(atom.element, atom.x, atom.y + 1);

        if (atom.isotope) {
            ctx.font = "600 10px " + canvasFont;
            ctx.textAlign = "right";
            ctx.fillText(String(atom.isotope), atom.x - labelWidth / 2 - 1, atom.y - 10);
        }
        if (atom.atomMap) {
            ctx.font = "600 10px " + canvasFont;
            ctx.textAlign = "left";
            ctx.fillText(":" + atom.atomMap, atom.x + labelWidth / 2 + 1, atom.y + 10);
        }

        if (atom.charge !== 0) {
            var magnitude = Math.abs(atom.charge);
            var sign = atom.charge > 0 ? "+" : "−";
            var text = (magnitude === 1 ? "" : magnitude) + sign;
            ctx.fillStyle = atom.charge > 0 ? theme.accent : theme.warning;
            ctx.font = "600 11px " + canvasFont;
            ctx.textAlign = "left";
            ctx.textBaseline = "alphabetic";
            ctx.fillText(text, atom.x + Math.max(11, labelWidth / 2 + 3), atom.y - 10);
        }

        if (pressedAtom && pressedAtom.id === atom.id) {
            ctx.beginPath();
            ctx.strokeStyle = theme.accent;
            ctx.lineWidth = 2;
            ctx.setLineDash([3, 3]);
            ctx.arc(atom.x, atom.y, 19, 0, Math.PI * 2);
            ctx.stroke();
            ctx.setLineDash([]);
        }
    }

    MouseArea {
        id: input
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: panning ? Qt.ClosedHandCursor : tool === "pan" ? Qt.OpenHandCursor : Qt.ArrowCursor

        onWheel: function(wheel) {
            canvas.zoomAt(wheel.x, wheel.y, wheel.angleDelta.y > 0 ? 1.15 : 1 / 1.15)
            wheel.accepted = true
        }

        onPressed: function (mouse) {
            canvas.forceActiveFocus(Qt.MouseFocusReason)
            if (mouse.button === Qt.RightButton || tool === "pan") {
                panning = true
                panStart = Qt.point(mouse.x - panX, mouse.y - panY)
                return
            }
            selectedBondId = -1
            suppressClick = false;
            var point = toModel(mouse.x, mouse.y)
            cursorPosition = point;
            var atom = moleculeModel.atomAt(point.x, point.y, 16 / zoom);
            if (tool === "select" && atom) {
                if (mouse.modifiers & Qt.ShiftModifier) {
                    var copy = selectedIds.slice()
                    var index = copy.indexOf(atom.id)
                    if (index >= 0) copy.splice(index, 1)
                    else copy.push(atom.id)
                    selectedIds = copy
                    suppressClick = true
                    requestPaint()
                    return
                }
                if (selectedIds.indexOf(atom.id) < 0) selectedIds = [atom.id]
                moleculeModel.beginEdit();
                pressedAtom = atom;
                moving = true;
                dragLast = point
            } else if (tool === "select") {
                selecting = true
                selectionStart = point
                selectionEnd = point
            } else if (tool.indexOf("bond:") === 0 && atom) {
                pressedAtom = atom;
            }
            updateHover(point.x, point.y);
            requestPaint();
        }

        onPositionChanged: function (mouse) {
            if (panning) {
                panX = mouse.x - panStart.x
                panY = mouse.y - panStart.y
                return
            }
            var point = toModel(mouse.x, mouse.y)
            cursorPosition = point;
            if (moving && pressedAtom) {
                var dx = point.x - dragLast.x, dy = point.y - dragLast.y
                for (var i = 0; i < selectedIds.length; ++i) {
                    var current = moleculeModel.atomById(selectedIds[i])
                    if (current) moleculeModel.moveAtom(current.id, current.x + dx, current.y + dy)
                }
                dragLast = point
            }
            if (selecting) selectionEnd = point
            updateHover(point.x, point.y);
            requestPaint();
        }

        onReleased: function (mouse) {
            if (panning) { panning = false; return }
            var point = toModel(mouse.x, mouse.y)
            cursorPosition = point;
            if (selecting) {
                selectionEnd = point
                var minX = Math.min(selectionStart.x, point.x), maxX = Math.max(selectionStart.x, point.x)
                var minY = Math.min(selectionStart.y, point.y), maxY = Math.max(selectionStart.y, point.y)
                var selected = []
                var atoms = moleculeModel.atoms
                for (var i = 0; i < atoms.length; ++i)
                    if (atoms[i].x >= minX && atoms[i].x <= maxX && atoms[i].y >= minY && atoms[i].y <= maxY)
                        selected.push(atoms[i].id)
                if (Math.abs(selectionEnd.x - selectionStart.x) < 3 / zoom
                        && Math.abs(selectionEnd.y - selectionStart.y) < 3 / zoom) {
                    const bond = moleculeModel.bondAt(point.x, point.y, 8 / zoom)
                    if (bond) { selected = [bond.from, bond.to]; selectedBondId = bond.id }
                }
                selectedIds = selected
                selecting = false
                suppressClick = true
            }
            if (pressedAtom && tool.indexOf("bond:") === 0) {
                suppressClick = true;
                var order = parseInt(tool.substring(5));
                var target = moleculeModel.atomAt(point.x, point.y, 16 / zoom);
                if (target && target.id !== pressedAtom.id) {
                    moleculeModel.connectAtoms(pressedAtom.id, target.id, order);
                } else if (!target) {
                    var newId = moleculeModel.addAtom(chainElement, point.x, point.y);
                    if (newId >= 0)
                        moleculeModel.connectAtoms(pressedAtom.id, newId, order);
                }
            }
            pressedAtom = null;
            if (moving)
                moleculeModel.endEdit();
            moving = false;
            requestPaint();
        }

        onClicked: function (mouse) {
            if (mouse.button !== Qt.LeftButton) return
            if (suppressClick)
                return;
            var point = toModel(mouse.x, mouse.y)
            var atom = moleculeModel.atomAt(point.x, point.y, 16 / zoom);
            var bond = atom ? null : moleculeModel.bondAt(point.x, point.y, 10 / zoom);

            if (tool.indexOf("element:") === 0) {
                var element = tool.substring(8);
                if (atom)
                    moleculeModel.setAtomElement(atom.id, element);
                else
                    moleculeModel.addAtom(element, point.x, point.y);
            } else if (tool.indexOf("map:") === 0) {
                if (atom) moleculeModel.setAtomMap(atom.id, Number(tool.substring(4)));
            } else if (tool === "charge:+") {
                if (atom)
                    moleculeModel.setAtomCharge(atom.id, atom.charge + 1);
            } else if (tool === "charge:-") {
                if (atom)
                    moleculeModel.setAtomCharge(atom.id, atom.charge - 1);
            } else if (tool === "ring") {
                if (atom)
                    moleculeModel.addBenzeneRing(point.x, point.y, atom.id);
                else if (bond) {
                    var fromAtom = moleculeModel.atomById(bond.from)
                    var toAtom = moleculeModel.atomById(bond.to)
                    var direction = (toAtom.x - fromAtom.x) * (point.y - fromAtom.y) - (toAtom.y - fromAtom.y) * (point.x - fromAtom.x)
                    moleculeModel.fuseBenzeneRing(bond.id, direction >= 0 ? 1 : -1)
                }
                else
                    moleculeModel.addBenzeneRing(point.x, point.y, -1);
            } else if (tool === "erase") {
                if (atom)
                    moleculeModel.removeAtom(atom.id);
                else if (bond)
                    moleculeModel.removeBond(bond.id);
            } else if (tool.indexOf("bond:") === 0 && bond) {
                moleculeModel.setBondOrder(bond.id, parseInt(tool.substring(5)));
            } else if (tool === "wedge:up" && bond) {
                moleculeModel.setBondStereo(bond.id, bond.stereo === 1 ? 0 : 1);
            } else if (tool === "wedge:down" && bond) {
                moleculeModel.setBondStereo(bond.id, bond.stereo === 6 ? 0 : 6);
            }
            requestPaint();
        }

        onContainsMouseChanged: {
            if (!containsMouse) {
                hoveredAtom = null;
                hoveredBond = null;
                requestPaint();
            }
        }
    }

    function updateHover(x, y) {
        hoveredAtom = moleculeModel.atomAt(x, y, 16 / zoom);
        hoveredBond = hoveredAtom ? null : moleculeModel.bondAt(x, y, 10 / zoom);
    }

    Connections {
        target: moleculeModel
        function onDocumentChanged() {
            if (moleculeModel.empty) canvas.resetView()
        }
        function onStructureChanged() {
            var kept = []
            for (var i = 0; i < selectedIds.length; ++i)
                if (moleculeModel.atomById(selectedIds[i])) kept.push(selectedIds[i])
            if (kept.length !== selectedIds.length) selectedIds = kept
            canvas.requestPaint();
        }
    }
}
