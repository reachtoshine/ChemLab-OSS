"""Statistics for retained conformers of a single molecule, grouped by force field."""

import csv
import io
import math
import statistics
from collections import defaultdict

# Molar gas constant in kcal/(mol K).
R_KCAL = 0.00198720425864


def _summary(values):
    low, high = min(values), max(values)
    return {"min": low, "max": high, "mean": statistics.fmean(values),
            "median": statistics.median(values), "stddev": statistics.pstdev(values),
            "range": high - low}


def _histogram(relative):
    high = max(relative)
    if high == 0:
        return [{"lower": 0., "upper": 0., "count": len(relative)}]
    bins = math.ceil(math.sqrt(len(relative)))
    edges = [high * (i / bins) for i in range(bins + 1)]
    rows = [{"lower": a, "upper": b, "count": 0} for a, b in zip(edges, edges[1:])]
    for value in relative:
        # Bins are left-closed; the final upper edge belongs to the last bin.
        index = next((i for i, row in enumerate(rows) if value < row["upper"]), bins - 1)
        rows[index]["count"] += 1
    return rows


def _weights(ids, relative, temperature):
    factors = [math.exp(-(delta / temperature) / R_KCAL) for delta in relative]
    total = math.fsum(factors)
    return [{"member_id": member_id, "weight": factor / total}
            for member_id, factor in zip(ids, factors)]


def _energy_group(field, rows, temperature):
    ids = [member["id"] for member in rows]
    energies = [member["energy"] for member in rows]
    minimum = min(energies)
    relative = [e - minimum for e in energies]
    group = {"force_field": field, "count": len(ids), "energy_units": "kcal/mol",
             "absolute": _summary(energies), "relative": _summary(relative),
             "members": [{"member_id": i, "energy": e, "relative_energy": d}
                         for i, e, d in zip(ids, energies, relative)],
             "histogram": _histogram(relative), "temperature_k": temperature,
             "weights": [], "sensitivity": []}
    if temperature is not None:
        group["weights"] = _weights(ids, relative, temperature)
        for temp in (temperature * 0.9, temperature * 1.1):
            if 0 < temp < math.inf:
                group["sensitivity"].append({"temperature_k": temp,
                                             "weights": _weights(ids, relative, temp)})
    return group


def _clusters(members, matrix, threshold):
    # Matrix indices follow input order, independent of the member IDs.
    clusters, leaders, unclustered = [], [], []
    for index in sorted(range(len(members)), key=lambda i: members[i]["id"]):
        member_id = members[index]["id"]
        if matrix[index][index] is None:
            unclustered.append(member_id)
            continue
        distances = [matrix[leader][index] for leader in leaders]
        match = next((i for i, d in enumerate(distances) if d is not None and d <= threshold), None)
        if match is not None:
            clusters[match]["member_ids"].append(member_id)
            clusters[match]["count"] += 1
        elif None in distances:
            unclustered.append(member_id)
        else:
            leaders.append(index)
            clusters.append({"id": len(leaders), "representative_id": member_id,
                             "member_ids": [member_id], "count": 1})
    return clusters, leaders, unclustered


def _field(member):
    energy = member["energy"]
    method = member["geometry"]["force_field"]
    if method and method != "none" and energy is not None and math.isfinite(energy):
        return method
    return None


def analyze_sampling(members, comparison, settings):
    """Summarize one retained ensemble without changing its coordinates or ranks."""
    temperature = settings.get("temperature")
    if temperature is not None and (isinstance(temperature, bool) or
                                    not math.isfinite(temperature) or temperature <= 0):
        raise ValueError("Temperature must be finite and positive (kelvin).")
    matrix = comparison["rmsd"]
    clusters, leaders, unclustered = _clusters(members, matrix, settings["cluster_rms"])
    by_id = {member["id"]: member for member in members}
    for cluster in clusters:
        energies = defaultdict(list)
        for member_id in cluster["member_ids"]:
            member = by_id[member_id]
            field = _field(member)
            if field is not None:
                energies[field].append(member["energy"])
        cluster["energy_groups"] = [
            {"force_field": field, "count": len(values), "absolute": _summary(values)}
            for field, values in sorted(energies.items())
        ]
        cluster["missing_energy_count"] = cluster["count"] - sum(map(len, energies.values()))
    pairs = []
    for pos, i in enumerate(leaders):
        for j in leaders[pos + 1:]:
            first, second = members[i], members[j]
            field = _field(first)
            comparable = field is not None and field == _field(second)
            pairs.append({"first_id": first["id"], "second_id": second["id"], "rmsd": matrix[i][j],
                          "force_field": field if comparable else None,
                          "energy_delta": second["energy"] - first["energy"] if comparable else None})
    groups, unscored = defaultdict(list), []
    for member in members:
        field = _field(member)
        if field is None:
            unscored.append(member["id"])
        else:
            groups[field].append(member)

    notes = [
        "Each statistic counts retained members once. Energies are final force-field potential energies in kcal/mol. "
        "Each force field has its own sampled minimum. Finite final energies include iteration-limited optimizations. "
        "Standard deviations use the population denominator (ddof=0).",
        "Clusters use aligned heavy-atom RMSD in angstrom. In ascending member ID order each member joins the first "
        "representative within the inclusive cutoff, or starts a cluster when all representatives are farther away. "
        "The first member represents each cluster. Representative energy differences are second minus first.",
        "Cluster sizes count retained structures and do not estimate equilibrium populations. "
        "Finite sampling and RMSD thresholds affect counts. A plateau cannot establish complete coverage.",
    ]
    if unclustered:
        notes.append("Missing heavy-atom RMSD prevents definitive assignments for some members. "
                     "Unassigned members are excluded from cluster discovery counts.")
    if temperature is not None:
        notes.append("Illustrative Boltzmann weights normalize exp(-relative energy / RT) within each force field. "
                     "Sensitivity uses 90% and 110% of the selected temperature. "
                     "R = 0.00198720425864 kcal/(mol K). Each retained structure has unit degeneracy. "
                     "Sampling and pruning bias which structures contribute. Potential energies omit entropy and solvent effects. "
                     "These weights cannot establish experimental equilibrium populations.")
    return {"clusters": clusters, "unclustered_member_ids": unclustered, "unscored_member_ids": unscored,
            "representative_comparisons": pairs,
            "energy_groups": [_energy_group(f, rows, temperature) for f, rows in sorted(groups.items())],
            "analysis_notes": notes}


def sampling_csv(sampling, members, comparison):
    """Export report fields as spreadsheet-friendly scalar values with indexed paths."""
    output = io.StringIO(newline="")
    writer = csv.writer(output, lineterminator="\r\n")
    writer.writerow(("section", "field", "value"))

    def write(section, path, value):
        if isinstance(value, dict):
            for key, item in value.items():
                write(section, f"{path}.{key}" if path else key, item)
        elif isinstance(value, list):
            for i, item in enumerate(value):
                write(section, f"{path}[{i}]", item)
        else:
            writer.writerow((section, path, value))

    for section, contents in sampling.items():
        if section != "csv":
            write(section, "", contents)
    for index, member in enumerate(members):
        geometry = member["geometry"]
        write("retained_members", f"[{index}]", {
            "id": member["id"], "rank": member.get("rank"), "energy_kcal_mol": member["energy"],
            "force_field": geometry["force_field"], "optimization": geometry.get("optimization"),
            "seed": geometry.get("seed"), "converged": geometry.get("converged"),
        })
    write("alignment", "definition", comparison.get("definition"))
    write("alignment", "warnings", comparison.get("warnings", []))
    for i, row in enumerate(comparison["rmsd"]):
        for j in range(i + 1, len(row)):
            write("rmsd_angstrom", f'{members[i]["id"]},{members[j]["id"]}', row[j])
    return output.getvalue()
