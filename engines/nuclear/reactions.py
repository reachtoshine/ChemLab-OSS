"""Curated low-energy and stellar examples. Numerical Q uses bare nuclei."""
from .constants import ELECTRON_U, NEUTRON_U, U_MEV

# token: (charge, baryon number, electron lepton number, mass in u)
LIGHT = {"e⁻":(-1,0,1,ELECTRON_U), "e⁺":(1,0,-1,ELECTRON_U), "νₑ":(0,0,1,0),
         "ν̄ₑ":(0,0,-1,0), "γ":(0,0,0,0), "n":(0,1,0,NEUTRON_U)}
EXAMPLES = {
    "c14": (["C-14"], ["N-14","e⁻","ν̄ₑ"], "베타 마이너스 · 중성자가 양성자로 바뀌고 전자와 전자 반중성미자가 나옵니다."),
    "na22": (["Na-22"], ["Ne-22","e⁺","νₑ","γ"], "베타 플러스 뒤 들뜬 네온의 감마 전이까지 합친 예입니다. Q는 양전자 운동 에너지 하나에 해당하지 않습니다."),
    "be7": (["Be-7","e⁻"], ["Li-7","νₑ"], "전자 포획 · 핵이 전자를 흡수해 양성자가 중성자로 바뀝니다. 계산은 자유 전자의 질량을 사용하며 전자 껍질 보정은 생략합니다."),
    "tc99m": (["Tc-99m"], ["Tc-99","γ"], "이성질핵 전이 · 양성자와 중성자 수가 그대로입니다. 그림은 순 광자 방출을 나타내며 실제 준위 계단과 내부 전환은 생략합니다."),
    "alpha": (["Be-8"], ["He-4","He-4"], "매우 짧게 존재하는 베릴륨-8 핵이 두 알파 입자로 분해됩니다."),
    "pp1": (["H-1","H-1"], ["H-2","e⁺","νₑ"], "태양의 양성자-양성자 연쇄 첫 단계에는 약한 상호작용이 필요합니다. 양전자의 후속 소멸 에너지는 제외합니다."),
    "pp2": (["H-2","H-1"], ["He-3","γ"], "중수소 핵이 양성자를 포획하여 헬륨-3과 광자가 생성됩니다."),
    "pp3": (["He-3","He-3"], ["He-4","H-1","H-1"], "pp I 갈래에서는 헬륨-3 두 개가 반응해 헬륨-4와 양성자 두 개를 만듭니다."),
    "capture": (["H-1","n"], ["H-2","γ"], "양성자가 중성자를 포획한 뒤 광자를 내보내 중수소 핵이 됩니다."),
}


def example(key, records):
    if not isinstance(key,str) or key not in EXAMPLES:
        raise ValueError("등록된 핵반응 예를 선택하세요.")
    starts, ends, note = EXAMPLES[key]
    def totals(side):
        values = []
        for token in side:
            if token in LIGHT:
                values.append(LIGHT[token])
            else:
                r = records[token]
                values.append((r["z"],r["a"],0,r["nucleus_u"]))
        return [sum(column) for column in zip(*values)]
    left, right = totals(starts), totals(ends)
    return dict(example=key, starts=starts, ends=ends, explanation=note, initial=left[:3],
                final=right[:3], conserved=left[:3]==right[:3], q_mev=(left[3]-right[3])*U_MEV)

