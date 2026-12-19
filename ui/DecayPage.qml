import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

PhysicsWorkbench {
    id: page
    objectName: "decayPage"
    required property var client
    property bool proMode: false
    signal workspaceEdited()
    signal nuclideRequested(string id)
    property var current: ({})
    property var reference: ({})
    property string nuclide: ""
    property string pending: ""
    property string message: ""
    property bool restoring: false
    property int probe: 0
    property int selectedNode: -1
    readonly property var rows: current.points || []
    readonly property var series: current.series || []
    readonly property var point: rows[Math.min(probe, rows.length - 1)] || ({})
    readonly property var paletteLines: [theme.accent, theme.warning, theme.plotBlue, theme.light ? "#7545a3" : "#b69ad5", theme.light ? "#9c375f" : "#e39cba"]
    warning: !!client.errorText || !!current.warnings?.length
    notice: message || (pending ? (client.busy ? "계산 중…" : client.errorText) : (current.warnings || []).join("\n"))

    readonly property bool advancedActive: kind.currentIndex>0
    function format(n) {
        return typeof n === "number" ? Number(n.toPrecision(6)).toString() : "해당 없음"
    }
    function numeric(s) { return s.trim().length && isFinite(Number(s)) ? Number(s) : null }
    function edited() {
        if (restoring) return
        pending = ""
        current = ({})
        selectedNode = -1
        message = ""
        workspaceEdited()
    }
    property var singleWindow: null
    function useChainWindow() {
        if (!singleWindow)
            singleWindow = {unit:clockUnit.currentIndex, start:start.text, duration:duration.text}
        clockUnit.currentIndex = example.currentIndex === 3 ? 4 : 0
        start.text = "0"
        duration.text = example.currentIndex === 3 ? "500" : "50"
        edited()
    }
    function openChain(id) {
        kind.currentIndex=2
        example.currentIndex=id === "Si-32" ? 3 : 0
        useChainWindow()
    }
    function openNuclide(id, seconds, mass) {
        singleWindow = null
        kind.currentIndex = 0
        nuclide = id
        stable.checked = seconds === null
        half.text = stable.checked ? "" : String(seconds)
        molar.text = mass !== null && mass !== undefined ? String(mass) : ""
        duration.text = seconds > 0 ? String(seconds * 5) : "50"
        clockUnit.currentIndex = 0
        edited()
    }
    function captureState() {
        return {kind:kind.currentIndex, unit:unit.currentIndex, stable:stable.checked, nuclide:nuclide,
                amount:amount.text, mass:molar.text, half:half.text, start:start.text,
                duration:duration.text, timeUnit:clockUnit.currentIndex, fraction:fraction.text,
                repeats:repeats.value, seed:seed.value, example:example.currentIndex,
                logarithmic:logY.checked, selectedNode:selectedNode, current:current, reference:reference}
    }
    function restoreState(s) {
        restoring = true
        singleWindow = null
        s = s || {}
        pending = ""; message = ""; probe = 0; selectedNode = s.selectedNode ?? -1
        nuclide = s.nuclide || ""; kind.currentIndex = s.kind || 0; unit.currentIndex = s.unit || 0
        stable.checked = !!s.stable; amount.text = s.amount ?? "1000"; half.text = s.half ?? "10"
        molar.text = s.mass ?? ""; start.text = s.start ?? "0"; duration.text = s.duration ?? "50"
        clockUnit.currentIndex = s.timeUnit || 0; fraction.text = s.fraction ?? "0.5"
        repeats.value = s.repeats ?? 12; seed.value = s.seed ?? 42; example.currentIndex = s.example || 0
        logY.checked = !!s.logarithmic; current = s.current || {}; reference = s.reference || {}
        restoring = false
    }
    function calculate() {
        const k = kind.currentIndex
        const op = ["decaySingle","decayStochastic","decayChain"][k]
        const scale = [1,60,3600,86400,31557600][clockUnit.currentIndex]
        function seconds(s) { const v = numeric(s); return v === null ? null : v*scale }
        let data = {operation:op, amount:numeric(amount.text), unit:["count","mol","g"][unit.currentIndex],
                    duration_s:seconds(duration.text), start_s:seconds(start.text)}
        if (unit.currentIndex === 2) data.molar_mass = numeric(molar.text)
        if (k === 2) data.example = ["sequential","branching","incomplete","silicon32"][example.currentIndex]
        else {
            if (!stable.checked && numeric(half.text) === null) {
                message = "반감기를 숫자로 입력하세요."; return
            }
            data.half_life_s = stable.checked ? null : seconds(half.text)
            data.target_fraction = numeric(fraction.text)
            if (nuclide) data.nuclide = nuclide
            if (k === 1) { data.seed = seed.value; data.repeats = repeats.value }
        }
        message = ""; pending = op
        client.request(data)
    }
    Connections {
        target: page.client
        function onChanged() {
            const r = page.client.result
            if (!page.pending || !r || r.operation !== page.pending) return
            page.pending = ""
            page.current = r
            page.probe = 0
            page.workspaceEdited()
        }
    }

    Native.FileDialog {
        id: csv
        fileMode: Native.FileDialog.SaveFile
        nameFilters: ["CSV (*.csv)"]
        defaultSuffix: "csv"
        onAccepted: page.message = chemistry.saveSimulationCsv(selectedFile, page.current.csv, true)
                    ? "시간별 결과를 저장했습니다." : chemistry.errorText
    }
    component Note: Label { Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText }
    component CopyNote: CopyResultLabel { Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText }
    component Field: StudioField { Layout.fillWidth: true; Layout.minimumWidth: 56; Layout.preferredWidth: 100; maximumLength: 32; onTextEdited: page.edited() }

    component Command: StudioAction { theme: page.theme }
    tools: Flow {
        width: parent.width
        spacing: 4
            ComboBox {
                id: kind; Accessible.name: "붕괴 모형"; width: Math.round(162 * page.theme.textScale); objectName: "decayMode"
                model: ["반감기와 방사능","무작위 붕괴","분기와 붕괴 사슬"]
                enabled: page.proMode
                onActivated: {
                    if (currentIndex === 2) {
                        if (!page.singleWindow) page.useChainWindow()
                        return
                    }
                    if (page.singleWindow) {
                        clockUnit.currentIndex = page.singleWindow.unit
                        start.text = page.singleWindow.start
                        duration.text = page.singleWindow.duration
                        page.singleWindow = null
                    }
                    page.edited()
                }
            }
            ComboBox {
                id: example; objectName: "decayExample"; Accessible.name: "붕괴 사슬 예제"; width: Math.round(216 * page.theme.textScale); visible: kind.currentIndex === 2
                model: ["직렬 A → I → P","분기 A → B 또는 C","일부만 알려진 A → B","규소-32의 연속 베타 붕괴"]
                onActivated: page.useChainWindow()
            }
            Command { objectName: "decayRun"; text: page.rows.length ? "다시 실행" : "계산"; primary: true; enabled: !page.client.busy; onClicked: page.calculate() }
            Command { objectName:"storeDecay"; text: "비교 기준으로 보관"; enabled: page.rows.length > 0; onClicked: { page.reference = page.current; page.workspaceEdited() } }
            Command { text: "비교 해제"; visible: !!page.reference.points; onClicked: { page.reference = ({}); page.workspaceEdited() } }
            Command { text: "초기화"; onClicked: { page.restoreState({}); page.workspaceEdited() } }
            Command { text: "CSV 저장"; mark: "save"; enabled: !!page.current.csv; onClicked: csv.open() }
    }
    viewport: ColumnLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.margins: 12
        spacing: 6
        Note {
            visible: !page.rows.length
            Layout.fillHeight: true
            verticalAlignment: Text.AlignVCenter
            horizontalAlignment: Text.AlignHCenter
            color: page.theme.mutedInk
            text: page.client.busy ? "계산 중…" : "조건을 설정하고 계산을 누르면 시간별 핵 수가 표시됩니다."
        }
        RowLayout {
            Layout.fillWidth: true
            visible: !!page.rows.length
            Label { text: "잔존 핵 수 (개)"; font.weight: Font.DemiBold }
            Item { Layout.fillWidth: true }
            CheckBox { id: logY; objectName: "decayLogY"; text: "로그 축"; onClicked: page.workspaceEdited() }
        }
        Flow {
            Layout.fillWidth: true; visible: !!page.rows.length; spacing: 8
            Repeater {
                model: page.series
                CopyResultLabel {
                    required property var modelData
                    required property int index
                    objectName: "decaySeries" + index
                    text: "● " + modelData.name
                    color: page.paletteLines[index%page.paletteLines.length]
                    font.bold: page.selectedNode === index
                    activeFocusOnTab: !!page.current.nodes && index < page.current.nodes.length
                    Keys.onReturnPressed: { page.selectedNode = index; page.workspaceEdited() }
                    font.underline: activeFocus
                    TapHandler {
                        enabled: !!page.current.nodes && index < page.current.nodes.length
                        onTapped: { page.selectedNode = index; page.workspaceEdited() }
                    }
                }
            }
        }
        Note {
            visible: !!page.rows.length && !!page.reference.series
            color: page.theme.mutedInk
            text: "점선 기준  ·  " + (page.reference.series || []).map(s => s.name).join("  /  ")
        }
        Canvas {
            id: plot
            objectName: "decayPlot"
            Layout.fillWidth: true; Layout.fillHeight: true; visible: !!page.current.points
            property var result: page.current
            property var referenceRun: page.reference
            readonly property color surface: page.theme.canvas
            onSurfaceChanged: requestPaint()
            property bool logarithmic: logY.checked
            onResultChanged: requestPaint()
            onReferenceRunChanged: requestPaint()
            onLogarithmicChanged: requestPaint()
            readonly property int labelSize: page.theme.body
            onLabelSizeChanged: requestPaint()
            onHeightChanged: requestPaint()
            onWidthChanged: requestPaint()
            onVisibleChanged: if (visible) requestPaint()
            onPaint: {
                const ctx = getContext("2d"); ctx.reset(); ctx.fillStyle=surface; ctx.fillRect(0,0,width,height)
                ctx.font = labelSize + "px " + page.theme.dataFont
                const left = Math.ceil(ctx.measureText("1.23456e+100").width) + 8
                const top = labelSize, w = width-left-8, h = height-top-labelSize-12
                if (!result.points || w <= 0 || h <= 0) return
                let lo = Infinity, hi = -Infinity, t0 = Infinity, t1 = -Infinity
                const runs = [result,referenceRun]
                for (const run of runs) for (const p of run.points || []) {
                    t0 = Math.min(t0,p.time_s); t1 = Math.max(t1,p.time_s)
                    for (const line of run.series) {
                        const y = p[line.key]
                        if (!logarithmic || y > 0) {
                            lo = Math.min(lo, logarithmic ? Math.log10(y) : y)
                            hi = Math.max(hi, logarithmic ? Math.log10(y) : y)
                        }
                    }
                }
                if (!isFinite(hi)) return
                if (!logarithmic) lo = 0
                if (hi === lo) { hi += 0.5; lo -= 0.5 }
                const dy = hi-lo, dt = t1-t0 || 1
                ctx.strokeStyle = page.theme.rule
                ctx.fillStyle = page.theme.mutedInk
                ctx.textAlign = "right"
                const ticks = Math.max(1, Math.min(5, Math.floor(h / (2 * labelSize))))
                for (let i = 0; i <= ticks; ++i) {
                    const value = lo + (i / ticks) * dy, y = top + h - (i / ticks) * h
                    ctx.fillText(page.format(logarithmic ? 10**value : value), left - 8, y + labelSize / 3)
                    if (page.theme.chartGrid || !i) {
                        ctx.beginPath(); ctx.moveTo(left, y); ctx.lineTo(left + w, y); ctx.stroke()
                    }
                }
                ctx.fillText(page.format(t1) + " s", left + w, height - 4)
                ctx.textAlign = "left"
                ctx.fillText(page.format(t0) + " s", left, height - 4)
                ctx.strokeStyle = page.theme.mutedInk
                if (result.half_life_s > 0) for (let k=1;k<=16;k++) {
                    const t = result.points[0].time_s+k*result.half_life_s
                    if (t>t1) break
                    const x = left+(t-t0)/dt*w
                    ctx.beginPath(); ctx.moveTo(x,top+h); ctx.lineTo(x,top+h-8); ctx.stroke()
                }
                runs.forEach(function(run,ri) {
                    (run.series || []).forEach(function(line,li) {
                        ctx.strokeStyle = page.paletteLines[li%page.paletteLines.length]
                        ctx.lineWidth = ri ? 1.5 : 2.5; ctx.setLineDash(ri ? [5,3] : [])
                        ctx.beginPath(); let started = false
                        for (const p of run.points) {
                            let y = p[line.key]
                            if (logarithmic && y<=0) { started=false; continue }
                            if (logarithmic) y = Math.log10(y)
                            const x = left+(p.time_s-t0)/dt*w, py = top+h-(y-lo)/dy*h
                            if (started) ctx.lineTo(x,py); else ctx.moveTo(x,py)
                            started = true
                        }
                        ctx.stroke()
                    })
                })
            }
        }
        Slider { Accessible.name: "시각 선택"; Layout.fillWidth: true; visible: page.rows.length > 0; from: 0; to: Math.max(1,page.rows.length-1); value: page.probe; stepSize: 1; onMoved: page.probe = Math.round(value) }
        CopyNote {
            visible: page.rows.length > 0
            text: "시각 " + page.format(page.point.time_s) + " s   ·   " +
                  page.series.map(x => x.name + " " + page.format(page.point[x.key]) + "개").join("   ·   ") +
                  "\n추적 핵종의 총 방사능 " + page.format(page.point.activity_bq) + " Bq" +
                  (page.current.nodes ? "   ·   " + page.current.nodes.map((n,i) => n.id + " " + page.format(page.point["a"+i+"_bq"]) + " Bq").join("   ·   ") : "")
        }
    }
    inspector: ColumnLayout {
        Layout.fillWidth: true
        spacing: 8
        Note { text: page.nuclide && kind.currentIndex !== 2 ? page.nuclide + " 실험 조건" : "실험 조건"; font.pixelSize: page.theme.body + 2; font.weight: Font.DemiBold }
        RowLayout {
            Layout.fillWidth: true
            Label { text: "초기량" }
            Field { id: amount; text: "1000"; Accessible.name: "초기 핵 수 또는 양" }
            ComboBox { id: unit; Accessible.name: "초기량 단위"; model: ["개","mol","g"]; Layout.preferredWidth: Math.round(84*page.theme.textScale); onActivated: page.edited() }
        }
        GridLayout {
            Layout.fillWidth: true
            columns: 2
            rowSpacing: 6
            columnSpacing: 8
            Label { text: "몰 질량 (g/mol)"; visible: unit.currentIndex === 2 }
            Field { id: molar; Accessible.name: "몰 질량 (g/mol)"; visible: unit.currentIndex === 2 }
            Label { text: "시간 단위" }
            ComboBox { id: clockUnit; Layout.fillWidth: true; Accessible.name: "시간 단위"; model: ["초","분","시간","일","년 (365.25일)"]; onActivated: { page.nuclide = ""; page.edited() } }
            Label { text: "초기 시각" }
            Field { id: start; Accessible.name: "초기 시각"; text: "0" }
            Label { text: "관찰 기간" }
            Field { id: duration; Accessible.name: "관찰 기간"; text: "50" }
            Label { visible: kind.currentIndex !== 2; text: "반감기" }
            Field {
                id: half; text: "10"
                visible: kind.currentIndex !== 2
                enabled: !stable.checked
                Accessible.name: "반감기"
                onTextEdited: page.nuclide = ""
            }
            CheckBox {
                id: stable; objectName: "decayStable"
                Layout.columnSpan: 2
                visible: kind.currentIndex !== 2
                text: "안정 핵종"
                onClicked: { page.nuclide = ""; page.edited() }
            }
            Label { visible: kind.currentIndex !== 2; text: "목표 잔존 비율" }
            Field { id: fraction; visible: kind.currentIndex !== 2; text: "0.5"; Accessible.name: "목표 잔존 비율" }
        }
        GridLayout {
            visible: kind.currentIndex === 1
            Layout.fillWidth: true
            columns: 2
            Label { text: "무작위 시드" }
            SpinBox { id: seed; Accessible.name: "무작위 시드"; Layout.fillWidth: true; from: 0; to: 2147483647; value: 42; editable: true; onValueModified: page.edited() }
            Label { text: "반복 횟수" }
            SpinBox { id: repeats; Accessible.name: "반복 횟수"; Layout.fillWidth: true; from: 2; to: 32; value: 12; onValueModified: page.edited() }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: page.theme.rule }
        ColumnLayout {
            visible: page.selectedNode >= 0 && !!page.current.nodes && page.selectedNode < page.current.nodes.length
            CopyNote {
                readonly property var node: (page.current.nodes || [])[page.selectedNode]
                text: !node ? "" : node.id + (node.half_life_s === null ? " · 안정 핵" : " · 반감기 " + page.format(node.half_life_s) + " s") +
                    (node.branches.length ? "   →   " + node.branches.map(b => b.to + " (" + page.format(100*b.fraction) + "%)").join(", ") : "")
            }
            WorkbenchButton {
                visible: !!page.current.dataset
                text: "핵종 열기"
                onClicked: page.nuclideRequested(page.current.nodes[page.selectedNode].id)
            }
        }
        CopyNote { visible: page.rows.length > 0 && !page.current.nodes; text: "잔존 비율 " + page.format(page.point.remaining_fraction) + "   ·   붕괴 비율 " + page.format(page.point.decayed_fraction) + "   ·   목표 비율 도달 시간 " + (page.current.target_time_s === null ? "도달하지 않음" : page.format(page.current.target_time_s) + " s") }
        CopyNote { visible: !!page.current.event_times_s; text: "첫 시행의 초기 붕괴 경과 시간(s) " + (page.current.event_times_s || []).slice(0,8).map(page.format).join(", ") + "   ·   선택한 시각의 표본 표준편차 " + page.format(page.point.sample_sd) + "개" }
        Note {
            visible: kind.currentIndex === 2
            text: example.currentIndex === 0 ? "가상 핵 A와 I의 반감기는 각각 10초이며 P는 안정합니다."
                : example.currentIndex === 1 ? "반감기 10초인 가상 핵 A가 B(70%) 또는 C(30%)로 바뀝니다. 두 딸핵은 안정합니다."
                : example.currentIndex === 2 ? "반감기 10초인 가상 핵 A의 분기 중 60%만 안정한 B로 확인한 예입니다. 남은 40%는 추적 밖입니다."
                : "규소-32 → 인-32 → 황-32. 두 단계 모두 베타 마이너스 붕괴입니다. NUBASE2020의 대표 반감기와 분기 비율을 사용합니다. 그래프는 핵만 셉니다."
        }
        Note { visible: kind.currentIndex === 1; text: "최대 2,000개의 가상 핵을 추적합니다. 개별 붕괴 시각은 무작위이며 시드를 바꾸면 다른 시행을 볼 수 있습니다." }
        Note { visible: !!page.current.points; text: "가로축은 시간(s), 세로축은 잔존 핵 수입니다. 점선은 보관한 기준, 세로 눈금은 현재 모형의 반감기입니다." }
        Note { text: "닫힌 표본에서 각 핵이 독립적으로 붕괴한다고 가정합니다. 핵 수는 집단의 기댓값이며 방사능 1 Bq는 초당 평균 붕괴 1회입니다." }
        Note { visible: !page.proMode && kind.currentIndex === 0; text: "무작위 붕괴와 붕괴 사슬은 프로 모드에서 선택할 수 있습니다." }
    }
}
