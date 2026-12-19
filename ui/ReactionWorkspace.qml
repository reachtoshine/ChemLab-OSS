import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: page
    objectName: "reactionWorkspace"
    required property QtObject theme
    signal edited()
    signal editorRequested()
    property var reactants: []
    property var products: []
    property var provenance: null
    property var result: ({})
    property var rules: []
    property var preview: ({})
    property string requestOperation: ""
    readonly property var selectedRule: rules[rulePicker.currentIndex]
    readonly property var candidate: (preview.candidates || [])[candidatePicker.currentIndex]
    property string notice: ""
    property int editRevision: 0
    property int requestRevision: -1
    readonly property bool canAdd: reactants.length + products.length < 12
    readonly property bool ready: reactants.length > 0 && products.length > 0 && !reactionChemistry.busy
    color: theme.panel
    clip: true

    function sideText(rows) {
        return rows.map(row => {
            const formula = row.formula ? theme.formula(row.formula) : "구조(" + (row.graph?.atoms?.length || 0) + "원자)"
            return (row.coefficient > 1 ? row.coefficient + " " : "") + formula
        }).join("  +  ")
    }
    function restore(r) {
        invalidate()
        reactants = r?.reactants || []
        products = r?.products || []
        provenance = r?.provenance || null
        simulator.restore(r?.simulation)
        workspaceMode.currentIndex = r?.simulation ? 1 : 0
    }
    function openPreset(id) { workspaceMode.currentIndex=1; simulator.openPreset(id) }
    function simulationState() { return simulator.snapshot() }
    function loadSimulationPreset(preset) {
        reactants = preset.reactants
        products = preset.products
        provenance = null
        invalidate()
        simulator.resetEquation(preset)
        edited()
    }
    function dismissPreview() {
        requestOperation = ""
        preview = {}
    }
    function invalidate() {
        editRevision++
        dismissPreview()
        result = {}
        notice = ""
        replaceEditor.close()
    }
    function change(side, rows) {
        if (side === "reactants") reactants = rows
        else products = rows
        provenance = null
        invalidate(); simulator.resetEquation(null); edited()
    }
    function replace(side, index, row) {
        const list = page[side].slice()
        if (row === null) list.splice(index,1)
        else list[index] = row
        change(side, list)
    }
    function input(rows) {
        return rows.map(p => p.graph ? {coefficient:p.coefficient, molblock:p.molblock}
            : {coefficient:p.coefficient, formula:p.formula})
    }
    function calculate(solve) {
        if (!ready) return
        dismissPreview()
        requestOperation = "balance"
        requestRevision = editRevision
        result = {}; notice = ""
        reactionChemistry.analyzeReaction({reactants:input(reactants), products:input(products), solve:solve})
    }
    function applySolution() {
        const coefficients = result.coefficients
        if (!coefficients || coefficients.length !== reactants.length + products.length) return
        const offset = reactants.length
        reactants = reactants.map((p,i) => Object.assign({}, p, {coefficient:coefficients[i]}))
        products = products.map((p,i) => Object.assign({}, p, {coefficient:coefficients[offset+i]}))
        provenance = null
        invalidate(); simulator.resetEquation(null); edited(); calculate(false)
    }
    function requestRules(operation) {
        if (reactionChemistry.busy) return
        const request = {operation: operation}
        if (operation === "generate") {
            if (!selectedRule || !reactants.length) return
            request.rule_id = selectedRule.id
            request.version = selectedRule.version
            request.reactants = input(reactants)
        }
        preview = {}; notice = ""
        requestOperation = operation
        requestRevision = editRevision
        reactionChemistry.requestRules(request)
    }
    function applyCandidate() {
        const c = candidate
        if (!c?.balance?.balanced || requestRevision !== editRevision || !selectedRule) return
        const mapped = []
        const generated = []
        for (let i = 0; i < reactants.length; ++i) {
            const p = reactants[i]
            const next = p.graph ? moleculeModel.participantWithMaps(p, c.reactant_maps[i]) : p
            if (p.graph && !next.graph) { notice = "반응물의 원자 매핑을 적용할 수 없습니다."; return }
            mapped.push(next)
        }
        for (const p of c.products) {
            const next = moleculeModel.participantFromMolblock(p.molblock)
            if (!next.graph) { notice = "생성물 구조를 열 수 없습니다."; return }
            generated.push(Object.assign({}, next, {coefficient:p.coefficient}))
        }
        reactants = mapped
        products = generated
        provenance = {rule_id:selectedRule.id, version:selectedRule.version, name:selectedRule.name, mapping_scope:c.mapping_scope}
        invalidate()
        simulator.resetEquation(null)
        result = c.balance
        edited()
    }
    function bondChanges(mapping) {
        if (!mapping) return ""
        const lines = [mapping.message || ""]
        for (const pair of [["formed","형성"],["broken","절단"],["changed","결합 차수 변경"]]) {
            for (const b of mapping[pair[0]] || [])
                lines.push(pair[1] + "   " + b.a + "–" + b.b + "   " + (b.before ?? "∅") + " → " + (b.after ?? "∅"))
        }
        return lines.join("\n")
    }
    function openProduct(index) {
        const p = products[index]
        if (provenance && p?.molblock && moleculeModel.loadFromMolblock(p.molblock)) editorRequested()
    }
    Dialog {
        id: replaceEditor; parent: Overlay.overlay; anchors.centerIn: parent; modal: true
        implicitWidth: 440
        property int productIndex: -1
        title: "편집기의 구조를 생성물로 바꿀까요?"
        contentItem: Label { text: "현재 구조는 편집기의 실행 취소로 복원할 수 있습니다."; padding: 12 }
        footer: RowLayout {
            WorkbenchButton { objectName: "cancelOpenRuleProduct"; text: "취소"; onClicked: replaceEditor.reject() }
            WorkbenchButton { objectName: "confirmOpenRuleProduct"; text: "생성물 열기"; onClicked: replaceEditor.accept() }
        }
        onAccepted: page.openProduct(productIndex)
    }
    Connections {
        target: reactionChemistry
        function onResultChanged() {
            if (page.requestRevision !== page.editRevision) return
            if (page.requestOperation === "balance") {
                page.result = reactionChemistry.reactionResult || {}
                return
            }
            const reply = reactionChemistry.ruleResult
            if (!page.requestOperation || reply.operation !== page.requestOperation) return
            if (reply.operation === "catalog") {
                page.rules = reply.rules
                rulePicker.currentIndex = page.rules.length ? 0 : -1
            } else {
                page.preview = reply
                candidatePicker.currentIndex = (reply.candidates || []).length ? 0 : -1
            }
            page.requestOperation = ""
        }
        function onErrorChanged() {
            if (page.requestOperation && page.requestRevision === page.editRevision) {
                page.notice = reactionChemistry.errorText
                if (page.notice) page.requestOperation = ""
            }
        }
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        TabBar {
            id: workspaceMode
            Layout.fillWidth: true
            WorkspaceTab { objectName: "equationEditorTab"; text: "반응식 편집 · 보존 검사" }
            WorkspaceTab { objectName: "simulatorTab"; text: "반응 시뮬레이터" }
        }
        ScrollView {
            id: equationPreview
            visible: workspaceMode.currentIndex === 0 || simulator.showAmounts && (page.reactants.length || page.products.length)
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(page.height * 0.24, equationText.implicitHeight + 24)
            contentWidth: availableWidth
            padding: 12
            clip: true
            background: Rectangle { color: page.theme.canvas }
            RowLayout {
                id: equationText
                width: equationPreview.availableWidth
                spacing: 12
                Label {
                    Layout.fillWidth: true; Layout.preferredWidth: 1
                    horizontalAlignment: Text.AlignRight
                    text: page.sideText(page.reactants) || "반응물"
                    textFormat: Text.PlainText; wrapMode: Text.WrapAnywhere
                    font.pixelSize: page.theme.heading; color: page.reactants.length ? page.theme.ink : page.theme.mutedInk
                }
                Label { text: "→"; color: page.theme.mutedInk; font.pixelSize: page.theme.heading }
                Label {
                    Layout.fillWidth: true; Layout.preferredWidth: 1
                    text: page.sideText(page.products) || "생성물"
                    textFormat: Text.PlainText; wrapMode: Text.WrapAnywhere
                    font.pixelSize: page.theme.heading; color: page.products.length ? page.theme.ink : page.theme.mutedInk
                }
            }
        }
        Rectangle { visible: equationPreview.visible; Layout.fillWidth: true; implicitHeight: 1; color: page.theme.rule }
        SimulatorPanel {
            id: simulator
            Layout.preferredWidth: 0
            Layout.preferredHeight: 0
            visible: workspaceMode.currentIndex === 1
            Layout.fillWidth: true
            Layout.fillHeight: true
            theme: page.theme
            equation: page
            onEdited: page.edited()
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: workspaceMode.currentIndex === 0
            spacing: 0
            ScrollView {
                id: editorScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: availableWidth
                padding: 12
                ColumnLayout {
                    width: editorScroll.availableWidth
                    spacing: 8
                    RowLayout {
                        Layout.fillWidth: true
                        WorkbenchButton { text: "분자 편집기 열기"; onClicked: page.editorRequested() }
                        WorkbenchButton {
                            objectName: "reactionExample"; text: "탄산칼슘 예제"; enabled: !page.reactants.length && !page.products.length
                            onClicked: {
                                page.change("reactants", [{formula:"CaCO3", coefficient:1}])
                                page.change("products", [{formula:"CaO", coefficient:1},{formula:"CO2", coefficient:1}])
                            }
                        }
                    }
                    Label {
                        Layout.fillWidth: true; color: page.theme.mutedInk
                        text: "화학식 예: CaCO3, Ca(OH)2, NH4+, Ca^2+. 구조는 분자 편집기에서 그리거나 SMILES로 가져온 후 추가하세요."
                        wrapMode: Text.Wrap
                    }
                    GridLayout {
                        Layout.fillWidth: true
                        columns: editorScroll.availableWidth >= 640 * page.theme.textScale ? 2 : 1
                        columnSpacing: 24
                        rowSpacing: 12
                        Repeater {
                            model: ["reactants","products"]
                            ColumnLayout {
                                id: sidePanel
                                required property string modelData
                                readonly property string side: modelData
                                readonly property var rows: page[side]
                                Layout.fillWidth: true; Layout.preferredWidth: 400; Layout.alignment: Qt.AlignTop
                                spacing: 4
                                Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: page.theme.rule }
                                RowLayout {
                                    Layout.fillWidth: true
                                    Label { text: sidePanel.side === "reactants" ? "반응물" : "생성물"; color: sidePanel.side === "reactants" ? page.theme.accent : page.theme.plotBlue; font.bold: true }
                                    Item { Layout.fillWidth: true }
                                    WorkbenchButton {
                                        objectName: sidePanel.side + "AddStructure"; text: "편집기 구조 추가"; enabled: page.canAdd && !moleculeModel.empty
                                        onClicked: page.change(sidePanel.side, sidePanel.rows.concat([{graph:moleculeModel.projectGraph(), molblock:moleculeModel.toMolblock(), coefficient:1}]))
                                    }
                                }
                                RowLayout {
                                    Layout.fillWidth: true
                                    StudioField {
                                        id: formula; objectName: sidePanel.side + "Formula"; Layout.fillWidth: true
                                        Accessible.name: sidePanel.side === "reactants" ? "반응물 화학식" : "생성물 화학식"
                                        placeholderText: "화학식"; maximumLength: 256; onAccepted: if (addFormula.enabled) addFormula.clicked()
                                    }
                                    WorkbenchButton {
                                        id: addFormula; objectName: sidePanel.side + "AddFormula"; text: "추가"
                                        enabled: page.canAdd && !!formula.text.trim()
                                        onClicked: { page.change(sidePanel.side, sidePanel.rows.concat([{formula:formula.text.trim(), coefficient:1}])); formula.clear() }
                                    }
                                }
                                Repeater {
                                    model: sidePanel.rows
                                    ColumnLayout {
                                        id: entry
                                        required property var modelData
                                        required property int index
                                        Layout.fillWidth: true
                                        RowLayout {
                                            Layout.fillWidth: true
                                            SpinBox {
                                                objectName: sidePanel.side + "Coefficient" + entry.index
                                                Accessible.name: "계수"
                                                from: 1; to: 2147483647; editable: true; value: entry.modelData.coefficient
                                                onValueModified: page.replace(sidePanel.side, entry.index, Object.assign({},entry.modelData,{coefficient:value}))
                                            }
                                            CopyResultLabel {
                                                Layout.fillWidth: true; color: page.theme.ink; wrapMode: Text.WrapAnywhere; textFormat: Text.PlainText
                                                text: entry.modelData.graph ? "구조 · " + entry.modelData.graph.atoms.map(a => a.element).join(" ") : page.theme.formula(entry.modelData.formula)
                                            }
                                            WorkbenchButton { text: "삭제"; onClicked: page.replace(sidePanel.side, entry.index, null) }
                                        }
                                        WorkbenchButton {
                                            objectName: sidePanel.side === "products" ? "openRuleProduct" + entry.index : ""
                                            text: "편집기에서 열기"
                                            visible: sidePanel.side === "products" && !!page.provenance && !!entry.modelData.graph
                                            enabled: !chemistry.busy && !projectStore.busy
                                            onClicked: {
                                                if (moleculeModel.empty && !moleculeModel.dirty) page.openProduct(entry.index)
                                                else { replaceEditor.productIndex = entry.index; replaceEditor.open() }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: page.theme.rule }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        StudioAction { theme: page.theme; primary: true; objectName: "reactionVerify"; text: "원소·전하 보존 검사"; enabled: page.ready; onClicked: page.calculate(false) }
                        WorkbenchButton { objectName: "reactionSolve"; text: "최소 정수 계수 찾기"; enabled: page.ready; onClicked: page.calculate(true) }
                        WorkbenchButton { objectName: "reactionApply"; text: "계수 적용"; visible: (page.result.coefficients || []).length > 0; onClicked: page.applySolution() }
                        CopyResultLabel { visible: reactionChemistry.busy; color: page.theme.accent; text: reactionChemistry.busy ? "계산 중…" : "" }
                    }
                    CopyResultLabel {
                        Layout.fillWidth: true; textFormat: Text.PlainText; wrapMode: Text.Wrap
                        color: page.notice ? page.theme.warning : page.theme.ink
                        objectName: "reactionStatus"; visible: !!text
                        text: page.notice || (page.result.balanced === undefined ? "" : page.result.balanced ? "입력한 원소 수와 총 형식 전하가 보존됩니다." : "입력한 원소 수 또는 총 형식 전하에 차이가 있습니다.")
                    }
                    CopyResultLabel { visible: !!text; Layout.fillWidth:true; wrapMode:Text.Wrap; color:page.theme.ink; textFormat:Text.PlainText; text:(page.result.solution_message || "") + ((page.result.coefficients || []).length ? "   " + page.result.coefficients.join(" : ") : "") }
                    GridLayout {
                        Layout.fillWidth: true; columns: 4; columnSpacing: 8; rowSpacing: 4
                        Repeater {
                            model: page.result.rows ? ["원소 / 전하","반응물","생성물","차이 (생성물 − 반응물)"].concat(...page.result.rows.map(r => [r.element === "charge" ? "총 형식 전하" : r.element,r.reactants,r.products,r.difference])) : []
                            CopyResultLabel {
                                required property string modelData
                                required property int index
                                Layout.fillWidth: true
                                Layout.preferredWidth: index % 4 === 3 ? 140 : 96
                                color: index < 4 ? page.theme.mutedInk : page.theme.ink
                                font.family: index >= 4 && index % 4 ? page.theme.dataFont : page.theme.uiFont
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                text: modelData
                                copyValue: index >= 4 && index % 4 !== 0 ? text : ""
                            }
                        }
                    }
                    CopyResultLabel {
                        Layout.fillWidth:true; color:page.theme.mutedInk; wrapMode:Text.Wrap; textFormat:Text.PlainText
                        text: page.bondChanges(page.result.mapping); visible: !!text
                    }
                    Label {
                        Layout.fillWidth:true; wrapMode:Text.Wrap; color:page.theme.ink; textFormat:Text.PlainText
                        objectName: "ruleProvenance"; visible: !!page.provenance
                        text: page.provenance ? "적용된 규칙 · " + page.provenance.name + " (" + page.provenance.rule_id
                            + " v" + page.provenance.version + ") · " + (page.provenance.mapping_scope === "complete" ? "전체 원자 매핑" : "부분 원자 매핑") : ""
                    }
                }
            }
            Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: page.theme.rule }
            ScrollView {
                id: ruleScroll
                Layout.preferredWidth: Math.min(page.width * 0.4, 310 * page.theme.textScale)
                Layout.fillHeight: true
                padding: 12
                contentWidth: availableWidth
                clip: true
                background: Rectangle { color: page.theme.graphite }
                ColumnLayout {
                    width: ruleScroll.availableWidth
                    spacing: 8
                    Label { text:"교육용 반응 규칙"; color:page.theme.ink; font.bold:true }
                    Label {
                        Layout.fillWidth:true; wrapMode:Text.WordWrap; color:page.theme.mutedInk
                        text:"선택한 규칙에 따른 구조 변환입니다. 실제 반응의 진행, 조건, 수율은 예측하지 않습니다."
                    }
                    WorkbenchButton {
                        objectName:"loadReactionRules"; text:"규칙 목록 열기"; visible: !page.rules.length
                        enabled: !reactionChemistry.busy; onClicked: page.requestRules("catalog")
                    }
                    ComboBox {
                        id:rulePicker; objectName:"reactionRulePicker"; visible: page.rules.length > 0
                        Layout.fillWidth: true; model:page.rules; textRole:"name"; enabled: !reactionChemistry.busy
                        onCurrentIndexChanged: page.dismissPreview()
                    }
                    WorkbenchButton {
                        objectName:"generateRuleCandidates"; text:"생성물 미리 보기"; visible: rulePicker.visible
                        enabled: !!page.selectedRule && !!page.reactants.length && !reactionChemistry.busy
                        onClicked:page.requestRules("generate")
                    }
                    WorkbenchButton {
                        objectName:"dismissRulePreview"; text:"미리 보기 닫기"
                        visible: !!page.preview.operation || page.requestOperation === "generate"
                        onClicked:page.dismissPreview()
                    }
                    CopyResultLabel {
                        Layout.fillWidth:true; wrapMode:Text.Wrap; textFormat:Text.PlainText; color:page.theme.ink
                        visible: !!page.selectedRule
                        text: page.selectedRule ? page.selectedRule.requirements + "\n" + page.selectedRule.explanation : ""
                    }
                    Label {
                        objectName:"rulePreviewStatus"; visible: !!text; Layout.fillWidth:true
                        textFormat:Text.PlainText; wrapMode:Text.Wrap; color:page.theme.ink
                        text: (page.preview.message || "") + (page.preview.truncated ? "\n후보 표시 한도에 도달했습니다." : "")
                    }
                    ComboBox {
                        id:candidatePicker; objectName:"ruleCandidatePicker"; visible: count > 1
                        model:(page.preview.candidates || []).map((c,i) => "후보 " + (i + 1))
                    }
                    CopyResultLabel {
                        objectName:"rulePreviewProducts"; visible: !!page.candidate; Layout.fillWidth:true
                        color:page.theme.ink; textFormat:Text.PlainText; wrapMode:Text.WrapAnywhere
                        text: (page.candidate?.products || []).map((p,i) => "생성물 " + (i + 1) + "   " + p.coefficient + " × " + p.smiles).join("\n")
                    }
                    CopyResultLabel {
                        objectName:"rulePreviewBalance"; visible: !!page.candidate; Layout.fillWidth:true
                        color:page.theme.ink; textFormat:Text.PlainText; wrapMode:Text.Wrap
                        text: page.candidate ? (page.candidate.balance.balanced ? "원소·전하 보존" : "원소·전하 불일치")
                            + " · " + (page.candidate.mapping_scope === "complete" ? "전체 원자 매핑" : "부분 원자 매핑")
                            + "\n" + page.bondChanges(page.candidate.balance.mapping) : ""
                    }
                    WorkbenchButton {
                        objectName:"acceptRuleCandidate"; text:page.products.length ? "기존 생성물 교체" : "반응식에 적용"
                        visible: !!page.candidate; enabled: !!page.candidate?.balance?.balanced && !reactionChemistry.busy
                        onClicked:page.applyCandidate()
                    }
                }
            }
        }
    }
}
