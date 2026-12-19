"""Versioned classroom examples. A match describes a graph edit, not a prediction."""
from itertools import permutations
from math import isfinite

from rdkit import Chem
from rdkit.Chem import rdChemReactions, rdDepictor

if __package__:
    from .reaction import analyze_reaction
else:
    from reaction import analyze_reaction


CATALOG = [
    dict(id="ester-hydrolysis", version=1, name="아세트산 에틸 가수분해",
         requirements="아세트산 에틸과 물의 구조가 각각 1개 필요합니다. 수소는 암시적으로 표시합니다.",
         explanation="아세트산 에틸의 아실 탄소와 산소 사이 결합을 끊어 아세트산과 에탄올을 만듭니다. 이 규칙에서는 물의 산소가 아세트산의 하이드록실기에 들어갑니다. 산소 교환이나 실제 반응 조건은 모사하지 않습니다."),
    dict(id="ethyl-acetate-formation", version=1, name="아세트산과 에탄올의 에스터화",
         requirements="아세트산과 에탄올의 중성 구조가 각각 1개 필요합니다. 수소는 암시적으로 표시합니다.",
         explanation="아세트산의 아실 탄소와 에탄올의 산소 사이에 결합을 만듭니다. 이 규칙에서는 산의 하이드록실 산소가 물로 이동합니다."),
    dict(id="ethyl-acetate-saponification", version=1, name="아세트산 에틸의 비누화",
         requirements="아세트산 에틸(CCOC(C)=O)과 수산화 이온([OH-]) 구조가 각각 1개 필요합니다.",
         explanation="에스터의 아실–산소 결합이 끊어지고 아세트산 이온과 에탄올이 생깁니다. 물질과 전하를 보존하는 전체 변화입니다."),
    dict(id="carbon-dioxide-hydration", version=1, name="이산화 탄소의 수화",
         requirements="이산화 탄소(O=C=O)와 물(O) 구조가 각각 1개 필요합니다.",
         explanation="물의 산소와 탄소 사이에 결합이 생겨 탄산이 됩니다. 수용액에서 가역적인 수화의 정방향을 표시합니다."),
    dict(id="carbonic-acid-dehydration", version=1, name="탄산의 탈수",
         requirements="탄산(O=C(O)O) 구조가 1개 필요합니다.",
         explanation="탄산에서 물 한 분자가 빠져 이산화 탄소가 됩니다. 수화 평형의 역방향에 해당합니다."),
    dict(id="carbonic-acid-dissociation", version=1, name="탄산의 첫 번째 산 해리",
         requirements="탄산(O=C(O)O)과 물(O) 구조가 각각 1개 필요합니다.",
         explanation="탄산의 양성자 하나가 물로 이동하여 탄산수소 이온과 하이드로늄 이온이 됩니다. 암시적 수소의 이동은 원자 지도에 표시되지 않습니다."),
]
TRANSFORMS = {
    ("ethyl-acetate-formation", 1): rdChemReactions.ReactionFromSmarts(
        "[CH3:1][C:2](=[O:3])[OH:7].[OH:4][CH2:5][CH3:6]>>[C:1][C:2](=[O:3])[O:4][C:5][C:6].[OH2:7]"),
    ("ester-hydrolysis", 1): rdChemReactions.ReactionFromSmarts(
        "[CH3:1][C:2](=[O:3])[O:4][CH2:5][CH3:6].[OH2:7]>>[C:1][C:2](=[O:3])[OH:7].[OH:4][C:5][C:6]"),
    ("ethyl-acetate-saponification", 1): rdChemReactions.ReactionFromSmarts(
        "[CH3:1][C:2](=[O:3])[O:4][CH2:5][CH3:6].[OH-:7]>>[C:1][C:2](=[O:3])[OH0-:7].[OH:4][C:5][C:6]"),
    ("carbon-dioxide-hydration", 1): rdChemReactions.ReactionFromSmarts(
        "[O:1]=[C:2]=[O:3].[OH2:4]>>[OH:1][C:2](=[O:3])[OH:4]"),
    ("carbonic-acid-dehydration", 1): rdChemReactions.ReactionFromSmarts(
        "[OH:1][C:2](=[O:3])[OH:4]>>[O:1]=[C:2]=[O:3].[OH2:4]"),
    ("carbonic-acid-dissociation", 1): rdChemReactions.ReactionFromSmarts(
        "[OH:1][C:2](=[O:3])[OH:4].[OH2:5]>>[OH0-:1][C:2](=[O:3])[OH:4].[OH3+:5]"),
}
MAX_OUTCOMES = 8


def result(status, message, candidates=(), truncated=False):
    return dict(operation="generate", status=status, message=message,
                candidates=list(candidates), truncated=truncated)


def readable_block(block):
    """Reject V2000 attributes the editor cannot preserve, before RDKit normalizes them."""
    if not isinstance(block, str) or not 1 <= len(block) <= 200000:
        raise ValueError("Invalid Molblock size.")
    lines = block.splitlines()
    if len(lines) < 5 or not lines[3].rstrip().endswith("V2000"):
        raise ValueError("Use an editor-compatible 2D V2000 structure.")
    atoms, bonds = int(lines[3][:3]), int(lines[3][3:6])
    if not (1 <= atoms <= 999 and 0 <= bonds <= 999 and len(lines) >= 5 + atoms + bonds):
        raise ValueError("Invalid atom or bond count.")
    for line in lines[4:4 + atoms]:
        coords = [float(line[i:i+10]) for i in (0, 10, 20)]
        delta = int(line[34:36].strip() or 0)
        charge = int(line[36:39].strip() or 0)
        label = int(line[60:63].strip() or 0)
        if (not all(isfinite(v) for v in coords) or coords[2] != 0
                or not -3 <= delta <= 4 or charge not in (0, 1, 2, 3, 5, 6, 7) or not 0 <= label <= 999
                or any(int(line[i:i+3].strip() or 0) for i in range(39, len(line), 3) if i != 60)):
            raise ValueError("Unsupported atom attributes or 3D coordinates.")
    for line in lines[4 + atoms:4 + atoms + bonds]:
        order, fields = int(line[6:9]), [int(v) for v in line[9:].split()]
        if order not in (1, 2, 3) or (fields and (fields[0] not in (0, 1, 6)
                or (fields[0] and order != 1) or any(fields[1:]))):
            raise ValueError("Unsupported bond attributes.")
    records = [line.strip() for line in lines[4 + atoms + bonds:] if line.strip()]
    if not records or records[-1] != "M  END":
        raise ValueError("Unsupported structure record.")
    seen = {"CHG": set(), "ISO": set()}
    for record in records[:-1]:
        tokens = record.split()
        if len(tokens) < 3 or tokens[0] != "M" or tokens[1] not in seen:
            raise ValueError("Unsupported structure record.")
        kind, count = tokens[1], int(tokens[2])
        if not 1 <= count <= 8 or len(tokens) != 3 + 2 * count:
            raise ValueError("Invalid charge or isotope record.")
        for i in range(3, len(tokens), 2):
            idx, value = int(tokens[i]), int(tokens[i+1])
            if (not 1 <= idx <= atoms or idx in seen[kind]
                    or not ((1 <= value <= 999) if kind == "ISO" else (-4 <= value <= 4))):
                raise ValueError("Invalid charge or isotope record.")
            seen[kind].add(idx)
    mol = Chem.MolFromMolBlock(block, removeHs=False, strictParsing=True)
    if mol is None or mol.GetNumAtoms() != atoms:
        raise ValueError("RDKit could not validate the structure.")
    if any(atom.HasQuery() or atom.GetNumRadicalElectrons() or not atom.GetAtomicNum()
           or atom.GetIsotope() > 999 or abs(atom.GetFormalCharge()) > 4
           for atom in mol.GetAtoms()):
        raise ValueError("Unsupported atom identity, charge, isotope, query or radical.")
    if any(atom.GetAtomicNum() == 1 for atom in mol.GetAtoms()):
        raise ValueError("This rule cannot trace explicit hydrogen atoms. Supply structures with implicit hydrogens.")
    return mol


def label_reactants(mols):
    labels = [a.GetAtomMapNum() for m in mols for a in m.GetAtoms() if a.GetAtomMapNum()]
    if len(set(labels)) != len(labels):
        raise ValueError("Reactant atom map labels must be unique across all participants.")
    if sum(m.GetNumAtoms() for m in mols) > 999:
        raise ValueError("Atom mapping exceeds the V2000 limit of 999 labels.")
    available = iter(sorted(set(range(1, 1000)) - set(labels)))
    for mol in mols:
        for atom in mol.GetAtoms():
            if not atom.GetAtomMapNum():
                atom.SetAtomMapNum(next(available))
    return [[a.GetAtomMapNum() for a in m.GetAtoms()] for m in mols]


def candidate_from_tuple(mols, order, labels, fragments):
    seen, products = set(), []
    for product in fragments:
        Chem.SanitizeMol(product)
        for atom in product.GetAtoms():
            if not all(atom.HasProp(k) for k in ("react_idx", "react_atom_idx")):
                raise ValueError("Product atom lacks a traceable source.")
            slot, idx = (atom.GetIntProp(k) for k in ("react_idx", "react_atom_idx"))
            if not (0 <= slot < len(order) and 0 <= idx < mols[order[slot]].GetNumAtoms()):
                raise ValueError("Invalid product atom source.")
            source = mols[order[slot]].GetAtomWithIdx(idx)
            label = source.GetAtomMapNum()
            if label in seen or (atom.GetAtomicNum(), atom.GetIsotope()) != (
                    source.GetAtomicNum(), source.GetIsotope()):
                raise ValueError("Duplicate or inconsistent product atom origin.")
            seen.add(label)
            atom.SetAtomMapNum(label)
        rdDepictor.Compute2DCoords(product)
        block = Chem.MolToMolBlock(product)
        exported = readable_block(block)
        if Chem.MolToSmiles(exported) != Chem.MolToSmiles(product):
            raise ValueError("The editor format cannot preserve the product identity or stereochemistry.")
        for atom in exported.GetAtoms():
            atom.SetAtomMapNum(0)
        products.append(dict(molblock=block, smiles=Chem.MolToSmiles(exported), coefficient=1))
    if seen != {label for group in labels for label in group}:
        raise ValueError("The proposed product set loses reactant atoms.")
    balance = analyze_reaction(dict(
        reactants=[dict(molblock=Chem.MolToMolBlock(m), coefficient=1) for m in mols],
        products=[dict(molblock=p["molblock"], coefficient=1) for p in products]))
    if not balance["balanced"] or balance["mapping"]["status"] != "valid":
        raise ValueError("The product set failed conservation or atom mapping.")
    unmapped_h = any(a.GetTotalNumHs() for mol in mols for a in mol.GetAtoms())
    return dict(products=products, reactant_maps=labels, balance=balance,
                mapping_scope="partial" if unmapped_h else "complete")


def reaction_rules(data):
    if not isinstance(data, dict):
        raise ValueError("Invalid reaction rule request.")
    if data == {"operation": "catalog"}:
        return dict(operation="catalog", rules=CATALOG)
    if set(data) != {"operation", "rule_id", "version", "reactants"} or data["operation"] != "generate":
        raise ValueError("Choose a catalog rule and version to generate candidates.")
    if not isinstance(data["rule_id"], str) or type(data["version"]) is not int:
        raise ValueError("Invalid rule identifier or version.")
    rule = TRANSFORMS.get((data["rule_id"], data["version"]))
    if rule is None:
        return result("rejected", "Unknown reaction rule or version.")
    entries = data["reactants"]
    if not isinstance(entries, list) or len(entries) > 12:
        raise ValueError("Supply up to 12 reactants.")
    for entry in entries:
        if not isinstance(entry, dict) or set(entry) not in ({"coefficient", "formula"}, {"coefficient", "molblock"}):
            raise ValueError("Each reactant needs a coefficient and a formula or structure.")
    if not entries or any("formula" in e for e in entries):
        return result("missing_structure", "A formula cannot identify bonding. Supply a structure for each reactant.")
    if any(type(e["coefficient"]) is not int or e["coefficient"] != 1 for e in entries):
        return result("rejected", "Each structural participant must have coefficient 1 for this rule.")
    if len(entries) != rule.GetNumReactantTemplates():
        return result("no_match", "The number of reactants does not match this rule.")
    try:
        mols = [readable_block(e["molblock"]) for e in entries]
        if any(a.GetChiralTag() != Chem.ChiralType.CHI_UNSPECIFIED for m in mols for a in m.GetAtoms()):
            return result("rejected", "This rule has no validated transformation for stereocenters.")
        labels = label_reactants(mols)
        candidates, keys = [], set()
        for order in permutations(range(len(mols))):
            ordered = tuple(mols[i] for i in order)
            if not all(m.GetNumAtoms() == t.GetNumAtoms() and m.GetNumBonds() == t.GetNumBonds()
                       and m.HasSubstructMatch(t)
                       and sorted(a.GetFormalCharge() for a in m.GetAtoms()) ==
                           sorted(a.GetFormalCharge() for a in t.GetAtoms())
                       for m, t in zip(ordered, rule.GetReactants())):
                continue
            outcomes = rule.RunReactants(ordered, MAX_OUTCOMES + 1)
            for fragments in outcomes[:MAX_OUTCOMES]:
                candidate = candidate_from_tuple(mols, order, labels, fragments)
                identity = tuple(sorted(p["smiles"] for p in candidate["products"]))
                if identity not in keys:
                    keys.add(identity)
                    candidates.append(candidate)
            if len(outcomes) > MAX_OUTCOMES:
                return result("ok", "Candidate enumeration reached its bound.", candidates, True)
            break  # Only one ordering can match these distinct molecular roles.
        if not candidates:
            return result("no_match", "The supplied reactant graphs do not match the selected rule.")
        return result("ok", "Rule-generated candidate. Inspect the full product set and mapped bond changes.", candidates)
    except (ValueError, RuntimeError, OverflowError) as exc:
        return result("rejected", str(exc))
