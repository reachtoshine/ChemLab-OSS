import QtQuick
import QtTest
import "../../ui" as Lab

TestCase {
    name: "NuclidePicking"
    Lab.NuclideChart { id: chart; width:820; height:410 }
    function test_indexAndCameraChanges() {
        const c12 = [6,6,"C-12",0,null,true,7.68,98.9,false,""]
        const c14 = [8,6,"C-14",0,1,false,7.52,0,false,""]
        const excited = [8,6,"excited",1,1,false,7.52,null,false,""]
        const missing = [6,8,"missing",0,1,false,null,null,false,""]
        chart.cells = [excited,c12,c14,missing]
        compare(chart.nearest(chart.pixelX(8),chart.pixelY(6))[2],"C-14")
        chart.dx=36; chart.dy=-20; chart.zoom=3
        compare(chart.nearest(chart.pixelX(6),chart.pixelY(6))[2],"C-12")
        chart.mode=6
        compare(chart.nearest(chart.pixelX(14),chart.pixelY(7.52))[2],"C-14")
        compare(chart.nearest(-100,-100),null)
        chart.cells=[excited,missing]
        compare(chart.nearest(chart.pixelX(14),chart.pixelY(7.52)),null)
    }
}
