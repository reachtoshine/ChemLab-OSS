"""Closed-form educational models. Chemical equations supply coefficients only."""
import csv
import io
import math
from collections import Counter

from rdkit import Chem, rdBase
from rdkit.Chem import rdMolDescriptors

if __package__:
    from .reaction import SYMBOLS, analyze_reaction, formula_counts
else:
    from reaction import SYMBOLS, analyze_reaction, formula_counts


R = 8.31446261815324  # J/(mol K), N_A k_B in SI
R_L_ATM = R / 101.325
PERIODIC = Chem.GetPeriodicTable()
NO_STANDARD_WEIGHT = {43, 61, *range(84, 90), *range(93, 119)}  # CIAAW standard atomic weights
STOICH_SOURCE = f"OpenStax Chemistry 2e §4.4 · RDKit {rdBase.rdkitVersion} 원자량 · CIAAW 표준 원자량 적용 범위"
MODEL_SOURCE = "ChemLab 교육용 1차 속도식의 해석해 · OpenStax Chemistry 2e §12.4–12.5"
AMOUNT_UNITS = dict(amount="mol", mass="g", molar_mass="g/mol", purity="%", yield_="%",
                    temperature="K", pressure="atm", volume="L")
AMOUNT_UNITS["yield"] = AMOUNT_UNITS.pop("yield_")
KINETIC_UNITS = dict(time="s", concentration="mol/L", rate_constant="s^-1", rate="mol/(L s)",
                     temperature="K", activation_energy="kJ/mol", equilibrium_constant="1")


def presets():
    def entry(key, title, equation, left, right, values, assumptions, gas_left=(), gas_right=()):
        def participants(rows):
            return [dict(formula=f, coefficient=n) for f, n in rows]
        return dict(id=key, title=title, equation=equation, reactants=participants(left),
                    products=participants(right), amounts=[dict(value=v, unit="mol") for v in values],
                    assumptions=assumptions, source=STOICH_SOURCE, models=[],
                    gas_reactant_indices=list(gas_left), gas_product_indices=list(gas_right))

    acid, alcohol, ester, water = ("C2H4O2", 1), ("C2H6O", 1), ("C4H8O2", 1), ("H2O", 1)
    return [
        entry("water-formation", "물 생성", "2 H₂(g) + O₂(g) → 2 H₂O(l)", [("H2", 2), ("O2", 1)],
              [("H2O", 2)], [3, 1], "수소 3 mol과 산소 1 mol에서 얻을 수 있는 액체 물의 이론량입니다.", (0, 1)),
        entry("neutralization", "산·염기 중화", "HCl(aq) + NaOH(aq) → NaCl(aq) + H₂O(l)",
              [("HCl", 1), ("NaOH", 1)], [("NaCl", 1), water], [1, 1],
              "염산과 수산화 나트륨의 수용액을 분자식으로 표시합니다. 입력량은 용질 기준입니다."),
        entry("carbonate-decomposition", "탄산칼슘 분해", "CaCO₃(s) → CaO(s) + CO₂(g)", [("CaCO3", 1)],
              [("CaO", 1), ("CO2", 1)], [1], "완전히 분해된다고 가정한 이론량입니다. 이산화 탄소를 이상 기체로 취급합니다.",
              gas_right=(1,)),
        entry("ester-hydrolysis", "아세트산 에틸 가수분해", "CH₃COOC₂H₅ + H₂O → CH₃COOH + C₂H₅OH",
              [ester, water], [acid, alcohol], [1, 1], "가수분해 방향의 이론적 최대 생성량입니다. 실제 평형 조성은 별도의 자료가 필요합니다."),
        entry("ethyl-acetate-formation", "아세트산과 에탄올의 에스터화", "CH₃COOH + C₂H₅OH → CH₃COOC₂H₅ + H₂O",
              [acid, alcohol], [ester, water], [1, 1], "에스터화 방향의 이론적 최대 생성량입니다. 실제 평형 조성은 별도의 자료가 필요합니다."),
        dict(id="ideal-ab", title="교육용 1차 속도 모형", equation="A → B / A ⇌ B",
             reactants=[], products=[], amounts=[], models=["irreversible", "reversible"],
             gas_reactant_indices=[], gas_product_indices=[], source=MODEL_SOURCE,
             assumptions="A와 B는 가상의 화학종입니다. 일정한 부피·온도에서 1:1로 전환되며 속도 상수는 예시 입력값입니다.")
    ]


def fields(data, allowed):
    if not isinstance(data, dict) or set(data) - set(allowed):
        raise ValueError("입력 항목이나 형식이 올바르지 않습니다.")


def number(value, name, low=0, high=1e12):
    if type(value) not in (int, float) or not low <= value <= high:
        raise ValueError(f"{name}에 {low:g} 이상 {high:g} 이하의 유한한 수를 입력하세요.")
    return float(value)


def index(value, rows):
    if type(value) is not int or not 0 <= value < len(rows):
        raise ValueError("계산할 물질을 목록에서 선택하세요.")
    return value


def species(part):
    mass = 0.0
    isotopes = Counter()
    if "formula" in part:
        label = part["formula"]
        counts, _ = formula_counts(label)
        available = all(SYMBOLS[s] not in NO_STANDARD_WEIGHT for s in counts)
        mass = sum(n * PERIODIC.GetAtomicWeight(s) for s, n in counts.items())
    else:
        mol = Chem.MolFromMolBlock(part["molblock"], removeHs=False)
        label = rdMolDescriptors.CalcMolFormula(mol, separateIsotopes=True)
        available = True
        for atom in mol.GetAtoms():
            z, isotope = atom.GetAtomicNum(), atom.GetIsotope()
            if isotope:
                isotopes[z, isotope] += part["coefficient"]
                weight = PERIODIC.GetMassForIsotope(z, isotope)
                available &= weight > 0
            else:
                weight = PERIODIC.GetAtomicWeight(z)
                available &= z not in NO_STANDARD_WEIGHT
            mass += weight + atom.GetTotalNumHs() * PERIODIC.GetAtomicWeight("H")
    return dict(formula=label, coefficient=part["coefficient"], molar_mass=mass if available else None), isotopes


def pure_moles(quantity, mass):
    value = number(quantity.get("value"), "물질량 또는 질량")
    unit = quantity.get("unit")
    if unit == "mol":
        return value
    if unit != "g":
        raise ValueError("양의 단위는 mol 또는 g입니다.")
    if mass is None:
        raise ValueError("이 물질의 몰 질량을 정할 수 없습니다. mol 단위를 사용하세요.")
    return value / mass


def gas_volume(data, reactants, products):
    marks = {}
    for side, rows in (("reactant", reactants), ("product", products)):
        flags = data.get(f"gas_{side}_indices", [])
        if not isinstance(flags, list) or len(flags) > len(rows):
            raise ValueError("기체로 지정한 물질 목록이 올바르지 않습니다.")
        marks[side] = {index(i, rows) for i in flags}
        if len(marks[side]) != len(flags):
            raise ValueError("기체 목록에 같은 물질이 두 번 들어 있습니다.")
    if "gas" not in data:
        return None
    gas = data["gas"]
    fields(gas, ("reactant_index", "product_index", "temperature_k", "pressure_atm"))
    if ("reactant_index" in gas) == ("product_index" in gas):
        raise ValueError("기체 부피를 구할 반응물 또는 생성물 한 종류를 선택하세요.")
    reactant = "reactant_index" in gas
    side, rows = ("reactant", reactants) if reactant else ("product", products)
    key = side + "_index"
    i = index(gas[key], rows)
    if i not in marks[side]:
        raise ValueError("기체로 지정한 물질만 부피를 계산할 수 있습니다.")
    t = number(gas.get("temperature_k"), "절대 온도(K)", 1e-12)
    p = number(gas.get("pressure_atm"), "절대 압력(atm)", 1e-12)
    n = rows[i]["initial_mol" if reactant else "theoretical_mol"]
    return {key: i, "basis": "initial" if reactant else "theoretical", "formula": rows[i]["formula"],
            "temperature_k": t, "pressure_atm": p, "amount_mol": n, "r_l_atm_mol_k": R_L_ATM,
            "volume_l": n * R_L_ATM * t / p}


def csv_text(header, rows):
    stream = io.StringIO(newline="")
    writer = csv.writer(stream, lineterminator="\n")
    writer.writerow(header)
    writer.writerows(rows)
    return stream.getvalue()


def amounts(data):
    fields(data, ("operation", "reaction", "amounts", "gas_reactant_indices", "gas_product_indices", "gas", "measured", "recovery"))
    reaction = data.get("reaction")
    fields(reaction, ("reactants", "products"))
    try:
        balanced = analyze_reaction(reaction)["balanced"]
    except (ValueError, RuntimeError, OverflowError):
        raise ValueError("반응물과 생성물의 화학식, 구조 및 양의 정수 계수를 확인하세요.") from None
    if not balanced:
        raise ValueError("원소 수와 총전하가 일치하는 반응식에 계수를 적용한 뒤 계산하세요.")
    sides, isotope_totals = [], []
    for side in ("reactants", "products"):
        rows, total = [], Counter()
        for part in reaction[side]:
            row, counts = species(part)
            rows.append(row)
            total.update(counts)
        sides.append(rows)
        isotope_totals.append(total)
    if isotope_totals[0] != isotope_totals[1]:
        raise ValueError("양쪽의 명시적 동위원소 수가 일치해야 합니다.")
    reactants, products = sides
    inputs = data.get("amounts")
    if not isinstance(inputs, list) or len(inputs) != len(reactants):
        raise ValueError("모든 반응물의 초기량을 입력하세요.")
    for row, quantity in zip(reactants, inputs):
        fields(quantity, ("value", "unit", "purity_percent"))
        purity = number(quantity.get("purity_percent", 100), "순도(%)", high=100)
        n = pure_moles(quantity, row["molar_mass"]) * (purity / 100)
        row.update(initial_mol=n, purity_percent=purity, ratio_mol=n / row["coefficient"])
    extent = min(row["ratio_mol"] for row in reactants)
    limiting = [i for i, row in enumerate(reactants) if math.isclose(row["ratio_mol"], extent, rel_tol=1e-12)]
    for row in reactants:
        consumed = min(row["initial_mol"], extent * row["coefficient"])
        row.update(consumed_mol=consumed, remaining_mol=row["initial_mol"] - consumed)
        for name in ("initial", "consumed", "remaining"):
            row[name + "_g"] = None if row["molar_mass"] is None else row[name + "_mol"] * row["molar_mass"]
    for row in products:
        n = extent * row["coefficient"]
        row.update(theoretical_mol=n, theoretical_g=None if row["molar_mass"] is None else n * row["molar_mass"])
    result = dict(operation="amounts", inputs=data, units=AMOUNT_UNITS, source=STOICH_SOURCE,
                  assumptions="입력량에 순도를 적용하고 g은 몰 질량으로 나눕니다. 각 반응물의 mol을 계수로 나눈 최솟값이 반응 진행량입니다. "
                              "진행량에 계수를 곱하면 소비량과 이론 생성량을 얻습니다. 부반응이 없고 한계 반응물이 모두 소모된다고 가정합니다.",
                  reactants=reactants, products=products, limiting_indices=limiting, extent_mol=extent)
    if "recovery" in data:
        scenario = data["recovery"]
        fields(scenario, ("product_index", "percent"))
        i = index(scenario.get("product_index"), products)
        percent = number(scenario.get("percent"), "가정 수율(%)", high=100)
        result["recovery"] = dict(product_index=i, percent=percent,
                                  expected_mol=products[i]["theoretical_mol"] * (percent / 100))
    if "measured" in data:
        measured = data["measured"]
        fields(measured, ("product_index", "value", "unit"))
        i = index(measured.get("product_index"), products)
        n = pure_moles(measured, products[i]["molar_mass"])
        theory = products[i]["theoretical_mol"]
        percent = 100 * n / theory if theory else None
        if percent is not None and not math.isfinite(percent):
            raise ValueError("수득률을 표시할 수 있는 수치 범위를 초과했습니다.")
        result["measured"] = dict(measured, measured_mol=n, yield_percent=percent)
    gas = gas_volume(data, reactants, products)
    if gas:
        result.update(gas=gas, source=STOICH_SOURCE + " · NIST CODATA 2022 기체 상수")
    header = ("role", "formula", "coefficient", "molar mass (g/mol)", "input value", "input unit", "purity (%)",
              "initial (mol)", "initial (g)", "n/ν (mol)", "limiting", "consumed (mol)", "consumed (g)",
              "remaining (mol)", "remaining (g)", "theoretical (mol)", "theoretical (g)", "extent (mol)",
              "measured value", "measured unit", "measured (mol)", "yield (%)", "gas basis", "gas amount (mol)",
              "T (K)", "P (atm)", "gas volume (L)")
    rows = []
    for role in ("reactants", "products"):
        for i, r in enumerate(result[role]):
            q = inputs[i] if role == "reactants" else {}
            m = result.get("measured", {})
            if role != "products" or m.get("product_index") != i:
                m = {}
            g = gas if gas and gas.get(role[:-1] + "_index") == i else {}
            rows.append([role, r["formula"], r["coefficient"], r["molar_mass"], q.get("value"), q.get("unit"),
                         r.get("purity_percent"), r.get("initial_mol"), r.get("initial_g"), r.get("ratio_mol"),
                         i in limiting if role == "reactants" else None, r.get("consumed_mol"), r.get("consumed_g"),
                         r.get("remaining_mol"), r.get("remaining_g"), r.get("theoretical_mol"), r.get("theoretical_g"),
                         extent, m.get("value"), m.get("unit"), m.get("measured_mol"), m.get("yield_percent"),
                         g.get("basis"), g.get("amount_mol"), g.get("temperature_k"), g.get("pressure_atm"), g.get("volume_l")])
    if "recovery" in result:
        recovery = result["recovery"]
        header += ("assumed recovery (%)", "expected isolated amount (mol)")
        for i, row in enumerate(rows):
            selected = i == len(reactants) + recovery["product_index"]
            row.extend((recovery["percent"], recovery["expected_mol"]) if selected else (None, None))
    result["csv"] = csv_text(header, rows)
    return result


def kinetics(data):
    model = data.get("model")
    if model not in ("irreversible", "reversible"):
        raise ValueError("비가역 또는 가역 1차 속도 모형을 선택하세요.")
    reversible = model == "reversible"
    allowed = {"operation", "model", "run_label", "a0_m", "b0_m", "kf_s", "duration_s", "points", "arrhenius"}
    fields(data, allowed | ({"kr_s"} if reversible else set()))
    label = data.get("run_label", "실행 1")
    if not isinstance(label, str) or not label.strip() or not label.isprintable() or len(label.encode("utf-16-le", errors="surrogatepass")) > 160:
        raise ValueError("실행 이름은 표시 가능한 문자로 1~80자 이내로 입력하세요.")
    a0 = number(data.get("a0_m"), "A의 초기 농도(mol/L)")
    b0 = number(data.get("b0_m"), "B의 초기 농도(mol/L)")
    duration = number(data.get("duration_s"), "종료 시간(s)", 1e-12)
    count = data.get("points", 101)
    if type(count) is not int or not 2 <= count <= 1001:
        raise ValueError("표본 수는 2~1001의 정수여야 합니다.")
    kf = number(data.get("kf_s"), "정방향 속도 상수(s⁻¹)")
    kr = number(data.get("kr_s"), "역방향 속도 상수(s⁻¹)") if reversible else 0.
    params = data.get("arrhenius", {})
    if "arrhenius" in data:
        keys = {"temperature_k", "reference_k", "ea_forward_kj_mol"}
        fields(params, keys | ({"ea_reverse_kj_mol"} if reversible else set()))
        temp = number(params.get("temperature_k"), "계산 온도(K)", 1e-12)
        ref = number(params.get("reference_k"), "기준 온도(K)", 1e-12)

        def adjusted(k, key):
            ea = number(params.get(key), "활성화 에너지(kJ/mol)", high=1000)
            if not k or temp == ref or ea == 0:
                return k
            exponent = ea * 1000 / R * ((temp - ref) / (ref * temp))
            value = math.exp(math.log(k) + exponent)
            if value == 0:
                raise ValueError("온도 보정 속도 상수가 수치 표현 범위를 벗어났습니다.")
            return value

        kf = adjusted(kf, "ea_forward_kj_mol")
        if reversible:
            kr = adjusted(kr, "ea_reverse_kj_mol")

    rate_sum = kf + kr
    total = a0 + b0
    eq_a = total * (kr / rate_sum) if rate_sum else a0
    eq_b = total * (kf / rate_sum) if rate_sum else b0
    half = math.log(2) / rate_sum if rate_sum else None
    equilibrium = kf / kr if kr else None
    # Bounding the initial and limiting fluxes bounds every point on the curve.
    for value in (rate_sum, half, equilibrium, eq_a * kf, eq_b * kr, a0 * kf, b0 * kr):
        if value is not None and not math.isfinite(value):
            raise ValueError("속도 또는 반감기가 표시 가능한 수치 범위를 벗어났습니다.")
    points = []
    for i in range(count):
        t = duration * (i / (count - 1))
        remaining = math.exp(-rate_sum * t)
        converted = -math.expm1(-rate_sum * t)
        a = a0 * remaining + eq_a * converted
        b = b0 * remaining + eq_b * converted
        points.append(dict(time_s=t, a_m=a, b_m=b, forward_m_s=kf*a, reverse_m_s=kr*b))
    assumptions = ("A와 B는 닫힌 계에서 일정한 부피와 온도로 1:1 전환되는 가상 물질입니다. "
                   "입력한 1차 속도 상수로 농도와 순간 속도를 계산합니다. ")
    if reversible:
        assumptions += "반감기는 평형과의 농도 차이가 절반이 되는 시간입니다."
    if not rate_sum:
        assumptions += " 반응이 정지하여 초기 농도가 유지되고 반감기는 정의되지 않습니다."
    header = ("run_label", "model", "A0 (mol/L)", "B0 (mol/L)", "kf_ref (s^-1)", "kr_ref (s^-1)",
              "Tref (K)", "T (K)", "Ea_forward (kJ/mol)", "Ea_reverse (kJ/mol)", "kf (s^-1)", "kr (s^-1)",
              "duration (s)", "half-life (s)", "K (1)", "time (s)", "A (mol/L)", "B (mol/L)",
              "forward (mol/(L s))", "reverse (mol/(L s))")
    metadata = [label, model, a0, b0, data["kf_s"], data.get("kr_s"), params.get("reference_k"),
                params.get("temperature_k"), params.get("ea_forward_kj_mol"), params.get("ea_reverse_kj_mol"),
                kf, kr, duration, half, equilibrium]
    return dict(operation="kinetics", model=model, inputs=data, run_label=label, source=MODEL_SOURCE,
                assumptions=assumptions.strip(), units=KINETIC_UNITS, kf_s=kf, kr_s=kr, half_life_s=half,
                equilibrium_constant=equilibrium, equilibrium_a_m=eq_a, equilibrium_b_m=eq_b,
                equilibrium_forward_m_s=eq_a*kf, equilibrium_reverse_m_s=eq_b*kr, points=points,
                csv=csv_text(header, (metadata + list(p.values()) for p in points)))


def simulate(data):
    if not isinstance(data, dict):
        raise ValueError("시뮬레이션 요청 형식이 올바르지 않습니다.")
    operation = data.get("operation")
    if operation == "amounts":
        return amounts(data)
    if operation == "kinetics":
        return kinetics(data)
    if operation == "presets":
        fields(data, ("operation",))
        return dict(operation=operation, presets=presets())
    raise ValueError("지원하는 시뮬레이션 항목을 선택하세요.")
