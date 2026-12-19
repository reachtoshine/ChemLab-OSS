import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "LabIcons.mjs" as Icons

AbstractButton {
    id: button
    required property QtObject theme
    property string glyph: ""
    property bool compact: false
    Layout.fillWidth: true
    implicitHeight: theme.dense ? 30 : 34
    hoverEnabled: true
    Accessible.name: text
    ToolTip.visible: hovered && compact
    ToolTip.text: text
    background: Rectangle {
        radius: button.theme.radius
        color: button.checked || button.down ? button.theme.panelRaised : button.hovered ? button.theme.panel : "transparent"
        border.color: button.visualFocus ? button.theme.accent : "transparent"
        border.width: 2
        Behavior on color { ColorAnimation { duration: button.theme.reducedMotion ? 0 : 90 } }
        Rectangle {
            visible: button.checked
            width: 2; height: parent.height-16; radius: 1
            anchors.left: parent.left; anchors.verticalCenter:parent.verticalCenter
            color: button.theme.accent
        }
    }
    contentItem: Row {
        spacing: 8
        leftPadding: button.compact ? 0 : 10
        Item {
            width: button.compact ? button.width : 23
            height: button.height
            Image {
                anchors.centerIn:parent
                width:19; height:19
                sourceSize: Qt.size(Math.ceil(width * Screen.devicePixelRatio), Math.ceil(height * Screen.devicePixelRatio))
                source:Icons.source(button.glyph, button.checked ? button.theme.accent : button.theme.ink)
            }
        }
        Label {
            visible: !button.compact; height: button.height
            verticalAlignment:Text.AlignVCenter
            font.pixelSize:button.theme.body; font.bold:button.checked
            color:button.checked ? button.theme.ink : button.theme.mutedInk; text:button.text
        }
    }
}
