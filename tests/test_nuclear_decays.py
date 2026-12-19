import csv
import io
import json
import math

import pytest

from engines.nuclear.decays import AVOGADRO, explore


def run(op="decaySingle", **kwargs):
    return explore(dict(operation=op, **kwargs))


def test_half_life_in_physical_units():
    r = run(start_s=100, duration_s=2, half_life_s=2, amount=8, target_fraction=.125)
    p = r["points"][-1]
    assert p["time_s"] == 102 and p["population"] == 4
    assert p["activity_bq"] == pytest.approx(4 * math.log(2) / 2)
    assert r["target_time_s"] == 6
    assert len(list(csv.DictReader(io.StringIO(r["csv"])))) == 81


@pytest.mark.parametrize("unit,amount,mass", [("mol", 1, None), ("g", 12, 12)])
def test_units(unit, amount, mass):
    assert run(unit=unit, amount=amount, molar_mass=mass)["points"][0]["population"] == AVOGADRO


def test_stable_zero_tiny_and_long_intervals():
    r = run(half_life_s=None)
    assert r["points"][-1]["activity_bq"] == 0 and r["target_time_s"] is None
    assert run(half_life_s=None, target_fraction=1)["target_time_s"] == 0
    assert run(amount=0)["points"][-1]["population"] == 0
    assert run(duration_s=1e-30)["points"][-1]["decayed_fraction"] > 0
    assert run(duration_s=1e90)["points"][-1]["population"] == 0


@pytest.mark.parametrize("bad", [dict(duration_s=-1), dict(half_life_s=0), dict(unit="mg"),
                         dict(target_fraction=0), dict(duration_s=math.nan), dict(amount=True),
                         dict(unit="g"), dict(start_s=1e50), dict(half_life_s=math.inf)])
def test_invalid_inputs(bad):
    with pytest.raises(ValueError):
        run(**bad)


def test_monte_carlo():
    params = dict(duration_s=10, half_life_s=10, amount=2000, repeats=32)
    r = run("decayStochastic", **params)
    assert r == run("decayStochastic", **params)
    assert r["event_times_s"] == sorted(r["event_times_s"])
    p = r["points"][-1]
    assert p["sample"] == 2000 - len(r["event_times_s"])
    assert abs(p["sample_mean"] - 1000) < 5 * math.sqrt(500/32)
    assert p["sample_sd"] > 0
    assert run("decayStochastic", amount=0)["event_times_s"] == []


@pytest.mark.parametrize("bad", [dict(amount=2001), dict(repeats=0), dict(unit="mol"), dict(seed=-1)])
def test_stochastic_bounds(bad):
    with pytest.raises(ValueError):
        run("decayStochastic", **bad)


def nodes(h):
    return [dict(id="A", half_life_s=10, branches=[dict(to="B", fraction=1)]),
            dict(id="B", half_life_s=h, branches=[dict(to="C", fraction=1)]),
            dict(id="C", half_life_s=None)]


@pytest.mark.parametrize("h", [10, 10.000000001])
def test_equal_nearly_equal_rates(h):
    p = run("decayChain", nodes=nodes(h), duration_s=10, amount=1)["points"][-1]
    assert p["n0"] == pytest.approx(.5)
    assert p["n1"] == pytest.approx(.5*math.log(2))
    assert p["n0"] + p["n1"] + p["n2"] == pytest.approx(1)
    assert p["activity_bq"] == pytest.approx(p["a0_bq"] + p["a1_bq"])


def test_stiff_chain():
    p = run("decayChain", nodes=nodes(1e-20), duration_s=10, amount=1)["points"][-1]
    assert p["n0"] == pytest.approx(.5)
    assert p["n2"] == pytest.approx(.5)
    assert p["n1"] < 1e-16


def test_incomplete_and_branching():
    p = run("decayChain", example="branching", amount=100, duration_s=10)["points"][-1]
    assert p["n1"] == pytest.approx(35)
    assert p["n2"] == pytest.approx(15)
    for kwargs in [dict(example="incomplete"),
                   dict(nodes=[dict(id="A", half_life_s=10, branches=[dict(to="Z", fraction=1)])])]:
        r = run("decayChain", **kwargs)
        assert r["warnings"] and r["points"][-1]["outside"] > 0
        json.dumps(r, allow_nan=False)


def test_invalid_branch_and_missing_half_life():
    for g in [[dict(id="A")], [dict(id="A", half_life_s=1, branches=[dict(to="B", fraction=1.1)])]]:
        with pytest.raises(ValueError):
            run("decayChain", nodes=g)

def test_evaluated_silicon_32_chain():
    r = run("decayChain", example="silicon32", duration_s=157*365.25*86400, amount=1)
    assert [n["id"] for n in r["nodes"]] == ["Si-32", "P-32", "S-32"]
    assert r["dataset"] == "NUBASE2020" and not r["warnings"]
    p = r["points"][-1]
    assert p["n0"] == pytest.approx(.5)
    assert p["n1"]+p["n2"] == pytest.approx(.5)
    assert "P-32_activity_Bq" in r["csv"].splitlines()[0]
