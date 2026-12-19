import pytest
from rdkit import Chem

from engines.chemistry.reaction import analyze_reaction, formula_counts
from engines.chemistry.worker import analyze_request


def formula(text, coefficient=1):
    return {"formula": text, "coefficient": coefficient}


def structure(smiles, coefficient=1, explicit_h=False):
    mol = Chem.MolFromSmiles(smiles)
    if explicit_h:
        mol = Chem.AddHs(mol)
    return {"molblock": Chem.MolToMolBlock(mol), "coefficient": coefficient}


def reaction(left, right, solve=True):
    return analyze_reaction({"reactants": left, "products": right, "solve": solve})


@pytest.mark.parametrize("text,counts,charge", [
    ("Ca3(PO4)2", {"Ca": 3, "P": 2, "O": 8}, 0),
    ("(NH4)2(SO4)", {"N": 2, "H": 8, "S": 1, "O": 4}, 0),
    ("Fe^3+", {"Fe": 1}, 3), ("Cl-", {"Cl": 1}, -1),
    ("SO4^2-", {"S": 1, "O": 4}, -2), ("Og", {"Og": 1}, 0),
])
def test_formula(text, counts, charge):
    assert formula_counts(text) == (counts, charge)


@pytest.mark.parametrize("text", ["", "C0", "C01", "H2O.", "CuSO4·5H2O", "Ca()2",
                                  "(NH4", "O)", "Xx", "D2", "13CH4", "na", "Fe^0+", "Cl-2"])
def test_unsupported_formula_grammar(text):
    with pytest.raises(ValueError):
        formula_counts(text)


@pytest.mark.parametrize("left,right,expected", [
    (["CaCO3"], ["CaO", "CO2"], [1, 1, 1]),
    (["H2", "O2"], ["H2O"], [2, 1, 2]),
    (["Fe^3+", "OH-"], ["Fe(OH)3"], [1, 3, 1]),
    (["Al", "Fe^3+"], ["Al^3+", "Fe"], [1, 1, 1, 1]),
])
def test_exact_balance_and_primitive_solution(left, right, expected):
    participants = [formula(f) for f in left + right]
    split = len(left)
    result = reaction(participants[:split], participants[split:])
    assert result["solution_status"] == "unique"
    assert result["coefficients"] == expected
    assert result["mapping"]["status"] == "none"
    for part, coefficient in zip(participants, expected):
        part["coefficient"] = coefficient * 2
    verified = reaction(participants[:split], participants[split:], False)
    assert verified["balanced"]
    assert all(row["difference"] == "0" for row in verified["rows"])


def test_charge_is_an_independent_conservation_constraint():
    result = reaction([formula("Fe^2+")], [formula("Fe^3+")])
    assert result["solution_status"] == "impossible" and not result["balanced"]
    assert result["rows"][-1] == {"element": "charge", "reactants": "2", "products": "3", "difference": "1"}


def test_ambiguous_accepts_user_supplied_solution():
    result = reaction([formula("C", 3), formula("O2", 2)], [formula("CO", 2), formula("CO2")])
    assert result["solution_status"] == "ambiguous" and result["balanced"]
    assert not result["coefficients"]


def test_high_nullity_does_not_guarantee_a_positive_solution():
    result = reaction([formula("H2"), formula("H2"), formula("O2")], [formula("H2"), formula("H2")])
    assert result["solution_status"] == "impossible" and not result["balanced"]


@pytest.mark.parametrize("explicit_h", [True, False])
def test_structural_composition_and_charge_include_hydrogens_once(explicit_h):
    result = reaction([structure("C[NH3+]", explicit_h=explicit_h)], [formula("CH6N+")])
    assert result["balanced"]
    assert result["coefficients"] == [1, 1]


def test_counts_larger_than_double_precision_cross_json_exactly():
    result = reaction([formula("C2147483647", 2147483647)], [formula("C")], False)
    assert result["rows"][0]["reactants"] == str(2147483647**2)


def test_mapped_bond_changes():
    result = reaction([structure("[CH3:1][CH2:2][OH:3]")],
                      [structure("[CH2:1]=[CH:2].[OH2:3]")], False)
    changes = result["mapping"]
    assert changes["status"] == "valid"
    assert changes["changed"] == [{"a": 1, "b": 2, "before": 1., "after": 2.}]
    assert changes["broken"] == [{"a": 2, "b": 3, "before": 1., "after": None}]
    reverse = reaction([structure("[CH2:1]=[CH:2].[OH2:3]")],
                       [structure("[CH3:1][CH2:2][OH:3]")])["mapping"]
    assert reverse["formed"] == [{"a": 2, "b": 3, "before": None, "after": 1.}]


@pytest.mark.parametrize("left,right", [
    (["[CH4:1]", "[CH4:1]"], ["[CH4:1]", "C"]),
    (["[NH3:1]"], ["[CH4:1]"]),
    (["[CH4:1]"], ["[CH4:2]"]),
    (["[13CH4:1]"], ["[CH4:1]"]),
])
def test_invalid_mapping_keeps_independent_balance_result(left, right):
    result = reaction([structure(s) for s in left], [structure(s) for s in right])
    assert result["mapping"]["status"] == "invalid" and result["mapping"]["message"]
    assert isinstance(result["balanced"], bool)


def test_mapped_copies_need_individual_labels():
    both = [structure("[CH4:7]", 2)]
    result = reaction(both, both)
    assert result["balanced"]
    assert result["mapping"]["status"] == "invalid"
    assert "multiple copies" in result["mapping"]["message"]


def test_editor_catalog_matches_rdkit_atomic_identities():
    from pathlib import Path
    import re

    catalog = Path(__file__).resolve().parents[1] / "app" / "ElementCatalog.h"
    entries = re.findall(r'\{(\d+), "([A-Z][a-z]?)",', catalog.read_text(encoding="utf-8"))
    table = Chem.GetPeriodicTable()
    assert [(int(n), symbol) for n, symbol in entries] == [
        (n, table.GetElementSymbol(n)) for n in range(1, 119)]


def test_invalid_request_then_legacy_analysis_recovers():
    for invalid in [formula("O2", True), formula("O2", 0), formula("O2", 1.5),
                    {"coefficient": 1, "molblock": "not a Molfile"}]:
        response = analyze_request({"id": "bad", "reaction": {"reactants": [invalid], "products": [formula("O2")]}})
        assert response["error"]["code"] == "invalid_reaction" and "Reactant 1" in response["error"]["message"]
    assert analyze_request({"id": "next", "smiles": "CCO"})["formula"] == "C2H6O"


def test_oganesson_reports_missing_parameters_and_keeps_the_graph():
    original = structure("[Og]")
    response = analyze_request({"id": "og", "molblock": original["molblock"], "include_conformer": True})
    geom = response["conformer"]
    assert geom["optimization"] == "unsupported" and geom["force_field"] == "none"
    assert any("No supported force-field parameters" in message for message in geom["warnings"])
    assert reaction([original], [formula("Og")])["balanced"]
