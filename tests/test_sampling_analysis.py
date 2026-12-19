"""Numerical checks independent of stochastic RDKit embedding."""

import csv
import io
import math

import pytest

from engines.chemistry.sampling_analysis import analyze_sampling, sampling_csv


def member(i, energy, field="MMFF94"):
    return {"id": i, "energy": energy, "geometry": {"force_field": field}}


def run(members, matrix=None, threshold=0.5, temperature=None):
    if matrix is None:
        matrix = [[0. if i == j else 1. for j in members] for i in members]
    return analyze_sampling(members, {"rmsd": matrix},
                            {"cluster_rms": threshold, "temperature": temperature})


def test_grouped_statistics_use_comparable_final_energies_only():
    members = [member(0, -3), member(1, 1), member(2, 101, "UFF"), member(3, None),
               member(4, float("nan")), member(5, 0., "none")]
    report = run(members)
    mmff, uff = report["energy_groups"]
    assert mmff["absolute"] == {"min": -3, "max": 1, "mean": -1, "stddev": 2, "range": 4, "median": -1}
    assert mmff["relative"] == {"min": 0, "max": 4, "mean": 2, "stddev": 2, "range": 4, "median": 2}
    assert uff["absolute"]["min"] == 101
    assert uff["relative"]["max"] == 0
    assert uff["histogram"] == [{"lower": 0, "upper": 0, "count": 1}]
    assert uff["weights"] == uff["sensitivity"] == []
    assert report["unscored_member_ids"] == [3, 4, 5]
    assert report["representative_comparisons"][0]["energy_delta"] == 4
    assert report["representative_comparisons"][1]["energy_delta"] is None


def test_histogram_edges_and_equal_energies():
    group, = run([member(i, e) for i, e in enumerate([-10, -9, -8, -8])])["energy_groups"]
    assert group["histogram"] == [{"lower": 0., "upper": 1., "count": 1},
                                  {"lower": 1., "upper": 2., "count": 3}]
    group, = run([member(0, -88), member(1, -88)], temperature=300)["energy_groups"]
    assert [w["weight"] for w in group["weights"]] == [0.5, 0.5]
    assert group["histogram"] == [{"lower": 0., "upper": 0., "count": 2}]


def test_boltzmann_weights_ratio_temperature_and_underflow():
    # Independent known ratio 1:2 at a gap RT ln(2), plus a negligibly populated member.
    gap = 8.314462618 * 300 * math.log(2) / 4184
    group, = run([member(0, -100), member(1, -100 + gap), member(2, 1e7)],
                 temperature=300)["energy_groups"]
    assert [w["weight"] for w in group["weights"]] == pytest.approx([2/3, 1/3, 0.])
    cold, warm = group["sensitivity"]
    assert [cold["temperature_k"], warm["temperature_k"]] == pytest.approx([270, 330])
    assert cold["weights"][0]["weight"] > 2/3 > warm["weights"][0]["weight"]
    for t in (1e-320, 1e12):
        group, = run([member(0, -1000.), member(1, 1.)], temperature=t)["energy_groups"]
        assert sum(w["weight"] for w in group["weights"]) == pytest.approx(1.)


@pytest.mark.parametrize("t", [0, -1, True, float("nan"), float("inf")])
def test_unphysical_temperatures_rejected(t):
    with pytest.raises(ValueError, match="Temperature"):
        run([], temperature=t)


def test_leader_threshold_is_inclusive_and_does_not_chain_clusters():
    members = [member(20, 1), member(10, 0), member(30, -2)]
    matrix = [[0, .5, .5], [.5, 0, .8], [.5, .8, 0]]
    result = run(members, matrix)
    assert [{k: c[k] for k in ("id", "representative_id", "member_ids", "count")} for c in result["clusters"]] == [
        {"id": 1, "representative_id": 10, "member_ids": [10, 20], "count": 2},
        {"id": 2, "representative_id": 30, "member_ids": [30], "count": 1},
    ]
    assert result["representative_comparisons"] == [
        {"first_id": 10, "second_id": 30, "rmsd": .8, "force_field": "MMFF94", "energy_delta": -2}
    ]


def test_missing_rmsd_does_not_manufacture_a_discovery():
    members = [member(i, None) for i in range(4)]
    matrix = [[0, None, None, 1], [None, 0, None, None],
              [None, None, None, None], [1, None, None, 0]]
    result = run(members, matrix)
    assert result["unclustered_member_ids"] == [1, 2]
    assert [c["member_ids"] for c in result["clusters"]] == [[0], [3]]
    assert result["energy_groups"] == []
    assert any("Missing heavy-atom" in note for note in result["analysis_notes"])


def test_csv_recovers_analysis_history_and_reproducibility_fields():
    members = [member(0, -2), member(1, 0)]
    matrix = [[0., 1.], [1., 0.]]
    report = run(members, matrix, temperature=300)
    report.update(settings={"temperature": 300}, history=[{"attempted": 2}],
                  candidates=[{"seed": 42}], warnings=["partial, see\nreason"])
    rows = csv.DictReader(io.StringIO(sampling_csv(report, members, {"rmsd": matrix}), newline=""))
    data = {(row["section"], row["field"]): row["value"] for row in rows}
    assert float(data["energy_groups", "[0].absolute.mean"]) == -1
    assert float(data["energy_groups", "[0].weights[0].weight"]) > 0.5
    assert data["settings", "temperature"] == "300"
    assert data["history", "[0].attempted"] == "2"
    assert data["candidates", "[0].seed"] == "42"
    assert data["clusters", "[1].representative_id"] == "1"
    assert data["retained_members", "[0].force_field"] == "MMFF94"
    assert data["rmsd_angstrom", "0,1"] == "1.0"
    assert data["warnings", "[0]"] == "partial, see\nreason"


def test_cluster_energy_summary_preserves_methods_and_missing_count():
    members = [member(0, -2), member(1, 2), member(2, -9, "UFF"), member(3, None)]
    group, = run(members, [[0.] * 4 for _ in members])["clusters"]
    mmff, uff = group["energy_groups"]
    assert mmff["force_field"] == "MMFF94"
    assert mmff["count"] == 2
    assert mmff["absolute"]["mean"] == 0
    assert mmff["absolute"]["stddev"] == 2
    assert uff["absolute"]["min"] == -9
    assert group["missing_energy_count"] == 1

def test_weights_exclude_unscored_members_and_normalize_each_field():
    members = [member(0, None), member(1, -2), member(2, float("inf")),
               member(3, 11, "UFF"), member(4, 0, "none")]
    mmff, uff = run(members, temperature=298.15)["energy_groups"]
    assert mmff["weights"] == [{"member_id": 1, "weight": 1.}]
    assert uff["weights"] == [{"member_id": 3, "weight": 1.}]