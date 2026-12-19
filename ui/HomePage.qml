import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "LabIcons.mjs" as Icons
import "LearningCatalog.mjs" as Catalog

ScrollView {
    id: page
    required property QtObject theme
    required property var projects
    required property var session
    property bool projectsOnly: false
    property bool showRecent: true
    signal navigate(int index)
    signal galleryRequested()
    signal lessonRequested(string lessonId)
    signal tourRequested()
    objectName: "productHome"
    clip: true
    contentWidth: availableWidth
    // The drawings are structural formulae for the catalog inputs, not measured geometries.
    component ExperimentPreview: Rectangle {
        id: preview
        required property QtObject theme
        required property string lessonId
        color:theme.canvas
        implicitWidth:128; implicitHeight:60
        readonly property var diagram: ({
            water:["M40 36L52 26M68 26L80 36", [["O",60,19],["H",32,42],["H",88,42]]],
            methane:["M60 18V21M51 33L36 41M73 31L73 34M79 32L78 37M85 33L83 40",
                      [["H",60,10],["C",60,30],["H",28,45],["H",94,39],["H",64,52]],"M61 38L60 44L67 43Z"],
            ammonia:["M51 26L36 37M73 25L73 28M79 27L78 32M85 29L83 36",
                      [["N",60,22],["H",28,42],["H",94,36],["H",64,50]],"M61 31L59 41L67 40Z"],
            groups:["M17 38L47 21L69 34", [["OH",84,38]]],
            alkanes:["M12 36L28 26L44 36L60 26M72 39L88 29L104 39M88 29V11", []],
            conformers:["M15 38L45 21L75 38L105 21", []]
        })[lessonId]
        readonly property string notation: ({
            isomer:"CH₃CH₂OH\nCH₃OCH₃", balance:"2H₂ + O₂ → 2H₂O", yield:"3 mol H₂\n1 mol O₂",
            neutral:"H⁺ + OH⁻ → H₂O", gas:"PV = nRT", rate:"A → B", temperature:"k(T)",
            equilibrium:"A ⇌ B", intermediate:"A → I → P", isotopes:"¹²C    ¹⁴C",
            decay:"¹⁴C    ½ → ¼", "random-decay":"¹⁴C", binding:"⁴He", sun:"¹H → … → ⁴He",
            chain:"³²Si → ³²P → ³²S", leptons:"e⁻    μ⁻", quarks:"p   uud\nn   udd", beta:"β⁻    W⁻"
        })[lessonId] || ""
        Item {
            visible:!!preview.diagram
            anchors.centerIn:parent
            width:Math.min(parent.width, parent.height*2);height:width/2
            Image {
                anchors.fill:parent
                sourceSize:Qt.size(Math.ceil(width*Screen.devicePixelRatio),Math.ceil(height*Screen.devicePixelRatio))
                source:{
                    const d = preview.diagram
                    if (!d) return ""
                    const svg = '<svg xmlns="http://www.w3.org/2000/svg" width="120" height="60" viewBox="0 0 120 60">'
                        + '<path fill="none" stroke="' + preview.theme.ink + '" stroke-width="1.8" stroke-linecap="round" d="' + d[0] + '"/>'
                        + (d[2] ? '<path fill="' + preview.theme.ink + '" d="' + d[2] + '"/>' : '') + '</svg>'
                    return "data:image/svg+xml;charset=utf-8,"+encodeURIComponent(svg)
                }
            }
            Repeater {
                model:preview.diagram?.[1] || []
                Label {
                    required property var modelData
                    x:parent.width*modelData[1]/120-width/2;y:parent.height*modelData[2]/60-height/2
                    text:modelData[0];font.pixelSize:Math.round(parent.width/8)
                    font.weight:Font.DemiBold
                    color:text.startsWith("O") ? preview.theme.error : text==="N" ? preview.theme.plotBlue : preview.theme.ink
                }
            }
        }
        Label {
            anchors.fill:parent;anchors.margins:5
            text:preview.notation;color:preview.theme.ink
            horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter
            font.pixelSize:Math.min(22, Math.round(parent.height/3.5))
            fontSizeMode:Text.Fit;minimumPixelSize:11
        }
    }
    component Section: Label {
        color:page.theme.ink
        font.weight:Font.DemiBold
        font.pixelSize:page.theme.body+2
    }
    component Action: StudioAction { theme:page.theme }
    component Route: ItemDelegate {
        id: route
        required property string glyph
        Layout.fillWidth:true
        padding:8;hoverEnabled:true
        Accessible.name:text
        contentItem:RowLayout {
            spacing:12
            Image {
                Layout.preferredWidth:18; Layout.preferredHeight:18
                sourceSize:Qt.size(36,36)
                source:Icons.source(route.glyph,page.theme.mutedInk)
            }
            Label {text:route.text;Layout.fillWidth:true;color:page.theme.ink;wrapMode:Text.Wrap}
        }
        background:Rectangle {
            radius:3
            color:route.down ? page.theme.studioColors.pressed : route.hovered ? page.theme.hoverSurface : "transparent"
            border.width:route.visualFocus ? 2 : 0;border.color:page.theme.accent
        }
    }
    ColumnLayout {
        width:Math.min(1120,page.availableWidth-48)
        x:Math.floor((page.availableWidth-width)/2)
        spacing:16
        Item {Layout.preferredHeight:page.theme.margin}
        RowLayout {
            Layout.fillWidth:true;spacing:8
            Label {
                text:page.projectsOnly ? "내 프로젝트" : "작업 시작"
                Layout.fillWidth:true
                font.pixelSize:page.theme.heading;font.weight:Font.DemiBold;color:page.theme.ink
            }
            Action {objectName:"homeOpen";mark:"folder";text:"프로젝트 열기…";framed:true;onClicked:page.session.chooseFile()}
            Action {objectName:"homeNew";mark:"newDoc";text:"새 프로젝트";primary:true;onClicked:page.session.request("new")}
        }
        Rectangle {Layout.fillWidth:true;implicitHeight:1;color:page.theme.rule}
        RowLayout {
            Layout.fillWidth:true;spacing:20
            ColumnLayout {
                Layout.fillWidth:true;Layout.minimumWidth:0;Layout.alignment:Qt.AlignTop;spacing:10
                RowLayout {
                    visible:!page.projectsOnly
                    Layout.fillWidth:true
                    Section {text:"학습 실험";Layout.fillWidth:true}
                    Action {objectName:"homeGallery";mark:"lesson";text:"전체 실험";onClicked:page.galleryRequested()}
                }
                RowLayout {
                    visible:!page.projectsOnly
                    Layout.fillWidth:true;spacing:12
                    Repeater {
                        model:["water","balance",page.theme.pro ? "intermediate" : "isotopes"]
                        ItemDelegate {
                            id:lesson
                            required property string modelData
                            readonly property var info:Catalog.findLesson(modelData)
                            objectName:"homeLesson_"+modelData
                            Layout.fillWidth:true;Layout.fillHeight:true;Layout.minimumWidth:0;Layout.preferredWidth:1
                            text:info.title;Accessible.name:text+" · "+info.subject
                            hoverEnabled:true;padding:8
                            background:Rectangle {
                                color:lesson.down ? page.theme.studioColors.pressed : lesson.hovered ? page.theme.hoverSurface : page.theme.panel
                                border.width:lesson.visualFocus ? 2 : 0;border.color:page.theme.accent;radius:3
                            }
                            contentItem:ColumnLayout {
                                spacing:6
                                ExperimentPreview {theme:page.theme;lessonId:lesson.modelData;Layout.fillWidth:true;Layout.minimumWidth:0;Layout.preferredHeight:92}
                                Label {text:lesson.text;Layout.fillWidth:true;Layout.minimumWidth:0;wrapMode:Text.Wrap;font.weight:Font.DemiBold;color:page.theme.ink}
                                Label {
                                    text:lesson.info.subject+" · "+lesson.info.minutes+"분"+(lesson.info.pro ? " · 프로" : "")
                                    Layout.fillWidth:true;Layout.minimumWidth:0;wrapMode:Text.Wrap;color:page.theme.mutedInk;font.pixelSize:page.theme.small
                                }
                            }
                            onClicked:page.lessonRequested(modelData)
                        }
                    }
                }
                RowLayout {
                    visible:page.showRecent;Layout.fillWidth:true;Layout.topMargin:page.projectsOnly ? 0 : 12
                    Section {text:"최근 프로젝트";Layout.fillWidth:true}
                    Action {
                        text:"최근 작업 이어가기";visible:page.projects.recentEntries.length>0
                        enabled:visible && page.projects.recentEntries[0].exists
                        onClicked:page.session.request("open",page.projects.recentEntries[0].url)
                    }
                }
                Label {
                    visible:page.showRecent&&!page.projects.recentEntries.length
                    text:"최근 프로젝트가 없습니다. 새로 시작하거나 .chemlab 파일을 여세요."
                    color:page.theme.mutedInk;Layout.fillWidth:true;wrapMode:Text.Wrap
                }
                Repeater {
                    model:page.showRecent ? page.projects.recentEntries : []
                    RowLayout {
                        id:row
                        required property var modelData
                        Layout.fillWidth:true;Layout.minimumWidth:0
                        ItemDelegate {
                            id:recent
                            Layout.fillWidth:true;Layout.minimumWidth:0
                            text:row.modelData.name;hoverEnabled:true;padding:8
                            enabled:row.modelData.exists
                            onClicked:page.session.request("open",row.modelData.url)
                            ToolTip.visible:hovered;ToolTip.text:row.modelData.url.toString()
                            background:Rectangle {
                                color:recent.down ? page.theme.studioColors.pressed : recent.hovered ? page.theme.hoverSurface : "transparent"
                                border.width:recent.visualFocus ? 2 : 0;border.color:page.theme.accent;radius:3
                            }
                            contentItem:ColumnLayout {
                                spacing:4
                                Label {text:row.modelData.name;textFormat:Text.PlainText;Layout.fillWidth:true;elide:Text.ElideMiddle;color:page.theme.ink}
                                Label {
                                    text:[row.modelData.exists ? Qt.formatDateTime(row.modelData.modified,"yyyy-MM-dd HH:mm") : "파일 없음",
                                          row.modelData.workspace,row.modelData.preview].filter(Boolean).join("  ·  ")
                                    textFormat:Text.PlainText;Layout.fillWidth:true;elide:Text.ElideRight;font.pixelSize:page.theme.small
                                    color:row.modelData.exists ? page.theme.mutedInk : page.theme.warning
                                }
                            }
                        }
                        Action {text:"목록에서 제거";help:row.modelData.name+" 목록에서 제거";onClicked:page.projects.forgetRecent(row.modelData.url)}
                    }
                }
            }
            Rectangle {visible:!page.projectsOnly;Layout.fillHeight:true;implicitWidth:1;color:page.theme.rule}
            ColumnLayout {
                visible:!page.projectsOnly
                Layout.preferredWidth:Math.min(255,page.availableWidth*0.26);Layout.alignment:Qt.AlignTop;spacing:4
                Section {text:"작업 공간";Layout.bottomMargin:8}
                Route {text:"분자 편집";glyph:"hexagon";onClicked:page.navigate(0)}
                Route {text:"화학 반응";glyph:"reaction";onClicked:page.navigate(2)}
                Route {text:"원자핵";glyph:"nucleus";onClicked:page.navigate(5)}
                Rectangle {Layout.fillWidth:true;Layout.topMargin:8;Layout.bottomMargin:8;implicitHeight:1;color:page.theme.rule}
                Section {text:"안내 실습";Layout.bottomMargin:4}
                ItemDelegate {
                    id:tutorial;objectName:"homeTutorialPreview"
                    visible:page.showRecent&&!page.projects.recentEntries.length
                    Layout.fillWidth:true;padding:8;hoverEnabled:true
                    text:"에탄올 구조 그리기";Accessible.name:"에탄올 구조 그리기 체험 시작"
                    onClicked:page.tourRequested()
                    background:Rectangle {
                        color:tutorial.down ? page.theme.studioColors.pressed : tutorial.hovered ? page.theme.hoverSurface : page.theme.panel
                        radius:3;border.width:tutorial.visualFocus ? 2 : 0;border.color:page.theme.accent
                    }
                    contentItem:ColumnLayout {
                        spacing:6
                        ExperimentPreview {theme:page.theme;lessonId:"groups";Layout.fillWidth:true;Layout.preferredHeight:76}
                        Label {text:tutorial.text;Layout.fillWidth:true;wrapMode:Text.Wrap;font.weight:Font.DemiBold;color:page.theme.ink}
                        Label {text:"구조 정렬 · 3D 측정";Layout.fillWidth:true;wrapMode:Text.Wrap;font.pixelSize:page.theme.small;color:page.theme.mutedInk}
                    }
                }
                Route {objectName:"homeTour";visible:!tutorial.visible;text:"사용법 따라 하기";glyph:"pointer";onClicked:page.tourRequested()}
            }
        }
        Item {Layout.preferredHeight:16}
    }
}
