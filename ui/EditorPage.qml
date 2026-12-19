import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import QtQuick.Controls.Basic as Basic
import "EditorTools.mjs" as Tools
import "LabIcons.mjs" as Icons

// 2D molecular editor workspace: tool rail, structure canvas, and actions.
// Structure data is owned by moleculeModel; analysis goes through the
// existing chemistry controller worker path using a Molfile payload.
Item {
    id: page
    required property QtObject theme
    required property bool canRecord
    property bool inspectorShown: true
    readonly property real viewZoom: structureCanvas.zoom
    readonly property int selectionCount: structureCanvas.selectedIds.length
    property int inspectorWidth: 300
    property string documentTitle: "새 분자"
    signal toggleInspector()
    property int dockTab: 0
    signal inspectorResized(int desiredWidth)
    function exportMolfile() { saveDialog.open() }
    function openAdvanced(key) {
        if (!theme.available(key) || chemistry.busy || moleculeModel.empty || !hasQuick3D) return
        if (key === "sampling") samplingSetup.open()
        else ensembleSetup.open()
    }
    signal exitRequested()
    signal compoundSearchRequested()
    signal isotopesRequested(string symbol, int mass)
    signal scientificResult(string label)
    signal viewEdited()
    property alias aromaticDisplay: aromaticToggle.checked
    property bool viewerOpen: false
    onAromaticDisplayChanged: viewEdited()
    onViewerOpenChanged: viewEdited()
    function closeViewer() {
        if (chemistry.ensembleBusy) chemistry.cancelEnsemble()
        viewerOpen = false
    }
    function viewState() { return conformerLoader.item && geometryModel.valid ? conformerLoader.item.workspaceState() : {} }
    function restoreResult(result,w) {
        conformerSource = currentMolblock
        conformerSourceAtoms = moleculeModel.atoms
        conformerRevision = documentRevision
        pendingAnalysisMolblock = ""
        ensembleSession = !!result.ensemble
        samplingSession = !!result.ensemble?.sampling
        if (hasQuick3D && (result.conformer || result.ensemble)) conformerLoader.active = true
        chemistry.restoreProjectResult(result)
        displayedAnalysisMolblock = result.input_molblock || (result.molblock ? currentMolblock : "")
        if (ensembleModel.rows.length) {
            ensembleModel.active = w.active_conformer ?? 0
            ensembleModel.reference = w.reference_conformer ?? 0
        }
        aromaticDisplay = w.aromatic || false
        if (hasQuick3D && geometryModel.valid && w.viewer_open) viewerOpen = true
        if (conformerLoader.item && w.view) conformerLoader.item.restoreWorkspace(w.view)
    }
    function replay(result) {
        conformerSource = currentMolblock
        conformerSourceAtoms = moleculeModel.atoms
        conformerRevision = documentRevision
        samplingSession = true; ensembleSession = true
        conformerLoader.active = hasQuick3D
        chemistry.generateSampling(result.input_molblock,result.ensemble.sampling.settings)
        viewerOpen = true
    }
    Connections {
        target: conformerLoader.item
        function onWorkspaceEdited() { page.viewEdited() }
    }

    Connections {
        target: geometryModel
        function onSelectionChanged() {
            if (!page.viewerOpen || !geometryModel.valid || !geometryModel.selection.length
                || page.conformerRevision !== page.documentRevision || page.conformerSource !== page.currentMolblock) return
            const selected = geometryModel.selection.map(i => geometryModel.atoms[i]?.editor_id)
            const mapped = selected.filter(id => Number.isInteger(id) && moleculeModel.atomById(id))
            // Explicit source hydrogens have editor IDs. Added hydrogens have none.
            structureCanvas.selectedIds = mapped
            structureCanvas.requestPaint()
        }
    }
    property string tool: "select" // select | element:<Sym> | bond:<1|2|3> | wedge:up|down | charge:+|- | ring | erase
    property string pendingAction: ""
    property string pendingSmiles: ""
    property string currentMolblock: ""
    property string pendingAnalysisMolblock: ""
    property string displayedAnalysisMolblock: ""
    property int documentRevision: 0
    property int importRevision: -1
    property string importNotice: ""
    property var cleanupJob: null

    function startCleanup(selected) {
        if (depictionChemistry.busy || chemistry.busy) return
        const snapshot = moleculeModel.cleanupSnapshot(selected, structureCanvas.selectedIds)
        importNotice = ""
        if (!snapshot.molblock) return
        cleanupJob = snapshot
        depictionChemistry.depict(snapshot)
    }
    function cancelCleanup() {
        cleanupJob = null
        depictionChemistry.cancel()
    }
    Connections {
        target: depictionChemistry
        function onResultChanged() {
            const result = depictionChemistry.depictionResult
            const job = page.cleanupJob
            if (!job || !Object.keys(result).length) return
            page.cleanupJob = null
            if (moleculeModel.applyCleanup(job, result) && !job.selected_only)
                structureCanvas.fitDrawing(1)
        }
        function onErrorChanged() {
            if (depictionChemistry.errorText) {
                page.cleanupJob = null
                page.importNotice = depictionChemistry.errorText
            }
        }
    }
    property string conformerSource: ""
    property var conformerSourceAtoms: []
    property int conformerRevision: -1
    property bool ensembleSession: false

    property bool samplingSession: false

    function startGeometry(multiple, sampling = false) {
        samplingSession = sampling
        ensembleSession = multiple
        conformerSource = currentMolblock
        conformerSourceAtoms = moleculeModel.atoms
        conformerRevision = documentRevision
        conformerLoader.active = hasQuick3D
        if (conformerLoader.item) conformerLoader.item.useViewDefaults()
        if (sampling)
            chemistry.generateSampling(currentMolblock, {
                seed_count: seedCount.value, candidates_per_seed: candidatesPerSeed.value,
                base_seed: Number(baseSeed.text), prune_rms: Number(samplingPrune.text),
                cluster_rms: Number(clusterThreshold.text), optimize: samplingOptimize.checked,
                temperature: weightToggle.checked ? Number(temperature.text) : null
            })
        else if (multiple)
            chemistry.generateEnsemble(currentMolblock, sampleCount.value, Number(pruneThreshold.text), minimize.checked)
        else
            chemistry.analyzeMolblock(currentMolblock, true)
        viewerOpen = true
    }

    Dialog {
        id: periodicTable
        title: "주기율표"
        modal: true
        anchors.centerIn: parent
        width: Math.min(page.width - 16, 920)
        onOpened: { elementSearch.clear(); elementSearch.forceActiveFocus() }
        standardButtons: Dialog.Close
        contentItem: ColumnLayout {
            TextField {
                id: elementSearch
                objectName: "elementSearch"
                Layout.fillWidth: true
                placeholderText: "원소 기호, 원자 번호, 한국어 또는 영어 이름"
                Accessible.name: placeholderText
            }
            Item {
                id: chart
                Layout.fillWidth: true
                Layout.preferredHeight: 9 * 38 + 6
                readonly property string query: elementSearch.text.trim().toLowerCase()
                Repeater {
                    model: moleculeModel.elements
                    delegate: Button {
                        required property var modelData
                        objectName: "periodicElement_" + modelData.symbol
                        x: modelData.column * chart.width / 18
                        y: modelData.row * 38 + (modelData.row >= 7 ? 6 : 0)
                        width: chart.width / 18 - 1
                        height: 37
                        padding: 0
                        text: modelData.symbol
                        visible: !chart.query || modelData.symbol.toLowerCase().indexOf(chart.query) >= 0
                                 || modelData.name.toLowerCase().indexOf(chart.query) >= 0
                                 || modelData.korean.indexOf(chart.query) >= 0
                                 || String(modelData.number) === chart.query
                        Accessible.name: modelData.number + " " + text + " " + modelData.korean
                        ToolTip.visible: hovered || activeFocus
                        ToolTip.text: modelData.number + " · " + modelData.korean + " · " + modelData.name
                        onClicked: { page.tool = "element:" + modelData.symbol; periodicTable.close() }
                    }
                }
            }
            RowLayout {
                Label { text: "반응 원자 매핑 번호 (0은 해제)" }
                SpinBox { id: mappingNumber; from: 0; to: 999; value: 1; editable: true }
                Button {
                    text: "원자를 클릭해 지정"
                    onClicked: { page.tool = "map:" + mappingNumber.value; periodicTable.close() }
                }
            }
        }
    }

    Dialog {
        id: ensembleSetup
        title: "구조 앙상블 생성"
        anchors.centerIn: parent
        width: 410
        modal: true
        contentItem: ColumnLayout {
            Label { text: "시도할 구조 수 (1–40)" }
            SpinBox { id: sampleCount; objectName: "ensembleCount"; from: 1; to: 40; value: 20; editable: true }
            Label { text: "중복 제거 RMSD (Å, 0이면 모두 유지)" }
            TextField {
                id: pruneThreshold; objectName: "ensemblePrune"; text: "0.35"
                validator: DoubleValidator { bottom: 0; top: 5; decimals: 3; locale: "C" }
            }
            CheckBox { id: minimize; checked: true; text: "힘장으로 구조 최적화" }
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: "연결된 구조 1개, 수소 포함 최대 200원자. 제한된 표본에서 에너지를 비교합니다." }
            RowLayout {
                Button { objectName: "startEnsemble"; text: "생성"; enabled: pruneThreshold.acceptableInput
                    onClicked: { ensembleSetup.close(); page.startGeometry(true) } }
                Button { text: "취소"; onClicked: ensembleSetup.close() }
            }
        }
    }

    Dialog {
        id: samplingSetup
        title: "다중 시드 표본 분석"
        anchors.centerIn: parent
        width: Math.min(460, page.width - 24)
        modal: true
        contentItem: ColumnLayout {
            GridLayout {
                columns: 2
                Label { text: "시드 배치 수" }
                SpinBox { id: seedCount; objectName: "samplingSeeds"; from: 1; to: 40; value: 4; editable: true }
                Label { text: "배치당 후보 수" }
                SpinBox { id: candidatesPerSeed; objectName: "samplingCandidates"; from: 1; to: 40; value: 5; editable: true }
                Label { text: "시작 시드" }
                TextField {
                    id: baseSeed; text: "42"; Layout.fillWidth: true
                    validator: IntValidator { bottom: 0; top: 2147483647; locale: "C" }
                }
                Label { text: "중복 제거 RMSD (Å)" }
                TextField {
                    id: samplingPrune; objectName: "samplingPrune"; text: "0.35"; Layout.fillWidth: true
                    validator: DoubleValidator { bottom: 0; top: 5; decimals: 3; locale: "C" }
                }
                Label { text: "군집 RMSD (Å)" }
                TextField {
                    id: clusterThreshold; objectName: "samplingClusterThreshold"; text: "0.5"; Layout.fillWidth: true
                    validator: DoubleValidator { bottom: 0; top: 5; decimals: 3; locale: "C" }
                }
                CheckBox { id: weightToggle; objectName: "samplingWeights"; text: "가중치 온도 (K)" }
                TextField {
                    id: temperature; objectName: "samplingTemperature"; Layout.fillWidth: true
                    enabled: weightToggle.checked; text: "298.15"
                    validator: DoubleValidator { bottom: 0; locale: "C" }
                }
            }
            CheckBox { id: samplingOptimize; checked: true; text: "힘장으로 구조 최적화" }
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap
                text: "후보 " + seedCount.value * candidatesPerSeed.value + " / 최대 40개 · 연결된 구조 1개, 수소 포함 최대 200원자"
            }
            RowLayout {
                Button {
                    objectName: "startSampling"; text: "표본 생성"
                    enabled: seedCount.value * candidatesPerSeed.value <= 40 && baseSeed.acceptableInput
                        && samplingPrune.acceptableInput && clusterThreshold.acceptableInput
                        && (!weightToggle.checked || (temperature.acceptableInput && Number(temperature.text) > 0))
                    onClicked: { samplingSetup.close(); page.startGeometry(true, true) }
                }
                Button { text: "취소"; onClicked: samplingSetup.close() }
            }
        }
    }

    Shortcut {
        sequence: "Esc"
        enabled: page.visible && page.viewerOpen && !page.focusInOverlay()
        onActivated: page.closeViewer()
    }
    Rectangle {
        anchors.fill: parent
        visible: page.viewerOpen
        color: page.theme.panel
        ColumnLayout {
            anchors.fill: parent
            spacing: 4
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 12
                Layout.rightMargin: 8
                Layout.topMargin: 4
                Label {
                    Layout.fillWidth: true
                    font.weight: Font.DemiBold
                    text: page.samplingSession ? "다중 시드 표본 분석" : page.ensembleSession ? "구조 앙상블 · 비교 분석" : "3D 분자 구조 · 기하 분석"
                }
                StudioAction {
                    objectName: "closeConformerButton"
                    theme: page.theme
                    text: "2D 편집기로"
                    mark: "hexagon"
                    onClicked: page.closeViewer()
                }
            }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: page.theme.rule }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                Layout.leftMargin: 12
                Layout.rightMargin: 12
                color: page.theme.mutedInk
                font.pixelSize: page.theme.small
                text: page.ensembleSession ? "표본 내 상대 에너지와 정렬 RMSD를 비교합니다. 순위는 같은 분자와 힘장에만 적용됩니다."
                    : "계산된 단일 구조입니다. 실험 구조·열역학적 안정성·전역 최저 에너지를 증명하지 않습니다."
            }
            CopyResultLabel {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                visible: chemistry.busy || !geometryModel.valid || geometryModel.errorString.length > 0 || ensembleModel.errorString.length > 0
                text: page.samplingSession && chemistry.ensembleBusy ? (chemistry.samplingProgress || "표본 생성 준비 중…")
                    : chemistry.ensembleBusy ? sampleCount.value + "개 후보 생성·비교 중…" : chemistry.busy ? "3D 구조 생성 중…"
                    : chemistry.errorText || ensembleModel.errorString || geometryModel.errorString || chemistry.statusText
            }
            ProgressBar { Layout.fillWidth: true; indeterminate: true; visible: chemistry.ensembleBusy }
            Button { objectName: "cancelEnsemble"; visible: chemistry.ensembleBusy; text: "계산 취소"; onClicked: chemistry.cancelEnsemble() }
            Loader {
                id: conformerLoader
                onLoaded: {
                    item.theme = Qt.binding(() => page.theme)
                    item.selectedEditorIds = Qt.binding(() => structureCanvas.selectedIds)
                    item.useViewDefaults()
                }
                Layout.fillWidth: true
                Layout.fillHeight: true
                // Keep the scene registered until window invalidation releases
                // its render-thread resources, even when switching back to 2D.
                active: false
                visible: geometryModel.valid && !chemistry.busy && hasQuick3D
                source: "qrc:/qt/qml/ChemLab/ui/ConformerView.qml"
            }

        }
    }

    function performAction(action) {
        if (action === "new") moleculeModel.newDocument()
        else if (action === "open") openDialog.open()
        else if (action === "import") {
            importNotice = ""
            importRevision = documentRevision
            chemistry.importSmiles(pendingSmiles)
        }
        else if (action === "exit") exitRequested()
        pendingAction = ""
    }

    function requestAction(action) {
        if (moleculeModel.dirty) {
            pendingAction = action
            unsavedDialog.open()
        } else {
            performAction(action)
        }
    }

    FileDialog {
        id: openDialog
        title: "Molfile 열기"
        fileMode: FileDialog.OpenFile
        nameFilters: ["MDL Molfile (*.mol)"]
        onAccepted: moleculeModel.openFile(selectedFile)
    }
    FileDialog {
        id: saveDialog
        title: "Molfile 저장"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "mol"
        nameFilters: ["MDL Molfile (*.mol)"]
        onAccepted: {
            if (moleculeModel.saveFile(selectedFile) && pendingAction.length > 0)
                performAction(pendingAction)
        }
        onRejected: pendingAction = ""
    }
    Dialog {
        id: unsavedDialog
        implicitWidth: 420
        title: "저장되지 않은 변경 사항"
        modal: true
        closePolicy: Popup.NoAutoClose
        anchors.centerIn: parent
        contentItem: Label { text: "현재 구조를 저장하시겠습니까?"; padding: 20 }
        footer: RowLayout {
            Button {
                text: "저장"
                onClicked: {
                    unsavedDialog.close()
                    if (moleculeModel.filePath.length > 0) {
                        if (moleculeModel.saveCurrent() && pendingAction.length > 0)
                            page.performAction(pendingAction)
                    } else saveDialog.open()
                }
            }
            Button { objectName: "discardUnsavedButton"; text: "저장 안 함"; onClicked: { unsavedDialog.close(); page.performAction(pendingAction) } }
            Button { objectName: "cancelUnsavedButton"; text: "취소"; onClicked: { page.pendingAction = ""; unsavedDialog.close() } }
        }
    }

    function focusInOverlay() {
        for (let item = Window.window?.activeFocusItem; item; item = item.parent)
            if (item === Overlay.overlay) return true
        return false
    }
    readonly property bool shortcutsEnabled: visible && !viewerOpen && !focusInOverlay()
        && !(Window.window && Window.window.activeFocusItem && typeof Window.window.activeFocusItem.insert === "function")
    Shortcut { enabled: page.shortcutsEnabled; sequence: "Ctrl+Z"; onActivated: moleculeModel.undo() }
    Shortcut { enabled: page.shortcutsEnabled; sequence: "Ctrl+Y"; onActivated: moleculeModel.redo() }
    Shortcut { enabled: page.shortcutsEnabled; sequence: "Ctrl+Shift+Z"; onActivated: moleculeModel.redo() }
    Shortcut { enabled: page.shortcutsEnabled && !bondMenu.visible && !periodicTable.visible; sequence: "Esc"; onActivated: structureCanvas.clearSelection() }
    Shortcut { enabled: page.shortcutsEnabled; sequence: "Delete"; onActivated: structureCanvas.deleteSelection() }


    readonly property var chosenAtom: structureCanvas.selectedIds.length === 1
        ? moleculeModel.atoms.find(a => a.id === structureCanvas.selectedIds[0]) : null
    readonly property var chosenBond: structureCanvas.selectedIds.length === 2
        ? moleculeModel.bonds.find(b => b.id === structureCanvas.selectedBondId
            && structureCanvas.selectedIds.includes(b.from) && structureCanvas.selectedIds.includes(b.to)) : null
    readonly property var currentTool: Tools.lookup(tool)
    readonly property string contextName: currentTool.name
    property string lastBond: "bond:1"
    property string lastElement: "C"
    onToolChanged: {
        if (Tools.lookup(tool).button) lastBond = tool
        if (tool.startsWith("element:")) lastElement = tool.slice(8)
    }
    component Command: StudioAction { theme: page.theme }
    component Tool: Command {
        required property string toolId
        readonly property var info: Tools.lookup(toolId)
        mark: info.icon || ""
        symbol: info.symbol || ""
        text: info.name
        help: info.name + (info.key ? "  (" + info.key + ")" : "")
        onlyIcon: true
        selected: page.tool === toolId
        Accessible.checkable: true
        Accessible.checked: selected
        Layout.fillWidth: true
        onClicked: page.tool = toolId
    }
    component Rule: Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: page.theme.rule }
    component VerticalRule: Rectangle { implicitWidth: 1; implicitHeight: 18; color: page.theme.rule }
    component Section: Label {
        color: page.theme.mutedInk
        font.family: page.theme.uiFont
        font.pixelSize: Math.round(12 * page.theme.textScale)
        font.weight: Font.DemiBold
    }
    readonly property var shortcutTools: Tools.tools.concat(["C","N","O"].map(e => Tools.lookup("element:" + e)))
    Keys.onPressed: event => {
        if (!shortcutsEnabled || event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))
            return
        const entry = shortcutTools.find(t => t.key === String.fromCharCode(event.key))
        if (entry) {
            tool = entry.id
            event.accepted = true
        }
    }
    ColumnLayout {
        visible: !page.viewerOpen
        anchors.fill: parent
        spacing: 0
        Rectangle {
            color: page.theme.panel
            Layout.fillWidth: true
            implicitHeight: options.implicitHeight + 7
            RowLayout {
                id: options
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 6
                spacing: 6
                Image {
                    visible: !!page.currentTool.icon
                    Layout.preferredWidth: 18; Layout.preferredHeight: 18
                    sourceSize: Qt.size(18 * Screen.devicePixelRatio, 18 * Screen.devicePixelRatio)
                    source: Icons.source(page.currentTool.icon || "", page.theme.ink)
                }
                Label {
                    objectName: "editorContextLabel"
                    text: page.contextName
                    font.weight: Font.DemiBold
                    color: page.theme.ink
                    Layout.minimumWidth: Math.round(70 * page.theme.textScale)
                }
                Row {
                    visible: !!page.currentTool.button && page.width >= 960
                    Repeater {
                        model: Tools.bonds
                        Command {
                            required property var modelData
                            mark:modelData.icon; text:modelData.name; onlyIcon:true
                            help:modelData.name + "  (" + modelData.key + ")"
                            selected:page.tool===modelData.id
                            Accessible.checkable:true; Accessible.checked:selected
                            onClicked:page.tool=modelData.id
                        }
                    }
                }
                VerticalRule {}
                Row {
                    id: displayPicker
                    objectName: "editorDisplayStyle"
                    property int currentIndex: 0
                    Repeater {
                        model: ["명시식", "골격식"]
                        Command {
                            required property int index
                            required property string modelData
                            text: modelData
                            selected: displayPicker.currentIndex === index
                            Accessible.checkable: true
                            Accessible.checked: selected
                            onClicked: displayPicker.currentIndex = index
                        }
                    }
                }
                Command {
                    visible: page.tool.startsWith("element:") || page.tool.startsWith("map:")
                    objectName: "atomContextButton"
                    mark: "table"; text: "원소 변경"; onClicked: periodicTable.open()
                }
                Item { Layout.fillWidth: true }
                Command {
                    objectName: "generateConformerButton"; mark: "cube"; text: "3D 생성"
                    onlyIcon: page.width < 940
                    enabled: page.canRecord && hasQuick3D && !chemistry.busy && !moleculeModel.empty
                    help: hasQuick3D ? "3D 생성 · 수소 포함 최대 200원자의 연결된 구조" : "Qt Quick 3D SDK가 필요합니다."
                    onClicked: page.startGeometry(false)
                }
                Command { objectName:"openEnsemble"; mark:"ensemble"; onlyIcon:true; text:"앙상블"; visible:page.theme.available("ensemble"); enabled:page.canRecord && hasQuick3D && !chemistry.busy && !moleculeModel.empty; onClicked:ensembleSetup.open() }
                Command { objectName:"openSampling"; mark:"sample"; onlyIcon:true; text:"다중 시드"; visible:page.theme.available("sampling"); enabled:page.canRecord && hasQuick3D && !chemistry.busy && !moleculeModel.empty; onClicked:samplingSetup.open() }
                VerticalRule {}
                Command { objectName:"editorInspectorToggle"; mark:"panel"; onlyIcon:true; text:page.inspectorShown ? "정보 패널 접기" : "정보 패널 열기"; onClicked:page.toggleInspector() }
            }
        }
        Rule {}
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0
            Rectangle {
                Layout.preferredWidth: 48
                Layout.fillHeight: true
                color: page.theme.panel
                Rectangle { anchors.right:parent.right; height:parent.height; width:1; color:page.theme.rule }
                ScrollView {
                    id: toolScroll
                    anchors.fill: parent
                    anchors.margins: 3
                    clip: true
                    contentWidth: availableWidth
                    ScrollBar.vertical.policy: ScrollBar.AlwaysOff
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    ColumnLayout {
                        width: toolScroll.availableWidth
                        spacing: 2
                        Tool { toolId:"select"; objectName:"selectToolButton" }
                        Tool { toolId:"pan"; objectName:"panToolButton" }
                        Rule {}
                        Repeater {
                            model: ["C","N","O"]
                            Tool { required property string modelData; toolId:"element:"+modelData; objectName:"elementTool_"+modelData }
                        }
                        Command {
                            objectName:"openPeriodicTable"
                            readonly property bool other: !["C","N","O"].includes(page.lastElement)
                            readonly property bool mapping: page.tool.startsWith("map:")
                            mark: mapping ? "mapping" : other ? "" : "table"; symbol: other && !mapping ? page.lastElement : ""
                            onlyIcon:true; Layout.fillWidth:true
                            selected: mapping || (other && page.tool === "element:" + page.lastElement)
                            text: mapping ? page.contextName + " · 주기율표" : other ? page.lastElement + " · 주기율표" : "주기율표"
                            onClicked:periodicTable.open()
                        }
                        Rule {}
                        Item {
                            Layout.fillWidth: true
                            implicitHeight: bondGroup.implicitHeight
                            Tool {
                                id: bondGroup
                                anchors.left:parent.left; anchors.right:parent.right
                                anchors.top:parent.top; anchors.bottom:parent.bottom
                                objectName: "bondGroupTool"
                                toolId: page.lastBond
                                onPressAndHold: bondMenu.open()
                                Keys.onRightPressed: bondMenu.open()
                                TapHandler { acceptedButtons: Qt.RightButton; onTapped: bondMenu.open() }
                            }
                            Command {
                                id: flyoutArrow
                                objectName: "bondVariantsButton"
                                anchors.right: parent.right
                                anchors.top:parent.top; anchors.bottom: parent.bottom
                                width: 14
                                text: "결합 종류"; onlyIcon:true
                                contentItem: Item {
                                    Canvas {
                                        anchors.centerIn: parent
                                        width: 7; height: 7
                                        property color ink: page.theme.mutedInk
                                        onInkChanged: requestPaint()
                                        onPaint: {
                                            const c = getContext("2d")
                                            c.reset(); c.fillStyle = ink; c.beginPath()
                                            c.moveTo(1,6); c.lineTo(6,1); c.lineTo(6,6); c.fill()
                                        }
                                    }
                                }
                                onClicked: bondMenu.open()
                            }
                            Basic.Menu {
                                id: bondMenu
                                objectName: "editorBondMenu"
                                x: parent.width + 3
                                width: Math.max(188, 168 * page.theme.textScale)
                                padding: 4
                                onOpened: currentIndex = Tools.bonds.findIndex(v => v.id === page.lastBond)
                                background: Rectangle { color:page.theme.panel; border.color:page.theme.studioColors.control_border; radius:3 }
                                Repeater {
                                    model: Tools.bonds
                                    Basic.MenuItem {
                                        id: variant
                                        required property var modelData
                                        objectName: modelData.button
                                        text: modelData.name
                                        Accessible.name: text
                                        implicitHeight: Math.max(32, page.theme.body + 12)
                                        icon.source: Icons.source(modelData.icon, page.theme.ink)
                                        icon.width: 18; icon.height: 18
                                        icon.color: page.theme.ink
                                        font.family: page.theme.uiFont
                                        font.pixelSize: page.theme.body
                                        contentItem: RowLayout {
                                            spacing: 8
                                            Image { Layout.leftMargin:4; Layout.preferredWidth:18; Layout.preferredHeight:18; sourceSize:Qt.size(18*Screen.devicePixelRatio,18*Screen.devicePixelRatio); source:variant.icon.source }
                                            Label { Layout.fillWidth:true; text:variant.text; color:page.theme.ink }
                                            Label { Layout.rightMargin:6; text:variant.modelData.key; color:page.theme.mutedInk }
                                        }
                                        background: Rectangle {
                                            color:variant.down ? page.theme.studioColors.pressed : variant.highlighted ? page.theme.hoverSurface : page.tool===variant.modelData.id ? page.theme.studioColors.selected : "transparent"
                                            border.color:variant.visualFocus ? page.theme.accent : "transparent"; radius:2
                                        }
                                        onTriggered: page.tool = modelData.id
                                    }
                                }
                            }
                        }
                        Tool { toolId:"ring"; objectName:"ringToolButton" }
                        Rule {}
                        Tool { toolId:"charge:+"; objectName:"chargePlusToolButton" }
                        Tool { toolId:"charge:-"; objectName:"chargeMinusToolButton" }
                        Tool { toolId:"erase"; objectName:"eraseToolButton" }
                    }
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: 240
                spacing: 0
                Rectangle {
                    color:page.theme.graphite
                    Layout.fillWidth:true
                    implicitHeight: documentActions.implicitHeight + 2
                    RowLayout {
                        id: documentActions
                        anchors.fill:parent; anchors.leftMargin:12; anchors.rightMargin:4
                        spacing:2
                        Image { Layout.preferredWidth:16; Layout.preferredHeight:16; sourceSize:Qt.size(16*Screen.devicePixelRatio,16*Screen.devicePixelRatio); source:Icons.source("hexagon",page.theme.mutedInk) }
                        Label { Layout.leftMargin:4; Layout.fillWidth:true; Layout.minimumWidth:10; text:(moleculeModel.filePath ? moleculeModel.filePath.split(/[\\/]/).pop() : page.documentTitle) + (moleculeModel.dirty ? " *" : ""); color:page.theme.ink; elide:Text.ElideMiddle }
                        Command { objectName:"resetStructureButton"; mark:"newDoc"; onlyIcon:true; text:"새 분자"; onClicked:page.requestAction("new") }
                        Command { objectName:"openMolfileButton"; mark:"folder"; onlyIcon:true; text:"Molfile 열기"; onClicked:page.requestAction("open") }
                        Command { objectName:"saveMolfileButton"; mark:"save"; onlyIcon:true; text:"Molfile 저장"; enabled:!moleculeModel.empty; onClicked:{if(moleculeModel.filePath.length) moleculeModel.saveCurrent(); else saveDialog.open()} }
                        VerticalRule {}
                        Command { objectName:"undoButton"; mark:"undo"; onlyIcon:true; text:"실행 취소"; help:"실행 취소  (Ctrl+Z)"; enabled:moleculeModel.canUndo; onClicked:moleculeModel.undo() }
                        Command { objectName:"redoButton"; mark:"redo"; onlyIcon:true; text:"다시 실행"; help:"다시 실행  (Ctrl+Y)"; enabled:moleculeModel.canRedo; onClicked:moleculeModel.redo() }
                    }
                }
                Rule {}
                Item {
                    Layout.fillWidth:true; Layout.fillHeight:true
                    clip: true
                    MoleculeCanvas {
                        id: structureCanvas
                        objectName:"moleculeCanvas"
                        anchors.fill:parent
                        theme:page.theme; tool:page.tool
                        skeletal:displayPicker.currentIndex === 1
                        onSelectedIdsChanged: if (page.cleanupJob && page.cleanupJob.selected_only) page.cancelCleanup()
                        aromaticDisplay: aromaticToggle.checked
                        aromaticity: page.displayedAnalysisMolblock.length && page.displayedAnalysisMolblock === page.currentMolblock ? chemistry.aromaticity : ({})
                    }
                    Column {
                        anchors.centerIn:parent; spacing:8; visible:moleculeModel.empty
                        Label { anchors.horizontalCenter:parent.horizontalCenter; text:"빈 분자 구조"; font.weight:Font.DemiBold; font.pixelSize:Math.round(17*page.theme.textScale); color:page.theme.ink }
                        Label { text:"원소를 선택해 그리거나 SMILES를 불러오세요."; color:page.theme.mutedInk }
                    }
                }
                Rule {}
                Rectangle {
                    Layout.fillWidth:true; implicitHeight: viewActions.implicitHeight + 2; color:page.theme.graphite
                    RowLayout {
                        id:viewActions; anchors.fill:parent; anchors.leftMargin:4; anchors.rightMargin:6; spacing:1
                        Command { mark:"minusZoom"; onlyIcon:true; text:"축소"; onClicked:structureCanvas.zoomAt(structureCanvas.width/2,structureCanvas.height/2,1/1.25) }
                        Command { text:Math.round(structureCanvas.zoom*100)+"%"; help:"원래 배율 (1:1)"; onClicked:structureCanvas.resetView() }
                        Command { mark:"plusZoom"; onlyIcon:true; text:"확대"; onClicked:structureCanvas.zoomAt(structureCanvas.width/2,structureCanvas.height/2,1.25) }
                        Command { mark:"fit"; onlyIcon:true; text:"전체 구조 맞춤"; onClicked:structureCanvas.fitView() }
                        Item { Layout.fillWidth:true }
                        Command { objectName:"cleanupStructureButton"; mark:"clean"; text:"구조 정렬"; onlyIcon:structureCanvas.width<490; enabled:!moleculeModel.empty && !chemistry.busy && !depictionChemistry.busy; onClicked:page.startCleanup(false) }
                        Command { objectName:"cleanupSelectionButton"; mark:"clean"; text:"선택 정렬"; visible:structureCanvas.selectedIds.length>0; enabled:!chemistry.busy && !depictionChemistry.busy; onClicked:page.startCleanup(true) }
                        Command { objectName:"cancelCleanupButton"; text:"정렬 취소"; visible:depictionChemistry.busy; onClicked:page.cancelCleanup() }
                    }
                }
            }

        // Actions and results
        Rectangle {
            objectName: "editorInspector"
            visible: page.inspectorShown
            Layout.preferredWidth: Math.min(page.width * 0.4, page.inspectorWidth)
            MouseArea {
                objectName: "inspectorHandle"
                anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom
                width: 8; z: 3; cursorShape: Qt.SplitHCursor
                property real initialX
                property int initialWidth
                onPressed: function(mouse) { initialX = mapToItem(page, mouse.x, mouse.y).x; initialWidth = parent.width }
                onPositionChanged: function(mouse) {
                    if (pressed) page.inspectorResized(Math.round(Math.max(210, Math.min(490, initialWidth + initialX - mapToItem(page, mouse.x, mouse.y).x))))
                }
            }
            Layout.fillHeight: true
            color: page.theme.panel
            Rectangle { anchors.left:parent.left; height:parent.height; width:1; color:page.theme.rule }
            RowLayout {
                id: dockTabs
                anchors.left:parent.left; anchors.right:parent.right; anchors.top:parent.top
                anchors.leftMargin:8; height:documentActions.parent.height; spacing:0
                Repeater {
                    model: ["속성", "표시"]
                    Command {
                        required property int index
                        required property string modelData
                        objectName:index === 0 ? "editorPropertiesTab" : "editorViewTab"
                        text:modelData; selected:page.dockTab === index
                        Accessible.role: Accessible.PageTab
                        Accessible.selected: selected
                        Layout.fillHeight:true
                        background:Rectangle {
                            color:parent.hovered ? page.theme.hoverSurface : "transparent"
                            border.color:parent.visualFocus ? page.theme.accent : "transparent"
                            Rectangle { visible:parent.parent.selected; anchors.bottom:parent.bottom; width:parent.width; height:2; color:page.theme.accent }
                        }
                        onClicked: page.dockTab = index
                    }
                }
                Item { Layout.fillWidth:true }
            }
            Rectangle { anchors.top:dockTabs.bottom; anchors.left:parent.left; anchors.right:parent.right; height:1; color:page.theme.rule }
            ColumnLayout {
                visible:page.dockTab===1
                anchors.left:parent.left; anchors.right:parent.right; anchors.top:dockTabs.bottom
                anchors.margins:12; spacing:8
                Section { text:"구조 표시" }
                Basic.CheckBox {
                    id:aromaticToggle; objectName:"aromaticDisplayToggle"; text:"방향족 점선"
                    palette.windowText:page.theme.ink; palette.highlight:page.theme.accent
                    ToolTip.visible:hovered; ToolTip.text:"현재 RDKit 분석에서 확인한 방향족 결합 표시"
                }
            }

            ScrollView {
                id: actionScroll
                objectName: "actionScroll"
                visible:page.dockTab===0
                anchors.left:parent.left; anchors.right:parent.right; anchors.top:dockTabs.bottom; anchors.bottom:parent.bottom
                anchors.margins: 2
                clip: true
                contentWidth: availableWidth
                contentHeight: actionColumn.implicitHeight + 44
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            ColumnLayout {
                id: actionColumn
                x: 12
                y: 12
                width: actionScroll.availableWidth - 24
                spacing: page.theme.dense ? 7 : 10

                CopyResultLabel {
                    Layout.fillWidth:true
                    copyValue:moleculeModel.empty ? "" : "원자 " + moleculeModel.atomCount + "개 · 결합 " + moleculeModel.bonds.length + "개 · 형식 전하 " + moleculeModel.atoms.reduce((sum,a)=>sum+a.charge,0)
                    text:page.chosenAtom ? page.chosenAtom.element+" 원자" : page.chosenBond ? "결합 속성" : page.selectionCount ? "선택 속성" : "분자 구조"
                    font.pixelSize:Math.round(16*page.theme.textScale); font.weight:Font.DemiBold; color:page.theme.ink
                }
                RowLayout {
                    objectName:"editorGraphSummary"
                    Layout.fillWidth:true; spacing:6
                    Repeater {
                        model: ["원자", "결합", "형식 전하"]
                        Column {
                            required property int index
                            required property string modelData
                            Layout.fillWidth:true; spacing:2
                            Label { text:parent.modelData; color:page.theme.mutedInk; font.pixelSize:Math.round(12*page.theme.textScale) }
                            Label {
                                text:parent.index===0 ? moleculeModel.atomCount : parent.index===1 ? moleculeModel.bonds.length : moleculeModel.atoms.reduce((sum,a)=>sum+a.charge,0)
                                color:page.theme.ink; font.pixelSize:Math.round(18*page.theme.textScale); font.family:page.theme.dataFont
                            }
                        }
                    }
                }
                Rule {}
                CopyResultLabel {
                    objectName:"selectionProperties"
                    Layout.fillWidth:true; wrapMode:Text.WordWrap
                    color:page.theme.ink; visible:!!text
                    text: {
                        if (page.chosenAtom) {
                            const a=page.chosenAtom
                            const e=moleculeModel.elements.find(row => row.symbol === a.element)
                            const neighbors=moleculeModel.bonds.filter(b=>b.from===a.id || b.to===a.id).length
                            return "원자 번호 " + e.number + "  ·  형식 전하 " + a.charge
                                + "\n연결 원자 " + neighbors + "개" + (a.isotope ? "  ·  질량수 " + a.isotope : "")
                                + (a.atomMap ? "  ·  매핑 " + a.atomMap : "")
                        }
                        if (page.chosenBond) {
                            const b=page.chosenBond
                            return "결합 차수 " + b.order + (b.stereo===1 ? "  ·  실선 쐐기" : b.stereo===6 ? "  ·  해시 쐐기" : "")
                        }
                        return structureCanvas.selectedIds.length ? "선택한 원자 " + structureCanvas.selectedIds.length + "개" : ""
                    }
                }

                Command {
                    objectName: "editorIsotopesButton"
                    Layout.fillWidth: true
                    readonly property var atom: structureCanvas.selectedIds.length === 1
                        ? moleculeModel.atomById(structureCanvas.selectedIds[0]) : null
                    readonly property string symbol: atom ? atom.element :
                        (page.tool.startsWith("element:") ? page.tool.slice(8) : "")
                    visible: symbol.length > 0
                    text: symbol + " 동위원소 보기"
                    onClicked: page.isotopesRequested(symbol, atom ? (atom.isotope || 0) : 0)
                }
                Label {
                    text: "SMILES 입력"
                    color: page.theme.mutedInk
                    font.family: page.theme.uiFont
                    font.pixelSize: Math.round(12 * page.theme.textScale)
                    font.weight: Font.DemiBold
                    Layout.topMargin: 6
                }
                RowLayout {
                    spacing: 8
                    Layout.fillWidth: true
                    TextField {
                        id: importField
                        Accessible.name:"SMILES 입력"
                        objectName: "importSmilesField"
                        Layout.fillWidth: true
                        placeholderText: "예: CCO"
                        color: page.theme.ink
                        font.family: page.theme.dataFont
                        font.pixelSize: Math.round(13 * page.theme.textScale)
                        selectByMouse: true
                        background: Rectangle {
                            color: page.theme.graphite
                            border.color: importField.activeFocus ? page.theme.accent : page.theme.studioColors.control_border
                            border.width: 1
                            radius: 4
                        }
                        Keys.onReturnPressed: if (importButton.enabled) importButton.clicked()
                    }
                    Command {
                        framed:true
                        mark: ""
                        id: importButton
                        objectName: "importSmilesButton"
                        text: "불러오기"
                        enabled: page.canRecord && !chemistry.busy && importField.displayText.trim().length > 0
                        font.family: page.theme.uiFont
                        font.pixelSize: Math.round(13 * page.theme.textScale)
                        onClicked: {
                            page.pendingSmiles = importField.text
                            page.requestAction("import")
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth:true; spacing:4
                    Command {
                        mark: "analyze"
                        primary: !page.displayedAnalysisMolblock || page.displayedAnalysisMolblock !== page.currentMolblock
                        framed: !primary
                        id: analyzeButton
                        objectName: "analyzeStructureButton"
                        text: chemistry.busy ? "분석 중…" : primary ? "분석" : "다시 분석"
                        enabled: page.canRecord && !chemistry.busy && !moleculeModel.empty
                        font.family: page.theme.uiFont
                        font.pixelSize: Math.round(14 * page.theme.textScale)
                        font.weight: Font.DemiBold
                        Layout.fillWidth: true
                        onClicked: {
                            var molblock = moleculeModel.toMolblock()
                            chemistry.analyzeMolblock(molblock)
                            page.pendingAnalysisMolblock = chemistry.busy ? molblock : ""
                        }
                    }

                    Command {
                        mark: "search"
                        objectName: "findEditorCompoundButton"
                        text: "물질 탐색에서 찾기"; onlyIcon:true
                        enabled: !moleculeModel.empty && !explorationChemistry.busy
                        onClicked: page.compoundSearchRequested()
                    }
                }
                BusyIndicator {
                    running: chemistry.busy
                    visible: running
                    Layout.alignment: Qt.AlignHCenter
                }

                Rectangle {
                    visible: chemistry.errorText.length > 0 || moleculeModel.errorString.length > 0 || page.importNotice.length > 0
                    color: page.theme.panelRaised
                    border.color: page.theme.warning
                    border.width: 1
                    radius: 4
                    Layout.fillWidth: true
                    implicitHeight: editorErrorLabel.implicitHeight + 24
                    CopyResultLabel {
                        id: editorErrorLabel
                        anchors.fill: parent
                        anchors.margins: 12
                        text: page.importNotice.length > 0 ? page.importNotice : (moleculeModel.errorString.length > 0 ? moleculeModel.errorString : chemistry.errorText)
                        color: page.theme.warning
                        font.family: page.theme.uiFont
                        font.pixelSize: Math.round(13 * page.theme.textScale)
                        wrapMode: Text.WordWrap
                    }
                }

                Rectangle { Layout.fillWidth: true; height: 1; color: page.theme.rule; Layout.topMargin: 4 }

                AnalysisResultPanel {
                    objectName: "editorResults"
                    studio:true
                    Layout.fillWidth: true
                    Layout.preferredHeight: implicitHeight
                    theme: page.theme
                    sectionTitle: "분석 결과"
                    emptyHint: "분석 결과가 여기에 표시됩니다"
                    resultHint: "RDKit · 계산값"
                    formulaLabel: "분자식"
                    weightLabel: "평균 분자량"
                    smilesLabel: "표준 SMILES"
                    showResult: page.displayedAnalysisMolblock.length > 0
                                && page.displayedAnalysisMolblock === page.currentMolblock
                }

                Label {
                    visible: !moleculeModel.empty
                    Layout.fillWidth: true
                    text: "Molfile 구조를 RDKit으로 검증합니다. 분자량과 특성은 계산값입니다."
                    color: page.theme.mutedInk
                    font.pixelSize: page.theme.small
                    wrapMode: Text.WordWrap
                }
            }
            }
        }
    }

    }

    Connections {
        target: chemistry
        function onStateChanged() {
            if (chemistry.busy && page.cleanupJob) page.cancelCleanup()
        }
        function onResultChanged() {
            const current = page.conformerRevision === page.documentRevision && page.conformerSource === page.currentMolblock
            if (current && chemistry.ensemble.members !== undefined) {
                ensembleModel.load(chemistry.ensemble, page.conformerSourceAtoms)
                page.scientificResult(chemistry.ensemble.sampling ? "Sampling" : "Ensemble")
            } else if (current && chemistry.conformer.atoms !== undefined) {
                ensembleModel.clear()
                geometryModel.load(chemistry.conformer, page.conformerSourceAtoms)
                page.scientificResult("3D")
            } else {
                ensembleModel.clear()
                geometryModel.clear()
            }
            if (chemistry.formula.length === 0) {
                page.displayedAnalysisMolblock = ""
                page.pendingAnalysisMolblock = ""
            } else if (page.pendingAnalysisMolblock.length > 0) {
                if (page.pendingAnalysisMolblock === page.currentMolblock) {
                    page.displayedAnalysisMolblock = page.pendingAnalysisMolblock
                    page.scientificResult("Analysis")
                }
                page.pendingAnalysisMolblock = ""
            }
        }
        function onErrorChanged() {
            if (chemistry.errorText.length > 0)
                page.pendingAnalysisMolblock = ""
        }
        function onStructureImported(molblock) {
            if (page.importRevision !== page.documentRevision) {
                page.importNotice = "불러오는 동안 문서가 변경되어 가져오기를 취소했습니다. 다시 불러오세요."
                return
            }
            if (moleculeModel.loadFromMolblock(molblock)) {
                importField.cursorPosition = 0
                structureCanvas.fitDrawing(1)
                page.displayedAnalysisMolblock = page.currentMolblock
                page.scientificResult("Import")
            }
        }
    }
    Connections {
        target: moleculeModel
        function onStructureChanged() {
            if (page.cleanupJob) page.cancelCleanup()
            if (moleculeModel.depictionOnlyChange) {
                const wasCurrent = page.displayedAnalysisMolblock.length > 0 && page.displayedAnalysisMolblock === page.currentMolblock
                const hadConformer = page.conformerRevision === page.documentRevision && page.conformerSource === page.currentMolblock
                page.documentRevision++
                page.currentMolblock = moleculeModel.toMolblock()
                if (wasCurrent) page.displayedAnalysisMolblock = page.currentMolblock
                if (hadConformer) {
                    page.conformerRevision = page.documentRevision
                    page.conformerSource = page.currentMolblock
                    page.conformerSourceAtoms = moleculeModel.atoms
                }
                return
            }
            if (chemistry.ensembleBusy) chemistry.cancelEnsemble()
            ensembleModel.clear()
            geometryModel.clear()
            page.documentRevision++
            page.currentMolblock = moleculeModel.toMolblock()
        }
    }
}
