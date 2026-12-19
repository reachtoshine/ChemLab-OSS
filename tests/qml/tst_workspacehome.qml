import QtQuick
import QtTest
import "../../ui" as Ui

TestCase {
    id: test
    name: "WorkspaceHome"
    when: windowShown
    visible: true
    width: 800
    height: 620

    Ui.ChemTheme { id: theme; textScale: 1.4 }
    QtObject {
        id: projects
        property var recentEntries: []
        property string action: ""
        function chooseFile() { action = "open" }
        function request(kind) { action = kind }
    }
    Ui.HomePage {
        id: home
        anchors.fill: parent
        theme: theme
        projects: projects
        session: projects
    }
    SignalSpy { id: lessons; target: home; signalName: "galleryRequested" }
    SignalSpy { id: tour; target: home; signalName: "tourRequested" }

    function init() {
        projects.action = ""
        home.showRecent = true
        home.projectsOnly = false
        lessons.clear()
        tour.clear()
        wait(20)
    }
    function test_primaryActionContrast() {
        const create = findChild(home, "homeNew")
        for (const light of [true, false]) {
            theme.light = light
            verify(Qt.colorEqual(create.ink, theme.studioColors.on_accent))
        }
    }
    function test_documentActionsAtLargeText() {
        const open = findChild(home, "homeOpen")
        const create = findChild(home, "homeNew")
        verify(open.mapToItem(home, 0, 0).x >= 0)
        verify(create.mapToItem(home, create.width, 0).x <= home.width)
        mouseClick(open)
        compare(projects.action, "open")
        mouseClick(create)
        compare(projects.action, "new")
    }
    function test_learningWithAndWithoutRecentProjects() {
        mouseClick(findChild(home, "homeGallery"))
        compare(lessons.count, 1)
        mouseClick(findChild(home, "homeTutorialPreview"))
        compare(tour.count, 1)
        home.showRecent = false
        wait(20)
        verify(!findChild(home, "homeTutorialPreview").visible)
        const shortcut = findChild(home, "homeTour")
        verify(shortcut.visible)
        mouseClick(shortcut)
        compare(tour.count, 2)
        home.projectsOnly = true
        verify(!findChild(home, "homeGallery").visible)
    }
}
