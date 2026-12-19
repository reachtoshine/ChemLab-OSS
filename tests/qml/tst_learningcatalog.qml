import QtQuick
import QtTest
import "../../ui/LearningCatalog.mjs" as Catalog

TestCase {
    name: "LearningCatalog"
    function test_templates() {
        const seen={}
        verify(Catalog.lessons.length>=20)
        for (const l of Catalog.lessons) {
            verify(!seen[l.id]); seen[l.id]=true
            verify(l.minutes>0)
            verify(!!(l.task && l.question && l.limit && l.source && l.interpretation && l.value))
            compare(Catalog.findLesson(l.id).title,l.title)
        }
        compare(Catalog.findLesson("leptons").pro,true)
        verify(Catalog.gallery("물","화학").some(r=>r.value==="water"))
        compare(Catalog.gallery("","입자물리").every(r=>r.pro),true)
    }
    function test_offlineLookup() {
        compare(Catalog.search("탄소-14")[0].value,"C-14")
        compare(Catalog.search("¹⁴C")[0].value,"C-14")
        compare(Catalog.search("og-294")[0].value,"Og-294")
        verify(Catalog.search("ethanol").some(r=>r.target==="library" && r.value==="에탄올"))
        verify(Catalog.search("C₂H₆O").some(r=>r.target==="library"))
        verify(Catalog.search("muon").some(r=>r.target==="particle" && r.pro))
        verify(Catalog.search("거리").some(r=>r.target==="editor"))
        const unindexed=Catalog.search("C1=CC2=CC=CC=C2C=C1")
        verify(unindexed.some(r=>r.target==="library" && r.value==="C1=CC2=CC=CC=C2C=C1"))
        verify(Catalog.search("a").length<=40)
    }
    function test_help() {
        verify(Catalog.helpRows("힘장").some(r=>r.value==="field"))
        verify(Catalog.article("field").body.includes("kcal/mol"))
        verify(Catalog.helpRows("문제 해결").length>=6)
        compare(Catalog.article("missing-key"),null)
    }
}
