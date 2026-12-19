"""Generate the web catalog from the same definitions as the desktop."""

import json
import sys
from pathlib import Path
from rdkit import Chem, rdBase
from rdkit.Chem import AllChem

from engines.chemistry.exploration import PATTERNS
from engines.chemistry.exploration_data import COMPOUNDS
from engines.nuclear import constants, prepare_nuclides
from engines.nuclear.elements import ELEMENTS
from engines.particles import prepare_pdg
from urllib.request import urlopen


def particles():
    data_file = Path(prepare_pdg.__file__).with_name("pdg2025.py")
    if not data_file.is_file():
        with urlopen(prepare_pdg.URL, timeout=30) as response:
            raw = response.read(200000)
        data_file.write_text(prepare_pdg.generate(raw), encoding="utf-8")
    from engines.particles.atlas import ROWS, VERSION
    from engines.particles.diagrams import PROCESSES

    return dict(rows=ROWS, diagrams=PROCESSES, version=VERSION, digest=prepare_pdg.DIGEST)


def conformers(smiles):
    molecule = Chem.AddHs(Chem.MolFromSmiles(smiles))
    settings = AllChem.ETKDGv3()
    settings.randomSeed = 42
    ids = AllChem.EmbedMultipleConfs(molecule, numConfs=8, params=settings)
    if not ids:
        raise RuntimeError(f"No conformers for {smiles}")
    results = AllChem.MMFFOptimizeMoleculeConfs(molecule, numThreads=1, maxIters=500)
    members = []
    for identifier, (status, energy) in zip(ids, results, strict=True):
        if status == 0:
            points = molecule.GetConformer(identifier).GetPositions().tolist()
            members.append(dict(id=int(identifier), energy=energy, points=points))
    if not members:
        raise RuntimeError(f"No converged conformers for {smiles}")
    return dict(
        smiles=smiles,
        atoms=[atom.GetSymbol() for atom in molecule.GetAtoms()],
        bonds=[[b.GetBeginAtomIdx(), b.GetEndAtomIdx()] for b in molecule.GetBonds()],
        members=sorted(members, key=lambda member: member["energy"]),
    )


def catalog():
    return dict(
        elements=ELEMENTS, patterns=PATTERNS, compounds=COMPOUNDS, particles=particles(),
        nuclides=dict(digest=prepare_nuclides.DIGEST, source=prepare_nuclides.SOURCE,
                      electron=constants.ELECTRON_U, neutron=constants.NEUTRON_U,
                      proton=constants.PROTON_U, uMeV=constants.U_MEV, year=constants.JULIAN_YEAR_S),
        geometry=dict(
            version=rdBase.rdkitVersion, model="ETKDGv3 / MMFF94", seed=42,
            examples=[conformers("CCO"), conformers("CCCC")],
        ),
    )


if __name__ == "__main__":
    Path(sys.argv[1]).write_text(
        json.dumps(catalog(), ensure_ascii=False, allow_nan=False, separators=(",", ":")) + "\n",
        encoding="utf-8",
    )
