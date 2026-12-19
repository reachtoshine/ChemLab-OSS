import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page
    required property QtObject theme
    required property bool canRecord
    property alias inputText: smilesInput.text
    property bool awaitingAnalysis: false
    property string submittedInput: ""
    property string analyzedInput: ""
    property string failedInput: ""
    property string inputError: ""
    property string queuedPreview: ""
    readonly property bool current: !!chemistry.formula && !!analyzedInput && analyzedInput === inputText.trim()
    readonly property bool hasError: !!inputError && failedInput === inputText
    readonly property var result: previewChemistry.explorationResult
    readonly property string depiction: current && !previewChemistry.busy && !previewChemistry.errorText
        && result.inputs?.smiles === chemistry.canonicalSmiles ? result.rows?.[0]?.image || "" : ""
    signal analysisStarted()
    signal analyzed()

    function submit() {
        if (!analyzeButton.enabled) return
        submittedInput = inputText
        failedInput = ""
        inputError = ""
        awaitingAnalysis = true
        analysisStarted()
        chemistry.analyze(submittedInput)
    }

    function preview() {
        if (previewChemistry.busy) {
            queuedPreview = chemistry.canonicalSmiles
            return
        }
        previewChemistry.explore({operation: "assess", smiles: chemistry.canonicalSmiles, geometry: false})
    }
    Connections {
        target: previewChemistry
        function onStateChanged() {
            if (!previewChemistry.busy && page.queuedPreview) {
                const pending = page.queuedPreview
                page.queuedPreview = ""
                Qt.callLater(function() {
                    if (page.current && pending === chemistry.canonicalSmiles) page.preview()
                })
            }
        }
    }
    Connections {
        target: chemistry
        function onResultChanged() {
            const analysis = chemistry.projectResult()
            page.analyzedInput = analysis.molblock ? "" : (analysis.input_smiles || "").trim()
            if (page.awaitingAnalysis && !chemistry.busy && chemistry.formula) {
                page.awaitingAnalysis = false
                page.analyzed()
                if (page.current) page.preview()
            }
        }
        function onErrorChanged() {
            if (page.awaitingAnalysis && chemistry.errorText) {
                page.awaitingAnalysis = false
                page.failedInput = page.submittedInput
                page.inputError = chemistry.errorText
            } else if (!page.awaitingAnalysis) {
                page.inputError = ""
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            color: page.theme.panel
            implicitHeight: actions.implicitHeight + 10
            Layout.fillWidth: true
            RowLayout {
                id: actions
                anchors.fill: parent
                anchors.margins: 5
                anchors.leftMargin: 12
                spacing: 8
                Label { text: "SMILES"; font.weight: Font.DemiBold }
                StudioField {
                    id: smilesInput
                    objectName: "smilesInputField"
                    Layout.fillWidth: true
                    text: "CCO"
                    placeholderText: "CCO"
                    font.family: page.theme.dataFont
                    font.pixelSize: page.theme.body + 2
                    Accessible.name: "SMILES 입력"
                    onAccepted: page.submit()
                }
                StudioAction {
                    id: analyzeButton
                    objectName: "smilesAnalyzeButton"
                    theme: page.theme
                    text: page.awaitingAnalysis ? "분석 중…" : "분자 분석"
                    primary: true
                    enabled: page.canRecord && !chemistry.busy && !!page.inputText.trim()
                    onClicked: page.submit()
                }
            }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: page.theme.rule }
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: page.theme.canvas
                Image {
                    id: structure
                    objectName: "smilesPreview"
                    anchors.centerIn: parent
                    width: Math.min(implicitWidth, parent.width - 24)
                    height: Math.min(implicitHeight, parent.height - 24)
                    fillMode: Image.PreserveAspectFit
                    source: page.depiction ? "data:image/png;base64," + page.depiction : ""
                    visible: status === Image.Ready
                    Accessible.name: "RDKit 2D 구조 · " + chemistry.canonicalSmiles
                }
                ColumnLayout {
                    visible: !structure.visible
                    anchors.centerIn: parent
                    width: Math.min(460, parent.width - 32)
                    Label {
                        Layout.fillWidth: true
                        objectName: "smilesFeedback"
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WrapAnywhere
                        color: page.hasError ? page.theme.error : page.theme.mutedInk
                        text: page.hasError ? page.inputError
                            : page.awaitingAnalysis || previewChemistry.busy ? "구조 계산 중…"
                            : !page.current ? "SMILES를 입력하고 Enter를 눌러 분석하세요."
                            : previewChemistry.errorText || "저장된 분석 결과"
                    }
                    WorkbenchButton {
                        visible: page.current && !previewChemistry.busy
                        Layout.alignment: Qt.AlignHCenter
                        text: "구조 미리보기"
                        onClicked: page.preview()
                    }
                }
            }
            Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: page.theme.rule }
            ScrollView {
                id: results
                Layout.preferredWidth: Math.min(page.width * 0.4, Math.max(300, page.theme.body * 22))
                Layout.fillHeight: true
                padding: 12
                clip: true
                contentWidth: availableWidth
                background: Rectangle { color: page.theme.panel }
                ColumnLayout {
                    width: results.availableWidth
                    spacing: 12
                    AnalysisResultPanel {
                        theme: page.theme
                        Layout.fillWidth: true
                        showResult: page.current
                        studio: true
                        resultHint: "RDKit · 계산값"
                    }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: page.theme.mutedInk
                        font.pixelSize: page.theme.small
                        text: "입력한 구조를 이 컴퓨터에서 계산합니다. 계산값은 실험 측정값과 다를 수 있습니다."
                    }
                }
            }
        }
    }
}
