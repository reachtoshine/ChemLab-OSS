import QtQuick
import QtQuick.Controls

TabButton {
    id: tab
    hoverEnabled: true
    leftPadding: 8
    rightPadding: 8
    topPadding: 6
    bottomPadding: 6
    Accessible.name: text
    ToolTip.visible: caption.truncated && (hovered || visualFocus)
    ToolTip.text: text
    contentItem: Text {
        id: caption
        text: tab.text
        font: tab.font
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        color: tab.checked ? tab.palette.windowText : tab.palette.placeholderText
        elide: Text.ElideRight
    }
    background: Rectangle {
        implicitHeight: 32
        color: tab.down ? tab.palette.mid : tab.hovered ? tab.palette.button : tab.palette.base
        border.width: tab.visualFocus ? 2 : 0
        border.color: tab.palette.highlight
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            visible: !tab.visualFocus && tab.checked
            height: 2
            color: tab.palette.highlight
        }
    }
}
