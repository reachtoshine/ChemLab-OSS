import csv
import io
import json
import math

import pytest
from rdkit import Chem

from engines.chemistry.worker import analyze_request


def run(data):
    response = analyze_request({"id": "모형", "simulation": data})
    assert response["ok"], response
    return response["simulation"]


def formula(text, coefficient=1):
    return {"formula": text, "coefficient": coefficient}


def water():
    return dict(operation="amounts", reaction=dict(reactants=[formula("H2", 2), formula("O2")],
                products=[formula("H2O", 2)]), amounts=[dict(value=3, unit="mol"), dict(value=1, unit="mol")])


def kinetic(**overrides):
    return dict(dict(operation="kinetics", model="irreversible", run_label="실행 A",
                     a0_m=1, b0_m=0, kf_s=math.log(2), duration_s=2, points=3), **overrides)


def test_water_limiting_reagent_and_applied_coefficients():
    data = water()
    result = run(data)
    assert result["inputs"] == data
    assert result["limiting_indices"] == [1]
    assert [r["ratio_mol"] for r in result["reactants"]] == [1.5, 1]
    assert [r["consumed_mol"] for r in result["reactants"]] == [2, 1]
    assert [r["remaining_mol"] for r in result["reactants"]] == [1, 0]
    assert result["products"][0]["theoretical_mol"] == 2
    assert result["products"][0]["theoretical_g"] == pytest.approx(36.03)
    for part in data["reaction"]["reactants"] + data["reaction"]["products"]:
        part["coefficient"] *= 3
    rescaled = run(data)
    assert rescaled["extent_mol"] == pytest.approx(1 / 3)
    assert rescaled["products"][0]["theoretical_mol"] == 2


def test_tied_reagents_purity_grams_and_measured_yield():
    data = water()
    data["amounts"][0] = dict(unit="g", value=8.064, purity_percent=50)
    data["measured"] = dict(product_index=0, unit="g", value=18.015)
    result = run(data)
    assert result["limiting_indices"] == [0, 1]
    assert result["reactants"][0]["molar_mass"] == pytest.approx(2.016)
    assert result["reactants"][0]["initial_mol"] == 2
    assert result["measured"]["yield_percent"] == pytest.approx(50)
    data["amounts"][0]["purity_percent"] = 0
    assert run(data)["measured"]["yield_percent"] is None


def test_assumed_recovery_separate_from_theory_and_measurement():
    data = dict(water(), recovery={"product_index": 0, "percent": 60},
                measured={"product_index": 0, "value": 1, "unit": "mol"})
    result = run(data)
    assert result["products"][0]["theoretical_mol"] == 2
    assert result["recovery"]["expected_mol"] == pytest.approx(1.2)
    assert result["measured"]["yield_percent"] == 50
    assert "assumed recovery (%)" in result["csv"]
    data["recovery"]["percent"] = 101
    assert not analyze_request({"id": "bad", "simulation": data})["ok"]


def test_all_presets_are_traceable_and_only_ideal_model_has_kinetics():
    items = run(dict(operation="presets"))["presets"]
    assert {i["id"] for i in items} == {"water-formation", "neutralization", "carbonate-decomposition",
                                       "ester-hydrolysis", "ethyl-acetate-formation", "ideal-ab"}
    for item in items:
        assert all(item[k] for k in ("title", "equation", "source", "assumptions"))
        if item["id"] == "ideal-ab":
            assert item["models"] == ["irreversible", "reversible"]
            assert not item["reactants"] and not item["products"]
            continue
        assert item["models"] == []
        assert run(dict(operation="amounts", reaction={k: item[k] for k in ("reactants", "products")},
                        amounts=item["amounts"]))["extent_mol"] > 0


def test_gas_volume_in_litres_and_pressure_scaling():
    data = dict(operation="amounts", reaction=dict(reactants=[formula("CaCO3")],
                products=[formula("CaO"), formula("CO2")]), amounts=[dict(value=1, unit="mol")],
                gas_product_indices=[1], gas=dict(product_index=1, pressure_atm=1, temperature_k=273.15))
    first = run(data)["gas"]
    assert first["volume_l"] == pytest.approx(22.41396954)
    assert first["amount_mol"] == 1
    data["gas"]["pressure_atm"] *= 0.5
    assert run(data)["gas"]["volume_l"] == pytest.approx(first["volume_l"] * 2)
    for replacement in ({"product_index": 0}, {"temperature_k": 0}, {"pressure_atm": -1}):
        invalid = dict(data, gas=dict(data["gas"], **replacement))
        assert analyze_request({"id": "gas", "simulation": invalid})["error"]["code"] == "invalid_simulation"


def test_unknown_atomic_weight_allows_mol_only():
    data = dict(operation="amounts", reaction=dict(reactants=[formula("Og")], products=[formula("Og")]),
                amounts=[dict(value=1, unit="mol")])
    result = run(data)
    assert result["reactants"][0]["molar_mass"] is None
    assert result["products"][0]["theoretical_g"] is None
    data["amounts"][0]["unit"] = "g"
    assert not analyze_request({"id": "og", "simulation": data})["ok"]


def test_gas_reactant_uses_pure_initial_amount_and_csv_includes_yield():
    data = water()
    data.update(gas_reactant_indices=[0], gas=dict(reactant_index=0, temperature_k=273.15, pressure_atm=1),
                measured=dict(product_index=0, value=1, unit="mol"))
    data["amounts"][0]["purity_percent"] = 50
    result = run(data)
    gas = result["gas"]
    assert gas["amount_mol"] == 1.5 and gas["basis"] == "initial"
    assert gas["volume_l"] == pytest.approx(1.5 * 22.41396954)
    rows = list(csv.DictReader(io.StringIO(result["csv"])))
    assert float(rows[0]["gas volume (L)"]) == gas["volume_l"]
    assert rows[1]["gas volume (L)"] == ""
    assert float(rows[2]["yield (%)"]) == pytest.approx(100 / 1.5)
    data["gas"]["product_index"] = 0
    assert analyze_request(dict(id="gas", simulation=data))["error"]["code"] == "invalid_simulation"


def test_structure_molar_mass_accounts_for_explicit_isotope_and_hydrogens():
    mol = Chem.MolToMolBlock(Chem.AddHs(Chem.MolFromSmiles("[13CH3]O")))
    part = dict(molblock=mol, coefficient=1)
    data = dict(operation="amounts", reaction=dict(reactants=[part], products=[part]),
                amounts=[dict(value=1, unit="mol")])
    assert run(data)["reactants"][0]["molar_mass"] == pytest.approx(33.03435, abs=0.002)


def test_first_order_half_life_and_csv_round_trip():
    result = run(kinetic(run_label='속도, "A"'))
    assert result["half_life_s"] == pytest.approx(1)
    assert result["equilibrium_constant"] is None
    assert [p["a_m"] for p in result["points"]] == pytest.approx([1, .5, .25])
    assert [p["b_m"] for p in result["points"]] == pytest.approx([0, .5, .75])
    assert result["points"][1]["forward_m_s"] == pytest.approx(math.log(2) / 2)
    rows = list(csv.DictReader(io.StringIO(result["csv"])))
    assert len(rows) == 3 and rows[0]["run_label"] == '속도, "A"'
    assert float(rows[1]["A (mol/L)"]) == .5 and float(rows[2]["time (s)"]) == 2
    assert float(rows[0]["kf_ref (s^-1)"]) == pytest.approx(math.log(2))


@pytest.mark.parametrize("a0,b0", [(1, 0), (0, 1), (.25, .75)])
def test_reversible_model_from_both_sides_and_equilibrium(a0, b0):
    result = run(kinetic(model="reversible", kf_s=3, kr_s=1, a0_m=a0, b0_m=b0, duration_s=20))
    points = result["points"]
    assert [points[0]["a_m"], points[0]["b_m"]] == [a0, b0]
    assert result["equilibrium_constant"] == 3
    assert result["equilibrium_forward_m_s"] == result["equilibrium_reverse_m_s"] == .75
    assert result["half_life_s"] == pytest.approx(math.log(2) / 4)
    assert points[-1]["a_m"] == pytest.approx(.25)
    assert points[-1]["b_m"] == pytest.approx(.75)
    for point in points:
        assert point["a_m"] + point["b_m"] == pytest.approx(1)
        assert point["forward_m_s"] == pytest.approx(point["a_m"] * 3)
        assert point["reverse_m_s"] == pytest.approx(point["b_m"])


def test_arrhenius_independent_constants_reference_units_and_csv():
    parameters = dict(temperature_k=300, reference_k=300, ea_forward_kj_mol=40, ea_reverse_kj_mol=10)
    data = kinetic(model="reversible", kf_s=.3, kr_s=.15, arrhenius=parameters)
    at_reference = run(data)
    assert at_reference["kf_s"] == .3 and at_reference["kr_s"] == .15
    parameters["temperature_k"] = 330
    result = run(data)
    for key, ea in (("kf_s", 40000), ("kr_s", 10000)):
        assert result[key] == pytest.approx(data[key] * math.exp(ea / 8.314462618 * (1/300 - 1/330)))
    assert 'Ea_forward (kJ/mol)' in result["csv"]


@pytest.mark.parametrize("model,reverse", [("irreversible", {}), ("reversible", {"kr_s": 0})])
def test_zero_rates_freeze_concentrations_and_have_no_half_life_or_k(model, reverse):
    r = run(kinetic(model=model, kf_s=0, a0_m=0.25, b0_m=0.75, **reverse))
    assert r["half_life_s"] is None and r["equilibrium_constant"] is None
    assert [r["equilibrium_a_m"], r["equilibrium_b_m"]] == [.25, .75]
    for p in r["points"]:
        assert [p["a_m"], p["b_m"], p["forward_m_s"], p["reverse_m_s"]] == [.25, .75, 0, 0]


@pytest.mark.parametrize("kf,kr,eq_a,eq_b,equilibrium", [(0, 1, 1, 0, 0), (1, 0, 0, 1, None)])
def test_one_sided_reversible_rates(kf, kr, eq_a, eq_b, equilibrium):
    r = run(kinetic(model="reversible", kf_s=kf, kr_s=kr, a0_m=.25, b0_m=.75))
    assert [r["equilibrium_a_m"], r["equilibrium_b_m"]] == [eq_a, eq_b]
    assert r["half_life_s"] == pytest.approx(math.log(2)) and r["equilibrium_constant"] == equilibrium
    assert r["equilibrium_forward_m_s"] == r["equilibrium_reverse_m_s"] == 0


def test_small_positive_conversion_and_empty_system():
    r = run(kinetic(kf_s=1e-20, duration_s=1))
    assert r["points"][-1]["b_m"] == pytest.approx(1e-20, rel=1e-12, abs=0)
    r = run(kinetic(model="reversible", a0_m=0, b0_m=0, kr_s=1))
    for p in r["points"]:
        assert all(p[k] == 0 for k in ("a_m", "b_m", "forward_m_s", "reverse_m_s"))


@pytest.mark.parametrize("settings", [dict(kf_s=-1), dict(duration_s=0), dict(a0_m=-1),
                        dict(points=1002), dict(points=True), dict(model="guess"), dict(kf_s=float("nan")),
                        dict(model="reversible"), dict(run_label="\n"), dict(a0_m=10**400)])
def test_invalid_kinetic_inputs_recover(settings):
    error = analyze_request({"id": "검사", "simulation": kinetic(**settings)})
    assert not error["ok"] and error["error"]["code"] == "invalid_simulation"
    assert run(kinetic())["model"] == "irreversible"


@pytest.mark.parametrize("invalid", [
    dict(amounts=[dict(value=1, unit="mol")]), dict(amounts=[dict(value=1, unit="kg"), dict(value=1, unit="mol")]),
    dict(amounts=[dict(value=-1, unit="g"), dict(value=1, unit="g")]),
    dict(amounts=[dict(value=1, unit="g", purity_percent=101), dict(value=1, unit="g")]),
    dict(measured=dict(product_index=-1, value=1, unit="g")),
    dict(reaction=dict(reactants=[formula("H2")], products=[formula("H2O")])),
    dict(reaction=dict(reactants=[formula("Na+")], products=[formula("Na")])),
])
def test_invalid_amounts_and_imbalanced_equations(invalid):
    result = analyze_request({"id": "검사", "simulation": dict(water(), **invalid)})
    assert result["error"]["code"] == "invalid_simulation"
    assert run(water())["operation"] == "amounts"


def test_distinct_operation_and_bounded_finite_results():
    assert not analyze_request(dict(id="x", simulation=kinetic(), smiles="C"))["ok"]
    extreme = kinetic(arrhenius=dict(reference_k=1, temperature_k=1000, ea_forward_kj_mol=1000))
    assert analyze_request(dict(id="x", simulation=extreme))["error"]["code"] == "invalid_simulation"
    json.dumps(run(kinetic(points=1001)), allow_nan=False)
