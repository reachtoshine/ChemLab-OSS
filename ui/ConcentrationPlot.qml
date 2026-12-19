import QtQuick
import QtQuick.Controls

Canvas {
    id: plot
    objectName: "simPlot"
    required property var currentRun
    required property var referenceRun
    required property QtObject theme
    implicitHeight: 240
    readonly property color colorA: theme.accent
    readonly property color colorB: theme.warning
    property var series: [{key: "a_m", color: colorA}, {key: "b_m", color: colorB}]

    readonly property int labelSize: Math.max(12, theme.body - 1)
    readonly property real leftEdge: Math.max(50, (digits + 6) * labelSize * 0.6 + 8)
    readonly property real rightEdge: Math.max(leftEdge + 1, width - leftEdge / 2)
    readonly property real topEdge: Math.max(readout.height, unitLabel.height) + labelSize
    readonly property real bottomEdge: Math.max(topEdge + 1, height - labelSize * 3.5)
    onTopEdgeChanged: requestPaint()
    onLabelSizeChanged: requestPaint()
    readonly property var points: currentRun.points || []
    readonly property var comparison: referenceRun.points || []
    readonly property real duration: Math.max(points.length ? points[points.length-1].time_s : 0,
                                               comparison.length ? comparison[comparison.length-1].time_s : 0)
    property real zoom: 1
    property real start: 0
    property int sampleIndex: -1
    readonly property real span: duration/zoom
    readonly property bool inMinutes: theme.timeUnit === "min"
    readonly property int digits: theme.precision
    readonly property bool showGrid: theme.chartGrid
    readonly property string timeLabel: inMinutes ? "min" : "s"
    readonly property real maximumConcentration: {
        let high = 0
        for (const run of [points,comparison])
            for (const p of run)
                for (const line of series) high = Math.max(high,p[line.key])
        return high > 0 ? high : 1
    }
    function displayedTime(seconds) { return inMinutes ? seconds / 60 : seconds }
    readonly property var sample: points[sampleIndex]
    readonly property string inspection: sample
        ? numberText(displayedTime(sample.time_s))+" "+timeLabel+"   "+series.map(line=>label(line)+" "+numberText(sample[line.key])+" mol/L").join("   ")
        : "휠로 확대 · 끌어서 이동 · 두 번 눌러 초기화"
    activeFocusOnTab: true
    Accessible.name: "농도와 시간 그래프"
    Accessible.description: inspection+" · 방향키로 표본 탐색"
    function numberText(n) { return Number.isFinite(n) ? String(Number(n.toPrecision(digits))) : "자료 없음" }
    function label(line) {return line.key.replace(/_m$/,"").toUpperCase()}
    function reset() { zoom=1; start=0; sampleIndex=-1; requestPaint() }
    function clampStart(t) { return Math.max(0,Math.min(duration-span,t)) }
    function fractionAt(x) {return Math.max(0,Math.min(1,(x-leftEdge)/(rightEdge-leftEdge)))}
    function zoomAt(factor, fraction) {
        const t=start+span*fraction
        zoom=Math.max(1,Math.min(32,zoom*factor))
        start=clampStart(t-span*fraction)
    }
    function inspect(px) {
        if (!points.length || px<leftEdge || px>rightEdge) {sampleIndex=-1;return}
        const t=start+fractionAt(px)*span
        let nearest=0
        for(let i=1;i<points.length;i++)
            if(Math.abs(points[i].time_s-t)<Math.abs(points[nearest].time_s-t)) nearest=i
        sampleIndex=nearest
    }
    Keys.onLeftPressed: sampleIndex=Math.max(0,sampleIndex-1)
    Keys.onRightPressed: sampleIndex=Math.min(points.length-1,sampleIndex+1)
    Keys.onEscapePressed: reset()
    readonly property color surface: theme.canvas
    onSurfaceChanged: requestPaint()
    onInMinutesChanged: requestPaint()
    onDigitsChanged: requestPaint()
    onShowGridChanged: requestPaint()
    onCurrentRunChanged: reset()
    onReferenceRunChanged: reset()
    onSeriesChanged: requestPaint()
    onStartChanged: requestPaint()
    onZoomChanged: requestPaint()
    onSampleIndexChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    onVisibleChanged: if (visible) requestPaint()
    onActiveFocusChanged: requestPaint()

    onPaint: {
        const ctx=getContext("2d")
        ctx.reset()
        ctx.fillStyle=theme.canvas;ctx.fillRect(0,0,width,height)
        if (!duration || !span) return
        const w=rightEdge-leftEdge, h=bottomEdge-topEdge
        const runs=[points,comparison]
        const high=maximumConcentration
        ctx.font=labelSize + "px " + theme.dataFont
        // Tick marks remain visible when grid lines are disabled.
        ctx.strokeStyle=theme.mutedInk
        ctx.beginPath();ctx.moveTo(leftEdge,topEdge);ctx.lineTo(leftEdge,bottomEdge)
        ctx.lineTo(rightEdge,bottomEdge);ctx.stroke()
        for(let i=0;i<=4;i++) {
            const x=leftEdge+w*i/4, y=bottomEdge-h*i/4
            ctx.strokeStyle=theme.rule
            ctx.globalAlpha=0.6
            ctx.beginPath()
            ctx.moveTo(leftEdge-4,y);ctx.lineTo(showGrid ? rightEdge : leftEdge,y)
            ctx.moveTo(x,showGrid ? topEdge : bottomEdge);ctx.lineTo(x,bottomEdge+4)
            ctx.stroke()
            ctx.globalAlpha=1
            ctx.fillStyle=theme.mutedInk
            if (h >= labelSize * 6 || i % 2 === 0) {
                ctx.textAlign="right";ctx.fillText(numberText(high*i/4),leftEdge-8,y+labelSize/3)
            }
            if (w >= leftEdge * 4 || i % 2 === 0) {
                ctx.textAlign="center";ctx.fillText(numberText(displayedTime(start+span*i/4)),x,bottomEdge+labelSize+6)
            }
        }
        ctx.save()
        ctx.beginPath();ctx.rect(leftEdge,topEdge,w,h);ctx.clip()
        runs.forEach((run,ri)=>{
            const patterns = ri ? [[7,4,1,4],[2,4],[9,3,3,3]] : [[],[9,4],[3,3]]
            for (let k=0;k<series.length;k++) {
                const line=series[k]
                ctx.setLineDash(patterns[k % patterns.length])
                ctx.strokeStyle=line.color
                ctx.lineWidth=ri?1.5:2.5
                ctx.beginPath()
                run.forEach((p,i)=>{
                    const x=leftEdge+w*(p.time_s-start)/span,y=bottomEdge-h*p[line.key]/high
                    if(i===0) ctx.moveTo(x,y);else ctx.lineTo(x,y)
                })
                ctx.stroke()
            }
        })
        if(sample) {
            const x=leftEdge+w*(sample.time_s-start)/span
            ctx.setLineDash([2,3]);ctx.strokeStyle=theme.ink
            ctx.beginPath();ctx.moveTo(x,topEdge);ctx.lineTo(x,bottomEdge);ctx.stroke()
        }
        ctx.restore()
        if(activeFocus) {ctx.strokeStyle=theme.accent;ctx.strokeRect(1,1,width-2,height-2)}
    }
    Label {
        id: unitLabel
        anchors.left: parent.left
        anchors.leftMargin: 12
        text: "농도 (mol/L)"
        font.pixelSize: plot.labelSize
        color: plot.theme.ink
        visible: plot.duration > 0
    }
    Label {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 4
        text: "시간 (" + plot.timeLabel + ")"
        font.pixelSize: plot.labelSize
        color: plot.theme.ink
        visible: plot.duration > 0
    }
    Label {
        anchors.centerIn: parent
        text: "계산을 실행하면 농도 곡선이 표시됩니다."
        width: Math.max(0, parent.width - 24)
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        color: plot.theme.mutedInk
        visible: !plot.duration
    }
    CopyResultLabel {
        id: readout
        z: 1
        anchors.right: parent.right
        anchors.rightMargin: 8
        anchors.left: unitLabel.right
        anchors.leftMargin: 8
        horizontalAlignment: Text.AlignRight
        wrapMode: Text.Wrap
        text: plot.inspection
        copyValue: plot.sample ? text : ""
        color: plot.theme.mutedInk
        font.pixelSize: plot.labelSize
        visible: plot.duration > 0
    }
    MouseArea {
        anchors.fill:parent;hoverEnabled:true
        enabled: plot.duration > 0
        property real previous:0
        onPressed:function(m){plot.forceActiveFocus();previous=m.x}
        onPositionChanged:function(m){
            if(pressed)plot.start=plot.clampStart(plot.start-(m.x-previous)*plot.span/(plot.rightEdge-plot.leftEdge))
            previous=m.x;plot.inspect(m.x)
        }
        onExited:plot.sampleIndex=-1
        onDoubleClicked:plot.reset()
        onWheel:function(e){plot.zoomAt(e.angleDelta.y>0?1.35:1/1.35,plot.fractionAt(e.x))}
    }
}
