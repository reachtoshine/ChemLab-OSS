"""Closed-sample educational decay models. Time is measured in SI seconds."""
from bisect import bisect_right
import csv
import io
import math
import random
import re
import statistics

import numpy as np

from .constants import AVOGADRO

LN2 = math.log(2.0)
STEPS = 80
SOURCE = "https://www-pub.iaea.org/mtcd/publications/pdf/te_1363_web.pdf"
MODEL = "chemlab-decay-1"


def number(value, label, low=0.0, high=1e100):
    if isinstance(value, bool) or not isinstance(value, (int, float)) or not low <= value <= high:
        raise ValueError(f"{label} 값이 허용 범위를 벗어났습니다 ({low:g} ~ {high:g}).")
    return float(value)


def integer(value, label, low, high):
    result = number(value, label, low, high)
    if result != int(result):
        raise ValueError(f"{label} 값은 정수여야 합니다.")
    return int(result)


def rate(half):
    return 0.0 if half is None else LN2 / number(half, "반감기(s)", 1e-100)


def initial(data):
    amount = number(data.get("amount", 1000), "초기량")
    unit = data.get("unit", "count")
    if unit == "g":
        amount /= number(data.get("molar_mass"), "몰 질량(g/mol)", 1e-12, 1e6)
    elif unit not in ("count", "mol"):
        raise ValueError("초기량 단위는 개, mol 또는 g를 선택하세요.")
    return amount if unit == "count" else amount * AVOGADRO


def single(data, times):
    half = data.get("half_life_s", 10)
    lam = rate(half)
    n0 = initial(data)
    fraction = number(data.get("target_fraction", 0.5), "목표 잔존 비율", 1e-100, 1)
    points = []
    for elapsed in times:
        exponent = -lam * elapsed
        survival = math.exp(exponent)
        remaining = n0 * survival
        points.append(dict(population=remaining, activity_bq=lam * remaining,
                           remaining_fraction=survival, decayed_fraction=-math.expm1(exponent)))
    result = dict(points=points, half_life_s=half, decay_constant_s_inv=lam,
                  target_time_s=0.0 if fraction == 1 else (-math.log(fraction) / lam if lam else None),
                  series=[dict(key="population", name="기대 잔존 핵 수")])
    if data["operation"] == "decayStochastic":
        if data.get("unit", "count") != "count":
            raise ValueError("무작위 모형은 개 단위의 정수 핵 수를 사용합니다.")
        count = integer(n0, "모의 핵 수", 0, 2000)
        seed = integer(data.get("seed", 42), "시드", 0, 2147483647)
        runs = integer(data.get("repeats", 12), "반복 횟수", 2, 32)
        rng = random.Random(seed)
        samples = [[] for _ in times]
        for r in range(runs):
            events = sorted(rng.expovariate(lam) for _ in range(count)) if lam else []
            if r == 0:
                result["event_times_s"] = events[:bisect_right(events, times[-1])]
            for sample, elapsed in zip(samples, times):
                sample.append(count - bisect_right(events, elapsed))
        for p, sample in zip(points, samples):
            p.update(sample=sample[0], sample_mean=statistics.mean(sample), sample_sd=statistics.stdev(sample))
        result["series"].extend([dict(key="sample", name="첫 시행"), dict(key="sample_mean", name="반복 평균")])
        result.update(seed=seed, repeats=runs)
    return result


# Abstract teaching examples. Rates and branching ratios here are illustrative.
EXAMPLES = {
    "sequential": [("A", 10, [("I", 1)]), ("I", 10, [("P", 1)]), ("P", None, [])],
    "branching": [("A", 10, [("B", .7), ("C", .3)]), ("B", None, []), ("C", None, [])],
    "incomplete": [("A", 10, [("B", .6)]), ("B", None, [])],
}


def graph(data):
    nodes = data.get("nodes")
    if nodes is None and data.get("example") == "silicon32":
        from .nuclides import catalog
        records = catalog()
        ids = ["Si-32", "P-32", "S-32"]
        nodes = []
        for i, name in enumerate(ids):
            record = records[name]
            branches = []
            if i < len(ids)-1:
                if record["branches"] != "B-=100" or record["half_life_s"] is None:
                    raise ValueError("평가 자료에서 연속 베타 붕괴 분기를 확인할 수 없습니다.")
                branches.append(dict(to=ids[i+1], fraction=1))
            elif not record["stable"]:
                raise ValueError("사슬 끝의 안정 여부를 확인할 수 없습니다.")
            nodes.append(dict(id=name, half_life_s=record["half_life_s"], branches=branches))
    if nodes is None:
        example = data.get("example", "sequential")
        if not isinstance(example, str) or example not in EXAMPLES:
            raise ValueError("등록된 사슬 예시를 선택하세요.")
        nodes = [dict(id=n, half_life_s=h, branches=[dict(to=k, fraction=f) for k, f in b])
                 for n, h, b in EXAMPLES[example]]
    if not isinstance(nodes, list) or not 1 <= len(nodes) <= 12:
        raise ValueError("붕괴 사슬에는 1~12개 상태가 필요합니다.")
    names, rates = [], []
    for node in nodes:
        if not isinstance(node, dict) or "half_life_s" not in node:
            raise ValueError("각 상태의 반감기 또는 안정 여부를 지정하세요.")
        name = node.get("id")
        if not isinstance(name, str) or not re.fullmatch(r"[A-Za-z0-9가-힣][A-Za-z0-9가-힣_-]{0,23}", name) or name in names:
            raise ValueError("각 상태에는 고유한 이름이 필요합니다.")
        names.append(name)
        rates.append(rate(node["half_life_s"]))
    matrix = np.zeros((len(names)+1, len(names)+1))
    warnings = []
    for i, node in enumerate(nodes):
        branches = node.get("branches", [])
        if not isinstance(branches, list) or len(branches) > 12 or (rates[i] == 0 and branches):
            raise ValueError("붕괴 분기 목록을 확인하세요. 안정 상태에는 분기가 없습니다.")
        fractions = []
        for branch in branches:
            if not isinstance(branch, dict) or not isinstance(branch.get("to"), str):
                raise ValueError("분기에 딸핵 이름이 필요합니다.")
            f = number(branch.get("fraction"), "분기 비율", 0, 1)
            dest = branch["to"]
            if dest == names[i]:
                raise ValueError("자기 자신으로 향하는 붕괴는 지원하지 않습니다.")
            if dest not in names:
                warnings.append(f"{names[i]} → {dest[:24]}: 딸핵 자료가 없어 추적 밖으로 계산합니다.")
            matrix[names.index(dest) if dest in names else -1, i] += f * rates[i]
            fractions.append(f)
        total = math.fsum(fractions)
        if total > 1:
            raise ValueError("분기 비율 합계가 1을 초과했습니다.")
        if rates[i] and total < 1:
            matrix[-1, i] += (1-total) * rates[i]
            warnings.append(f"{names[i]}의 미지정 분기 비율 {1-total:.6g}은 추적 밖으로 표시합니다.")
        matrix[i, i] = -rates[i]
    return names, rates, matrix, warnings, nodes


def transition(generator, dt):
    """Uniformize a CTMC, then square small stochastic steps to the interval."""
    maximum = float(np.max(-np.diag(generator)))
    identity = np.eye(len(generator))
    if not maximum or not dt:
        return identity
    mu = maximum * dt
    halvings = max(0, math.ceil(math.log2(mu))) if mu else 0
    x = math.ldexp(mu, -halvings)
    jump = identity + generator / maximum
    term = identity * math.exp(-x)
    result = term.copy()
    for j in range(1, 24):  # x <= 1. Poisson tail at 24 is below 2e-24.
        term = (jump @ term) * (x/j)
        result += term
    for _ in range(halvings):
        result = result @ result
        result /= result.sum(axis=0)
    return result


def chain(data, times):
    names, rates, matrix, warnings, nodes = graph(data)
    state = np.zeros(len(names)+1)
    state[0] = initial(data)
    step = transition(matrix, times[1])
    points = []
    for index in range(len(times)):
        if index:
            state = step @ state
        p = dict(outside=float(state[-1]))
        for i, lam in enumerate(rates):
            p[f"n{i}"] = float(state[i])
            p[f"a{i}_bq"] = float(state[i]*lam)
        p["activity_bq"] = math.fsum(p[f"a{i}_bq"] for i in range(len(names)))
        points.append(p)
    series = [dict(key=f"n{i}", name=name) for i, name in enumerate(names)]
    if warnings:
        series.append(dict(key="outside", name="추적 밖"))
    return dict(points=points, series=series, nodes=nodes, warnings=warnings)


def explore(data):
    op = data.get("operation")
    duration = number(data.get("duration_s", 50), "관찰 시간(s)")
    start = number(data.get("start_s", 0), "초기 시각(s)")
    times = [duration * (i/STEPS) for i in range(STEPS+1)]
    if duration and any(start+b <= start+a for a, b in zip(times, times[1:])):
        raise ValueError("관찰 간격이 초기 시각의 수치 정밀도보다 작습니다.")
    if op == "decayChain":
        result = chain(data, times)
        if data.get("example") == "silicon32" and "nodes" not in data:
            from .nuclides import VERSION
            result["dataset"] = VERSION
    elif op in ("decaySingle", "decayStochastic"):
        result = single(data, times)
    else:
        raise ValueError("지원하지 않는 붕괴 모형입니다.")
    for p, t in zip(result["points"], times):
        p["time_s"] = start+t
    output = io.StringIO(newline="")
    writer = csv.DictWriter(output, fieldnames=["time_s"]+[k for k in result["points"][0] if k != "time_s"])
    labels = {k:k for k in writer.fieldnames}
    for i, node in enumerate(result.get("nodes", [])):
        labels[f"n{i}"] = f"{node['id']}_count"
        labels[f"a{i}_bq"] = f"{node['id']}_activity_Bq"
    writer.writerow(labels)
    writer.writerows(result["points"])
    result.update(operation=op, model_version=MODEL, source=SOURCE, inputs=data.copy(), csv=output.getvalue())
    return result
