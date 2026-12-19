import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: lab
    objectName: "physicsWorkspace"
    spacing: 0
    property bool dockShown: true
    signal workspaceEdited()
    signal editorRequested()
    property bool used: false
    property bool restoring: false
    property int section: 0
    property bool pro: false
    required property ChemTheme theme
    signal proRequested()
    property bool savedPro: false
    readonly property int activeSection: !pro && (section === 2 || (section === 1 && decay.advancedActive)) ? 0 : section
    function openDecay(id) { navigate(0); nuclides.openDecay(id) }
    function openChain(id) { if (!pro) proRequested(); navigate(1); decay.openChain(id) }
    function openParticle(id) { navigate(2); particles.openParticle(id) }
    function openDiagram(id) { navigate(2); particles.openDiagram(id) }
    property var history: []
    // All entry points use this list, including navigation from a nucleus.
    readonly property var sections: [
        {name:"핵종과 원자핵", advanced:false}, {name:"붕괴 실험", advanced:false},
        {name:"입자와 상호작용", advanced:true}
    ]
    function edit() { if (!restoring) { used = true; workspaceEdited() } }
    function navigate(index) {
        if (sections[index].advanced && !pro) proRequested()
        if (section !== index) {
            history = history.slice(-15).concat([section])
            section = index
        }
        savedPro = pro
        edit()
    }
    function openElement(symbol, mass) {
        navigate(0)
        nuclides.openElement(symbol, mass)
    }
    function captureState() {
        return {version:1, used:used, pro:savedPro, section:section, nuclides:nuclides.captureState(),
                decay:decay.captureState(), particles:particles.captureState()}
    }
    function restoreState(saved) {
        restoring = true
        nucleiClient.cancel(); decayClient.cancel(); particleClient.cancel()
        savedPro = saved.pro || false
        section = saved.section || 0
        history = []
        nuclides.restoreState(saved.nuclides || {})
        decay.restoreState(saved.decay || {})
        particles.restoreState(saved.particles || {})
        used = saved.used || false
        restoring = false
    }
    PhysicsClient { id: nucleiClient; worker: nuclidePhysics }
    PhysicsClient { id: decayClient; worker: decayPhysics }
    PhysicsClient { id: particleClient; worker: particlePhysics }
    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 8
        Layout.rightMargin: 8
        Layout.topMargin: 4
        Layout.bottomMargin: 4
        spacing: 4
        StudioAction {
            theme: lab.theme
            text: "이전"; mark: "collapse"; onlyIcon: true; enabled: lab.history.length > 0
            onClicked: {
                const last = lab.history[lab.history.length-1]
                lab.history = lab.history.slice(0,-1)
                lab.section = last
                if (lab.sections[last].advanced && !lab.pro) lab.proRequested()
                lab.edit()
            }
        }
        Repeater {
            model:lab.sections
            StudioAction {
                theme: lab.theme
                required property var modelData
                required property int index
                objectName:"physicsSection" + index
                text:modelData.name; checked:lab.activeSection === index
                visible:!modelData.advanced || lab.pro
                onClicked:lab.navigate(index)
            }
        }
        Item { Layout.fillWidth: true }
        StudioAction {
            theme: lab.theme
            readonly property var activeClient: [nucleiClient, decayClient, particleClient][lab.activeSection]
            visible: activeClient.busy
            text: "계산 취소"
            onClicked: activeClient.cancel()
        }
        StudioAction {
            objectName: "physicsReturn"; theme: lab.theme; mark: "benzene"
            text: "분자 편집기로"; onlyIcon: lab.width < 820 * lab.theme.textScale
            onClicked: lab.editorRequested()
        }
        StudioAction {
            objectName: "physicsDockToggle"; theme: lab.theme; mark: "panel"; onlyIcon: true
            text: lab.dockShown ? "정보 패널 접기" : "정보 패널 열기"
            onClicked: lab.dockShown = !lab.dockShown
        }
    }
    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: lab.theme.rule }
    StackLayout {
        Layout.fillHeight:true; Layout.fillWidth:true
        currentIndex:lab.activeSection
        NuclidesPage {
            id:nuclides; client:nucleiClient; proMode:lab.pro; theme:lab.theme; dockShown:lab.dockShown
            onWorkspaceEdited:lab.edit()
            onDecayRequested:function(id, halfLife, molarMass) {
                lab.navigate(1)
                decay.openNuclide(id, halfLife, molarMass)
            }
            onDiagramRequested:function(id) { lab.navigate(2); particles.openDiagram(id) }
            onParticleRequested:function(id) {
                lab.navigate(2)
                particles.openParticle(id === "proton" ? "p" : id === "neutron" ? "n" : id)
            }
        }
        DecayPage {
            id:decay; client:decayClient; proMode:lab.pro; theme:lab.theme; dockShown:lab.dockShown
            onWorkspaceEdited:lab.edit()
            onNuclideRequested:function(id) { lab.navigate(0); nuclides.openElement(id, 0) }
        }
        ParticlesPage { id:particles; client:particleClient; proMode:lab.pro; theme:lab.theme; dockShown:lab.dockShown; onWorkspaceEdited:lab.edit() }
    }
}
