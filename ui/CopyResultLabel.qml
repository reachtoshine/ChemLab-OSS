import QtQuick
import QtQuick.Controls
import "LabIcons.mjs" as Icons

Label {
    id: result
    property string copyValue: text
    readonly property bool hasValue: copyValue.trim().length > 0 && copyValue !== "—"
    rightPadding: hasValue ? copyButton.width + 4 : 0
    topPadding: hasValue ? Math.max(0, (copyButton.height - contentHeight) / 2) : 0
    bottomPadding: topPadding

    ToolButton {
        id: copyButton
        objectName: "copyResultButton"
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        width: 28
        height: 24
        visible: result.hasValue
        text: "복사"
        display: AbstractButton.IconOnly
        icon.source: Icons.source("copy", palette.windowText)
        icon.width: 14
        icon.height: 14
        opacity: hovered || visualFocus ? 1 : 0.72
        Accessible.name: "결과 복사 " + result.copyValue
        ToolTip.visible: hovered || visualFocus
        ToolTip.text: "복사"
        onClicked: {
            clipboardText.text = result.copyValue
            clipboardText.selectAll()
            clipboardText.copy()
        }
    }
    TextEdit { id: clipboardText; visible: false; textFormat: TextEdit.PlainText }
}

