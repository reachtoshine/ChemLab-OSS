import QtQuick
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts
import "../../ui" as Lab

Rectangle {
    id: specimen
    property bool light: false
    property real textScale: 1
    implicitWidth: 640
    implicitHeight: 410
    width: implicitWidth
    height: implicitHeight
    color: specimenTheme.panel
    border.color: specimenTheme.studioColors.control_border
    Lab.ChemTheme { id: specimenTheme; studio:true; light:specimen.light; textScale:specimen.textScale }
    component Action: Lab.StudioAction { theme:specimenTheme }
    component Caption: Text { color:specimenTheme.ink; font.family:specimenTheme.uiFont; font.pixelSize:specimenTheme.body }
    ColumnLayout {
        anchors.fill:parent; anchors.margins:20; spacing:10
        Caption { text:"분자 속성 · SMILES"; font.weight:Font.DemiBold; font.pixelSize:Math.round(20*specimenTheme.textScale) }
        RowLayout {
            Action { text:"전체 맞춤"; mark:"fit" }
            Action { objectName:"specimenHover"; text:"화면 이동"; mark:"pan" }
            Action { objectName:"specimenPress"; text:"구조 정렬"; mark:"clean" }
            Action { objectName:"specimenSelected"; text:"삼중 결합"; mark:"triple"; selected:true }
        }
        RowLayout {
            Action { objectName:"specimenFocus"; text:"주기율표"; mark:"table"; framed:true }
            Action { objectName:"specimenDisabled"; text:"실행 취소"; mark:"undo"; enabled:false }
            Basic.BusyIndicator { objectName:"specimenBusy"; running:true; implicitWidth:24; implicitHeight:24; palette.dark:specimenTheme.accent }
            Caption { text:"계산 중…" }
        }
        Rectangle { Layout.fillWidth:true; implicitHeight:1; color:specimenTheme.rule }
        Caption { text:"탄소-14 · C-14    C₈H₁₀N₄O₂    ν̄ₑ" }
        Caption { text:"ΔG = −5.708 kJ/mol    1.25 Å    10⁻³ s⁻¹" }
        Caption { Layout.fillWidth:true; wrapMode:Text.WrapAnywhere; font.family:specimenTheme.dataFont; text:"CC(=O)Oc1ccccc1C(=O)O.Cn1c(=O)c2c(ncn2C)n(C)c1=O" }
        Caption { objectName:"specimenError"; text:"입력 오류 · SMILES의 괄호를 확인하세요."; color:specimenTheme.error }
        Item { Layout.fillHeight:true }
    }
}
