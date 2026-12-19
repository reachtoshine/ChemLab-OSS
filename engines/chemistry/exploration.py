"""Bounded searches and evidence for the molecule exploration workspace."""

import base64
import errno
import json
import math
import re
import socket
import sys
from datetime import datetime, timezone
from functools import lru_cache
from time import monotonic
from urllib.error import HTTPError, URLError
from urllib.parse import quote, urlencode
from urllib.request import Request, urlopen

from rdkit import Chem, rdBase
from rdkit.Chem import Descriptors, rdMolDescriptors
from rdkit.Chem.Draw import rdMolDraw2D

if __package__:
    from .exploration_data import COMPOUNDS
else:
    from exploration_data import COMPOUNDS

SOURCE = "https://pubchem.ncbi.nlm.nih.gov/compound/"
VERSION = "2026-11-v1"
RDKIT_SOURCE = "https://www.rdkit.org/docs/RDKit_Book.html"
MAX_SMILES = 1024
MAX_ATOMS = 120
MAX_BYTES = 65536
# Each match contains its defining atoms. SMARTS exclusions separate acid
# derivatives from simple alcohols, ethers, amines and carbonyl compounds.
ACYL = "[$([CX3]([#6])=[OX1]),$([CX3H1]=[OX1])]"
PATTERNS = (
    ("alcohol", "알코올", "[CX4]-[OX2H1+0]", "포화 탄소에 붙은 중성 –OH"),
    ("ether", "에터", "[#6;!$(C=[O,S,N])]-[OX2H0+0]-[#6;!$(C=[O,S,N])]", "두 탄소를 잇는 산소, 아실 결합 제외"),
    ("aldehyde", "알데하이드", "[CX3;H1,H2;$(C([#6])=O),$([CH2]=O)]=[OX1]", "수소와 탄소 또는 수소 두 개가 붙은 카보닐"),
    ("ketone", "케톤", "[#6]-[CX3](=[OX1])-[#6]", "두 탄소 사이의 카보닐"),
    ("acid", "카복실산", ACYL + "(=[OX1])-[OX2H1+0]", "중성 –C(=O)OH, 폼산 포함"),
    ("ester", "에스터", ACYL + "(=[OX1])-[OX2H0+0]-[#6;!$(C=[O,S,N])]", "카복실산 에스터 –C(=O)O–C"),
    ("amine", "아민", "[NX3+0;$(N-[#6]);!$(N-[!#6;!#1]);!$(N-[C,S,P]=[O,S,N])]", "탄소와 수소에만 결합한 중성 아민 질소, 아마이드 제외"),
    ("amide", "아마이드", "[CX3](=[OX1])-[NX3+0]", "카보닐에 직접 결합한 중성 삼배위 질소"),
    ("alkene", "알켄", "[C]=[C]", "비방향족 탄소 이중 결합"),
    ("alkyne", "알카인", "[C]#[C]", "탄소 삼중 결합"),
    ("haloalkane", "할로알케인", "[CX4]-[F,Cl,Br,I]", "포화 탄소와 할로젠 사이의 결합"),
)
QUERIES = [(key, name, Chem.MolFromSmarts(smarts), note) for key, name, smarts, note in PATTERNS]


def canonical(mol):
    # Atom-map numbers annotate transformations, not compound identity.
    clean = Chem.Mol(mol)
    for atom in clean.GetAtoms():
        atom.SetAtomMapNum(0)
    return Chem.MolToSmiles(clean, isomericSmiles=True)


def parse_smiles(text):
    parser = Chem.SmilesParserParams()
    parser.parseName = False
    parser.allowCXSMILES = False
    return Chem.MolFromSmiles(text, parser)


def input_molecule(data):
    if ("smiles" in data) == ("molblock" in data):
        raise ValueError("SMILES 또는 편집기 구조 하나를 지정하세요.")
    key = "molblock" if "molblock" in data else "smiles"
    value = data[key]
    if not isinstance(value, str) or not value.strip() or len(value) > (32768 if key == "molblock" else MAX_SMILES):
        raise ValueError("비어 있거나 길이 제한을 넘은 구조입니다.")
    mol = Chem.MolFromMolBlock(value, strictParsing=True) if key == "molblock" else parse_smiles(value.strip())
    if mol is None or not mol.GetNumAtoms():
        raise ValueError("구조 해석 실패. 원자가, 결합 차수, 괄호와 고리 번호를 확인하세요.")
    if mol.GetNumAtoms() > MAX_ATOMS or any(a.GetAtomicNum() == 0 or a.HasQuery() for a in mol.GetAtoms()) or any(b.HasQuery() for b in mol.GetBonds()):
        raise ValueError("실제 원소로 된 구조만 평가하며, 해석한 구조의 원자는 최대 120개입니다.")
    return mol


def functional_groups(mol):
    groups = []
    for key, name, query, note in QUERIES:
        matches = mol.GetSubstructMatches(query, maxMatches=512)
        if matches:
            groups.append(dict(id=key, name=name, note=note, sites=[[n + 1 for n in match] for match in matches]))
    rings = []
    for ring in mol.GetRingInfo().AtomRings():
        if all(mol.GetBondBetweenAtoms(n, ring[(i + 1) % len(ring)]).GetIsAromatic() for i, n in enumerate(ring)):
            rings.append([n + 1 for n in ring])
    if rings:
        groups.append(dict(id="aromatic", name="방향족 고리", sites=rings,
                           note="RDKit 대칭화 최소 고리 집합에서 모든 결합이 방향족인 고리"))
    return groups


def illustration(mol, numbered=False):
    copy = Chem.Mol(mol)
    for atom in copy.GetAtoms():
        atom.SetAtomMapNum(0)
        if numbered:
            atom.SetProp("atomNote", str(atom.GetIdx() + 1))
    drawer = rdMolDraw2D.MolDraw2DCairo(320, 170)
    rdMolDraw2D.PrepareAndDrawMolecule(drawer, copy)
    drawer.FinishDrawing()
    return base64.b64encode(drawer.GetDrawingText()).decode("ascii")


def details(mol, numbered=False):
    return dict(smiles=canonical(mol), formula=rdMolDescriptors.CalcMolFormula(mol, separateIsotopes=True),
                mass=round(Descriptors.MolWt(mol), 5), mass_unit="g/mol", charge=Chem.GetFormalCharge(mol),
                groups=functional_groups(mol), image=illustration(mol, numbered))


@lru_cache(maxsize=1)
def catalogue():
    records = []
    for cid, name, english, aliases, smiles in COMPOUNDS:
        mol = parse_smiles(smiles)
        data = details(mol)
        records.append(dict(data, cid=cid, name=name, english=english, aliases=aliases.split("|"),
                            source=SOURCE+str(cid), properties=[]))
    return records


def query_text(data):
    value = data.get("query", "")
    if not isinstance(value, str) or len(value) > 256:
        raise ValueError("검색어는 256자 이하의 텍스트로 입력하세요.")
    return value.strip()


def library(data):
    records = catalogue()
    if "molblock" in data or "smiles" in data:
        smiles = canonical(input_molecule(data))
        return [r for r in records if r["smiles"] == smiles]
    query = query_text(data)
    if not query:
        return list(records)
    loose = []
    exact = []
    with rdBase.BlockLogs():
        mol = parse_smiles(query)
    smiles = canonical(mol) if mol is not None else None
    for r in records:
        names = [x.casefold() for x in (r["name"], r["english"], *r["aliases"])]
        if (r["smiles"] == smiles or query == r["formula"] or query.casefold() in names
                or query in (str(r["cid"]), "CID " + str(r["cid"]))):
            exact.append(r)
        elif any(query.casefold() in name for name in names):
            loose.append(r)
    return exact or loose


def isomers(data):
    family = data.get("family", "alkane")
    if family == "alkane":
        n = data.get("carbons")
        if type(n) is not int or not 1 <= n <= 6:
            raise ValueError("비고리 알케인의 탄소 수는 1~6 정수로 입력하세요.")
        formula = ("C" + (str(n) if n > 1 else "") + "H" + str(2*n+2))
        note = "중성 비고리 포화 알케인에서 원자의 연결이 다른 모든 구조입니다. 회전 배치는 따로 세지 않습니다."
        source = "https://openstax.org/books/organic-chemistry/pages/3-2-alkanes-and-alkane-isomers"
    elif family in ("C2H6O", "C3H6O"):
        formula = family
        note = ("중성 폐각 구조의 알코올과 에터입니다." if family == "C2H6O" else
                "알데하이드와 케톤을 비교하는 예시 두 개입니다. 이 분자식의 전체 구조 목록은 아닙니다.")
        source = "https://goldbook.iupac.org/terms/view/C01285"
    else:
        raise ValueError("지원하는 이성질체 계열을 선택하세요.")
    return dict(formula=formula, note=note, source=source, rows=[r for r in catalogue() if r["formula"] == formula])


# Cache only successful PubChem replies. Names ignore case; structures never do.
_lookup_cache = {}
PUG = "https://pubchem.ncbi.nlm.nih.gov/rest/pug/compound/"
ELEMENTS = {Chem.GetPeriodicTable().GetElementSymbol(i) for i in range(1,119)}
SUBSCRIPTS = str.maketrans("₀₁₂₃₄₅₆₇₈₉", "0123456789")


def is_formula(text):
    tokens = re.findall(r"([A-Z][a-z]?)([1-9][0-9]*|)", text)
    return (bool(tokens) and "".join(e + n for e, n in tokens) == text
            and all(e in ELEMENTS for e, _ in tokens)
            and len({e for e, _ in tokens}) == len(tokens))


def lookup_target(data):
    fields = [k for k in ("query", "molblock", "smiles") if k in data]
    if len(fields) != 1:
        raise ValueError("검색어 또는 분자 구조 하나를 지정하세요.")
    if fields[0] != "query":
        return "smiles", canonical(input_molecule(data))
    text = query_text(data).translate(SUBSCRIPTS)
    if not text:
        raise ValueError("PubChem에서 찾을 이름, 분자식, CID 또는 SMILES를 입력하세요.")
    prefix, sep, value = text.partition(":")
    if sep and prefix.casefold() in ("formula", "분자식", "smiles"):
        value = value.strip()
        if prefix.casefold() == "smiles":
            return "smiles", canonical(input_molecule({"smiles": value}))
        if not is_formula(value):
            raise ValueError("분자식에서 원소 기호의 대소문자와 원자 수를 확인하세요.")
        return "formula", value
    match = re.fullmatch(r"(?:CID\s*)?(\d{1,10})", text, re.I)
    if match:
        cid = int(match[1])
        if not 0 < cid <= 2147483647:
            raise ValueError("유효한 양의 PubChem CID를 입력하세요.")
        return "cid", str(cid)
    if any(ord(c) > 127 for c in text):
        for cid, name, _, aliases, _ in COMPOUNDS:
            if text in (name, *aliases.split("|")):
                return "cid", str(cid)
    # Formulae such as CO and NaCl can also be legal SMILES. Accept explicit
    # SMILES:CO for methanol, and keep repeated-element CCO as a structure.
    if len(text) > 1 and is_formula(text):
        return "formula", text
    with rdBase.BlockLogs():
        mol = parse_smiles(text)
    if mol is not None:
        return "smiles", canonical(input_molecule({"smiles":text}))
    return "name", text


def pug_request(path, data=None):
    request = Request(PUG + path, data=data, headers={"Accept": "application/json",
                                                     "User-Agent": "ChemLab/1.0 (classroom lookup)"})
    with urlopen(request, timeout=4) as response:
        body = response.read(MAX_BYTES + 1)
    if len(body) > MAX_BYTES:
        raise ValueError("PubChem 응답이 크기 한도를 초과했습니다.")
    return json.loads(body)


def properties(kind, value):
    ids = None
    if kind in ("smiles", "formula"):
        options = "MaxRecords=5&MaxSeconds=4"
        if kind == "smiles":
            path = "fastidentity/smiles/cids/JSON?identity_type=same_stereo_isotope&" + options
            result = pug_request(path, urlencode({"smiles":value}).encode("ascii"))
        else:
            result = pug_request("fastformula/" + quote(value, safe="") + "/cids/JSON?" + options)
        ids = result["IdentifierList"]["CID"]
        if not isinstance(ids, list) or len(ids) > 5 or any(
                type(cid) is not int or not 0 < cid <= 2147483647 for cid in ids):
            raise ValueError("PubChem 식별자 목록이 올바르지 않습니다.")
        if not ids:
            return []
        path = "cid/" + ",".join(map(str, ids))
    else:
        path = kind + "/" + quote(value, safe="")
    result = pug_request(path + "/property/Title,IUPACName,SMILES/JSON")
    records = result["PropertyTable"]["Properties"]
    if not isinstance(records, list):
        raise ValueError("PubChem 물질 목록이 올바르지 않습니다.")
    if kind == "cid":
        ids = [int(value)]
    if ids is not None and (len(ids) != len(records) or set(ids) != {r["CID"] for r in records}):
        raise ValueError("PubChem 식별자와 물질 목록이 일치하지 않습니다.")
    return records[:5]


def windows_offline():
    if sys.platform != "win32":
        return False
    import ctypes

    # NL_NETWORK_CONNECTIVITY_HINT from the Windows IP Helper API.
    class Hint(ctypes.Structure):
        _fields_ = [("level", ctypes.c_int), ("cost", ctypes.c_int),
                    ("approaching_limit", ctypes.c_ubyte), ("over_limit", ctypes.c_ubyte),
                    ("roaming", ctypes.c_ubyte)]

    hint = Hint()
    try:
        status = ctypes.windll.iphlpapi.GetNetworkConnectivityHint(ctypes.byref(hint))
    except (AttributeError, OSError):
        return False
    return status == 0 and hint.level in (1, 2)


def disconnected(error):
    cause = error.reason if isinstance(error, URLError) else error
    if getattr(cause, "errno", None) in (errno.ENETDOWN, errno.ENETUNREACH, 10050, 10051):
        return True
    # DNS and timeouts alone also occur with healthy connectivity. In these
    # cases consult the OS only after the PubChem request actually failed.
    return isinstance(cause, (TimeoutError, socket.gaierror, ConnectionError)) and windows_offline()


def offline_matches(kind, value):
    if kind == "formula":
        return [r for r in catalogue() if r["formula"] == value][:5]
    if kind == "smiles":
        return [r for r in catalogue() if r["smiles"] == value][:5]
    return library({"query":value})[:5]


def online(data):
    kind, value = lookup_target(data)
    key = kind, value.casefold() if kind == "name" else value
    cached = _lookup_cache.get(key)
    if cached and monotonic() - cached[0] < 3600:
        return dict(cached[1], status="cached")
    try:
        rows = []
        for p in properties(kind, value):
            cid = p["CID"]
            if type(cid) is not int or not 0 < cid <= 2147483647:
                raise ValueError("CID 오류")
            mol = input_molecule({"smiles": p["SMILES"]})
            identity = canonical(mol)
            if kind == "smiles" and identity != value:
                # PUG also standardizes salts and tautomers. Only present exact
                # graph matches (including charges, isotopes and stereochemistry).
                continue
            known = next((r for r in catalogue() if r["cid"] == cid and r["smiles"] == identity), None)
            name = p.get("Title") or p.get("IUPACName") or f"CID {cid}"
            if not isinstance(name, str) or not isinstance(p.get("IUPACName", ""), str):
                raise ValueError("이름 형식 오류")
            names = [p.get("IUPACName", "")[:256]]
            if known:
                names.extend([known["english"], *known["aliases"]])
            aliases = list(dict.fromkeys(s for s in names if s and s.casefold() != name.casefold()))
            rows.append(dict(details(mol), cid=cid, name=known["name"] if known else name[:256], english=name[:256],
                             aliases=aliases, source=SOURCE+str(cid), properties=known["properties"] if known else []))
        result = dict(rows=rows, status="online" if rows else "not_found", retrieved_utc=datetime.now(timezone.utc).isoformat(timespec="seconds"))
        if rows:
            _lookup_cache.pop(key, None)
            if len(_lookup_cache) >= 32:
                _lookup_cache.pop(next(iter(_lookup_cache)))
            _lookup_cache[key] = (monotonic(), result)
        return result
    except HTTPError as error:
        status = {404: "not_found", 429: "rate_limited", 503: "service_busy"}.get(error.code, "unavailable")
    except OSError as error:
        if disconnected(error):
            return dict(status="offline_fallback", rows=offline_matches(kind,value),
                        note="인터넷 연결이 없어 기기에 저장된 자료에서 검색했습니다.")
        status = "unavailable"
    except (ValueError, KeyError, TypeError, RuntimeError):
        status = "unavailable"
    notes = {"not_found":"일치하는 PubChem 물질이 없습니다.", "rate_limited":"잠시 뒤 다시 검색하세요.",
             "service_busy":"PubChem 서비스가 혼잡합니다. 잠시 뒤 다시 검색하세요.",
             "unavailable":"PubChem 요청 또는 응답 처리에 실패했습니다. 연결을 확인한 뒤 다시 검색하세요."}
    return dict(status=status, rows=[], note=notes[status])


def close_contacts(mol, atoms):
    """Count severe coordinate overlaps among nonbonded input heavy atoms."""
    heavy = [a.GetIdx() for a in mol.GetAtoms() if a.GetAtomicNum() > 1]
    positions = {i: tuple(atoms[i][axis] for axis in ("x", "y", "z")) for i in heavy}
    pairs = overlaps = 0
    for index, first in enumerate(heavy):
        for second in heavy[:index]:
            if mol.GetBondBetweenAtoms(first, second) is None:
                pairs += 1
                if math.dist(positions[first], positions[second]) < 0.75:
                    overlaps += 1
    return dict(pairs=pairs, overlaps=overlaps, threshold_angstrom=0.75)


def assess(data, conformer_fn):
    mol = input_molecule(data)
    geometry = data.get("geometry", True)
    if type(geometry) is not bool:
        raise ValueError("3D 평가 설정은 참 또는 거짓이어야 합니다.")
    item = details(mol, numbered=True)
    known = next((r for r in catalogue() if r["smiles"] == item["smiles"]), None)
    item.update(name=known["name"] if known else "입력한 구조", english=known["english"] if known else "",
                aliases=known["aliases"] if known else [], source=known["source"] if known else RDKIT_SOURCE,
                properties=known["properties"] if known else [], cid=known["cid"] if known else None)
    rings = sorted(len(r) for r in mol.GetRingInfo().AtomRings())
    fragments = len(Chem.GetMolFrags(mol))
    radicals = sum(a.GetNumRadicalElectrons() for a in mol.GetAtoms())
    evidence = dict(graph="sanitized", fragments=fragments, radicals=radicals, ring_sizes=rings,
                    small_ring=any(n <= 4 for n in rings), stability="unknown", synthesizability="unknown",
                    geometry="not_requested", force_field="none", optimization="not_requested",
                    energy=None, energy_unit="kcal/mol", method="ETKDGv3", seed=42)
    if geometry:
        if conformer_fn is None:
            if __package__:
                from .worker import generate_conformer as conformer_fn
            else:
                from worker import generate_conformer as conformer_fn
        model = conformer_fn(mol, "exploration")
        if "error" in model:
            evidence["geometry"] = "unsupported" if model["error"]["code"] == "unsupported_conformer" else "failed"
        else:
            evidence.update(geometry="embedded", force_field=model["force_field"], optimization=model["optimization"],
                            energy=model["final_energy"], close_contacts=close_contacts(mol, model["atoms"]))
    return dict(rows=[item], evidence=evidence, source=RDKIT_SOURCE)


def explore(payload, conformer_fn=None):
    if not isinstance(payload, dict):
        raise ValueError("탐구 요청은 객체여야 합니다.")
    op = payload.get("operation")
    result = dict(operation=op, inputs=payload, version=VERSION, rdkit_version=rdBase.rdkitVersion, status="offline")
    if op == "library":
        result["rows"] = library(payload)
    elif op == "pubchem":
        result.update(online(payload))
    elif op == "isomers":
        result.update(isomers(payload))
    elif op == "assess":
        result.update(assess(payload, conformer_fn))
    else:
        raise ValueError("지원하지 않는 분자 탐구 작업입니다.")
    return result
