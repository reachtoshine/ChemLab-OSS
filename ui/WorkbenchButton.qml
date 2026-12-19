import QtQuick
import QtQuick.Controls
import "StudioPalette.mjs" as Studio

Button {
    id: control
    readonly property var tones: palette.window.hslLightness > 0.5 ? Studio.light : Studio.dark
    hoverEnabled: true
    leftPadding: 10
    rightPadding: 10
    topPadding: 5
    bottomPadding: 5
    Accessible.name: text
    ToolTip.visible: label.truncated && (hovered || visualFocus)
    ToolTip.text: text
    contentItem: Text {
        id: label
        text: control.text
        font: control.font
        color: !control.enabled ? control.tones.disabled_text
            : control.highlighted ? control.tones.on_accent : control.tones.text
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    background: Rectangle {
        implicitWidth: 48
        implicitHeight: 30
        radius: 3
        color: !control.enabled ? control.tones.panel
            : control.highlighted ? (control.down ? Qt.darker(control.tones.accent, 1.1)
                : control.hovered ? Qt.lighter(control.tones.accent, 1.04) : control.tones.accent)
            : control.down ? control.tones.pressed
            : control.checked ? control.tones.selected
            : control.hovered ? control.tones.hover : control.tones.shell
        border.width: control.visualFocus ? 2 : 0
        border.color: control.highlighted ? control.tones.on_accent : control.tones.focus
        Rectangle {
            anchors.bottom: parent.bottom
            anchors.horizontalCenter: parent.horizontalCenter
            visible: control.checked && !control.visualFocus && !control.highlighted
            width: parent.width - 12
            height: 2
            color: control.tones.accent
        }
    }
}
