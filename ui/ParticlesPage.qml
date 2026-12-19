pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

PhysicsWorkbench {
    id: page
    objectName: "particlesPage"
    required property var client
    property bool proMode: false
    signal workspaceEdited()
    property var catalog: ({})
    property var kinematic: ({})
    property var custom: ({})
    property string selected: "p"
    property string reference: ""
    property string processId: "beta"
    property int section: 0
    property bool compositeView: false
    property bool initialized: false
    readonly property var particles: catalog.particles || []
    readonly property var processes: catalog.processes || []
    readonly property var particle: findParticle(selected)
    readonly property var process: processes.find(x=>x.id===processId) || ({})
    readonly property bool showingQuarks: section === 0 && compositeView && !!particle.valence?.length && hasQuick3D
    warning: !!client.errorText
    notice: client.busy ? "자료를 불러오는 중…" : client.errorText
    onSectionChanged: if (initialized) dockScroll.contentY = 0
    function findParticle(id) {return particles.find(x=>x.id===id) || {}}
    function symbol(id) {return findParticle(id).symbol || id}
    function catalogIfNeeded() {
        if (visible && client && !client.busy && !catalog.dataset)
            client.request({operation:"particle_catalog"})
    }
    onVisibleChanged: if (visible && initialized) Qt.callLater(catalogIfNeeded)
    Component.onCompleted: {initialized=true;Qt.callLater(catalogIfNeeded)}
    function openParticle(id) {
        selected=id; section=0; dockScroll.contentY=0; catalogIfNeeded();workspaceEdited()
    }
    function openDiagram(id) {
        processId=id;section=1;catalogIfNeeded();workspaceEdited()
    }
    function captureState() {
        return {catalog:catalog, selected:selected, reference:reference, process:processId, section:section,
                kinematic:kinematic, mass:mass.text, momentum:momentum.text, custom:custom,
                legs:[initialBox.currentIndex,finalBox.currentIndex,otherBox.currentIndex],
                step:diagram.step, line:diagram.selectedLine, vertex:diagram.selectedVertex,
                scale:diagram.scaleFactor, px:diagram.panX, py:diagram.panY, flipped:diagram.flipped}
    }
    function restoreState(s) {
        catalog=s.catalog || {};selected=s.selected || "p";reference=s.reference || ""
        processId=s.process || "beta";section=s.section || 0
        kinematic=s.kinematic || {};custom=s.custom || {}
        mass.text=s.mass ?? "3";momentum.text=s.momentum ?? "4"
        const legs=s.legs || [0,0,0]
        initialBox.currentIndex=legs[0];finalBox.currentIndex=legs[1];otherBox.currentIndex=legs[2]
        diagram.step=s.step || 0;diagram.selectedLine=s.line ?? -1;diagram.selectedVertex=s.vertex ?? -1
        diagram.scaleFactor=s.scale || 1;diagram.panX=s.px || 0;diagram.panY=s.py || 0;diagram.flipped=!!s.flipped
    }
    Connections {
        target: page.client
        function onChanged() {
            const r=page.client.result
            if (r.operation==="particle_catalog") page.catalog=r
            else if (r.operation==="particle_kinematics") page.kinematic=r
            else if (r.operation==="particle_vertex") page.custom=r
            page.workspaceEdited()
        }
    }
    function f(x) {return x===null || x===undefined ? "자료 없음":Number(x.toPrecision(8)).toString()}
    function describe(p) {
        if (!p.name) return ""
        let value=p.name+" ("+p.english+")   "+p.symbol+"\n"+p.family+
            (p.generation?" · "+p.generation+"세대":"")+"   |   스핀 "+p.spin+" ℏ   |   전하 "+p.charge+" e"+
            "   |   바리온수 "+p.baryon+"   |   렙톤수 "+p.lepton
        value+="\n질량 "+(p.mass_gev===null?"맛 상태에 단일값 없음":f(p.mass_gev)+" GeV/c²"+
            (p.mass_plus?" (+"+f(p.mass_plus)+" / "+f(p.mass_minus)+")":""))+" · "+p.mass_status
        if(p.mean_lifetime_s!==null) value+="\n평균 수명 "+f(p.mean_lifetime_s)+" s · 붕괴 폭에서 환산"
        value+="\n"+(p.id===p.anti?"자기 켤레 종 또는 다중항":"반입자 "+symbol(p.anti))+
            "   |   상호작용 "+p.interactions.join(" · ")
        if (p.valence.length) value+="\n원자가 구성 "+p.valence.map(symbol).join(" ")
        if (p.decay) value+="\n대표 붕괴 또는 상태 "+p.decay
        if(p.detail) value+="\n"+p.detail
        return value
    }
    function invalidateKinematics(){kinematic={};client.cancel();workspaceEdited()}
    function invalidateVertex(){custom={};client.cancel();workspaceEdited()}
    component Note: Label {Layout.fillWidth:true;wrapMode:Text.Wrap;color:page.theme.ink}
    component CopyNote: CopyResultLabel {Layout.fillWidth:true;wrapMode:Text.Wrap;color:page.theme.ink}
    component Picker: ComboBox {
        model:page.particles;textRole:"symbol";valueRole:"id";width:Math.round(77*page.theme.textScale)
    }
    component Command: StudioAction { theme: page.theme }
    component Title: Note { font.weight: Font.DemiBold; font.pixelSize: page.theme.body + 2 }
    tools: Flow {
        width: parent.width
        spacing: 4
            ComboBox {
                objectName:"particleSection"; Accessible.name:"입자 탐색"; width:Math.round(176*page.theme.textScale);model:["입자 도감","반응과 파인만 도표","상대론적 운동학","꼭짓점 편집"]
                currentIndex:page.section
                onActivated:index=>{page.section=index;page.workspaceEdited()}
            }
            WorkbenchButton {visible:!page.catalog.dataset;text:"도감 열기";enabled:!page.client.busy;onClicked:page.catalogIfNeeded()}
        Command {
            objectName: "particleBetaDiagram"
            text: "베타 붕괴 도표"
            mark: "particle"
            visible: page.section === 0
            enabled: !!page.catalog.dataset
            onClicked: page.openDiagram("beta")
        }
        Command {
            objectName: "quarkViewToggle"
            visible: page.section === 0 && !!page.particle.valence?.length && hasQuick3D
            text: page.showingQuarks ? "쿼크 모형 접기" : "원자가 쿼크 모형"
            mark: "cube"
            onClicked: {
                page.compositeView = !page.compositeView
                if (page.compositeView) quarkView.active = true
            }
        }
            ComboBox {
                objectName:"particleProcess"; visible:page.section===1; Accessible.name:"상호작용 예제"; width:Math.round(268*page.theme.textScale);model:page.processes;textRole:"name";valueRole:"id"
                currentIndex:page.processes.findIndex(x=>x.id===page.processId)
                onActivated:page.openDiagram(currentValue)
            }
        RowLayout {
            visible: page.section === 2
            Label { text: "질량 (GeV/c²)" }
            StudioField { id: mass; text: "3"; Accessible.name: "질량 (GeV/c²)"; Layout.preferredWidth: 90; onTextEdited: page.invalidateKinematics() }
            Label { text: "운동량 (GeV/c)" }
            StudioField { id: momentum; text: "4"; Accessible.name: "운동량 (GeV/c)"; Layout.preferredWidth: 90; onTextEdited: page.invalidateKinematics() }
        }
        Command {visible:page.section===2;primary:true;text:"계산";enabled:!page.client.busy;onClicked:page.client.request({operation:"particle_kinematics",mass_gev:mass.text.trim()?Number(mass.text):null,momentum_gev_c:momentum.text.trim()?Number(momentum.text):null})}
        Row {
            visible: page.section === 3 && page.proMode
            spacing: 6
            Picker { id: initialBox; objectName: "vertexIncoming"; Accessible.name: "입사선"; onActivated: page.invalidateVertex() }
            Label { text: "→"; anchors.verticalCenter: parent.verticalCenter }
            Picker { id: finalBox; objectName: "vertexOutgoing1"; Accessible.name: "첫째 출사선"; onActivated: page.invalidateVertex() }
            Label { text: "+"; anchors.verticalCenter: parent.verticalCenter }
            Picker { id: otherBox; objectName: "vertexOutgoing2"; Accessible.name: "둘째 출사선"; onActivated: page.invalidateVertex() }
        }
        Command {objectName:"vertexCheck"; visible:page.section===3 && page.proMode;primary:true;text:"꼭짓점 검사";enabled:!page.client.busy;onClicked:page.client.request({operation:"particle_vertex",incoming:[initialBox.currentValue],outgoing:[finalBox.currentValue,otherBox.currentValue]})}
    }
    viewport: ColumnLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 0
        ScrollView {
            id: atlas
            visible: page.section === 0 && !page.showingQuarks
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth
            contentHeight: grid.implicitHeight + 24
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ColumnLayout {
                id: grid
                x: 12
                y: 12
                width: Math.max(1, atlas.availableWidth - 28)
                spacing: 8
                Repeater {
                    model: page.particles.length ? ["쿼크","렙톤","게이지 보손","스칼라 보손","바리온","중간자"] : []
                    RowLayout {
                        id: familyBox
                        required property string modelData
                        Layout.fillWidth: true
                        spacing: 8
                        Label {
                            text: familyBox.modelData
                            Layout.preferredWidth: Math.round(78 * page.theme.textScale)
                            Layout.alignment: Qt.AlignTop
                            topPadding: 12
                            color: page.theme.mutedInk
                            font.weight: Font.DemiBold
                        }
                        Flow {
                            id: family
                            Layout.fillWidth: true
                            Layout.minimumWidth: 1
                            spacing: 4
                            readonly property int columns: Math.max(1, Math.min(6, Math.floor((width+4)/(92*page.theme.textScale))))
                            Repeater {
                                model: page.particles.filter(p=>p.family===familyBox.modelData && (p.pdg_id>0 || p.id==="w-"))
                                AbstractButton {
                                    id: tile
                                    required property var modelData
                                    objectName: "atlas_" + modelData.id
                                    width: Math.max(1, Math.min(180*page.theme.textScale, Math.floor((family.width+4)/family.columns)-4))
                                    height: Math.max(symbolLine.implicitHeight+nameLine.implicitHeight+14, Math.min(108, (atlas.height-64)/6))
                                    hoverEnabled: true
                                    focusPolicy: Qt.StrongFocus
                                    text: modelData.name
                                    checked: page.selected === modelData.id
                                    Accessible.name: text + " " + modelData.symbol
                                    ToolTip.visible: hovered || visualFocus
                                    ToolTip.delay: 500
                                    ToolTip.text: page.describe(modelData)
                                    onClicked: page.openParticle(modelData.id)
                                    background: Rectangle {
                                        radius: 3
                                        color: tile.down ? page.theme.studioColors.pressed : tile.checked ? page.theme.studioColors.selected :
                                            tile.hovered ? page.theme.hoverSurface : page.theme.panel
                                        border.width: tile.visualFocus ? 2 : 0
                                        border.color: page.theme.studioColors.focus
                                    }
                                    contentItem: Column {
                                        id: tileText
                                        spacing: 2
                                        topPadding: Math.max(4, (tile.height-symbolLine.implicitHeight-nameLine.implicitHeight-2)/2)
                                        Label {
                                            id: symbolLine
                                            anchors.horizontalCenter: parent.horizontalCenter
                                            text: tile.modelData.symbol + (tile.modelData.generation ? "  ·  " + tile.modelData.generation + "세대" : "")
                                            color: tile.checked && !page.theme.light ? page.theme.accent : page.theme.ink
                                            font.pixelSize: page.theme.body + 2
                                            font.weight: Font.DemiBold
                                        }
                                        Label {
                                            id: nameLine
                                            anchors.horizontalCenter: parent.horizontalCenter
                                            text: tile.text
                                            color: tile.checked ? page.theme.ink : page.theme.mutedInk
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            GridLayout {
                columns: 5
                Layout.topMargin: 12
                columnSpacing: Math.min(24, grid.width * 0.025)
                Repeater {
                    model: ["물질 입자", "강한", "전자기", "약한", "중력¹",
                            "쿼크", "●", "●", "●", "●",
                            "대전 렙톤", "—", "●", "●", "●",
                            "중성미자", "—", "—", "●", "●"]
                    Label {
                        required property string modelData
                        required property int index
                        text: modelData
                        font.bold: index < 5
                        color: index < 5 ? page.theme.accent : page.theme.ink
                    }
                }
            }
            Note {text:"● 직접 참여 · ¹중력은 표준 모형 밖의 상호작용입니다. 강한 힘은 글루온, 전자기력은 광자, 약한 힘은 W·Z 보손이 매개합니다."}
            }
        }
            Loader {
                id:quarkView;Layout.fillWidth:true;Layout.fillHeight:true
                visible:page.showingQuarks
                active:false;source:"qrc:/qt/qml/ChemLab/ui/NucleusView.qml"
                onLoaded:{
                    item.sceneColor=Qt.binding(()=>page.theme.canvas)
                    item.antialias=Qt.binding(()=>page.theme.antialias3D)
                    item.constituents=Qt.binding(() => page.particle.valence || [])
                }
            }
            Connections {target:quarkView.item;ignoreUnknownSignals:true;function onPicked(key){page.openParticle(key)}}
            Note {visible:quarkView.visible;Layout.margins:12;text:"구를 누르면 해당 쿼크를 엽니다. 위치와 크기는 모식도이며 글루온과 바다 쿼크는 생략합니다."}
        ColumnLayout {
            visible: page.section === 2
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 20
            Item { Layout.fillHeight: true }
            Title { text: "E² = (pc)² + (mc²)²"; font.pixelSize: page.theme.heading; horizontalAlignment: Text.AlignHCenter }
            CopyNote {visible:!!page.kinematic.operation; horizontalAlignment:Text.AlignHCenter;text:page.kinematic.operation?"총에너지 "+page.f(page.kinematic.energy_gev)+" GeV    운동 에너지 "+page.f(page.kinematic.kinetic_gev)+" GeV    속력/c "+page.f(page.kinematic.beta):""}
            Item { Layout.fillHeight: true }
        }
        Note {
            visible: page.section === 3 && !page.custom.supported
            Layout.fillHeight: true
            Layout.margins: 12
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            color: page.theme.mutedInk
            text: page.custom.explanation || "입자 세 개를 선택하고 꼭짓점 검사를 누르세요."
        }
        ParticleDiagram {
            theme: page.theme
            id:diagram;Layout.fillHeight:true;Layout.fillWidth:true;visible:page.section===1 || (page.section===3 && !!page.custom.supported)
            graph:page.section===3 ? (page.custom.graph || {}) : page.process
            particles:page.particles
            onInspected:key=>{page.selected=key;page.dockScroll.contentY=0}
            onEdited:page.workspaceEdited()
        }
    }
    inspector: ColumnLayout {
        Layout.fillWidth: true
        spacing: 8
        ColumnLayout {
            Layout.fillWidth: true
            visible: page.section === 0
            spacing: 8
            Title { text: page.particle.name ? page.particle.symbol + "   " + page.particle.name : "입자 정보" }
                CopyNote {objectName:"particleInspector";text:page.describe(page.particle);Layout.alignment:Qt.AlignTop}
            Flow {
                Layout.fillWidth: true
                spacing: 4
                WorkbenchButton {text:"반입자 보기";enabled:!!page.particle.anti && page.particle.anti!==page.selected;onClicked:page.openParticle(page.particle.anti)}
                WorkbenchButton {text:"비교 기준 고정";enabled:!!page.particle.id;onClicked:{page.reference=page.selected;page.workspaceEdited()} }
                WorkbenchButton {text:"비교 해제";visible:!!page.reference;onClicked:{page.reference="";page.workspaceEdited()} }
            }
                CopyNote {visible:!!page.reference;text:"비교 기준\n"+page.describe(page.findParticle(page.reference));Layout.alignment:Qt.AlignTop}
                CopyResultLabel { visible:page.compositeView;text:(page.particle.valence || []).map(page.symbol).join("  ·  ");color:page.theme.accent }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: page.theme.rule }
            Title { text: "기본 상호작용" }
            Note {text:"기본 결합을 기준으로 쿼크는 강한·약한·전자기, 대전 렙톤은 약한·전자기, 중성미자는 약한 상호작용에 참여합니다. W는 전하도 가집니다. 중력은 에너지와 운동량에 작용하며 표준 모형 밖에 있습니다."}
            Note {text:"SU(3) × SU(2) × U(1)은 색과 전기약 게이지 대칭을 나타냅니다. 전기약 대칭 깨짐 뒤 광자와 W·Z를 구별합니다. 원자가 그림은 글루온과 바다 쿼크를 생략합니다. 강입자 질량에는 내부 강한 상호작용과 운동 에너지가 기여합니다."}
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8
            visible: diagram.visible
            Title { text: "선과 꼭짓점" }
            ComboBox {
                Layout.fillWidth: true
                Accessible.name: "입자선 또는 꼭짓점 선택"
                model: (diagram.graph.lines || []).map(l => (l.virtual ? "가상 내부선  " : "외부선  ") + page.symbol(l.particle))
                    .concat((diagram.graph.vertices || []).map(v => "꼭짓점  " + v.label))
                currentIndex: diagram.selectedVertex < 0 ? diagram.selectedLine : diagram.graph.lines.length + diagram.selectedVertex
                displayText: currentIndex < 0 ? "도표에서 선택" : currentText
                onActivated: i => {
                    const lines=diagram.graph.lines
                    diagram.selectedLine=i<lines.length ? i : -1
                    diagram.selectedVertex=i<lines.length ? -1 : i-lines.length
                    if (i<lines.length) page.selected=lines[i].particle
                    page.workspaceEdited()
                }
            }
            CopyNote { objectName: "diagramSelection"; text: diagram.selectionText }
        CopyNote {visible:diagram.visible && diagram.selectedLine>=0;text:page.describe(page.particle)}
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: page.theme.rule }
        }
        ColumnLayout {
            Layout.fillWidth:true
            visible:page.section===1
            CopyNote {text:page.process.incoming?page.process.incoming.map(page.symbol).join(" + ")+" → "+page.process.outgoing.map(page.symbol).join(" + ")+"   ·   "+page.process.interaction:""}
            CopyNote {text:page.process.balance?["charge","baryon","lepton"].map((k,i)=>["전하 (e)","바리온수","렙톤수"][i]+"   "+page.process.balance[k].before+" → "+page.process.balance[k].after).join("     |     "):""}
            Note {text:"이 예제의 꼭짓점에서 렙톤수를 추적합니다. 중성미자 진동에서는 개별 맛이 달라질 수 있습니다. 중성자 예에서는 변환에 참여하는 쿼크만 그립니다."}
        }
        ColumnLayout {
            Layout.fillWidth:true;visible:page.section===2
            Note {text:"자유 입자 하나의 E² = (pc)² + (mc²)²를 계산합니다. 운동량의 크기를 입력하세요."}
        }
        ColumnLayout {
            Layout.fillWidth:true;visible:page.section===3 && page.proMode
            Note {text:"입사선 하나와 출사선 두 개로 꼭짓점을 구성합니다. 알려진 기본 결합을 확인한 뒤 도표에 표시합니다."}
            CopyNote { visible: !!page.custom.supported; text: page.custom.explanation || "" }
        }
        Note {
            visible: diagram.visible
            text: "직선 화살표는 페르미온 수 흐름, 물결선은 광자·약한 보손, 감긴 선은 글루온, 점선은 힉스를 나타냅니다. *는 가상 내부선입니다. 도표는 진폭의 한 항을 표현합니다."
        }
        CopyNote {text:page.catalog.source || "";color:page.theme.mutedInk}
    }
}
