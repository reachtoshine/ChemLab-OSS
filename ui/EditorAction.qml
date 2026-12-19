import QtQuick
import QtQuick.Controls
import "LabIcons.mjs" as Icons

Button {
    id: button
    property string mark: ""
    property bool onlyIcon: false
    property bool primary: false
    property bool selected: false
    property string help: text
    readonly property color ink: !enabled ? palette.placeholderText
        : primary ? palette.highlightedText : selected ? palette.highlight : palette.windowText
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    display: onlyIcon ? AbstractButton.IconOnly : AbstractButton.TextBesideIcon
    icon.color: ink
    icon.width: 18
    icon.height: 18
    leftPadding: onlyIcon ? 6 : 9
    rightPadding: leftPadding
    topPadding: 5
    bottomPadding: 5
    spacing: 6
    implicitWidth: Math.max(30, contentItem.implicitWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(30, contentItem.implicitHeight + topPadding + bottomPadding)
    Accessible.name: text
    ToolTip.visible: hovered && help.length>0
    ToolTip.delay: 450
    ToolTip.text: help
    contentItem: Item {
        implicitWidth: row.implicitWidth
        implicitHeight: row.implicitHeight
        Row {
        id: row
        anchors.centerIn: parent
        spacing: button.mark && !button.onlyIcon ? button.spacing : 0
        Image {
            visible: button.mark.length>0
            anchors.verticalCenter: parent.verticalCenter
            width: button.icon.width; height: button.icon.height
            sourceSize: Qt.size(Math.ceil(width * Screen.devicePixelRatio), Math.ceil(height * Screen.devicePixelRatio))
            source: Icons.source(button.mark,button.ink)
        }
        Text {
            visible: !button.onlyIcon
            anchors.verticalCenter: parent.verticalCenter
            text: button.text; font:button.font; color:button.ink
        }
        }
    }
    background: Rectangle {
        radius: 4
        opacity: button.enabled ? 1 : 0.55
        color: button.primary && button.enabled ? button.palette.highlight
               : button.down || button.selected || button.hovered ? button.palette.button : "transparent"
        border.width: button.visualFocus || button.selected ? 2 : 1
        border.color: button.visualFocus || button.selected || button.primary && button.enabled
                      ? button.palette.highlight : button.onlyIcon ? "transparent" : button.palette.mid
    }
}
