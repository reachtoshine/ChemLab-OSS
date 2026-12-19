import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "LearningCatalog.mjs" as Catalog

Item {
    id: hub
    objectName: "learningHub"
    required property var host
    required property var theme
    required property bool proMode
    signal modeRequested()
    property string section: ""
    property var shownLesson: null
    property var openArticle: null
    property var pendingRoute: null
    property var activeLesson: null
    property string message: ""
    property int tourStep: -1
    property bool cleanupCompleted: false
    readonly property bool observed: stepComplete()
    property bool minimized: false
    property var originalView: ({})
    property var focusControl: null
    readonly property var tourTitles: ["분자 편집 열기","에탄올 불러오기","분자식 확인","구조 자동 정렬","3D 구조 생성","모형 회전","원자 사이 거리","분자 정보 읽기","다른 실험 둘러보기"]
    readonly property var hints: ["분자 편집을 열어 그리기 공간을 확인하세요.","탄소 두 개와 산소 하나를 가진 에탄올을 불러오세요.","분석을 눌러 분자식 C₂H₆O를 확인하세요.","구조 정렬을 실행해 2D 배치를 정리하세요.","3D 생성을 눌러 수소까지 포함한 모형을 만드세요.","분자 위를 마우스로 끌어 다른 방향에서 보세요.","화면 속 서로 다른 원자 두 개를 클릭하고 측정값과 단위를 읽으세요.","2D 편집기로 돌아가 속성에서 분자식과 분자량을 읽으세요.","프로 모드에서는 여러 배치의 에너지나 입자 도표까지 탐구할 수 있습니다."]
    readonly property var controlIds: ["tabEditorButton","importSmilesButton","analyzeStructureButton","cleanupStructureButton","generateConformerButton","conformerMouseArea","conformerAtomChooser","closeConformerButton",""]
    function showPage(name) {
        message = ""; pendingRoute = null; section = name; textQuery.text = ""; topic.currentIndex = 0
        shownLesson = null; openArticle = null; panel.open()
        if (name !== "welcome") Qt.callLater(function() {
            if (textQuery.visible) textQuery.forceActiveFocus()
        })
    }
    function openWelcome() { showPage("welcome") }
    function openSearch() { showPage("search") }
    function openGallery() { showPage("gallery") }
    function openHelp(term) {
        showPage("help")
        if (term) textQuery.text = term
    }
    function launchTour() {
        if (learningLauncher.launch("tour","")) { host.finishWelcome(); panel.close() }
        else { showPage("welcome"); message = "체험 창을 열 수 없습니다. 실행 파일 위치를 확인하세요." }
    }
    function requestRoute(route) {
        if (route.pro && !proMode) { pendingRoute=route; return }
        follow(route)
    }
    function follow(route) {
        pendingRoute=null
        if (route.target==="article") { section="help"; openArticle=Catalog.article(route.value); return }
        if (route.target==="lesson") { openGallery(); shownLesson=Catalog.findLesson(route.value); return }
        if (route.target==="launch") {
            if (learningLauncher.launch("lesson",route.value)) panel.close()
            else message="실험 창을 열 수 없습니다. 실행 파일 위치를 확인하세요."
            return
        }
        if (route.target==="resumeLesson") { panel.close(); runLesson(route.value); return }
        panel.close(); host.goLearningTarget(route.target,route.value)
    }
    function startLesson(id) {
        const l=Catalog.findLesson(id)
        if (!l) { openGallery(); message="등록되지 않은 실험입니다."; return }
        if (l.pro && !proMode) {
            showPage("gallery"); shownLesson=l; pendingRoute={target:"resumeLesson",value:id}; return
        }
        runLesson(id)
    }
    function runLesson(id) {
        minimized=false; activeLesson=Catalog.findLesson(id); host.goLearningTarget(activeLesson.target,activeLesson.value)
    }
    function findControl(item,name) {
        if (!item || !name) return null
        if (item.objectName===name) return item
        const children=item.children || []
        for (let i=0;i<children.length;i++) {
            const match=findControl(children[i],name)
            if (match) return match
        }
        return null
    }
    function setStep(n) {
        cleanupCompleted=false; minimized=false
        if (n===5) originalView=host.tourEditor.viewState()
        tourStep=n
        if (n===1 || n===2 || n===7) host.tourEditor.dockTab=0
        focusControl=findControl(n===0 ? host.contentItem : host.tourEditor,controlIds[n])
        if (n===6 && geometryModel.valid) geometryModel.measurementMode="distance"
    }
    function startTour() {
        activeLesson=null; host.openHome(); setStep(0)
    }
    function endTour(done) {
        if (done) learningLauncher.finishTour()
        tourStep=-1; focusControl=null; host.tourEditor.closeViewer()
    }
    function stepComplete() {
        switch(tourStep) {
        case 0: return !host.homeVisible && host.tourIndex===0
        case 1: {
            const atoms=moleculeModel.atoms, bonds=moleculeModel.bonds
            const oxygen=atoms.find(a=>a.element==="O")
            return atoms.length===3 && atoms.filter(a=>a.element==="C").length===2 &&
                !!oxygen && atoms.every(a=>a.charge===0 && !a.isotope) && bonds.length===2 &&
                bonds.every(b=>b.order===1) && bonds.filter(b=>b.from===oxygen.id || b.to===oxygen.id).length===1
        }
        case 2: return chemistry.formula==="C2H6O"
        case 3: return cleanupCompleted
        case 4: return geometryModel.valid && host.tourEditor.viewerOpen
        case 5: {
            const v=host.tourEditor.viewState()
            return typeof v.yaw==="number" && (Math.abs(v.yaw-originalView.yaw)>0.1 || Math.abs(v.pitch-originalView.pitch)>0.1)
        }
        case 6: return geometryModel.measurementMode==="distance" && !!geometryModel.measurement.valid
        case 7: return !host.tourEditor.viewerOpen && !!chemistry.formula
        case 8: return true
        default: return false
        }
    }
    function act() {
        const editor=host.tourEditor
        switch(tourStep) {
        case 0: host.goLearningTarget("editor",""); break
        case 1: host.goLearningTarget("molecule","CCO"); break
        case 2: if (focusControl && focusControl.enabled) focusControl.clicked(); break
        case 3: editor.startCleanup(false); break
        case 4: if (hasQuick3D) editor.startGeometry(false); break
        case 7: editor.closeViewer(); focusControl=findControl(editor,"editorResults"); break
        }
    }
    Connections { target:depictionChemistry
        function onResultChanged() {
            if (hub.tourStep===3 && Object.keys(depictionChemistry.depictionResult).length>0) hub.cleanupCompleted=true
        }
    }
    component Command: StudioAction { theme:hub.theme }
    component Reading: Label {
        color:hub.theme.ink; wrapMode:Text.WordWrap; font.pixelSize:hub.theme.body
        Layout.fillWidth:true
    }
    Popup {
        id:panel; objectName:"learningDialog"; parent:Overlay.overlay
        anchors.centerIn:parent; modal:true; focus:true; padding:16
        width:Math.min(parent.width-32,hub.section==="welcome" ? 520 : hub.section==="gallery" ? 810 : 690)
        height:Math.min(parent.height-36,hub.section==="welcome" ? panelBody.implicitHeight+32 : 624)
        onClosed: { if (hub.section==="welcome") hub.host.finishWelcome() }
        background:Rectangle { radius:hub.theme.radius; color:hub.theme.panel; border.color:hub.theme.rule }
        ColumnLayout {
            id:panelBody;anchors.fill:parent; spacing:12
            RowLayout {
                Layout.fillWidth:true
                Label { text:({welcome:"첫 분자 그리기",search:"전체 검색",gallery:"학습 실험",help:"과학 도움말"})[hub.section] || ""; color:hub.theme.ink; font.pixelSize:hub.theme.body+4; font.weight:Font.DemiBold; Layout.fillWidth:true }
                Command {visible:hub.section==="help";text:"사용법 따라 하기";mark:"pointer";onClicked:hub.launchTour()}
                Command {text:"닫기"; Accessible.name:"학습 창 닫기";onClicked:panel.close()}
            }
            Rectangle {Layout.fillWidth:true;implicitHeight:1;color:hub.theme.rule}
            RowLayout {
                visible:hub.section==="welcome";Layout.fillWidth:true;spacing:16
                HomePage.ExperimentPreview {theme:hub.theme;lessonId:"groups";Layout.preferredWidth:142;Layout.preferredHeight:76}
                Reading {text:"별도 실습 프로젝트에서 에탄올을 그리고 구조를 정렬한 뒤 3D 모형을 살펴봅니다."}
            }
            RowLayout {
                visible:hub.section==="welcome"
                Layout.fillWidth:true
                Item {Layout.fillWidth:true}
                Command {objectName:"welcomeSkip";text:"바로 시작";onClicked:panel.close()}
                Command {objectName:"startGuidedTour";primary:true;text:"1분 체험";onClicked:hub.launchTour()}
            }
            RowLayout {
                visible:hub.section!=="welcome" && !hub.shownLesson && !hub.openArticle; Layout.fillWidth:true
                StudioField {id:textQuery; objectName:"learningQuery"; Layout.fillWidth:true; placeholderText:hub.section==="search" ? "기능, 물질, 핵종, 학습 실험 찾기" : "이름 또는 주제로 찾기"; Accessible.name:placeholderText
                    selectByMouse:true
                    background:Rectangle {
                        color:hub.theme.canvas;radius:3
                        border.width:textQuery.activeFocus ? 2 : 1
                        border.color:textQuery.activeFocus ? hub.theme.accent : hub.theme.studioColors.control_border
                    }
                    onAccepted: {if (results.count) hub.choose(results.model[Math.max(0,results.currentIndex)])}
                    Keys.onDownPressed: {results.currentIndex=Math.min(results.count-1,results.currentIndex+1)}
                    Keys.onUpPressed: {results.currentIndex=Math.max(0,results.currentIndex-1)}
                }
                ComboBox {id:topic;Layout.preferredWidth:Math.ceil(125*hub.theme.textScale);visible:hub.section==="gallery";model:["전체","화학","화학 반응","원자핵","입자물리"];Accessible.name:"실험 분야"}
            }
            ListView {
                id:results; objectName:"learningResults"; clip:true; Layout.fillWidth:true; Layout.fillHeight:true
                visible:hub.section!=="welcome" && !hub.shownLesson && !hub.openArticle
                model: hub.section==="search" ? Catalog.search(textQuery.text) :
                   hub.section==="gallery" ? Catalog.gallery(textQuery.text,topic.currentText) :
                   hub.section==="help" ? Catalog.helpRows(textQuery.text) : []
                onModelChanged: { currentIndex=count ? 0 : -1; positionViewAtBeginning() }
                ScrollBar.vertical:ScrollBar {}
                delegate:ItemDelegate {
                    required property var modelData
                    required property int index
                    width:ListView.view.width-12;highlighted:ListView.isCurrentItem
                    id: entry
                    text:modelData.title; Accessible.name:text+" "+modelData.category
                    readonly property var lesson:hub.section==="gallery" ? Catalog.findLesson(modelData.value) : null
                    hoverEnabled:true;leftPadding:10;rightPadding:10;topPadding:6;bottomPadding:6
                    contentItem: RowLayout {
                        spacing:12
                        HomePage.ExperimentPreview {
                            visible:!!entry.lesson;theme:hub.theme;lessonId:entry.lesson?.id || ""
                            Layout.preferredWidth:146;Layout.preferredHeight:64
                        }
                        ColumnLayout {
                            Layout.fillWidth:true;Layout.minimumWidth:0;spacing:4
                            Label {Layout.fillWidth:true;text:entry.text;textFormat:Text.PlainText;wrapMode:Text.Wrap;color:hub.theme.ink;font.weight:entry.lesson ? Font.DemiBold : Font.Normal}
                            Label {
                                Layout.fillWidth:true;visible:!!entry.lesson;text:entry.lesson?.question || ""
                                font.pixelSize:hub.theme.small;color:hub.theme.mutedInk;wrapMode:Text.Wrap
                            }
                        }
                        Label {
                            color:hub.theme.mutedInk; font.pixelSize:hub.theme.small
                            text:entry.modelData.category+(entry.modelData.pro ? " · 심화" : "")
                        }
                    }
                    background:Rectangle {
                        color:entry.down ? hub.theme.studioColors.pressed : entry.highlighted ? hub.theme.studioColors.selected : entry.hovered ? hub.theme.hoverSurface : "transparent"
                        radius:3;border.width:entry.visualFocus ? 2 : 0;border.color:hub.theme.accent
                    }
                    onClicked: {results.currentIndex=index; hub.choose(modelData)}
                }
                Label { anchors.centerIn:parent;visible:!results.count;color:hub.theme.mutedInk;text:"일치하는 항목이 없습니다." }
            }
            ScrollView {
                id:detail
                visible:!!hub.shownLesson || !!hub.openArticle;Layout.fillWidth:true;Layout.fillHeight:true
                contentWidth:availableWidth;clip:true
                onVisibleChanged:if (visible && contentItem) contentItem.contentY=0
                ColumnLayout {
                    width:detail.availableWidth-12;spacing:12
                    RowLayout {
                        Layout.fillWidth:true;spacing:16
                        HomePage.ExperimentPreview {
                            visible:!!hub.shownLesson;theme:hub.theme;lessonId:hub.shownLesson?.id || ""
                            Layout.preferredWidth:180;Layout.preferredHeight:92
                        }
                        ColumnLayout {
                            Layout.fillWidth:true;spacing:6
                            Reading {text:hub.shownLesson?.title || hub.openArticle?.title || "";font.weight:Font.DemiBold;font.pixelSize:hub.theme.body+3}
                            Reading {visible:!!hub.shownLesson;text:hub.shownLesson ? hub.shownLesson.subject+" · "+hub.shownLesson.minutes+"분 · "+(hub.shownLesson.pro?"프로":"기본 / 탐구")+" · "+hub.shownLesson.standard : "";color:hub.theme.mutedInk}
                        }
                    }
                    Repeater {
                        model:hub.shownLesson ? [["탐구 질문",hub.shownLesson.question],["실험 방법",hub.shownLesson.task],
                            ["결과 해석",hub.shownLesson.interpretation],["모형의 범위",hub.shownLesson.limit],["자료",hub.shownLesson.source]] : []
                        RowLayout {
                            id:part
                            required property var modelData
                            Layout.fillWidth:true;spacing:16
                            Label {text:part.modelData[0];Layout.alignment:Qt.AlignTop;Layout.preferredWidth:hub.theme.body*6;color:hub.theme.mutedInk}
                            Reading {text:part.modelData[1]}
                        }
                    }
                    Reading {visible:!!hub.openArticle;text:hub.openArticle?.body || ""}
                }
            }
            RowLayout {
                visible:!!hub.shownLesson || !!hub.openArticle;Layout.fillWidth:true
                Command {text:"목록";mark:"collapse";onClicked:{hub.shownLesson=null;hub.openArticle=null;hub.pendingRoute=null;textQuery.forceActiveFocus()}}
                Item {Layout.fillWidth:true}
                Command {visible:!!hub.shownLesson && !hub.pendingRoute;primary:true;text:"새 프로젝트로 실험";objectName:"openExperiment";onClicked:hub.requestRoute({target:"launch",value:hub.shownLesson.id,pro:hub.shownLesson.pro})}
            }
            Reading {visible:!!hub.pendingRoute;text:"이 항목은 프로 모드에서 사용할 수 있습니다.";color:hub.theme.warning}
            RowLayout {visible:!!hub.pendingRoute
                Command {primary:true;objectName:"learningConfirmPro";text:"프로 모드로 열기";onClicked:{const r=hub.pendingRoute;hub.modeRequested();hub.follow(r)}}
                Command {text:"취소";onClicked:hub.pendingRoute=null}
            }
            Reading {visible:!!hub.message;text:hub.message;color:hub.theme.warning}
        }
    }
    function choose(row) {
        if (!row) return
        if (section==="gallery") {shownLesson=Catalog.findLesson(row.value);return}
        requestRoute(row)
    }
    Rectangle {
        parent: hub.focusControl || hub
        visible: hub.tourStep>=0 && !!hub.focusControl && !hub.minimized
        anchors.fill:parent; color:"transparent";border.width:2;border.color:hub.theme.accent;radius:4;z:100
    }
    Rectangle {
        id:coach; objectName:"learningCoach";parent:Overlay.overlay;z:1
        visible:!panel.visible && (hub.tourStep>=0 || !!hub.activeLesson)
        x:64
        y:hub.tourStep===3 ? 96 : parent.height-height-40
        width:Math.min(parent.width-88,hub.minimized ? 360 : 500);height:Math.min(parent.height-120,coachBody.implicitHeight+24)
        color:hub.theme.panel;border.color:hub.theme.rule;radius:hub.theme.radius
        Rectangle {height:2;width:parent.width*(hub.activeLesson ? 1 : (hub.tourStep+1)/hub.tourTitles.length);color:hub.theme.accent}
        ColumnLayout {
            id:coachBody; anchors.left:parent.left;anchors.right:parent.right;anchors.top:parent.top;anchors.margins:12;spacing:6
            RowLayout {
                Layout.fillWidth:true
                Reading {text:hub.activeLesson ? hub.activeLesson.title : (hub.tourStep+1)+" / "+hub.tourTitles.length+"   "+(hub.tourTitles[hub.tourStep] || "");font.bold:true}
                Command {objectName:"tourMinimize";text:hub.minimized ? "계속" : "접기";onClicked:hub.minimized=!hub.minimized}
                Command {text:"종료";onClicked:{if (hub.activeLesson) hub.activeLesson=null;else hub.endTour(false)}}
            }
            Reading {visible:!hub.minimized;text:hub.activeLesson ? hub.activeLesson.task : hub.hints[hub.tourStep] || ""}
            Reading {visible:!hub.minimized && hub.tourStep>=0 && (chemistry.busy || depictionChemistry.busy || chemistry.errorText || depictionChemistry.errorText || (hub.tourStep===4 && !hasQuick3D))
                text:chemistry.busy || depictionChemistry.busy ? "계산 중…" : chemistry.errorText || depictionChemistry.errorText || "이 환경에서는 3D를 사용할 수 없습니다. 이 단계를 건너뛸 수 있습니다."}
            Flow {
                visible:!hub.minimized && hub.tourStep>=0 && hub.tourStep<8;Layout.fillWidth:true;spacing:3
                Command {text:"이전";enabled:hub.tourStep>0;onClicked:hub.setStep(hub.tourStep-1)}
                Command {primary:!hub.observed;objectName:"tourAction";text:["편집기 열기","에탄올 입력","분석","자동 정렬","3D 생성","","","정보 보기"][hub.tourStep] || "";visible:text.length>0;enabled:!chemistry.busy && !depictionChemistry.busy && (hub.tourStep!==4 || hasQuick3D);onClicked:hub.act()}
                Command {primary:hub.observed;objectName:"nextTourStep";text:"다음";enabled:hub.observed;onClicked:hub.setStep(hub.tourStep+1)}
                Command {text:"건너뛰기";onClicked:hub.setStep(hub.tourStep+1)}
                Command {text:"처음부터";onClicked:{hub.host.tourEditor.closeViewer();hub.startTour()}}
            }
            Flow {visible:!hub.minimized && hub.tourStep===8;Layout.fillWidth:true;spacing:3
                Command {text:"화학 반응 실험하기";onClicked:{hub.endTour(true);hub.host.goLearningTarget("preset","water-formation")}}
                Command {text:"탄소-14 붕괴 살펴보기";onClicked:{hub.endTour(true);hub.host.goLearningTarget("decay","C-14")}}
                Command {text:"직접 분자 그리기";onClicked:{hub.endTour(true);hub.host.goLearningTarget("editor","")}}
                Command {primary:true;objectName:"tourFinish";text:"마침";onClicked:hub.endTour(true)}
            }
            Command {visible:!hub.minimized && !!hub.activeLesson;text:"질문과 해석";onClicked:{hub.openGallery();hub.shownLesson=hub.activeLesson}}
        }
    }
}
