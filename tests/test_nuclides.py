import pytest
from pathlib import Path

from engines.nuclear.nuclides import catalog, explore
from engines.nuclear.prepare_nuclides import install_table, installed_table, read_verified_table
from engines.nuclear.reactions import EXAMPLES


def test_optional_nubase_install_keeps_verified_bytes(tmp_path, monkeypatch):
    monkeypatch.setenv("LOCALAPPDATA", str(tmp_path / "한글 사용자"))
    original = Path(__file__).resolve().parents[1] / "engines/nuclear/nubase2020.txt"
    installed = install_table(original)
    assert installed == installed_table()
    assert read_verified_table(installed) == original.read_bytes()

    invalid = tmp_path / "wrong.txt"
    invalid.write_text("invalid")
    with pytest.raises(ValueError, match="SHA-256"):
        install_table(invalid)
    assert read_verified_table(installed) == original.read_bytes()


def test_catalog_identity_and_missing_values():
    rows = catalog()
    assert len(rows) == 5826
    assert {row["z"] for row in rows.values()} == set(range(1, 119))
    assert all(row["z"] + row["n"] == row["a"] for row in rows.values())
    assert rows["Tc-99m"]["excitation_kev"] > 140
    assert rows["Tc-99m"]["level"] != rows["Tc-99"]["level"]
    assert rows["C-12"]["stable"] and rows["C-12"]["half_life_s"] is None
    assert rows["C-14"]["abundance_percent"] is None
    assert any(row["mass_estimated"] for row in rows.values())


@pytest.mark.parametrize("name", ["Carbon-14","C14","탄소-14","¹⁴₆C","¹⁴C"])
def test_search(name):
    record = explore({"operation":"nuclide", "query":name})["selected"]
    assert record["id"] == "C-14"
    assert record["half_life_s"] == pytest.approx(5700 * 365.25 * 86400)


def test_malformed_atomic_number():
    with pytest.raises(ValueError):
        explore({"operation":"nuclide", "query":"¹⁴₉₉₉C"})


def test_helium_binding_and_atomic_mass_convention():
    row = catalog()["He-4"]
    assert row["atom_u"] == pytest.approx(4.002603, abs=1e-6)
    assert row["nucleus_u"] < row["atom_u"]
    assert row["binding_mev"] == pytest.approx(28.296, abs=0.002)


@pytest.mark.parametrize("key", EXAMPLES)
def test_charge_baryon_lepton_conservation(key):
    r = explore({"operation":"nuclide_reaction", "example":key})
    assert r["conserved"]
    assert r["initial"] == r["final"]


@pytest.mark.parametrize("key,mev", [("pp1",0.420),("pp2",5.493),("pp3",12.86),("capture",2.225)])
def test_stellar_energy_scales(key, mev):
    assert explore({"operation":"nuclide_reaction","example":key})["q_mev"] == pytest.approx(mev, abs=.01)



def test_daughter_composition_and_isomer_notation():
    c = explore({"operation":"nuclide", "query":"C-14"})["daughters"][0]
    assert (c["symbol"],c["a"],c["dn"],c["dz"]) == ("N",14,-1,1)
    tc = explore({"operation":"nuclide", "query":"99mTc"})
    assert tc["selected"]["id"] == "Tc-99m"
    transition = next(d for d in tc["daughters"] if d["mode"] == "IT")
    assert transition["dn"] == transition["dz"] == 0
