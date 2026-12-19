import QtQuick
import QtQuick.Controls

Canvas {
    id: chart
    property ChemTheme theme: null
    readonly property int labelSize: theme ? theme.body : 13
    readonly property real leftInset: 3 * labelSize
    readonly property real bottomInset: 2 * labelSize
    onLabelSizeChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    onVisibleChanged: if (visible) requestPaint()
    readonly property color plotBackground: theme ? theme.canvas : "#121212"
    readonly property color axisInk: theme ? theme.mutedInk : "#acacb4"
    readonly property color gridInk: theme ? theme.rule : "#363638"
    onPlotBackgroundChanged: requestPaint()
    onAxisInkChanged: requestPaint()
    onGridInkChanged: requestPaint()
    property var cells: []
    property var reaction: ({})
    onReactionChanged: requestPaint()
    property var selected: ({})
    property int mode: 0
    property real zoom: 1
    property real dx: 0
    property real dy: 0
    property string hoveredLabel: ""
    signal inspected(int n, int z)
    readonly property bool energyPlot: mode === 6
    function reset() { zoom=1; dx=0; dy=0; requestPaint() }
    function pixelX(v) { return leftInset+dx+v*(width-leftInset-20)*zoom/(energyPlot ? 300 : 185) }
    function pixelY(v) { return height-bottomInset+dy-v*(height-bottomInset-19)*zoom/(energyPlot ? 9.1 : 119) }
    function color(c) {
        if (mode===0) {
            if (c[5]) return "#f4cc77"
            if (c[9].startsWith("B-")) return "#75bcf6"
            if (c[9].startsWith("B+") || c[9].startsWith("EC")) return "#f39c95"
            if (c[9].startsWith("A")) return "#91d9b6"
            return "#879199"
        }
        if (mode===5) return c[6]===null ? "#66716d" : (c[8] ? "#dfa981" : "#62bba2")
        const v = mode===1 ? (c[4]>0 ? (Math.log10(c[4])+24)/65 : null)
                : mode===2 ? (c[6]===null ? null : c[6]/9) : mode===3 ? (c[7]===null ? null : c[7]/100)
                : (c[0]+c[1])/300
        if (v===null) return "#606964"
        return Qt.hsla(0.58-0.47*Math.min(1,Math.max(0,v)),0.62,0.58,1)
    }
    // Only the data and axis choice change this index. Camera movement reuses it.
    readonly property var columns: {
        const groups = []
        for (let i = 0; i < cells.length; ++i) {
            const c = cells[i]
            if (c[3] !== 0 || (energyPlot && c[6] === null)) continue
            const x = energyPlot ? c[0] + c[1] : c[0]
            if (!groups[x]) groups[x] = []
            groups[x].push(i)
        }
        return groups
    }
    function nearest(px,py) {
        const step = pixelX(1) - pixelX(0)
        if (step <= 0 || !columns.length) return null
        const limit = Math.max(6,step,energyPlot ? 0 : Math.abs(pixelY(1)-pixelY(0)))
        const first = Math.max(0, Math.ceil((px-limit-pixelX(0))/step))
        const last = Math.min(columns.length-1, Math.floor((px+limit-pixelX(0))/step))
        let best = -1, bestSquared = limit*limit
        for (let x = first; x <= last; ++x) {
            const dx = pixelX(x)-px
            for (const index of columns[x] || []) {
                const cell = cells[index]
                const dy = pixelY(energyPlot ? cell[6] : cell[1])-py
                const squared = dx*dx+dy*dy
                if (squared < bestSquared || (squared === bestSquared && index < best)) {
                    best = index
                    bestSquared = squared
                }
            }
        }
        return best < 0 ? null : cells[best]
    }
    function jump() {
        if (!selected || !selected.id) return
        const xx=energyPlot ? selected.a : selected.n, yy=energyPlot ? selected.binding_per_a : selected.z
        if (yy===null) return
        dx=width/2-pixelX(xx)+dx; dy=height/2-pixelY(yy)+dy; requestPaint()
    }
    onModeChanged: reset()
    onCellsChanged: requestPaint()
    onSelectedChanged: requestPaint()
    onPaint: {
        const g=getContext("2d")
        g.fillStyle=plotBackground; g.fillRect(0,0,width,height)
        g.save(); g.beginPath(); g.rect(leftInset-4,8,width-leftInset-6,height-bottomInset-4); g.clip()
        const cw=Math.max(1,pixelX(1)-pixelX(0)-0.4), ch=Math.max(1,pixelY(0)-pixelY(1)-0.4)
        if (!energyPlot) {
            g.strokeStyle=gridInk; g.lineWidth=1
            for (const magic of [2,8,20,28,50,82,126]) {
                g.beginPath(); g.moveTo(pixelX(magic),0); g.lineTo(pixelX(magic),height)
                g.moveTo(0,pixelY(magic)); g.lineTo(width,pixelY(magic)); g.stroke()
            }
        }
        for (const c of cells) {
            if (c[3]!==0 || (energyPlot && c[6]===null)) continue
            const xx=pixelX(energyPlot ? c[0]+c[1] : c[0]), yy=pixelY(energyPlot ? c[6] : c[1])
            g.fillStyle=energyPlot ? (theme ? theme.accent : "#69bfa8") : color(c)
            if (energyPlot) g.fillRect(xx-1,yy-1,2,2)
            else g.fillRect(xx-cw/2, yy-ch/2, cw,ch)
        }
        if (selected && selected.id && (!energyPlot || selected.binding_per_a!==null)) {
            g.strokeStyle=energyPlot ? axisInk : "#202020"; g.lineWidth=2
            const xx=pixelX(energyPlot ? selected.a : selected.n), yy=pixelY(energyPlot ? selected.binding_per_a : selected.z)
            g.strokeRect(xx-5,yy-5,10,10)
        }
        // Endpoints share a cell for an isomeric transition.
        if (!energyPlot && reaction.starts && reaction.ends) {
            const parent = cells.find(c => c[2] === reaction.starts[0])
            const daughter = cells.find(c => c[2] === reaction.ends[0])
            if (parent && daughter) {
                const ax=pixelX(parent[0]), ay=pixelY(parent[1])
                const bx=pixelX(daughter[0]), by=pixelY(daughter[1])
                g.strokeStyle=theme ? theme.warning : "#ff9b59"; g.lineWidth=2
                g.beginPath(); g.moveTo(ax,ay); g.lineTo(bx,by); g.stroke()
                g.beginPath(); g.arc(bx,by,5,0,2*Math.PI); g.stroke()
            }
        }
        g.restore(); g.fillStyle=axisInk; g.font=labelSize+"px Consolas"; g.textAlign="center"
        for (let i=0;i<=(energyPlot?300:180);i+=energyPlot?50:20) {
            if (pixelX(i)>leftInset-8 && pixelX(i)<width-labelSize) g.fillText(String(i),pixelX(i),height-6)
        }
        for (let j=0;j<=(energyPlot?9:120);j+=energyPlot?2:20) {
            if (pixelY(j)>12 && pixelY(j)<height-bottomInset+8) g.fillText(String(j),labelSize,pixelY(j)+4)
        }
    }
    MouseArea {
        anchors.fill:parent; hoverEnabled:true
        property real lastX:0; property real lastY:0; property bool moved:false
        onPressed:function(m){lastX=m.x;lastY=m.y;moved=false}
        onPositionChanged:function(m){
            if (pressed) { chart.dx+=m.x-lastX;chart.dy+=m.y-lastY;lastX=m.x;lastY=m.y;moved=true;chart.requestPaint() }
            else { const c=chart.nearest(m.x,m.y);chart.hoveredLabel=c ? c[2] : "" }
        }
        onClicked:function(m){if(!moved){const c=chart.nearest(m.x,m.y);if(c)chart.inspected(c[0],c[1])}}
        onWheel:function(w){
            const z=Math.max(0.5,Math.min(12,chart.zoom*(w.angleDelta.y>0 ? 1.25 : 0.8)))
            const ratio=z/chart.zoom
            chart.dx=(w.x-chart.leftInset)*(1-ratio)+chart.dx*ratio
            chart.dy=(w.y-chart.height+chart.bottomInset)*(1-ratio)+chart.dy*ratio
            chart.zoom=z;chart.requestPaint()
        }
        ToolTip.visible:containsMouse && !pressed && chart.hoveredLabel.length>0
        ToolTip.text:chart.hoveredLabel
    }
}
