"""Conventional vertices, additive quantum numbers and numerical regressions."""
import json
from fractions import Fraction
import math
import pytest

from engines.particles.atlas import ROWS, explore, kinematics
from engines.particles.diagrams import PROCESSES, vertex


def test_kind_counts_and_antiparticle_involution():
    assert len(ROWS) == 45
    for key, row in ROWS.items():
        mate = ROWS[row["anti"]]
        assert mate["anti"] == key and mate["mass_gev"] == row["mass_gev"]
        assert Fraction(mate["charge"]) == -Fraction(row["charge"])
        assert Fraction(mate["baryon"]) == -Fraction(row["baryon"])
        if row["valence"]:
            for k in ["charge","baryon"]:
                assert sum(Fraction(ROWS[p][k]) for p in row["valence"]) == Fraction(row[k])
    assert ROWS["p"]["valence"] == ["u","u","d"]
    assert ROWS["n"]["valence"] == ["u","d","d"]


def test_catalog_metadata_and_lifetime():
    catalog = explore({"operation":"particle_catalog"})
    assert json.loads(json.dumps(catalog, allow_nan=False))["dataset"].startswith("pdg2025")
    assert ROWS["nue"]["mass_gev"] is None and ROWS["g"]["mass_status"] == "모형값"
    assert ROWS["mu"]["mean_lifetime_s"] == pytest.approx(2.19698e-6,rel=1e-5)
    assert "2 GeV" in ROWS["s"]["detail"]


@pytest.mark.parametrize("process", PROCESSES, ids=[p["id"] for p in PROCESSES])
def test_diagram_graph_and_conservation(process):
    assert all(v["conserved"] for v in process["balance"].values())
    assert all(l["start"] in process["nodes"] and l["end"] in process["nodes"] for l in process["lines"])
    for i, v in enumerate(process["vertices"]):
        assert all(row["conserved"] for row in v["balance"].values())
        assert vertex([l["particle"] for l in process["lines"] if l["end"] == f"v{i}"],
                      [l["particle"] for l in process["lines"] if l["start"] == f"v{i}"])["supported"]
    if process["id"] == "beta":
        assert process["lines"][0]["virtual"] and process["lines"][0]["particle"] == "w-"


def test_editor_rejects_unsupported_and_invalid():
    assert not vertex(["gamma"], ["gamma", "gamma"])["supported"]
    assert not vertex(["nue"], ["nue", "gamma"])["supported"]
    for invalid in ([], {}, [None], ["xxx"], ["e"]*4):
        with pytest.raises(ValueError):
            vertex(invalid, ["e"])


def test_kinematics():
    assert kinematics(0, 7)["beta"] == 1
    assert kinematics(3, 0)["energy_gev"] == 3
    result = kinematics(3,4)
    assert (result["energy_gev"], result["kinetic_gev"], result["beta"]) == (5,2,.8)
    assert kinematics(1, 1e-10)["kinetic_gev"] == pytest.approx(5e-21,abs=1e-35)
    for bad in (True, None, math.inf, math.nan, -1, 1e200):
        with pytest.raises(ValueError):
            kinematics(bad, 1)
    with pytest.raises(ValueError):
        kinematics(0,0)
