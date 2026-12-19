"""Curated Standard Model quantum numbers and explicitly scoped kinematics."""
from fractions import Fraction
from math import hypot, pi

from .pdg2025 import MASS_WIDTH

SOURCE = "PDG 2025 · S. Navas 외, Phys. Rev. D 110, 030001 (2024), 2025 갱신"
VERSION = "pdg2025-chemlab-1"
HBAR_GEV_S = 6.62607015e-34 / (2 * pi * 1.602176634e-10)
ROWS = {}


def register(key, pid, ko, en, symbol, anti, anti_symbol, family, spin, q=0, gen=None,
             valence="", detail="", decay="", anti_decay=""):
    quark = family == "쿼크"
    lepton = family == "렙톤"
    baryon = Fraction(1, 3) if quark else int(family == "바리온")
    modes = []
    if q or key == "gamma":
        modes.append("전자기")
    if quark or family in ("바리온", "중간자") or key == "g":
        modes.append("강한")
    if quark or lepton or family in ("바리온", "중간자") or key in ("w+", "z", "h"):
        modes.append("약한")
    mass, plus, minus, width, width_plus, width_minus = MASS_WIDTH[pid]
    lifetime = HBAR_GEV_S / width if width else None
    for conjugate in (False, True) if key != anti else (False,):
        k = anti if conjugate else key
        name = ("양전자" if key == "e" else "반" + ko) if conjugate else ko
        if key == "w+" and conjugate:
            name = "음의 W 보손"
        constituents = valence.split()
        if conjugate:
            constituents = [x[1:] if x.startswith("~") else "~" + x for x in constituents]
        sign = -1 if conjugate else 1
        ROWS[k] = dict(id=k, pdg_id=sign * pid, name=name, english=("anti-" if conjugate else "") + en,
                       symbol=anti_symbol if conjugate else symbol, anti=key if conjugate else anti,
                       family=family, generation=gen, spin=spin, charge=str(sign * Fraction(q)),
                       baryon=str(sign*baryon), lepton=int(lepton)*sign, interactions=modes,
                       mass_gev=mass, mass_plus=plus, mass_minus=minus, mean_lifetime_s=lifetime,
                       width_gev=width, width_plus=width_plus, width_minus=width_minus,
                       mass_status="모형값" if pid in (21, 22) else "맛 상태" if mass is None else "평가값",
                       valence=constituents, detail=detail, decay=anti_decay if conjugate else decay)


for key, pid, ko, name, q, gen in (
    ("u",2,"위","up","2/3",1), ("d",1,"아래","down","-1/3",1),
    ("c",4,"맵시","charm","2/3",2), ("s",3,"기묘","strange","-1/3",2),
    ("t",6,"꼭대기","top","2/3",3), ("b",5,"바닥","bottom","-1/3",3)):
    convention = ("MS̄ 질량, 척도 2 GeV" if key in "uds" else
                  "사건 운동학에서 추출한 질량" if key == "t" else "MS̄ 질량, 자체 질량 척도")
    register(key,pid,ko+" 쿼크",name+" quark",key,"~"+key,key+"̄","쿼크","1/2",q,gen,detail=convention)


for gen, (key,pid,ko,en,symbol,flavor) in enumerate([
        ("e",11,"전자","electron","e","ₑ"), ("mu",13,"뮤온","muon","μ","μ"),
        ("tau",15,"타우","tau","τ","τ")], 1):
    register(key,pid,ko,en,symbol+"⁻","~"+key,symbol+"⁺","렙톤","1/2",-1,gen)
    register("nu"+key,pid+1,ko+" 중성미자",en+" neutrino","ν"+flavor,"~nu"+key,"ν̄"+flavor,
             "렙톤","1/2",0,gen,detail="맛 상태는 여러 질량 고유상태가 중첩된 상태입니다. 반중성미자 표기는 약한 반응에서의 구별이며 마요라나 여부는 미확정입니다.")


register("gamma",22,"광자","photon","γ","gamma","γ","게이지 보손","1",detail="전자기 상호작용의 매개 입자입니다.")
register("g",21,"글루온","gluon","g","g","g","게이지 보손","1",detail="색 SU(3)의 여덟 독립 상태가 하나의 글루온 다중항을 이룹니다. 색 기저의 켤레 상태는 같은 다중항 안에 있습니다.")
register("w+",24,"양의 W 보손","W boson","W⁺","w-","W⁻","게이지 보손","1",1)
register("z",23,"Z 보손","Z boson","Z⁰","z","Z⁰","게이지 보손","1")
register("h",25,"힉스 보손","Higgs boson","H","h","H","스칼라 보손","0",detail="전기약 대칭 깨짐과 관련된 스핀 0의 들뜸입니다.")


def hadron(key,pid,ko,en,symbol,anti_symbol,family,spin,valence,decays,detail=""):
    constituents = valence.split()
    q = sum(Fraction(ROWS[x]["charge"]) for x in constituents)
    anti = key if symbol == anti_symbol else "~"+key
    register(key,pid,ko,en,symbol,anti,anti_symbol,family,spin,q,valence=valence,
             decay=decays[0],anti_decay=decays[1],detail=detail)


hadron("p",2212,"양성자","proton","p","p̄","바리온","1/2","u u d",("붕괴 미관측","붕괴 미관측"))
hadron("n",2112,"중성자","neutron","n","n̄","바리온","1/2","u d d",("p + e⁻ + ν̄ₑ","p̄ + e⁺ + νₑ"))
hadron("lambda",3122,"람다 바리온","lambda baryon","Λ","Λ̄","바리온","1/2","u d s",("p + π⁻","p̄ + π⁺"))
hadron("pi+",211,"양전하 파이온","charged pion","π⁺","π⁻","중간자","0","u ~d",("μ⁺ + νμ","μ⁻ + ν̄μ"))
hadron("pi0",111,"중성 파이온","neutral pion","π⁰","π⁰","중간자","0","",("γ + γ",""),"(uū − dd̄)/√2 · 아이소스핀 대칭 근사")
hadron("k+",321,"양전하 케이온","charged kaon","K⁺","K⁻","중간자","0","u ~s",("μ⁺ + νμ","μ⁻ + ν̄μ"))
hadron("k0",311,"중성 케이온","neutral kaon","K⁰","K̄⁰","중간자","0","d ~s",("K 단수명·장수명 성분으로 전파","K 단수명·장수명 성분으로 전파"))
hadron("D0",421,"중성 디 중간자","neutral D meson","D⁰","D̄⁰","중간자","0","c ~u",("K⁻ + π⁺","K⁺ + π⁻"))


def balance(incoming, outgoing):
    result = {}
    for key in ("charge", "baryon", "lepton"):
        a, b = [sum((Fraction(ROWS[p][key]) for p in side), Fraction()) for side in (incoming,outgoing)]
        result[key] = dict(before=str(a), after=str(b), conserved=a == b)
    return result


def kinematics(mass, momentum):
    for x in (mass, momentum):
        if type(x) not in (float, int) or not 0 <= x <= 1e100:
            raise ValueError("질량과 운동량 크기에 0 이상 10¹⁰⁰ 이하의 유한한 수를 입력하세요.")
    energy = hypot(mass, momentum)
    if energy == 0:
        raise ValueError("질량 없는 입자에는 양의 운동량이 필요합니다.")
    return dict(mass_gev=mass, momentum_gev_c=momentum, energy_gev=energy,
                beta=momentum/energy, kinetic_gev=momentum*(momentum/energy)/(1+mass/energy))


def explore(data):
    from .diagrams import PROCESSES, vertex
    op = data.get("operation")
    if op == "particle_catalog":
        payload = dict(particles=list(ROWS.values()), processes=PROCESSES)
    elif op == "particle_kinematics":
        payload = kinematics(data.get("mass_gev"), data.get("momentum_gev_c"))
    elif op == "particle_vertex":
        payload = vertex(data.get("incoming"), data.get("outgoing"))
    else:
        raise ValueError("지원하지 않는 입자 계산입니다.")
    return dict(operation=op, dataset=VERSION, source=SOURCE, **payload)

