import math

import pytest

from engines.chemistry.mechanisms import mechanism


def run(**changes):
    request = dict(operation="trajectory", example="ester", a0_m=1, k1_s=0.1, k2_s=0.04, duration_s=60)
    return mechanism(dict(request, **changes))


@pytest.mark.parametrize("k1,k2", [(1, 1), (1, 1 + 1e-13), (1 - 1e-13, 1)])
def test_coincident_or_nearly_equal_rate_constants(k1, k2):
    points = run(a0_m=2, k1_s=k1, k2_s=k2, duration_s=2)["points"]
    assert len(points) == 101
    assert points[0] == dict(time_s=0, a_m=2, i_m=0, p_m=0)
    for row in points:
        t = row["time_s"]
        assert row["a_m"] == pytest.approx(2 * math.exp(-t), abs=1e-12)
        assert row["i_m"] == pytest.approx(2 * t * math.exp(-t), abs=1e-12)
        assert row["p_m"] == pytest.approx(2 * (1 - (1 + t) * math.exp(-t)), abs=1e-12)


def test_distinct_rates_exact_intermediate_peak_and_mass_conservation():
    t_peak = math.log(2)
    points = run(k1_s=1, k2_s=2, duration_s=2*t_peak)["points"]
    peak = max(points, key=lambda p: p["i_m"])
    assert peak["time_s"] == pytest.approx(t_peak)
    assert (peak["a_m"], peak["i_m"], peak["p_m"]) == pytest.approx((0.5, 0.25, 0.25))
    for row in points:
        assert all(row[key] >= 0 for key in ("a_m", "i_m", "p_m"))
        assert row["a_m"] + row["i_m"] + row["p_m"] == pytest.approx(1)


def test_small_time_preserves_quadratic_product_concentration():
    last = run(k1_s=1e-9, k2_s=2e-9, duration_s=1e-6)["points"][-1]
    assert last["p_m"] == pytest.approx(1e-30, rel=1e-12, abs=0)


@pytest.mark.parametrize("k1,k2,expected", [(0, 0, (1, 0, 0)), (0, 1, (1, 0, 0)),
                                           (1, 0, (math.exp(-1), 1-math.exp(-1), 0)),
                                           (1e6, 1e6, (0, 0, 1))])
def test_stopped_and_fast_limits(k1, k2, expected):
    last = run(k1_s=k1, k2_s=k2, duration_s=1)["points"][-1]
    assert (last["a_m"], last["i_m"], last["p_m"]) == pytest.approx(expected)


@pytest.mark.parametrize("example,n", [("ester", 3), ("carbonate", 2)])
def test_lesson_identifies_changes_sources_and_example_assumptions(example, n):
    result = run(example=example)
    assert result["inputs"]["example"] == example and result["version"] == 1
    assert len(result["steps"]) == n
    assert all(step["change"] and step["equation"] and step["title"] for step in result["steps"])
    assert result["intermediate"] and result["assumptions"] and result["source_url"].startswith("https://")
    if example == "carbonate":
        assert all("⇌" in step["equation"] for step in result["steps"])


@pytest.mark.parametrize("temperature,k_constant,expected", [
    (298.15, 10, -5.70801), (298.15, 0.1, 5.70801), (500, 1, 0), (400, math.e, -3.325785),
])
def test_thermodynamic_relation_uses_dimensionless_k_and_kilojoules(temperature, k_constant, expected):
    result = mechanism(dict(operation="equilibrium", temperature_k=temperature, k_standard=k_constant))
    assert result["delta_g_kj_mol"] == pytest.approx(expected, abs=1e-5)


@pytest.mark.parametrize("changes", [dict(k1_s=-1), dict(k2_s=True), dict(a0_m=None), dict(extra=1),
                                     dict(a0_m=float("nan")), dict(duration_s=0), dict(example=[]),
                                     dict(example="missing"), dict(k1_s=float("inf"))])
def test_invalid_trajectory_rejected(changes):
    with pytest.raises(ValueError, match="[가-힣]"):
        run(**changes)


@pytest.mark.parametrize("payload", [None, {}, {"operation": "equilibrium"},
    dict(operation="equilibrium", temperature_k=0, k_standard=1),
    dict(operation="equilibrium", temperature_k=300, k_standard=-1),
    dict(operation="equilibrium", temperature_k=300, k_standard=0)])
def test_invalid_equilibrium_or_envelope_rejected(payload):
    with pytest.raises(ValueError, match="[가-힣]"):
        mechanism(payload)


def test_worker_rejects_invalid_mechanism_then_returns_the_requested_run():
    from engines.chemistry.worker import analyze_request
    bad = analyze_request({"id": "bad", "mechanism": {"operation": "trajectory"}})
    assert bad["id"] == "bad" and bad["error"]["code"] == "invalid_mechanism"
    payload = dict(operation="trajectory", example="carbonate", a0_m=0.25, k1_s=1, k2_s=1, duration_s=1)
    reply = analyze_request({"id": "good", "mechanism": payload})
    assert reply["id"] == "good" and reply["ok"]
    assert reply["mechanism"]["points"][-1]["i_m"] == pytest.approx(0.25 / math.e)
