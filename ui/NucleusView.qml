import QtQuick
import QtQuick3D

Item {
    id: root
    objectName: "nucleusViewport"
    property color sceneColor: "#121212"
    property int protons: 6
    property int neutrons: 8
    property real yaw: 0
    property real pitch: 0
    property real zoom: 1
    property bool antialias: false
    property var constituents: []
    readonly property bool composite: constituents.length > 0
    // Fit to the shorter side when the inspector makes the viewport narrow.
    readonly property real distance: 315 * Math.max(1, height / Math.max(1, width)) / zoom
    property real panX: 0
    property real panY: 0
    property int selected: -1
    signal picked(string particle)
    function fit() { zoom=1; panX=0; panY=0 }
    function reset() { yaw=0; pitch=0; fit(); selected=-1 }
    function isProton(i) {
        const count=protons+neutrons
        return Math.floor((i+1)*protons/count)>Math.floor(i*protons/count)
    }
    View3D {
        id: view; anchors.fill: parent
        environment: SceneEnvironment { backgroundMode:SceneEnvironment.Color; clearColor:root.sceneColor; antialiasingMode:root.antialias ? SceneEnvironment.MSAA : SceneEnvironment.NoAA; antialiasingQuality:SceneEnvironment.Medium }
        PerspectiveCamera { id: camera; x:root.panX; y:root.panY; z:root.distance; clipNear:1; clipFar:Math.max(1200, root.distance + 200) }
        DirectionalLight { eulerRotation:Qt.vector3d(-35,-30,0); ambientColor:"#717171" }
        Node {
            eulerRotation: Qt.vector3d(root.pitch,root.yaw,0)
            Repeater3D {
                model:root.composite ? root.constituents.length : root.protons+root.neutrons
                Model {
                    id: nucleon
                    required property int index
                    readonly property int total:root.composite ? root.constituents.length : root.protons+root.neutrons
                    readonly property real longitude:index*2.399963
                    readonly property real latitude:Math.asin(1-2*(index+0.5)/total)
                    readonly property real radius:total===1 ? 0 : 86*Math.pow(((index*0.61803398875+0.5)%1),1/3)
                    position:root.composite ? Qt.vector3d(47*Math.cos(index*2*Math.PI/total),47*Math.sin(index*2*Math.PI/total),0) : Qt.vector3d(radius*Math.cos(latitude)*Math.cos(longitude), radius*Math.sin(latitude),
                                         radius*Math.cos(latitude)*Math.sin(longitude))
                    scale:Qt.vector3d(1,1,1).times(1.1/Math.pow(total,1/3))
                    source:"#Sphere"; pickable:true
                    materials: DefaultMaterial { diffuseColor:nucleon.index===root.selected ? "#fff2ac" :
                                                       root.composite ? "#89bcac" : root.isProton(nucleon.index) ? "#ed8d78" : "#72b8ec" }
                }
            }
        }
    }
    MouseArea {
        anchors.fill:parent
        acceptedButtons:Qt.LeftButton | Qt.RightButton
        property bool panning:false
        property real oldPanX:0
        property real oldPanY:0
        property real startX:0; property real startY:0; property real initialYaw:0; property real initialPitch:0
        onPressed:function(m){startX=m.x;startY=m.y;initialYaw=root.yaw;initialPitch=root.pitch
            panning=m.button===Qt.RightButton || !!(m.modifiers & Qt.ShiftModifier);oldPanX=root.panX;oldPanY=root.panY}
        onPositionChanged:function(m){if(pressed){
            if(panning){const step=2*root.distance*Math.tan(Math.PI/6)/Math.max(1,height);root.panX=oldPanX-(m.x-startX)*step;root.panY=oldPanY+(m.y-startY)*step}
            else {root.yaw=initialYaw+(m.x-startX)*0.8;root.pitch=Math.max(-89,Math.min(89,initialPitch+(m.y-startY)*0.8))}
        }}
        onClicked:function(m){
            if (panning || Math.hypot(m.x-startX,m.y-startY)>4) return
            const obj=view.pick(m.x,m.y).objectHit
            if(obj){root.selected=obj.index;root.picked(root.composite ? root.constituents[obj.index] : root.isProton(obj.index) ? "proton" : "neutron")}
        }
        onDoubleClicked:root.reset()
        onWheel:function(w){root.zoom=Math.min(2.4,Math.max(0.55,root.zoom*(w.angleDelta.y>0 ? 1.15 : 0.87)))}
    }
}
