import QtQuick
import QtTest
import "../../ui" as Ui

TestCase {
    name: "ResultClipboard"
    when: windowShown
    width: 300
    height: 80
    visible: true
    Ui.CopyResultLabel { id: result; width: 230; text: "46.069"; copyValue: text + " g/mol" }
    TextEdit { id: destination; y: 40 }
    function test_copyDisplayedValueWithUnit() {
        const button = findChild(result, "copyResultButton")
        verify(button.visible)
        mouseClick(button)
        destination.paste()
        compare(destination.text, "46.069 g/mol")
        result.copyValue = ""
        compare(button.visible, false)
    }
}
