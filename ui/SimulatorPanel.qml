import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

ColumnLayout {
    id: panel
    objectName: "simulatorPanel"
    required property QtObject theme
    required property var equation
    signal edited()

    property bool used: false
    property string presetId: ""
    property var presets: []
    property var amounts: []
    property var measured: ({index:-1, value:"", unit:"g"})
    property var gas: ({reactants:[], products:[], side:"product", index:-1, temperature:"298.15", pressure:"1"})
    property var kinetic: defaultKinetics()
    property var amountResult: ({})
    property var kineticResult: ({})
    property var comparison: ({})
    property string pending: ""
    property string notice: ""
    readonly property var filtered: presets.filter(p => [p.title, p.equation, p.id, p.assumptions]
        .concat(p.reactants.concat(p.products).map(row => row.formula))
        .join(" ").toLowerCase().includes(search.text.trim().toLowerCase()))
    readonly property var selectedPreset: filtered[picker.currentIndex]
    readonly property var gasChoices: gasOptions(gas)
    readonly property bool showAmounts: modes.currentIndex === 0
    spacing: 0

    function defaultKinetics() {
        return {model:"irreversible", a0:"1", b0:"0", kf:"0.1", kr:"0.05", duration:"60",
                arrhenius:false, tref:"298.15", temperature:"298.15", ea_forward:"40", ea_reverse:"35"}
    }
    function species(row, i) {
        return row?.formula || (row?.graph ? "구조 " + (i + 1) : "")
    }
    function number(x) {
        return (typeof x === "number" && isFinite(x)) ? Number(x.toPrecision(6)).toString() : "—"
    }
    function numeric(value) {
        return String(value).trim() && Number.isFinite(Number(value)) ? Number(value) : null
    }
    function change(section) {
        used = true
        notice = ""
        if (pending === section) pending = ""
        if (section === "amounts") amountResult = {}
        if (section === "kinetics") kineticResult = {}
        edited()
    }
    function updateAmount(i, key, value) {
        const rows = amounts.slice()
        rows[i] = Object.assign({}, rows[i], {[key]:value})
        amounts = rows
        change("amounts")
    }
    function updateMeasurement(key, value) {
        measured = Object.assign({}, measured, {[key]:value})
        change("amounts")
    }
    function updateGas(key, value) {
        gas = Object.assign({}, gas, {[key]:value})
        change("amounts")
    }
    function gasOptions(draft) {
        const choices = []
        for (const side of ["reactant", "product"]) {
            const key = side + "s"
            draft[key].forEach((flag, index) => {
                if (flag) choices.push({side:side, index:index,
                    title:(side === "reactant" ? "반응물 · " : "생성물 · ") + species(equation[key][index], index)})
            })
        }
        return choices
    }
    function selectGas(side, index) {
        gas = Object.assign({}, gas, {side:side, index:index})
        change("amounts")
    }
    function flagGas(side, i, checked) {
        const key = side + "s"
        const flags = gas[key].slice()
        flags[i] = checked
        const next = Object.assign({}, gas, {[key]:flags})
        if (checked) {
            next.side = side
            next.index = i
        } else if (next.side === side && next.index === i) {
            const first = gasOptions(next)[0]
            next.side = first?.side || "product"
            next.index = first?.index ?? -1
        }
        gas = next
        change("amounts")
    }
    function updateKinetic(key, value) {
        kinetic = Object.assign({}, kinetic, {[key]:value})
        change("kinetics")
    }
    function resetEquation(preset) {
        if (pending === "amounts") pending = ""
        amountResult = {}
        notice = ""
        presetId = preset?.id || ""
        const supplied = preset?.amounts || []
        amounts = equation.reactants.map((r,i) => ({
            value:String(supplied[i]?.value ?? 1), unit:supplied[i]?.unit || "mol",
            purity:String(supplied[i]?.purity_percent ?? 100)}))
        const next = {reactants:equation.reactants.map((r,i) => (preset?.gas_reactant_indices || []).includes(i)),
            products:equation.products.map((r,i) => (preset?.gas_product_indices || []).includes(i)),
            temperature:"298.15", pressure:"1"}
        const first = gasOptions(next)[0]
        gas = Object.assign(next, {side:first?.side || "product", index:first?.index ?? -1})
        measured = {index:equation.products.length ? 0 : -1, value:"", unit:"g"}
    }
    function snapshot() {
        if (!used) return null
        return {preset_id:presetId, amounts:amounts, measured:measured, gas:gas, kinetics:kinetic,
                stoich_result:amountResult, kinetic_result:kineticResult, comparison:comparison}
    }
    function restore(saved) {
        pendingPreset = ""; pending = ""; notice = ""; used = !!saved
        resetEquation(null)
        kinetic = defaultKinetics()
        kineticResult = {}; comparison = {}
        modes.currentIndex = 0
        if (saved) {
            presetId = saved.preset_id
            amounts = saved.amounts; measured = saved.measured
            gas = Object.assign({}, gas, saved.gas)
            kinetic = saved.kinetics
            amountResult = saved.stoich_result; kineticResult = saved.kinetic_result; comparison = saved.comparison
            if (kineticResult.operation || comparison.operation) modes.currentIndex = 1
        }
    }
    function request(kind, input) {
        if (simulatorChemistry.busy) return
        pending = kind
        notice = ""
        simulatorChemistry.requestSimulation(input)
    }
    property string pendingPreset: ""
    function openPreset(id) {
        if (presets.length) usePreset(presets.find(p => p.id === id))
        else { pendingPreset=id; request("presets",{operation:"presets"}) }
    }
    function applyPreset() { usePreset(selectedPreset) }
    function usePreset(p) {
        if (!p) return
        if (!p.reactants.length) {
            modes.currentIndex = 1
            kinetic = defaultKinetics()
            change("kinetics")
        } else {
            used = true
            equation.loadSimulationPreset(p)
        }
    }
    function runAmounts() {
        const data = {operation:"amounts",
            reaction:{reactants:equation.input(equation.reactants), products:equation.input(equation.products)},
            amounts:amounts.map(a => ({value:numeric(a.value), unit:a.unit, purity_percent:numeric(a.purity)})),
            gas_reactant_indices:gasChoices.filter(g => g.side === "reactant").map(g => g.index),
            gas_product_indices:gasChoices.filter(g => g.side === "product").map(g => g.index)}
        if ((measured.assumed || "").trim())
            data.recovery = {product_index:measured.index, percent:numeric(measured.assumed)}
        if (measured.value.trim()) data.measured = {product_index:measured.index, value:numeric(measured.value), unit:measured.unit}
        if (gasChoices.length)
            data.gas = {[gas.side + "_index"]:gas.index, temperature_k:numeric(gas.temperature), pressure_atm:numeric(gas.pressure)}
        request("amounts", data)
    }
    function runKinetics() {
        const k = kinetic
        const data = {operation:"kinetics", model:k.model, a0_m:numeric(k.a0), b0_m:numeric(k.b0),
            kf_s:numeric(k.kf), duration_s:numeric(k.duration), points:101,
            run_label: comparison.operation ? (comparison.run_label === "실행 1" ? "실행 2" : "실행 1") : "실행 1"}
        if (k.model === "reversible") data.kr_s = numeric(k.kr)
        if (k.arrhenius) {
            data.arrhenius = {temperature_k:numeric(k.temperature), reference_k:numeric(k.tref),
                ea_forward_kj_mol:numeric(k.ea_forward)}
            if (k.model === "reversible") data.arrhenius.ea_reverse_kj_mol = numeric(k.ea_reverse)
        }
        request("kinetics", data)
    }
    function pinRun() {
        if (!kineticResult.operation) return
        comparison = kineticResult
        used = true
        edited()
    }
    function csvText(kind) {
        if ((kind || (modes.currentIndex === 0 ? "amounts" : "kinetics")) === "amounts")
            return amountResult.csv || ""
        const baseline = comparison.csv || ""
        const current = kineticResult.csv || ""
        if (!baseline || baseline === current) return current
        if (!current) return baseline
        return baseline.replace(/[\r\n]+$/, "") + "\n" + current.slice(current.indexOf("\n") + 1)
    }
    function saveCsv(url, overwrite) {
        const ok = simulatorChemistry.saveSimulationCsv(url, csvText(), overwrite)
        notice = ok ? "CSV를 저장했습니다. " + url.toString() : simulatorChemistry.errorText
        return ok
    }
    Connections {
        target: simulatorChemistry
        function onResultChanged() {
            const r = simulatorChemistry.simulationResult
            if (!panel.pending || r.operation !== panel.pending) return
            panel.pending = ""
            if (r.operation === "presets") {
                panel.presets = r.presets
                picker.currentIndex = panel.filtered.length ? 0 : -1
                if (panel.pendingPreset) { const id=panel.pendingPreset; panel.pendingPreset=""; panel.openPreset(id) }
            } else {
                if (r.operation === "amounts") panel.amountResult = r
                else panel.kineticResult = r
                panel.used = true
                panel.edited()
            }
        }
        function onErrorChanged() {
            if (!panel.pending || !simulatorChemistry.errorText) return
            panel.notice = simulatorChemistry.errorText
            panel.pending = ""
        }
    }
    Native.FileDialog {
        id: csvDialog
        title: modes.currentIndex === 0 ? "반응량 CSV 저장" : "시간별 농도 CSV 저장"
        fileMode: Native.FileDialog.SaveFile
        nameFilters: ["CSV (*.csv)"]
        defaultSuffix: "csv"
        onAccepted: panel.saveCsv(selectedFile, true)
    }
    component Info: Label {
        color: panel.theme.mutedInk
        Layout.fillWidth: true
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        visible: text.length > 0
    }
    component CopyInfo: CopyResultLabel {
        color: panel.theme.mutedInk
        Layout.fillWidth: true
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        visible: text.length > 0
    }
    component Heading: Label {
        color: panel.theme.ink
        font.bold: true
        font.pixelSize: panel.theme.body + 2
    }
    component Field: StudioField {
        Layout.preferredWidth: 92
        font.family: panel.theme.dataFont
        maximumLength: 32
        selectByMouse: true
    }
    component Pane: ScrollView {
        Layout.fillHeight: true
        contentWidth: availableWidth
        padding: 12
        clip: true
    }
    component Rule: Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: panel.theme.rule }
    component Parameter: RowLayout {
        required property string label
        required property string keyName
        required property string fieldName
        Layout.fillWidth: true
        spacing: 8
        Label { text: parent.label; color: panel.theme.mutedInk; Layout.fillWidth: true; wrapMode: Text.Wrap }
        Field {
            Accessible.name: parent.label
            objectName: parent.fieldName
            text: panel.kinetic[parent.keyName]
            onTextEdited: panel.updateKinetic(parent.keyName, text)
        }
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.margins: 4
        spacing: 8
        TabBar {
            id: modes
            Layout.preferredWidth: 300 * panel.theme.textScale
            WorkspaceTab { objectName: "simAmountsTab"; text: "반응량 · 수율" }
            WorkspaceTab { objectName: "simKineticsTab"; text: "농도 · 속도 모델" }
        }
        Item { Layout.fillWidth: true }
        WorkbenchButton {
            objectName: "simExportCsv"; text: modes.currentIndex === 0 ? "반응량 CSV 저장…" : "시간별 농도 CSV 저장…"
            enabled: modes.currentIndex === 0 ? !!panel.amountResult.csv : !!(panel.kineticResult.csv || panel.comparison.csv)
            onClicked: csvDialog.open()
        }
    }
    Rule {}
    CopyInfo {
        objectName: "simStatus"
        Layout.margins: 8
        color: panel.notice ? panel.theme.warning : panel.theme.mutedInk
        text: panel.notice || (panel.pending ? "계산 중…" : "")
    }
    RowLayout {
        visible: panel.showAmounts
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 0
        Pane {
            id: amountsEditor
            Layout.fillWidth: true
            ColumnLayout {
                width: amountsEditor.availableWidth
                spacing: 8
                RowLayout {
                    Layout.fillWidth: true
                    WorkbenchButton {
                        objectName: "simLoadPresets"; text: "오프라인 예제 열기"
                        visible: !panel.presets.length
                        enabled: !simulatorChemistry.busy
                        onClicked: panel.request("presets", {operation:"presets"})
                    }
                }
                GridLayout {
                    Layout.fillWidth: true
                    columns: amountsEditor.availableWidth >= 490 * panel.theme.textScale ? 3 : 1
                    StudioField {
                        id: search; objectName: "simPresetSearch"
                        visible: panel.presets.length > 0
                        Layout.preferredWidth: 160 * panel.theme.textScale; placeholderText: "물질명 · 반응식 검색"
                        onTextChanged: picker.currentIndex = panel.filtered.length ? 0 : -1
                    }
                    ComboBox {
                        id: picker; objectName: "simPresetPicker"
                        visible: search.visible; Layout.fillWidth: true
                        model: panel.filtered; textRole: "title"
                    }
                    WorkbenchButton {
                        objectName: "simUsePreset"; text: "선택한 예제 적용"
                        visible: search.visible; enabled: !!panel.selectedPreset
                        onClicked: panel.applyPreset()
                    }
                }
                CopyInfo {
                    text: panel.selectedPreset ? panel.selectedPreset.equation + "   " + panel.selectedPreset.assumptions
                        + "\n출처 · " + panel.selectedPreset.source :
                        (search.visible ? "검색 결과가 없습니다." : "반응식 편집에서 작성·적용한 식을 사용하거나 교육용 예제를 선택하세요.")
                }
                Rule {}
                Heading { text: "반응물 투입량" }
                Info { visible: !panel.equation.reactants.length; text: "반응식이 비어 있습니다." }
                Repeater {
                    model: panel.equation.reactants.length
                    GridLayout {
                        id: inputRow
                        required property int index
                        Layout.fillWidth: true
                        columns: amountsEditor.availableWidth >= 560 * panel.theme.textScale ? 6 : 3
                        columnSpacing: 8
                        Label {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 108
                            wrapMode: Text.Wrap
                            text: panel.species(panel.equation.reactants[inputRow.index],inputRow.index)
                            color: panel.theme.ink
                        }
                        Field {
                            Accessible.name: "투입량"
                            objectName: "simAmount" + inputRow.index
                            text: panel.amounts[inputRow.index]?.value ?? ""
                            onTextEdited: panel.updateAmount(inputRow.index, "value", text)
                        }
                        ComboBox {
                            Layout.preferredWidth: 84 * panel.theme.textScale
                            objectName: "simUnit" + inputRow.index; model: ["mol","g"]
                            currentIndex: panel.amounts[inputRow.index]?.unit === "g" ? 1 : 0
                            onActivated: panel.updateAmount(inputRow.index,"unit",currentText)
                        }
                        Label { text: "순도 (%)"; color: panel.theme.mutedInk }
                        Field {
                            Accessible.name: "순도 (%)"
                            objectName: "simPurity" + inputRow.index; text: panel.amounts[inputRow.index]?.purity ?? ""
                            onTextEdited: panel.updateAmount(inputRow.index, "purity", text)
                        }
                        CheckBox {
                            objectName: "simGasReactant" + inputRow.index
                            text: "기체 반응물"
                            checked: panel.gas.reactants[inputRow.index] || false
                            onToggled: panel.flagGas("reactant", inputRow.index, checked)
                        }
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: panel.equation.products.length > 0
                    spacing: 8
                    Rule {}
                    Heading { text: "생성물 측정 · 기체 부피" }
                    GridLayout {
                        Layout.fillWidth: true
                        columns: amountsEditor.availableWidth >= 486 * panel.theme.textScale ? 4 : 2
                        columnSpacing: 8
                        Label { text: "실측 생성물"; color: panel.theme.ink }
                        ComboBox {
                            objectName: "simMeasuredProduct"; Layout.fillWidth: true; Layout.preferredWidth: 140
                            model: panel.equation.products.map((p,i) => panel.species(p,i))
                            currentIndex: panel.measured.index
                            onActivated: index => panel.updateMeasurement("index",index)
                        }
                        Field {
                            objectName: "simMeasuredAmount"; placeholderText: "선택 입력"; text: panel.measured.value
                            onTextEdited: panel.updateMeasurement("value",text)
                        }
                        ComboBox {
                            objectName: "simMeasuredUnit"; model: ["mol","g"]; currentIndex: panel.measured.unit === "g" ? 1 : 0
                            onActivated: panel.updateMeasurement("unit",currentText)
                        }
                    }
                    RowLayout {
                        Label { text: "가정 수율 (%)"; color: panel.theme.ink }
                        Field {
                            objectName: "simAssumedYield"; placeholderText: "0~100"
                            text: panel.measured.assumed || ""
                            onTextEdited: panel.updateMeasurement("assumed", text)
                        }
                    }
                    Label { color: panel.theme.mutedInk; text: "기체로 취급할 생성물" }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        Repeater {
                            model: panel.equation.products.length
                            CheckBox {
                                required property int index
                                objectName: "simGasProduct" + index
                                text: panel.species(panel.equation.products[index],index)
                                checked: panel.gas.products[index] || false
                                onToggled: panel.flagGas("product",index,checked)
                            }
                        }
                    }
                    GridLayout {
                        Layout.fillWidth: true
                        columns: amountsEditor.availableWidth >= 650 * panel.theme.textScale ? 6 : 2
                        columnSpacing: 8
                        visible: panel.gasChoices.length > 0
                        Label { text: "부피 계산 대상"; color: panel.theme.ink }
                        ComboBox {
                            objectName: "simGasSelected"; Layout.preferredWidth: 160
                            model: panel.gasChoices; textRole: "title"
                            currentIndex: panel.gasChoices.findIndex(g => g.side === panel.gas.side && g.index === panel.gas.index)
                            onActivated: index => panel.selectGas(panel.gasChoices[index].side, panel.gasChoices[index].index)
                        }
                        Label { text: "온도 (K)"; color: panel.theme.mutedInk }
                        Field { objectName:"simGasTemperature"; text:panel.gas.temperature; onTextEdited:panel.updateGas("temperature",text) }
                        Label { text: "압력 (atm)"; color: panel.theme.mutedInk }
                        Field { objectName:"simGasPressure"; text:panel.gas.pressure; onTextEdited:panel.updateGas("pressure",text) }
                    }
                }
                StudioAction {
                    theme: panel.theme
                    primary: true
                    objectName: "simRunStoich"; text: "반응량 계산"
                    enabled: panel.equation.reactants.length > 0 && panel.equation.products.length > 0 && !simulatorChemistry.busy
                    onClicked: panel.runAmounts()
                }
            }
        }
        Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: panel.theme.rule }
        Pane {
            id: results
            Layout.preferredWidth: Math.min(panel.width * 0.38, 354 * panel.theme.textScale)
            background: Rectangle { color: panel.theme.graphite }
            ColumnLayout {
                width: results.availableWidth
                spacing: 8
                Heading { text: "반응량 결과" }
                Info {
                    visible: !panel.amountResult.operation
                    text: "반응물의 투입량과 순도를 입력하고 반응량을 계산하면 한계 반응물, 잔량과 이론 생성량을 확인할 수 있습니다."
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: !!panel.amountResult.operation
                    spacing: 8
                    CopyInfo {
                        objectName: "simResultSummary"; color: panel.theme.ink
                        text: {
                            const r = panel.amountResult
                            if (!r.operation) return ""
                            const limiting = r.limiting_indices.map(i => r.reactants[i].formula).join(" · ")
                            return "한계 반응물  " + limiting + "\n반응 진행량 ξ  " + panel.number(r.extent_mol) + " mol"
                        }
                    }
                    Repeater {
                        model: panel.amountResult.reactants || []
                        CopyInfo {
                            required property var modelData
                            text: modelData.formula + "   " + panel.number(modelData.molar_mass) + " g/mol   |   순물질 "
                                + panel.number(modelData.initial_mol) + " mol   |   n/계수 " + panel.number(modelData.ratio_mol)
                                + " mol   |   소모 " + panel.number(modelData.consumed_mol) + " mol   |   잔량 "
                                + panel.number(modelData.remaining_mol) + " mol (" + panel.number(modelData.remaining_g) + " g)"
                        }
                    }
                    Repeater {
                        model: panel.amountResult.products || []
                        CopyInfo {
                            required property var modelData
                            text: modelData.formula + "   " + panel.number(modelData.molar_mass) + " g/mol   |   이론 생성량 "
                                + panel.number(modelData.theoretical_mol) + "\u00a0mol (" + panel.number(modelData.theoretical_g) + "\u00a0g)"
                        }
                    }
                    CopyInfo {
                        readonly property var m: panel.amountResult.measured
                        text: m ? "실측량  " + m.value + " " + m.unit + "   |   실측 수율  "
                            + (m.yield_percent === null ? "계산 불가 (이론 생성량 0 mol)" : panel.number(m.yield_percent) + " %") : ""
                    }
                    CopyInfo {
                        readonly property var r: panel.amountResult.recovery
                        text: r ? "가정 수율 " + panel.number(r.percent) + " % 적용 시 "
                            + panel.amountResult.products[r.product_index].formula + " 예상 회수량 "
                            + panel.number(r.expected_mol) + " mol" : ""
                    }
                    CopyInfo {
                        readonly property var g: panel.amountResult.gas
                        text: g ? g.formula + (g.basis === "initial" ? " 초기 투입량" : " 이론 생성량")
                            + " 기준 이상기체 부피  " + panel.number(g.volume_l) + " L   ·   "
                            + panel.number(g.amount_mol) + " mol, " + g.temperature_k + " K, " + g.pressure_atm + " atm" : ""
                    }
                    CopyInfo { text: panel.amountResult.assumptions || "" }
                    CopyInfo { text: panel.amountResult.source ? "출처 · " + panel.amountResult.source : "" }
                }
            }
        }
    }
    RowLayout {
        visible: !panel.showAmounts
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 0
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: panel.theme.canvas
            ColumnLayout {
                anchors.fill: parent
                spacing: 0
                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: 8
                    spacing: 8
                    Heading { text: "시간별 농도" }
                    Item { Layout.fillWidth: true }
                    WorkbenchButton {
                        objectName:"simRunComparison"; text:"비교 고정"
                        enabled: !!panel.kineticResult.operation && panel.kineticResult.csv !== panel.comparison.csv
                        onClicked:panel.pinRun()
                    }
                    WorkbenchButton {
                        objectName:"simClearComparison"; text:"기준 해제"; visible:!!panel.comparison.operation
                        onClicked:{ panel.comparison = {}; panel.edited() }
                    }
                    StudioAction { theme: panel.theme; mark: "fit"; onlyIcon: true; text: "그래프 맞춤"; onClicked: plot.reset() }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 12
                    Layout.rightMargin: 12
                    Layout.bottomMargin: 8
                    spacing: 12
                    Label { text:"[A]"; color:plot.colorA }
                    Label { text:"[B]"; color:plot.colorB }
                    CopyInfo {
                        color: panel.theme.mutedInk
                        text: (panel.kineticResult.operation ? "굵은 선  " + panel.kineticResult.run_label : "")
                            + (panel.comparison.operation ? "    가는 선  비교 기준 " + panel.comparison.run_label : "")
                    }
                }
                ConcentrationPlot {
                    id: plot
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 160
                    theme: panel.theme
                    currentRun: panel.kineticResult
                    referenceRun: panel.comparison
                }
                Rule { visible: runDetails.visible }
                ScrollView {
                    id: runDetails
                    visible: !!(panel.kineticResult.operation || panel.comparison.operation)
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(panel.height * 0.34, runGrid.implicitHeight + 24)
                    contentWidth: availableWidth
                    padding: 12
                    clip: true
                    background: Rectangle { color: panel.theme.panel }
                    GridLayout {
                        id: runGrid
                        width: runDetails.availableWidth
                        columns: runDetails.availableWidth >= 460 * panel.theme.textScale ? 2 : 1
                        columnSpacing: 16
                        Repeater {
                          model: [panel.kineticResult, panel.comparison]
                            ColumnLayout {
                                required property var modelData
                                required property int index
                                readonly property var run: modelData
                                visible: !!run.operation
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                Layout.alignment: Qt.AlignTop
                                CopyInfo {
                                    objectName: parent.index === 0 ? "simKineticSummary" : "simReferenceSummary"
                                    color: panel.theme.ink
                                    text: {
                                        const r = parent.run
                                        if (!r.operation) return ""
                                        const p = r.inputs
                                        const rev = r.model === "reversible"
                                        const last = r.points[r.points.length - 1]
                                        return (parent.index === 0 ? "현재 · " : "비교 기준 · ") + r.run_label + (rev ? "   A ⇌ B" : "   A → B")
                                            + "\n초기 [A] " + panel.number(p.a0_m) + ", [B] " + panel.number(p.b0_m) + " mol/L"
                                            + "\n" + panel.number(p.duration_s) + " s 후 [A] " + panel.number(last.a_m)
                                            + ", [B] " + panel.number(last.b_m) + " mol/L"
                                            + "\n종료 시 정반응 속도 " + panel.number(last.forward_m_s)
                                            + (rev ? ", 역반응 속도 " + panel.number(last.reverse_m_s) : "") + " mol/(L·s)"
                                            + "\n적용 k 정방향 " + panel.number(r.kf_s) + " s⁻¹"
                                            + (rev ? ", 역방향 " + panel.number(r.kr_s) + " s⁻¹" : "")
                                            + "\n" + (rev ? "평형까지 농도차 반감기 " : "A의 반감기 ")
                                            + (r.half_life_s === null ? "정의되지 않음" : panel.number(r.half_life_s) + " s")
                                            + (rev ? "\n평형 [A] " + panel.number(r.equilibrium_a_m) + ", [B] " + panel.number(r.equilibrium_b_m)
                                              + " mol/L\n평형상수 K = k정/k역  "
                                              + (r.equilibrium_constant === null ? "정의되지 않음" : panel.number(r.equilibrium_constant))
                                              + "\n평형 정반응 속도 " + panel.number(r.equilibrium_forward_m_s)
                                              + " / 역반응 속도 " + panel.number(r.equilibrium_reverse_m_s) + " mol/(L·s)" : "")
                                            + (p.arrhenius ? "\nArrhenius  " + p.arrhenius.reference_k + " → " + p.arrhenius.temperature_k
                                              + " K   |   기준 k 정방향 " + p.kf_s + (rev ? ", 역방향 " + p.kr_s : "")
                                              + " s⁻¹   |   Eₐ 정방향 " + p.arrhenius.ea_forward_kj_mol
                                              + (rev ? ", 역방향 " + p.arrhenius.ea_reverse_kj_mol : "") + " kJ/mol" : "")
                                    }
                                }
                                CopyInfo { text: parent.run.assumptions || "" }
                                CopyInfo { text: parent.run.source ? "출처 · " + parent.run.source : "" }
                            }
                        }
                    }
                }
            }
        }
        Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: panel.theme.rule }
        Pane {
            id: kineticControls
            Layout.preferredWidth: Math.min(panel.width * 0.44, 308 * panel.theme.textScale)
            ColumnLayout {
                width: kineticControls.availableWidth
                spacing: 8
                Heading { text: "1차 반응 속도 모델" }
                ComboBox {
                    Layout.fillWidth: true
                    objectName: "simKineticModel"; model: ["비가역  A → B","가역  A ⇌ B"]
                    currentIndex: panel.kinetic.model === "reversible" ? 1 : 0
                    onActivated: index => panel.updateKinetic("model",index === 1 ? "reversible" : "irreversible")
                }
                WorkbenchButton {
                    objectName: "simReversePreset"; text: "역반응 우세 예제"
                    onClicked: {
                        panel.kinetic = Object.assign(panel.defaultKinetics(), {model:"reversible", a0:"0", b0:"1", kf:"0.02", kr:"0.2"})
                        panel.change("kinetics")
                    }
                }
                Parameter { label:"[A]₀ (mol/L)"; keyName:"a0"; fieldName:"simInitialA" }
                Parameter { label:"[B]₀ (mol/L)"; keyName:"b0"; fieldName:"simInitialB" }
                Parameter { label:"k 정방향 (s⁻¹)"; keyName:"kf"; fieldName:"simForwardRate" }
                Parameter { label:"k 역방향 (s⁻¹)"; keyName:"kr"; fieldName:"simReverseRate"; visible:panel.kinetic.model === "reversible" }
                Parameter { label:"종료 시간 (s)"; keyName:"duration"; fieldName:"simDuration" }
                CheckBox {
                    objectName: "simArrhenius"; text: "Arrhenius 온도 보정"
                    checked: panel.kinetic.arrhenius
                    onToggled: panel.updateKinetic("arrhenius",checked)
                }
                ColumnLayout {
                    visible: panel.kinetic.arrhenius
                    Layout.fillWidth: true
                    spacing: 8
                    Parameter { label:"기준 온도 (K)"; keyName:"tref"; fieldName:"simReferenceTemperature" }
                    Parameter { label:"계산 온도 (K)"; keyName:"temperature"; fieldName:"simKineticTemperature" }
                    Parameter { label:"정방향 Eₐ (kJ/mol)"; keyName:"ea_forward"; fieldName:"simForwardEa" }
                    Parameter { label:"역방향 Eₐ (kJ/mol)"; keyName:"ea_reverse"; fieldName:"simReverseEa"; visible:panel.kinetic.model === "reversible" }
                }
                StudioAction {
                    theme: panel.theme
                    primary: true
                        objectName:"simRunKinetics"; text:"농도 곡선 계산"
                        enabled: !simulatorChemistry.busy
                        onClicked:panel.runKinetics()
                    }
                Info {
                    text: "A와 B는 독립적인 교육용 종입니다. 속도상수는 예시 입력값이며 현재 반응식의 실험 데이터가 아닙니다."
                }
            }
        }
    }
}
