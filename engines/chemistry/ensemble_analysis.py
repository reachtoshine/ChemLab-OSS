"""Derived alignment and 2D properties for conformers of one mapped molecule."""

import math
from time import monotonic

import numpy as np
from rdkit import Chem
from rdkit.Chem import Crippen, Descriptors, rdMolDescriptors


MAX_MAPS = 128
COMPARISON_SECONDS = 10
DEFINITION = (
    "Heavy-atom RMSD (Å) after unweighted, proper-rotation Kabsch alignment. "
    "Correspondence minimizes RMSD over up to 128 stereochemistry-preserving heavy-atom "
    "graph automorphisms, including input index identity. Isotopes and atom-map labels "
    "distinguish atoms. Conjugated terminal groups with different bond orders or formal "
    "charges are kept distinct. Matrix rows are references and columns are targets. "
    "Each 4×4 transform maps original target coordinates into the reference frame."
)


def _graph_signature(molecule):
    atoms = tuple(
        (atom.GetAtomicNum(), atom.GetIsotope(), atom.GetFormalCharge(), atom.GetAtomMapNum(),
         atom.GetChiralTag(), atom.GetIsAromatic(), atom.GetNumRadicalElectrons(),
         atom.GetTotalNumHs())
        for atom in molecule.GetAtoms()
    )
    bonds = sorted(
        (min(bond.GetBeginAtomIdx(), bond.GetEndAtomIdx()),
         max(bond.GetBeginAtomIdx(), bond.GetEndAtomIdx()), bond.GetBondType(),
         bond.GetIsAromatic(), bond.GetStereo(), tuple(sorted(bond.GetStereoAtoms())))
        for bond in molecule.GetBonds()
    )
    return atoms, bonds


def _heavy_maps(molecule, indices):
    # Rank the full graph first so a deuterium substituent or mapped H can
    # distinguish two heavy atoms even though H coordinates never enter the fit.
    ranks = Chem.CanonicalRankAtoms(molecule, breakTies=False)
    heavy = Chem.RemoveAllHs(molecule)
    for atom, index in zip(heavy.GetAtoms(), indices):
        atom.SetIntProp("alignmentClass", ranks[index])
    params = Chem.SubstructMatchParameters()
    params.uniquify = False
    params.useChirality = True
    params.atomProperties = ["alignmentClass"]
    params.maxMatches = MAX_MAPS + 1
    matches = heavy.GetSubstructMatches(heavy, params)
    identity = tuple(range(len(indices)))
    # A truncated set must still contain the inverse of each map; otherwise
    # reversing pruning/energy-sort order can change the reported distance.
    choices = {identity: None}
    truncated = False
    for match in matches:
        if match in choices:
            continue
        reverse = tuple(np.argsort(match))
        needed = 1 if reverse == match else 2
        if len(choices) + needed > MAX_MAPS:
            truncated = True
            continue
        choices[match] = choices[reverse] = None
    return np.array(list(choices)), truncated


def _alignment(reference, target, maps):
    ref_mean = reference.mean(axis=0)
    target_mean = target.mean(axis=0)
    ref = (reference - ref_mean)[maps]
    probe = target - target_mean
    # With one heavy atom translation suffices. For collinear atoms the SVD
    # gives one valid rotation among the infinitely many equivalent fits.
    if len(target) == 1:
        matrix = np.eye(4)
        matrix[:3, 3] = ref_mean - target_mean
        return 0., matrix
    left, _, right = np.linalg.svd(probe.T @ ref)
    left[:, :, -1] *= np.where(np.linalg.det(left @ right) < 0, -1., 1.)[:, None]
    rotations = left @ right
    residual = probe @ rotations - ref
    msd = np.sum(residual * residual, axis=(1, 2)) / len(probe)
    best = int(np.argmin(msd))
    matrix = np.eye(4)
    matrix[:3, :3] = rotations[best].T
    matrix[:3, 3] = ref_mean - matrix[:3, :3] @ target_mean
    return math.sqrt(msd[best]), matrix


class HeavyAtomPruner:
    """Reuse symmetry maps when screening valid conformers from a single graph."""

    def __init__(self, reference_molecule):
        self.indices = [atom.GetIdx() for atom in reference_molecule.GetAtoms()
                        if atom.GetAtomicNum() > 1]
        self.maps, self.truncated = (_heavy_maps(reference_molecule, self.indices)
                                     if self.indices else (None, False))

    def is_duplicate(self, candidate, retained, threshold, *, deadline=None):
        if self.maps is None or threshold == 0:
            return False
        target = candidate.GetConformer().GetPositions()[self.indices]
        for mol in retained:
            if deadline is not None and monotonic() >= deadline:
                raise TimeoutError("Time limit reached while pruning conformers.")
            ref = mol.GetConformer().GetPositions()[self.indices]
            distance, _ = _alignment(ref, target, self.maps)
            if distance < threshold:
                return True
        return False


def comparisons(molecules, *, deadline=None):
    """Compute each unordered pair once; preserve coordinates and partial results."""
    count = len(molecules)
    if count > 40:
        raise ValueError("Comparisons support at most 40 conformers.")
    rmsd = [[None] * count for _ in molecules]
    transforms = [[None] * count for _ in molecules]
    warnings = []
    result = {"rmsd": rmsd, "transforms": transforms, "definition": DEFINITION,
              "warnings": warnings}
    if count == 0:
        return result
    stop = monotonic() + COMPARISON_SECONDS
    if deadline is not None:
        stop = min(stop, deadline)
    graph = _graph_signature(molecules[0])
    indices = [atom.GetIdx() for atom in molecules[0].GetAtoms() if atom.GetAtomicNum() > 1]
    coordinates = []
    for i, mol in enumerate(molecules):
        if i and graph != _graph_signature(mol):
            raise ValueError("Conformers must share the same indexed, mapped graph.")
        if mol.GetNumConformers() != 1:
            raise ValueError("Each molecule must have exactly one conformer.")
        if not indices:
            continue
        xyz = mol.GetConformer().GetPositions()[indices]
        if (not np.isfinite(xyz).all() or any(
            np.any(np.sum((xyz[:j] - point) ** 2, axis=1) < 1e-12)
            for j, point in enumerate(xyz)
        )):
            coordinates.append(None)
            warnings.append(f"Conformer {i + 1} has nonfinite or coincident heavy-atom coordinates.")
            continue
        coordinates.append(xyz)
        rmsd[i][i], transforms[i][i] = 0., np.eye(4).tolist()
    if not indices:
        warnings.append("Heavy-atom RMSD is unavailable for a molecule containing only hydrogen.")
        return result
    if count == 1:
        return result
    timeout_warning = "Comparison time limit reached. Unfinished pairs are unavailable."
    if monotonic() >= stop:
        warnings.append(timeout_warning)
        return result
    maps, truncated = _heavy_maps(molecules[0], indices)
    if truncated:
        warnings.append(f"Symmetry search capped at {MAX_MAPS} maps. RMSD is an upper bound.")
    for i, ref in enumerate(coordinates):
        for j in range(i + 1, count):
            if monotonic() >= stop:
                warnings.append(timeout_warning)
                return result
            if ref is None or coordinates[j] is None:
                continue
            try:
                distance, matrix = _alignment(ref, coordinates[j], maps)
            except np.linalg.LinAlgError:
                warnings.append(f"Alignment failed for conformers {i + 1} and {j + 1}.")
                continue
            inverse = np.eye(4)
            inverse[:3, :3] = matrix[:3, :3].T
            inverse[:3, 3] = -inverse[:3, :3] @ matrix[:3, 3]
            rmsd[i][j] = rmsd[j][i] = distance
            transforms[i][j], transforms[j][i] = matrix.tolist(), inverse.tolist()
    return result


def descriptors(molecule):
    """Evaluate RDKit 2D properties on an H-normalized copy, retaining isotopes."""
    methods = (
        ("formula", "", "RDKit CalcMolFormula", rdMolDescriptors.CalcMolFormula),
        ("molecular_weight", "g/mol", "RDKit Descriptors.MolWt", Descriptors.MolWt),
        ("exact_mass", "Da", "RDKit CalcExactMolWt", rdMolDescriptors.CalcExactMolWt),
        ("logp", "dimensionless", "RDKit Crippen.MolLogP (Wildman–Crippen)", Crippen.MolLogP),
        ("tpsa", "Å²", "RDKit CalcTPSA (Ertl, N/O)", rdMolDescriptors.CalcTPSA),
        ("hbd", "count", "RDKit CalcNumHBD", rdMolDescriptors.CalcNumHBD),
        ("hba", "count", "RDKit CalcNumHBA", rdMolDescriptors.CalcNumHBA),
        ("rotatable_bonds", "count", "RDKit CalcNumRotatableBonds (Strict)",
         lambda mol: rdMolDescriptors.CalcNumRotatableBonds(
             mol, rdMolDescriptors.NumRotatableBondsOptions.Strict)),
        ("ring_count", "count", "RDKit CalcNumRings (symmetrized SSSR)", rdMolDescriptors.CalcNumRings),
        ("fraction_csp3", "fraction", "RDKit CalcFractionCSP3", rdMolDescriptors.CalcFractionCSP3),
    )
    normalized = Chem.RemoveHs(molecule)
    rows = {}
    for key, unit, method, calculate in methods:
        value = error = None
        try:
            value = calculate(normalized)
            if isinstance(value, float) and not math.isfinite(value):
                raise ValueError("nonfinite result")
        except Exception as exc:
            value, error = None, f"{method} failed: {exc}"
        rows[key] = {"value": value, "unit": unit, "method": method, "error": error}
    return rows
