import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

Item {
    id: project
    objectName: "projectWorkspace"
    required property QtObject theme
    required property var editor
    required property var exploration
    required property var physics
    required property var mechanism
    required property var reactionPage
    required property var tabs
    required property var smilesPage
    signal exitRequested()
    signal openedOrCreated()

    property var runs: []
    property int activeRun: -1
    property int replayParent: -1
    property int revision: 0
    property int savedRevision: 0
    property int savingRevision: -1
    property bool restoring: false
    property string pending: ""
    property url pendingUrl
    property int historyTarget: -1
    property string notice: ""
    property string errorDetail: ""
    function explainFileError(message) {
        if (/[가-힣]/.test(message)) return message
        if (message.includes("32 MiB") || message.includes("exceeds project format limits"))
            return "파일 크기 또는 데이터 항목 수가 프로젝트 한도를 넘었습니다. 파일 크기 한도는 32 MiB입니다."
        if (message.includes("schema") || message.includes("Unsupported ChemLab"))
            return "지원하지 않는 프로젝트 형식입니다. 이 파일을 저장한 버전을 확인하세요."
        if (message.includes("Cannot read") || message.includes("local project file"))
            return "프로젝트 파일을 읽을 수 없습니다. 파일 위치와 읽기 권한을 확인하세요."
        if (message.includes("Could not save"))
            return "프로젝트를 저장할 수 없습니다. 폴더의 쓰기 권한과 남은 공간을 확인하세요."
        if (message.includes("JSON") || message.includes("Malformed"))
            return "프로젝트 데이터를 읽을 수 없습니다. 파일 손상이나 불완전한 복사 여부를 확인하세요."
        return "프로젝트 데이터의 내용이나 단위가 일치하지 않습니다. 원본 파일과 저장 버전을 확인하세요."
    }
    readonly property bool dirty: revision !== savedRevision
    readonly property string projectTitle: {
        const name = projectStore.fileUrl.toString().split("/").pop()
        return name ? displayName(name) : "새 프로젝트"
    }

    function displayName(text) { try { return decodeURIComponent(text) } catch (e) { return text } }
    function changed() { if (!restoring) revision++ }
    function record(result, label) {
        if (restoring || !result || !result.formula) return
        const parent = label === "Sampling" ? replayParent : -1
        const run = {graph: moleculeModel.projectGraph(), result: result, label: label,
                     created_at: new Date().toISOString(), replay_of: parent}
        runs = runs.concat([run])
        activeRun = runs.length - 1
        replayParent = -1
        if (parent >= 0)
            notice = chemistry.compareSamplingRuns(runs[parent].result,result)
        changed()
    }
    function session() {
        const reaction = {reactants:reactionPage.reactants, products:reactionPage.products}
        if (reactionPage.provenance) reaction.provenance = reactionPage.provenance
        const simulation = reactionPage.simulationState()
        if (simulation) reaction.simulation = simulation
        const doc = {reaction:reaction, graph: moleculeModel.projectGraph(), runs: runs, workspace: {
            active_run: activeRun, active_conformer: activeRun >= 0 ? ensembleModel.active : -1,
            reference_conformer: activeRun >= 0 ? ensembleModel.reference : -1, tab: tabs.currentIndex,
            smiles: smilesPage.inputText, aromatic: editor.aromaticDisplay,
            viewer_open: editor.viewerOpen && geometryModel.valid, view: editor.viewState()}}
        const physical = physics.captureState()
        if (tabs.currentIndex === 5 || physical.used) doc.physics = physical
        const lookup = exploration.captureState()
        const steps = mechanism.captureState()
        if (lookup && Object.keys(lookup).length) doc.exploration = lookup
        if (steps && Object.keys(steps).length) doc.mechanism = steps
        if (activeRun >= 0) {
            const source = runs[activeRun].graph
            const proof = projectStore.depictionLink(source, doc.graph)
            if (proof.length) doc.workspace.depiction_link = proof
        }
        return doc
    }
    function saveTo(url) {
        if (projectStore.busy || chemistry.busy) return
        savingRevision = revision
        projectStore.save(url,session())
    }
    function save(asNew) {
        if (asNew || !projectStore.fileUrl.toString()) saveDialog.open()
        else saveTo(projectStore.fileUrl)
    }
    function request(action, url) {
        if (projectStore.busy || chemistry.busy) return
        pending = action
        pendingUrl = url || ""
        if (dirty && (action === "open" || action === "new" || action === "exit"))
            unsaved.open()
        else perform()
    }
    function perform() {
        const action = pending
        pending = ""
        if (action === "open") {
            reactionPage.dismissPreview()
            projectStore.open(pendingUrl)
        }
        else if (action === "exit") exitRequested()
        else if (action === "new") {
            restoring = true
            editor.closeViewer()
            reactionPage.restore({})
            physics.restoreState({}); exploration.restoreState({}); mechanism.restoreState({})
            moleculeModel.newDocument()
            chemistry.restoreProjectResult({})
            runs = []; activeRun = -1; replayParent = -1
            tabs.currentIndex = 0; smilesPage.inputText = "CCO"; editor.aromaticDisplay = false
            notice = ""; projectStore.reset()
            revision = 0; savedRevision = 0; restoring = false
            openedOrCreated()
        }
    }
    function applySession(doc) {
        restoring = true
        editor.closeViewer()
        reactionPage.restore(doc.reaction)
        physics.restoreState(doc.physics || {}); exploration.restoreState(doc.exploration || {}); mechanism.restoreState(doc.mechanism || {})
        runs = doc.runs
        const w = doc.workspace
        moleculeModel.restoreProjectGraph(doc.graph)
        activeRun = w.active_run
        const run = runs[activeRun]
        editor.restoreResult(run ? run.result : {},w)
        if (run && w.depiction_link) editor.displayedAnalysisMolblock = editor.currentMolblock
        smilesPage.inputText = w.smiles ?? "CCO"
        tabs.currentIndex = w.tab || 0
        replayParent = -1; notice = ""
        savedRevision = ++revision; restoring = false
        openedOrCreated()
    }
    function showHistory(index) {
        const run = runs[index]
        if (!run || chemistry.busy || projectStore.busy) return
        historyTarget = index
        if (JSON.stringify(moleculeModel.projectGraph()) !== JSON.stringify(run.graph)) {
            replaceGraph.open()
            return
        }
        showRun(index)
    }
    function showRun(index) {
        const run = runs[index]
        restoring = true
        history.close()
        editor.closeViewer()
        moleculeModel.restoreProjectGraph(run.graph)
        activeRun = index; replayParent = -1
        tabs.currentIndex = run.label === "SMILES" ? 1 : 0
        if (run.label === "SMILES") smilesPage.inputText = run.result.input_smiles || ""
        editor.restoreResult(run.result,{viewer_open: true, aromatic: editor.aromaticDisplay})
        restoring = false; changed(); openedOrCreated()
    }
    function replay(index) {
        const run = runs[index]
        if (runs.length >= 32 || !run || !run.result.ensemble || !run.result.ensemble.sampling || chemistry.busy) return
        if (JSON.stringify(moleculeModel.projectGraph()) !== JSON.stringify(run.graph)) {
            notice = "먼저 이 기록의 구조를 복원한 뒤 재실행하세요."
            return
        }
        history.close(); tabs.currentIndex = 0; replayParent = index
        editor.replay(run.result)
        openedOrCreated()
    }
    function openHistory() {
        historyList.currentIndex = activeRun >= 0 ? activeRun : runs.length-1
        history.open()
    }
    function chooseFile() { openDialog.open() }
    Connections {
        target: projectStore
        function onLoaded(session) { project.applySession(session) }
        function onSaved() {
            project.savedRevision = project.savingRevision
            project.notice = "프로젝트를 저장했습니다."
            if (project.pending && !project.dirty) project.perform()
            else project.pending = ""
        }
        function onFailed(message) {
            project.notice = project.explainFileError(message)
            project.errorDetail = project.notice === message ? "" : message
            showDetail.checked = false
            project.pending = ""
            errorPopup.open()
        }
    }
    Connections {
        target: moleculeModel
        function onStructureChanged() {
            if (project.restoring) return
            if (!moleculeModel.depictionOnlyChange) project.activeRun = -1
            project.replayParent = -1
            project.changed()
        }
    }
    Connections {
        target: ensembleModel
        function onComparisonChanged() { if (project.activeRun >= 0) project.changed() }
    }
    Connections {
        target: editor
        function onScientificResult(label) { project.record(chemistry.projectResult(),label) }
        function onViewEdited() { if (project.activeRun >= 0) project.changed() }
    }
    Connections {
        target: smilesPage
        function onInputTextChanged() { if (project.runs.length || projectStore.fileUrl.toString()) project.changed() }
        function onAnalyzed() { project.record(chemistry.projectResult(),"SMILES") }
    }
    Connections {
        target: tabs
        function onCurrentIndexChanged() { if (project.runs.length || projectStore.fileUrl.toString()) project.changed() }
    }
    Native.FileDialog {
        id: openDialog; title: "ChemLab 프로젝트 열기"
        nameFilters: ["ChemLab (*.chemlab)"]
        onAccepted: project.request("open",selectedFile)
    }
    Native.FileDialog {
        id: saveDialog; title: "ChemLab 프로젝트 저장"
        fileMode: Native.FileDialog.SaveFile; defaultSuffix: "chemlab"
        nameFilters: ["ChemLab (*.chemlab)"]
        onAccepted: project.saveTo(selectedFile)
        onRejected: project.pending = ""
    }
    component Command: StudioAction { theme:project.theme }
    component ProjectDialog: Dialog {
        parent:Overlay.overlay
        anchors.centerIn:parent
        modal:true
        padding:16
        background:Rectangle {color:project.theme.panel;border.color:project.theme.rule;radius:project.theme.radius}
    }
    ProjectDialog {
        id: unsaved; width: 480; title: "프로젝트 변경 사항을 저장할까요?"; closePolicy: Popup.NoAutoClose
        contentItem: RowLayout {
            Item { Layout.fillWidth:true }
            Command { primary:true; text: "저장"; onClicked: { unsaved.close(); project.save(false) } }
            Command { objectName: "discardProjectChanges"; text: "저장 안 함"; onClicked: { unsaved.close(); project.perform() } }
            Command { objectName: "cancelProjectChanges"; text: "취소"; onClicked: { unsaved.close(); project.pending = "" } }
        }
    }
    ProjectDialog {
        id: replaceGraph; width: 480
        title: "기록의 구조로 바꿀까요?"
        contentItem: Label { textFormat: Text.PlainText; text: "현재 편집 중인 구조를 보존하려면 먼저 프로젝트를 저장하세요."; wrapMode:Text.Wrap }
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: project.showRun(project.historyTarget)
    }
    ProjectDialog {
        id: errorPopup
        width: 450; title: "프로젝트 파일 오류"; standardButtons: Dialog.Close
        contentItem: ColumnLayout {
            Label { Layout.fillWidth:true; textFormat:Text.PlainText; text:project.notice; wrapMode:Text.WordWrap }
            CheckBox { id:showDetail; visible:project.errorDetail.length>0; text:"기술 상세 보기" }
            Label { Layout.fillWidth:true; visible:showDetail.checked; textFormat:Text.PlainText; text:project.errorDetail; wrapMode:Text.WrapAnywhere }
        }
    }
    ProjectDialog {
        id: history
        objectName:"projectHistoryDialog"
        width:Math.min(parent.width-40,680)
        height:Math.min(parent.height-40,510)
        title:"프로젝트 정보 · 분석 기록"
        readonly property var run: project.runs[historyList.currentIndex] || ({})
        readonly property var sample: run.result?.ensemble?.sampling || ({})
        contentItem:ColumnLayout {
            spacing:12
            Label {
                Layout.fillWidth:true;elide:Text.ElideMiddle;textFormat:Text.PlainText;text:project.projectTitle
                font.weight:Font.DemiBold;font.pixelSize:project.theme.body+3;color:project.theme.ink
            }
            ComboBox {
                id: historyList; objectName:"projectHistoryRuns"; Layout.fillWidth:true
                visible:project.runs.length>0;Accessible.name:"분석 기록"
                model: project.runs.map((r,i) => (i+1) + ". " + r.label + " · " + r.created_at
                    + (r.replay_of >= 0 ? " · 재실행 #" + (r.replay_of+1) : ""))
                onCurrentIndexChanged:if (details && details.contentItem) details.contentItem.contentY=0
            }
            ScrollView {
                id:details
                Layout.fillWidth:true;Layout.fillHeight:true;contentWidth:availableWidth;clip:true
                ColumnLayout {
                    width:details.availableWidth-14;spacing:8
                    Label {
                        visible:!project.runs.length
                        text:"아직 분석 기록이 없습니다.";color:project.theme.mutedInk
                    }
                    CopyResultLabel {
                        Layout.fillWidth:true;textFormat:Text.PlainText;wrapMode:Text.WrapAnywhere
                        visible:!!history.run.result?.formula
                        text:project.theme.formula(history.run.result?.formula)
                        copyValue:history.run.result?.formula || ""
                        font.pixelSize:project.theme.heading
                    }
                    CopyResultLabel {
                        Layout.fillWidth:true;wrapMode:Text.WrapAnywhere;textFormat:Text.PlainText
                        text: history.sample.settings ? "RDKit " + history.sample.rdkit_version + " · ETKDGv3\n"
                            + JSON.stringify(history.sample.settings) + "\n배치 시드 " + history.sample.seeds.join(", ") : ""
                        visible:text.length>0
                    }
                    CopyResultLabel {
                        Layout.fillWidth:true;wrapMode:Text.Wrap;textFormat:Text.PlainText
                        text:history.run.replay_of>=0 ? chemistry.compareSamplingRuns(project.runs[history.run.replay_of].result,history.run.result) : ""
                        visible:text.length>0
                    }
                    Rectangle {Layout.fillWidth:true;implicitHeight:1;color:project.theme.rule}
                    Label {text:"파일 정보";font.weight:Font.DemiBold}
                    CopyResultLabel {
                        Layout.fillWidth:true;wrapMode:Text.WrapAnywhere;textFormat:Text.PlainText
                        text:projectStore.fileUrl.toString() || "저장되지 않은 프로젝트"
                        copyValue:projectStore.fileUrl.toString()
                    }
                    CopyResultLabel {
                        Layout.fillWidth:true;wrapMode:Text.WrapAnywhere;textFormat:Text.PlainText
                        text:JSON.stringify(projectStore.metadata,null,2)
                        visible:Object.keys(projectStore.metadata).length>0
                    }
                }
            }
            Label {textFormat:Text.PlainText;Layout.fillWidth:true;text:project.notice;visible:text.length>0;wrapMode:Text.WrapAnywhere}
            RowLayout {
                Layout.fillWidth:true
                Command {primary:true;text:"저장된 결과 보기";enabled:historyList.currentIndex>=0 && !chemistry.busy;onClicked:project.showHistory(historyList.currentIndex)}
                Command {objectName:"replayProjectRun";text:"같은 설정으로 재실행";enabled:!chemistry.busy && project.runs.length<32 && !!history.sample.settings;onClicked:project.replay(historyList.currentIndex)}
                Item {Layout.fillWidth:true}
                Command {text:"닫기";onClicked:history.close()}
            }
        }
    }
}
