import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

ColumnLayout {
    id: area
    required property ChemTheme theme
    readonly property color paper: theme ? theme.canvas : "#121212"
    readonly property color foreground: theme ? theme.ink : "#e5e5e5"
    readonly property color selection: theme ? theme.accent : "#5eead4"
    onPaperChanged: canvas.requestPaint()
    onForegroundChanged: canvas.requestPaint()
    onSelectionChanged: canvas.requestPaint()
    property var graph: ({})
    property var particles: []
    property int step: 0
    property int selectedLine: -1
    property int selectedVertex: -1
    property real scaleFactor: 1
    property real panX: 0
    property real panY: 0
    property bool flipped: false
    readonly property int labelSize: theme ? theme.body + 2 : 15
    onLabelSizeChanged: canvas.requestPaint()
    readonly property string selectionText: area.selectedVertex>=0 && area.graph.vertices?.[area.selectedVertex] ?
             "꼭짓점  "+area.graph.vertices[area.selectedVertex].label+"   ·   "+
             ["charge","baryon","lepton"].map((k,i)=>["전하","바리온수","렙톤수"][i]+" "+area.graph.vertices[area.selectedVertex].balance[k].before+" → "+area.graph.vertices[area.selectedVertex].balance[k].after).join("   ") :
             area.selectedLine>=0 && area.graph.lines?.[area.selectedLine] ? (area.graph.lines[area.selectedLine].virtual?"가상 내부선 · ":"외부선 · ")+area.row(area.graph.lines[area.selectedLine].particle).name :
             "선을 누르면 입자를, 점을 누르면 꼭짓점의 보존량을 볼 수 있습니다."
    property string exportMessage: ""
    signal inspected(string key)
    signal edited()
    function row(key) { return particles.find(p => p.id === key) || {} }
    function reset() { scaleFactor=1; panX=0; panY=0; flipped=false; canvas.requestPaint() }
    function point(key) {
        const n = graph.nodes[key]
        return Qt.point(canvas.width*(0.5+((flipped ? 1-n.x : n.x)-0.5)*scaleFactor)+panX,
                        canvas.height*(0.5+(n.y-0.5)*scaleFactor)+panY)
    }
    function pick(x,y) {
        if (!graph.lines) return
        let best=15, index=-1
        for(let i=0;i<graph.vertices.length;++i) {
            const v=point("v"+i)
            if (Math.hypot(x-v.x,y-v.y)<14) {
                selectedVertex=i; selectedLine=-1; edited(); return
            }
        }
        for(let j=0;j<graph.lines.length;++j) {
            const l=graph.lines[j], a=point(l.start), b=point(l.end)
            const dx=b.x-a.x, dy=b.y-a.y
            const t=Math.max(0,Math.min(1,((x-a.x)*dx+(y-a.y)*dy)/(dx*dx+dy*dy)))
            const dist=Math.hypot(x-a.x-t*dx,y-a.y-t*dy)
            if(dist<best) {best=dist;index=j}
        }
        selectedLine=index; selectedVertex=-1
        if(index>=0) inspected(graph.lines[index].particle)
        edited()
    }
    onGraphChanged: { selectedLine=-1; selectedVertex=-1; step=0; canvas.requestPaint() }
    onSelectedVertexChanged: canvas.requestPaint()
    onSelectedLineChanged: canvas.requestPaint()
    Canvas {
        id: canvas
        objectName: "particleDiagramCanvas"
        Layout.fillWidth: true
        Layout.fillHeight: true
        onVisibleChanged: if (visible) requestPaint()
        onHeightChanged: requestPaint()
        onWidthChanged: requestPaint()
        onPaint: {
            const ctx=getContext("2d")
            ctx.reset(); ctx.fillStyle=area.paper; ctx.fillRect(0,0,width,height)
            if (!area.graph.lines) return
            function stroke(x,y,u,v) {ctx.beginPath();ctx.moveTo(x,y);ctx.lineTo(u,v);ctx.stroke()}
            for(let j=0;j<area.graph.lines.length;++j) {
                const l=area.graph.lines[j], p=area.row(l.particle)
                const a=area.point(l.start), b=area.point(l.end)
                const dx=b.x-a.x,dy=b.y-a.y,d=Math.hypot(dx,dy)
                ctx.save();ctx.translate(a.x,a.y);ctx.rotate(Math.atan2(dy,dx))
                ctx.lineWidth=j===area.selectedLine ? 3:1.8
                ctx.strokeStyle=ctx.fillStyle=j===area.selectedLine ? area.selection:area.foreground
                const weak=["w+","w-","z"].includes(p.id)
                if (p.id==="gamma" || p.id==="g" || weak) {
                    ctx.beginPath(); ctx.moveTo(0,0)
                    const waves=Math.max(3,Math.round(d/(p.id==="g"?10:15)))
                    for(let k=1;k<=waves*18;k++) {
                        const t=k/(waves*18), phase=t*waves*2*Math.PI
                        ctx.lineTo(t*d+(p.id==="g"?3.3*Math.sin(phase):0),p.id==="g"?3*(1-Math.cos(phase)):3.2*Math.sin(phase))
                    }
                    ctx.stroke()
                } else if (p.id==="h") {
                    for(let u=0;u<d;u+=10) stroke(u,0,Math.min(d,u+6),0)
                } else {
                    stroke(0,0,d,0)
                    const direction=p.pdg_id<0?-1:1
                    ctx.beginPath();ctx.moveTo(d/2+direction*5,0);ctx.lineTo(d/2-direction*5,-4)
                    ctx.lineTo(d/2-direction*5,4);ctx.closePath();ctx.fill()
                }
                ctx.restore()
                const t=l.virtual ? 0.50 : (l.start.indexOf("i")===0 ? 0.18 : 0.82)
                ctx.fillStyle=j===area.selectedLine ? area.selection : area.foreground
                ctx.font=area.labelSize+"px 'Malgun Gothic'";ctx.textAlign="center"
                ctx.fillText(p.symbol+(l.virtual?"*":""),a.x+t*dx,a.y+t*dy-area.labelSize*0.85)
            }
            for(let i=0;i<area.graph.vertices.length;++i) {
                const v=area.point("v"+i);ctx.beginPath()
                ctx.arc(v.x,v.y,i===area.selectedVertex?7:5,0,2*Math.PI)
                ctx.fillStyle=i===area.selectedVertex?area.selection:area.foreground;ctx.fill()
            }
        }
        MouseArea {
            anchors.fill: parent
            property point origin
            property point previous
            onPressed: mouse => {origin=Qt.point(mouse.x,mouse.y);previous=origin}
            onPositionChanged: mouse => {
                if(!pressed) return
                area.panX+=mouse.x-previous.x;area.panY+=mouse.y-previous.y;previous=Qt.point(mouse.x,mouse.y)
                canvas.requestPaint()
            }
            onReleased: mouse => {if (Math.hypot(mouse.x-origin.x,mouse.y-origin.y)<5) area.pick(mouse.x,mouse.y);else area.edited()}
            onWheel: wheel => {area.scaleFactor=Math.min(3,Math.max(.5,area.scaleFactor*(wheel.angleDelta.y>0?1.15:1/1.15)));canvas.requestPaint();area.edited()}
        }
    }
    Flow {
        Layout.fillWidth: true
        Layout.leftMargin: 8
        Layout.rightMargin: 8
        spacing: 4
        StudioAction { theme: area.theme; text:"방향 전환"; onClicked:{area.flipped=!area.flipped;canvas.requestPaint();area.edited()} }
        StudioAction { theme: area.theme; objectName:"diagramReset"; mark:"fit"; text:"보기 초기화"; onClicked:{area.reset();area.edited()} }
        StudioAction { theme: area.theme; objectName:"diagramNext"; text:"다음 해설"; enabled:area.graph.steps?.length > 1; onClicked:{area.step=(area.step+1)%area.graph.steps.length;area.edited()} }
        StudioAction { theme: area.theme; mark:"save"; text:"그림 저장"; onClicked:saveDialog.open() }
    }
    Label {
        Layout.fillWidth: true
        Layout.margins: 12
        wrapMode: Text.Wrap
        text: area.graph.steps ? (area.step+1)+". "+area.graph.steps[area.step] : ""
    }
    Label { visible:text!==""; text:area.exportMessage; Layout.leftMargin:12 }
    FileDialog {
        id:saveDialog; title:"파인만 도표 저장"; fileMode:FileDialog.SaveFile
        nameFilters:["PNG 그림 (*.png)"]; defaultSuffix:"png"
        onAccepted: {
            const url=selectedFile.toString()
            const path=decodeURIComponent(url.replace(/^file:\/\/\/(?=[A-Za-z]:)/,"").replace(/^file:\/\//,""))
            canvas.grabToImage(img=>{area.exportMessage=img.saveToFile(path)?"그림을 저장했습니다.":"그림을 저장할 수 없습니다."})
        }
    }
}
