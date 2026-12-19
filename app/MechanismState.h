#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <cmath>
#include <initializer_list>
#include <limits>

namespace MechanismState {

inline bool fields(const QJsonObject &object, std::initializer_list<const char *> keys)
{
    if (object.size() != qsizetype(keys.size())) return false;
    for (const char *key : keys)
        if (!object.contains(key)) return false;
    return true;
}

inline bool number(const QJsonValue &value, double low, double high)
{
    return value.isDouble() && value.toDouble() >= low && value.toDouble() <= high;
}

inline bool example(const QJsonValue &value)
{
    return value == "ester" || value == "carbonate";
}

inline bool description(const QJsonValue &value)
{
    const auto text = value.toString();
    return !text.trimmed().isEmpty() && text.size() <= 1024;
}

inline bool trajectory(const QJsonValue &value)
{
    if (!value.isObject()) return false;
    const auto run = value.toObject();
    if (run.isEmpty()) return true;
    if (!fields(run, {"operation", "version", "inputs", "points", "title", "intermediate",
                      "steps", "assumptions", "source", "source_url"})
        || run.value("operation") != "trajectory" || run.value("version").toInt() != 1)
        return false;
    for (const char *key : {"title", "intermediate", "assumptions", "source", "source_url"})
        if (!description(run.value(key))) return false;
    const auto in = run.value("inputs").toObject();
    if (!fields(in, {"example", "a0_m", "k1_s", "k2_s", "duration_s"})
        || !example(in.value("example")) || !number(in.value("a0_m"), 0, 1000)
        || !number(in.value("k1_s"), 0, 1e6) || !number(in.value("k2_s"), 0, 1e6)
        || !number(in.value("duration_s"), 1e-6, 1e7))
        return false;
    const auto steps = run.value("steps").toArray();
    if (steps.size() != (in.value("example") == "ester" ? 3 : 2)) return false;
    for (const auto &step : steps) {
        const auto row = step.toObject();
        if (!fields(row, {"title", "equation", "change"})) return false;
        for (const char *key : {"title", "equation", "change"})
            if (!description(row.value(key))) return false;
    }
    const auto points = run.value("points").toArray();
    if (points.size() != 101) return false;
    const double a0 = in.value("a0_m").toDouble();
    const double duration = in.value("duration_s").toDouble();
    const double concentrationTolerance = a0 * 1e-10 + 4 * std::numeric_limits<double>::denorm_min();
    for (int i = 0; i < points.size(); ++i) {
        const auto p = points.at(i).toObject();
        const double expectedTime = duration * (i / 100.0);
        if (!fields(p, {"time_s", "a_m", "i_m", "p_m"})
            || !number(p.value("time_s"), 0, duration)
            || std::abs(p.value("time_s").toDouble() - expectedTime) > expectedTime * 1e-10)
            return false;
        double sum = 0;
        for (const char *key : {"a_m", "i_m", "p_m"}) {
            if (!number(p.value(key), 0, a0 + concentrationTolerance)) return false;
            sum += p.value(key).toDouble();
        }
        if (std::abs(sum - a0) > concentrationTolerance) return false;
        if (i == 0 && (p.value("a_m").toDouble() != a0 || p.value("i_m").toDouble() != 0
                       || p.value("p_m").toDouble() != 0)) return false;
    }
    return true;
}

inline bool equilibrium(const QJsonValue &value)
{
    if (!value.isObject()) return false;
    const auto record = value.toObject();
    if (record.isEmpty()) return true;
    if (!fields(record, {"operation", "version", "temperature_k", "k_standard", "delta_g_kj_mol",
                         "source", "source_url"})
        || record.value("operation") != "equilibrium" || record.value("version").toInt() != 1
        || !number(record.value("temperature_k"), 1, 5000)
        || !number(record.value("k_standard"), 1e-300, 1e300)
        || !description(record.value("source")) || !description(record.value("source_url")))
        return false;
    const double expected = -8.31446261815324e-3 * record.value("temperature_k").toDouble()
                            * std::log(record.value("k_standard").toDouble());
    const double tolerance = 1e-10 * (1 + std::abs(expected));
    return number(record.value("delta_g_kj_mol"), expected - tolerance, expected + tolerance);
}
}

inline bool validMechanismState(const QJsonObject &state)
{
    if (state.isEmpty()) return true;
    if (!MechanismState::fields(state, {"example", "a0_m", "k1_s", "k2_s", "duration_s",
                                       "temperature_k", "k_standard", "current", "reference", "equilibrium"})
        || !MechanismState::example(state.value("example")))
        return false;
    for (const char *key : {"a0_m", "k1_s", "k2_s", "duration_s", "temperature_k", "k_standard"}) {
        const auto value = state.value(key);
        if (!value.isString() || value.toString().size() > 32) return false;
    }
    return MechanismState::trajectory(state.value("current"))
        && MechanismState::trajectory(state.value("reference"))
        && MechanismState::equilibrium(state.value("equilibrium"));
}
