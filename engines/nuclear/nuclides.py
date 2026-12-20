"""Offline evaluated nuclear states from NUBASE2020. See docs/nuclides.md."""
from functools import lru_cache
import math
from pathlib import Path
import re
import sys

from .constants import ELECTRON_U, JULIAN_YEAR_S, NEUTRON_U, PROTON_U, RADIUS_FM, U_KG, U_MEV
from .elements import ELEMENTS
from .prepare_nuclides import installed_table, read_verified_table

VERSION = "NUBASE2020"
PROVENANCE = "F.G. Kondev et al., Chinese Physics C 45, 030001 (2021), doi:10.1088/1674-1137/abddae · CC BY 3.0"
UNITS = {"s": 1, "m": 60, "h": 3600, "d": 86400, "y": JULIAN_YEAR_S}
UNITS.update({p+"s": 10.0**e for p, e in zip("munpfazy", range(-3, -25, -3))})
UNITS.update({p+"y": JULIAN_YEAR_S*10.0**e for p, e in zip("kMGTPEZY", range(3, 25, 3))})
SUP = str.maketrans("⁰¹²³⁴⁵⁶⁷⁸⁹", "0123456789")
SUB = str.maketrans("₀₁₂₃₄₅₆₇₈₉", "0123456789")
ALIASES = {name.casefold(): sym for sym, en, ko in ELEMENTS for name in (sym, en, ko)}


def number(field):
    clean = field.replace("#", "").strip()
    return float(clean) if clean and clean != "non-exist" else None


def parse(line):
    a, z, level = int(line[:3]), int(line[4:7]), int(line[7])
    if z == 0 or line[42:54].strip() == "non-exist":
        return None
    if not 1 <= z <= min(a, 118):
        raise ValueError("핵종 자료의 원자 번호와 질량수가 일치하지 않습니다.")
    sym, en, ko = ELEMENTS[z-1]
    if line[11:16].strip() != f"{a}{sym}":
        raise ValueError("핵종 자료의 기호가 일치하지 않습니다.")
    label = line[16:17].strip()
    suffix = {"n": "m2"}.get(label, label)
    half, unit = line[69:78].strip(), line[78:80].strip()
    seconds = None
    if half and half[0].isdigit():
        seconds = number(half) * UNITS[unit]
    excess, sigma = number(line[18:31]), number(line[31:42])
    atom = None if excess is None else a + excess/(1000*U_MEV)
    eb_ev = 14.4381*z**2.39 + 1.55468e-6*z**5.35
    bare = None if atom is None else atom - z*ELECTRON_U + eb_ev/(1e6*U_MEV)
    if z == a == 1:
        bare = PROTON_U
    defect = None if bare is None else z*PROTON_U + (a-z)*NEUTRON_U - bare
    binding = None if defect is None else defect*U_MEV
    channels = line[119:].strip()
    abundance = re.search(r"(?:^|;)IS=([\d.]+)", channels)
    radius = RADIUS_FM*a**(1/3)
    return dict(id=f"{sym}-{a}{suffix}", symbol=sym, english=en, korean=ko, z=z, n=a-z, a=a,
                level=level, state=label or "바닥상태", state_flags=line[67:69].strip(),
                spin=line[88:102].strip(), mass_excess_kev=excess, mass_sigma_kev=sigma,
                mass_estimated="#" in line[18:31], atom_u=atom, nucleus_u=bare,
                atom_sigma_u=None if sigma is None else sigma/(1000*U_MEV),
                excitation_kev=number(line[42:54]), excitation_sigma_kev=number(line[54:65]),
                excitation_estimated="#" in line[42:54], defect_u=defect, binding_mev=binding,
                binding_per_a=None if binding is None else binding/a,
                radius_fm=radius, density_kg_m3=None if bare is None else bare*U_KG/(4*math.pi/3*(radius*1e-15)**3),
                half_life_s=seconds, half_life=half, half_unit=unit, half_error=line[81:88].strip(),
                stable=half=="stbl", branches=channels, abundance_percent=float(abundance[1]) if abundance else None)


@lru_cache(maxsize=1)
def catalog():
    try:
        path = installed_table() if getattr(sys, "frozen", False) else Path(__file__).with_name("nubase2020.txt")
        raw = read_verified_table(path)
    except OSError as exc:
        raise ValueError("NUBASE2020 자료를 읽을 수 없습니다. Windows에서는 프로그램 폴더의 worker\\ChemLabWorker.exe --install-nubase 명령으로 자료를 설치하세요.") from exc
    records = {}
    for line in raw.decode("utf-8").splitlines():
        if line.startswith("#"):
            continue
        row = parse(line)
        if row:
            if row["id"] in records:
                raise ValueError("중복된 핵종 식별자입니다.")
            records[row["id"]] = row
    return records


def normalize(text):
    if not isinstance(text, str) or len(text) > 80:
        raise ValueError("핵종 검색어는 80자 이하로 입력하세요.")
    text = text.strip().replace(" ", "").translate(SUP)
    prefix = re.fullmatch(r"(\d+)(m[12]?)([A-Z][a-z]?)", text)
    if prefix:
        text = f"{prefix[3]}-{prefix[1]}{prefix[2]}"
    m = re.fullmatch(r"(\d+)([₀-₉]*)([A-Za-z가-힣]+)", text)
    if m:
        symbol = ALIASES.get(m[3].casefold())
        expected_z = int(m[2].translate(SUB)) if m[2] else None
        if expected_z is not None and (not 1 <= expected_z <= 118 or ELEMENTS[expected_z-1][0] != symbol):
            raise ValueError("핵종 기호와 아래첨자 원자 번호가 일치하지 않습니다.")
        return f"{symbol}-{m[1]}"
    m = re.fullmatch(r"([A-Za-z가-힣]+)-?(\d+)(m1|m2|[mnpqrxij])?", text)
    if m:
        suffix = {"m1":"m", "n":"m2"}.get(m[3], m[3] or "")
        return f"{ALIASES.get(m[1].casefold())}-{m[2]}{suffix}"
    return ALIASES.get(text.casefold(), text)


def daughters(record):
    # NUBASE channel names identify a daughter composition. They do not in
    # general identify its populated energy level or a unique gamma cascade.
    modes = {"A": (-2,-2,"α"), "B-": (1,-1,"e⁻ + ν̄ₑ"), "B+": (-1,1,"양전자 방출·전자 포획의 합 (νₑ)"),
             "EC": (-1,1,"νₑ (전자 포획)"), "IT": (0,0,"γ 또는 내부 전환")}
    result = []
    for entry in record["branches"].split(";"):
        code = re.split(r"[=~<>? ]", entry.strip())[0]
        if code not in modes:
            continue
        dz, dn, emission = modes[code]
        z, a = record["z"] + dz, record["a"] + dz + dn
        if 1 <= z <= len(ELEMENTS) and z <= a:
            result.append(dict(mode=code, symbol=ELEMENTS[z-1][0], a=a, dz=dz, dn=dn,
                               emission=emission, evaluated=entry.strip()))
    return result


def explore(data):
    op = data.get("operation")
    catalog_rows = catalog()
    if op == "nuclide_chart":
        # Multiple states at one coordinate remain individually selectable in the inspector.
        rows = [[r["n"], r["z"], r["id"], r["level"], r["half_life_s"], r["stable"],
                 r["binding_per_a"], r["abundance_percent"], r["mass_estimated"], r["branches"].split(";")[0].split("=")[0]]
                for r in catalog_rows.values()]
        return dict(operation=op, cells=rows, dataset=VERSION)
    if op == "nuclide_reaction":
        from .reactions import example
        return dict(operation=op, dataset=VERSION, **example(data.get("example"), catalog_rows))
    if op != "nuclide":
        raise ValueError("지원하지 않는 핵종 탐색 요청입니다.")
    query = normalize(data.get("query", "C-14"))
    rows = [r for r in catalog_rows.values() if query in ("",r["symbol"],r["id"])]
    for key in ("a","n","z"):
        value = data.get(key)
        if value is not None:
            if type(value) is not int or not 0 <= value <= 300:
                raise ValueError("양성자·중성자·질량수 필터의 범위를 확인하세요.")
            rows = [r for r in rows if r[key] == value]
    mode = data.get("decay","")
    if mode:
        rows = [r for r in rows if any(re.split(r"[=~<>? ]", branch)[0] == mode for branch in r["branches"].split(";"))]
    for key in ("min_seconds", "max_seconds"):
        limit = data.get(key)
        if limit is not None:
            if type(limit) not in (int,float) or not math.isfinite(limit) or limit < 0:
                raise ValueError("반감기 범위는 유한한 0 이상의 초로 입력하세요.")
            rows = [r for r in rows if r["half_life_s"] is not None and
                    (r["half_life_s"] >= limit if key=="min_seconds" else r["half_life_s"] <= limit)]
    ids = [r["id"] for r in rows]
    default = max(rows, key=lambda r: (r["abundance_percent"] or 0, r["stable"], r["level"] == 0),
                  default=None)
    selected = next((r for r in rows if r["id"] == data.get("selected")), default)
    return dict(operation=op, dataset=VERSION, provenance=PROVENANCE, ids=ids, selected=selected,
                daughters=daughters(selected) if selected else [])


