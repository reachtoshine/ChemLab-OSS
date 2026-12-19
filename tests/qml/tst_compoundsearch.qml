import QtQuick
import QtTest
import "../../ui" as App

TestCase {
    id: test
    name: "CompoundSearchLifecycle"
    property QtObject explorationChemistry: QtObject {
        property bool busy: false
        property string errorText: ""
        property var explorationResult: ({})
        property var requests: []
        signal stateChanged()
        signal resultChanged()
        function explore(data) { requests=requests.concat([data]); busy=true; stateChanged() }
        function cancel() {} // Shutdown completes asynchronously in the native worker.
        function finish(data) { explorationResult=data; busy=false; stateChanged(); resultChanged() }
    }
    property QtObject moleculeModel: QtObject {
        property bool empty: false
        signal structureChanged()
        function toMolblock() { return "editor graph" }
    }
    property QtObject chemistry: QtObject { property bool busy: false }
    property QtObject projectStore: QtObject { property bool busy: false }
    App.ChemTheme { id: colors }
    App.ExplorationPage { id: page; width:800; height:500; theme:colors }
    function init() {
        explorationChemistry.busy=false
        explorationChemistry.requests=[]
        page.restoreState({})
    }
    function test_latestSearchWins() {
        page.query="first"; page.searchLibrary()
        page.query="second"; page.searchLibrary()
        compare(explorationChemistry.requests.length,1)
        explorationChemistry.finish({operation:"pubchem",status:"not_found",rows:[]})
        verify(!page.result.operation)
        tryVerify(()=>explorationChemistry.requests.length===2)
        compare(explorationChemistry.requests[1].query,"second")
        explorationChemistry.finish({operation:"pubchem",status:"service_busy",rows:[]})
        compare(page.result.status,"service_busy")
        compare(page.rows.length,0)
        compare(explorationChemistry.requests.length,2)
    }
    function test_editorAndRestoredProjectIgnoreObsoleteReplies() {
        page.searchEditor()
        compare(explorationChemistry.requests[0].operation,"pubchem")
        compare(explorationChemistry.requests[0].molblock,"editor graph")
        moleculeModel.structureChanged()
        explorationChemistry.finish({operation:"pubchem",status:"offline_fallback",rows:[]})
        verify(!page.result.operation)
        page.query="water"; page.searchLibrary()
        page.restoreState({})
        explorationChemistry.finish({operation:"pubchem",status:"online",rows:[]})
        verify(!page.result.operation)
        compare(explorationChemistry.requests.length,2)
    }
    function test_offlineAndNoMatchAreDistinct() {
        page.query="ethanol"; page.searchLibrary()
        explorationChemistry.finish({operation:"pubchem",status:"offline_fallback",rows:[]})
        verify(page.statusText(page.result).includes("인터넷 연결 없음"))
        page.searchLibrary()
        explorationChemistry.finish({operation:"pubchem",status:"not_found",rows:[]})
        verify(page.statusText(page.result).includes("PubChem에서 찾지 못했습니다"))
        compare(explorationChemistry.requests.length,2)
    }
}
