"""Compute reference values with the installed desktop engine."""

import json
from pathlib import Path
from rdkit import Chem
from rdkit.Chem import Descriptors, rdMolDescriptors

from engines.chemistry.exploration import functional_groups
from engines.chemistry.reaction import analyze_reaction
from engines.chemistry.simulator import amounts, kinetics
from engines.nuclear.decays import explore
from engines.nuclear import nuclides
from engines.particles.atlas import ROWS
from engines.particles.diagrams import PROCESSES


def reference():
    molecules = {}
    for text in ("CCO", "C(=O)O", "c1ccccc1", "[2H]O[2H]", "[Na+].[Cl-]",
                 "[13CH3][C@H](O)[NH3+]", "F/C=C/F", "[Fe+2]", "O=C=O"):
        molecule = Chem.MolFromSmiles(text)
        molecules[text] = dict(
            smiles=Chem.MolToSmiles(molecule), formula=rdMolDescriptors.CalcMolFormula(molecule),
            mass=round(Descriptors.MolWt(molecule), 3), exact=Descriptors.ExactMolWt(molecule),
            tpsa=rdMolDescriptors.CalcTPSA(molecule),
            groups={entry["id"]: len(entry["sites"]) for entry in functional_groups(molecule)},
        )
    equations = []
    for left, right in [(["H2", "O2"], ["H2O"]), (["C2H6", "O2"], ["CO2", "H2O"]),
                        (["Fe^3+", "OH-"], ["Fe(OH)3"]),
                        (["Al", "HCl"], ["AlCl3", "H2"]),
                        (["Ca(OH)2", "H3PO4"], ["Ca3(PO4)2", "H2O"])]:
        result = analyze_reaction(dict(solve=True,
                                      reactants=[dict(formula=f, coefficient=1) for f in left],
                                      products=[dict(formula=f, coefficient=1) for f in right]))
        equations.append((left, right, result["coefficients"]))
    yield_data = amounts(dict(operation="amounts", reaction=dict(
        reactants=[dict(formula="H2", coefficient=2), dict(formula="O2", coefficient=1)],
        products=[dict(formula="H2O", coefficient=2)]),
        amounts=[dict(value=3, unit="mol"), dict(value=1, unit="mol")]))
    rates = []
    for a0, b0, kf, kr, duration in [(1, 0, .23, 0, 15), (2, 1, .4, .2, 10), (0, 2, 0, 0, 10),
                                     (2, 0, 1e-12, .01, 10), (1, 0, 1e-8, 0, 1e-12)]:
        payload = dict(model="reversible" if kr else "irreversible", a0_m=a0, b0_m=b0, kf_s=kf,
                       duration_s=duration, points=101)
        if kr:
            payload["kr_s"] = kr
        value = kinetics(payload)
        rates.append(([a0, b0, kf, kr, duration], value["half_life_s"], value["equilibrium_constant"],
                      [[p[k] for k in ("time_s", "a_m", "b_m")] for p in value["points"]]))
    decays = []
    for n, half, duration in [(1000, 10, 40), (0, 3.7, 12), (1e9, 1e-3, 1e-2)]:
        values = explore(dict(operation="decaySingle", amount=n, half_life_s=half, duration_s=duration))
        decays.append(([n, half, duration], values["points"][-1]))
    data = {}
    if Path(nuclides.__file__).with_name("nubase2020.txt").is_file():
        all_nuclides = nuclides.catalog()
        data = dict(size=len(all_nuclides), examples=[all_nuclides[key] for key in ("H-1", "C-14", "Tc-99m", "U-238")])
    return dict(molecules=molecules, equations=equations, yields=yield_data, rates=rates, decays=decays,
                nuclides=data, particles=ROWS, diagrams=PROCESSES)


if __name__ == "__main__":
    print(json.dumps(reference(), allow_nan=False))
