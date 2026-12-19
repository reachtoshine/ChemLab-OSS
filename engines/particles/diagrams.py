"""Original directed, labelled teaching diagrams, using conventional particle flow."""
from .atlas import ROWS, balance


def vertex(incoming, outgoing):
    for side in (incoming, outgoing):
        if not isinstance(side, list) or not 1 <= len(side) <= 3 or any(
                not isinstance(x, str) or x not in ROWS for x in side):
            raise ValueError("각 쪽에서 도감의 입자를 1~3개 선택하세요.")
    # Treat external legs as all incoming via crossing.
    legs = sorted([*incoming, *(ROWS[x]["anti"] for x in outgoing)])
    allowed = {}
    for k, r in ROWS.items():
        if r["family"] in ("쿼크", "렙톤"):
            for boson, condition, interaction in (
                    ("gamma", r["charge"] != "0", "전자기"), ("g", r["family"] == "쿼크", "강한"),
                    ("z", True, "약한"), ("h", r["mass_gev"] is not None, "유카와")):
                if condition:
                    allowed[tuple(sorted((k, r["anti"], boson)))] = interaction
    for up, down in (("u","d"), ("c","s"), ("t","b"), ("nue","e"), ("numu","mu"), ("nutau","tau")):
        a, b = up, down
        allowed[tuple(sorted((a,ROWS[b]["anti"],"w-")))] = "약한"
        allowed[tuple(sorted((ROWS[a]["anti"],b,"w+")))] = "약한"
    allowed[("g","g","g")] = "강한"
    interaction = allowed.get(tuple(legs))
    graph = {}
    if interaction:
        nodes = {"v0": {"x": .50, "y": .50}}
        lines = []
        for side, members, x in (("i", incoming, .12), ("o", outgoing, .88)):
            for i, member in enumerate(members):
                key = f"{side}{i}"
                nodes[key] = {"x": x, "y": (i + 1) / (len(members) + 1)}
                start, end = (key, "v0") if side == "i" else ("v0", key)
                lines.append(dict(start=start, end=end, particle=member, virtual=False))
        label = " → ".join(" + ".join(ROWS[p]["symbol"] for p in side) for side in (incoming, outgoing))
        graph = dict(nodes=nodes, lines=lines, vertices=[dict(**nodes["v0"], balance=balance(incoming,outgoing),label=label)],
                     steps=["외부선은 선택한 꼭짓점의 다리입니다. 실제 자유 입자 과정의 운동학을 가정하지 않습니다."])
    return dict(graph=graph, supported=bool(interaction), interaction=interaction, balance=balance(incoming,outgoing),
                explanation="국소 결합 형태가 이 도감의 규칙에 맞습니다. 색·스핀·운동량 및 전체 진폭은 별도 조건입니다."
                if interaction else "지원하는 꼭짓점 목록에 없습니다. 보존량만으로 결합을 확정할 수 없습니다.")


def diagram(k, name, interaction, incoming, outgoing, internal, left_in, left_out, steps):
    """Split external legs across two vertices. Internal particle travels left to right in this convention."""
    vertices = [dict(x=.38,y=.40),dict(x=.64,y=.63)]
    lines = [dict(particle=internal, start="v0", end="v1", virtual=True)]
    nodes = {f"v{i}":v for i,v in enumerate(vertices)}
    for side, parts, assigned, x in (("i",incoming,left_in,.10),("o",outgoing,left_out,.90)):
        for j, p in enumerate(parts):
            ref = f"{side}{j}"
            nodes[ref] = dict(x=x, y=(j+1)/(len(parts)+1))
            v = "v0" if j in assigned else "v1"
            start,end = (ref,v) if side=="i" else (v,ref)
            lines.append(dict(particle=p, start=start,end=end,virtual=False))
    for i,v in enumerate(vertices):
        ref = f"v{i}"
        ins = [l["particle"] for l in lines if l["end"]==ref]
        outs = [l["particle"] for l in lines if l["start"]==ref]
        v["balance"] = balance(ins,outs)
        v["label"] = " + ".join(ROWS[p]["symbol"] for p in ins) + " → " + " + ".join(ROWS[p]["symbol"] for p in outs)
    return dict(id=k,name=name,interaction=interaction,incoming=incoming,outgoing=outgoing,
                balance=balance(incoming,outgoing),steps=steps,vertices=vertices,nodes=nodes,lines=lines)


PROCESSES = [
    diagram("annihilation","전자·양전자 소멸","전자기",["e","~e"],["gamma","gamma"],"e",
            {0},{0},["전자 교환선을 포함하는 두 광자 최종상태의 한 기여입니다.","최종 광자선을 맞바꾼 기여도 함께 고려합니다."]),
    diagram("annihilation-exchange","전자·양전자 소멸 · 광자 교환 항","전자기",["e","~e"],["gamma","gamma"],"e",
            {0},{1},["다른 외부 광자선을 전자 쪽 꼭짓점에 연결합니다.","관측 확률에는 두 기여의 간섭이 포함됩니다."]),
    diagram("pair","두 광자의 쌍생성","전자기",["gamma","gamma"],["~e","e"],"e",
            {0},{0},["충돌하는 두 광자는 질량중심 에너지를 제공할 수 있습니다.","문턱은 √s = 2mₑc²입니다. 진공에서 단일 실광자는 홀로 쌍을 만들 수 없습니다."]),
    diagram("muon","뮤온 붕괴","약한",["mu"],["numu","e","~nue"],"w-",{0},{0},
            ["뮤온 렙톤선이 뮤온 중성미자선으로 이어집니다.","내부 가상 W⁻가 전자와 전자 반중성미자 꼭짓점을 연결합니다."]),
    diagram("beta","베타 마이너스 · 쿼크","약한",["d"],["u","e","~nue"],"w-",{0},{0},
            ["중성자 안의 d 쿼크가 u로 전환되어 양성자의 원자가 구성이 됩니다.","가상 W⁻ 교환으로 전자와 전자 반중성미자가 생성됩니다. 자유 쿼크 붕괴 그림으로 해석하지 않습니다."]),
    diagram("betaplus","베타 플러스 · 쿼크","약한",["u"],["d","~e","nue"],"w+",{0},{0},
            ["결합된 양성자 안에서 u가 d로 바뀝니다.","핵의 질량 차이가 허용할 때 양전자와 전자 중성미자가 방출됩니다. 자유 양성자에는 에너지가 부족합니다."]),
    diagram("pion","양전하 파이온 붕괴","약한",["u","~d"],["~mu","numu"],"w+",{0,1},set(),
            ["파이온의 원자가 u와 반 d가 약한 꼭짓점에 참여합니다.","가상 W⁺ 교환이 양의 뮤온과 뮤온 중성미자에 연결됩니다. 강입자 내부 동역학은 생략합니다."]),
    diagram("scattering","전자·뮤온 탄성 산란","전자기",["e","mu"],["e","mu"],"gamma",{0},{0},
            ["두 대전 입자가 가상 광자를 교환합니다.","외부 입자의 종류는 유지되며 운동량이 전달됩니다."]),
    diagram("strong","서로 다른 맛의 쿼크 산란","강한",["u","d"],["u","d"],"g",{0},{0},
            ["서로 다른 맛의 쿼크선이 가상 글루온에 연결됩니다.","색이 교환될 수 있습니다. 자유 쿼크를 직접 관측하는 실험 그림은 아닙니다."]),
]

