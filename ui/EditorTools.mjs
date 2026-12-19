// Tool IDs are consumed directly by MoleculeCanvas.
export const tools = [
    { id: "select", name: "선택", icon: "pointer", key: "V" },
    { id: "pan", name: "화면 이동", icon: "pan", key: "H" },
    { id: "bond:1", name: "단일 결합", icon: "single", key: "1", button: "bondTool_1" },
    { id: "bond:2", name: "이중 결합", icon: "double", key: "2", button: "bondTool_2" },
    { id: "bond:3", name: "삼중 결합", icon: "triple", key: "3", button: "bondTool_3" },
    { id: "wedge:up", name: "실선 쐐기 결합", icon: "wedge", key: "4", button: "wedgeUpToolButton" },
    { id: "wedge:down", name: "해시 쐐기 결합", icon: "hash", key: "5", button: "wedgeDownToolButton" },
    { id: "ring", name: "벤젠 고리", icon: "benzene", key: "R" },
    { id: "charge:+", name: "형식 전하 증가", icon: "positive", key: "+" },
    { id: "charge:-", name: "형식 전하 감소", icon: "negative", key: "-" },
    { id: "erase", name: "지우개", icon: "erase", key: "E" }
]

export const bonds = tools.filter(tool => tool.button)

export function lookup(id) {
    if (id.startsWith("element:"))
        return { id, name: id.slice(8) + " 원자", symbol: id.slice(8), key: ["C","N","O"].includes(id.slice(8)) ? id.slice(8) : "" }

    if (id.startsWith("map:"))
        return { id, name: "원자 매핑 " + id.slice(4), icon: "mapping", key: "" }

    return tools.find(tool => tool.id === id)
}
