import QtQuick
import QtQuick.Controls.Basic as Basic
import "LabIcons.mjs" as Icons

Basic.AbstractButton {
    id: control
    required property QtObject theme
    property string mark: ""
    property string symbol: ""
    property string help: text
    property bool onlyIcon: false
    property bool primary: false
    property bool selected: checked
    property bool framed: false
    readonly property color ink: !enabled ? theme.studioColors.disabled_text
        : primary ? theme.accentInk : selected ? theme.accent : theme.ink
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    implicitHeight: Math.max(30, label.implicitHeight + 8)
    implicitWidth: Math.max(30, body.implicitWidth + (onlyIcon ? 8 : 16))
    font.family: theme.uiFont
    font.pixelSize: theme.body
    Accessible.name: text
    Accessible.description: help
    Basic.ToolTip.visible: (hovered || visualFocus) && help.length > 0
    Basic.ToolTip.text: help
    Basic.ToolTip.delay: 500
    background: Rectangle {
        radius: 3
        color: control.down ? (control.primary ? Qt.darker(control.theme.accent, 1.12) : control.theme.studioColors.pressed)
             : control.primary && control.enabled ? control.theme.accent
             : control.selected ? control.theme.studioColors.selected
             : control.hovered && control.enabled ? control.theme.hoverSurface : "transparent"
        border.width: control.visualFocus ? 2 : 1
        border.color: control.visualFocus ? control.theme.studioColors.focus
            : control.framed ? control.theme.studioColors.control_border : "transparent"
    }
    contentItem: Item {
        Row {
            id: body
            anchors.centerIn: parent
            spacing: control.mark && !control.onlyIcon ? 6 : 0
            Image {
                visible: !!control.mark
                anchors.verticalCenter: parent.verticalCenter
                width: 18
                height: 18
                sourceSize: Qt.size(Math.ceil(18 * Screen.devicePixelRatio), Math.ceil(18 * Screen.devicePixelRatio))
                source: Icons.source(control.mark, control.ink)
            }
            Text {
                id: label
                anchors.verticalCenter: parent.verticalCenter
                visible: !!control.symbol || !control.onlyIcon
                text: control.symbol || control.text
                font: control.font
                color: control.selected && control.enabled && control.theme.light ? control.theme.ink : control.ink
            }
        }
    }
}
