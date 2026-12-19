import QtQuick
import QtQuick.Controls.Basic as Basic
import "StudioPalette.mjs" as Studio

Basic.TextField {
    id: field
    readonly property var tones: palette.window.hslLightness > 0.5 ? Studio.light : Studio.dark
    selectByMouse: true
    hoverEnabled: true
    leftPadding: 8
    rightPadding: 8
    topPadding: 4
    bottomPadding: 4
    color: enabled ? palette.text : tones.disabled_text
    placeholderTextColor: palette.placeholderText
    background: Rectangle {
        implicitHeight: 30
        implicitWidth: 96
        radius: 3
        color: field.tones.canvas
        border.width: field.activeFocus ? 2 : 1
        border.color: field.activeFocus ? field.tones.focus
            : field.hovered ? field.tones.secondary : field.tones.control_border
    }
}
