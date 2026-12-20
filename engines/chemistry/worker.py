"""Persistent JSON Lines worker for ChemLab molecular-property analysis."""

import io
import json
import math
import platform
import sys
from pathlib import Path
from time import monotonic
from typing import Any

from rdkit import Chem, rdBase
from rdkit.Chem import AllChem, Descriptors, rdMolDescriptors

if __name__ == "__main__" and not __package__:  # Script on disk or PyInstaller entry point.
    from ensemble_analysis import HeavyAtomPruner, comparisons, descriptors
    from reaction import analyze_reaction
    from reaction_rules import reaction_rules
    from sampling_analysis import analyze_sampling, sampling_csv
    from depiction import cleanup_2d
    from exploration import explore
    from mechanisms import mechanism
    from simulator import simulate
else:
    from engines.chemistry.ensemble_analysis import HeavyAtomPruner, comparisons, descriptors
    from engines.chemistry.reaction import analyze_reaction
    from engines.chemistry.reaction_rules import reaction_rules
    from engines.chemistry.sampling_analysis import analyze_sampling, sampling_csv
    from engines.chemistry.depiction import cleanup_2d
    from engines.chemistry.exploration import explore
    from engines.chemistry.mechanisms import mechanism
    from engines.chemistry.simulator import simulate


def configure_engine_imports():
    # Source scripts run with engines/chemistry as their import directory.
    if not __package__ and not getattr(sys, "frozen", False):
        root = str(Path(__file__).resolve().parents[2])
        if root not in sys.path:
            sys.path.insert(0, root)


def physics(data):
    configure_engine_imports()
    name = data.get("operation")
    if isinstance(name, str):
        if name.startswith("nuclide"):
            from engines.nuclear.nuclides import explore as calculate
        elif name.startswith("decay"):
            from engines.nuclear.decays import explore as calculate
        elif name.startswith("particle"):
            from engines.particles.atlas import explore as calculate
        else:
            raise ValueError("지원하지 않는 물리 계산입니다.")
        return calculate(data)
    raise ValueError("물리 계산의 종류를 지정하세요.")


def configure_protocol_streams() -> None:
    """Keep the JSON Lines boundary UTF-8 regardless of the host console."""
    sys.stdin.reconfigure(encoding="utf-8", errors="strict", newline="\n")
    sys.stdout.reconfigure(encoding="utf-8", errors="strict", newline="\n")


def error_response(request_id: Any, code: str, message: str) -> dict[str, Any]:
    return {"id": request_id, "ok": False, "error": {"code": code, "message": message}}


def parse_molecule(request: dict[str, Any], request_id: str) -> tuple[Any, dict[str, str]] | dict[str, Any]:
    """Return (molecule, input_echo) or an error response."""
    has_smiles = "smiles" in request
    has_molblock = "molblock" in request
    if has_smiles and has_molblock:
        return error_response(request_id, "invalid_request", "Provide either 'smiles' or 'molblock', not both.")
    if not has_smiles and not has_molblock:
        return error_response(request_id, "missing_field", "Field 'smiles' or 'molblock' is required.")

    if has_molblock:
        input_molblock = request["molblock"]
        if not isinstance(input_molblock, str) or not input_molblock.strip():
            return error_response(request_id, "invalid_input", "Field 'molblock' must be a non-empty string.")
        keep_hydrogens = (request.get("include_aromaticity") is True
                          or request.get("include_conformer") is True or "ensemble" in request or "sampling" in request)
        molecule = Chem.MolFromMolBlock(input_molblock, removeHs=not keep_hydrogens)
        if molecule is None:
            return error_response(request_id, "invalid_molblock", "RDKit could not parse the Molfile structure.")
        return molecule, {"input_molblock": input_molblock}

    input_smiles = request["smiles"]
    if not isinstance(input_smiles, str) or not input_smiles.strip():
        return error_response(request_id, "invalid_input", "Field 'smiles' must be a non-empty string.")
    parser = Chem.SmilesParserParams()
    parser.removeHs = (request.get("include_molblock") is not True
                       and request.get("include_conformer") is not True and "ensemble" not in request and "sampling" not in request)
    molecule = Chem.MolFromSmiles(input_smiles, parser)
    if molecule is None:
        return error_response(request_id, "invalid_smiles", "RDKit could not parse the SMILES string.")
    return molecule, {"input_smiles": input_smiles}


def centered_atoms(molecule: Any, source_count: int) -> list[dict[str, Any]]:
    """Use one coordinate precision for the viewport, energies and both exports."""
    conformer = molecule.GetConformer()
    coordinates = conformer.GetPositions()
    if not all(math.isfinite(float(value)) for point in coordinates for value in point):
        raise ValueError("Nonfinite conformer coordinates")
    coordinates -= coordinates.mean(axis=0)
    coordinates = coordinates.round(6)
    for index, point in enumerate(coordinates):
        if any(sum((point - other) ** 2) < 1e-12 for other in coordinates[:index]):
            raise ValueError("Coincident conformer atoms")
        conformer.SetAtomPosition(index, point)
    periodic = Chem.GetPeriodicTable()
    return [
        {"id": atom.GetIdx(), "source_index": atom.GetIdx() if atom.GetIdx() < source_count else None,
         "element": atom.GetSymbol(), "atomic_number": atom.GetAtomicNum(),
         "formal_charge": atom.GetFormalCharge(),
         "covalent_radius": periodic.GetRcovalent(atom.GetAtomicNum()),
         "vdw_radius": periodic.GetRvdw(atom.GetAtomicNum()),
         "x": float(point[0]), "y": float(point[1]), "z": float(point[2])}
        for atom, point in zip(molecule.GetAtoms(), coordinates)
    ]


def geometry_exports(molecule: Any, data: dict[str, Any], geometry: str,
                     ensemble_metadata: dict | None = None) -> tuple[str, str]:
    exported = Chem.Mol(molecule)
    exported.SetProp("_Name", f"ChemLab {geometry}; angstrom; {data['method']}; {data['force_field']}")
    metadata = {
        "geometry": geometry, "coordinate_units": data["units"], "method": data["method"],
        "seed": str(data["seed"]), "rdkit_version": data["rdkit_version"],
        "embedding_start": data["embedding_start"],
        "force_field": data["force_field"], "optimization": data["optimization"],
        "energy_units": data["energy_units"],
        "source_indices": json.dumps([atom["source_index"] for atom in data["atoms"]]),
        "warnings": "\n".join(data["warnings"]),
    }
    energy = data[geometry + "_energy"]
    if energy is not None:
        metadata["energy"] = str(energy)
    if ensemble_metadata:
        metadata.update({key: "unavailable" if value is None else str(value)
                         for key, value in ensemble_metadata.items()})
    for key, value in metadata.items():
        exported.SetProp(key, value)
    output = io.StringIO()
    writer = Chem.SDWriter(output)
    writer.SetForceV3000(True)  # V2000 truncates coordinates to four decimals.
    writer.SetProps(list(metadata))
    writer.write(exported)
    writer.flush()
    sdf = output.getvalue()
    writer.close()
    return sdf, Chem.MolToXYZBlock(exported, precision=6)


def spatial_graph(molecule: Any, request_id: str) -> Any:
    spatial = Chem.AddHs(molecule)
    if spatial.GetNumAtoms() > 200 or len(Chem.GetMolFrags(spatial)) != 1:
        return error_response(request_id, "unsupported_conformer", "3D preview supports one connected fragment and at most 200 atoms including hydrogens.")
    if any(atom.GetAtomicNum() == 0 for atom in spatial.GetAtoms()):
        return error_response(request_id, "unsupported_conformer", "3D preview requires identified chemical elements, not wildcard atoms.")
    return spatial


def embedding_parameters():
    parameters = AllChem.ETKDGv3()
    parameters.maxIterations = 200
    return parameters


def embed_geometry(spatial: Any, seed: int, deadline: float) -> str:
    parameters = embedding_parameters()
    parameters.randomSeed = seed
    timeout = min(10, math.ceil(deadline - monotonic()))
    if timeout <= 0:
        raise TimeoutError("Embedding budget exhausted")
    parameters.timeout = timeout
    deadline = min(deadline, monotonic() + parameters.timeout)
    embedding_start = "distance_matrix"
    embedded = AllChem.EmbedMolecule(spatial, parameters)
    remaining = int(deadline - monotonic())
    if embedded < 0 and remaining >= 1:
        # Flexible structures can fail at the initial distance-matrix step.
        parameters.timeout = remaining
        parameters.useRandomCoords = True
        embedding_start = "random_coordinates"
        embedded = AllChem.EmbedMolecule(spatial, parameters)
    if embedded < 0:
        raise ValueError("Embedding failed or timed out")
    return embedding_start


def generate_conformer(molecule: Any, request_id: str) -> dict[str, Any]:
    spatial = spatial_graph(molecule, request_id)
    if isinstance(spatial, dict):
        return spatial
    try:
        embedding_start = embed_geometry(spatial, 42, monotonic() + 10)
        initial_atoms = centered_atoms(spatial, molecule.GetNumAtoms())
    except Exception as error:
        print(f"Conformer embedding error for request {request_id!r}: {error}", file=sys.stderr)
        return error_response(request_id, "conformer_failed", "ETKDG could not generate a valid conformer within its limits; strained or unsupported structures may fail.")
    _, data = finish_geometry(spatial, initial_atoms, embedding_start, 42, True, request_id)
    return data


def finish_geometry(spatial: Any, initial_atoms: list, embedding_start: str, seed: int,
                    optimize: bool, request_id: str) -> tuple[Any, dict]:
    initial = Chem.Mol(spatial)
    data = {
        "units": "angstrom", "method": "ETKDGv3", "seed": seed, "embedding_start": embedding_start,
        "rdkit_version": rdBase.rdkitVersion,
        "radii_source": "RDKit PeriodicTable.GetRcovalent/GetRvdw (angstrom)",
        "force_field": "none", "optimization": "unsupported", "converged": False,
        "energy_units": "kcal/mol", "initial_energy": None, "final_energy": None, "energy_delta": None,
        "initial_atoms": initial_atoms, "atoms": initial_atoms,
        "bonds": [{"from": bond.GetBeginAtomIdx(), "to": bond.GetEndAtomIdx(), "order": bond.GetBondTypeAsDouble()}
                  for bond in spatial.GetBonds()],
        "warnings": ["Geometry and force-field energies are model estimates, not experimental geometry or evidence of thermodynamic stability.",
                     "A single conformer and local optimization do not establish the global minimum."],
    }
    if optimize:
        spatial = optimize_geometry(spatial, initial, data, request_id)
    else:
        data["optimization"] = "not_requested"
        data["warnings"].append("Optimization was disabled. Force-field energies were not evaluated.")
    data["initial_sdf"], data["initial_xyz"] = geometry_exports(initial, data, "initial")
    data["sdf"], data["xyz"] = geometry_exports(spatial, data, "final")
    return spatial, data


def optimize_geometry(spatial: Any, initial: Any, data: dict, request_id: str) -> Any:
    try:
        field = None
        if AllChem.MMFFHasAllMoleculeParams(spatial):
            data["force_field"] = "MMFF94"
            properties = AllChem.MMFFGetMoleculeProperties(spatial, mmffVariant="MMFF94")
            field = AllChem.MMFFGetMoleculeForceField(spatial, properties)
        elif AllChem.UFFHasAllMoleculeParams(spatial):
            data["force_field"] = "UFF"
            field = AllChem.UFFGetMoleculeForceField(spatial)
        if field is None:
            data["force_field"] = "none"
            data["warnings"].append("No supported force-field parameters; showing the embedded geometry without energies.")
        else:
            field.Initialize()
            initial_energy = field.CalcEnergy()
            if not math.isfinite(initial_energy):
                raise ValueError("Nonfinite initial energy")
            data["initial_energy"] = initial_energy
            status = field.Minimize(maxIts=200)
            if status not in (0, 1):
                raise ValueError("Force-field optimization failed")
            source_count = sum(atom["source_index"] is not None for atom in data["initial_atoms"])
            final_atoms = centered_atoms(spatial, source_count)
            # Explicit coordinates avoid the optimizer's cached pre-rounding distances.
            final_energy = field.CalcEnergy(spatial.GetConformer().GetPositions().flatten().tolist())
            if not math.isfinite(final_energy):
                raise ValueError("Nonfinite final energy")
            data.update(atoms=final_atoms, final_energy=final_energy,
                        energy_delta=final_energy - initial_energy,
                        optimization="converged" if status == 0 else "iteration_limit", converged=status == 0)
            if status == 1:
                data["warnings"].append("Optimization reached 200 iterations without convergence.")
    except Exception as error:
        print(f"Conformer optimization error for request {request_id!r}: {error}", file=sys.stderr)
        spatial = Chem.Mol(initial)
        data.update(optimization="failed", converged=False, atoms=data["initial_atoms"], final_energy=None, energy_delta=None)
        data["warnings"].append("Optimization failed; showing the embedded geometry. Final energy is unavailable.")
    return spatial


def ensemble_settings(value: Any, request_id: str) -> dict:
    if not isinstance(value, dict) or value.keys() - {"count", "prune_rms", "optimize"}:
        return error_response(request_id, "invalid_input", "Field 'ensemble' accepts count, prune_rms and optimize.")
    count = value.get("count", 20)
    prune = value.get("prune_rms", 0.35)
    optimize = value.get("optimize", True)
    if type(count) is not int or not 1 <= count <= 40:
        return error_response(request_id, "invalid_input", "Ensemble count must be an integer from 1 to 40.")
    if type(prune) not in (int, float) or not 0 <= prune <= 5:
        return error_response(request_id, "invalid_input", "Heavy-atom pruning RMSD must be from 0 to 5 angstrom.")
    if not isinstance(optimize, bool):
        return error_response(request_id, "invalid_input", "Ensemble optimize must be a boolean.")
    return {"count": count, "prune_rms": prune, "optimize": optimize}


def sampling_settings(value: Any, request_id: str) -> dict:
    defaults = {"seed_count": 4, "candidates_per_seed": 5, "base_seed": 42,
                "prune_rms": 0.35, "cluster_rms": 0.5, "temperature": None, "optimize": True}
    if not isinstance(value, dict) or value.keys() - defaults.keys():
        return error_response(request_id, "invalid_input", "Unknown or malformed sampling settings.")
    options = {**defaults, **value}
    sizes = (options["seed_count"], options["candidates_per_seed"])
    if any(type(n) is not int or not 1 <= n <= 40 for n in sizes) or math.prod(sizes) > 40:
        return error_response(request_id, "invalid_input", "Use positive integer batch sizes, at most 40 total attempts.")
    base = options["base_seed"]
    if type(base) is not int or not 0 <= base < 2**31:
        return error_response(request_id, "invalid_input", "Base seed must be a nonnegative signed 32-bit integer.")
    for key in ("prune_rms", "cluster_rms"):
        if type(options[key]) not in (int, float) or not 0 <= options[key] <= 5:
            return error_response(request_id, "invalid_input", f"{key} must be from 0 to 5 angstrom.")
    temp = options["temperature"]
    if temp is not None and (type(temp) not in (int, float) or not 0 < temp <= sys.float_info.max):
        return error_response(request_id, "invalid_input", "Temperature must be null or finite positive kelvin.")
    if type(options["optimize"]) is not bool:
        return error_response(request_id, "invalid_input", "Sampling optimize must be a boolean.")
    return options


def batch_seed(base, index):
    # Maximum batch size is 40. A fixed stride keeps earlier attempts reproducible
    # when changing a batch's size and keeps all seeds in RDKit's signed range.
    return (base + 40 * index) % 2**31


def sampling_report(ensemble, settings, candidates):
    members = ensemble["members"]
    analysis = analyze_sampling(members, ensemble["comparison"], settings)
    counts = {key: ensemble[key] for key in ("requested", "attempted", "pruned", "failed")}
    counts.update(retained=len(members), unattempted=counts["requested"] - counts["attempted"],
                  embedded=sum(c["embedded"] for c in candidates))
    for status in ("converged", "iteration_limit", "unsupported", "not_requested"):
        counts[status] = sum(c["optimization"] == status for c in candidates)
    counts["optimization_failed"] = sum(c["optimization"] == "failed" for c in candidates)
    counts["optimized"] = counts["converged"] + counts["iteration_limit"]
    per_seed = settings["candidates_per_seed"]
    seeds = [batch_seed(settings["base_seed"], i) for i in range(settings["seed_count"])]
    cluster_by_member = {m: group["id"] for group in analysis["clusters"] for m in group["member_ids"]}
    history, discovered, best = [], set(), {}
    retained = 0
    for index, seed in enumerate(seeds):
        start = index * per_seed
        batch = candidates[start:start + per_seed]
        if not batch:
            break
        row = {"seed_index": index, "seed": seed, "attempted": len(batch),
               "cumulative_attempted": start + len(batch)}
        for status in ("pruned", "failed", "retained"):
            row[status] = sum(c["status"] == status for c in batch)
        previous = len(discovered)
        for c in batch:
            if c["member_id"] in cluster_by_member:
                discovered.add(cluster_by_member[c["member_id"]])
            if c["energy"] is not None:
                field = c["force_field"]
                best[field] = min(best.get(field, c["energy"]), c["energy"])
        retained += row["retained"]
        row.update(cumulative_retained=retained, cumulative_clusters=len(discovered),
                   new_clusters=len(discovered) - previous, best_by_force_field=dict(best),
                   cumulative_best_energy=next(iter(best.values())) if len(best) == 1 else None)
        history.append(row)
    warnings = ensemble["warnings"] + ensemble["comparison"]["warnings"]
    counts["warning_count"] = len(warnings)
    counts["candidate_warning_count"] = sum(len(c["warnings"]) for c in candidates)
    analysis["analysis_notes"].append(
        "Each batch starts at (base seed + 40 × batch index) modulo 2³¹. Candidate offsets start at zero. "
        "Optimization and embedding counts include pruned attempts. History minima include every evaluated "
        "candidate through that batch, grouped by force field; energy distributions use retained members only. "
        "Cumulative clusters count assigned retained members' distinct clusters. Warning count covers run "
        "and pair-comparison messages; candidate warning count includes repeated per-attempt geometry caveats.")
    return {"settings": settings, "method": "ETKDGv3", "rdkit_version": rdBase.rdkitVersion,
            "seeds": seeds, "counts": counts, "history": history, "candidates": candidates,
            "warnings": warnings, **analysis}


def generate_ensemble(molecule: Any, settings: dict, request_id: str, progress=None) -> dict:
    deadline = monotonic() + 45
    template = spatial_graph(molecule, request_id)
    if isinstance(template, dict):
        return template
    has_heavy_atoms = any(a.GetAtomicNum() > 1 for a in template.GetAtoms())
    pruner = HeavyAtomPruner(template) if settings["prune_rms"] and has_heavy_atoms else None
    multi_seed = "seed_count" in settings
    requested = (settings["seed_count"] * settings["candidates_per_seed"] if multi_seed else settings["count"])
    candidates = []
    molecules, members = [], []
    warnings = ["Sampling and local optimization do not establish the global minimum or equilibrium populations."]
    attempted = pruned = failed = 0
    timed_out = False
    for index in range(requested):
        if monotonic() >= deadline:
            timed_out = True
            break
        attempted += 1
        spatial = Chem.Mol(template)
        seed = 42 + index
        if multi_seed:
            seed_index, candidate_index = divmod(index, settings["candidates_per_seed"])
            seed = (batch_seed(settings["base_seed"], seed_index) + candidate_index) % 2**31
            candidate = {"attempt_index": index, "seed_index": seed_index, "candidate_index": candidate_index, "seed": seed,
                         "status": "failed", "member_id": None, "embedded": False,
                         "embedding_start": None, "energy": None, "force_field": None,
                         "optimization": None, "error": None, "warnings": []}
            candidates.append(candidate)
        try:
            start = embed_geometry(spatial, seed, deadline)
            initial_atoms = centered_atoms(spatial, molecule.GetNumAtoms())
            if multi_seed:
                candidate.update(embedded=True, embedding_start=start)
            if monotonic() >= deadline:
                raise TimeoutError
            spatial, geometry = finish_geometry(spatial, initial_atoms, start, seed, settings["optimize"], request_id)
            if multi_seed:
                candidate.update(energy=geometry["final_energy"], force_field=geometry["force_field"],
                                 optimization=geometry["optimization"], warnings=geometry["warnings"])
            if pruner and pruner.is_duplicate(spatial, molecules, settings["prune_rms"], deadline=deadline):
                pruned += 1
                if multi_seed:
                    candidate["status"] = "pruned"
                continue
            if multi_seed:
                candidate.update(status="retained", member_id=len(members))
        except TimeoutError:
            if multi_seed:
                candidate["error"] = "Sampling deadline reached."
            timed_out = True
            failed += 1
            break
        except Exception as error:
            if multi_seed:
                candidate["error"] = str(error)
            failed += 1
            print(f"Ensemble candidate {index} failed for request {request_id!r}: {error}", file=sys.stderr)
            continue
        finally:
            if multi_seed and progress is not None:
                progress({"id": request_id, "event": "sampling_progress", "attempted": attempted, "total": requested})
        members.append({"id": len(members), "geometry": geometry, "energy": geometry["final_energy"],
                        "relative_energy": None, "rank": None})
        molecules.append(spatial)
    if timed_out:
        warnings.append(f"The 45-second budget interrupted sampling after {attempted} of {requested} candidate starts.")
    if failed:
        warnings.append(f"{failed} of {attempted} attempted candidates failed generation or coordinate validation.")
    if not members:
        response = error_response(request_id, "conformer_failed", "No valid ensemble members. " + " ".join(warnings[1:]))
        if multi_seed:
            response["error"]["candidates"] = candidates
        return response
    if pruned:
        warnings.append(f"Pruned {pruned} candidates below {settings['prune_rms']} angstrom heavy-atom RMSD.")
    if settings["prune_rms"] and not has_heavy_atoms:
        warnings.append("Heavy-atom pruning is unavailable for a structure containing only hydrogen.")

    scored = [m for m in members if m["energy"] is not None]
    methods = {m["geometry"]["force_field"] for m in scored}
    if len(methods) > 1:
        warnings.append("Force fields differ between members. A common ranking and relative energies are unavailable.")
    elif scored:
        scored.sort(key=lambda m: (m["energy"], m["id"]))
        minimum = scored[0]["energy"]
        for rank, member in enumerate(scored, start=1):
            member.update(rank=rank, relative_energy=member["energy"] - minimum)
    if len(scored) < len(members):
        warnings.append(f"{len(members) - len(scored)} members have no evaluated final energy and are unranked.")
    records = []
    for spatial, member in zip(molecules, members):
        metadata = {"conformer_id": member["id"], "rank": member["rank"], "energy": member["energy"],
                    "relative_energy": member["relative_energy"]}
        geometry = member["geometry"]
        record, _ = geometry_exports(spatial, geometry, "final", metadata)
        geometry["sdf"] = record
        records.append(record)
    ensemble = {"requested": requested, "attempted": attempted, "pruned": pruned, "failed": failed,
            "prune_rms": settings["prune_rms"], "optimize": settings["optimize"], "members": members,
            "warnings": warnings, "comparison": comparisons(molecules, deadline=deadline), "sdf": "".join(records)}
    if multi_seed:
        ensemble["sampling"] = sampling_report(ensemble, settings, candidates)
    return ensemble


def analyze_request(request: Any, progress=None) -> dict[str, Any]:
    if not isinstance(request, dict):
        return error_response(None, "invalid_request", "Request must be a JSON object.")

    request_id = request.get("id")
    if not isinstance(request_id, str) or not request_id:
        return error_response(request_id, "missing_field", "Field 'id' must be a non-empty string.")

    for key, calculate in (("physics", physics), ("depiction", cleanup_2d), ("exploration", explore), ("mechanism", mechanism)):
        if key in request:
            if set(request) != {"id", key} or not isinstance(request[key], dict):
                return error_response(request_id, "invalid_request", "계산 종류와 입력 항목을 확인하세요.")
            try:
                value = calculate(request[key], generate_conformer) if key == "exploration" else calculate(request[key])
                return {"id": request_id, "ok": True, key: value}
            except ValueError as exc:
                return error_response(request_id, "invalid_" + key, str(exc))
            except (OverflowError, RuntimeError):
                return error_response(request_id, "invalid_" + key, "입력 구조 또는 수치로 계산할 수 없습니다.")

    if "simulation" in request:
        if set(request) != {"id", "simulation"}:
            return error_response(request_id, "invalid_request", "시뮬레이션은 단독으로 요청하세요.")
        try:
            return {"id": request_id, "ok": True, "simulation": simulate(request["simulation"])}
        except ValueError as exc:
            return error_response(request_id, "invalid_simulation", str(exc))
        except (OverflowError, RuntimeError):
            return error_response(request_id, "invalid_simulation", "구조 또는 수치가 계산 가능한 범위를 벗어났습니다.")

    if "reaction_rules" in request:
        if set(request) != {"id", "reaction_rules"}:
            return error_response(request_id, "invalid_request", "Rule requests cannot include other analysis options.")
        try:
            return {"id": request_id, "ok": True, "reaction_rules": reaction_rules(request["reaction_rules"])}
        except (ValueError, RuntimeError, OverflowError) as exc:
            return error_response(request_id, "invalid_reaction_rules", str(exc))

    if "reaction" in request:
        if set(request) != {"id", "reaction"}:
            return error_response(request_id, "invalid_request", "Reaction requests cannot include molecular analysis options.")
        try:
            return {"id": request_id, "ok": True, "reaction": analyze_reaction(request["reaction"])}
        except ValueError as exc:
            return error_response(request_id, "invalid_reaction", str(exc))

    parsed = parse_molecule(request, request_id)
    if isinstance(parsed, dict):
        return parsed
    molecule, input_echo = parsed

    settings = None
    if "ensemble" in request or "sampling" in request:
        if "ensemble" in request and "sampling" in request:
            return error_response(request_id, "invalid_input", "Choose either ensemble or sampling settings.")
        settings = (sampling_settings(request["sampling"], request_id) if "sampling" in request
                    else ensemble_settings(request["ensemble"], request_id))
        if settings.get("ok") is False:
            return settings
        if request.get("include_conformer") is True:
            return error_response(request_id, "invalid_input", "Request either a single conformer or an ensemble.")
    include_descriptors = request.get("include_descriptors", False)
    if not isinstance(include_descriptors, bool):
        return error_response(request_id, "invalid_input", "Field 'include_descriptors' must be a boolean.")
    include_molblock = request.get("include_molblock")
    include_conformer = request.get("include_conformer")
    if include_conformer is not None and not isinstance(include_conformer, bool):
        return error_response(request_id, "invalid_input", "Field 'include_conformer' must be a boolean.")
    include_aromaticity = request.get("include_aromaticity")
    if include_aromaticity is not None and not isinstance(include_aromaticity, bool):
        return error_response(request_id, "invalid_input", "Field 'include_aromaticity' must be a boolean.")
    if include_molblock is not None and not isinstance(include_molblock, bool):
        return error_response(request_id, "invalid_input", "Field 'include_molblock' must be a boolean.")

    try:
        # Keep legacy analysis normalization while retaining indices for display metadata.
        analyzed = Chem.RemoveHs(molecule) if "molblock" in request and (include_aromaticity or include_conformer or settings) else molecule
        response: dict[str, Any] = {
            "id": request_id,
            "ok": True,
            "canonical_smiles": Chem.MolToSmiles(analyzed, canonical=True),
            "formula": rdMolDescriptors.CalcMolFormula(molecule),
            "molecular_weight_g_mol": round(Descriptors.MolWt(molecule), 3),
        }
        response.update(input_echo)
        if request.get("include_provenance") is True:
            response["rdkit_version"] = rdBase.rdkitVersion
            response["provenance"] = {"python_version": platform.python_version(),
                                      "platform": sys.platform, "machine": platform.machine()}
            if settings or include_conformer:
                response["provenance"].update({
                    "embedding_preset": "ETKDGv3",
                    "embedding_parameters": json.loads(AllChem.EmbedParametersToJSON(embedding_parameters())),
                    "candidate_overrides": ["randomSeed from geometry.seed", "timeout up to 10 s (remaining budget)",
                                            "useRandomCoords=true on seeded retry"],
                    "sampling_budget_seconds": 45 if settings else 10,
                    "optimization_preference": ["MMFF94", "UFF"],
                    "optimization_parameters": {"maxIts": 200, "forceTol": 0.0001, "energyTol": 0.000001,
                                                "MMFF_nonBondedThresh": 100.0, "UFF_vdwThresh": 10.0,
                                                "ignoreInterfragInteractions": True}})
        if include_descriptors:
            response["descriptors"] = descriptors(molecule)
        if settings:
            ensemble = generate_ensemble(molecule, settings, request_id, progress)
            if ensemble.get("ok") is False:
                return ensemble
            response["ensemble"] = ensemble
            if "sampling" in ensemble:
                report = ensemble["sampling"]
                report["source"] = {**input_echo, "canonical_smiles": response["canonical_smiles"]}
                report["csv"] = sampling_csv(report, ensemble["members"], ensemble["comparison"])
        if include_conformer:
            conformer = generate_conformer(molecule, request_id)
            if conformer.get("ok") is False:
                return conformer
            response["conformer"] = conformer
        if include_aromaticity:
            response["aromaticity"] = {
                "atom_count": molecule.GetNumAtoms(),
                "bonds": [[bond.GetBeginAtomIdx(), bond.GetEndAtomIdx()]
                          for bond in molecule.GetBonds() if bond.GetIsAromatic()],
            }
        if include_molblock:
            AllChem.Compute2DCoords(molecule)
            response["molblock"] = Chem.MolToMolBlock(molecule)
        return response
    except Exception as error:  # Keep one request failure from terminating the worker.
        print(f"Chemistry calculation error for request {request_id!r}: {error}", file=sys.stderr)
        return error_response(request_id, "calculation_error", "Unable to calculate molecular properties.")


def process_line(line: str, progress=None) -> dict[str, Any] | None:
    if not line.strip():
        return None

    try:
        return analyze_request(json.loads(line), progress)
    except json.JSONDecodeError:
        return error_response(None, "invalid_json", "Request is not valid JSON.")


def main() -> None:
    configure_protocol_streams()
    if len(sys.argv) > 1 and sys.argv[1] == "--install-nubase":
        configure_engine_imports()
        from engines.nuclear.prepare_nuclides import install_table

        if len(sys.argv) > 3:
            raise SystemExit("Usage: ChemLabWorker.exe --install-nubase [NUBASE2020 file]")
        try:
            print(install_table(*sys.argv[2:]))
        except (OSError, RuntimeError, ValueError) as error:
            print(error, file=sys.stderr)
            raise SystemExit(1) from None
        return
    def emit(payload):
        print(json.dumps(payload, ensure_ascii=False, allow_nan=False, separators=(",", ":")), flush=True)
    for line in sys.stdin:
        response = process_line(line, emit)
        if response is not None:
            emit(response)


if __name__ == "__main__":
    main()
