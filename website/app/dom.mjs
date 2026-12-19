export const $ = id => document.getElementById(id);
export const all = selector => [...document.querySelectorAll(selector)];
export const language = () => document.documentElement.lang;
export const tr = (en, ko) => language() === "ko" ? ko : en;
export const fmt = (value, digits = 5) => value === null ? "—" :
  new Intl.NumberFormat(language(), {maximumSignificantDigits: digits}).format(value);

const messages = {
  invalidGraph: ["This drawing exceeds the native graph limits or contains an invalid atom or bond.", "이 구조는 그래프 한도를 넘었거나 유효하지 않은 원자 또는 결합을 포함합니다."],
  invalidProject: ["Could not read a compatible ChemLab project.", "호환되는 ChemLab 프로젝트를 읽을 수 없습니다."],
  graphOnly: ["Opened the molecular drawing only. Desktop results and settings stay in the original file.", "분자 그림만 열었습니다. 데스크톱 결과와 설정은 원본 파일에 남아 있습니다."],
  invalidMolecule: ["RDKit could not read this structure. Use up to 120 identified atoms.", "RDKit이 구조를 읽을 수 없습니다. 원소가 지정된 원자 120개까지 입력하세요."],
  unsupportedGraph: ["Analysis is available, but this structure cannot be represented by the editor without changing its identity.", "분석은 가능하지만 편집기로 가져오면 화학적 구조가 달라질 수 있습니다."],
  engineUnavailable: ["The chemistry engine could not start. Reload or try again.", "화학 엔진을 시작할 수 없습니다. 새로고침하거나 다시 시도하세요."],
  invalidEquation: ["Use 2–12 formulas with element symbols, parentheses and charges such as Fe^3+.", "원소 기호, 괄호, Fe^3+ 같은 전하를 사용해 화학식 2~12개를 입력하세요."],
  unbalancedEquation: ["No supported positive integer balance conserves both atoms and charge.", "원자와 전하를 모두 보존하는 양의 정수 해를 찾지 못했습니다."],
  ambiguousEquation: ["Multiple balances are possible. Narrow the species to a unique equation.", "여러 해가 가능합니다. 화학종을 조정해 해를 하나로 좁히세요."],
  invalidNumber: ["Enter finite values in the supported range and one initial amount per reactant.", "지원 범위의 유한한 값과 각 반응물의 초기량을 하나씩 입력하세요."],
  invalidMeasurement: ["The selected geometry is degenerate.", "선택한 기하 구조에서 측정값이 정의되지 않습니다."],
  networkError: ["PubChem did not respond. Try again or use the local catalog.", "PubChem이 응답하지 않습니다. 다시 시도하거나 오프라인 자료를 사용하세요."],
  noCompound: ["No structure found for that name or CID.", "해당 이름 또는 CID의 구조를 찾지 못했습니다."],
  catalogUnavailable: ["The catalog could not be loaded. Reload the page.", "자료를 불러올 수 없습니다. 페이지를 새로고침하세요."]
};
export function errorText(key) {
  return tr(...(messages[key] ?? messages.invalidProject));
}
export function status(message, level = "") {
  $("status").textContent = message;
  $("status").dataset.level = level;
}
export function handleError(error) {
  status(errorText(error.message), "error");
}
export function svg(tag, attributes, content) {
  const node = document.createElementNS("http://www.w3.org/2000/svg", tag);
  for (const [key, value] of Object.entries(attributes)) node.setAttribute(key, value);
  if (content !== undefined) node.textContent = content;
  return node;
}
export function option(value, text) { return new Option(text, value); }
export function storage(key, value) {
  try {
    if (value !== undefined) localStorage.setItem("chemlab-web-" + key, value);
    else return localStorage.getItem("chemlab-web-" + key);
  } catch {
    // The file download remains available when browser storage is disabled.
  }
  return null;
}
