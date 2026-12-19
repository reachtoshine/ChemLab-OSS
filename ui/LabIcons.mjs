
// Original 24-unit line icons. All color comes from the active Qt palette.
const paths = {
    mapping: "M4 5h9l8 8-8 8-9-9zM10 9a1.5 1.5 0 1 1-3 0 1.5 1.5 0 1 1 3 0",
    copy: "M8 8h12v13H8zM16 8V3H3v13h5",
    pointer: "M5 3l13 10-6 1-3 6z",
    pan: "M12 3v18M3 12h18M9 6l3-3 3 3M9 18l3 3 3-3M6 9l-3 3 3 3M18 9l3 3-3 3",
    single: "M3 12h18",
    double: "M3 9h18M3 15h18",
    triple: "M3 6h18M3 12h18M3 18h18",
    wedge: "M3 18L19 5l2 6z",
    hash: "M4 17l1 1M7 14l2 3M11 11l3 4M15 8l4 5M19 5l3 4",
    positive: "M21 12a9 9 0 1 1-18 0 9 9 0 1 1 18 0M12 8v8M8 12h8",
    negative: "M21 12a9 9 0 1 1-18 0 9 9 0 1 1 18 0M8 12h8",
    benzene: "M12 2l9 5v10l-9 5-9-5V7zM6 9v6M12 18l5-3M17 8l-5-3",
    hexagon: "M12 2l9 5v10l-9 5-9-5V7z",
    erase: "M3 14l10-11 8 7-10 11H9zM7 10l8 7M11 21h10",
    table: "M2 5h20v14H2zM7 6v12M12 6v12M17 6v12M3 10h18M3 14h18",
    fit: "M3 9V3h6M15 3h6v6M21 15v6h-6M9 21H3v-6M8 8h8v8H8z",
    minusZoom: "M15 15l6 6M17 10a7 7 0 1 1-14 0 7 7 0 1 1 14 0M7 10h6",
    plusZoom: "M15 15l6 6M17 10a7 7 0 1 1-14 0 7 7 0 1 1 14 0M7 10h6M10 7v6",
    cube: "M12 2l9 5v10l-9 5-9-5V7zM3 7l9 5 9-5M12 12v10",
    clean: "M4 20l9-9 2 2-9 9zM13 4l1-3 1 3 3 1-3 1-1 3-1-3-3-1zM19 13l1-2 1 2 2 1-2 1-1 2-1-2-2-1z",
    search: "M16 16l5 5M18 10.5a7.5 7.5 0 1 1-15 0 7.5 7.5 0 1 1 15 0",
    home: "M2 11l10-8 10 8M5 10v11h14V10M10 21v-7h4v7",
    list: "M8 6h13M8 12h13M8 18h13M3 6h1M3 12h1M3 18h1",
    reaction: "M3 8h17l-4-4M21 16H4l4 4",
    mechanism: "M3 5h7v7h10M16 8l4 4-4 4",
    nucleus: "M21 12a9 9 0 1 1-18 0 9 9 0 1 1 18 0M15 12a3 3 0 1 1-6 0 3 3 0 1 1 6 0",
    particle: "M3 8l4-4 9 16h5M11 12l-7 9",
    lesson: "M12 2l10 10-10 10L2 12zM9 13l2 2 4-5",
    projects: "M3 5h7l2 2h9v13H3zM7 11h10M7 15h7",
    collapse: "M11 6l-6 6 6 6M19 6l-6 6 6 6",
    expand: "M5 6l6 6-6 6M13 6l6 6-6 6",
    undo: "M9 4L3 10l6 6M4 10h10a6 6 0 0 1 0 12",
    redo: "M15 4l6 6-6 6M20 10H10a6 6 0 0 0 0 12",
    newDoc: "M5 2h9l4 4v4M5 2v19h8M14 2v5h4M17 13v8M13 17h8",
    folder: "M3 18V5h7l2 3h8v3M3 20l3-9h16l-3 9z",
    save: "M3 3h15l3 3v15H3zM7 3v6h9V3M7 21v-8h10v8",
    analyze: "M5 5l6 5M14 10l5-3M11 14l-5 5M15 14l4 5M15 12a3 3 0 1 1-6 0 3 3 0 1 1 6 0M6 4a2 2 0 1 1-4 0 2 2 0 1 1 4 0M22 6a2 2 0 1 1-4 0 2 2 0 1 1 4 0M7 20a2 2 0 1 1-4 0 2 2 0 1 1 4 0M22 20a2 2 0 1 1-4 0 2 2 0 1 1 4 0",
    settings: "M9 4l1-2h4l1 2 2 1 2-1 2 3-1 2v3l2 2-2 4-3-1-2 1-1 3h-4l-1-3-3-1-2 1-2-4 2-2V9L3 7l2-3 2 1zM15 11.5a3 3 0 1 1-6 0 3 3 0 1 1 6 0",
    panel: "M3 4h18v16H3zM15 4v16",
    ensemble: "M3 7l9-4 9 4-9 4zM3 12l9 4 9-4M3 17l9 4 9-4",
    sample: "M3 19h18M6 16V8M12 16V4M18 16v-6"
}

export function source(name, color) {
    const path = paths[name]

    if (!path) return ""
    const ink = color ? String(color) : "#000000"
    const fill = name === "wedge" ? ink : "none"

    const svg = '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24"><path d="' + path
              + '" fill="' + fill + '" stroke="' + ink + '" stroke-width="1.65" stroke-linecap="round" stroke-linejoin="round"/></svg>'

    return "data:image/svg+xml;charset=utf-8," + encodeURIComponent(svg)
}
