import pytest
from rdkit import Chem
from rdkit.Chem import rdChemReactions

from engines.chemistry import reaction_rules
from engines.chemistry.worker import analyze_request


def structure(smiles, labels=None):
    mol = Chem.MolFromSmiles(smiles)
    for idx, label in (labels or {}).items():
        mol.GetAtomWithIdx(idx).SetAtomMapNum(label)
    return {"coefficient": 1, "molblock": Chem.MolToMolBlock(mol)}


def generate(*reactants, rule="ester-hydrolysis", version=1):
    response = analyze_request({"id": "rules", "reaction_rules": {
        "operation": "generate", "rule_id": rule, "version": version, "reactants": list(reactants)}})
    assert response["id"] == "rules" and response["ok"], response
    return response["reaction_rules"]


def test_ethyl_acetate_hydrolysis_retains_both_products_and_proves_balance():
    result = generate(structure("CCOC(C)=O"), structure("O"))
    assert result["status"] == "ok" and not result["truncated"]
    candidate, = result["candidates"]
    assert {p["smiles"] for p in candidate["products"]} == {"CC(=O)O", "CCO"}
    assert all(p["coefficient"] == 1 for p in candidate["products"])
    balance = candidate["balance"]
    assert balance["balanced"] and {r["element"]: r["products"] for r in balance["rows"]} == {
        "H": "10", "C": "4", "O": "3", "charge": "0"}
    assert candidate["mapping_scope"] == "partial"
    maps, water = candidate["reactant_maps"]
    report = balance["mapping"]
    assert report["status"] == "valid" and report["changed"] == []
    assert [(b["a"], b["b"]) for b in report["formed"]] == [tuple(sorted((maps[3], water[0])))]
    assert [(b["a"], b["b"]) for b in report["broken"]] == [tuple(sorted((maps[2], maps[3])))]


def test_reversed_participants_and_oxygen_isotopes_follow_source_atoms():
    result = generate(structure("[17OH2]", {0: 999}), structure("CC[18O]C(C)=O", {2: 1}))
    candidate, = result["candidates"]
    assert candidate["reactant_maps"][0] == [999] and candidate["reactant_maps"][1][2] == 1
    isotopes = {}
    for product in candidate["products"]:
        mol = Chem.MolFromMolBlock(product["molblock"], removeHs=False)
        for atom in mol.GetAtoms():
            if atom.GetIsotope():
                isotopes[atom.GetIsotope()] = (atom.GetAtomMapNum(), product["smiles"])
    assert isotopes == {17: (999, "CC(=O)[17OH]"), 18: (1, "CC[18OH]")}


@pytest.mark.parametrize("inputs,status", [
    ([structure("CCOC(C)=O"), {"coefficient": 1, "formula": "H2O"}], "missing_structure"),
    ([structure("COC(C)=O"), structure("O")], "no_match"),
    ([structure("CCOC(C)=O")], "no_match"),
    ([structure("CCOC(C)=O"), structure("O"), structure("Cl")], "no_match"),
    ([structure("CCOC(C)=O", {0: 9}), structure("O", {0: 9})], "rejected"),
    ([structure("CCOC(C)=O"), dict(structure("O"), coefficient=2)], "rejected"),
    ([structure("CCOC(C)=O"), structure("[2H]O")], "rejected"),
])
def test_declined_inputs_give_no_candidate(inputs, status):
    result = generate(*inputs)
    assert result["status"] == status and result["message"]
    assert not result["truncated"] and result["candidates"] == []


def test_equivalent_atom_assignments_collapse_to_one_product_set(monkeypatch):
    # Either ethene carbon can be mapped to the carbon adjacent to O.
    transform = rdChemReactions.ReactionFromSmarts("[CH2:1]=[CH2:2].[OH2:3]>>[C:1][C:2][OH:3]")
    monkeypatch.setitem(reaction_rules.TRANSFORMS, ("symmetric-test", 1), transform)
    inputs = [structure("C=C", {0: 11, 1: 12}), structure("O", {0: 13})]
    molecules = [reaction_rules.readable_block(entry["molblock"]) for entry in inputs]
    outcomes = transform.RunReactants(tuple(molecules), 3)
    assert [[a.GetIntProp("react_atom_idx") for a in products[0].GetAtoms()][:2]
            for products in outcomes] == [[0, 1], [1, 0]]
    result = generate(*inputs, rule="symmetric-test")
    candidate, = result["candidates"]
    assert result["status"] == "ok" and candidate["products"][0]["smiles"] == "CCO"
    assert candidate["balance"]["mapping"]["status"] == "valid"


def test_catalog_and_versioned_worker_boundary():
    catalog = analyze_request({"id": "list", "reaction_rules": {"operation": "catalog"}})
    assert catalog["ok"] and catalog["reaction_rules"]["operation"] == "catalog"
    rule = next(r for r in catalog["reaction_rules"]["rules"] if r["id"] == "ester-hydrolysis")
    assert rule["version"] == 1 and all(rule[k] for k in ("name", "requirements", "explanation"))
    assert generate(version=3)["status"] == "rejected"
    too_many = analyze_request({"id": "bad", "reaction_rules": dict(operation="generate", version=1,
                               rule_id="ester-hydrolysis", reactants=[structure("O")] * 13)})
    assert too_many["error"]["code"] == "invalid_reaction_rules"
    assert analyze_request({"id": "later", "smiles": "CCO"})["formula"] == "C2H6O"


@pytest.mark.parametrize("record", ["M  RAD  1   1   2", "M  ISO  2   1  17   1  18", "A    1\nwater"])
def test_unrepresentable_or_ambiguous_record_is_rejected(record):
    water = structure("O")
    water["molblock"] = water["molblock"].replace("M  END", record + "\nM  END")
    assert generate(structure("CCOC(C)=O"), water)["status"] == "rejected"


def test_esterification_preserves_water_and_isotopic_origin():
    output = generate(structure("CC[18OH]"), structure("CC(=O)O"), rule="ethyl-acetate-formation")
    candidate, = output["candidates"]
    assert {p["smiles"] for p in candidate["products"]} == {"CC[18O]C(C)=O", "O"}
    assert candidate["balance"]["balanced"]
    assert candidate["mapping_scope"] == "partial"


def test_incomplete_product_set_is_rejected(monkeypatch):
    transform = rdChemReactions.ReactionFromSmarts("[CH2:1]=[CH2:2].[OH2:3]>>[C:1][C:2]")
    monkeypatch.setitem(reaction_rules.TRANSFORMS, ("missing-oxygen", 1), transform)
    output = generate(structure("C=C"), structure("O"), rule="missing-oxygen")
    assert output["status"] == "rejected" and output["candidates"] == []


def test_enumeration_bound_is_visible(monkeypatch):
    transform = rdChemReactions.ReactionFromSmarts("[CH2:1]=[CH2:2].[OH2:3]>>[C:1][C:2][OH:3]")
    monkeypatch.setitem(reaction_rules.TRANSFORMS, ("limited", 1), transform)
    monkeypatch.setattr(reaction_rules, "MAX_OUTCOMES", 1)
    output = generate(structure("C=C"), structure("O"), rule="limited")
    assert output["truncated"] and len(output["candidates"]) == 1


@pytest.mark.parametrize("rule,inputs,products", [
    ("ethyl-acetate-saponification", ["[OH-]", "CCOC(C)=O"], ["CC(=O)[O-]", "CCO"]),
    ("carbon-dioxide-hydration", ["O", "O=C=O"], ["O=C(O)O"]),
    ("carbonic-acid-dehydration", ["O=C(O)O"], ["O=C=O", "O"]),
    ("carbonic-acid-dissociation", ["O=C(O)O", "O"], ["O=C([O-])O", "[OH3+]"]),
])
def test_classroom_transforms_include_every_product_and_map(rule, inputs, products):
    request = generate(*(structure(s) for s in inputs), rule=rule)
    assert request["status"] == "ok", request
    candidate, = request["candidates"]
    assert sorted(p["smiles"] for p in candidate["products"]) == sorted(products)
    assert candidate["balance"]["balanced"]
    assert candidate["balance"]["mapping"]["status"] == "valid"
    assert candidate["mapping_scope"] == "partial"
    assert any(entry["id"] == rule and entry["version"] == 1 for entry in reaction_rules.CATALOG)


def test_water_and_hydroxide_match_different_rules():
    ester = structure("CCOC(C)=O")
    assert generate(ester, structure("O"), rule="ethyl-acetate-saponification")["status"] == "no_match"
    assert generate(ester, structure("[OH-]"))["status"] == "no_match"
