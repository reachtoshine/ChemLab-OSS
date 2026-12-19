import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

PhysicsWorkbench {
    id: page
    objectName: "nuclidesPage"
    required property var client
    property bool proMode: false
    signal workspaceEdited()
    signal diagramRequested(string example)
    signal decayRequested(string id, var halfLife, var molarMass)
    signal particleRequested(string id)
    property var snapshot: ({})
    property var nucleus: snapshot.selected || ({})
    property var comparison: ({})
    property var reaction: ({})
    property var cells: []
    property var filter: ({})
    property string picked: ""
    property bool spatial: false
    onSpatialChanged: if (spatial && hasQuick3D) space.active = true
    property string message: ""
    property bool chartRequested: false
    readonly property bool showingChart: chartRequested
    property bool showFilters: false
    readonly property bool noMatch: snapshot.ids !== undefined && !nucleus.id
    warning: !!client.errorText || noMatch
    notice: client.busy ? "자료를 찾고 있습니다…" : client.errorText || message ||
            (noMatch ? "조건에 맞는 핵종이 없습니다." : "")
    onNucleusChanged: {
        if (slice) slice.requestPaint()
        if (space && space.item) space.item.selected = -1
    }

    property string pendingDecay: ""
    function openDecay(id) {
        openElement(id,0)
        pendingDecay=id
    }
    function openElement(symbol,massNumber) {
        pendingDecay=""
        chartRequested=false
        search.text=symbol+(massNumber>0 ? "-"+massNumber : "")
        filter={operation:"nuclide",query:search.text}
        client.request(filter)
    }
    function doSearch() {
        pendingDecay=""
        const req={operation:"nuclide",query:search.text}
        if(proMode) {
            if (mass.text.trim()) req.a=Number(mass.text)
            if (neutrons.text.trim()) req.n=Number(neutrons.text)
            if (minSeconds.text.trim()) req.min_seconds=Number(minSeconds.text)
            if (maxSeconds.text.trim()) req.max_seconds=Number(maxSeconds.text)
            if (decayMode.currentIndex>0) req.decay=decayMode.currentText
        }
        filter=req;client.request(req)
    }
    function captureState() {
        return {snapshot:snapshot,comparison:comparison,reaction:reaction,query:search.text,filter:filter,
                spatial:spatial,picked:picked,chart:cells,chartMode:chartMode.currentIndex,
                mass:mass.text,neutrons:neutrons.text,minSeconds:minSeconds.text,maxSeconds:maxSeconds.text,
                decayMode:decayMode.currentIndex}
    }
    function restoreState(v) {
        pendingDecay=""; snapshot=v.snapshot || {}; comparison=v.comparison || {}; reaction=v.reaction || {}
        search.text=v.query ?? "C-14"; filter=v.filter || {}; spatial=!!v.spatial; picked=v.picked || ""
        cells=v.chart || []; chartRequested=cells.length>0 && !spatial; chartMode.currentIndex=v.chartMode || 0; mass.text=v.mass || ""
        neutrons.text=v.neutrons || ""; minSeconds.text=v.minSeconds || "";maxSeconds.text=v.maxSeconds || ""
        decayMode.currentIndex=v.decayMode || 0;message=""
    }
    function fmt(v,d) {return typeof v==="number" ? Number(v.toPrecision(d || 6)).toString() : "자료 없음"}
    function half(r) { return r.stable ? "관측상 안정" : (r.half_life==="p-unst" ? "입자 방출 불안정" :
                            ((r.half_life || "자료 없음")+" "+(r.half_unit || "")+(r.half_error ? " ("+r.half_error+")" : ""))) }
    function exportCsv() {
        const rows=[nucleus,comparison].filter(r=>!!r.id)
        return "dataset,id,Z,N,A,atomic_mass_u,mass_excess_keV,binding_approx_MeV,binding_approx_MeV_per_nucleon\n"
            +rows.map(r=>[snapshot.dataset,r.id,r.z,r.n,r.a,r.atom_u,r.mass_excess_kev,r.binding_mev,r.binding_per_a].join(",")).join("\n")+"\n"
    }
    Connections {
        target: page.client
        function onChanged(){
            const r=page.client.result
            if(r.operation==="nuclide"){page.snapshot=r;page.picked="";page.dockScroll.contentY=0
                const n=r.selected
                if (page.pendingDecay && n && n.id === page.pendingDecay && (n.stable || n.half_life_s>0))
                    page.decayRequested(n.id,n.stable ? null : n.half_life_s,n.atom_u)
                page.pendingDecay=""}
            if(r.operation==="nuclide_chart"){page.cells=r.cells;page.chartRequested=true}
            if(r.operation==="nuclide_reaction")page.reaction=r
            page.workspaceEdited()
        }
    }
    Native.FileDialog { id:csv; title:"핵종 비교 CSV 저장"; fileMode:Native.FileDialog.SaveFile;defaultSuffix:"csv"
        nameFilters:["CSV 파일 (*.csv)"]
        onAccepted:page.message=page.client.worker.saveSimulationCsv(selectedFile,page.exportCsv(),true) ? "CSV를 저장했습니다." : page.client.errorText
    }
    component Info: Label { Layout.fillWidth:true; wrapMode:Text.Wrap; color:page.theme.ink }
    component CopyInfo: CopyResultLabel { Layout.fillWidth:true; wrapMode:Text.Wrap; color:page.theme.ink }
    component Command: StudioAction { theme: page.theme }
    component Title: Info { font.weight: Font.DemiBold; font.pixelSize: page.theme.body + 2 }
    component FilterField: StudioField {
        width: Math.round(138 * page.theme.textScale)
        Accessible.name: placeholderText
        onAccepted: page.doSearch()
    }
    tools: Column {
        width: parent.width
        spacing: 4
        Flow {
            width: parent.width
            spacing: 4
            StudioField {
                id: search
                objectName: "nuclideQuery"
                width: Math.round(194 * page.theme.textScale)
                text: "C-14"
                placeholderText: "탄소, C-14, ¹⁴₆C, Tc-99m"
                Accessible.name: "핵종 검색"
                onAccepted: page.doSearch()
            }
            Command { objectName: "nuclideSearch"; text: "찾기"; mark: "search"; primary: true; onClicked: page.doSearch() }
            ComboBox {id:states; Accessible.name:"핵종 선택"; width:Math.round(128*page.theme.textScale);objectName:"nuclideStates";model:page.snapshot.ids || []
                currentIndex:model.indexOf(page.nucleus.id || "");displayText:page.nucleus.id || "핵종 선택"
                onActivated:function(i){page.client.request(Object.assign({},page.filter,{selected:model[i]}))}
            }
            Command {
                visible: page.proMode
                text: "검색 조건"
                selected: page.showFilters
                onClicked: page.showFilters = !page.showFilters
            }
            Command {
                objectName: "nuclideChartLoad"
                text: page.showingChart ? "원자핵 보기" : "핵종도 열기"
                mark: page.showingChart ? "nucleus" : "table"
                onClicked: {
                    if (page.cells.length) page.chartRequested = !page.showingChart
                    else page.client.request({operation:"nuclide_chart"})
                }
            }
            Command {
                objectName: "nucleus3d"; mark: "cube"
                text: page.spatial ? "평면 보기" : "3D 핵 보기"
                visible: !!page.nucleus.id && !page.showingChart
                enabled: hasQuick3D
                onClicked: { page.spatial = !page.spatial; page.workspaceEdited() }
            }
            Command {visible:!!page.nucleus.id;objectName:"nuclideDecay";text:"반감기 실험";enabled:page.nucleus.half_life_s>0 || !!page.nucleus.stable
                onClicked:page.decayRequested(page.nucleus.id,page.nucleus.stable ? null : page.nucleus.half_life_s,page.nucleus.atom_u)}
        }
        Flow {
            width: parent.width
            spacing: 4
            visible: page.showFilters && page.proMode
            FilterField {id:mass;placeholderText:"질량수 A";width:Math.round(92*page.theme.textScale);validator:IntValidator{bottom:1;top:300}}
            FilterField {id:neutrons;placeholderText:"중성자 N";width:Math.round(92*page.theme.textScale);validator:IntValidator{bottom:0;top:300}}
            FilterField {id:minSeconds;placeholderText:"최소 반감기 (s)"}
            FilterField {id:maxSeconds;placeholderText:"최대 반감기 (s)"}
            ComboBox {id:decayMode;Accessible.name:"붕괴 종류";model:["모든 붕괴","A","B-","B+","EC","IT","SF","p","n"]}
        }
    }
    viewport: ColumnLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 0
        Label {
            visible: !page.showingChart && !page.nucleus.id
            Layout.fillWidth: true
            Layout.fillHeight: true
            verticalAlignment: Text.AlignVCenter
            horizontalAlignment: Text.AlignHCenter
            color: page.theme.mutedInk
            text: "원소나 핵종을 입력하고 찾기를 누르세요."
            wrapMode: Text.Wrap
        }
        NuclideChart {
            id: chart
            theme: page.theme
            objectName: "nuclideChart"
            visible: page.showingChart
            Layout.fillWidth: true
            Layout.fillHeight: true
            mode:page.proMode ? chartMode.currentIndex : 0;cells:page.cells;selected:page.nucleus; reaction:page.reaction
            onInspected:function(n,z){search.text="";page.filter={operation:"nuclide",query:"",n:n,z:z};page.client.request(page.filter)}
        }
        Item {
            visible: !page.showingChart && !!page.nucleus.id
            Layout.fillWidth: true
            Layout.fillHeight: true
            Canvas {
                id:slice;readonly property color surface:page.theme.canvas;onSurfaceChanged:requestPaint();anchors.fill:parent;visible:!page.spatial || !hasQuick3D
                property var dots:[]
                onVisibleChanged:requestPaint()
                onWidthChanged:requestPaint()
                onHeightChanged:requestPaint()
                onPaint:{
                    const g=getContext("2d");g.fillStyle=page.theme.canvas;g.fillRect(0,0,width,height)
                    const a=page.nucleus.a||0,z=page.nucleus.z||0,rr=Math.min(height,width)*0.4
                    const radius=rr/(Math.sqrt(a||1)+0.5)*0.87,points=[]
                    for(let i=0;i<a;i++){
                        const theta=i*2.399963,r=a===1 ? 0 : (rr-radius*0.6)*Math.sqrt((i+0.5)/a)
                        const x=width/2+r*Math.cos(theta),y=height/2+r*Math.sin(theta)
                        const proton=Math.floor((i+1)*z/a)>Math.floor(i*z/a)
                        g.fillStyle=proton ? "#ed8d78" : "#72b8ec";g.beginPath();g.arc(x,y,radius,0,2*Math.PI);g.fill()
                        if (radius >= page.theme.body) {
                            g.fillStyle = "#202020"
                            g.font = page.theme.body + "px '" + page.theme.uiFont + "'"
                            g.textAlign = "center"
                            g.fillText(proton ? "p" : "n", x, y + page.theme.body * 0.35)
                        }
                        points.push([x,y,radius,proton])
                    }
                    dots=points
                }
                MouseArea {anchors.fill:parent;onClicked:function(m){const p=slice.dots.find(p=>Math.hypot(m.x-p[0],m.y-p[1])<p[2]);if(p)page.picked=p[3]?"proton":"neutron"}}
            }
            Loader {id:space;anchors.fill:parent;active:false; visible:page.spatial
                // Keep the loaded View3D registered until window teardown.
                source:"qrc:/qt/qml/ChemLab/ui/NucleusView.qml"
                onLoaded:{item.sceneColor=Qt.binding(()=>page.theme.canvas);item.antialias=Qt.binding(()=>page.theme.antialias3D);item.protons=Qt.binding(()=>page.nucleus.z || 0);item.neutrons=Qt.binding(()=>page.nucleus.n || 0)}
            }
            Connections {target:space.item;ignoreUnknownSignals:true;function onPicked(particle){page.picked=particle}}
        }
        Flow {
            Layout.fillWidth: true
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            spacing: 4
            visible: page.showingChart || (!!page.nucleus.id && page.spatial)
            ComboBox {id:chartMode;objectName:"nuclideChartMode";Accessible.name:"핵종도 표시 기준";visible:page.showingChart && page.proMode;width:Math.round(210*page.theme.textScale);model:["안정성·붕괴","반감기 (로그)","결합 에너지","자연 존재비","질량수","자료 상태","핵자당 결합 에너지 곡선"]}
            Command { objectName: "chartJump"; visible: page.showingChart; enabled: !!page.nucleus.id; text: "선택 위치로"; onClicked: chart.jump() }
            Command { objectName: "chartReset"; visible: page.showingChart; text: "범위 초기화"; mark: "fit"; onClicked: chart.reset() }
            Command { objectName: "nucleusFit"; text: "화면 맞춤"; mark: "fit"; visible: !page.showingChart; onClicked: if (space.item) space.item.fit() }
            Command { objectName: "nucleusReset"; text: "시점 초기화"; visible: !page.showingChart; onClicked: if (space.item) { space.item.reset(); page.picked = "" } }
        }
        CopyInfo {visible:page.showingChart;Layout.margins:12;text:chart.energyPlot ? "가로 질량수 A · 세로 핵자당 결합 에너지(MeV). 점 하나는 바닥상태 한 핵종입니다." :
            "가로 중성자 수 N · 세로 양성자 수 Z. 가는 선은 마법수입니다. 칸을 누르면 같은 위치의 준위를 목록에서 선택할 수 있습니다. 휠로 확대하고 끌어서 이동하세요.\n"
            +["노랑: 안정 · 파랑: β⁻ · 분홍: β⁺/전자 포획 · 초록: α · 회색: 기타/미상",
              "파랑에서 노랑으로 갈수록 긴 반감기(초, 로그 눈금). 회색은 수치 없음.",
              "파랑에서 노랑으로 갈수록 큰 에너지(0~9 MeV/핵자). 회색은 자료 없음.",
              "파랑에서 노랑으로 갈수록 높은 존재비(0~100%). 회색은 자료 없음.",
              "파랑에서 노랑으로 갈수록 큰 질량수(1~295).","초록: 평가 질량 · 주황: 계통 추정 · 회색: 자료 없음"][chart.mode]}
        CopyInfo {visible:!!page.nucleus.id && !page.showingChart;Layout.margins:12;text:"주황은 양성자, 파랑은 중성자입니다. 위치와 크기는 개념도입니다. 핵자는 양자 상태를 이루며 표시된 점에 고정되어 있지 않습니다."}
    }
    inspector: ColumnLayout {
        Layout.fillWidth: true
        spacing: 8
        RowLayout {
            visible: !!page.nucleus.id
            Label {text:page.theme.nuclide(page.nucleus);color:page.theme.accent;font.bold:true;font.pixelSize:page.theme.heading+5}
            Label {text:page.nucleus.state === "m" ? "준안정 상태" : page.nucleus.state || "";color:page.theme.mutedInk}
        }
        CopyInfo {visible:!!page.nucleus.id;font.bold:true
            text:(page.nucleus.korean || "")+" "+(page.nucleus.id || "")+"   양성자 "+(page.nucleus.z ?? "")+" · 중성자 "+(page.nucleus.n ?? "")+" · 질량수 "+(page.nucleus.a ?? "")+" · 핵전하 +"+(page.nucleus.z ?? "")+"e"}
        CopyInfo {visible:!!page.nucleus.id
            text:"반감기 "+page.half(page.nucleus)+(page.proMode ? "    스핀·패리티 "+(page.nucleus.spin || "자료 없음")+"    평가표의 붕괴·존재비(%) "+(page.nucleus.branches || "자료 없음") : "")}
        Flow {
            Layout.fillWidth: true
            visible: !!page.nucleus.id
            spacing: 4
            WorkbenchButton {text:"비교에 고정";enabled:!!page.nucleus.id;onClicked:{page.comparison=page.nucleus;page.workspaceEdited()}}
            WorkbenchButton {text:"비교 CSV";visible:page.proMode;enabled:!!page.nucleus.id;onClicked:csv.open()}
            WorkbenchButton {visible:page.proMode;text:"양성자 속 보기";onClicked:page.particleRequested("proton")}
            WorkbenchButton {visible:page.proMode;text:"중성자 속 보기";enabled:page.nucleus.n>0;onClicked:page.particleRequested("neutron")}
        }
        WorkbenchButton {visible:page.proMode && !!page.picked;text:(page.picked==="proton" ? "선택한 양성자" : "선택한 중성자")+"의 쿼크 보기";onClicked:page.particleRequested(page.picked)}
        CopyInfo {visible:!!page.comparison.id
            text:"비교 기준 "+(page.comparison.id || "")+"    Z="+page.comparison.z+"    N="+page.comparison.n+"    반감기 "+page.half(page.comparison)+"    핵자당 결합 에너지 ≈ "+page.fmt(page.comparison.binding_per_a)+" MeV"}
        Flow {
            Layout.fillWidth:true
            visible:(page.snapshot.daughters || []).length>0; spacing:5
            Repeater {
                model:page.snapshot.daughters || []
                WorkbenchButton {
                    required property var modelData
                    text:modelData.evaluated+" · "+modelData.symbol+"-"+modelData.a+" · "+modelData.emission
                    onClicked:page.openElement(modelData.symbol,modelData.a)
                    ToolTip.visible:hovered
                    ToolTip.text:"양성자 수 변화 "+modelData.dz+" · 중성자 수 변화 "+modelData.dn+" · 딸핵의 바닥상태 자료 열기"
                }
            }
        }
        CopyInfo {visible:(page.snapshot.daughters || []).length>0;text:"딸핵은 첫 전이 직후의 원소와 질량수입니다. 들뜬 준위와 후속 입자 방출은 별도입니다. B+는 양전자 방출과 전자 포획의 합입니다. 분기 뒤 ?는 미관측, =?는 세기 미상입니다."}
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: page.theme.rule }
        Title { text: "핵반응 실험" }
        ComboBox {id:reactionChoice;Layout.fillWidth:true;Accessible.name:"핵반응 예제";objectName:"nuclearReactionChoice";model:["탄소-14 β⁻","나트륨-22 β⁺","베릴륨-7 전자 포획","테크네튬-99m 전이","베릴륨-8 알파 붕괴","별의 pp 연쇄 1단계","별의 pp 연쇄 2단계","별의 pp 연쇄 3단계","중수소 생성"]}
        WorkbenchButton {objectName:"nuclearReactionRun";text:"보존량 확인";onClicked:page.client.request({operation:"nuclide_reaction",example:["c14","na22","be7","tc99m","alpha","pp1","pp2","pp3","capture"][reactionChoice.currentIndex]})}
        CopyInfo {visible:!!page.reaction.example;text:(page.reaction.starts || []).join(" + ")+" → "+(page.reaction.ends || []).join(" + ")+"\n"+(page.reaction.explanation||"")+"\n전하(e), 바리온수, 전자 렙톤수 순서: ("+(page.reaction.initial||[]).join(", ")+") → ("+(page.reaction.final||[]).join(", ")+"). 핵의 바리온수는 핵자 수와 같습니다.\n맨핵 기준 Q ≈ "+page.fmt(page.reaction.q_mev,5)+" MeV. Q는 반응 전후 정지 에너지 차이입니다. 반응 확률과 선택 규칙은 별도로 다뤄야 합니다."}
        WorkbenchButton {visible:page.proMode && (page.reaction.example==="c14" || page.reaction.example==="na22")
            text:"쿼크 수준의 붕괴 도표";onClicked:page.diagramRequested(page.reaction.example==="c14" ? "beta" : "betaplus")}
        WorkbenchButton {visible:!!page.reaction.ends && page.reaction.ends[0].includes("-");text:"생성 핵종 탐색";onClicked:{search.text=page.reaction.ends[0];page.filter={operation:"nuclide",query:search.text};page.client.request(page.filter)}}
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: page.theme.rule }
        Title { text: "핵종 자료" }
        CopyInfo {visible:!!page.nucleus.id;text:"구형 핵 반지름 ≈ "+page.fmt(page.nucleus.radius_fm,3)+" fm (1.2 × A⅓). 가벼운 핵에서는 특히 거친 근사입니다."}
        CopyInfo {visible:page.proMode && !!page.nucleus.id
            text:"중성 원자 질량 "+page.fmt(page.nucleus.atom_u,12)+" u   질량 초과 "+page.fmt(page.nucleus.mass_excess_kev,8)+" ± "+page.fmt(page.nucleus.mass_sigma_kev)+" keV"+(page.nucleus.mass_estimated ? " (계통 추정)" : "")
                 +"\n전자 결합 에너지 보정 후 핵질량 ≈ "+page.fmt(page.nucleus.nucleus_u,9)+" u   질량 결손 ≈ "+page.fmt(page.nucleus.defect_u)+" u"
                 +"\n결합 에너지 ≈ "+page.fmt(page.nucleus.binding_mev)+" MeV   핵자당 ≈ "+page.fmt(page.nucleus.binding_per_a)+" MeV   구형 평균 밀도 ≈ "+page.fmt(page.nucleus.density_kg_m3,3)+" kg/m³"
                 +"\n준위 "+page.nucleus.state+"    들뜸 에너지 "+(typeof page.nucleus.excitation_kev === "number" ? page.fmt(page.nucleus.excitation_kev)+"\u00a0keV" : "자료 없음")
                 +"\n#은 계통 추정, ?는 미확정, IS는 동위원소 존재비입니다."}
        Info {visible:page.proMode;text:"핵 껍질 모형에서는 양성자와 중성자가 각각 양자화된 준위를 채웁니다. 2, 8, 20, 28, 50, 82, 126 등에서 껍질 닫힘이 관측되며, 마법수만으로 안정성이 보장되지는 않습니다. 스핀은 각운동량이고 패리티는 공간 반전에 대한 상태의 대칭성입니다. 원자의 전자 껍질과는 다른 준위입니다."}
        Info {text:"동위원소는 양성자 수가 같고 중성자 수가 다릅니다. 동중핵은 질량수가 같고, 동중성자핵은 중성자 수가 같습니다. 이성질핵은 양성자와 중성자 수가 같은 다른 에너지 상태입니다."}
        Info {text:"별에서는 양자 터널링으로 양전하 사이의 장벽을 통과할 수 있습니다. 온도가 높을수록 충분한 상대 에너지를 가진 핵의 비율이 커집니다. pp I과 CNO 순환은 모두 수소를 헬륨으로 바꾸며, CNO 순환에서는 탄소·질소·산소 핵이 촉매 역할을 합니다. 무거운 핵의 분열과 가벼운 핵의 융합은 생성물의 결합이 더 강하면 에너지를 놓아줍니다."}
        Info {text:"자료: NUBASE2020 · F. G. Kondev 외, Chinese Physics C 45, 030001 (2021), CC BY 3.0. 상수: CODATA 2022."}
    }
}
