pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: page
    objectName: "mechanismPage"
    required property QtObject theme
    signal workspaceEdited()

    property var currentRun: ({})
    property var referenceRun: ({})
    property var equilibriumResult: ({})
    property bool used: false
    property string pending: ""
    property string notice: ""
    readonly property string exampleId: picker.currentIndex === 1 ? "carbonate" : "ester"
    readonly property bool hasRun: currentRun.operation === "trajectory"
    readonly property bool hasReference: referenceRun.operation === "trajectory"
    readonly property color productColor: theme.plotBlue
    clip: true
    color: theme.panel

    function captureState() {
        if (!used) return {}
        return {example: exampleId, a0_m: a0.text, k1_s: k1.text, k2_s: k2.text,
                duration_s: duration.text, temperature_k: temperature.text, k_standard: constantK.text,
                current: currentRun, reference: referenceRun, equilibrium: equilibriumResult}
    }
    function restoreState(saved) {
        pending = ""
        notice = ""
        used = !!saved?.example
        picker.currentIndex = saved?.example === "carbonate" ? 1 : 0
        a0.text = saved?.a0_m ?? "1"
        k1.text = saved?.k1_s ?? "0.1"
        k2.text = saved?.k2_s ?? "0.04"
        duration.text = saved?.duration_s ?? "60"
        temperature.text = saved?.temperature_k ?? "298.15"
        constantK.text = saved?.k_standard ?? "10"
        currentRun = saved?.current || {}
        referenceRun = saved?.reference || {}
        equilibriumResult = saved?.equilibrium || {}
    }
    function edited(kind) {
        used = true
        notice = ""
        if (pending === kind) pending = ""
        if (kind === "trajectory") currentRun = {}
        if (kind === "equilibrium") equilibriumResult = {}
        workspaceEdited()
    }
    function numeric(field) {
        return field.text.trim() && Number.isFinite(Number(field.text)) ? Number(field.text) : null
    }
    function calculate(kind) {
        if (mechanismChemistry.busy) return
        notice = ""
        pending = kind
        const input = kind === "trajectory"
            ? {operation: kind, example: exampleId, a0_m: numeric(a0), k1_s: numeric(k1),
               k2_s: numeric(k2), duration_s: numeric(duration)}
            : {operation: kind, temperature_k: numeric(temperature), k_standard: numeric(constantK)}
        mechanismChemistry.mechanism(input)
    }
    function fmt(value) {
        return Number(value.toPrecision(5)).toString()
    }
    function conditions(run) {
        const s = run.inputs
        return run.title + " · A₀ " + fmt(s.a0_m) + " mol/L · k₁ " + fmt(s.k1_s)
                + " s⁻¹ · k₂ " + fmt(s.k2_s) + " s⁻¹ · " + fmt(s.duration_s) + " s"
    }
    Connections {
        target: mechanismChemistry
        function onResultChanged() {
            const r = mechanismChemistry.mechanismResult
            if (!page.pending || r.operation !== page.pending) return
            page.pending = ""
            if (r.operation === "trajectory") page.currentRun = r
            else page.equilibriumResult = r
            page.used = true
            page.workspaceEdited()
        }
        function onErrorChanged() {
            if (!page.pending || !mechanismChemistry.errorText) return
            page.notice = mechanismChemistry.errorText
            page.pending = ""
        }
    }
    component Note: Label {
        Layout.fillWidth: true
        color: page.theme.ink
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
    }
    component CopyNote: CopyResultLabel {
        Layout.fillWidth: true
        color: page.theme.ink
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
    }
    component Heading: Note { font.pixelSize: page.theme.body + 2; font.weight: Font.DemiBold }
    component Input: StudioField {
        font.family: page.theme.dataFont
        Layout.preferredWidth: 96
        maximumLength: 32
        Layout.fillWidth: true
        inputMethodHints: Qt.ImhFormattedNumbersOnly
        property string kind: "trajectory"
        onTextEdited: page.edited(kind)
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: page.theme.canvas
            ColumnLayout {
                anchors.fill: parent
                spacing: 0
                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: 8
                    spacing: 8
                    Heading { text: "농도 변화" }
                    WorkbenchButton {
                        objectName: "mechanismPin"
                        text: "비교 고정"
                        enabled: page.hasRun
                        onClicked: { page.referenceRun = page.currentRun; page.workspaceEdited() }
                    }
                    WorkbenchButton {
                        text: "기준 해제"
                        visible: page.hasReference
                        onClicked: { page.referenceRun = {}; page.workspaceEdited() }
                    }
                    StudioAction { theme: page.theme; mark: "fit"; onlyIcon: true; text: "그래프 맞춤"; onClicked: plot.reset() }
                }
                RowLayout {
                    Layout.leftMargin: 12
                    Layout.bottomMargin: 8
                    spacing: 12
                    Label { text: "A 반응물"; color: page.theme.accent }
                    Label { text: "I 중간체"; color: page.theme.warning }
                    Label { text: "P 생성물"; color: page.productColor }
                }
                ConcentrationPlot {
                    objectName: "mechanismPlot"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 160
                    id: plot
                    theme: page.theme
                    currentRun: page.currentRun
                    referenceRun: page.referenceRun
                    series: [{key:"a_m", color:page.theme.accent}, {key:"i_m", color:page.theme.warning},
                             {key:"p_m", color:page.productColor}]
                }
                Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: page.theme.rule }
                ScrollView {
                    id: details
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(page.height * 0.38, detailContent.implicitHeight + 24)
                    padding: 12
                    clip: true
                    contentWidth: availableWidth
                    background: Rectangle { color: page.theme.panel }
                    ColumnLayout {
                        id: detailContent
                        width: details.availableWidth
                        spacing: 8
                        Note {
                            visible: !page.hasRun
                            text: "A → I → P   |   일정한 온도와 부피에서 두 단계가 각각 1차로 진행한다고 가정합니다. "
                                + "I와 P의 시작 농도는 0이며, 두 속도 상수는 사용자가 정한 모형값입니다."
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            visible: page.hasRun
                            RowLayout {
                                Layout.fillWidth: true
                                Heading { text: "반응 단계" }
                                Item { Layout.fillWidth: true }
                                ComboBox {
                                    id: stepChooser
                                    objectName: "mechanismStep"
                                    Accessible.name: "반응 단계 선택"
                                    model: (page.currentRun.steps || []).map((step, i) => (i+1) + ". " + step.title)
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 260
                                }
                            }
                            CopyNote { text: "중간체 · " + (page.currentRun.intermediate || ""); color: page.theme.accent }
                            Repeater {
                                model: page.currentRun.steps || []
                                ColumnLayout {
                                    required property var modelData
                                    required property int index
                                    Layout.fillWidth: true
                                    visible: index === stepChooser.currentIndex
                                    spacing: page.theme.gap
                                    CopyNote { text: (parent.index + 1) + ". " + parent.modelData.title; font.bold: true }
                                    CopyNote { text: parent.modelData.equation; color: page.theme.ink }
                                    CopyNote { text: parent.modelData.change; color: page.theme.mutedInk }
                                }
                            }
                            CopyNote { text: page.currentRun.assumptions || "" }
                            CopyNote { text: page.currentRun.source || ""; color: page.theme.mutedInk }
                        }
                    }
                }
            }
        }
        Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: page.theme.rule }
        ScrollView {
            id: inspector
            Layout.preferredWidth: Math.min(page.width * 0.44, 306 * page.theme.textScale)
            Layout.fillHeight: true
            padding: 12
            contentWidth: availableWidth
            clip: true
            ColumnLayout {
                width: inspector.availableWidth
                spacing: 8
                Heading { text: "1차 연속 반응    A → I → P" }
                ComboBox {
                    id: picker
                    objectName: "mechanismExample"
                    Layout.fillWidth: true
                    Accessible.name: "교실 예제"
                    model: ["아세트산 에틸의 비누화", "수용액의 이산화 탄소와 탄산"]
                    onActivated: page.edited("trajectory")
                }
                GridLayout {
                    columns: 2
                    Layout.fillWidth: true
                    columnSpacing: 12
                    rowSpacing: 4
                    Label { text: "초기 A₀ (mol/L)"; color: page.theme.mutedInk }
                    Input { id: a0; objectName: "mechanismA0"; text: "1"; Accessible.name: "시작 농도 (mol/L)" }
                    Label { text: "k₁ (s⁻¹)"; color: page.theme.mutedInk }
                    Input { id: k1; objectName: "mechanismK1"; text: "0.1"; Accessible.name: "첫 번째 속도 상수 (s⁻¹)" }
                    Label { text: "k₂ (s⁻¹)"; color: page.theme.mutedInk }
                    Input { id: k2; objectName: "mechanismK2"; text: "0.04"; Accessible.name: "두 번째 속도 상수 (s⁻¹)" }
                    Label { text: "관찰 시간 (s)"; color: page.theme.mutedInk }
                    Input { id: duration; objectName: "mechanismDuration"; text: "60"; Accessible.name: "관찰 시간 (s)" }
                }
                RowLayout {
                    StudioAction {
                        theme: page.theme
                        primary: true
                        objectName: "mechanismRun"
                        text: "단계 · 농도 계산"
                        enabled: !mechanismChemistry.busy
                        onClicked: page.calculate("trajectory")
                    }
                    WorkbenchButton {
                        objectName: "mechanismCancel"
                        text: "계산 취소"
                        visible: mechanismChemistry.busy
                        onClicked: {
                            page.pending = ""
                            mechanismChemistry.cancel()
                            page.notice = "계산을 취소했습니다."
                        }
                    }
                }
                CopyNote { visible: !!page.notice; text: page.notice; color: page.theme.warning }
                ColumnLayout {
                    visible: page.hasRun || page.hasReference
                    Layout.fillWidth: true
                    spacing: 6
                    CopyNote {
                        visible: page.hasRun
                        text: page.hasRun ? "현재 · 굵은 선 · " + page.conditions(page.currentRun) : ""
                    }
                    CopyNote {
                        visible: page.hasReference
                        text: page.hasReference ? "비교 · 가는 선 · " + page.conditions(page.referenceRun) : ""
                    }
                    Note {
                        objectName: "mechanismEndpoint"
                        visible: page.hasRun
                        text: {
                            if (!page.hasRun) return ""
                            const last = page.currentRun.points[100]
                            return "마지막 농도 (mol/L) · A " + page.fmt(last.a_m)
                                    + " · I " + page.fmt(last.i_m) + " · P " + page.fmt(last.p_m)
                        }
                    }
                    Note {
                        text: "같은 간격의 101개 시점을 표시합니다. 짧게 나타나는 중간체는 관찰 시간을 줄여 확인하세요."
                        color: page.theme.mutedInk
                    }
                }
                Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: page.theme.rule }
                Heading { text: "표준 반응 깁스 에너지" }
                GridLayout {
                    columns: 2
                    Layout.fillWidth: true
                    columnSpacing: 12
                    rowSpacing: 4
                    Label { text: "절대온도 (K)"; color: page.theme.mutedInk }
                    Input { id: temperature; kind: "equilibrium"; objectName: "mechanismTemperature"; text: "298.15"; Accessible.name: "절대온도 (K)" }
                    Label { text: "평형 상수 K°"; color: page.theme.mutedInk }
                    Input { id: constantK; kind: "equilibrium"; objectName: "mechanismConstant"; text: "10"; Accessible.name: "표준 평형 상수" }
                }
                WorkbenchButton {
                    objectName: "mechanismEquilibriumRun"
                    text: "ΔᵣG° 계산"
                    enabled: !mechanismChemistry.busy
                    onClicked: page.calculate("equilibrium")
                }
                CopyNote {
                    objectName: "mechanismEquilibriumValue"
                    visible: page.equilibriumResult.operation === "equilibrium"
                    text: visible ? "ΔᵣG° = " + page.fmt(page.equilibriumResult.delta_g_kj_mol)
                          + " kJ/mol · " + page.equilibriumResult.source : ""
                }
                Note { color: page.theme.mutedInk; text: "ΔᵣG° = −RT ln K°   |   해당 온도에서의 무차원 표준 평형 상수를 입력합니다. 정방향 속도 상수와 독립적인 계산입니다." }
            }
        }
    }
}
