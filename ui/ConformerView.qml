import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import QtQuick3D

Item {
    id: root
    objectName: "conformerViewport"
    property QtObject theme: ChemTheme { studio: true }
    property bool inspectorOpen: true
    property bool autoFit: true
    property var selectedEditorIds: []
    function selectFromEditor() {
        const indices=[]
        for (const id of selectedEditorIds) {
            const i=geometryModel.atoms.findIndex(a => a.editor_id === id)
            if (i>=0) indices.push(i)
        }
        if (!indices.length) return
        geometryModel.clearSelection()
        for (const i of indices) geometryModel.selectAtom(i)
    }
    readonly property bool proMode: !!theme && theme.pro
    readonly property bool hasEnsemble: ensembleModel.rows.length > 0
    readonly property bool comparing: proMode && hasEnsemble && browser.overlay && !geometryModel.initialGeometry && typeof ensembleModel.rmsd === "number"
    readonly property var atoms: comparing ? ensembleModel.alignedAtoms : geometryModel.atoms
    readonly property int atomCount: atoms.length
    property real yaw: 0
    property real pitch: 0
    property real distance: 600
    property real panX: 0
    property real panY: 0
    property bool showIndices: false
    signal workspaceEdited()
    onYawChanged: workspaceEdited()
    onPitchChanged: workspaceEdited()
    onDistanceChanged: workspaceEdited()
    onPanXChanged: workspaceEdited()
    onPanYChanged: workspaceEdited()
    onShowIndicesChanged: workspaceEdited()
    onDisplayStyleChanged: {
        Qt.callLater(refitIfNeeded)
        workspaceEdited()
    }
    onComparingChanged: Qt.callLater(refitIfNeeded)
    function useViewDefaults() {
        if (theme) { styleChooser.currentIndex=theme.representation; showIndices=theme.atomNumbers }
    }
    function workspaceState() {
        return {yaw, pitch, distance, panX, panY, showIndices,
                style: styleChooser.currentIndex, inspector: inspectorTabs.currentIndex,
                overlay: browser.overlay, sampling_tab: browser.selectedTab,
                initial: geometryModel.initialGeometry, measurement: geometryModel.measurementMode,
                selection: geometryModel.selection}
    }
    function restoreWorkspace(v) {
        yaw = v.yaw ?? 0; pitch = v.pitch ?? 0; panX = v.panX ?? 0; panY = v.panY ?? 0
        autoFit = v.distance === undefined
        if (v.distance !== undefined) distance = Math.max(80,Math.min(20000,v.distance))
        styleChooser.currentIndex = v.style ?? 0
        showIndices = v.showIndices || false
        browser.overlay = !!v.overlay && root.hasEnsemble
        browser.selectedTab = v.sampling_tab ?? 0
        inspectorTabs.currentIndex = v.inspector ?? (root.hasEnsemble ? 2 : 0)
        geometryModel.initialGeometry = !!v.initial
        geometryModel.measurementMode = v.measurement || "inspect"
        geometryModel.clearSelection()
        for (const atom of v.selection || []) geometryModel.selectAtom(atom)
    }
    Connections { target: geometryModel; function onSelectionChanged() { root.workspaceEdited() } }
    Connections { target: browser; function onOverlayChanged() { root.workspaceEdited() }
        function onSelectedTabChanged() { root.workspaceEdited() } }
    Connections { target: inspectorTabs; function onCurrentIndexChanged() { root.workspaceEdited() } }
    readonly property int displayStyle: styleChooser.currentIndex
    readonly property var details: geometryModel.metadata
    function energy(value) { return typeof value === "number" && isFinite(value) ? value.toFixed(4) : "산출 불가" }
    function optimizationStatus(status) {
        return ({converged: "수렴", iteration_limit: "반복 한도 · 미수렴", failed: "최적화 실패",
                 unsupported: "힘장 매개변수 없음", not_requested: "최적화 요청 없음"})[status] || ""
    }
    readonly property color ink: theme ? theme.ink : "#e7eee9"
    readonly property color mutedInk: theme ? theme.mutedInk : "#9ba9a1"
    readonly property color selectedColor: theme ? theme.warning : "#e9a960"
    readonly property var inspectedAtom: geometryModel.selection.length > 0
        ? (atoms[geometryModel.selection[geometryModel.selection.length - 1]] || {})
        : (atoms[atomChooser.currentIndex] || {})

    function point(atom) { return atom ? Qt.vector3d(atom.x * 40, atom.y * 40, atom.z * 40) : Qt.vector3d(0,0,0) }
    function atomRadius(atom) {
        return displayStyle === 1 ? Math.max(0.35, atom.vdw_radius)
            : displayStyle === 2 ? 0.13 : Math.max(0.20, atom.covalent_radius * 0.45)
    }
    function refitIfNeeded() {
        if (autoFit) fit()
    }
    function fit() {
        if (!geometryModel.valid || view.width <= 0 || view.height <= 0)
            return
        autoFit = true
        let radius = 1
        for (const a of atoms)
            radius = Math.max(radius, Math.hypot(a.x, a.y, a.z) + atomRadius(a))
        if (comparing) {
            for (const a of ensembleModel.referenceAtoms)
                radius = Math.max(radius, Math.hypot(a.x, a.y, a.z) + 0.275)
        }
        var aspect = Math.max(0.2, view.width / Math.max(1, view.height))
        var halfAngle = Math.atan(Math.tan(Math.PI / 8) * Math.min(1, aspect))
        distance = Math.max(128, radius * 40 / Math.sin(halfAngle) * 1.15)
        panX = 0; panY = 0
    }
    function resetCamera() { yaw = 0; pitch = 0; fit() }
    function zoom(factor) { autoFit = false; distance = Math.max(80, Math.min(20000, distance * factor)) }
    function projectAtom(index) {
        return view.mapFrom3DScene(moleculeNode.mapPositionToScene(point(atoms[index])))
    }
    function screenPoint(index) {
        // Qt's projection methods do not notify QML when the camera moves.
        moleculeNode.sceneTransform; orbitCamera.sceneTransform; view.width; view.height
        return index === undefined ? Qt.vector3d(0,0,-1) : projectAtom(index)
    }
    function pickAtom(x, y) {
        var hit = view.pick(x, y)
        if (hit.objectHit && hit.objectHit.atomIndex !== undefined)
            geometryModel.selectAtom(hit.objectHit.atomIndex)
    }
    Connections { target: geometryModel; function onDataChanged() { root.savedPath = ""; if (!ensembleModel.switchingMember()) root.resetCamera() } }
    Connections { target: ensembleModel; function onEnsembleChanged() {
        if (ensembleModel.rows.length) {
            inspectorTabs.currentIndex = 2
            Qt.callLater(function() { inspectorScroll.contentItem.contentY = 0 })
        }
        else if (inspectorTabs.currentIndex === 2) inspectorTabs.currentIndex = 0
    } }
    Component.onCompleted: resetCamera()
    property string exportFormat: "sdf"
    property string savedPath: ""
    function chooseExport(format) {
        exportFormat = format
        exportDialog.open()
    }
    FileDialog {
        id: exportDialog
        title: root.exportFormat === "sdf" ? "3D SDF 저장" : "XYZ 좌표 저장"
        fileMode: FileDialog.SaveFile
        defaultSuffix: root.exportFormat
        nameFilters: root.exportFormat === "sdf" ? ["3D SDfile (*.sdf)"] : ["XYZ coordinates (*.xyz)"]
        // Native SaveFile confirms an existing destination before accepted.
        onAccepted: if (geometryModel.exportFile(selectedFile, root.exportFormat, true))
            root.savedPath = selectedFile.toString()
    }

    Rectangle { anchors.fill: parent; color: root.theme ? root.theme.panel : "#17252e" }
    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 4
            spacing: 4
            ComboBox {
                Layout.preferredWidth: 148 * root.theme.textScale
                id: styleChooser
                objectName: "conformerStyle"
                Accessible.name: "분자 표시 방식"
                model: ["공과 막대", "공간 채움", "와이어프레임"]
            }
            StudioAction { theme: root.theme; mark: "fit"; onlyIcon: root.width < 900; objectName: "conformerFitButton"; text: "화면 맞춤"; onClicked: root.fit() }
            StudioAction { theme: root.theme; objectName: "conformerResetButton"; text: "시점 초기화"; onClicked: root.resetCamera() }
            StudioAction { theme: root.theme; mark: "plusZoom"; onlyIcon: true; objectName: "conformerZoomInButton"; text: "확대"; onClicked: root.zoom(0.85) }
            StudioAction { theme: root.theme; mark: "minusZoom"; onlyIcon: true; text: "축소"; onClicked: root.zoom(1.18) }
            CheckBox { text: "원자 번호"; checked: root.showIndices; onToggled: root.showIndices = checked }
            CheckBox {
                objectName: "conformerInitialGeometry"
                visible: root.proMode
                text: "초기 좌표"
                enabled: typeof root.details.final_energy === "number"
                checked: geometryModel.initialGeometry
                onToggled: geometryModel.initialGeometry = checked
            }
            Item { Layout.fillWidth: true }
            StudioAction {
                objectName: "conformerInspectorToggle"
                theme: root.theme
                mark: "panel"
                onlyIcon: true
                text: root.inspectorOpen ? "분석 패널 접기" : "분석 패널 펼치기"
                selected: root.inspectorOpen
                onClicked: root.inspectorOpen = !root.inspectorOpen
            }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: root.theme.rule }
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0
            Item {
                id: viewportArea
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                View3D {
                    id: view
                    anchors.fill: parent
                    // A newly visible Loader can receive the result before layout.
                    // Refit after the actual viewport dimensions settle.
                    onWidthChanged: Qt.callLater(root.refitIfNeeded)
                    onHeightChanged: Qt.callLater(root.refitIfNeeded)
                    environment: SceneEnvironment {
                        backgroundMode: SceneEnvironment.Color; clearColor: root.theme ? root.theme.canvas : "#121212"
                        antialiasingMode: root.theme?.antialias3D ? SceneEnvironment.MSAA : SceneEnvironment.NoAA
                        antialiasingQuality: SceneEnvironment.Medium
                    }
                    PerspectiveCamera {
                        id: orbitCamera
                        x: root.panX; y: root.panY; z: root.distance
                        fieldOfView: 45; clipNear: 1; clipFar: 60000
                    }
                    camera: orbitCamera
                    DirectionalLight { eulerRotation: Qt.vector3d(-30,-30,0); brightness: 1.1 }
                    DirectionalLight { eulerRotation: Qt.vector3d(30,150,0); brightness: 0.55 }
                    Node {
                        id: moleculeNode
                        eulerRotation: Qt.vector3d(root.pitch, root.yaw, 0)
                        Repeater3D {
                            model: root.comparing ? ensembleModel.referenceAtoms : []
                            delegate: Model {
                                required property var modelData
                                source: "#Sphere"; pickable: false
                                position: root.point(modelData); scale: Qt.vector3d(0.22,0.22,0.22)
                                opacity: 0.55
                                materials: PrincipledMaterial { baseColor: "#2fd6e3"; emissiveFactor: Qt.vector3d(0,0.4,0.45) }
                            }
                        }
                        Repeater3D {
                            model: root.atoms
                            delegate: Model {
                                required property var modelData
                                required property int index
                                readonly property int atomIndex: index
                                readonly property bool selected: geometryModel.selection.indexOf(index) >= 0
                                source: "#Sphere"
                                position: root.point(modelData)
                                readonly property real radiusAngstrom: root.atomRadius(modelData)
                                // Built-in sphere radius is 50 scene units. One angstrom is 40.
                                scale: Qt.vector3d(1,1,1).times(radiusAngstrom * 0.8)
                                pickable: true
                                materials: PrincipledMaterial {
                                    baseColor: moleculeModel.elementColor(modelData.element)
                                    emissiveFactor: selected ? Qt.vector3d(0.45,0.23,0.05) : Qt.vector3d(0,0,0)
                                    roughness: 0.65
                                }
                            }
                        }
                        Repeater3D {
                            model: geometryModel.bonds
                            delegate: Model {
                                required property var modelData
                                readonly property vector3d a: root.point(root.atoms[modelData.from])
                                readonly property vector3d b: root.point(root.atoms[modelData.to])
                                readonly property vector3d delta: b.minus(a)
                                readonly property real length: delta.length()
                                readonly property vector3d direction: length > 0 ? delta.times(1/length) : Qt.vector3d(0,1,0)
                                readonly property real w: Math.sqrt(Math.max(0,(1+direction.y)/2))
                                source: "#Cylinder"
                                position: a.plus(b).times(0.5)
                                visible: root.displayStyle !== 1
                                readonly property real thickness: root.displayStyle === 2 ? 0.023 : 0.07
                                scale: Qt.vector3d(thickness,length/100,thickness)
                                rotation: w < 0.00001 ? Qt.quaternion(0,1,0,0)
                                    : Qt.quaternion(w,direction.z/(2*w),0,-direction.x/(2*w))
                                materials: PrincipledMaterial { baseColor: "#aebdb5"; roughness: 0.7 }
                            }
                        }
                    }
                }
                Repeater {
                    model: Math.max(0, geometryModel.selection.length - 1)
                    delegate: Rectangle {
                        required property int index
                        property vector3d start: root.screenPoint(geometryModel.selection[index])
                        property vector3d end: root.screenPoint(geometryModel.selection[index + 1])
                        x: start.x; y: start.y
                        width: Math.hypot(end.x - start.x, end.y - start.y)
                        height: 2
                        rotation: Math.atan2(end.y - start.y, end.x - start.x) * 180 / Math.PI
                        transformOrigin: Item.Left
                        color: root.selectedColor
                        visible: start.z > 0 && end.z > 0
                    }
                }
                Repeater {
                    model: root.atoms
                    delegate: Label {
                        required property var modelData
                        required property int index
                        property bool annotated: root.showIndices || geometryModel.selection.indexOf(index) >= 0
                        property vector3d projected: annotated ? root.screenPoint(index) : Qt.vector3d(0,0,-1)
                        visible: annotated && projected.z > 0
                        x: projected.x + 10; y: projected.y - height - 6
                        text: modelData.element + (index+1)
                        color: geometryModel.selection.indexOf(index) >= 0 ? root.selectedColor : root.ink
                        font.bold: true
                        padding: 3
                        background: Rectangle { color: root.theme ? root.theme.panel : "#222222"; radius: 2 }
                    }
                }
                MouseArea {
                    objectName: "conformerMouseArea"
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
                    property point last
                    property point pressedAt
                    property bool dragged: false
                    onPressed: function(mouse) { last = Qt.point(mouse.x,mouse.y); pressedAt=last; dragged=false }
                    onPositionChanged: function(mouse) {
                        if (!pressed) return
                        var dx=mouse.x-last.x, dy=mouse.y-last.y
                        if (Math.abs(mouse.x-pressedAt.x)+Math.abs(mouse.y-pressedAt.y)>4) dragged=true
                        if (pressedButtons & (Qt.RightButton|Qt.MiddleButton) || mouse.modifiers & Qt.ShiftModifier) {
                            var factor = root.distance * 2 * Math.tan(Math.PI/8) / Math.max(1,view.height)
                            root.autoFit = false
                            root.panX -= dx*factor; root.panY += dy*factor
                        } else {
                            root.yaw += dx*0.5
                            root.pitch = Math.max(-89,Math.min(89,root.pitch+dy*0.5))
                        }
                        last=Qt.point(mouse.x,mouse.y)
                    }
                    onReleased: function(mouse) { if (!dragged && mouse.button === Qt.LeftButton) root.pickAtom(mouse.x,mouse.y) }
                    onWheel: function(wheel) { root.zoom(wheel.angleDelta.y>0 ? 0.9 : 1.1) }
                    onDoubleClicked: root.fit()
                }
            }
            Rectangle { visible: root.inspectorOpen; Layout.fillHeight: true; implicitWidth: 1; color: root.theme.rule }
            ColumnLayout {
                visible: root.inspectorOpen
                spacing: 0
                Layout.fillWidth: false
                Layout.maximumWidth: Layout.preferredWidth
                Layout.preferredWidth: Math.min(root.width * 0.43, (root.hasEnsemble ? 340 : 300) * root.theme.textScale)
                Layout.minimumWidth: 0
                Layout.fillHeight: true
                TabBar {
                    id: inspectorTabs
                    visible: root.proMode
                    Layout.fillWidth: true
                    WorkspaceTab { objectName: "conformerMeasurementTab"; text: "원자 · 측정" }
                    WorkspaceTab { objectName: "conformerEnergyTab"; text: "최적화" }
                    WorkspaceTab { objectName: "ensembleTab"; text: "앙상블"; visible: root.hasEnsemble }
                }
                ScrollView {
                    id: inspectorScroll
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentWidth: availableWidth
                    clip: true
                    padding: 12
                    ColumnLayout {
                        width: inspectorScroll.availableWidth
                        spacing: 8
                        EnsembleBrowser { id: browser; theme: root.theme; Layout.fillWidth: true; visible: root.proMode && inspectorTabs.currentIndex === 2 && root.hasEnsemble }
                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: !root.proMode || inspectorTabs.currentIndex === 0
                            Label { text: "기하 측정"; color: root.ink; font.bold: true }
                            ComboBox {
                                objectName: "conformerMeasurementMode"
                                Accessible.name: "기하 측정 방식"
                                Layout.fillWidth: true
                                model: ["원자 정보", "거리 · 2개", "결합각 · 3개", "이면각 · 4개"]
                                delegate: ItemDelegate {
                                    required property int index
                                    required property var modelData
                                    text: modelData
                                    visible: index < 3 || root.proMode
                                    height: visible ? implicitHeight : 0
                                    width: parent ? parent.width : implicitWidth
                                }
                                currentIndex: ["inspect","distance","angle","dihedral"].indexOf(geometryModel.measurementMode)
                                onCurrentIndexChanged: if (currentIndex >= 0)
                                    geometryModel.measurementMode = ["inspect","distance","angle","dihedral"][currentIndex]
                            }
                            CopyResultLabel {
                                objectName: "conformerMeasurementReadout"
                                Layout.fillWidth: true; wrapMode: Text.Wrap
                                color: root.selectedColor; font.family: root.theme.dataFont
                                text: !root.proMode && geometryModel.measurementMode === "dihedral" ? "거리 또는 결합각을 선택하세요."
                                    : geometryModel.measurementMode==="distance" && root.theme?.nanometres && geometryModel.measurement.valid
                                    ? (geometryModel.measurement.value / 10).toFixed(4)+" nm" : geometryModel.measurementText
                            }
                            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: root.theme.rule }
                            Label { text: "원자 번호"; color: root.ink; font.bold: true }
                            ComboBox {
                                id: atomChooser
                                objectName: "conformerAtomChooser"
                                Layout.fillWidth: true
                                model: root.atoms.map(function(a,i) { return a.element + (i+1) })
                                Accessible.name: "원자 번호 선택"
                            }
                            WorkbenchButton { text: "선택 / 해제"; objectName: "conformerSelectAtomButton"; onClicked: geometryModel.selectAtom(atomChooser.currentIndex) }
                            Label {
                                Layout.fillWidth: true; wrapMode: Text.Wrap; color: root.ink
                                text: root.inspectedAtom.element === undefined ? "원자를 클릭하세요." :
                                root.inspectedAtom.element + (root.inspectedAtom.id+1) + " · 원자번호 " + root.inspectedAtom.atomic_number
                                + "\n형식 전하 " + root.inspectedAtom.formal_charge
                                + "\n" + (root.inspectedAtom.editor_id === null || root.inspectedAtom.editor_id === undefined
                                ? "추가된 수소 · 2D 원자 없음" : "편집기 원자 번호 " + root.inspectedAtom.editor_id)
                                + "\n공유 반지름 " + root.inspectedAtom.covalent_radius + " Å"
                                + "\nvdW 반지름 " + root.inspectedAtom.vdw_radius + " Å"
                            }
                            CopyResultLabel { Layout.fillWidth: true; wrapMode: Text.Wrap; color: root.selectedColor; text: geometryModel.selectionText }
                            WorkbenchButton { visible:root.selectedEditorIds.length>0;text:"2D에서 선택한 원자 보기";onClicked:root.selectFromEditor() }
                            WorkbenchButton { text: "선택 지우기"; onClicked: geometryModel.clearSelection() }
                            Label { Layout.fillWidth: true; wrapMode: Text.Wrap; color: root.mutedInk; text: "반지름: RDKit PeriodicTable\n결합은 입력 그래프의 연결을 표시하며, 막대 수는 결합 차수를 나타내지 않습니다." }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: root.proMode && inspectorTabs.currentIndex === 1
                            Label { text: "힘장 최적화"; font.bold: true; color: root.ink }
                            CopyResultLabel {
                                Layout.fillWidth: true; wrapMode: Text.Wrap; color: root.ink
                                text: (root.details.method || "") + " · seed " + (root.details.seed || "")
                                + "\n" + (root.details.force_field || "") + " · " + root.optimizationStatus(root.details.optimization)
                                + "\n표시 좌표 · " + (geometryModel.initialGeometry || typeof root.details.final_energy !== "number" ? "ETKDG 초기 구조" : "최적화 결과")
                            }
                            CopyResultLabel {
                                objectName: "conformerEnergyReadout"
                                Layout.fillWidth: true; wrapMode: Text.Wrap; color: root.ink
                                font.family: root.theme.dataFont
                                text: "에너지 (kcal/mol)\n초기  " + root.energy(root.details.initial_energy)
                                + "\n최종  " + root.energy(root.details.final_energy)
                                + "\n차이 (최종 − 초기)  " + root.energy(root.details.energy_delta)
                            }
                            CopyResultLabel {
                                Layout.fillWidth: true; wrapMode: Text.Wrap; color: root.mutedInk
                                text: (root.details.warnings || []).join("\n")
                            }
                        }
                    }
                }
            }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: root.theme.rule }
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 12
            Layout.rightMargin: 8
            Layout.topMargin: 4
            Layout.bottomMargin: 4
            CopyResultLabel { text: "원자 " + root.atomCount + "개 · Å"; color: root.ink }
            CopyResultLabel {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: root.mutedInk
                text: root.proMode && root.hasEnsemble ? "대상 " + (browser.current.id ?? "") + " · 기준 " + (browser.reference.id ?? "")
                + "    비수소 RMSD " + browser.number(ensembleModel.rmsd,3) + " Å    E(대상 − 기준) "
                + browser.number(ensembleModel.difference,3) + " kcal/mol   ·   최종 좌표 기준"
                : "클릭: 원자 선택 · 드래그: 회전 · 우클릭/Shift+드래그: 이동 · 휠: 확대/축소 · 더블클릭: 맞춤"
            }
        }
        RowLayout {
            visible: root.proMode
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            Layout.bottomMargin: 4
            WorkbenchButton { objectName: "conformerExportSdf"; text: "3D SDF 저장"; onClicked: root.chooseExport("sdf") }
            WorkbenchButton { objectName: "conformerExportXyz"; text: "XYZ 저장"; onClicked: root.chooseExport("xyz") }
            Label {
                Layout.fillWidth: true; wrapMode: Text.Wrap; color: root.mutedInk
                text: root.savedPath || (root.comparing ? "청록색: 기준 비수소 원자 · 저장 파일은 정렬 전 원본 좌표입니다."
                    : "표시 중인 좌표를 저장합니다. XYZ에는 결합 연결과 차수가 없습니다.")
            }
        }
    }
}
