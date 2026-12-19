import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Shared analysis result presentation. Rows are static items whose values
// are property bindings: driving a Repeater's model with per-result
// bindings would regenerate delegates on every analysis and race layout
// engines with deferred deletes.
Item {
    id: panel
    required property QtObject theme

    property bool studio: false
    property string sectionTitle: "분석 결과"
    property string emptyHint: "분자를 분석하면 결과가 표시됩니다."
    property string resultHint: "RDKit 계산 결과"
    property string formulaLabel: "분자식"
    property string weightLabel: "평균 분자량"
    property string smilesLabel: "표준 SMILES"
    property string weightUnit: "g/mol"
    property bool showResult: true
    Dialog {
        id: descriptorDialog
        objectName: "descriptorDialog"
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(540, parent ? parent.width-32 : 540)
        height: Math.min(530, parent ? parent.height-32 : 530)
        modal: true
        title: "분자 특성 · RDKit 계산값"
        standardButtons: Dialog.Close
        contentItem: ScrollView {
            contentWidth: availableWidth
            ColumnLayout {
                width: parent.width
                Repeater {
                    model: ["formula","molecular_weight","exact_mass","logp","tpsa","hbd","hba","rotatable_bonds","ring_count","fraction_csp3"]
                    delegate: ColumnLayout {
                        required property string modelData
                        readonly property var entry: chemistry.descriptors[modelData] || ({})
                        Layout.fillWidth: true
                        Label { text: modelData; font.bold: true }
                        CopyResultLabel { objectName: "descriptorValue_" + modelData; Layout.fillWidth: true; wrapMode: Text.WordWrap
                            text: entry.error || (entry.value === undefined ? "—" : entry.value + " " + (entry.unit || "")) }
                        CopyResultLabel { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: entry.method || ""; font.pixelSize: Math.round(11 * panel.theme.textScale) }
                    }
                }
            }
        }
    }
    onShowResultChanged: if (!showResult) descriptorDialog.close()

    implicitHeight: rows.implicitHeight
    component Entry: ColumnLayout {
        required property string caption
        required property string value
        Layout.fillWidth: true
        spacing: 2
        Label { text: parent.caption; color: panel.theme.mutedInk; font.pixelSize: panel.theme.small }
        CopyResultLabel {
            text: parent.value; color: panel.theme.ink; Layout.fillWidth:true
            wrapMode:Text.WrapAnywhere; font.family:panel.studio && parent.caption===panel.formulaLabel ? panel.theme.uiFont : panel.theme.dataFont
            font.pixelSize:panel.studio && parent.caption===panel.formulaLabel ? Math.round(22*panel.theme.textScale) : panel.theme.body
            copyValue:panel.studio && parent.caption===panel.formulaLabel ? chemistry.formula : text
        }
    }
    ColumnLayout {
        id:rows
        width: parent.width; spacing: 8
        RowLayout {
            Layout.fillWidth:true
            Label { text:panel.sectionTitle; Layout.fillWidth:true; color:panel.theme.ink; font.bold:true }
            Button { objectName:panel.objectName ? panel.objectName + "Descriptors" : "smilesDescriptors"
                text:"상세 특성"; visible:panel.theme.available("descriptors")
                enabled: panel.showResult && chemistry.descriptors.formula !== undefined
                onClicked:descriptorDialog.open() }
        }
        Label {
            text: panel.showResult && chemistry.formula.length ? panel.resultHint : panel.emptyHint
            Layout.fillWidth:true; wrapMode:Text.WordWrap
            color:panel.theme.mutedInk; font.pixelSize:panel.theme.small
        }
        Entry { visible:panel.showResult && !!chemistry.formula; caption:panel.formulaLabel; value:panel.studio ? panel.theme.formula(chemistry.formula) : chemistry.formula }
        Entry { visible:panel.showResult && !!chemistry.formula; caption:panel.weightLabel
            value:chemistry.molecularWeight.toFixed(3) + " " + panel.weightUnit }
        Entry { visible:panel.showResult && !!chemistry.canonicalSmiles; caption:panel.smilesLabel; value:chemistry.canonicalSmiles }
    }
}
