#include "ProjectStore.h"
#include "ExplorationState.h"
#include "MechanismState.h"
#include "PhysicsState.h"
#include <QCryptographicHash>
#include "ChemistryController.h"
#include "MoleculeEditorModel.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSettings>
#include <QSet>
#include <cmath>
#include <limits>
#include <utility>

namespace {
constexpr qsizetype maxBytes = 32 * 1024 * 1024;
constexpr int maxRuns = 32;
const QString recentKey = QStringLiteral("projects/recent-v1");

QJsonObject units()
{
    return {{"editor", "canvas"}, {"coordinates", "angstrom"}, {"energy", "kcal/mol"},
            {"temperature", "K"}, {"angle", "degree"}};
}

// Bound parser/object-allocation work before constructing the JSON tree. Quoted
// Molblocks and scientific exports may contain arbitrary brackets and commas.
bool boundedTree(const QByteArray &bytes)
{
    int depth = 0, items = 0;
    bool string = false, escape = false;
    for (char c : bytes) {
        if (string) {
            if (escape) escape = false;
            else if (c == '\\') escape = true;
            else if (c == '"') string = false;
        } else if (c == '"') string = true;
        else if (c == '[' || c == '{') {
            if (++depth > 64 || ++items > 1000000) return false;
        } else if (c == ']' || c == '}') {
            if (--depth < 0) return false;
        } else if (c == ',' && ++items > 1000000) return false;
    }
    return !string && depth == 0;
}

int integer(const QJsonValue &value, int fallback = -1)
{
    return value.isDouble() ? value.toInt(fallback) : fallback;
}

bool index(const QJsonValue &value, int size)
{
    const int n = integer(value, -2);
    return n >= -1 && n < size;
}

bool quantityUnit(const QJsonValue &unit)
{
    return unit == "mol" || unit == "g";
}

bool kineticModel(const QJsonValue &model)
{
    return model == "irreversible" || model == "reversible";
}

bool number(const QJsonValue &value, double lo = 0, double hi = std::numeric_limits<double>::max())
{
    const double n = value.toDouble();
    return value.isDouble() && std::isfinite(n) && n >= lo && n <= hi;
}

bool textFields(const QJsonObject &row, std::initializer_list<const char *> keys, int limit)
{
    for (auto key : keys) {
        const auto v = row.value(key);
        if (!v.isString() || v.toString().size() > limit) return false;
    }
    return true;
}

bool simulationControls(const QJsonObject &state, int reactants, int products)
{
    const auto measured = state.value("measured").toObject(), gas = state.value("gas").toObject();
    const auto controls = state.value("kinetics").toObject();
    if (!textFields(state, {"preset_id"}, 64)
        || !state.value("amounts").isArray() || state.value("amounts").toArray().size() != reactants
        || !quantityUnit(measured.value("unit")) || !textFields(measured, {"value"}, 64)
        || !textFields(gas, {"temperature", "pressure"}, 64)
        || !kineticModel(controls.value("model")) || !controls.value("arrhenius").isBool()
        || !textFields(controls, {"a0", "b0", "kf", "kr", "duration", "tref", "temperature",
                                 "ea_forward", "ea_reverse"}, 64))
        return false;
    if (measured.contains("assumed") && !textFields(measured, {"assumed"}, 64)) return false;
    const int measuredIndex = integer(measured.value("index"), -2);
    if (products == 0 ? measuredIndex != -1 : (measuredIndex < 0 || measuredIndex >= products)) return false;
    for (const auto &v : state.value("amounts").toArray()) {
        const auto row = v.toObject();
        if (!quantityUnit(row.value("unit")) || !textFields(row, {"value", "purity"}, 64)) return false;
    }
    const auto side = gas.value("side");
    if (side != "reactant" && side != "product") return false;
    bool marked = false;
    for (const QString list : {QString("reactants"), QString("products")}) {
        const auto flags = gas.value(list);
        if (!flags.isArray() || flags.toArray().size() != (list == "reactants" ? reactants : products)) return false;
        for (const auto &flag : flags.toArray()) {
            if (!flag.isBool()) return false;
            marked |= flag.toBool();
        }
    }
    const int i = integer(gas.value("index"), -2);
    const auto flags = gas.value(side == "reactant" ? "reactants" : "products").toArray();
    return marked ? i >= 0 && i < flags.size() && flags[i].toBool() : i == -1;
}

bool simulationRecord(const QJsonObject &record, const QString &operation, const QJsonObject &expectedUnits)
{
    return record.value("operation") == operation
        && record.value("inputs").toObject().value("operation") == operation
        && record.value("units") == expectedUnits
        && !record.value("source").toString().trimmed().isEmpty()
        && !record.value("assumptions").toString().trimmed().isEmpty()
        && !record.value("csv").toString().isEmpty();
}

bool kineticRecord(const QJsonObject &run)
{
    const QJsonObject expectedUnits{{"time","s"}, {"concentration","mol/L"}, {"rate_constant","s^-1"},
        {"rate","mol/(L s)"}, {"temperature","K"}, {"activation_energy","kJ/mol"}, {"equilibrium_constant","1"}};
    const auto input = run.value("inputs").toObject();
    const auto model = run.value("model");
    const bool reversible = model == "reversible";
    const auto label = run.value("run_label").toString();
    if (!simulationRecord(run, "kinetics", expectedUnits)
        || !kineticModel(model) || input.value("model") != model
        || label.trimmed().isEmpty() || label.size() > 80
        || (input.contains("run_label") && input.value("run_label") != label)
        || !number(input.value("a0_m"), 0, 1e12) || !number(input.value("b0_m"), 0, 1e12)
        || !number(input.value("duration_s"), 1e-12, 1e12) || !number(input.value("kf_s"), 0, 1e12)
        || (reversible && !number(input.value("kr_s"), 0, 1e12)))
        return false;
    if (input.contains("arrhenius")) {
        const auto a = input.value("arrhenius").toObject();
        if (!number(a.value("temperature_k"), 1e-12, 1e12) || !number(a.value("reference_k"), 1e-12, 1e12)
            || !number(a.value("ea_forward_kj_mol"), 0, 1000)
            || (reversible && !number(a.value("ea_reverse_kj_mol"), 0, 1000))) return false;
    }
    for (auto key : {"kf_s","kr_s","equilibrium_a_m","equilibrium_b_m",
                     "equilibrium_forward_m_s","equilibrium_reverse_m_s"})
        if (!number(run.value(key))) return false;
    const double kf = run.value("kf_s").toDouble(), kr = run.value("kr_s").toDouble();
    if (!reversible && kr != 0) return false;
    const auto halfLife = run.value("half_life_s");
    if (kf == 0 && kr == 0 ? !halfLife.isNull() : !number(halfLife)) return false;
    const auto equilibrium = run.value("equilibrium_constant");
    if (reversible && kr > 0 ? !number(equilibrium) : !equilibrium.isNull()) return false;
    const auto points = run.value("points").toArray();
    const int count = input.contains("points") ? integer(input.value("points")) : 101;
    if (points.size() < 2 || points.size() > 1001 || points.size() != count)
        return false;
    double previous = -1;
    for (const auto &point : points) {
        const auto p = point.toObject();
        for (auto key : {"time_s","a_m","b_m","forward_m_s","reverse_m_s"})
            if (!number(p.value(key))) return false;
        const double t = p.value("time_s").toDouble();
        if (t <= previous) return false;
        previous = t;
    }
    return points.first().toObject().value("time_s").toDouble() == 0
        && qFuzzyCompare(previous, input.value("duration_s").toDouble());
}

bool quantityInput(const QJsonObject &row)
{
    return quantityUnit(row.value("unit")) && number(row.value("value"), 0, 1e12);
}

bool amountRecord(const QJsonObject &run, const QJsonObject &reaction)
{
    const QJsonObject expectedUnits{{"amount","mol"}, {"mass","g"}, {"molar_mass","g/mol"}, {"purity","%"},
        {"yield","%"}, {"temperature","K"}, {"pressure","atm"}, {"volume","L"}};
    if (!simulationRecord(run, "amounts", expectedUnits) || !number(run.value("extent_mol"))) return false;
    const auto input = run.value("inputs").toObject();
    for (const QString side : {QString("reactants"), QString("products")}) {
        const auto native = reaction.value(side).toArray(), results = run.value(side).toArray();
        const auto submitted = input.value("reaction").toObject().value(side).toArray();
        if (native.isEmpty() || results.size() != native.size() || submitted.size() != native.size()) return false;
        for (int i = 0; i < native.size(); ++i) {
            auto participant = native[i].toObject();
            participant.remove("graph");
            const auto row = results[i].toObject();
            if (participant != submitted[i].toObject() || participant.value("coefficient") != row.value("coefficient")
                || row.value("formula").toString().trimmed().isEmpty()
                || (participant.contains("formula") && participant.value("formula") != row.value("formula"))) return false;
            const auto mass = row.value("molar_mass");
            if (!mass.isNull() && !number(mass)) return false;
            const auto validMass = [&](const char *key) {
                return mass.isNull() ? row.value(key).isNull() : number(row.value(key));
            };
            if (side == "reactants") {
                for (auto key : {"initial_mol","consumed_mol","remaining_mol","ratio_mol"})
                    if (!number(row.value(key))) return false;
                if (!number(row.value("purity_percent"), 0, 100)) return false;
                if (!validMass("initial_g") || !validMass("consumed_g") || !validMass("remaining_g")) return false;
            } else if (!number(row.value("theoretical_mol")) || !validMass("theoretical_g")) return false;
        }
    }
    const auto reactants = run.value("reactants").toArray(), products = run.value("products").toArray();
    const auto amounts = input.value("amounts").toArray();
    if (amounts.size() != reactants.size()) return false;
    for (const auto &v : amounts) {
        const auto row = v.toObject();
        if (!quantityInput(row) || (row.contains("purity_percent") && !number(row.value("purity_percent"), 0, 100)))
            return false;
    }
    const auto limiting = run.value("limiting_indices").toArray();
    if (limiting.isEmpty()) return false;
    QSet<int> seen;
    for (const auto &v : limiting) {
        const int i = integer(v);
        if (i < 0 || i >= reactants.size() || seen.contains(i)) return false;
        seen.insert(i);
    }
    for (const QString side : {QString("reactant"), QString("product")}) {
        const auto flags = input.value("gas_" + side + "_indices");
        if (!flags.isUndefined() && !flags.isArray()) return false;
        const int count = side == "reactant" ? reactants.size() : products.size();
        seen.clear();
        for (const auto &v : flags.toArray()) {
            const int i = integer(v);
            if (i < 0 || i >= count || seen.contains(i)) return false;
            seen.insert(i);
        }
    }
    if (input.contains("gas") != run.contains("gas") || input.contains("measured") != run.contains("measured"))
        return false;
    if (input.contains("gas")) {
        const auto source = input.value("gas").toObject(), row = run.value("gas").toObject();
        const bool reactant = source.contains("reactant_index");
        if (reactant == source.contains("product_index") || row.contains("reactant_index") != reactant
            || row.contains("product_index") == reactant) return false;
        const QString side = reactant ? "reactant" : "product";
        const auto selection = source.value(side + "_index");
        const int i = integer(selection);
        const auto rows = reactant ? reactants : products;
        if (i < 0 || i >= rows.size() || row.value(side + "_index") != selection
            || !input.value("gas_" + side + "_indices").toArray().contains(selection)) return false;
        const auto species = rows[i].toObject();
        if (row.value("basis") != (reactant ? "initial" : "theoretical") || row.value("formula") != species.value("formula")
            || row.value("amount_mol") != species.value(reactant ? "initial_mol" : "theoretical_mol")) return false;
        for (auto k : {"temperature_k","pressure_atm"})
            if (!number(source.value(k), 1e-12, 1e12) || row.value(k) != source.value(k)) return false;
        if (!number(row.value("r_l_atm_mol_k")) || !number(row.value("volume_l"))) return false;
    }
    if (input.contains("recovery") != run.contains("recovery")) return false;
    if (input.contains("recovery")) {
        const auto source = input.value("recovery").toObject(), row = run.value("recovery").toObject();
        const int i = integer(source.value("product_index"));
        if (i < 0 || i >= products.size() || row.value("product_index") != source.value("product_index")
            || !number(source.value("percent"), 0, 100) || row.value("percent") != source.value("percent")
            || !number(row.value("expected_mol"))) return false;
        const double expected = products[i].toObject().value("theoretical_mol").toDouble() * (row.value("percent").toDouble() / 100);
        if (!qFuzzyCompare(1 + expected, 1 + row.value("expected_mol").toDouble())) return false;
    }
    if (input.contains("measured")) {
        const auto source = input.value("measured").toObject(), row = run.value("measured").toObject();
        const int i = integer(source.value("product_index"));
        if (i < 0 || i >= products.size() || i != integer(row.value("product_index"))
            || !quantityInput(source) || row.value("value") != source.value("value") || row.value("unit") != source.value("unit")
            || !number(row.value("measured_mol"))) return false;
        const bool noProduct = products[i].toObject().value("theoretical_mol").toDouble() == 0;
        if (noProduct ? !row.value("yield_percent").isNull() : !number(row.value("yield_percent"))) return false;
    }
    return true;
}

QString simulationError(const QJsonObject &reaction)
{
    if (!reaction.contains("simulation")) return {};
    const auto state = reaction.value("simulation").toObject();
    if (!simulationControls(state, reaction.value("reactants").toArray().size(), reaction.value("products").toArray().size()))
        return "Invalid reaction simulation inputs or selections.";
    for (const QString key : {QString("stoich_result"), QString("kinetic_result"), QString("comparison")}) {
        const auto value = state.value(key);
        if (!value.isObject()) return "Invalid saved reaction simulation result.";
        const auto run = value.toObject();
        if (run.isEmpty()) continue;
        if (key == "stoich_result" ? !amountRecord(run, reaction) : !kineticRecord(run))
            return "Invalid saved simulation units, inputs, summary or curve.";
    }
    return {};
}

QString samplingError(const QJsonObject &ensemble)
{
    if (!ensemble.contains("sampling")) return {};
    const auto sample = ensemble.value("sampling").toObject();
    const auto settings = sample.value("settings").toObject(), counts = sample.value("counts").toObject();
    const auto seeds = sample.value("seeds").toArray(), members = ensemble.value("members").toArray();
    const auto candidates = sample.value("candidates").toArray(), history = sample.value("history").toArray();
    const int batches = integer(settings.value("seed_count")), perSeed = integer(settings.value("candidates_per_seed"));
    const int base = integer(settings.value("base_seed"));
    const auto temp = settings.value("temperature");
    if (batches < 1 || batches > 40 || perSeed < 1 || perSeed > 40 || batches*perSeed > 40
        || base < 0 || seeds.size() != batches || candidates.isEmpty() || candidates.size() > batches*perSeed
        || counts.value("attempted") != candidates.size() || counts.value("retained") != members.size()
        || counts.value("requested") != batches*perSeed || history.size() != (candidates.size()+perSeed-1)/perSeed
        || !settings.value("optimize").isBool() || (!temp.isNull() && !(temp.isDouble() && temp.toDouble()>0))
        || sample.value("rdkit_version").toString().isEmpty() || sample.value("method") != "ETKDGv3")
        return "Sampling settings, counts or method provenance are inconsistent.";
    for (auto key : {"prune_rms", "cluster_rms"}) {
        auto threshold = settings.value(key);
        if (!threshold.isDouble() || threshold.toDouble()<0 || threshold.toDouble()>5)
            return "Invalid RMSD threshold.";
    }
    for (int i=0; i<batches; ++i) {
        const auto seed = (qint64(base)+40*i) % (qint64(1)<<31);
        if (integer(seeds[i]) != seed) return "Sampling seed schedule is inconsistent.";
    }
    QSet<int> retained;
    for (int i=0; i<candidates.size(); ++i) {
        const auto c = candidates[i].toObject();
        const int batch = i/perSeed, offset = i%perSeed;
        const auto seed = (qint64(integer(seeds[batch]))+offset) % (qint64(1)<<31);
        if (integer(c.value("seed_index"))!=batch || integer(c.value("seed"))!=seed
            || integer(c.value("candidate_index"))!=offset || integer(c.value("attempt_index"))!=i)
            return "Candidate identifiers disagree with recorded seeds.";
        if (c.value("status") == "retained") {
            const int id = integer(c.value("member_id"));
            if (id<0 || id>=members.size() || retained.contains(id)) return "Invalid retained candidate ID.";
            const auto member = members[id].toObject(), geo = member.value("geometry").toObject();
            if (id!=integer(member.value("id")) || seed!=integer(geo.value("seed")) ||
                c.value("energy")!=member.value("energy") || c.value("force_field")!=geo.value("force_field"))
                return "Retained candidate disagrees with saved conformer.";
            retained.insert(id);
        } else if ((c.value("status")!="failed" && c.value("status")!="pruned") || !c.value("member_id").isNull())
            return "Invalid candidate outcome.";
    }
    if (retained.size()!=members.size()) return "Missing candidate provenance.";
    for (int i=0;i<history.size();++i) {
        const auto row=history[i].toObject();
        if (integer(row.value("seed_index"))!=i || row.value("seed")!=seeds[i]
            || integer(row.value("cumulative_attempted"))!=std::min<int>((i+1)*perSeed,candidates.size()))
            return "Invalid sampling history.";
    }
    QSet<int> assigned, clusterIds;
    if (!sample.value("clusters").isArray() || !sample.value("unclustered_member_ids").isArray()
        || !sample.value("energy_groups").isArray()) return "Missing sampling analysis.";
    for (const auto &entry : sample.value("clusters").toArray()) {
        const auto cluster=entry.toObject();
        const int id=integer(cluster.value("id")), rep=integer(cluster.value("representative_id"));
        const auto ids=cluster.value("member_ids").toArray();
        if (id<1 || clusterIds.contains(id) || ids.size()!=integer(cluster.value("count")) || !ids.contains(rep))
            return "Invalid cluster or representative.";
        clusterIds.insert(id);
        for (const auto &m : ids) {
            int n=integer(m);
            if (!retained.contains(n) || assigned.contains(n)) return "Invalid cluster membership.";
            assigned.insert(n);
        }
    }
    for (const auto &entry : sample.value("unclustered_member_ids").toArray()) {
        int n=integer(entry);
        if (!retained.contains(n) || assigned.contains(n)) return "Invalid unclustered member.";
        assigned.insert(n);
    }
    return assigned==retained ? QString() : QString("Missing cluster assignments.");
}

// Keep the original calculation graph immutable. The link catches changes to
// either saved drawing after a verified RDKit depiction, including wedge flags.
QString drawingDigest(const QJsonObject &source, const QJsonObject &drawing)
{
    if (source == drawing) return {};
    const auto bytes = QJsonDocument(QJsonArray{source, drawing}).toJson(QJsonDocument::Compact);
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}

QJsonObject connectivity(QJsonObject graph)
{
    auto atoms = graph.value("atoms").toArray(), bonds = graph.value("bonds").toArray();
    for (qsizetype i = 0; i < atoms.size(); ++i) {
        auto atom = atoms[i].toObject();
        atom.remove("x"); atom.remove("y");
        atoms[i] = atom;
    }
    for (qsizetype i = 0; i < bonds.size(); ++i) {
        auto bond = bonds[i].toObject();
        // The same directed wedge may need an inverted sign in the new drawing.
        bond["stereo"] = bond.value("stereo").toInt() != 0;
        bonds[i] = bond;
    }
    graph["atoms"] = atoms;
    graph["bonds"] = bonds;
    return graph;
}

bool needsChemistryWorkspaceSchema(const QJsonObject &session)
{
    const auto ws = session.value("workspace").toObject();
    const auto simulation = session.value("reaction").toObject().value("simulation").toObject();
    if (simulation.value("measured").toObject().contains("assumed")
        || simulation.value("stoich_result").toObject().contains("recovery")) return true;
    return session.contains("exploration") || session.contains("mechanism")
        || ws.contains("depiction_link") || integer(ws.value("tab")) > 2;
}

QString validate(const QJsonObject &session, QStringList &versions)
{
    if (!session.value("graph").isObject() || !session.value("runs").isArray() || !session.value("workspace").isObject())
        return "Missing native graph, analysis history or workspace.";
    if (session.contains("physics") && !PhysicsState::valid(session.value("physics")))
        return QStringLiteral("저장된 물리 작업공간 형식을 확인하세요.");
    if (session.contains("exploration") && (!session.value("exploration").isObject()
        || !validExplorationState(session.value("exploration").toObject())))
        return QStringLiteral("저장된 물질 탐색 입력 또는 결과 형식이 올바르지 않습니다.");
    if (session.contains("mechanism") && (!session.value("mechanism").isObject()
        || !validMechanismState(session.value("mechanism").toObject())))
        return QStringLiteral("저장된 반응 단계 입력 또는 농도 곡선이 올바르지 않습니다.");
    if (session.contains("reaction")) {
        const auto reaction = session.value("reaction").toObject();
        const bool accepted = reaction.contains("provenance");
        if (accepted) {
            const auto provenance = reaction.value("provenance").toObject();
            const auto scope = provenance.value("mapping_scope");
            if (provenance.value("rule_id").toString().trimmed().isEmpty()
                || provenance.value("name").toString().trimmed().isEmpty()
                || integer(provenance.value("version")) < 1
                || (scope != "partial" && scope != "complete"))
                return "Invalid accepted reaction rule provenance.";
        }
        int total = 0;
        for (const char *side : {"reactants", "products"}) {
            if (!reaction.value(side).isArray()) return "Invalid reaction participant list.";
            const auto participants = reaction.value(side).toArray();
            if (accepted && participants.isEmpty()) return "An accepted reaction requires structures on both sides.";
            total += participants.size();
            if (total > 12) return "Reaction exceeds 12 participants.";
            for (const auto &value : participants) {
                const auto p = value.toObject();
                if (integer(p.value("coefficient")) < 1) return "Invalid reaction coefficient.";
                if (p.contains("formula")) {
                    if (accepted) return "An accepted reaction must contain only structure records.";
                    const auto formula = p.value("formula").toString();
                    if (formula.trimmed().isEmpty() || formula.size() > 256 || p.contains("graph") || p.contains("molblock"))
                        return "Invalid reaction formula record.";
                } else {
                    MoleculeEditorModel participant;
                    if (!participant.restoreProjectGraph(p.value("graph").toObject().toVariantMap())
                        || participant.atomCount() == 0 || participant.toMolblock() != p.value("molblock").toString())
                        return "Reaction structure and saved Molblock disagree.";
                }
            }
        }
        const QString error = simulationError(reaction);
        if (!error.isEmpty()) return error;
    }
    const auto graph = session.value("graph").toObject();
    MoleculeEditorModel editor;
    if (!editor.restoreProjectGraph(graph.toVariantMap())) return editor.errorString();
    const auto runs=session.value("runs").toArray();
    if (runs.size()>maxRuns) return "Project limit is 32 analysis runs.";
    for (int i=0; i<runs.size(); ++i) {
        const auto run=runs[i].toObject();
        const auto result=run.value("result").toObject(), source=run.value("graph").toObject();
        if (result.isEmpty() || source.isEmpty() || !index(run.value("replay_of"),i)
            || !run.value("label").isString() || !QDateTime::fromString(run.value("created_at").toString(),Qt::ISODate).isValid())
            return "Invalid analysis record, timestamp or replay reference.";
        if (!editor.restoreProjectGraph(source.toVariantMap())) return editor.errorString();
        if (result.contains("input_molblock") && result.value("input_molblock").toString()!=editor.toMolblock())
            return "Stored calculation input disagrees with its editor graph.";
        QString reason;
        if (!ChemistryController::validateProjectResult(result.toVariantMap(),source.toVariantMap(),&reason))
            return QString("Incompatible cached run %1: %2").arg(i+1).arg(reason);
        reason=samplingError(result.value("ensemble").toObject());
        if (!reason.isEmpty()) return reason;
        const QString version=result.value("rdkit_version").toString();
        if (!version.isEmpty() && !versions.contains(version)) versions.append(version);
    }
    const auto ws=session.value("workspace").toObject();
    if (!index(ws.value("active_run"),runs.size())) return "Invalid active run.";
    const int active=integer(ws.value("active_run"));
    const auto run=active<0 ? QJsonObject{} : runs[active].toObject();
    const auto source = run.value("graph").toObject();
    if (ws.contains("depiction_link")) {
        const auto link = ws.value("depiction_link").toString();
        if (active < 0 || link.size() != 64 || drawingDigest(source, graph) != link
            || connectivity(source) != connectivity(graph))
            return QStringLiteral("정렬된 도면과 원본 분석 구조가 일치하지 않습니다.");
    } else if (active >= 0 && source != graph) {
        return "Active analysis belongs to a different editor graph.";
    }
    const auto result=run.value("result").toObject();
    const auto members=result.value("ensemble").toObject().value("members").toArray();
    for (auto key: {"active_conformer","reference_conformer"})
        if (!index(ws.value(key),members.size())) return "Invalid comparison selection.";
    if (!ws.value("view").isObject() || !ws.value("aromatic").isBool()
        || !ws.value("viewer_open").isBool() || !ws.value("smiles").isString()
        || integer(ws.value("tab"))<0 || integer(ws.value("tab"))>(session.contains("physics") ? 5 : 4))
        return "Invalid workspace settings.";
    const auto view=ws.value("view").toObject();
    for (const auto key: {"yaw","pitch","panX","panY","distance"})
        if (view.contains(key) && (!view.value(key).isDouble() || std::abs(view.value(key).toDouble())>1e12))
            return "Invalid saved camera coordinates.";
    for (const auto key: {"style","inspector","sampling_tab"})
        if (view.contains(key) && (integer(view.value(key))<0 || integer(view.value(key))>(QString(key)=="sampling_tab" ? 1 : 2)))
            return "Invalid workspace tab or visualization style.";
    for (const auto key: {"showIndices","overlay","initial"})
        if (view.contains(key) && !view.value(key).isBool()) return "Invalid saved display option.";
    const auto measurement=view.value("measurement").toString();
    if (view.contains("measurement") && measurement!="inspect" && measurement!="distance"
        && measurement!="angle" && measurement!="dihedral") return "Unsupported measurement mode.";
    if (view.contains("selection")) {
        const int selected=integer(ws.value("active_conformer"));
        const auto geometry=selected>=0 ? members[selected].toObject().value("geometry").toObject() : result.value("conformer").toObject();
        const int atomCount=geometry.value("atoms").toArray().size();
        const auto selection=view.value("selection").toArray();
        if (!view.value("selection").isArray() || selection.size()>4) return "Invalid saved atom selection.";
        QSet<int> seen;
        for (const auto &entry:selection) {
            const int atom=integer(entry);
            if (atom<0 || atom>=atomCount || seen.contains(atom)) return "Invalid saved atom selection.";
            seen.insert(atom);
        }
    }
    return {};
}

const QString previewKey = QStringLiteral("projects/previews-v1");

void storeRecent(QSettings &settings, const QStringList &paths, QVariantMap previews)
{
    const auto kept = paths.mid(0, 10);
    for (auto i = previews.begin(); i != previews.end();) {
        if (!kept.contains(i.key())) i = previews.erase(i);
        else ++i;
    }
    settings.setValue(recentKey, kept);
    settings.setValue(previewKey, previews);
}

QVariantMap projectPreview(const QJsonObject &session)
{
    const QStringList pages = {QStringLiteral("분자 편집"), QStringLiteral("SMILES 입력"),
        QStringLiteral("화학 반응"), QStringLiteral("물질 탐색"), QStringLiteral("반응 단계"), QStringLiteral("원자핵")};
    const auto workspace = session.value("workspace").toObject();
    const auto tab = workspace.value("tab").toInt();
    const auto atoms = session.value("graph").toObject().value("atoms").toArray().size();
    QString preview = QStringLiteral("원자 %1개").arg(atoms);
    if (tab == 2) {
        const auto equation = session.value("reaction").toObject();
        preview = QStringLiteral("반응물 %1종 · 생성물 %2종")
            .arg(equation.value("reactants").toArray().size()).arg(equation.value("products").toArray().size());
    } else if (tab == 5) {
        const auto physics = session.value("physics").toObject();
        const auto snapshot = physics.value("nuclides").toObject().value("snapshot").toObject();
        preview = physics.value("section").toInt() == 2
            ? physics.value("particles").toObject().value("selected").toString() : snapshot.value("dataset").toString();
    } else if (tab < 2) {
        const auto run = workspace.value("active_run").toInt(-1);
        const auto runs = session.value("runs").toArray();
        if (run >= 0 && run < runs.size()) {
            const auto formula = runs[run].toObject().value("result").toObject().value("formula").toString();
            if (!formula.isEmpty()) preview = formula.left(80);
        }
    }
    return {{"workspace", pages.value(tab)}, {"preview", preview.left(80)}};
}

struct Outcome { QVariantMap metadata, session, preview; QString error; };

Outcome process(const QString &path, bool saving, const QVariantMap &snapshot, const QVariantMap &previous)
{
    Outcome out;
    QJsonObject root;
    if (saving) {
        const auto session = QJsonObject::fromVariantMap(snapshot);
        const auto reaction = session.value("reaction").toObject();
        const int schema = session.contains("physics") ? 6 : needsChemistryWorkspaceSchema(session) ? 5 : reaction.contains("simulation") ? 4 : (reaction.contains("provenance") ? 3 : 2);
        root={{"format","ChemLab"},{"schema_version",schema},{"min_reader_version",schema},
              {"session",session}};
    } else {
        QFile input(path);
        if (!QFileInfo(path).isFile() || !input.open(QIODevice::ReadOnly)) {
            out.error="Cannot read the selected project file."; return out;
        }
        if (input.size()>maxBytes) { out.error="Project exceeds the 32 MiB limit."; return out; }
        const auto bytes=input.read(maxBytes+1);
        if (bytes.size()>maxBytes || input.error()!=QFileDevice::NoError || !boundedTree(bytes)) {
            out.error="Malformed project or excessive JSON size, depth or item count."; return out;
        }
        QJsonParseError parse;
        const auto doc=QJsonDocument::fromJson(bytes,&parse);
        if (parse.error!=QJsonParseError::NoError || !doc.isObject()) {
            out.error="Invalid project JSON: "+parse.errorString(); return out;
        }
        root=doc.object();
        const int schema = integer(root.value("schema_version"));
        if (root.value("format")!="ChemLab" || schema < 1 || schema > 6 ||
            integer(root.value("min_reader_version")) != schema) {
            out.error="Unsupported ChemLab project format or schema version."; return out;
        }
        const auto reaction = root.value("session").toObject().value("reaction").toObject();
        if ((schema == 6) != root.value("session").toObject().contains("physics")) {
            out.error=QStringLiteral("물리 작업공간의 형식 버전이 일치하지 않습니다."); return out;
        }
        if (schema < 5 && needsChemistryWorkspaceSchema(root.value("session").toObject())) {
            out.error=QStringLiteral("이 화학 작업공간에는 프로젝트 형식 5가 필요합니다."); return out;
        }
        if (schema < 4 && reaction.contains("simulation")) {
            out.error="Reaction simulation requires project schema 4."; return out;
        }
        if (schema < 3 && reaction.contains("provenance")) {
            out.error="Accepted reaction provenance requires project schema 3."; return out;
        }
    }
    auto session=root.value("session").toObject();
    if (!saving && root.value("schema_version").toInt() == 1) {
        // Schema 1 has no reaction. Keep the original graph and run records verbatim.
        session.insert("reaction", QJsonObject{{"reactants", QJsonArray{}}, {"products", QJsonArray{}}});
    }
    QStringList versions;
    out.error=validate(session,versions);
    if (!out.error.isEmpty()) return out;
    if (saving) {
        const auto now=QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
        QJsonObject meta{{"chemlab_version",QStringLiteral(CHEMLAB_RELEASE_VERSION)},{"created_utc",previous.value("created_utc",now).toString()},
                         {"modified_utc",now},{"rdkit_versions",QJsonArray::fromStringList(versions)},{"units",units()}};
        root.insert("metadata",meta);
        const auto bytes=QJsonDocument(root).toJson(QJsonDocument::Compact);
        if (bytes.size()>maxBytes || !boundedTree(bytes)) {out.error="Session exceeds project format limits."; return out;}
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit()) {
            out.error="Could not save project: "+file.errorString(); return out;
        }
    } else {
        const auto meta=root.value("metadata").toObject();
        if (meta.value("chemlab_version").toString().isEmpty() || meta.value("units")!=units()
            || meta.value("rdkit_versions")!=QJsonArray::fromStringList(versions)
            || !QDateTime::fromString(meta.value("created_utc").toString(),Qt::ISODate).isValid()
            || !QDateTime::fromString(meta.value("modified_utc").toString(),Qt::ISODate).isValid()) {
            out.error="Missing or incompatible project metadata or units."; return out;
        }
        out.session=session.toVariantMap();
    }
    out.preview=projectPreview(session);
    out.metadata=root.value("metadata").toObject().toVariantMap();
    return out;
}
}

ProjectStore::ProjectStore(QObject *parent) : QObject(parent),m_worker(new QObject)
{
    m_worker->moveToThread(&m_thread);
    connect(&m_thread,&QThread::finished,m_worker,&QObject::deleteLater);
    m_thread.start();
}

ProjectStore::~ProjectStore()
{
    m_thread.quit();
    m_thread.wait();
}

QVariantList ProjectStore::recentProjects() const
{
    QVariantList list;
    const auto paths=QSettings(QSettings::defaultFormat(), QSettings::UserScope, "ChemLab", "ChemLab").value(recentKey).toStringList();
    for (const auto &p:paths) list.append(QUrl::fromLocalFile(p));
    return list;
}

QVariantList ProjectStore::recentEntries() const
{
    QVariantList entries;
    QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, "ChemLab", "ChemLab");
    const auto previews = settings.value(previewKey).toMap();
    for (const auto &item : recentProjects()) {
        const QUrl url = item.toUrl();
        const QFileInfo info(url.toLocalFile());
        auto row = previews.value(info.absoluteFilePath()).toMap();
        row.insert("url",url);
        row.insert("name",info.fileName());
        row.insert("exists",info.isFile());
        row.insert("modified",info.lastModified());
        entries.append(row);
    }
    return entries;
}

void ProjectStore::forgetRecent(const QUrl &url)
{
    if (!url.isLocalFile()) return;
    QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, "ChemLab", "ChemLab");
    auto entries = settings.value(recentKey).toStringList();
    if (entries.removeAll(QFileInfo(url.toLocalFile()).absoluteFilePath())) {
        storeRecent(settings,entries,settings.value(previewKey).toMap());
        emit changed();
    }
}

bool ProjectStore::renameCurrent(const QString &name)
{
    if (m_busy || m_url.isEmpty()) return false;
    const QString leaf = name.trimmed();
    const auto fail = [this](const QString &message) {
        m_error = message;
        emit changed();
        emit failed(message);
        return false;
    };
    if (leaf.isEmpty() || leaf == "." || leaf == ".." || leaf.contains('/')
        || leaf.contains('\\') || leaf.contains(':') || leaf.contains(QChar::Null))
        return fail(QStringLiteral("폴더 경로 없이 파일 이름을 입력하세요."));
    const QString source = m_url.toLocalFile();
    const QString filename = leaf.endsWith(".chemlab",Qt::CaseInsensitive) ? leaf : leaf + ".chemlab";
    const QString target = QFileInfo(source).dir().absoluteFilePath(filename);
    if (source == target) return true;
    if (!QFile::rename(source, target))
        return fail(QStringLiteral("이름을 바꿀 수 없습니다. 같은 이름의 파일이나 폴더 권한을 확인하세요."));
    QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, "ChemLab", "ChemLab");
    auto entries = settings.value(recentKey).toStringList();
    entries.removeAll(source); entries.removeAll(target); entries.prepend(target);
    auto previews = settings.value(previewKey).toMap();
    if (previews.contains(source)) previews.insert(target,previews.take(source));
    storeRecent(settings,entries,previews);
    m_url = QUrl::fromLocalFile(target);
    m_error.clear();
    emit changed();
    return true;
}

void ProjectStore::reset()
{
    if (m_busy) return;
    m_url=QUrl(); m_metadata.clear(); m_error.clear();
    emit changed();
}

void ProjectStore::open(const QUrl &url) { start(url,false,{}); }
QString ProjectStore::depictionLink(const QVariantMap &source, const QVariantMap &drawing) const
{
    return drawingDigest(QJsonObject::fromVariantMap(source), QJsonObject::fromVariantMap(drawing));
}

void ProjectStore::save(const QUrl &url,const QVariantMap &session) { start(url,true,session); }

void ProjectStore::start(const QUrl &url,bool saving,const QVariantMap &session)
{
    if (m_busy) return;
    if (!url.isLocalFile() || url.toLocalFile().isEmpty()) {
        m_error="Select a local project file."; emit changed(); emit failed(m_error); return;
    }
    const QString path=QFileInfo(url.toLocalFile()).absoluteFilePath();
    m_busy=true; m_error.clear(); emit changed();
    const auto previous=m_metadata;
    QMetaObject::invokeMethod(m_worker,[this,path,saving,session,previous] {
        auto result=process(path,saving,session,previous);
        QMetaObject::invokeMethod(this,[this,path,saving,result=std::move(result)] {
            m_busy=false; m_error=result.error;
            if (!m_error.isEmpty()) { emit changed(); emit failed(m_error); return; }
            m_url=QUrl::fromLocalFile(path); m_metadata=result.metadata;
            QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, "ChemLab", "ChemLab");
            auto recent=settings.value(recentKey).toStringList();
            recent.removeAll(path); recent.prepend(path);
            auto previews = settings.value(previewKey).toMap();
            previews.insert(path,result.preview);
            storeRecent(settings,recent,previews);
            emit changed();
            if (saving) emit saved(); else emit loaded(result.session);
        },Qt::QueuedConnection);
    },Qt::QueuedConnection);
}
