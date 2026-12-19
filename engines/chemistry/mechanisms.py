"""Classroom mechanisms and constant-volume, consecutive first-order kinetics."""
import math


EXAMPLES = {
    "ester": dict(
        title="아세트산 에틸의 비누화",
        intermediate="사면체 중간체 CH₃C(OH)(O⁻)OC₂H₅",
        steps=[
            dict(title="친핵성 첨가", equation="CH₃COOC₂H₅ + OH⁻ → CH₃C(OH)(O⁻)OC₂H₅",
                 change="수산화 이온의 산소와 아실 탄소가 결합하고 C=O가 단일 결합이 됩니다."),
            dict(title="중간체 붕괴", equation="CH₃C(OH)(O⁻)OC₂H₅ → CH₃COOH + C₂H₅O⁻",
                 change="카보닐 이중 결합이 다시 생기고 탄소와 에톡시 산소 사이의 결합이 끊어집니다."),
            dict(title="양성자 이동", equation="CH₃COOH + C₂H₅O⁻ → CH₃COO⁻ + C₂H₅OH",
                 change="에톡사이드가 아세트산에서 양성자를 받아 에탄올이 됩니다."),
        ],
        assumptions="이 예에서는 A, I, P를 에스터, 사면체 중간체, 아세트산 이온으로 대응시킵니다. "
                    "수산화 이온이 과량이라고 가정하고 중간체 붕괴와 빠른 양성자 이동을 한 단계로 묶습니다.",
        source="OpenStax Organic Chemistry §21.6 · 에스터 가수분해",
        source_url="https://openstax.org/books/organic-chemistry/pages/21-6-chemistry-of-esters"),
    "carbonate": dict(
        title="수용액의 이산화 탄소와 탄산",
        intermediate="탄산 H₂CO₃",
        steps=[
            dict(title="이산화 탄소의 수화", equation="CO₂(aq) + H₂O(l) ⇌ H₂CO₃(aq)",
                 change="물의 산소가 탄소에 결합하고 C=O 하나가 C–OH로 바뀝니다."),
            dict(title="탄산의 첫 번째 산 해리", equation="H₂CO₃(aq) + H₂O(l) ⇌ HCO₃⁻(aq) + H₃O⁺(aq)",
                 change="탄산의 O–H에서 물로 양성자가 이동합니다. 탄산수소 이온의 탄소 골격은 유지됩니다."),
        ],
        assumptions="실제 수용액에서는 두 단계 모두 가역적이며 조성은 pH에 따라 달라집니다. "
                    "곡선은 CO₂, H₂CO₃, HCO₃⁻에 대응하는 가상 정방향 모형으로 역반응과 두 번째 해리를 생략합니다.",
        source="USGS · 수용액 탄산 평형",
        source_url="https://pubs.usgs.gov/of/2003/ofr-03-210/Section508/IB_Fundamentals-508.pdf"),
}


def number(payload, key, label, lo, hi):
    value = payload[key]
    if type(value) not in (int, float) or not lo <= value <= hi:
        raise ValueError(f"{label}에 {lo:g} 이상 {hi:g} 이하의 유한한 수를 입력하세요.")
    return float(value)


def fractions(k1, k2, t):
    x, y = k1 * t, k2 * t
    slow, fast = sorted((x, y))
    gap = fast - slow
    # Integral of exp(-k1*s - k2*(t-s)). Its limit at equal rates is t exp(-k*t).
    kernel = math.exp(-slow) * (-math.expm1(-gap) / gap if gap else 1.0)
    intermediate = x * kernel
    if fast < 0.05:
        # P starts at order x*y. A direct difference of two linear terms loses it.
        series, homogeneous, factorial = 0.5, 1.0, 2
        for n in range(1, 9):
            homogeneous = x * homogeneous + y**n
            factorial *= n + 2
            series += (-1)**n * homogeneous / factorial
        product = x * y * series
    else:
        # The product fraction is symmetric under exchange of the two rates.
        product = -math.expm1(-slow) - slow * kernel
    return math.exp(-x), intermediate, max(0.0, product)


def mechanism(payload):
    if not isinstance(payload, dict):
        raise ValueError("메커니즘 계산 입력을 확인하세요.")
    if payload.get("operation") == "equilibrium":
        if set(payload) != {"operation", "temperature_k", "k_standard"}:
            raise ValueError("절대온도와 무차원 표준 평형 상수를 입력하세요.")
        temp = number(payload, "temperature_k", "절대온도(K)", 1, 5000)
        constant = number(payload, "k_standard", "표준 평형 상수", 1e-300, 1e300)
        return dict(operation="equilibrium", version=1, temperature_k=temp, k_standard=constant,
                    delta_g_kj_mol=-8.31446261815324e-3 * temp * math.log(constant),
                    source="IUPAC Gold Book · 표준 평형 상수",
                    source_url="https://goldbook.iupac.org/terms/view/S05915")
    if payload.get("operation") != "trajectory" or set(payload) != {
            "operation", "example", "a0_m", "k1_s", "k2_s", "duration_s"}:
        raise ValueError("반응 예제와 연속 1차 모형의 입력을 확인하세요.")
    example = payload["example"]
    if not isinstance(example, str) or example not in EXAMPLES:
        raise ValueError("목록에 있는 메커니즘 예제를 선택하세요.")
    a0 = number(payload, "a0_m", "시작 농도(mol/L)", 0, 1000)
    k1 = number(payload, "k1_s", "첫 번째 속도 상수(s⁻¹)", 0, 1e6)
    k2 = number(payload, "k2_s", "두 번째 속도 상수(s⁻¹)", 0, 1e6)
    duration = number(payload, "duration_s", "시간(s)", 1e-6, 1e7)
    points = []
    for j in range(101):
        t = duration * (j / 100)
        a, i, p = fractions(k1, k2, t)
        points.append(dict(time_s=t, a_m=a0*a, i_m=a0*i, p_m=a0*p))
    return dict(operation="trajectory", version=1,
                inputs=dict(example=example, a0_m=a0, k1_s=k1, k2_s=k2, duration_s=duration),
                points=points, **EXAMPLES[example])
