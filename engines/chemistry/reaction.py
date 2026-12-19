"""Element/charge conservation and explicitly mapped bond comparisons."""
from collections import Counter
from fractions import Fraction
from itertools import combinations
from math import gcd, lcm
import re

from rdkit import Chem

SYMBOLS = {Chem.GetPeriodicTable().GetElementSymbol(i): i for i in range(1, 119)}
MAX_INT = 2**31 - 1
TOKEN = re.compile(r"[A-Z][a-z]?|[()]|[1-9][0-9]*")
CHARGE = re.compile(r"(?:\^([1-9][0-9]*)?)?([+-])$")


def formula_counts(text):
    if not isinstance(text, str) or not 1 <= len(text) <= 256:
        raise ValueError("Use a formula of 1 to 256 characters.")
    text = text.strip()
    match = CHARGE.search(text)
    charge = 0
    if match:
        charge = int(match[1] or 1) * (1 if match[2] == "+" else -1)
        text = text[:match.start()]
    stack = [Counter()]
    tokens = TOKEN.findall(text)
    if not tokens or "".join(tokens) != text:
        raise ValueError("Use element symbols, subscripts and parentheses; write ion charges as +, -, ^2+ or ^3-.")
    i = 0
    while i < len(tokens):
        token = tokens[i]
        i += 1
        if token == "(":
            stack.append(Counter())
            continue
        if token == ")" and len(stack) > 1 and stack[-1]:
            group = stack.pop()
        elif token in SYMBOLS:
            group = {token: 1}
        else:
            raise ValueError(f"Invalid element, group or subscript: {token}")
        factor = 1
        if i < len(tokens) and tokens[i].isdigit():
            factor = int(tokens[i])
            i += 1
        for element, count in group.items():
            stack[-1][element] += count * factor
            if stack[-1][element] > MAX_INT:
                raise ValueError("Formula count exceeds the supported integer range.")
    if len(stack) != 1 or not stack[0] or abs(charge) > MAX_INT:
        raise ValueError("Invalid formula parentheses or ionic charge.")
    return stack[0], charge


def read_participant(part):
    if not isinstance(part, dict) or set(part) not in ({"coefficient", "formula"}, {"coefficient", "molblock"}):
        raise ValueError("Each participant needs a coefficient and one formula or Molblock.")
    coefficient = part["coefficient"]
    if type(coefficient) is not int or not 1 <= coefficient <= MAX_INT:
        raise ValueError("Coefficient must be a positive 32-bit integer.")
    if "formula" in part:
        counts, charge = formula_counts(part["formula"])
        return counts, charge, coefficient, [], {}
    block = part["molblock"]
    if not isinstance(block, str) or not 1 <= len(block) <= 200000:
        raise ValueError("Invalid structure size.")
    mol = Chem.MolFromMolBlock(block, sanitize=True, removeHs=False, strictParsing=True)
    if mol is None or not 1 <= mol.GetNumAtoms() <= 999:
        raise ValueError("RDKit could not validate the participant structure.")
    counts, labels, bonds = Counter(), [], {}
    for atom in mol.GetAtoms():
        symbol = atom.GetSymbol()
        if symbol not in SYMBOLS or atom.HasQuery():
            raise ValueError("Structural participants require identified elements.")
        counts[symbol] += 1
        counts["H"] += atom.GetTotalNumHs()  # Separately counted graph H atoms are excluded by default.
        if atom.GetAtomMapNum():
            labels.append((atom.GetAtomMapNum(), (symbol, atom.GetIsotope(), coefficient)))
    for bond in mol.GetBonds():
        pair = sorted((bond.GetBeginAtom().GetAtomMapNum(), bond.GetEndAtom().GetAtomMapNum()))
        if pair[0]:
            bonds[tuple(pair)] = bond.GetBondTypeAsDouble()
    return +counts, Chem.GetFormalCharge(mol), coefficient, labels, bonds


def mapping(left, right):
    report = dict(status="none", message="No explicit mapping.", formed=[], broken=[], changed=[])
    sides = []
    for parts in (left, right):
        atoms, bonds = {}, {}
        for _, _, _, labels, edges in parts:
            for label, identity in labels:
                if identity[2] != 1:
                    report.update(status="invalid", message=f"Atom map {label} labels multiple copies. List each mapped copy with distinct labels.")
                    return report
                if label in atoms:
                    report.update(status="invalid", message=f"Duplicate atom map {label} on one side.")
                    return report
                atoms[label] = identity
            bonds.update(edges)
        sides.append((atoms, bonds))
    (a, ab), (b, bb) = sides
    if not a and not b:
        return report
    if a != b:
        report.update(status="invalid", message="Mapped labels, elements, isotopes and copy counts must correspond on both sides.")
        return report
    report.update(status="valid", message="Bond comparison covers explicitly mapped atom pairs only.")
    for x, y in sorted(ab.keys() | bb.keys()):
        before, after = ab.get((x, y)), bb.get((x, y))
        if before != after:
            category = "formed" if before is None else "broken" if after is None else "changed"
            report[category].append(dict(a=x, b=y, before=before, after=after))
    return report


def reduce_rows(matrix, width):
    rows = [[Fraction(x) for x in row] for row in matrix]
    pivots = []
    for col in range(width):
        at = len(pivots)
        idx = next((i for i in range(at, len(rows)) if rows[i][col]), None)
        if idx is None:
            continue
        rows[at], rows[idx] = rows[idx], rows[at]
        pivot = rows[at] = [v / rows[at][col] for v in rows[at]]
        for i, row in enumerate(rows):
            if i != at and row[col]:
                rows[i] = [v - row[col] * p for v, p in zip(row, pivot)]
        pivots.append(col)
    return rows[:len(pivots)], pivots


def positive_feasible(rows, width):
    # A strictly positive homogeneous solution can be scaled to x >= 1.
    # Then y=x-1 >= 0, A*y=-A*1. Any feasible nonnegative system of full
    # row rank has a basic feasible solution (at most rank nonzero entries).
    rhs = [-sum(row) for row in rows]
    rank = len(rows)
    for cols in combinations(range(width), rank):
        sub = [[row[j] for j in cols] + [v] for row, v in zip(rows, rhs)]
        reduced, pivots = reduce_rows(sub, rank)
        if len(pivots) == rank and all(row[-1] >= 0 for row in reduced):
            return True
    return False


def solve_matrix(matrix, width):
    rows, pivots = reduce_rows(matrix, width)
    free = sorted(set(range(width)) - set(pivots))
    if len(free) == 1:
        vector = [Fraction(1)] * width
        for row, col in zip(rows, pivots):
            vector[col] = -row[free[0]]
        if min(vector) > 0:
            scale = lcm(*(v.denominator for v in vector))
            values = [int(v * scale) for v in vector]
            divisor = gcd(*values)
            return "unique", [v // divisor for v in values]
    elif free and positive_feasible(rows, width):
        return "ambiguous", []
    return "impossible", []


def analyze_reaction(data):
    if not isinstance(data, dict) or set(data) - {"reactants", "products", "solve"} or type(data.get("solve", False)) is not bool:
        raise ValueError("Invalid reaction options.")
    left, right = data.get("reactants"), data.get("products")
    if not all(isinstance(side, list) and side for side in (left, right)) or len(left)+len(right) > 12:
        raise ValueError("Supply participants on both sides, at most 12 in total.")
    sides = []
    for name, entries in (("Reactant", left), ("Product", right)):
        side = []
        for index, entry in enumerate(entries, 1):
            try:
                side.append(read_participant(entry))
            except (ValueError, RuntimeError, OverflowError) as exc:
                raise ValueError(f"{name} {index}: {exc}") from exc
        sides.append(side)
    left, right = sides
    parts = left + right
    elements = sorted({e for counts, *_ in parts for e in counts}, key=SYMBOLS.get)
    rows, matrix = [], []
    for key in [*elements, "charge"]:
        values = [charge if key == "charge" else counts[key] for counts, charge, *_ in parts]
        matrix.append([v if i < len(left) else -v for i, v in enumerate(values)])
        weighted = [v * part[2] for v, part in zip(values, parts)]
        a, b = sum(weighted[:len(left)]), sum(weighted[len(left):])
        rows.append(dict(element=key, reactants=str(a), products=str(b), difference=str(b-a)))
    status, coefficients = solve_matrix(matrix, len(parts)) if data.get("solve") else ("unchecked", [])
    messages = {"unique": "Smallest positive integer coefficients.", "ambiguous": "Multiple positive solutions; supply coefficients to verify.",
                "impossible": "No strictly positive solution for every listed participant.", "unchecked": ""}
    message = messages[status]
    if coefficients and max(coefficients) > MAX_INT:
        message = "Unique minimal coefficients exceed the editor limit: " + ", ".join(map(str, coefficients))
        coefficients = []
    return dict(rows=rows, balanced=all(row["difference"] == "0" for row in rows),
                solution_status=status, solution_message=message, coefficients=coefficients,
                mapping=mapping(left, right))
