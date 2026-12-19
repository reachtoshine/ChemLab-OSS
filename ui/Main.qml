import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Qt.labs.settings as Local
import ChemLab

ApplicationWindow {
    id: root
    width: 1180; height: 720
    minimumWidth: 920; minimumHeight: 560
    visible: true
    title: project.projectTitle + (project.dirty ? " *" : "") + " | ChemLab"
    property bool closeConfirmed: false
    property bool homeVisible: true
    property bool projectList: false
    readonly property bool proMode: learningLauncher.startupKind ? learningPro : preferences.pro
    property bool learningPro: false
    property alias tourEditor: editorPage
    readonly property int tourIndex: workspaceTabs.currentIndex
    readonly property int shownTab: workspaceTabs.currentIndex === 4 && !proMode ? 2 : workspaceTabs.currentIndex
    SystemPalette { id:systemColors }
    readonly property bool editing: !homeVisible && shownTab === 0
    readonly property bool editing2D: editing && !editorPage.viewerOpen
    readonly property bool hiddenAdvancedWork: !homeVisible && !proMode &&
        (workspaceTabs.currentIndex===4 || (shownTab===3 && explorationPage.mode===2) ||
         (shownTab===5 && physicsPage.activeSection!==physicsPage.section) ||
         (shownTab===0 && ensembleModel.rows.length>0))
    readonly property ChemTheme theme: ChemTheme {
        studio: true
        light: preferences.appearance === 1 || (preferences.appearance === 2 && systemColors.window.hslLightness>0.5); highContrast: preferences.contrast
        textScale: preferences.textPercent / 100; pro: root.proMode
        antialias3D: preferences.antialias3D
        timeUnit: preferences.chartMinutes ? "min" : "s"; precision: preferences.precision; chartGrid: preferences.chartGrid
        representation: preferences.representation; atomNumbers: preferences.atomNumbers; nanometres: preferences.nanometres
        onlineLookup: preferences.onlineLookup; dense: preferences.dense
        reducedMotion: preferences.reducedMotion
    }
    color: theme.canvas
    font.family: theme.uiFont; font.pixelSize: theme.body
    palette.window: theme.graphite; palette.windowText: theme.ink
    palette.base:theme.panel; palette.alternateBase:theme.panelRaised
    palette.text:theme.ink; palette.placeholderText:theme.mutedInk
    palette.button:theme.panelRaised;palette.buttonText:theme.ink
    palette.highlight:theme.accent;palette.highlightedText:theme.accentInk
    palette.dark:theme.mutedInk;palette.mid:theme.studioColors.control_border;palette.toolTipBase:theme.panel;palette.toolTipText:theme.ink
    Local.Settings {
        id: preferences; category: "Interface"
        property bool pro:false
        property bool onboardingDone:false
        property int appearance:0
        property int textPercent:100
        property bool contrast:false
        property bool reducedMotion:false
        property bool antialias3D:false
        property bool compactNav:true
        property bool compactEditorNav:true
        property bool dense:false
        property int startup:0
        property bool homeRecents:true
        property bool onlineLookup:true
        property int representation:0
        property bool atomNumbers:false
        property bool chartMinutes:false
        property bool chartGrid:true
        property bool nanometres:false
        property int precision:4
        property bool inspector:true
        property int inspectorWidth:300
        property int normalWidth:1180
        property int normalHeight:720
        property int normalX:-1
        property int normalY:-1
        property bool maximized:false
    }
    function resetPreferences() {
        setPro(false); preferences.appearance=0; preferences.textPercent=100
        preferences.contrast=false;preferences.reducedMotion=false;preferences.antialias3D=false
        preferences.compactNav=true;preferences.compactEditorNav=true;preferences.dense=false;preferences.inspector=true;preferences.inspectorWidth=300
        preferences.representation=0;preferences.atomNumbers=false;preferences.nanometres=false
        preferences.chartMinutes=false;preferences.chartGrid=true;preferences.precision=4
        preferences.startup=0;preferences.homeRecents=true;preferences.onlineLookup=true
    }
    function finishWelcome() { preferences.onboardingDone = true }
    function openHome() { projectList=false; homeVisible=true }
    function openWorkspace(i) {
        if (!Number.isInteger(i) || i<0 || i>5) return
        if (i===4 && !proMode) return
        homeVisible=false
        workspaceTabs.currentIndex=i
    }
    function setPro(on) {
        if (learningLauncher.startupKind) learningPro=!!on
        else preferences.pro=!!on
    }
    function goLearningTarget(key,value) {
        const v=value===undefined ? "" : String(value)
        if (!theme.available(key)) return
        switch(key) {
        case "home": openHome(); break
        case "projects": projectList=true;homeVisible=true;break
        case "molecule":
            openWorkspace(0); editorPage.closeViewer(); editorPage.pendingSmiles=v;editorPage.requestAction("import");break
        case "editor": openWorkspace(0);editorPage.closeViewer();break
        case "smiles": openWorkspace(1);break
        case "reaction": openWorkspace(2);break
        case "preset":openWorkspace(2);reactionWorkspace.openPreset(v);break
        case "mechanism":openWorkspace(4);break
        case "library":
            openWorkspace(3); explorationPage.setMode(0)
            if (v.trim()) { explorationPage.query=v; explorationPage.searchLibrary() }
            break
        case "isomers":openWorkspace(3);explorationPage.setMode(1);explorationPage.carbons=Number(v)||4;explorationPage.listIsomers();break
        case "assessment":openWorkspace(3);explorationPage.setMode(2);break
        case "nuclide":openWorkspace(5);physicsPage.openElement(v||"C-14",0);break
        case "decay":openWorkspace(5);physicsPage.openDecay(v||"C-14");break
        case "chain":openWorkspace(5);physicsPage.openChain(v);break
        case "particle":openWorkspace(5);physicsPage.openParticle(v||"p");break
        case "diagram":openWorkspace(5);physicsPage.openDiagram(v||"beta");break
        case "ensemble":case "sampling":openWorkspace(0);editorPage.closeViewer();editorPage.openAdvanced(key);break
        case "settings":settingsDialog.open();break
        }
    }
    function rememberWindow() {
        preferences.maximized = visibility === Window.Maximized
        if (visibility === Window.Windowed) {
            preferences.normalWidth=width;preferences.normalHeight=height
            preferences.normalX=x;preferences.normalY=y
        }
    }
    Component.onCompleted: {
        width=Math.max(minimumWidth,Math.min(Screen.desktopAvailableWidth,preferences.normalWidth))
        height=Math.max(minimumHeight,Math.min(Screen.desktopAvailableHeight,preferences.normalHeight))
        if (preferences.normalX>=0 && preferences.normalX+180<Screen.desktopAvailableWidth &&
            preferences.normalY>=0 && preferences.normalY+80<Screen.desktopAvailableHeight) {
            x=preferences.normalX;y=preferences.normalY
        }
        if (preferences.maximized) showMaximized()
        Qt.callLater(function() {
            learningPro=preferences.pro
            if (learningLauncher.startupKind === "tour") learning.startTour()
            else if (learningLauncher.startupKind === "lesson") learning.startLesson(learningLauncher.startupId)
            else if (!Qt.application.arguments.some(a=>a.toLowerCase().endsWith(".chemlab"))) {
                if (preferences.startup>0) openWorkspace([0,0,2,5][preferences.startup] ?? 0)
                if (!preferences.onboardingDone) learning.openWelcome()
            }
        })
    }
    onClosing:function(close) {
        rememberWindow()
        if (!closeConfirmed && (project.dirty || projectStore.busy || chemistry.busy)) {
            close.accepted=false
            if (moleculeModel.dirty && !projectStore.busy) root.openWorkspace(0)
            project.request("exit")
        }
    }
    component MenuCommand: ToolButton {
        id: command
        hoverEnabled:true;focusPolicy:Qt.StrongFocus
        leftPadding:8;rightPadding:8;topPadding:4;bottomPadding:4
        Accessible.name:text
        background:Rectangle {
            radius:root.theme.radius
            color:command.down || command.hovered ? root.theme.panelRaised : "transparent"
            border.color:command.visualFocus ? root.theme.accent : "transparent"
        }
        contentItem:Label {
            text:command.text;color:command.hovered || command.visualFocus ? root.theme.ink : root.theme.mutedInk
            font:command.font;horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter
        }
    }
    header: Rectangle {
        height:shellSearch.implicitHeight + 10
        color:theme.graphite
        Rectangle {anchors.bottom:parent.bottom;width:parent.width;height:1;color:theme.rule}
        RowLayout {
            anchors.fill:parent;anchors.leftMargin:12;anchors.rightMargin:12;spacing:4
            Image { source:"qrc:/qt/qml/ChemLab/ui/ChemLabMark.svg";Layout.preferredWidth:24;Layout.preferredHeight:24;sourceSize.width:64;sourceSize.height:64 }
            MenuCommand {
                id:files;objectName:"projectMenuButton";text:"파일";onClicked:fileMenu.popup()
                Menu {id:fileMenu; y:files.height
                    MenuItem {text:"새 프로젝트    Ctrl+N";onTriggered:project.request("new")}
                    MenuItem {text:"열기…    Ctrl+O";onTriggered:project.chooseFile()}
                    MenuItem {text:"저장    Ctrl+S";onTriggered:project.save(false)}
                    MenuItem {text:"다른 이름으로 저장…    Ctrl+Shift+S";onTriggered:project.save(true)}
                    MenuItem {text:"복제본 만들기…";onTriggered:project.save(true)}
                    MenuItem {text:"파일 이름 변경…";enabled:!!projectStore.fileUrl.toString();onTriggered:{newName.text=project.projectTitle;renameDialog.open()}}
                    MenuItem {text:"분자 구조 내보내기…    Ctrl+E";enabled:!editorPage.viewerOpen && !moleculeModel.empty;onTriggered:editorPage.exportMolfile()}
                    MenuSeparator {}
                    MenuItem {text:"프로젝트 정보 · 분석 기록";onTriggered:project.openHistory()}
                }
            }
            MenuCommand {id:ed;text:"편집";onClicked:editMenu.popup()
                Menu {id:editMenu;y:ed.height
                    MenuItem {text:"실행 취소    Ctrl+Z";enabled:root.editing2D && moleculeModel.canUndo;onTriggered:moleculeModel.undo()}
                    MenuItem {text:"다시 실행    Ctrl+Y";enabled:root.editing2D && moleculeModel.canRedo;onTriggered:moleculeModel.redo()}
                    MenuItem {text:"구조 자동 정렬";enabled:root.editing2D && !moleculeModel.empty && !chemistry.busy && !depictionChemistry.busy;onTriggered:editorPage.startCleanup(false)}
                }
            }
            MenuCommand {id:viewMenuButton;text:"보기";onClicked:viewMenu.popup()
                Menu {id:viewMenu;y:viewMenuButton.height
                    MenuItem {text:"탐색 메뉴 접기";checkable:true;checked:root.editing ? preferences.compactEditorNav : preferences.compactNav;onTriggered:root.editing ? preferences.compactEditorNav=checked : preferences.compactNav=checked}
                    MenuItem {text:"분자 정보 패널";enabled:root.editing2D;checkable:true;checked:preferences.inspector;onTriggered:preferences.inspector=checked}
                    MenuItem {text:"환경 설정…    Ctrl+,";onTriggered:settingsDialog.open()}
                }
            }
            MenuCommand {id:toolsButton;text:"도구";onClicked:toolsMenu.popup()
                Menu {id:toolsMenu;y:toolsButton.height
                    MenuItem {text:"전체 검색    Ctrl+K";onTriggered:learning.openSearch()}
                    MenuItem {text:"학습 실험";onTriggered:learning.openGallery()}
                    MenuItem {text:"분석 기록";onTriggered:project.openHistory()}
                }
            }
            MenuCommand {id:helpButton;text:"도움말";onClicked:helpMenu.popup()
                Menu {id:helpMenu;y:helpButton.height
                    MenuItem {text:"과학 도움말    F1";onTriggered:learning.openHelp()}
                    MenuItem {text:"사용법 따라 하기";onTriggered:learning.launchTour()}
                    MenuItem {text:"ChemLab 정보";onTriggered:aboutDialog.open()}
                }
            }
            Item {Layout.fillWidth:true}

            MenuCommand {visible:root.width>=1120 && project.dirty;text:"저장";enabled:!projectStore.busy && !chemistry.busy;onClicked:project.save(false)}
            EditorAction {
                id:shellSearch
                mark:"search";objectName:"shellSearch";text:"검색  Ctrl+K"
                onClicked:learning.openSearch()
                Accessible.name:"전체 검색"
                background: Rectangle {
                    radius:theme.radius
                    color:shellSearch.down ? theme.studioColors.pressed : shellSearch.hovered ? theme.hoverSurface : theme.panel
                    border.width:shellSearch.visualFocus ? 2 : 0
                    border.color:theme.accent
                }
            }
            AbstractButton {
                id: modeSwitch; objectName:"physicsPro"; text:root.proMode ? "프로 모드" : "기본 모드"
                hoverEnabled:true
                Layout.leftMargin:4
                padding:3
                implicitWidth:2 * Math.max(38, Math.ceil(modeMetrics.advanceWidth("프로")) + 16) + 2 * padding
                implicitHeight:shellSearch.implicitHeight
                FontMetrics { id:modeMetrics; font:modeSwitch.font }
                Accessible.name:text+" 전환";ToolTip.visible:hovered;ToolTip.text:"기본·프로 모드 전환"
                onClicked:root.setPro(!root.proMode)
                background:Rectangle {
                    color:"transparent"
                    radius:theme.radius
                    border.width:modeSwitch.visualFocus ? 2 : 0
                    border.color:theme.accent
                }
                contentItem:Row {
                    spacing:0
                    Repeater {
                        model:["기본","프로"]
                        Rectangle {
                            required property string modelData
                            required property int index
                            readonly property bool active:(index===1)===root.proMode
                            objectName:index === 0 ? "basicModeSegment" : "proModeSegment"
                            width:modeSwitch.availableWidth / 2
                            height:modeSwitch.availableHeight
                            radius:theme.radius-1
                            color:active ? theme.studioColors.selected
                                         : modeSwitch.hovered ? theme.hoverSurface : "transparent"
                            Label {
                                anchors.fill:parent
                                horizontalAlignment:Text.AlignHCenter
                                verticalAlignment:Text.AlignVCenter
                                text:modelData
                                color:parent.active ? (theme.light ? theme.ink : theme.accent) : theme.mutedInk
                                font.weight:parent.active ? Font.DemiBold : Font.Normal
                            }
                        }
                    }
                }
            }
            EditorAction {mark:"settings";objectName:"shellSettings";text:"설정";onlyIcon:true;onClicked:settingsDialog.open()}
        }
    }

    footer: Rectangle {
        id: statusLine
        height:Math.max(23,theme.small+10);color:theme.graphite
        Rectangle {width:parent.width;height:1;color:theme.rule}
        RowLayout {
            anchors.fill:parent;anchors.leftMargin:12;anchors.rightMargin:12;spacing:12
            Label {
                text:projectStore.busy ? "프로젝트 처리 중…" : chemistry.busy || depictionChemistry.busy ? "계산 중…" : project.dirty ? "저장되지 않은 변경 사항" : "준비"
                color:chemistry.busy || depictionChemistry.busy ? theme.accent : theme.mutedInk;font.pixelSize:theme.small
            }
            MenuCommand {
                objectName:"showAdvancedWork"
                visible:root.hiddenAdvancedWork; text:"저장된 심화 작업 보기"
                font.pixelSize:theme.small; topPadding:1;bottomPadding:1
                onClicked:root.setPro(true)
            }
            Item {Layout.fillWidth:true}
            Label {
                visible:root.editing2D
                text:"선택 "+editorPage.selectionCount
                color:theme.mutedInk;font.pixelSize:theme.small
            }
            Label {
                visible:!root.homeVisible && root.shownTab===3 && !!explorationPage.result.status
                Layout.maximumWidth:root.width * 0.36;elide:Text.ElideRight
                text:visible ? explorationPage.statusText(explorationPage.result) : "";color:theme.mutedInk;font.pixelSize:theme.small
            }
            Label {text:project.projectTitle;Layout.maximumWidth:200;elide:Text.ElideMiddle;color:theme.mutedInk;font.pixelSize:theme.small}
        }
    }
    RowLayout {
        anchors.fill:parent;spacing:0;enabled:!projectStore.busy
        Rectangle {
            id:rail
            readonly property bool compact:root.editing ? preferences.compactEditorNav : preferences.compactNav
            Layout.fillHeight:true;Layout.preferredWidth:compact ? 48 : 54 + Math.ceil(85 * theme.textScale)
            color:theme.graphite
            Rectangle {anchors.right:parent.right;height:parent.height;width:1;color:theme.rule}
            ColumnLayout {
                anchors.fill:parent;anchors.margins:5;spacing:2
                component Nav: ShellNavItem { theme:root.theme; compact:rail.compact }
                Nav {text:"홈";glyph:"home";checked:homeVisible&&!projectList;objectName:"navHome";onClicked:root.openHome()}
                Rectangle {Layout.fillWidth:true;implicitHeight:1;color:theme.rule}
                Nav {text:"분자 편집";glyph:"hexagon";objectName:"tabEditorButton";checked:!homeVisible&&shownTab===0;onClicked:root.openWorkspace(0)}
                Nav {text:"SMILES 입력";glyph:"list";objectName:"tabSmilesButton";checked:!homeVisible&&shownTab===1;onClicked:root.openWorkspace(1)}
                Nav {text:"물질 탐색";glyph:"search";objectName:"tabExplorationButton";checked:!homeVisible&&shownTab===3;onClicked:root.openWorkspace(3)}
                Nav {text:"화학 반응";glyph:"reaction";objectName:"tabReactionButton";checked:!homeVisible&&shownTab===2;onClicked:root.openWorkspace(2)}
                Nav {text:"반응 단계";glyph:"mechanism";objectName:"tabMechanismButton";visible:theme.available("mechanism");checked:!homeVisible&&shownTab===4;onClicked:root.openWorkspace(4)}
                Rectangle {Layout.fillWidth:true;implicitHeight:1;color:theme.rule}
                Nav {text:"원자핵";glyph:"nucleus";objectName:"tabPhysicsButton";checked:!homeVisible&&shownTab===5&&physicsPage.activeSection!==2;onClicked:{root.openWorkspace(5);physicsPage.navigate(0)}}
                Nav {text:"입자물리";glyph:"particle";visible:theme.available("particles");checked:!homeVisible&&shownTab===5&&physicsPage.activeSection===2;onClicked:{root.openWorkspace(5);physicsPage.navigate(2)}}
                Rectangle {Layout.fillWidth:true;implicitHeight:1;color:theme.rule}
                Nav {text:"학습 실험";glyph:"lesson";objectName:"navGallery";onClicked:learning.openGallery()}
                Nav {text:"내 프로젝트";glyph:"projects";objectName:"navProjects";checked:homeVisible&&projectList;onClicked:{projectList=true;homeVisible=true}}
                Item {Layout.fillHeight:true}
                Nav {objectName:"editorNavToggle";text:rail.compact?"메뉴 펼치기":"메뉴 접기";glyph:rail.compact?"expand":"collapse";onClicked:root.editing ? preferences.compactEditorNav=!preferences.compactEditorNav : preferences.compactNav=!preferences.compactNav}
            }
        }
        ColumnLayout {
            Layout.fillWidth:true; Layout.fillHeight:true;spacing:0
            HomePage {
                visible:homeVisible;Layout.fillWidth:true;Layout.fillHeight:true;theme:root.theme
                projects:projectStore;session:project;projectsOnly:projectList;showRecent:preferences.homeRecents || projectList
                onNavigate:i=>root.openWorkspace(i)
                onGalleryRequested:learning.openGallery()
                onLessonRequested:id=>learning.follow({target:"lesson",value:id})
                onTourRequested:learning.launchTour()
            }
            StackLayout {
                id:workspaceStack;currentIndex:shownTab
                visible:!homeVisible;Layout.fillWidth:true;Layout.fillHeight:true
                EditorPage {
                    id:editorPage;theme:root.theme;documentTitle:project.projectTitle;onToggleInspector:preferences.inspector=!preferences.inspector;canRecord:project.runs.length<32
                    inspectorShown:preferences.inspector || learning.tourStep>=0;inspectorWidth:preferences.inspectorWidth
                    onInspectorResized:w=>preferences.inspectorWidth=w
                    onIsotopesRequested:function(symbol,mass){root.openWorkspace(5);physicsPage.openElement(symbol,mass)}
                    onCompoundSearchRequested:{root.openWorkspace(3);explorationPage.setMode(0);explorationPage.searchEditor()}
                    onExitRequested:{root.closeConfirmed=true;root.close()}
                }
                SmilesInputPage {
                    id:smilesWorkspace;theme:root.theme;canRecord:project.runs.length<32
                    onAnalysisStarted: editorPage.closeViewer()
                }
                ReactionWorkspace {id:reactionWorkspace;theme:root.theme;onEdited:project.changed();onEditorRequested:root.openWorkspace(0)}
                ExplorationPage {
                    id:explorationPage;theme:root.theme;onWorkspaceEdited:project.changed()
                    onRequestImport:function(smiles){
                        if (chemistry.busy || !editorPage.canRecord) return
                        root.openWorkspace(0); editorPage.closeViewer();editorPage.pendingSmiles=smiles;editorPage.requestAction("import")
                    }
                }
                Loader {
                    id: mechanismPage
                    active: false
                    readonly property bool requested: !root.homeVisible && root.shownTab === 4
                    property var pendingState: ({})
                    onRequestedChanged: if (requested) active = true
                    function captureState() { return item ? item.captureState() : pendingState }
                    function restoreState(saved) {
                        if (item) item.restoreState(saved)
                        else pendingState = saved
                    }
                    onLoaded: {
                        item.restoreState(pendingState)
                        pendingState = {}
                    }
                    sourceComponent: MechanismPage { theme:root.theme; onWorkspaceEdited:project.changed() }
                }
                PhysicsWorkspace {
                    id:physicsPage;pro:root.proMode;theme:root.theme
                    onProRequested:root.setPro(true)
                    onWorkspaceEdited:project.changed();onEditorRequested:root.openWorkspace(0)
                }
            }
        }
    }
    QtObject {id:workspaceTabs;objectName:"workspaceTabState";property int currentIndex:0}
    Item {
        objectName:"workspaceTabs";visible:false
        property alias currentIndex:workspaceTabs.currentIndex
    }
    ProjectWorkspace {
        id:project;theme:root.theme;physics:physicsPage;exploration:explorationPage;mechanism:mechanismPage
        reactionPage:reactionWorkspace;editor:editorPage;tabs:workspaceTabs;smilesPage:smilesWorkspace
        onOpenedOrCreated:root.homeVisible=false
        onExitRequested:{root.closeConfirmed=true;root.close()}
    }
    LearningHub {
        id:learning;anchors.fill:parent;z:20;host:root;theme:root.theme;proMode:root.proMode
        onModeRequested:root.setPro(true)
    }
    component PreferenceChoice: ComboBox {
        id: field
        Layout.preferredWidth:settingsDialog.fieldWidth
        implicitHeight:Math.max(root.theme.controlHeight, root.theme.body+18)
        background:Rectangle {
            color:field.down ? root.theme.studioColors.pressed : field.hovered ? root.theme.hoverSurface : root.theme.canvas
            border.width:field.visualFocus ? 2 : 1
            border.color:field.visualFocus ? root.theme.accent : root.theme.studioColors.control_border
            radius:3
        }
    }
    component PreferenceFlag: CheckBox {
        id: flag
        padding:0;spacing:10
        Layout.fillWidth:true
        implicitHeight:Math.max(root.theme.controlHeight, implicitContentHeight+8)
        indicator:Rectangle {
            width:18;height:18;y:Math.round((flag.height-height)/2)
            radius:3;color:flag.checked ? root.theme.accent : root.theme.canvas
            border.width:flag.visualFocus ? 2 : 1
            border.color:flag.visualFocus ? root.theme.ink : flag.checked || flag.hovered ? root.theme.accent : root.theme.studioColors.control_border
            Rectangle {visible:flag.checked; x:3;y:9;width:6;height:2;rotation:45;color:root.theme.accentInk}
            Rectangle {visible:flag.checked; x:6;y:8;width:10;height:2;rotation:-45;color:root.theme.accentInk}
        }
        contentItem:Label {
            leftPadding:flag.indicator.width+flag.spacing
            text:flag.text;wrapMode:Text.Wrap;verticalAlignment:Text.AlignVCenter;color:root.theme.ink
        }
    }
    Dialog {
        id:settingsDialog;objectName:"settingsDialog";modal:true;anchors.centerIn:Overlay.overlay
        title:"환경 설정";width:Math.min(620,root.width-32);height:Math.min(470 + 10 * (theme.body - 13),root.height-40)
        padding:16
        background:Rectangle { color:theme.panel; border.color:theme.rule; radius:theme.radius }
        header:RowLayout {
            Label {text:settingsDialog.title;Layout.fillWidth:true;Layout.leftMargin:16;font.weight:Font.DemiBold;font.pixelSize:theme.body+3}
            StudioAction {theme:root.theme;text:"닫기";Layout.margins:8;onClicked:settingsDialog.close()}
        }
        readonly property int fieldWidth:Math.ceil(220 * Math.max(1,theme.textScale))
        onOpened:settingsTabs.currentIndex=0
        contentItem:ColumnLayout {
            spacing:12
            TabBar {
                id:settingsTabs;objectName:"settingsCategories";Layout.fillWidth:true
                onCurrentIndexChanged: if (settingsScroll && settingsScroll.contentItem) settingsScroll.contentItem.contentY=0
                WorkspaceTab {text:"화면"} WorkspaceTab {text:"과학 그림"} WorkspaceTab {text:"작업 공간"}
            }
            ScrollView {
                id:settingsScroll;clip:true;contentWidth:availableWidth;Layout.fillWidth:true;Layout.fillHeight:true
                ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
                ColumnLayout {
                    width:settingsScroll.availableWidth-14;spacing:8
                    ColumnLayout {Layout.fillWidth:true;visible:settingsTabs.currentIndex===0;spacing:6

                        RowLayout {
                            Label {text:"테마";Layout.fillWidth:true}
                            PreferenceChoice {objectName:"themeChoice";Accessible.name:"테마";model:["어두운 테마","밝은 테마","Windows 테마 따르기"];currentIndex:preferences.appearance;onActivated:i=>preferences.appearance=i}
                        }
                        RowLayout {
                            Label {text:"글자 크기";Layout.fillWidth:true}
                            SpinBox {objectName:"textScale";Accessible.name:"글자 크기 (%)";Layout.preferredWidth:settingsDialog.fieldWidth; textFromValue:value=>value+" %";from:85;to:140;stepSize:5;value:preferences.textPercent;onValueModified:preferences.textPercent=value}
                        }
                        PreferenceFlag {objectName:"highContrast";text:"테두리 대비 높이기";checked:preferences.contrast;onClicked:preferences.contrast=checked}
                        PreferenceFlag {objectName:"reduceMotion";text:"화면 전환 효과 줄이기";checked:preferences.reducedMotion;onClicked:preferences.reducedMotion=checked}
                        PreferenceFlag {objectName:"quality3D";text:"3D 윤곽 부드럽게 (그래픽 부하 증가)";checked:preferences.antialias3D;onClicked:preferences.antialias3D=checked}
                        PreferenceFlag {text:"좁은 간격으로 표시";checked:preferences.dense;onClicked:preferences.dense=checked}
                    }
                    ColumnLayout {Layout.fillWidth:true;visible:settingsTabs.currentIndex===1;spacing:6
                        RowLayout {
                            Label {text:"새 3D 구조";Layout.fillWidth:true}
                            PreferenceChoice {Accessible.name:"새 3D 구조";model:["공과 막대","공간 채움","와이어프레임"];currentIndex:preferences.representation;onActivated:i=>preferences.representation=i}
                        }
                        PreferenceFlag {text:"새 3D 구조에 원자 번호 표시";checked:preferences.atomNumbers;onClicked:preferences.atomNumbers=checked}
                        RowLayout {
                            Label {text:"거리 측정 단위";Layout.fillWidth:true}
                            PreferenceChoice {Accessible.name:"거리 측정 단위";model:["Å · 옹스트롬","nm · 나노미터"];currentIndex:preferences.nanometres ? 1 : 0;onActivated:i=>preferences.nanometres=i===1}
                        }
                        RowLayout {
                            Label {text:"농도 차트 시간 단위";Layout.fillWidth:true}
                            PreferenceChoice {Accessible.name:"농도 차트 시간 단위";model:["초 (s)","분 (min)"];currentIndex:preferences.chartMinutes ? 1 : 0;onActivated:i=>preferences.chartMinutes=i===1}
                        }
                        RowLayout {
                            Label {text:"농도 차트 유효 숫자";Layout.fillWidth:true}
                            SpinBox {Accessible.name:"농도 차트 유효 숫자";Layout.preferredWidth:settingsDialog.fieldWidth;from:3;to:6;value:preferences.precision;onValueModified:preferences.precision=value}
                        }
                        PreferenceFlag {text:"농도 차트 눈금선 표시";checked:preferences.chartGrid;onClicked:preferences.chartGrid=checked}
                    }
                    ColumnLayout {Layout.fillWidth:true;visible:settingsTabs.currentIndex===2;spacing:6
                        PreferenceFlag {text:"프로 모드 사용";checked:root.proMode;onClicked:root.setPro(checked)}
                        Label {text:"프로 모드는 무료입니다. 계산 결과를 유지하면서 심화 도구를 표시합니다.";wrapMode:Text.Wrap;Layout.fillWidth:true;color:theme.mutedInk}
                        PreferenceFlag {text:"탐색 메뉴를 아이콘으로 표시";checked:rail.compact;onClicked:{preferences.compactNav=checked;preferences.compactEditorNav=checked}}
                        RowLayout {
                            Label {text:"시작 화면";Layout.fillWidth:true}
                            PreferenceChoice {Accessible.name:"시작 화면";model:["홈","분자 편집","화학 반응","원자핵"];currentIndex:preferences.startup;onActivated:i=>preferences.startup=i}
                        }
                        PreferenceFlag {text:"홈에 최근 프로젝트 표시";checked:preferences.homeRecents;onClicked:preferences.homeRecents=checked}
                        PreferenceFlag {text:"PubChem 물질 검색 허용 (인터넷 미연결 시 로컬 검색)";checked:preferences.onlineLookup;onClicked:preferences.onlineLookup=checked}
                        RowLayout {
                            StudioAction {theme:root.theme;framed:true;text:"사용법 다시 체험";onClicked:{settingsDialog.close();learning.launchTour()}}
                            StudioAction {theme:root.theme;framed:true;text:"설정 초기화…";onClicked:resetDialog.open()}
                        }
                    }
                }
            }
        }
    }
    Dialog {
        id:resetDialog;title:"환경 설정을 기본값으로 되돌릴까요?";modal:true;anchors.centerIn:Overlay.overlay
        width:380;standardButtons:Dialog.Yes|Dialog.Cancel
        contentItem:Label {text:"현재 프로젝트와 최근 파일 목록은 유지됩니다.";wrapMode:Text.Wrap}
        onAccepted:root.resetPreferences()
    }
    Dialog {
        id:aboutDialog;implicitWidth:420;width:420;title:"ChemLab 정보";modal:true;anchors.centerIn:Overlay.overlay;standardButtons:Dialog.Close
        contentItem:RowLayout {
            Image {source:"qrc:/qt/qml/ChemLab/ui/ChemLabMark.svg";sourceSize.width:60;sourceSize.height:60}
            Label {text:"ChemLab "+Qt.application.version+"\n분자 · 원자핵 · 입자 학습 작업 공간\n자료  NUBASE2020 · PDG 2025"}
        }
    }
    Dialog {
        id:renameDialog;implicitWidth:400;width:400;title:"프로젝트 파일 이름 변경";modal:true;anchors.centerIn:Overlay.overlay;standardButtons:Dialog.Ok|Dialog.Cancel
        contentItem:TextField {id:newName;maximumLength:200;Accessible.name:"새 파일 이름";selectByMouse:true}
        onAccepted:projectStore.renameCurrent(newName.text)
    }
    Shortcut {sequence:"Ctrl+Shift+S";enabled:!projectStore.busy&&!chemistry.busy;onActivated:project.save(true)}
    Shortcut {sequence:"Ctrl+S";enabled:!projectStore.busy&&!chemistry.busy;onActivated:project.save(false)}
    Shortcut {sequence:"Ctrl+O";enabled:!projectStore.busy&&!chemistry.busy;onActivated:project.chooseFile()}
    Shortcut {sequence:"Ctrl+N";enabled:!projectStore.busy&&!chemistry.busy;onActivated:project.request("new")}
    Shortcut {sequence:"Ctrl+K";onActivated:learning.openSearch()}
    Shortcut {sequence:"Ctrl+,";onActivated:settingsDialog.open()}
    Shortcut {sequence:"F1";onActivated:learning.openHelp()}
    Shortcut {sequence:"Ctrl+E";enabled:root.editing2D&&!moleculeModel.empty;onActivated:editorPage.exportMolfile()}
}

