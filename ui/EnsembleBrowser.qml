import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

ColumnLayout {
    id: browser
    property QtObject theme
    spacing: 6
    property bool overlay: false
    property alias selectedTab: samplingTabs.currentIndex
    readonly property var rows: ensembleModel.rows
    readonly property var current: rows[ensembleModel.active] || ({})
    readonly property real energyRange: Math.max(0.000001, ...rows.map(r => r.relative_energy || 0))
    readonly property var reference: rows[ensembleModel.reference] || ({})
    property string format: "csv"
    property string saved: ""
    function number(value, digits) {
        return typeof value === "number" ? value.toFixed(digits) : "—"
    }
    function status(s) {
        return ({converged:"수렴", iteration_limit:"반복 한도", failed:"최적화 실패",
                 unsupported:"매개변수 없음", not_requested:"최적화 안 함"})[s] || s || ""
    }
    function choose(format) { browser.format = format; fileDialog.open() }
    FileDialog {
        id: fileDialog
        readonly property bool samplingExport: browser.format.startsWith("sampling-")
        title: samplingExport ? "표본 분석 저장" : browser.format === "csv" ? "앙상블 비교표 저장" : "전체 구조 SDF 저장"
        fileMode: FileDialog.SaveFile
        defaultSuffix: samplingExport ? browser.format.slice(9) : browser.format
        nameFilters: defaultSuffix === "csv" ? ["CSV (*.csv)"] : defaultSuffix === "json" ? ["JSON (*.json)"] : ["SDfile (*.sdf)"]
        onAccepted: {
            // SaveFile asks for overwrite confirmation before accepting an existing file.
            if (samplingExport)
                browser.saved = chemistry.saveSampling(selectedFile, true) ? selectedFile.toString() : chemistry.errorText
            else if (ensembleModel.save(selectedFile,browser.format,true))
                browser.saved = selectedFile.toString()
        }
    }
    Connections {
        target: ensembleModel
        function onEnsembleChanged() { browser.saved = ""; browser.overlay = false; samplingTabs.currentIndex = 0 }
    }
    readonly property var sampling: chemistry.ensemble.sampling || ({})
    readonly property bool hasSampling: !!sampling.settings
    readonly property bool statisticsVisible: hasSampling && samplingTabs.currentIndex === 0
    TabBar {
        id: samplingTabs
        visible: browser.hasSampling
        Layout.fillWidth: true
        WorkspaceTab { text: "표본 분석" }
        WorkspaceTab { text: "구조 비교" }
    }
    ColumnLayout {
        visible: !browser.statisticsVisible
        Layout.fillWidth: true
        Label { text: "기준 구조"; color: browser.theme ? browser.theme.ink : "#e7eee9"; font.bold: true }
        ComboBox {
            objectName: "ensembleReference"
            Layout.fillWidth: true
            model: browser.rows.map(function(r) { return "ID " + r.id })
            currentIndex: ensembleModel.reference
            onActivated: (index) => ensembleModel.reference = index
        }
        CopyResultLabel {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: browser.theme ? browser.theme.ink : "#e7eee9"
            text: "대상 ID " + (browser.current.id ?? "—") + "   기준 ID " + (browser.reference.id ?? "—")
                  + "\n비수소 RMSD   " + browser.number(ensembleModel.rmsd,3) + " Å"
                  + "\nE(대상 − 기준)   " + browser.number(ensembleModel.difference,3) + " kcal/mol"
        }
        CheckBox {
            objectName: "ensembleOverlay"
            text: "기준 원자 겹쳐보기"
            enabled: typeof ensembleModel.rmsd === "number" && !geometryModel.initialGeometry
            checked: browser.overlay
            onToggled: browser.overlay=checked
        }
        Label { text: "대상 선택 · 상대 에너지 (kcal/mol)"; color: browser.theme ? browser.theme.ink : "#e7eee9"; font.bold: true }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(158, browser.rows.length * 44)
            clip: true
            model: browser.rows
            currentIndex: ensembleModel.active
            ScrollBar.vertical: ScrollBar {}
            delegate: ItemDelegate {
                required property var modelData
                required property int index
                objectName: "ensembleMember" + index
                width: list.width; height: 44
                highlighted: index === ensembleModel.active
                text: "ID " + modelData.id + "    " + (typeof modelData.rank === "number" ? "#" + modelData.rank : "—")
                    + "    " + browser.number(modelData.relative_energy,3) + "    " + browser.status(modelData.optimization)
                onClicked: ensembleModel.active = index
                contentItem: CopyResultLabel {
                    text: parent.text
                    copyValue: text + " (상대 에너지 kcal/mol)"
                    verticalAlignment: Text.AlignVCenter
                }
                Rectangle {
                    anchors.bottom: parent.bottom; anchors.left: parent.left
                    width: parent.width * (modelData.relative_energy || 0) / browser.energyRange
                    height: 2; color: browser.theme.accent
                }
            }
        }
        CopyResultLabel {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: browser.theme ? browser.theme.ink : "#e7eee9"
            text: (browser.current.force_field || "") + " · " + browser.status(browser.current.optimization)
                + "\nE   " + browser.number(browser.current.energy,4) + " kcal/mol"
        }
        RowLayout {
            WorkbenchButton { objectName: "ensembleSaveCsv"; text: "CSV 저장"; onClicked: browser.choose("csv") }
            WorkbenchButton { objectName: "ensembleSaveSdf"; text: "전체 SDF"; onClicked: browser.choose("sdf") }
        }
        CopyResultLabel { Layout.fillWidth: true; wrapMode: Text.WrapAnywhere; visible: text.length>0; text: ensembleModel.errorString || browser.saved; color: browser.theme ? browser.theme.warning : "#e9a960" }
        Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: ensembleModel.summary; color: browser.theme ? browser.theme.mutedInk : "#9ba9a1" }
        Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: ensembleModel.definition; color: browser.theme ? browser.theme.mutedInk : "#9ba9a1" }
    }
    Loader {
        active: browser.hasSampling
        visible: browser.statisticsVisible
        Layout.fillWidth: true
        sourceComponent: analysisPanel
    }
    Component {
        id: analysisPanel
        ColumnLayout {
            id: analysis
            readonly property var result: browser.sampling
            readonly property var counts: result.counts || ({})
            readonly property var history: result.history || []
            readonly property var clusters: result.clusters || []
            readonly property var cluster: clusters[clusterPicker.currentIndex] || ({})
            readonly property var groups: result.energy_groups || []
            readonly property var group: groups[fieldPicker.currentIndex] || ({})
            readonly property var bins: group.histogram || []
            readonly property var settings: result.settings || ({})
            function memberIndex(id) { return browser.rows.findIndex(row => row.id === id) }
            function viewPair(active, reference) {
                const a = memberIndex(active), b = memberIndex(reference)
                if (a < 0 || b < 0) return
                ensembleModel.reference = b
                ensembleModel.active = a
                browser.overlay = typeof ensembleModel.rmsd === "number"
                samplingTabs.currentIndex = 1
            }
            component Note: Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: browser.theme ? browser.theme.mutedInk : "#c0cfc5"
            }
    component CopyNote: CopyResultLabel {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: browser.theme ? browser.theme.mutedInk : "#c0cfc5"
            }
            CopyNote {
                objectName: "samplingCounts"
                text: "시도 " + (analysis.counts.attempted ?? 0) + " / " + (analysis.counts.requested ?? 0)
                    + "  ·  유지 " + (analysis.counts.retained ?? 0) + "  ·  군집 " + analysis.clusters.length
                    + "\n중복 제외 " + (analysis.counts.pruned ?? 0) + "  ·  실패 " + (analysis.counts.failed ?? 0)
                    + "  ·  미시도 " + (analysis.counts.unattempted ?? 0)
                    + "\n임베딩 " + (analysis.counts.embedded ?? 0) + "  ·  최적화 완료 시도 " + (analysis.counts.optimized ?? 0)
                    + "\n최적화 수렴 " + (analysis.counts.converged ?? 0) + "  ·  반복 한도 " + (analysis.counts.iteration_limit ?? 0)
                    + "  ·  최적화 실패 " + (analysis.counts.optimization_failed ?? 0) + "  ·  미지원 " + (analysis.counts.unsupported ?? 0)
            }
            CopyNote {
                readonly property var warnings: (chemistry.ensemble.warnings || []).concat((chemistry.ensemble.comparison || {}).warnings || [])
                text: "실행·정렬 경고 " + (analysis.counts.warning_count ?? 0) + "  ·  후보 경고 " + (analysis.counts.candidate_warning_count ?? 0)
                    + (warnings.length ? "\n" + warnings.join("\n") : "")
            }
            Note { text: "배치별 누적 발견"; font.bold: true }
            RowLayout {
                Rectangle { width: 12; height: 3; color: browser.theme.accent }
                Label { text: "유지 구조" }
                Row {
                    spacing: 3
                    Rectangle { objectName: "samplingClusterLegend"; width: 6; height: 3; color: browser.theme.warning }
                    Rectangle { width: 6; height: 3; color: browser.theme.warning }
                }
                Label { text: "군집" }
            }
            Canvas {
                readonly property color chartInk: browser.theme.mutedInk
                onChartInkChanged: requestPaint()
                id: discovery
                objectName: "samplingDiscoveryPlot"
                Layout.fillWidth: true
                Layout.preferredHeight: 96
                readonly property var history: analysis.history
                onHistoryChanged: requestPaint()
                onPaint: {
                    const ctx = getContext("2d")
                    ctx.clearRect(0, 0, width, height)
                    if (!history.length) return
                    ctx.setLineDash([])
                    const x0 = 24, x1 = width-10, y0 = height-17, y1 = 10
                    const last = history[history.length-1]
                    const ymax = Math.max(1, last.cumulative_retained), xmax = Math.max(1, last.cumulative_attempted)
                    ctx.strokeStyle = browser.theme.rule; ctx.lineWidth = 1; ctx.beginPath()
                    ctx.moveTo(x0,y1); ctx.lineTo(x0,y0); ctx.lineTo(x1,y0); ctx.stroke()
                    ctx.fillStyle = browser.theme.mutedInk; ctx.font = "11px sans-serif"
                    ctx.fillText(String(ymax),0,y1+4); ctx.fillText("0",9,y0+4)
                    ctx.fillText("0",x0,y0+14); ctx.fillText(String(xmax),x1-11,y0+14)
                    for (const pair of [["cumulative_retained",browser.theme.accent], ["cumulative_clusters",browser.theme.warning]]) {
                        ctx.setLineDash(pair[0] === "cumulative_clusters" ? [6,4] : [])
                        ctx.strokeStyle = pair[1]; ctx.lineWidth = 2; ctx.beginPath(); ctx.moveTo(x0,y0)
                        for (const row of history) {
                            if (typeof row[pair[0]] === "number")
                                ctx.lineTo(x0+(x1-x0)*row.cumulative_attempted/xmax, y0-(y0-y1)*row[pair[0]]/ymax)
                        }
                        ctx.stroke()
                    }
                }
            }
            Note { text: "가로축 시도 후보 수 · 세로축 누적 개수" }
            Note { text: "누적 최저 에너지 (kcal/mol)"; font.bold: true }
            ComboBox {
                id: historyField; Layout.fillWidth: true
                model: analysis.history.length ? Object.keys(analysis.history[analysis.history.length-1].best_by_force_field || ({})) : []
                visible: count > 0
            }
            Canvas {
                readonly property color chartInk: browser.theme.mutedInk
                onChartInkChanged: requestPaint()
                objectName: "samplingEnergyPlot"
                Layout.fillWidth: true
                Layout.preferredHeight: 96
                visible: historyField.count > 0
                readonly property string field: historyField.currentText
                readonly property var history: analysis.history
                onFieldChanged: requestPaint()
                onHistoryChanged: requestPaint()
                onPaint: {
                    const ctx = getContext("2d")
                    ctx.fillStyle = browser.theme.canvas; ctx.fillRect(0,0,width,height)
                    const samples = history.filter(row => typeof (row.best_by_force_field || {})[field] === "number")
                    if (!samples.length) return
                    const values = samples.map(row => row.best_by_force_field[field])
                    const low = Math.min(...values), high = Math.max(...values)
                    const left = 60, right = width-14, top = 12, bottom = height-18
                    const total = history[history.length-1].cumulative_attempted
                    ctx.strokeStyle = browser.theme.rule; ctx.lineWidth = 1; ctx.beginPath()
                    ctx.moveTo(left,top); ctx.lineTo(left,bottom); ctx.lineTo(right,bottom); ctx.stroke()
                    ctx.fillStyle = browser.theme.mutedInk; ctx.font = "11px sans-serif"
                    if (low < high) {
                        ctx.fillText(high.toFixed(2),0,top+3); ctx.fillText(low.toFixed(2),0,bottom)
                    } else ctx.fillText(low.toFixed(2),0,(top+bottom)/2+3)
                    ctx.fillText("0",left,bottom+14); ctx.fillText(String(total),right-10,bottom+14)
                    ctx.strokeStyle = browser.theme.plotBlue; ctx.fillStyle = browser.theme.plotBlue; ctx.lineWidth = 2
                    let previous
                    for (const row of samples) {
                        const x = left+(right-left)*row.cumulative_attempted/total
                        const y = low === high ? (top+bottom)/2 : bottom-(bottom-top)*(row.best_by_force_field[field]-low)/(high-low)
                        if (previous) {
                            ctx.beginPath(); ctx.moveTo(previous.x, previous.y); ctx.lineTo(x,y); ctx.stroke()
                        }
                        ctx.beginPath(); ctx.arc(x,y,2.5,0,Math.PI*2); ctx.fill()
                        previous = {x:x, y:y}
                    }
                }
            }
            Note { text: historyField.count ? "가로축 시도 후보 수 · 세로축 최저 에너지" : "비교 가능한 에너지 없음" }
            ComboBox {
                id: batchPicker; Layout.fillWidth: true
                model: analysis.history.map(row => "배치 " + (row.seed_index+1) + " · 시드 " + row.seed)
            }
            CopyNote {
                readonly property var batch: analysis.history[batchPicker.currentIndex] || ({})
                text: "시도 " + (batch.attempted ?? 0) + "  ·  유지 " + (batch.retained ?? 0)
                    + "  ·  군집 누계 " + (batch.cumulative_clusters ?? "—")
                    + "\n누적 최저 에너지 " + browser.number((batch.best_by_force_field || {})[historyField.currentText],3) + " kcal/mol"
            }
            Note { text: "군집 탐색"; font.bold: true }
            CopyNote {
                text: "군집 미배정 ID " + (analysis.result.unclustered_member_ids || []).join(", ")
                visible: (analysis.result.unclustered_member_ids || []).length > 0
            }
            ComboBox {
                id: clusterPicker; objectName: "samplingCluster"
                Layout.fillWidth: true
                model: analysis.clusters.map(c => "군집 " + c.id + "  ·  " + c.count + "개  ·  대표 ID " + c.representative_id)
            }
            Repeater {
                model: analysis.cluster.energy_groups || []
                CopyNote {
                    required property var modelData
                    text: modelData.force_field + " · " + modelData.count + "개 · E (kcal/mol)"
                        + "\n최소 " + browser.number(modelData.absolute.min,3) + "  ·  최대 " + browser.number(modelData.absolute.max,3)
                        + "  ·  범위 " + browser.number(modelData.absolute.range,3) + "\n평균 " + browser.number(modelData.absolute.mean,3)
                        + "  ·  중앙값 " + browser.number(modelData.absolute.median,3) + "  ·  표준편차 " + browser.number(modelData.absolute.stddev,3)
                }
            }
            CopyNote { text: "군집 내 에너지 없음 " + (analysis.cluster.missing_energy_count ?? 0) + "개" }
            ComboBox {
                id: clusterMember; Layout.fillWidth: true
                model: analysis.cluster.member_ids || []
                displayText: "구조 ID " + (currentText || "—")
            }
            WorkbenchButton {
                objectName: "samplingCompareMember"; text: "선택 구조와 군집 대표 비교"
                enabled: clusterMember.currentIndex >= 0
                onClicked: analysis.viewPair(analysis.cluster.member_ids[clusterMember.currentIndex], analysis.cluster.representative_id)
            }
            ComboBox {
                id: otherCluster; Layout.fillWidth: true
                model: analysis.clusters.filter(c => c.id !== analysis.cluster.id)
                textRole: "id"
                displayText: "비교할 대표 군집 " + (currentText || "—")
            }
            WorkbenchButton {
                objectName: "samplingCompareRepresentatives"; text: "두 군집 대표 비교"
                enabled: otherCluster.currentIndex >= 0
                onClicked: analysis.viewPair(analysis.cluster.representative_id, otherCluster.model[otherCluster.currentIndex].representative_id)
            }
            Note { text: "에너지 분포 (kcal/mol)"; font.bold: true }
            ComboBox {
                id: fieldPicker; Layout.fillWidth: true; visible: analysis.groups.length > 0
                model: analysis.groups.map(g => g.force_field + "  ·  " + g.count + "개")
            }
            CopyNote {
                visible: !analysis.groups.length
                text: "비교 가능한 에너지 없음"
            }
            Repeater {
                model: analysis.groups.length ? ["absolute","relative"] : []
                CopyNote {
                    required property string modelData
                    readonly property var stats: analysis.group[modelData] || ({})
                    text: (modelData === "absolute" ? "절대 E" : "상대 ΔE") + "  ·  최소 " + browser.number(stats.min,3)
                        + "  ·  최대 " + browser.number(stats.max,3) + "  ·  범위 " + browser.number(stats.range,3)
                        + "\n평균 " + browser.number(stats.mean,3) + "  ·  중앙값 " + browser.number(stats.median,3)
                        + "  ·  표준편차 " + browser.number(stats.stddev,3)
                }
            }
            CopyNote { visible: analysis.bins.length > 0; text: "상대 에너지 구간별 구조 수" }
            Repeater {
                model: analysis.bins
                RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    CopyResultLabel { text: browser.number(modelData.lower,2) + "–" + browser.number(modelData.upper,2) }
                    Item {
                        Layout.fillWidth: true; implicitHeight: 14
                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter; height: 8
                            width: parent.width * modelData.count / Math.max(1,...analysis.bins.map(b => b.count))
                            color: browser.theme.accent
                        }
                    }
                    CopyResultLabel { text: modelData.count }
                }
            }
            Note {
                text: "온도 민감도 · 표본 내 모형 가중치"; font.bold: true
            }
            CopyNote {
                text: "유한 표본과 힘장 에너지로 계산합니다. 엔트로피와 실제 평형 점유율은 구하지 않습니다."
                    + (analysis.settings.temperature == null ? "\n가중치 온도 미지정" : "\n설정 온도 " + analysis.settings.temperature + " K")
            }
            ComboBox {
                id: weightMember; objectName: "samplingWeightMember"; Layout.fillWidth: true; visible: count > 0
                model: analysis.group.weights || []; textRole: "member_id"
                displayText: "구조 ID " + (currentText || "—")
            }
            CopyNote {
                visible: weightMember.currentIndex >= 0
                text: {
                    const selected = (analysis.group.weights || [])[weightMember.currentIndex]
                    if (!selected) return ""
                    const lines = ["설정 온도에서 " + browser.number(100*selected.weight,2) + "%"]
                    for (const row of analysis.group.sensitivity || []) {
                        const member = row.weights.find(w => w.member_id === selected.member_id)
                        if (member) lines.push(row.temperature_k + " K   " + browser.number(100*member.weight,2) + "%")
                    }
                    return lines.join("\n")
                }
            }
            Note {
                text: "계산 조건"; font.bold: true
            }
            CopyNote {
                objectName: "samplingProvenance"
                text: (analysis.result.method || "") + " · RDKit " + (analysis.result.rdkit_version || "")
                    + "\n시드 " + (analysis.result.seeds || []).join(", ") + "  ·  배치당 후보 " + (analysis.settings.candidates_per_seed || 0)
                    + "\n중복 " + analysis.settings.prune_rms + " Å  ·  군집 " + analysis.settings.cluster_rms + " Å"
                    + "\n최적화 " + (analysis.settings.optimize ? "요청" : "요청 안 함")
            }
            CopyNote { text: (analysis.result.analysis_notes || []).join("\n"); visible: text.length > 0 }
            RowLayout {
                WorkbenchButton { objectName: "samplingSaveCsv"; text: "분석 CSV"; onClicked: browser.choose("sampling-csv") }
                WorkbenchButton { objectName: "samplingSaveJson"; text: "분석 JSON"; onClicked: browser.choose("sampling-json") }
            }
            CopyNote { visible: browser.saved.length > 0; text: browser.saved; wrapMode: Text.WrapAnywhere }
        }
    }
}
