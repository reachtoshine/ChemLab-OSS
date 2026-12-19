#pragma once

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <cmath>
#include <initializer_list>

// Project files are external input. Check arrays, display fields and PNG
// dimensions before passing their cached records to QML or the image loader.
namespace ExplorationState {
inline bool text(QJsonValue v, int limit)
{
    return v.isString() && v.toString().size() <= limit;
}

inline bool integer(QJsonValue v, int low, int high)
{
    return v.isDouble() && v.toDouble() >= low && v.toDouble() <= high
        && v.toDouble() == std::floor(v.toDouble());
}

inline bool member(QJsonValue v, std::initializer_list<const char *> choices)
{
    for (auto choice : choices) if (v == QLatin1String(choice)) return true;
    return false;
}

inline bool textList(QJsonValue v, int maxItems, int maxLength)
{
    if (!v.isArray() || v.toArray().size() > maxItems) return false;
    for (const auto &s : v.toArray()) if (!text(s, maxLength)) return false;
    return true;
}

inline bool indices(QJsonValue v, int minimumSize)
{
    if (!v.isArray() || v.toArray().size() < minimumSize || v.toArray().size() > 120) return false;
    for (const auto &n : v.toArray()) if (!integer(n, 1, 120)) return false;
    return true;
}

inline bool validRecord(const QJsonObject &r)
{
    for (auto field : {"name", "english", "formula", "source"})
        if (!text(r[field], 1024)) return false;
    if (!text(r["smiles"], 4096) || r["smiles"].toString().isEmpty()
        || !textList(r["aliases"], 24, 256) || !r["mass"].isDouble() || r["mass"].toDouble() < 0
        || !integer(r["charge"], -10000, 10000) || r["mass_unit"] != "g/mol"
        || !(r["cid"].isNull() || integer(r["cid"], 1, 2147483647))) return false;

    if (!text(r["image"], 262144)
        || !r["image"].toString().startsWith(QStringLiteral("iVBORw0KGgoAAAANSUhEUgAAAUAAAACq"))) return false;
    if (!r["groups"].isArray() || r["groups"].toArray().size() > 12) return false;
    for (const auto &entry : r["groups"].toArray()) {
        const auto g = entry.toObject();
        if (!member(g["id"], {"alcohol","ether","aldehyde","ketone","acid","ester","amine","amide",
                              "alkene","alkyne","aromatic","haloalkane"})
            || !text(g["name"], 64) || !text(g["note"], 512) || !g["sites"].isArray()
            || g["sites"].toArray().isEmpty() || g["sites"].toArray().size() > 512) return false;
        for (const auto &site : g["sites"].toArray()) if (!indices(site, 1)) return false;
    }
    if (!r["properties"].isArray() || r["properties"].toArray().size() > 16) return false;
    for (const auto &entry : r["properties"].toArray()) {
        const auto p = entry.toObject();
        for (auto field : {"name", "unit", "conditions", "source", "url"})
            if (!text(p[field], 1024)) return false;
        if (p["kind"] != "experimental_compilation" || !p["value"].isDouble()
            || !p["uncertainty"].isDouble() || p["uncertainty"].toDouble() < 0) return false;
    }
    return true;
}

inline bool evidence(const QJsonObject &e)
{
    if (e["graph"] != "sanitized" || !integer(e["fragments"], 1, 120)
        || !integer(e["radicals"], 0, 2000) || !e["ring_sizes"].isArray()
        || e["ring_sizes"].toArray().size() > 512 || !e["small_ring"].isBool()
        || e["stability"] != "unknown" || e["synthesizability"] != "unknown"
        || e["method"] != "ETKDGv3" || !integer(e["seed"], 42, 42) || e["energy_unit"] != "kcal/mol"
        || !member(e["geometry"], {"not_requested","embedded","failed","unsupported"})
        || !member(e["force_field"], {"none","MMFF94","UFF"})
        || !member(e["optimization"], {"not_requested","converged","iteration_limit","failed","unsupported"})) return false;
    for (const auto &n : e["ring_sizes"].toArray()) if (!integer(n, 3, 120)) return false;
    if (e.contains("close_contacts")) {
        const auto contacts = e["close_contacts"].toObject();
        if (e["geometry"] != "embedded" || contacts["threshold_angstrom"].toDouble() != 0.75
            || !integer(contacts["pairs"], 0, 7140)
            || !integer(contacts["overlaps"], 0, contacts["pairs"].toInt())) return false;
    }
    const bool hasEnergy = e["optimization"] == "converged" || e["optimization"] == "iteration_limit";
    return hasEnergy ? (e["energy"].isDouble() && e["geometry"] == "embedded" && e["force_field"] != "none")
                     : e["energy"].isNull();
}

inline bool result(const QJsonObject &r, const QString &section)
{
    if (r.isEmpty()) return true;
    const auto op = r["operation"].toString();
    if (op != section && !(section == "library" && op == "pubchem")) return false;
    if (!text(r["version"], 64) || !text(r["rdkit_version"], 64) || !r["inputs"].isObject()
        || r["inputs"].toObject()["operation"] != op || !r["rows"].isArray()
        || r["rows"].toArray().size() > (op == "assess" ? 1 : op == "isomers" || op == "pubchem" ? 5 : 64)) return false;
    for (auto key : {"source","note","retrieved_utc","formula"}) {
        if (r.contains(key) && !text(r[key], 1024)) return false;
    }
    if (op == "pubchem") {
        const auto inputs = r["inputs"].toObject();
        const auto validInput = [&](const char *key, int limit) {
            return text(inputs[key], limit) && !inputs[key].toString().trimmed().isEmpty();
        };
        const int count = inputs.contains("query") + inputs.contains("smiles") + inputs.contains("molblock");
        if (count != 1 || !(validInput("query",256) || validInput("smiles",1024)
                             || validInput("molblock",32768))) return false;
        if (!member(r["status"], {"online","cached","offline_fallback","not_found","unavailable",
                                  "rate_limited","service_busy"})) return false;
        if (!r["rows"].toArray().isEmpty() && !member(r["status"], {"online","cached","offline_fallback"}))
            return false;
    } else if (r["status"] != "offline") return false;
    for (const auto &row : r["rows"].toArray()) if (!validRecord(row.toObject())) return false;
    return op != "assess" || (r["rows"].toArray().size() == 1 && evidence(r["evidence"].toObject()));
}
}

inline bool validExplorationState(const QJsonObject &state)
{
    using namespace ExplorationState;
    if (state.isEmpty()) return true;
    if (QJsonDocument(state).toJson(QJsonDocument::Compact).size() > 2 * 1024 * 1024
        || !integer(state["version"], 1, 1) || !integer(state["mode"], 0, 2)
        || !text(state["query"], 256) || !text(state["assessment_input"], 1024)
        || !member(state["family"], {"alkane","C2H6O","C3H6O"}) || !integer(state["carbons"], 1, 6)
        || !state["geometry"].isBool() || !state["results"].isObject() || !state["selections"].isObject()) return false;
    const auto results = state["results"].toObject();
    const auto selections = state["selections"].toObject();
    for (auto name : {"library","isomers","assess"}) {
        if (!results[name].isObject() || !result(results[name].toObject(), name)) return false;
        const auto count = results[name].toObject()["rows"].toArray().size();
        if (!integer(selections[name], count ? 0 : -1, int(count) - 1)) return false;
    }
    return true;
}
