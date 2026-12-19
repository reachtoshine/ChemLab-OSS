"""Molecule library, functional-group sites and structure assessment contracts."""

import base64
import errno
import io
import json
import math
import socket
from urllib.error import HTTPError, URLError
from urllib.parse import parse_qs

import pytest
from rdkit import Chem

from engines.chemistry import exploration as ex
from engines.chemistry.worker import analyze_request


def run(operation, **inputs):
    response = analyze_request({"id": "explore", "exploration": {"operation": operation, **inputs}})
    assert response["ok"], response
    result = response["exploration"]
    assert result["inputs"] == {"operation": operation, **inputs}
    assert result["rdkit_version"] and result["version"]
    return result


@pytest.mark.parametrize("query,expected", [
    ("에틸알코올", {702}), ("ETHYL ALCOHOL", {702}), ("CID 702", {702}),
    ("OCC", {702}), ("C2H6O", {702, 8254}), ("C2H6o", set()), ("xyzzy", set()),
])
def test_offline_queries_never_call_pubchem(monkeypatch, query, expected):
    monkeypatch.setattr(ex, "urlopen", lambda *a, **kw: pytest.fail("offline lookup used network"))
    result = run("library", query=query)
    assert result["status"] == "offline"
    assert {r["cid"] for r in result["rows"]} == expected


def test_editor_structure_identity_and_property_provenance():
    block = Chem.MolToMolBlock(Chem.MolFromSmiles("[CH3:7]CO"))
    row, = run("library", molblock=block)["rows"]
    assert (row["cid"], row["smiles"], row["formula"], row["charge"]) == (702, "CCO", "C2H6O", 0)
    assert row["mass"] == pytest.approx(46.069, abs=0.005)
    assert row["mass_unit"] == "g/mol"
    assert row["source"].endswith("/702") and base64.b64decode(row["image"]).startswith(b"\x89PNG")
    assert row["properties"] == []
    assert run("library", query="dimethyl ether")["rows"][0]["properties"] == []


@pytest.mark.parametrize("smiles,expected", [
    ("OCC(O)CO", {"alcohol": 3}), ("COC", {"ether": 1}),
    ("C=O", {"aldehyde": 1}), ("CC(=O)C", {"ketone": 1}),
    ("O=CO", {"acid": 1}), ("CCOC(C)=O", {"ester": 1}),
    ("CN", {"amine": 1}), ("CC(=O)N", {"amide": 1}),
    ("C=CCl", {"alkene": 1}), ("C#CCBr", {"alkyne": 1, "haloalkane": 1}),
    ("c1ccccc1O", {"aromatic": 1}), ("OCC(=O)N", {"alcohol": 1, "amide": 1}),
    ("O=C=O", {}), ("C[NH3+]", {}), ("COC(=O)OC", {}),
])
def test_groups_and_exclusions(smiles, expected):
    mol = Chem.MolFromSmiles(smiles)
    groups = ex.functional_groups(mol)
    assert {g["id"]: len(g["sites"]) for g in groups} == expected
    assert all(1 <= atom <= mol.GetNumAtoms() for g in groups for site in g["sites"] for atom in site)


def test_fused_aromatic_rings_report_shared_atoms():
    group, = ex.functional_groups(Chem.MolFromSmiles("c1ccc2ccccc2c1"))
    first, second = map(set, group["sites"])
    assert group["id"] == "aromatic" and len(first) == len(second) == 6
    assert len(first & second) == 2


@pytest.mark.parametrize("n,count", list(enumerate([1, 1, 1, 2, 3, 5], start=1)))
def test_all_acyclic_alkane_isomers(n, count):
    result = run("isomers", family="alkane", carbons=n)
    expected = ("C" if n == 1 else f"C{n}") + f"H{2*n+2}"
    rows = result["rows"]
    assert result["formula"] == expected
    assert len(rows) == len({r["smiles"] for r in rows}) == count
    for row in rows:
        mol = Chem.MolFromSmiles(row["smiles"])
        assert row["formula"] == expected and mol.GetNumAtoms() == n
        assert all(a.GetAtomicNum() == 6 for a in mol.GetAtoms())
        assert mol.GetNumBonds() == n - 1 and not mol.GetRingInfo().NumRings()


@pytest.mark.parametrize("family,groups", [("C2H6O", {"ether", "alcohol"}), ("C3H6O", {"ketone", "aldehyde"})])
def test_functional_isomer_pairs(family, groups):
    result = run("isomers", family=family)
    assert {r["formula"] for r in result["rows"]} == {family}
    assert {g["id"] for r in result["rows"] for g in r["groups"]} == groups
    if family == "C3H6O":
        assert "예시" in result["note"]


@pytest.fixture
def mock_pubchem(monkeypatch):
    monkeypatch.setattr(ex, "_lookup_cache", {})
    monkeypatch.setattr(ex, "windows_offline", lambda: False)
    requests = []

    def install(body):
        def reply(request, timeout):
            requests.append((request.full_url, timeout))
            if isinstance(body, Exception):
                raise body
            return io.BytesIO(body)
        monkeypatch.setattr(ex, "urlopen", reply)
        return requests
    return install


def test_pubchem_cache_and_expiry(mock_pubchem, monkeypatch):
    payload = {"PropertyTable": {"Properties": [
        {"CID": 702, "SMILES": "OCC", "Title": "Ethanol", "IUPACName": "ethanol"}]}}
    requests = mock_pubchem(json.dumps(payload).encode())
    now = [100]
    monkeypatch.setattr(ex, "monotonic", lambda: now[0])
    live = run("pubchem", query="ethyl alcohol")
    now[0] += 3599
    cached = run("pubchem", query="ETHYL ALCOHOL")
    assert live["status"] == "online" and cached["status"] == "cached"
    assert live["rows"] == cached["rows"] and live["retrieved_utc"] == cached["retrieved_utc"]
    assert live["rows"][0]["properties"] == [] and live["rows"][0]["smiles"] == "CCO"
    assert len(requests) == 1 and "/name/ethyl%20alcohol/" in requests[0][0] and requests[0][1] == 4
    now[0] += 1
    assert run("pubchem", query="ethyl alcohol")["status"] == "online" and len(requests) == 2


@pytest.mark.parametrize("body,status", [
    (TimeoutError(), "unavailable"), (HTTPError("", 404, "", {}, None), "not_found"),
    (HTTPError("", 429, "", {}, None), "rate_limited"), (HTTPError("", 503, "", {}, None), "service_busy"),
    (b"{}", "unavailable"), (b" " * 65537, "unavailable"),
], ids=["timeout", "not-found", "throttled", "busy", "malformed", "oversized"])
def test_pubchem_failures_leave_offline_option_and_can_retry(mock_pubchem, body, status):
    requests = mock_pubchem(body)
    result = run("pubchem", query="CID 702")
    assert result["status"] == status and result["rows"] == [] and result["note"]
    assert "/cid/702/" in requests[0][0]
    assert run("library", query="ethanol")["rows"]
    run("pubchem", query="CID 702")
    assert len(requests) == 2


@pytest.mark.parametrize("query,target", [
    ("에탄올", ("cid", "702")), ("CID 702", ("cid", "702")),
    ("ETHYL ALCOHOL", ("name", "ETHYL ALCOHOL")), ("C₂H₆O", ("formula", "C2H6O")),
    ("분자식:CO", ("formula", "CO")), ("SMILES:CO", ("smiles", "CO")),
    ("CCO", ("smiles", "CCO")),
])
def test_pubchem_query_dispatch(query, target):
    assert ex.lookup_target({"query": query}) == target


@pytest.mark.parametrize("kind,offline,status", [
    ("network-down", False, "offline_fallback"), ("dns", True, "offline_fallback"),
    ("timeout", True, "offline_fallback"), ("dns", False, "unavailable"),
    ("timeout", False, "unavailable"), ("http404", True, "not_found"),
    ("http503", True, "service_busy"),
])
def test_only_disconnected_search_falls_back(mock_pubchem, monkeypatch, kind, offline, status):
    errors = {"network-down": URLError(OSError(errno.ENETUNREACH, "no route")),
              "dns": URLError(socket.gaierror(-2, "DNS failed")), "timeout": TimeoutError(),
              "http404": HTTPError("", 404, "", {}, None), "http503": HTTPError("", 503, "", {}, None)}
    requests = mock_pubchem(errors[kind])
    monkeypatch.setattr(ex, "windows_offline", lambda: offline)
    block = Chem.MolToMolBlock(Chem.MolFromSmiles("[CH3:7]CO"))
    result = run("pubchem", molblock=block)
    assert len(requests) == 1 and "/fastidentity/smiles/" in requests[0][0]
    assert result["status"] == status
    assert [r["cid"] for r in result["rows"]] == ([702] if status == "offline_fallback" else [])
    assert "retrieved_utc" not in result and not ex._lookup_cache


def test_editor_structure_search_preserves_stereo_and_isotope(monkeypatch):
    smiles = "C[C@@H](O)C(=O)[18OH]"
    mol = Chem.MolFromSmiles(smiles)
    mol.GetAtomWithIdx(0).SetAtomMapNum(7)
    block = Chem.MolToMolBlock(mol)
    expected = ex.canonical(mol)
    candidates = [expected, expected.replace("@@", "@"), expected.replace("[18OH]", "O")]
    def fetch(path, data=None):
        if path.startswith("fastidentity/"):
            assert "identity_type=same_stereo_isotope" in path
            assert parse_qs(data.decode()) == {"smiles": [expected]}
            return {"IdentifierList": {"CID": [1, 2, 3]}}
        assert path.startswith("cid/1,2,3/property/") and data is None
        return {"PropertyTable": {"Properties": [
            {"CID": i, "SMILES": candidate} for i, candidate in enumerate(candidates, 1)]}}
    monkeypatch.setattr(ex, "_lookup_cache", {})
    monkeypatch.setattr(ex, "pug_request", fetch)
    result = run("pubchem", molblock=block)
    assert result["status"] == "online"
    assert [(r["cid"], r["smiles"]) for r in result["rows"]] == [(1, expected)]


def test_pubchem_formula_search_keeps_isomers(monkeypatch):
    def fetch(path, data=None):
        if path.startswith("fastformula/C2H6O/cids/JSON?"):
            assert "MaxRecords=5" in path and data is None
            return {"IdentifierList": {"CID": [702, 8254]}}
        assert path.startswith("cid/702,8254/property/")
        return {"PropertyTable": {"Properties": [{"CID": 702, "SMILES": "CCO"}, {"CID": 8254, "SMILES": "COC"}]}}
    monkeypatch.setattr(ex, "_lookup_cache", {})
    monkeypatch.setattr(ex, "pug_request", fetch)
    result = run("pubchem", query="C₂H₆O")
    assert result["status"] == "online" and [r["cid"] for r in result["rows"]] == [702, 8254]


def test_wrong_cid_does_not_substitute_another_compound(mock_pubchem):
    mock_pubchem(b'{"PropertyTable":{"Properties":[{"CID":8254,"SMILES":"COC"}]}}')
    result = run("pubchem", query="CID 702")
    assert result["status"] == "unavailable" and result["rows"] == []


def test_assessment_graph_and_available_geometry():
    result = run("assess", smiles="C1CC1")
    evidence = result["evidence"]
    assert evidence["graph"] == "sanitized" and evidence["ring_sizes"] == [3] and evidence["small_ring"]
    assert evidence["geometry"] == "embedded" and evidence["optimization"] == "converged"
    assert (evidence["method"], evidence["seed"], evidence["force_field"]) == ("ETKDGv3", 42, "MMFF94")
    assert math.isfinite(evidence["energy"]) and evidence["energy_unit"] == "kcal/mol"
    assert evidence["stability"] == evidence["synthesizability"] == "unknown"
    contacts = run("assess", smiles="CCO")["evidence"]["close_contacts"]
    assert contacts == {"pairs": 1, "overlaps": 0, "threshold_angstrom": 0.75}


@pytest.mark.parametrize("separation,expected", [(0.74, 1), (0.75, 0), (2.0, 0)])
def test_geometry_overlap_from_coordinates_excludes_bonded_atoms(separation, expected):
    atoms = [dict(x=x, y=0, z=0) for x in (0.0, 0.2, separation)]
    assert ex.close_contacts(Chem.MolFromSmiles("CCC"), atoms) == {
        "pairs": 1, "overlaps": expected, "threshold_angstrom": 0.75}


def test_assessment_unsupported_optional_and_failed_geometry():
    salt = run("assess", smiles="[Na+].[Cl-]")["evidence"]
    assert salt["fragments"] == 2 and salt["geometry"] == "unsupported"
    helium = run("assess", smiles="[He]")["evidence"]
    assert helium["geometry"] == "embedded" and helium["optimization"] == "unsupported"
    assert helium["force_field"] == "none" and helium["energy"] is None
    radical = run("assess", smiles="[CH3]", geometry=False)["evidence"]
    assert radical["geometry"] == "not_requested" and radical["radicals"] == 1
    failed = ex.assess({"smiles":"CC"}, lambda *args: {"error":{"code":"conformer_failed"}})["evidence"]
    assert failed["geometry"] == "failed"
    for e in (salt, radical, failed):
        assert e["energy"] is None and "close_contacts" not in e
        assert e["stability"] == e["synthesizability"] == "unknown"


@pytest.mark.parametrize("bad", [
    {"operation": "isomers", "carbons": 7}, {"operation": "isomers", "carbons": True},
    {"operation": "assess", "smiles": "C(C)(C)(C)(C)C"}, {"operation": "assess", "smiles": "*"},
    {"operation": "assess", "smiles": "C"*121}, {"operation":"library", "query":"x"*257},
])
def test_invalid_inputs_return_scoped_worker_error(bad):
    response = analyze_request({"id":"invalid","exploration":bad})
    assert not response["ok"] and response["error"]["code"] == "invalid_exploration"
