import QtQuick
import "StudioPalette.mjs" as Studio

QtObject {
    property bool studio: true
    readonly property var studioColors: light ? Studio.light : Studio.dark
    property string timeUnit: "s"
    property int precision: 4
    property bool chartGrid: true
    property bool nanometres: false
    property int representation: 0
    property bool atomNumbers: false
    property bool onlineLookup: true
    property bool dense: false
    property bool light: false
    property bool highContrast: false
    property bool pro: false
    property real textScale: 1
    property bool reducedMotion: false
    property bool antialias3D: false
    readonly property string uiFont: "Malgun Gothic"
    readonly property string dataFont: studio ? "Consolas" : "Cascadia Mono"
    readonly property color windowBase: light ? "#f7f7f8" : "#191919"
    readonly property color graphite: studio ? studioColors.shell : windowBase
    readonly property color panel: studio ? studioColors.panel : light ? "#ffffff" : "#222222"
    readonly property color panelRaised: studio ? studioColors.hover : light ? "#ededf0" : "#292929"
    readonly property color rule: highContrast ? (light ? "#546068" : "#9aaaae") : studio ? studioColors.separator : (light ? "#d6d6da" : "#39393c")
    readonly property color ink: studio ? studioColors.text : light ? "#18181b" : "#ececef"
    readonly property color mutedInk: studio ? studioColors.secondary : light ? "#52525b" : "#b4b4bd"
    readonly property color accent: studio ? studioColors.accent : light ? "#006b61" : "#5eead4"
    readonly property color accentInk: studio ? studioColors.on_accent : light ? "#ffffff" : "#0c2622"
    readonly property color warning: studio ? studioColors.warning : light ? "#8b4d00" : "#ffcb87"
    readonly property color error: studio ? studioColors.error : light ? "#9a2828" : "#ffad9d"
    readonly property color plotBlue: light ? "#235d95" : "#82c1f0"
    readonly property color canvas: studio ? studioColors.canvas : light ? "#ffffff" : "#121212"
    readonly property color hoverSurface: studio ? studioColors.hover : light ? "#dedee2" : "#333335"
    readonly property int controlHeight: dense ? 28 : 32
    readonly property int iconSize: 18
    readonly property int transitionMs: reducedMotion ? 0 : 120
    readonly property int gap: 8
    readonly property int margin: dense ? 10 : 16
    readonly property int radius: 4
    readonly property int body: Math.round(13 * textScale)
    readonly property int small: Math.round(11 * textScale)
    readonly property int heading: Math.round(21 * textScale)
    readonly property var advancedTools: ["ensemble","sampling","diagnostics","dihedral","descriptors","mechanism","stochastic","chain","particles","particle","diagram","assessment"]
    function scriptDigits(value, upper) {
        const digits = upper ? "⁰¹²³⁴⁵⁶⁷⁸⁹" : "₀₁₂₃₄₅₆₇₈₉"
        return String(value).replace(/[0-9]/g, digit => digits[Number(digit)])
    }
    function formula(value) {
        const raw = String(value || "")
        const charge = raw.match(/(?:\^([1-9][0-9]*)?)?([+-])$/)
        const atoms = charge ? raw.slice(0, charge.index) : raw
        return scriptDigits(atoms, false) + (charge ? scriptDigits(charge[1] || "", true)
               + (charge[2] === "+" ? "⁺" : "⁻") : "")
    }
    function nuclide(record) {
        if (!record?.id) return ""
        const suffix = record.id.slice((record.symbol + "-" + record.a).length)
        return scriptDigits(record.a, true) + scriptDigits(suffix, true).replace("m","ᵐ")
               + scriptDigits(record.z, false) + record.symbol
    }
    function advanced(key) { return advancedTools.indexOf(key) >= 0 }
    function available(key) { return pro || !advanced(key) }
}
