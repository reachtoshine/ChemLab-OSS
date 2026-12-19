#pragma once

#include <QJsonArray>
#include <QJsonObject>

namespace PhysicsState {
inline bool index(QJsonValue v, int upper)
{
    return v.isDouble() && v.toInt(-1) >= 0 && v.toInt(-1) <= upper;
}

inline bool curve(const QJsonValue &v)
{
    if (v.isUndefined()) return true;
    if (!v.isObject()) return false;
    const auto r = v.toObject();
    if (r.isEmpty()) return true;
    const auto points = r.value("points").toArray();
    if (points.size() != 81 || !r.value("inputs").isObject() ||
        r.value("model_version").toString().isEmpty()) return false;
    double previous = -1;
    for (const auto &p : points) {
        const auto row = p.toObject();
        const double time = row.value("time_s").toDouble(-1);
        if (time < previous || time < 0 || row.value("activity_bq").toDouble(-1) < 0) return false;
        previous = time;
    }
    return true;
}

inline bool valid(const QJsonValue &value)
{
    const auto p = value.toObject();
    if (p.value("version").toInt() != 1 || !p.value("used").isBool() ||
        !p.value("pro").isBool() || !index(p.value("section"),2)) return false;
    for (const auto key : {"nuclides","decay","particles"})
        if (!p.value(key).isObject()) return false;
    const auto d = p.value("decay").toObject();
    if (!curve(d.value("current")) || !curve(d.value("reference"))) return false;
    const auto n = p.value("nuclides").toObject();
    const auto chart = n.value("chart");
    if (!chart.isUndefined() && (!chart.isArray() || chart.toArray().size() > 10000)) return false;
    for (const auto &v : chart.toArray()) {
        const auto r = v.toArray();
        if (r.size() != 10 || !index(r[0],300) || !index(r[1],118) || !r[2].isString()) return false;
    }
    const auto nucleus = n.value("snapshot").toObject().value("selected");
    if (!nucleus.isUndefined() && !nucleus.isNull()) {
        const auto r = nucleus.toObject();
        if (!index(r.value("z"),118) || !index(r.value("n"),300) || r.value("a").toInt(-1)
            != r.value("z").toInt() + r.value("n").toInt()) return false;
    }
    const auto catalogue = p.value("particles").toObject().value("catalog").toObject();
    if (!catalogue.isEmpty() && (!catalogue.value("particles").isArray()
        || catalogue.value("particles").toArray().size() > 256 || !catalogue.value("processes").isArray())) return false;
    for (const auto &v : catalogue.value("particles").toArray()) {
        const auto r = v.toObject();
        if (!r.value("id").isString() || !r.value("interactions").isArray() || !r.value("valence").isArray()) return false;
    }
    return true;
}
}
