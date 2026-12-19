import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: bench
    required property ChemTheme theme
    property bool dockShown: true
    property alias tools: toolbar.data
    property alias viewport: stage.data
    property alias inspector: details.data
    readonly property Flickable dockScroll: scroll.contentItem as Flickable
    property string notice: ""
    property bool warning: false

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Column {
            id: toolbar
            Layout.fillWidth: true
            Layout.margins: 4
            Layout.leftMargin: 8
            spacing: 4
        }
        Label {
            visible: text.length > 0
            text: bench.notice
            color: bench.warning ? bench.theme.error : bench.theme.mutedInk
            Layout.fillWidth: true
            Layout.leftMargin: 12
            Layout.bottomMargin: 4
            wrapMode: Text.Wrap
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: bench.theme.rule }
        SplitView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            handle: Rectangle {
                id: divider
                implicitWidth: 1
                color: SplitHandle.hovered || SplitHandle.pressed ? bench.theme.accent : bench.theme.rule
                containmentMask: Item { x: -3; width: 7; height: divider.height }
            }
            Rectangle {
                SplitView.fillWidth: true
                color: bench.theme.canvas
                clip: true
                ColumnLayout {
                    id: stage
                    anchors.fill: parent
                    spacing: 0
                }
            }
            Rectangle {
                visible: bench.dockShown
                color: bench.theme.panel
                SplitView.minimumWidth: Math.round(268 * bench.theme.textScale)
                SplitView.preferredWidth: Math.round(312 * bench.theme.textScale)
                SplitView.maximumWidth: Math.max(SplitView.minimumWidth, bench.width * 0.48)
                ScrollView {
                    id: scroll
                    anchors.fill: parent
                    clip: true
                    contentWidth: availableWidth
                    contentHeight: details.implicitHeight + 24
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    ColumnLayout {
                        id: details
                        x: 12
                        y: 12
                        width: Math.max(1, scroll.availableWidth - 28)
                        spacing: 8
                    }
                }
            }
        }
    }
}
