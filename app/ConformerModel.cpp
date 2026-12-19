#include "ConformerModel.h"

#include "GeometryMeasurements.h"

#include <QFileInfo>
#include <QSaveFile>
#include <QSet>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <limits>

namespace {
bool number(const QVariant &value)
{
    switch (value.metaType().id()) {
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
    case QMetaType::Float:
    case QMetaType::Double:
        return std::isfinite(value.toDouble());
    default:
        return false;
    }
}

bool integer(const QVariant &value)
{
    if (!number(value))
        return false;
    const double numeric = value.toDouble();
    return numeric == std::trunc(numeric) && numeric >= std::numeric_limits<int>::min()
           && numeric <= std::numeric_limits<int>::max();
}

bool validAtom(const QVariantMap &atom, int index)
{
    if (!integer(atom.value("id")) || atom.value("id").toInt() != index
        || !integer(atom.value("atomic_number")) || atom.value("atomic_number").toInt() < 1
        || atom.value("atomic_number").toInt() > 118
        || atom.value("element").metaType().id() != QMetaType::QString
        || atom.value("element").toString().isEmpty() || !integer(atom.value("formal_charge"))
        || !atom.contains("source_index"))
        return false;
    for (const char *axis : {"x", "y", "z"}) {
        if (!number(atom.value(axis)))
            return false;
    }
    for (const char *radius : {"covalent_radius", "vdw_radius"}) {
        if (!number(atom.value(radius)) || atom.value(radius).toDouble() < 0)
            return false;
    }
    const QVariant source = atom.value("source_index");
    if (source.isNull())
        return atom.value("atomic_number").toInt() == 1 && atom.value("element").toString() == "H";
    return integer(source) && source.toInt() >= 0;
}

int selectionSize(const QString &mode)
{
    if (mode == "distance") return 2;
    if (mode == "angle") return 3;
    if (mode == "dihedral") return 4;
    return 1;
}

GeometryMeasurements::Point point(const QVariant &atom)
{
    const QVariantMap map = atom.toMap();
    return {map.value("x").toDouble(), map.value("y").toDouble(), map.value("z").toDouble()};
}

bool validEnergies(const QVariantMap &data)
{
    const QVariant initial = data.value("initial_energy");
    const QVariant final = data.value("final_energy");
    const QVariant delta = data.value("energy_delta");
    for (const QVariant &energy : {initial, final, delta}) {
        if (!energy.isNull() && !number(energy))
            return false;
    }
    if (initial.isNull() && final.isNull() && delta.isNull())
        return true;
    const QString field = data.value("force_field").toString();
    if ((field != "MMFF94" && field != "UFF") || data.value("energy_units").toString() != "kcal/mol")
        return false;
    if (final.isNull())
        return delta.isNull();
    if (initial.isNull() || delta.isNull())
        return false;
    const double expected = final.toDouble() - initial.toDouble();
    const double tolerance = 1e-9 * std::max({1.0, std::abs(initial.toDouble()), std::abs(final.toDouble())});
    return std::isfinite(expected) && std::abs(delta.toDouble() - expected) <= tolerance;
}
}

QVariantList ConformerModel::atoms() const
{
    return m_data.value(m_initial ? "initial_atoms" : "atoms").toList();
}

bool ConformerModel::load(const QVariantMap &data, const QVariantList &sourceAtoms)
{
    const auto reject = [this](const QString &message) {
        clear();
        return fail(message);
    };
    QVariantList finalAtoms = data.value("atoms").toList();
    QVariantList initialAtoms = data.value("initial_atoms").toList();
    if (data.value("units").toString() != "angstrom" || finalAtoms.isEmpty() || finalAtoms.size() > 200
        || initialAtoms.size() != finalAtoms.size()
        || data.value("bonds").metaType().id() != QMetaType::QVariantList)
        return reject(QStringLiteral("Invalid conformer geometry or coordinate units."));

    QSet<int> sourceIndices;
    QSet<int> editorIds;
    for (const QVariant &entry : sourceAtoms) {
        const QVariant id = entry.toMap().value("id");
        if (!integer(id) || id.toInt() < 0 || editorIds.contains(id.toInt()))
            return reject(QStringLiteral("Invalid source editor atom identities."));
        editorIds.insert(id.toInt());
    }
    for (int index = 0; index < finalAtoms.size(); ++index) {
        QVariantMap final = finalAtoms[index].toMap();
        QVariantMap initial = initialAtoms[index].toMap();
        if (!validAtom(final, index) || !validAtom(initial, index))
            return reject(QStringLiteral("Invalid conformer atom coordinates or metadata."));
        for (const char *field : {"id", "source_index", "element", "atomic_number", "formal_charge",
                                  "covalent_radius", "vdw_radius"}) {
            if (final.value(field) != initial.value(field))
                return reject(QStringLiteral("Initial and final atom identities do not match."));
        }
        QVariant editorId;
        const QVariant source = final.value("source_index");
        if (!source.isNull()) {
            const int sourceIndex = source.toInt();
            if (sourceIndices.contains(sourceIndex) || sourceIndex >= finalAtoms.size())
                return reject(QStringLiteral("Invalid or repeated source atom index."));
            sourceIndices.insert(sourceIndex);
            if (!sourceAtoms.isEmpty()) {
                if (sourceIndex >= sourceAtoms.size())
                    return reject(QStringLiteral("Conformer does not match the source editor structure."));
                const QVariantMap editor = sourceAtoms[sourceIndex].toMap();
                if ((editor.contains("element") && editor.value("element") != final.value("element"))
                    || (editor.contains("charge") && (!integer(editor.value("charge"))
                        || editor.value("charge").toInt() != final.value("formal_charge").toInt())))
                    return reject(QStringLiteral("Conformer atom identity differs from the source structure."));
                editorId = editor.value("id");
            }
        }
        final["editor_id"] = editorId;
        initial["editor_id"] = editorId;
        finalAtoms[index] = final;
        initialAtoms[index] = initial;
    }
    if (sourceIndices.isEmpty() || (!sourceAtoms.isEmpty() && sourceIndices.size() != sourceAtoms.size()))
        return reject(QStringLiteral("Conformer source atom mapping is incomplete."));
    for (int index = 0; index < sourceIndices.size(); ++index) {
        if (!sourceIndices.contains(index))
            return reject(QStringLiteral("Conformer source atom indices are not contiguous."));
    }

    QSet<QString> endpoints;
    for (const QVariant &entry : data.value("bonds").toList()) {
        const QVariantMap bond = entry.toMap();
        const QVariant from = bond.value("from"), to = bond.value("to"), order = bond.value("order");
        if (!integer(from) || !integer(to) || from.toInt() < 0 || to.toInt() < 0
            || from.toInt() >= finalAtoms.size() || to.toInt() >= finalAtoms.size() || from == to
            || !number(order) || order.toDouble() <= 0)
            return reject(QStringLiteral("Invalid conformer bond endpoints or order."));
        const QString key = QString::number(qMin(from.toInt(), to.toInt())) + ":"
                            + QString::number(qMax(from.toInt(), to.toInt()));
        if (endpoints.contains(key))
            return reject(QStringLiteral("Conformer contains duplicate bonds."));
        endpoints.insert(key);
    }
    if (!validEnergies(data))
        return reject(QStringLiteral("Conformer energies do not form a consistent same-force-field comparison."));

    m_data = data;
    m_data["atoms"] = finalAtoms;
    m_data["initial_atoms"] = initialAtoms;
    m_initial = false;
    m_selection.clear();
    m_error.clear();
    emit dataChanged();
    emit geometryChanged();
    emit selectionChanged();
    emit errorChanged();
    return true;
}

void ConformerModel::clear()
{
    m_data.clear();
    m_selection.clear();
    m_initial = false;
    m_error.clear();
    emit dataChanged();
    emit geometryChanged();
    emit selectionChanged();
    emit errorChanged();
}

void ConformerModel::setInitialGeometry(bool initial)
{
    if (!valid() || initial == m_initial)
        return;
    m_initial = initial;
    emit geometryChanged();
    emit selectionChanged();
}

void ConformerModel::setMeasurementMode(const QString &mode)
{
    if (mode == m_mode || (mode != "inspect" && mode != "distance" && mode != "angle" && mode != "dihedral"))
        return;
    m_mode = mode;
    m_selection.clear();
    emit selectionChanged();
}

void ConformerModel::selectAtom(int index)
{
    if (index < 0 || index >= atoms().size())
        return;
    const qsizetype selected = m_selection.indexOf(index);
    if (selected >= 0) {
        m_selection.removeAt(selected);
    } else {
        if (m_selection.size() >= selectionSize(m_mode))
            m_selection.clear();
        m_selection.append(index);
    }
    emit selectionChanged();
}

void ConformerModel::clearSelection()
{
    if (m_selection.isEmpty())
        return;
    m_selection.clear();
    emit selectionChanged();
}

QString ConformerModel::selectionText() const
{
    const QVariantList activeAtoms = atoms();
    QStringList labels;
    for (const QVariant &selected : m_selection) {
        const int index = selected.toInt();
        const QVariantMap atom = activeAtoms[index].toMap();
        QString label = QString::number(index + 1) + ":" + atom.value("element").toString();
        if (atom.value("source_index").isNull())
            label += QStringLiteral(" (added H)");
        else if (!atom.value("editor_id").isNull())
            label += QStringLiteral(" (2D #%1)").arg(atom.value("editor_id").toInt());
        labels.append(label);
    }
    return labels.join(QStringLiteral(" \u2192 "));
}

QVariantMap ConformerModel::measurement() const
{
    if (!valid() || m_mode == "inspect")
        return {{"valid", false}, {"error", QString()}};
    if (m_selection.size() != selectionSize(m_mode))
        return {{"valid", false}, {"error", QStringLiteral("Select %1 atoms in order.").arg(selectionSize(m_mode))}};
    const QVariantList activeAtoms = atoms();
    const auto selectedPoint = [&](int index) { return point(activeAtoms[m_selection[index].toInt()]); };
    GeometryMeasurements::Result result;
    if (m_mode == "distance")
        result = GeometryMeasurements::distance(selectedPoint(0), selectedPoint(1));
    else if (m_mode == "angle")
        result = GeometryMeasurements::angle(selectedPoint(0), selectedPoint(1), selectedPoint(2));
    else
        result = GeometryMeasurements::dihedral(selectedPoint(0), selectedPoint(1), selectedPoint(2), selectedPoint(3));
    return {{"valid", result.valid}, {"value", result.valid ? QVariant(result.value) : QVariant()},
            {"unit", result.unit}, {"error", result.error}};
}

QString ConformerModel::measurementText() const
{
    if (m_mode == "inspect") {
        if (m_selection.isEmpty())
            return QStringLiteral("Select an atom to inspect.");
        const auto selected = point(atoms()[m_selection.first().toInt()]);
        return QStringLiteral("(%1, %2, %3) \u00c5").arg(selected.x, 0, 'f', 4)
               .arg(selected.y, 0, 'f', 4).arg(selected.z, 0, 'f', 4);
    }
    const QVariantMap result = measurement();
    if (!result.value("valid").toBool())
        return result.value("error").toString();
    return QString::number(result.value("value").toDouble(), 'f', 3) + " " + result.value("unit").toString();
}

bool ConformerModel::exportFile(const QUrl &url, const QString &format, bool overwrite)
{
    if (!valid() || !url.isLocalFile() || url.toLocalFile().isEmpty() || (format != "sdf" && format != "xyz"))
        return fail(QStringLiteral("Choose a local SDF or XYZ file and a valid conformer."));
    if (!overwrite && QFileInfo::exists(url.toLocalFile()))
        return fail(QStringLiteral("The file already exists. Confirm overwrite before saving."));
    const QVariant exported = m_data.value((m_initial ? QStringLiteral("initial_") : QString()) + format);
    if (exported.metaType().id() != QMetaType::QString || exported.toString().trimmed().isEmpty())
        return fail(QStringLiteral("The selected geometry has no export data."));
    QSaveFile file(url.toLocalFile());
    const QByteArray contents = exported.toString().toUtf8();
    if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size() || !file.commit())
        return fail(QStringLiteral("Could not save the geometry file: %1").arg(file.errorString()));
    if (!m_error.isEmpty()) {
        m_error.clear();
        emit errorChanged();
    }
    return true;
}

bool ConformerModel::fail(const QString &message)
{
    if (message != m_error) {
        m_error = message;
        emit errorChanged();
    }
    return false;
}
