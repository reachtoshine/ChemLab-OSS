import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: page
    objectName: "explorationPage"
    required property QtObject theme
    signal requestImport(string smiles)
    signal workspaceEdited()
    property int mode: 0
    readonly property int displayMode: mode === 2 && !theme.available("assessment") ? 0 : mode
    property string query: ""
    property string assessmentInput: "CCO"
    property int carbons: 4
    property string family: "alkane"
    property bool geometry: true
    property bool used: false
    property var results: ({library:{}, isomers:{}, assess:{}})
    property var selections: ({library:-1, isomers:-1, assess:-1})
    property string pending: ""
    property var queued: null
    property bool pendingEditor: false
    property string notice: ""
    readonly property string section: ["library", "isomers", "assess"][displayMode]
    readonly property var result: results[section] || ({})
    readonly property var rows: result.rows || []
    readonly property int selectedIndex: selections[section] ?? -1
    readonly property var selected: rows[selectedIndex] || ({})
    color: page.theme.panel
    clip: true

    function edit() {
        used = true
        workspaceEdited()
    }
    function setMode(i) {
        mode = i
        notice = ""
        edit()
    }
    function cancelRequest() {
        pending = ""
        queued = null
        pendingEditor = false
        if (explorationChemistry.busy) explorationChemistry.cancel()
    }
    function changeInput(key) {
        results = Object.assign({}, results, {[key]:{}})
        selections = Object.assign({}, selections, {[key]:-1})
        if ((pending === "pubchem" ? "library" : pending) === key ||
            (queued && (queued.operation === "pubchem" ? "library" : queued.operation) === key))
            cancelRequest()
        notice = ""
        edit()
    }
    function choose(i) {
        if (i < 0 || i >= rows.length) return
        selections = Object.assign({}, selections, {[section]:i})
        edit()
    }
    function dispatch(data) {
        pending = data.operation
        pendingEditor = !!data.molblock
        explorationChemistry.explore(data)
    }
    function run(data) {
        const key = data.operation === "pubchem" ? "library" : data.operation
        changeInput(key)
        if (explorationChemistry.busy) {
            pending = ""
            pendingEditor = false
            queued = data
            explorationChemistry.cancel()
        } else dispatch(data)
    }
    function searchLibrary() {
        const term = query.trim()
        if (!term) return
        run({operation:theme.onlineLookup ? "pubchem" : "library", query:term})
    }
    function searchEditor() {
        if (moleculeModel.empty) return
        query = ""
        run({operation:theme.onlineLookup ? "pubchem" : "library", molblock:moleculeModel.toMolblock()})
    }
    function listIsomers() { run({operation:"isomers", family:family, carbons:carbons}) }
    function assessInput() { run({operation:"assess", smiles:assessmentInput, geometry:geometry}) }
    function assessEditor() {
        if (!moleculeModel.empty) run({operation:"assess", molblock:moleculeModel.toMolblock(), geometry:geometry})
    }
    function importSelected() {
        if (selected.smiles && !chemistry.busy && !projectStore.busy) requestImport(selected.smiles)
    }
    function captureState() {
        if (!used) return {}
        return {version:1, mode:mode, query:query, assessment_input:assessmentInput, carbons:carbons,
                family:family, geometry:geometry, results:results, selections:selections}
    }
    function restoreState(saved) {
        cancelRequest()
        notice = ""
        const s = saved || {}
        used = s.version === 1
        mode = s.mode ?? 0
        query = s.query || ""
        assessmentInput = s.assessment_input ?? "CCO"
        carbons = s.carbons ?? 4
        family = s.family || "alkane"
        geometry = s.geometry ?? true
        results = s.results || {library:{}, isomers:{}, assess:{}}
        selections = s.selections || {library:-1, isomers:-1, assess:-1}
    }
    function statusText(r) {
        const names = {offline:"로컬 자료", offline_fallback:"인터넷 연결 없음 · 오프라인 자료", cached:"PubChem · 캐시", online:"PubChem · 온라인 조회",
            not_found:"PubChem에서 찾지 못했습니다.", unavailable:"PubChem 응답을 사용할 수 없습니다.",
            rate_limited:"PubChem 요청 한도에 도달했습니다.", service_busy:"PubChem이 사용 중입니다."}
        if (!r.operation) return ""
        return (names[r.status] || "") + (r.retrieved_utc ? " · " + r.retrieved_utc : "")
               + " · 결과 " + (r.rows || []).length + "개"
    }
    function evidenceText(e) {
        if (!e) return ""
        const positions = {not_requested:"요청하지 않음", embedded:"좌표 생성 성공", failed:"정해진 시도 안에서 좌표 생성 실패", unsupported:"모델 지원 범위 밖"}
        const optimization = {converged:"국소 최적화 수렴", iteration_limit:"200회 제한 도달, 미수렴",
                              failed:"최적화 실패", unsupported:"매개변수 없음", not_requested:"미실행"}
        return "그래프 검사 통과 · 연결 성분 " + e.fragments + "개 · 형식 전하 " + selected.charge
             + " · 홀전자 " + e.radicals + "개\n"
             + "고리 크기  " + (e.ring_sizes.length ? e.ring_sizes.join(", ") : "고리 없음")
             + (e.small_ring ? " · 작은 고리는 각도 변형 가능성을 시사합니다. 변형 에너지는 측정하지 않았습니다." : "")
             + "\n3D 모델  " + e.method + " · 시드 " + e.seed + " · " + positions[e.geometry]
             + (e.close_contacts ? "\n직접 결합하지 않은 무거운 원자 쌍 " + e.close_contacts.pairs
                + "개 중 거리 0.75 Å 미만 " + e.close_contacts.overlaps + "개 · 심한 좌표 겹침만 검사" : "")
             + "\n힘장 에너지  " + (e.energy === null || e.energy === undefined ? "값 없음" : Number(e.energy).toFixed(3) + " " + e.energy_unit)
             + " · " + (e.force_field === "none" ? "힘장 미적용" : e.force_field) + " · " + optimization[e.optimization]
             + "\n이 값은 한 배치의 모델 에너지입니다. 서로 다른 분자의 안정성 비교에는 쓸 수 없습니다."
             + "\n실험적 안정성  미확인     합성 가능성  미평가"
    }
    Connections {
        target: explorationChemistry
        function onStateChanged() {
            if (!explorationChemistry.busy && page.queued) Qt.callLater(function() {
                if (!explorationChemistry.busy && page.queued) {
                    const next = page.queued
                    page.queued = null
                    page.dispatch(next)
                }
            })
        }
        function onResultChanged() {
            const r = explorationChemistry.explorationResult
            if (!page.pending || r.operation !== page.pending) return
            const key = page.pending === "pubchem" ? "library" : page.pending
            page.pending = ""
            page.pendingEditor = false
            page.results = Object.assign({}, page.results, {[key]:r})
            page.selections = Object.assign({}, page.selections, {[key]:r.rows.length ? 0 : -1})
            page.edit()
        }
        function onErrorChanged() {
            if (!page.pending || !explorationChemistry.errorText) return
            page.pending = ""
            page.pendingEditor = false
            page.notice = explorationChemistry.errorText
        }
    }
    Connections {
        target: moleculeModel
        function onStructureChanged() {
            if (page.pendingEditor || page.queued?.molblock) {
                page.cancelRequest()
                page.notice = "편집기 구조가 바뀌었습니다. 현재 구조로 다시 검색하세요."
            }
        }
    }
    component Info: Label {
        Layout.fillWidth: true
        color: page.theme.mutedInk
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        visible: text.length > 0
    }
    component CopyInfo: CopyResultLabel {
        Layout.fillWidth: true
        color: page.theme.mutedInk
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        visible: text.length > 0
    }
    component Heading: Info {
        font.weight: Font.DemiBold
        font.pixelSize: page.theme.body + 2
        color: page.theme.ink
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 4
            spacing: 4
            Repeater {
                model: ["물질 자료실", "구조 이성질체", "작용기 · 구조 평가"]
                StudioAction {
                    theme: page.theme
                    required property string modelData
                    required property int index
                    objectName: "exploreMode" + index
                    visible: index !== 2 || page.theme.available("assessment")
                    text: modelData
                    selected: page.displayMode === index
                    onClicked: page.setMode(index)
                }
            }
            Item { Layout.fillWidth: true }
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            Layout.bottomMargin: 8
            spacing: 4
            RowLayout {
                visible: page.displayMode === 0
                Layout.fillWidth: true
                StudioField {
                    objectName: "exploreQuery"
                    Accessible.name: "검색할 물질"
                    Layout.fillWidth: true
                    maximumLength: 256
                    placeholderText: "한글·영문 이름, 분자식, SMILES 또는 CID"
                    text: page.query
                    onTextEdited: { page.query = text; page.changeInput("library") }
                    onAccepted: page.searchLibrary()
                }
                WorkbenchButton {
                    objectName: "exploreLocal"
                    text: page.query.trim() ? "로컬 검색" : "로컬 전체"
                    onClicked: page.run({operation:"library", query:page.query.trim()})
                }
                StudioAction {
                    theme: page.theme
                    primary: true
                    mark: "search"
                    objectName: "exploreSearch"
                    text: "PubChem 검색"
                    enabled: page.theme.onlineLookup && !!page.query.trim()
                    onClicked: page.searchLibrary()
                }
                WorkbenchButton { objectName: "exploreSearchEditor"; text: "편집기 구조 검색"; enabled: !moleculeModel.empty; onClicked: page.searchEditor() }
            }
            Info {
                visible: page.displayMode === 0
                text: page.theme.onlineLookup
                    ? "로컬 검색은 이 기기의 자료만 사용합니다. Enter, PubChem 검색 또는 편집기 구조 검색은 검색어나 구조를 PubChem에 보냅니다."
                    : "PubChem 검색이 꺼져 있습니다. 이 기기의 자료만 검색합니다."
            }
            RowLayout {
                visible: page.displayMode === 1
                Label { text: "비교 계열"; color: page.theme.ink }
                ComboBox {
                    Layout.preferredWidth: 208 * page.theme.textScale; objectName: "exploreFamily"; model: ["비고리 포화 알케인", "C₂H₆O · 알코올/에터", "C₃H₆O · 카보닐 예시"]
                    currentIndex: ["alkane","C2H6O","C3H6O"].indexOf(page.family)
                    onActivated: { page.family = ["alkane","C2H6O","C3H6O"][index]; page.changeInput("isomers") }
                }
                Label { visible: page.family === "alkane"; text: "탄소 수"; color: page.theme.ink }
                SpinBox {
                    objectName: "exploreCarbons"; visible: page.family === "alkane"
                    from: 1; to: 6; value: page.carbons
                    onValueModified: { page.carbons = value; page.changeInput("isomers") }
                }
                StudioAction { theme: page.theme; primary: true; objectName: "exploreIsomers"; text: "이성질체 보기"; enabled: !explorationChemistry.busy; onClicked: page.listIsomers() }
            }
            RowLayout {
                visible: page.displayMode === 2
                Layout.fillWidth: true
                StudioField {
                    font.family: page.theme.dataFont; objectName: "exploreAssessmentInput"; Layout.fillWidth: true; maximumLength: 1024
                    placeholderText: "평가할 SMILES"; text: page.assessmentInput
                    onTextEdited: { page.assessmentInput = text; page.changeInput("assess") }
                    onAccepted: page.assessInput()
                }
                CheckBox {
                    text: "3D · 힘장"; checked: page.geometry
                    onToggled: { page.geometry = checked; page.changeInput("assess") }
                }
                StudioAction { theme: page.theme; primary: true; objectName: "exploreAssess"; text: "구조 평가"; enabled: !explorationChemistry.busy && !!page.assessmentInput.trim(); onClicked: page.assessInput() }
                WorkbenchButton { objectName: "exploreAssessEditor"; text: "편집기 구조 평가"; enabled: !explorationChemistry.busy && !moleculeModel.empty; onClicked: page.assessEditor() }
            }
            RowLayout {
                visible: explorationChemistry.busy
                BusyIndicator { running: visible; implicitWidth: 26; implicitHeight: 26 }
                Info { text: "조회·계산 중…" }
                WorkbenchButton { text: "취소"; onClicked: { page.cancelRequest(); page.notice = "작업을 취소했습니다." } }
            }
            CopyInfo { objectName: "exploreStatus"; color: page.notice ? page.theme.warning : page.theme.accent; text: page.notice || page.statusText(page.result) }
            CopyInfo { visible: !page.rows.length && !!text; text: page.result.note || "" }
            Info {
                visible: !!page.result.operation && !page.rows.length && (page.result.status === "offline" || page.result.status === "offline_fallback")
                text: page.theme.available("assessment")
                    ? "일치하는 오프라인 항목이 없습니다. 임의의 SMILES는 ‘작용기 · 구조 평가’에서 검사하세요."
                    : "일치하는 오프라인 항목이 없습니다. 이름을 바꾸거나 ‘SMILES 입력’에서 분자를 분석하세요."
            }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: page.theme.rule }
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0
            ScrollView {
                id: resultsList
                visible: page.rows.length > 0
                Layout.preferredWidth: Math.min(232, page.width * 0.21)
                Layout.fillHeight: true
                padding: 8
                contentWidth: availableWidth
                clip: true
                ColumnLayout {
                    width: resultsList.availableWidth
                    spacing: 4
                    Heading {
                        Layout.margins: 4
                        text: page.result.formula ? page.theme.formula(page.result.formula) + " 구조" : "검색 결과"
                    }
                    Repeater {
                        model: page.rows
                        ItemDelegate {
                            id: hit
                            required property var modelData
                            required property int index
                            objectName: "exploreRow" + index
                            Layout.fillWidth: true
                            padding: 8
                            highlighted: page.selectedIndex === index
                            text: modelData.name + "\n" + page.theme.formula(modelData.formula)
                            Accessible.name: text
                            onClicked: page.choose(index)
                            background: Rectangle {
                                radius: 3
                                color: hit.down ? page.theme.studioColors.pressed : hit.highlighted ? page.theme.studioColors.selected
                                     : hit.hovered ? page.theme.hoverSurface : "transparent"
                                border.width: hit.visualFocus ? 2 : 0
                                border.color: page.theme.studioColors.focus
                            }
                            contentItem: Text {
                                text: hit.text
                                textFormat: Text.PlainText
                                font: hit.font
                                color: page.theme.ink
                                wrapMode: Text.Wrap
                            }
                        }
                    }
                }
            }
            Rectangle { visible: resultsList.visible; Layout.fillHeight: true; implicitWidth: 1; color: page.theme.rule }
            Rectangle {
                Layout.fillHeight: true
                Layout.fillWidth: true
                color: page.theme.canvas
                Image {
                    objectName: "exploreStructure"
                    anchors.centerIn: parent
                    width: Math.max(0, Math.min(416, parent.width - 32))
                    height: Math.max(0, Math.min(222, parent.height - 32))
                    fillMode: Image.PreserveAspectFit
                    source: page.selected.image ? "data:image/png;base64," + page.selected.image : ""
                    Accessible.name: (page.selected.name || "") + " 구조식"
                }
                Label {
                    anchors.centerIn: parent
                    width: Math.max(0, parent.width - 40)
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    color: page.theme.mutedInk
                    visible: !page.selected.image && !explorationChemistry.busy
                    text: page.rows.length ? "구조 그림이 없습니다."
                        : page.notice || page.result.operation ? "표시할 구조가 없습니다."
                        : ["이름이나 분자식으로 검색하세요. 예시  에탄올 · C2H6O · CCO",
                           "비교할 계열을 고르고 이성질체 보기를 누르세요.",
                           "SMILES를 입력하거나 편집기 구조를 평가하세요."][page.displayMode]
                }
            }
            Rectangle { visible: resultsList.visible; Layout.fillHeight: true; implicitWidth: 1; color: page.theme.rule }
            ScrollView {
                id: properties
                visible: resultsList.visible
                Layout.preferredWidth: Math.min(page.width * 0.39, 376 * page.theme.textScale)
                Layout.fillHeight: true
                padding: 12
                contentWidth: availableWidth
                clip: true
                ColumnLayout {
                    width: properties.availableWidth
                    spacing: 8
                    Heading { text: [page.selected.name, page.selected.english].filter(Boolean).join("  ·  ") }
                    CopyInfo { text: page.selected.aliases?.length ? "다른 이름  " + page.selected.aliases.join(", ") : "" }
                    CopyInfo { text: page.selected.formula ? "분자식  " + page.theme.formula(page.selected.formula) + "   ·   평균 몰질량  " + page.selected.mass + " g/mol" : "" }
                    CopyInfo { copyValue: page.selected.smiles || ""; text: page.selected.smiles ? "구조 SMILES  " + page.selected.smiles : ""; font.family: page.theme.dataFont }
                    WorkbenchButton { objectName: "exploreImport"; text: "분자 편집기에서 열기"; enabled: !chemistry.busy && !projectStore.busy; onClicked: page.importSelected() }
                    CopyInfo { text: page.result.note || "" }
                    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: page.theme.rule }
                    Heading { text: "작용기" }
                    CopyInfo { text: (page.selected.groups || []).length ? "교육용 구조 패턴 · 서로 다른 부위와 겹치는 고리를 함께 표시합니다." : "지원 패턴과 일치하는 부위가 없습니다." }
                    Repeater {
                        model: page.selected.groups || []
                        CopyInfo {
                            required property var modelData
                            text: modelData.name + " × " + modelData.sites.length + "  ·  " + modelData.note
                                  + (page.displayMode === 2 ? "  ·  그림 원자 " + modelData.sites.map(s => s.join("·")).join(" / ") : "")
                        }
                    }
                    Heading { visible: page.displayMode === 2; text: "구조 평가 근거" }
                    CopyInfo { objectName: "exploreEvidence"; text: page.evidenceText(page.result.evidence) }
                    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: page.theme.rule }
                    Heading { text: "실험 물성" }
                    Info { visible: !(page.selected.properties || []).length; text: "이 자료에 수록된 실험값이 없습니다." }
                    Repeater {
                        model: page.selected.properties || []
                        CopyInfo {
                            required property var modelData
                            text: modelData.name + "  " + modelData.value + " ± " + modelData.uncertainty + " " + modelData.unit
                                  + "  ·  " + modelData.conditions + "\n" + modelData.source + "  ·  " + modelData.url
                        }
                    }
                    CopyInfo { text: page.selected.source ? (page.selected.cid ? "물질 출처 · CID " + page.selected.cid : "계산 방법") + "  " + page.selected.source : "" }
                    CopyInfo { text: page.result.source && page.displayMode === 1 ? "비교 근거  " + page.result.source : "" }
                    CopyInfo { text: page.result.rdkit_version ? "계산  RDKit " + page.result.rdkit_version + " · 구조식·몰질량·작용기 · 자료판 " + page.result.version : "" }
                }
            }
        }
    }
}
