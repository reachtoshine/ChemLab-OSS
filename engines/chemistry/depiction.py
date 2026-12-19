"""Verified 2D depiction in the editor's coordinate frame and stable atom order."""

import math

from rdkit import Chem, rdBase
from rdkit.Chem import rdDepictor
from rdkit.Geometry import Point2D


BOND_LENGTH = 70.0
SCALE = BOND_LENGTH / 1.5  # RDKit drawing units to canvas units.
BAD_INPUT = "원자·결합 정보와 원본 Molfile이 일치하지 않아 정리할 수 없습니다."
BAD_GEOMETRY = "고정된 원자와 결합을 유지하면서 겹침 없는 배치를 만들 수 없습니다. 선택 영역을 넓혀 보세요."
BAD_STEREO = "정리 전후의 입체화학을 동일하게 확인할 수 없어 원래 구조를 유지합니다."


def _identity(mol):
    # Atom and bond order is unchanged in the candidate CTAB. Index-based
    # tags distinguish even symmetry-related atoms carrying user labels.
    atoms = [(a.GetAtomicNum(), a.GetIsotope(), a.GetAtomMapNum(), a.GetFormalCharge(),
              a.GetNumExplicitHs(), a.GetNumImplicitHs(), a.GetNumRadicalElectrons(),
              a.GetChiralTag(), a.GetIsAromatic()) for a in mol.GetAtoms()]
    bonds = [(b.GetBeginAtomIdx(), b.GetEndAtomIdx(), b.GetBondType(), b.GetIsAromatic(),
              b.GetStereo(), tuple(b.GetStereoAtoms())) for b in mol.GetBonds()]
    return atoms, bonds, Chem.GetMolFrags(mol), Chem.MolToSmiles(mol, isomericSmiles=True)


def _read_snapshot(request):
    graph, block = request.get("graph"), request.get("molblock")
    if not isinstance(graph, dict) or not isinstance(block, str) or len(block) > 2_000_000:
        raise ValueError(BAD_INPUT)
    atoms, bonds = graph.get("atoms"), graph.get("bonds")
    if (not isinstance(atoms, list) or not 0 < len(atoms) <= 999
            or not isinstance(bonds, list) or len(bonds) > 999):
        raise ValueError(BAD_INPUT)
    mol = Chem.MolFromMolBlock(block, removeHs=False)
    if mol is None or mol.GetNumAtoms() != len(atoms) or mol.GetNumBonds() != len(bonds):
        raise ValueError("RDKit에서 원래 구조의 원자가와 결합을 검증할 수 없습니다.")
    lines = block.splitlines()
    if len(lines) < 5 + len(atoms) + len(bonds) or not lines[3].rstrip().endswith("V2000"):
        raise ValueError(BAD_INPUT)
    coords = []
    ids = []
    for i, (a, row) in enumerate(zip(mol.GetAtoms(), atoms)):
        pos = mol.GetConformer().GetAtomPosition(i)
        x, y = row["x"], row["y"]
        if (type(row["id"]) is not int or row["id"] < 1 or row["id"] in ids
                or (a.GetSymbol(), a.GetFormalCharge(), a.GetIsotope(), a.GetAtomMapNum()) !=
                (row["element"], row["charge"], row.get("isotope", 0), row.get("atomMap", 0))
                or any(type(v) not in (int, float) or not math.isfinite(v) for v in (x, y))
                or abs(x - pos.x) > 0.000051 or abs(y - pos.y) > 0.000051 or pos.z != 0):
            raise ValueError(BAD_INPUT)
        ids.append(row["id"])
        coords.append(complex(x, y))
    bond_ids = set()
    for i, (b, row) in enumerate(zip(mol.GetBonds(), bonds)):
        line = lines[4 + len(atoms) + i].ljust(12)
        order, stereo = int(line[6:9]), int(line[9:12].strip() or "0")
        if (type(row["id"]) is not int or row["id"] < 1 or row["id"] in bond_ids
                or order not in (1, 2, 3) or stereo not in (0, 1, 6) or (stereo and order != 1)
                or (row["from"], row["to"], row["order"], row["stereo"]) !=
                (ids[b.GetBeginAtomIdx()], ids[b.GetEndAtomIdx()], order, stereo)):
            raise ValueError(BAD_INPUT)
        bond_ids.add(row["id"])
    selected, local = request.get("selected_atom_ids"), request.get("selected_only")
    if (type(local) is not bool or not isinstance(selected, list) or len(selected) > len(ids)
            or any(type(i) is not int or i not in ids for i in selected)
            or len(set(selected)) != len(selected) or bool(selected) != local):
        raise ValueError("선택 영역을 확인할 수 없습니다. 정리할 원자를 다시 선택하세요.")
    moving = {i for i, atom_id in enumerate(ids) if not local or atom_id in selected}
    return mol, lines, atoms, bonds, coords, moving


def _draw(mol, pins=None):
    pins = pins or {}
    rdDepictor.Compute2DCoords(mol, canonOrient=not pins, coordMap=pins,
                              forceRDKit=True, bondLength=1.5, useRingTemplates=True)
    return [complex(x, y) * SCALE for x, y, _ in mol.GetConformer().GetPositions()]


def _corner(points):
    return complex(min(p.real for p in points), min(p.imag for p in points))


def _layout(mol, coords, moving):
    if len(moving) == len(coords):
        points = _draw(Chem.Mol(mol))
        shift = _corner(coords) - _corner(points)
        return [p + shift for p in points]

    new = list(coords)
    mappings = []
    fragments = Chem.GetMolFrags(mol, asMols=True, fragsMolAtomMapping=mappings)
    for fragment, indices in zip(fragments, mappings):
        if not moving.intersection(indices):
            continue
        fixed = [j for j, idx in enumerate(indices) if idx not in moving]
        if not fixed:
            if len(indices) == 1:
                raise ValueError("선택한 고립 원자에는 정리할 결합이 없습니다.")
            points = _draw(fragment)
            shift = _corner([coords[i] for i in indices]) - _corner(points)
        else:
            shift = coords[indices[fixed[0]]]
            pins = {}
            for j in fixed:
                delta = (coords[indices[j]] - shift) / SCALE
                pins[j] = Point2D(delta.real, delta.imag)
            points = _draw(fragment, pins)
            if any(abs(points[j] + shift - coords[indices[j]]) > 0.001 for j in fixed):
                raise ValueError(BAD_GEOMETRY)
            if len(fixed) == 1:
                # One anchor fixes translation only. Retain the direction of
                # its longest reliable input bond to fix the free rotation.
                anchor = fixed[0]
                neighbors = fragment.GetAtomWithIdx(anchor).GetNeighbors()
                j = max((n.GetIdx() for n in neighbors), key=lambda k: abs(coords[indices[k]] - shift))
                old_vector, new_vector = coords[indices[j]] - shift, points[j] - points[anchor]
                if abs(old_vector) < 0.001 or abs(new_vector) < 0.001:
                    raise ValueError("경계 결합의 방향을 정할 수 없습니다. 선택 영역을 넓혀 보세요.")
                rotation = old_vector / abs(old_vector) * (new_vector / abs(new_vector)).conjugate()
                points = [(p - points[anchor]) * rotation for p in points]
        for j, idx in enumerate(indices):
            if idx in moving:
                new[idx] = points[j] + shift
    return new


def _cross(a, b):
    return a.real * b.imag - a.imag * b.real


def _validate_geometry(mol, points, moving):
    error = BAD_GEOMETRY if len(moving) < len(points) else "겹침이나 과도한 결합 왜곡 없이 이 구조를 배치할 수 없습니다."
    edges = [(b.GetBeginAtomIdx(), b.GetEndAtomIdx()) for b in mol.GetBonds()]
    for i in moving:
        if any(abs(points[i] - p) < 0.35 * BOND_LENGTH for j, p in enumerate(points) if j != i):
            raise ValueError(error)
    for e, (i, j) in enumerate(edges):
        touched = i in moving or j in moving
        a, b = points[i], points[j]
        vector = b - a
        length = abs(vector)
        if touched and not 0.80 * BOND_LENGTH <= length <= 1.20 * BOND_LENGTH:
            raise ValueError(error)
        if length < 1e-8:
            continue
        for k, p in enumerate(points):
            if k in (i, j) or not (touched or k in moving):
                continue
            along = (p - a) / vector
            if 0 < along.real < 1 and abs(along.imag) * length < 0.14 * BOND_LENGTH:
                raise ValueError(error)
        for k, l in edges[:e]:
            if k in (i, j) or l in (i, j) or not (touched or k in moving or l in moving):
                continue
            c, d = points[k], points[l]
            if (_cross(vector, c-a) * _cross(vector, d-a) < 0
                    and _cross(d-c, a-c) * _cross(d-c, b-c) < 0):
                raise ValueError(error)


def _cleanup(request):
    mol, lines, atoms, bonds, coords, moving = _read_snapshot(request)
    before = _identity(mol)
    if request["selected_only"] and all(mol.GetAtomWithIdx(i).GetDegree() == 0 for i in moving):
        raise ValueError("선택한 고립 원자에는 정리할 결합이 없습니다.")
    points = _layout(mol, coords, moving)
    for i in moving:
        p = points[i]
        if any(not math.isfinite(v) or len(f"{v:.4f}") > 10 for v in (p.real, p.imag)):
            raise ValueError("정리한 좌표가 Molfile의 표현 범위를 벗어납니다.")
        # Preserve an already clean high-precision project coordinate.
        if abs(p - coords[i]) < 0.0001:
            points[i] = coords[i]
        else:
            points[i] = complex(round(p.real, 4), round(p.imag, 4))
    _validate_geometry(mol, points, moving)
    for i, p in enumerate(points):
        lines[4+i] = f"{p.real:10.4f}{p.imag:10.4f}" + lines[4+i][20:]
        mol.GetConformer().SetAtomPosition(i, (p.real, p.imag, 0.0))

    wedges = []
    for i, (b, row) in enumerate(zip(mol.GetBonds(), bonds)):
        stereo = row["stereo"]
        if stereo:
            center = b.GetBeginAtomIdx()
            if mol.GetAtomWithIdx(center).GetChiralTag() not in (
                    Chem.ChiralType.CHI_TETRAHEDRAL_CW, Chem.ChiralType.CHI_TETRAHEDRAL_CCW):
                raise ValueError(BAD_STEREO)
            Chem.WedgeBond(b, center, mol.GetConformer())
            stereo = {Chem.BondDir.BEGINWEDGE: 1, Chem.BondDir.BEGINDASH: 6}.get(b.GetBondDir())
            if stereo is None or (center not in moving and b.GetEndAtomIdx() not in moving and stereo != row["stereo"]):
                raise ValueError(BAD_STEREO)
            k = 4 + len(atoms) + i
            lines[k] = lines[k][:9] + f"{stereo:3}" + lines[k][12:]
        wedges.append({"id": row["id"], "stereo": stereo})

    verified = Chem.MolFromMolBlock("\n".join(lines) + "\n", removeHs=False)
    if verified is None or _identity(verified) != before:
        raise ValueError(BAD_STEREO)
    return {"atoms": [{"id": a["id"], "x": p.real, "y": p.imag} for a, p in zip(atoms, points)],
            "bonds": wedges, "method": "RDKit Compute2DCoords", "rdkit_version": rdBase.rdkitVersion}


def cleanup_2d(request):
    """Return positional edits only after re-reading the actual candidate V2000."""
    try:
        return _cleanup(request)
    except ValueError as exc:
        if any("가" <= c <= "힣" for c in str(exc)):
            raise
        raise ValueError(BAD_INPUT) from exc
    except (RuntimeError, IndexError, KeyError, TypeError, AttributeError, OverflowError) as exc:
        raise ValueError(BAD_INPUT) from exc
