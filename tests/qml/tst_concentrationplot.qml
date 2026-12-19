import QtQuick
import QtTest
import "../../ui" as Lab

TestCase {
    name: "ConcentrationPlot"
    Lab.ChemTheme { id: colors }
    Lab.ConcentrationPlot {
        id: graph
        theme: colors
        width: 550; height: 250
        currentRun: ({points:[{time_s:0,a_m:1,b_m:0},{time_s:4,a_m:0.5,b_m:0.5},{time_s:10,a_m:0.1,b_m:0.9}]})
        referenceRun: ({})
    }
    function init() { graph.reset() }
    function test_themePreservesInspectionAndZoom() {
        graph.zoomAt(2, 0.5)
        graph.inspect(graph.leftEdge)
        const selected = graph.sample.time_s
        const original = JSON.stringify(graph.currentRun)
        const dark = graph.surface.toString()
        try {
            colors.light = true
            compare(graph.surface, colors.canvas)
            verify(graph.surface.toString() !== dark)
            compare(graph.zoom, 2)
            compare(graph.sample.time_s, selected)
            compare(JSON.stringify(graph.currentRun), original)
        } finally {
            colors.light = false
        }
    }
    function test_timeUnitIsPresentationOnly() {
        const before=JSON.stringify(graph.currentRun)
        colors.timeUnit="min"
        compare(graph.displayedTime(120),2)
        graph.inspect(graph.rightEdge)
        verify(graph.inspection.includes("min"))
        compare(graph.sample.time_s,10)
        compare(JSON.stringify(graph.currentRun),before)
        colors.timeUnit="s"
    }
    function test_inspectAndZoom() {
        graph.inspect(graph.leftEdge+0.45*(graph.rightEdge-graph.leftEdge))
        compare(graph.sample.time_s, 4)
        verify(graph.inspection.includes("0.5 mol/L"))
        graph.zoomAt(2, 0.4)
        compare(graph.span,5)
        compare(graph.start,2)
        graph.zoomAt(100,1)
        compare(graph.zoom,32)
        compare(graph.clampStart(999),graph.duration-graph.span)
        graph.reset()
        compare(graph.start,0)
        compare(graph.zoom,1)
        compare(graph.sampleIndex,-1)
    }
}
