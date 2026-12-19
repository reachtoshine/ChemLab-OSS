import QtQuick
import QtQuick.Layouts

EditorAction {
    id: railButton
    property string toolId
    property string activeTool: ""
    signal activated()
    selected: activeTool === toolId
    onlyIcon: mark.length > 0
    Layout.fillWidth: true
    Layout.preferredWidth: 34
    font.pixelSize: 13
    onClicked: activated()
}
