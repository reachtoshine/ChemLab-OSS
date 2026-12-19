#include "ElementCatalog.h"
#include "MoleculeEditorModel.h"

#include <QLineF>
#include <QJsonArray>
#include <QJsonObject>
#include <QFile>
#include <QSaveFile>
#include <QPair>
#include <QSet>
#include <QStringList>
#include <QVariant>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <limits>

namespace {
QVariant mapOrInvalid(const QVariantMap &map)
{
    return map.isEmpty() ? QVariant() : QVariant(map);
}
} // namespace

MoleculeEditorModel::MoleculeEditorModel(QObject *parent)
    : QObject(parent)
{
}

int MoleculeEditorModel::atomCount() const { return m_atoms.size(); }
int MoleculeEditorModel::bondCount() const { return m_bonds.size(); }
bool MoleculeEditorModel::isEmpty() const { return m_atoms.isEmpty(); }
QString MoleculeEditorModel::errorString() const { return m_errorString; }
bool MoleculeEditorModel::canUndo() const { return !m_undo.isEmpty(); }
bool MoleculeEditorModel::canRedo() const { return !m_redo.isEmpty(); }
bool MoleculeEditorModel::dirty() const { return toMolblock() != m_savedMolblock; }
QString MoleculeEditorModel::filePath() const { return m_filePath; }

bool MoleculeEditorModel::saveFile(const QUrl &url)
{
    if (!url.isLocalFile() || isEmpty()) {
        setErrorString("Choose a local .mol file and a non-empty structure.");
        return false;
    }
    QSaveFile file(url.toLocalFile());
    const QByteArray contents = toMolblock().toUtf8();
    if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size() || !file.commit()) {
        setErrorString("Could not save the Molfile.");
        return false;
    }
    m_filePath = url.toLocalFile();
    m_savedMolblock = toMolblock();
    setErrorString({});
    emit documentChanged();
    return true;
}

bool MoleculeEditorModel::saveCurrent()
{
    return saveFile(QUrl::fromLocalFile(m_filePath));
}

bool MoleculeEditorModel::openFile(const QUrl &url)
{
    if (!url.isLocalFile()) {
        setErrorString("Choose a local .mol file.");
        return false;
    }
    QFile file(url.toLocalFile());
    if (!file.open(QIODevice::ReadOnly) || file.size() > 2 * 1024 * 1024) {
        setErrorString("Could not read the Molfile.");
        return false;
    }
    const QString contents = QString::fromUtf8(file.readAll());
    if (!loadMolblock(contents, false))
        return false;
    m_filePath = url.toLocalFile();
    m_savedMolblock = toMolblock();
    emit documentChanged();
    return true;
}

void MoleculeEditorModel::newDocument()
{
    clear();
    m_filePath.clear();
    m_savedMolblock.clear();
    m_undo.clear();
    m_redo.clear();
    setErrorString({});
    emit historyChanged();
    emit documentChanged();
}

MoleculeEditorModel::Snapshot MoleculeEditorModel::snapshot() const
{
    return {m_atoms, m_bonds, m_nextAtomId, m_nextBondId};
}

static const ElementCatalog::Entry *findElement(const QString &symbol)
{
    for (const auto &entry : ElementCatalog::entries)
        if (symbol.compare(QLatin1String(entry.symbol), Qt::CaseInsensitive) == 0)
            return &entry;
    return nullptr;
}

QVariantMap MoleculeEditorModel::projectGraph() const
{
    QVariantList edges;
    for (const Bond &edge : m_bonds)
        edges.append(QVariantMap{{"id",edge.id}, {"from",m_atoms[edge.fromIndex].id},
                                 {"to",m_atoms[edge.toIndex].id}, {"order",edge.order},
                                 {"stereo",edge.stereo}});
    return {{"atoms", atoms()}, {"bonds", edges}, {"next_atom_id", m_nextAtomId},
            {"next_bond_id", m_nextBondId}};
}

QVariantMap MoleculeEditorModel::cleanupSnapshot(bool selectedOnly, const QVariantList &selectedAtomIds)
{
    if (isEmpty() || m_editDepth) {
        setErrorString(QStringLiteral("원자 그리기나 이동을 마친 뒤 정리할 구조를 선택하세요."));
        return {};
    }
    QSet<int> selected;
    QVariantList ids;
    if (selectedOnly) {
        for (const QVariant &value : selectedAtomIds) {
            const int id = QJsonValue::fromVariant(value).toInt(-1);
            if (indexOfAtom(id) < 0 || selected.contains(id)) {
                setErrorString(QStringLiteral("선택한 원자가 변경되었습니다. 영역을 다시 선택하세요."));
                return {};
            }
            selected.insert(id);
            ids.append(id);
        }
        if (ids.isEmpty()) {
            setErrorString(QStringLiteral("정리할 원자를 먼저 선택하세요."));
            return {};
        }
    }
    setErrorString({});
    return {{"revision", m_revision}, {"graph", projectGraph()}, {"molblock", toMolblock()},
            {"selected_only", selectedOnly}, {"selected_atom_ids", ids}};
}

bool MoleculeEditorModel::applyCleanup(const QVariantMap &request, const QVariantMap &result)
{
    if (m_editDepth || request.value("revision").toLongLong() != m_revision
        || QJsonObject::fromVariantMap(request.value("graph").toMap()) != QJsonObject::fromVariantMap(projectGraph())) {
        setErrorString(QStringLiteral("정리 요청 이후 구조가 변경되어 결과를 적용하지 않았습니다."));
        return false;
    }
    auto reject = [this]() {
        setErrorString(QStringLiteral("원자 위치 또는 결합 입체 표시를 검증할 수 없어 정리를 적용하지 않았습니다."));
        return false;
    };
    const QJsonObject input = QJsonObject::fromVariantMap(request);
    const bool selectedOnly = input.value("selected_only").toBool();
    if (!input.value("selected_only").isBool() || !input.value("selected_atom_ids").isArray())
        return reject();
    QSet<int> selected;
    for (const auto &item : input.value("selected_atom_ids").toArray()) {
        const int id = item.toInt(-1);
        if (indexOfAtom(id) < 0 || selected.contains(id)) return reject();
        selected.insert(id);
    }
    if ((selectedOnly && selected.isEmpty()) || (!selectedOnly && !selected.isEmpty())) return reject();

    const auto output = QJsonObject::fromVariantMap(result);
    const auto positions = output.value("atoms").toArray();
    const auto wedges = output.value("bonds").toArray();
    if (!output.value("atoms").isArray() || !output.value("bonds").isArray()
        || isEmpty() || positions.size() != atomCount() || wedges.size() != bondCount())
        return reject();
    Snapshot before = snapshot();
    Snapshot next = before;
    for (int i = 0; i < positions.size(); ++i) {
        const auto row = positions.at(i).toObject();
        Atom &a = next.atoms[i];
        const auto x = row.value("x"), y = row.value("y");
        if (row.value("id").toInt(-1) != a.id || !x.isDouble() || !y.isDouble()
            || !std::isfinite(x.toDouble()) || !std::isfinite(y.toDouble())
            || formatDouble(x.toDouble()).size() > 10 || formatDouble(y.toDouble()).size() > 10
            || (selectedOnly && !selected.contains(a.id) && (x.toDouble() != a.x || y.toDouble() != a.y)))
            return reject();
        a.x = x.toDouble();
        a.y = y.toDouble();
    }
    for (int i = 0; i < wedges.size(); ++i) {
        const auto row = wedges.at(i).toObject();
        Bond &b = next.bonds[i];
        const int stereo = row.value("stereo").toInt(-1);
        if (row.value("id").toInt(-1) != b.id || (stereo != 0 && stereo != 1 && stereo != 6)
            || ((b.stereo == 0) != (stereo == 0))
            || (selectedOnly && !selected.contains(m_atoms[b.fromIndex].id)
                && !selected.contains(m_atoms[b.toIndex].id) && stereo != b.stereo))
            return reject();
        b.stereo = stereo;
    }
    setErrorString({});
    if (sameGraph(next)) return true;
    m_atoms = next.atoms;
    m_bonds = next.bonds;
    before.depictionOnly = true;
    recordChange(before);
    notifyStructureChanged(true);
    return true;
}

QVariantMap MoleculeEditorModel::participantFromMolblock(const QString &molblock) const
{
    MoleculeEditorModel parsed;
    if (!parsed.loadFromMolblock(molblock) || parsed.isEmpty())
        return {};
    return {{"coefficient", 1}, {"graph", parsed.projectGraph()}, {"molblock", parsed.toMolblock()}};
}

QVariantMap MoleculeEditorModel::participantWithMaps(const QVariantMap &participant, const QVariantList &maps) const
{
    auto graph = participant.value("graph").toMap();
    auto atoms = graph.value("atoms").toList();
    if (atoms.isEmpty() || maps.size() != atoms.size())
        return {};
    QSet<int> used;
    for (qsizetype i = 0; i < atoms.size(); ++i) {
        auto atom = atoms.at(i).toMap();
        const int label = QJsonValue::fromVariant(maps.at(i)).toInt(-1);
        const int existing = atom.value("atomMap", 0).toInt();
        if (label < 0 || label > 999 || (label && used.contains(label)) || (existing && existing != label))
            return {};
        if (label) {
            atom.insert("atomMap", label);
            used.insert(label);
        }
        atoms[i] = atom;
    }
    graph.insert("atoms", atoms);
    MoleculeEditorModel mapped;
    if (!mapped.restoreProjectGraph(graph))
        return {};
    auto copy = participant;
    copy.insert("graph", mapped.projectGraph());
    copy.insert("molblock", mapped.toMolblock());
    return copy;
}

bool MoleculeEditorModel::restoreProjectGraph(const QVariantMap &graph)
{
    const QJsonObject data = QJsonObject::fromVariantMap(graph);
    const auto nodes = data.value("atoms").toArray(), edges = data.value("bonds").toArray();
    auto reject = [this](const QString &why) { setErrorString(why); return false; };
    if (!data.value("atoms").isArray() || !data.value("bonds").isArray()
        || nodes.size() > 999 || edges.size() > 999)
        return reject("Invalid project atom or bond array (limit 999 each).");
    Snapshot next{{}, {}, data.value("next_atom_id").toInt(-1), data.value("next_bond_id").toInt(-1)};
    // Leave ample room for continued editing after opening an untrusted file.
    if (next.nextAtomId < 1 || next.nextBondId < 1 || next.nextAtomId > 1000000000 || next.nextBondId > 1000000000)
        return reject("Invalid next project atom or bond identifier.");
    QHash<int,int> indices;
    QSet<int> bondIds;
    QSet<QPair<int,int>> endpoints;
    for (const auto &node : nodes) {
        const auto a = node.toObject();
        const int id = a.value("id").toInt(-1), charge = a.value("charge").toInt(-100);
        const int isotope = a.contains("isotope") ? a.value("isotope").toInt(-1) : 0;
        const int atomMap = a.contains("atomMap") ? a.value("atomMap").toInt(-1) : 0;
        const QString symbol = a.value("element").toString();
        const auto x = a.value("x"), y = a.value("y");
        if (id < 1 || id >= next.nextAtomId || indices.contains(id) || symbol.isEmpty()
            || normalizedElement(symbol) != symbol || charge < -4 || charge > 4
            || isotope < 0 || isotope > 999 || atomMap < 0 || atomMap > 999
            || !x.isDouble() || !y.isDouble() || !std::isfinite(x.toDouble()) || !std::isfinite(y.toDouble())
            || formatDouble(x.toDouble()).size() > 10 || formatDouble(y.toDouble()).size() > 10)
            return reject("Invalid project atom identity, charge, isotope, map or drawing coordinates.");
        indices.insert(id,next.atoms.size());
        next.atoms.append({id,symbol,x.toDouble(),y.toDouble(),charge,isotope,atomMap});
    }
    for (const auto &edge : edges) {
        const auto b = edge.toObject();
        const int id = b.value("id").toInt(-1), from = b.value("from").toInt(-1), to = b.value("to").toInt(-1);
        const int order = b.value("order").toInt(-1), stereo = b.value("stereo").toInt(-1);
        const QPair<int,int> pair{qMin(from,to),qMax(from,to)};
        if (id < 1 || id >= next.nextBondId || bondIds.contains(id) || endpoints.contains(pair)
            || !indices.contains(from) || !indices.contains(to) || from == to || order < 1 || order > 3
            || (stereo != 0 && (order != 1 || (stereo != 1 && stereo != 6))))
            return reject("Invalid project bond identifier, endpoints, order or stereo.");
        bondIds.insert(id);
        endpoints.insert(pair);
        next.bonds.append({id,indices[from],indices[to],order,stereo});
    }
    m_editDepth = 0;
    m_undo.clear();
    m_redo.clear();
    m_filePath.clear();
    setErrorString({});
    restore(next);
    m_savedMolblock = toMolblock();
    emit documentChanged();
    return true;
}

bool MoleculeEditorModel::sameGraph(const Snapshot &state) const
{
    if (m_atoms.size() != state.atoms.size() || m_bonds.size() != state.bonds.size())
        return false;
    for (int i = 0; i < m_atoms.size(); ++i) {
        const Atom &a = m_atoms.at(i), &b = state.atoms.at(i);
        if (a.id != b.id || a.element != b.element || a.x != b.x || a.y != b.y || a.charge != b.charge
            || a.isotope != b.isotope || a.atomMap != b.atomMap)
            return false;
    }
    for (int i = 0; i < m_bonds.size(); ++i) {
        const Bond &a = m_bonds.at(i), &b = state.bonds.at(i);
        if (a.id != b.id || a.fromIndex != b.fromIndex || a.toIndex != b.toIndex || a.order != b.order || a.stereo != b.stereo)
            return false;
    }
    return true;
}

void MoleculeEditorModel::recordChange(const Snapshot &before)
{
    if (m_editDepth || sameGraph(before))
        return;
    m_undo.append(before);
    if (m_undo.size() > kHistoryLimit)
        m_undo.removeFirst();
    m_redo.clear();
    emit historyChanged();
    emit documentChanged();
}

void MoleculeEditorModel::restore(const Snapshot &state)
{
    m_atoms = state.atoms;
    m_bonds = state.bonds;
    m_nextAtomId = state.nextAtomId;
    m_nextBondId = state.nextBondId;
    notifyStructureChanged(state.depictionOnly);
    emit historyChanged();
    emit documentChanged();
}

void MoleculeEditorModel::notifyStructureChanged(bool depictionOnly)
{
    ++m_revision;
    m_depictionOnlyChange = depictionOnly;
    emit structureChanged();
}

void MoleculeEditorModel::beginEdit()
{
    if (m_editDepth++ == 0)
        m_editStart = snapshot();
}

void MoleculeEditorModel::endEdit()
{
    if (m_editDepth == 0)
        return;
    if (--m_editDepth == 0)
        recordChange(m_editStart);
}

bool MoleculeEditorModel::undo()
{
    if (m_editDepth || m_undo.isEmpty())
        return false;
    const Snapshot state = m_undo.takeLast();
    auto current = snapshot();
    current.depictionOnly = state.depictionOnly;
    m_redo.append(current);
    restore(state);
    return true;
}

bool MoleculeEditorModel::redo()
{
    if (m_editDepth || m_redo.isEmpty())
        return false;
    const Snapshot state = m_redo.takeLast();
    auto current = snapshot();
    current.depictionOnly = state.depictionOnly;
    m_undo.append(current);
    restore(state);
    return true;
}

QVariantList MoleculeEditorModel::atoms() const
{
    QVariantList list;
    list.reserve(m_atoms.size());
    for (const Atom &atom : m_atoms) {
        QVariantMap row{
            {"id", atom.id},
            {"element", atom.element},
            {"x", atom.x},
            {"y", atom.y},
            {"charge", atom.charge},
        };
        if (atom.isotope) row.insert("isotope", atom.isotope);
        if (atom.atomMap) row.insert("atomMap", atom.atomMap);
        list.append(row);
    }
    return list;
}

QVariantList MoleculeEditorModel::bonds() const
{
    QVariantList list;
    list.reserve(m_bonds.size());
    for (const Bond &bond : m_bonds) {
        const Atom &from = m_atoms.at(bond.fromIndex);
        const Atom &to = m_atoms.at(bond.toIndex);
        list.append(QVariantMap{
            {"id", bond.id},
            {"from", from.id},
            {"to", to.id},
            {"order", bond.order},
            {"stereo", bond.stereo},
            {"x1", from.x},
            {"y1", from.y},
            {"x2", to.x},
            {"y2", to.y},
        });
    }
    return list;
}

QVariant MoleculeEditorModel::atomAt(double x, double y, double tolerance) const
{
    const double radius = std::max(tolerance, 10.0);
    int bestIndex = -1;
    double bestDistance = 0.0;
    for (int i = 0; i < m_atoms.size(); ++i) {
        const double dx = m_atoms.at(i).x - x;
        const double dy = m_atoms.at(i).y - y;
        const double distance = std::sqrt(dx * dx + dy * dy);
        if (distance <= radius && (bestIndex < 0 || distance < bestDistance)) {
            bestIndex = i;
            bestDistance = distance;
        }
    }
    if (bestIndex < 0) {
        return QVariant();
    }
    const Atom &atom = m_atoms.at(bestIndex);
    return QVariantMap{
        {"id", atom.id},
        {"index", bestIndex},
        {"element", atom.element},
        {"x", atom.x},
        {"y", atom.y},
        {"charge", atom.charge}, {"isotope", atom.isotope}, {"atomMap", atom.atomMap},
    };
}

QVariant MoleculeEditorModel::bondAt(double x, double y, double tolerance) const
{
    int bestIndex = -1;
    double bestDistance = 0.0;
    for (int i = 0; i < m_bonds.size(); ++i) {
        const Bond &bond = m_bonds.at(i);
        const QPointF &a = QPointF(m_atoms.at(bond.fromIndex).x, m_atoms.at(bond.fromIndex).y);
        const QPointF &b = QPointF(m_atoms.at(bond.toIndex).x, m_atoms.at(bond.toIndex).y);
        const QPointF target(x, y);
        const QPointF segment = b - a;
        const double lengthSquared = QPointF::dotProduct(segment, segment);
        double t = 0.0;
        if (lengthSquared > 0.0) {
            t = QPointF::dotProduct(target - a, segment) / lengthSquared;
            t = std::clamp(t, 0.0, 1.0);
        }
        const QPointF projection = a + t * segment;
        const double distance = QLineF(projection, target).length();
        if (distance <= tolerance && (bestIndex < 0 || distance < bestDistance)) {
            bestIndex = i;
            bestDistance = distance;
        }
    }
    if (bestIndex < 0) {
        return QVariant();
    }
    const Bond &bond = m_bonds.at(bestIndex);
    return QVariantMap{
        {"id", bond.id},
        {"index", bestIndex},
        {"from", m_atoms.at(bond.fromIndex).id},
        {"to", m_atoms.at(bond.toIndex).id},
        {"order", bond.order},
        {"stereo", bond.stereo},
    };
}

QVariant MoleculeEditorModel::atomById(int id) const
{
    const int index = indexOfAtom(id);
    if (index < 0) {
        return QVariant();
    }
    const Atom &atom = m_atoms.at(index);
    return QVariantMap{
        {"id", atom.id},
        {"index", index},
        {"element", atom.element},
        {"x", atom.x},
        {"y", atom.y},
        {"charge", atom.charge}, {"isotope", atom.isotope}, {"atomMap", atom.atomMap},
    };
}

QVariant MoleculeEditorModel::bondById(int id) const
{
    const int index = indexOfBond(id);
    if (index < 0) {
        return QVariant();
    }
    const Bond &bond = m_bonds.at(index);
    return QVariantMap{
        {"id", bond.id},
        {"index", index},
        {"from", m_atoms.at(bond.fromIndex).id},
        {"to", m_atoms.at(bond.toIndex).id},
        {"order", bond.order},
        {"stereo", bond.stereo},
    };
}

int MoleculeEditorModel::addAtom(const QString &element, double x, double y, int charge)
{
    const QString normalized = normalizedElement(element);
    if (normalized.isEmpty() || m_atoms.size() >= 999 || !std::isfinite(x) || !std::isfinite(y)) {
        return -1;
    }
    const Snapshot before = snapshot();
    Atom atom;
    atom.id = m_nextAtomId++;
    atom.element = normalized;
    atom.x = std::clamp(x, -2000.0, 2000.0);
    atom.y = std::clamp(y, -2000.0, 2000.0);
    atom.charge = std::clamp(charge, -4, 4);
    m_atoms.append(atom);
    recordChange(before);
    notifyStructureChanged();
    return atom.id;
}

bool MoleculeEditorModel::setAtomElement(int atomId, const QString &element)
{
    const QString normalized = normalizedElement(element);
    if (normalized.isEmpty()) {
        return false;
    }
    const int index = indexOfAtom(atomId);
    if (index < 0) {
        return false;
    }
    if (m_atoms[index].element == normalized) {
        return true;
    }
    const Snapshot before = snapshot();
    m_atoms[index].element = normalized;
    m_atoms[index].isotope = 0;
    recordChange(before);
    notifyStructureChanged();
    return true;
}

bool MoleculeEditorModel::setAtomMap(int atomId, int atomMap)
{
    const int index = indexOfAtom(atomId);
    if (index < 0 || atomMap < 0 || atomMap > 999)
        return false;
    if (m_atoms[index].atomMap != atomMap) {
        const Snapshot before = snapshot();
        m_atoms[index].atomMap = atomMap;
        recordChange(before);
        notifyStructureChanged();
    }
    return true;
}

bool MoleculeEditorModel::setAtomCharge(int atomId, int charge)
{
    const int index = indexOfAtom(atomId);
    if (index < 0) {
        return false;
    }
    const int clamped = std::clamp(charge, -4, 4);
    if (m_atoms[index].charge == clamped) {
        return true;
    }
    const Snapshot before = snapshot();
    m_atoms[index].charge = clamped;
    recordChange(before);
    notifyStructureChanged();
    return true;
}

bool MoleculeEditorModel::moveAtom(int atomId, double x, double y)
{
    if (!std::isfinite(x) || !std::isfinite(y))
        return false;
    const int index = indexOfAtom(atomId);
    if (index < 0) {
        return false;
    }
    const double clampedX = std::clamp(x, -2000.0, 2000.0);
    const double clampedY = std::clamp(y, -2000.0, 2000.0);
    if (m_atoms.at(index).x == clampedX && m_atoms.at(index).y == clampedY) {
        return true;
    }
    const Snapshot before = snapshot();
    Atom &atom = m_atoms[index];
    atom.x = clampedX;
    atom.y = clampedY;
    recordChange(before);
    notifyStructureChanged();
    return true;
}

bool MoleculeEditorModel::removeAtom(int atomId)
{
    const int index = indexOfAtom(atomId);
    if (index < 0) {
        return false;
    }
    const Snapshot before = snapshot();
    for (int i = m_bonds.size() - 1; i >= 0; --i) {
        if (m_bonds.at(i).fromIndex == index || m_bonds.at(i).toIndex == index) {
            m_bonds.removeAt(i);
        }
    }
    m_atoms.removeAt(index);
    for (Bond &bond : m_bonds) {
        if (bond.fromIndex > index) {
            --bond.fromIndex;
        }
        if (bond.toIndex > index) {
            --bond.toIndex;
        }
    }
    recordChange(before);
    notifyStructureChanged();
    return true;
}

int MoleculeEditorModel::connectAtoms(int fromAtomId, int toAtomId, int order)
{
    const int fromIndex = indexOfAtom(fromAtomId);
    const int toIndex = indexOfAtom(toAtomId);
    if (fromIndex < 0 || toIndex < 0 || fromIndex == toIndex) {
        return -1;
    }
    const int clampedOrder = std::clamp(order, 1, 3);

    const int existing = bondBetween(fromIndex, toIndex);
    if (existing >= 0) {
        setBondOrder(m_bonds.at(existing).id, clampedOrder);
        return m_bonds.at(existing).id;
    }
    if (m_bonds.size() >= 999) {
        return -1;
    }
    const Snapshot before = snapshot();
    Bond bond;
    bond.id = m_nextBondId++;
    bond.fromIndex = fromIndex;
    bond.toIndex = toIndex;
    bond.order = clampedOrder;
    bond.stereo = 0;
    m_bonds.append(bond);
    recordChange(before);
    notifyStructureChanged();
    return bond.id;
}

bool MoleculeEditorModel::setBondOrder(int bondId, int order)
{
    const int index = indexOfBond(bondId);
    if (index < 0) {
        return false;
    }
    const int clampedOrder = std::clamp(order, 1, 3);
    if (m_bonds.at(index).order == clampedOrder) {
        return true;
    }
    const Snapshot before = snapshot();
    Bond &bond = m_bonds[index];
    bond.order = clampedOrder;
    if (bond.order != 1) {
        bond.stereo = 0; // Wedges apply to single bonds only.
    }
    recordChange(before);
    notifyStructureChanged();
    return true;
}

bool MoleculeEditorModel::setBondStereo(int bondId, int stereo)
{
    const int index = indexOfBond(bondId);
    if (index < 0) {
        return false;
    }
    if (stereo != 0 && stereo != 1 && stereo != 6) {
        return false;
    }
    if (m_bonds.at(index).order != 1) {
        return false; // Wedge/hash is only meaningful on single bonds.
    }
    if (m_bonds.at(index).stereo == stereo) {
        return true;
    }
    const Snapshot before = snapshot();
    Bond &bond = m_bonds[index];
    bond.stereo = stereo;
    recordChange(before);
    notifyStructureChanged();
    return true;
}

bool MoleculeEditorModel::removeBond(int bondId)
{
    const int index = indexOfBond(bondId);
    if (index < 0) {
        return false;
    }
    const Snapshot before = snapshot();
    m_bonds.removeAt(index);
    recordChange(before);
    notifyStructureChanged();
    return true;
}

void MoleculeEditorModel::clear()
{
    if (m_atoms.isEmpty() && m_bonds.isEmpty()) {
        return;
    }
    const Snapshot before = snapshot();
    m_atoms.clear();
    m_bonds.clear();
    recordChange(before);
    notifyStructureChanged();
}

bool MoleculeEditorModel::addBenzeneRing(double x, double y, int attachAtomId)
{
    if (!std::isfinite(x) || !std::isfinite(y))
        return false;
    const int attachIndex = attachAtomId >= 0 ? indexOfAtom(attachAtomId) : -1;
    if ((attachAtomId >= 0 && attachIndex < 0)
        || m_atoms.size() + (attachIndex >= 0 ? 5 : 6) > 999
        || m_bonds.size() + 6 > 999) {
        return false;
    }

    const double radius = kDisplayBondLength;
    const double originX = attachIndex >= 0 ? m_atoms.at(attachIndex).x : x;
    const double originY = attachIndex >= 0 ? m_atoms.at(attachIndex).y - radius : y;
    QList<QPair<double, double>> vertices;
    for (int i = 0; i < 6; ++i) {
        const double angle = qDegreesToRadians(90.0 + 60.0 * i);
        vertices.append({originX + radius * std::cos(angle), originY + radius * std::sin(angle)});
    }
    for (int i = attachIndex >= 0 ? 1 : 0; i < vertices.size(); ++i) {
        if (std::abs(vertices.at(i).first) > 2000 || std::abs(vertices.at(i).second) > 2000)
            return false;
        for (const Atom &atom : m_atoms) {
            if (std::hypot(atom.x - vertices.at(i).first, atom.y - vertices.at(i).second) < 16.0)
                return false;
        }
    }

    beginEdit();
    QList<int> atomIds;
    if (attachIndex >= 0) {
        atomIds.append(m_atoms.at(attachIndex).id);
    } else {
        atomIds.append(addAtom("C", vertices.at(0).first, vertices.at(0).second));
    }
    for (int i = 1; i < 6; ++i) {
        atomIds.append(addAtom("C", vertices.at(i).first, vertices.at(i).second));
    }

    const int orders[6] = {1, 2, 1, 2, 1, 2};
    for (int i = 0; i < 6; ++i) {
        const int next = (i + 1) % 6;
        connectAtoms(atomIds.at(i), atomIds.at(next), orders[i]);
    }
    endEdit();
    return true;
}

bool MoleculeEditorModel::fuseBenzeneRing(int bondId, int side)
{
    const int index = indexOfBond(bondId);
    if (index < 0 || (side != -1 && side != 1) || m_atoms.size() + 4 > 999 || m_bonds.size() + 5 > 999)
        return false;
    const Bond &shared = m_bonds.at(index);
    if ((shared.order != 1 && shared.order != 2) || shared.stereo != 0)
        return false;
    const Atom &first = m_atoms.at(shared.fromIndex);
    const Atom &second = m_atoms.at(shared.toIndex);
    const double dx = second.x - first.x, dy = second.y - first.y;
    const double length = std::hypot(dx, dy);
    if (length < 20.0)
        return false;

    QList<QPointF> vertices{{first.x, first.y}, {second.x, second.y}};
    QPointF current(second.x, second.y);
    for (int step = 1; step <= 4; ++step) {
        const double angle = qDegreesToRadians(60.0 * side * step);
        current += QPointF(dx * std::cos(angle) - dy * std::sin(angle),
                           dx * std::sin(angle) + dy * std::cos(angle));
        vertices.append(current);
    }
    for (int i = 2; i < vertices.size(); ++i) {
        if (std::abs(vertices.at(i).x()) > 2000 || std::abs(vertices.at(i).y()) > 2000)
            return false;
        for (int atomIndex = 0; atomIndex < m_atoms.size(); ++atomIndex) {
            const Atom &atom = m_atoms.at(atomIndex);
            if (std::hypot(atom.x - vertices.at(i).x(), atom.y - vertices.at(i).y()) < 16.0)
                return false;
        }
    }

    const int firstId = first.id, secondId = second.id;
    const int firstOrder = shared.order;
    beginEdit();
    QList<int> ids{firstId, secondId};
    for (int i = 2; i < vertices.size(); ++i)
        ids.append(addAtom("C", vertices.at(i).x(), vertices.at(i).y()));
    for (int i = 1; i < 6; ++i)
        connectAtoms(ids.at(i), ids.at((i + 1) % 6), (i % 2) == 1 ? 3 - firstOrder : firstOrder);
    endEdit();
    return true;
}

bool MoleculeEditorModel::loadFromMolblock(const QString &molblock)
{
    return loadMolblock(molblock, true);
}

bool MoleculeEditorModel::loadMolblock(const QString &molblock, bool normalize)
{
    setErrorString({});

    const QStringList lines = molblock.split('\n');

    int countsLine = -1;
    for (int i = 0; i < lines.size(); ++i) {
        const QString trimmed = lines.at(i).trimmed();
        if (trimmed.endsWith("V2000")) {
            countsLine = i;
            break;
        }
        if (trimmed.endsWith("V3000")) {
            setErrorString("Only Molfile V2000 structures are supported.");
            return false;
        }
    }
    if (countsLine < 0 || countsLine + 1 >= lines.size()) {
        setErrorString("Molfile is missing a V2000 counts line.");
        return false;
    }

    bool okAtoms = false;
    bool okBonds = false;
    const int atomTotal = lines.at(countsLine).mid(0, 3).trimmed().toInt(&okAtoms);
    const int bondTotal = lines.at(countsLine).mid(3, 3).trimmed().toInt(&okBonds);
    if (!okAtoms || !okBonds || atomTotal < 0 || bondTotal < 0
        || atomTotal > 999 || bondTotal > 999
        || countsLine + 1 + atomTotal + bondTotal >= lines.size() + 1) {
        setErrorString("Molfile counts are invalid or truncated.");
        return false;
    }

    QList<Atom> atoms;
    QList<Bond> bonds;
    atoms.reserve(atomTotal);
    bonds.reserve(bondTotal);

    for (int i = 0; i < atomTotal; ++i) {
        const QString &line = lines.at(countsLine + 1 + i);
        bool okX = false;
        bool okY = false;
        const double x = line.mid(0, 10).trimmed().toDouble(&okX);
        const double y = line.mid(10, 10).trimmed().toDouble(&okY);
        bool okZ = false;
        const double z = line.mid(20, 10).trimmed().toDouble(&okZ);
        const QString element = normalizedElement(line.mid(31, 3).trimmed());
        if (!okX || !okY || !okZ || !std::isfinite(x) || !std::isfinite(y)
            || !std::isfinite(z) || z != 0 || formatDouble(x).size() > 10
            || formatDouble(y).size() > 10 || element.isEmpty()) {
            setErrorString(QString("Molfile atom line %1 is malformed.").arg(i + 1));
            return false;
        }
        int chargeCode = 0, isotope = 0, atomMap = 0;
        for (int field = 0, offset = 34; offset < line.size(); ++field) {
            const int width = field == 0 ? 2 : 3;
            const QString raw = line.mid(offset, width).trimmed();
            offset += width;
            if (raw.isEmpty()) continue;
            bool ok = false;
            const int value = raw.toInt(&ok);
            if (!ok || (field == 0 && (value < -3 || value > 4))
                || (field == 9 && (value < 0 || value > 999))
                || (field != 0 && field != 1 && field != 9 && value != 0)) {
                setErrorString(QString("Molfile atom line %1 has an unsupported attribute.").arg(i + 1));
                return false;
            }
            if (field == 0 && value) {
                isotope = findElement(element)->referenceMass + value;
                if (isotope <= 0) {
                    setErrorString(QString("Molfile atom line %1 has an invalid isotope mass.").arg(i + 1));
                    return false;
                }
            }
            if (field == 1) chargeCode = value;
            if (field == 9) atomMap = value;
        }
        const int chargeByCode[] = {0, 3, 2, 1, 0, -1, -2, -3};
        if (chargeCode < 0 || chargeCode > 7 || chargeCode == 4) {
            setErrorString(QString("Molfile atom line %1 has an unsupported charge or radical.").arg(i + 1));
            return false;
        }
        Atom atom;
        atom.id = m_nextAtomId + i;
        atom.element = element;
        atom.x = x;
        atom.y = y;
        atom.charge = chargeByCode[chargeCode];
        atom.isotope = isotope;
        atom.atomMap = atomMap;
        atoms.append(atom);
    }

    for (int i = 0; i < bondTotal; ++i) {
        const QString &line = lines.at(countsLine + 1 + atomTotal + i);
        bool okFrom = false;
        bool okTo = false;
        bool okOrder = false;
        const int from = line.mid(0, 3).trimmed().toInt(&okFrom);
        const int to = line.mid(3, 3).trimmed().toInt(&okTo);
        const int order = line.mid(6, 3).trimmed().toInt(&okOrder);
        const QStringList fields = line.mid(9).split(' ', Qt::SkipEmptyParts);
        bool okStereo = true;
        const int stereo = fields.isEmpty() ? 0 : fields.first().toInt(&okStereo);
        if (!okFrom || !okTo || !okOrder || from < 1 || to < 1
            || from > atomTotal || to > atomTotal || from == to || order < 1 || order > 3
            || !okStereo || (stereo != 0 && stereo != 1 && stereo != 6)
            || (stereo != 0 && order != 1)) {
            setErrorString(QString("Molfile bond line %1 is malformed.").arg(i + 1));
            return false;
        }
        for (int field = 1; field < fields.size(); ++field) {
            bool okField = false;
            const int value = fields.at(field).toInt(&okField);
            if (!okField || value != 0) {
                setErrorString(QString("Molfile bond line %1 has an unsupported attribute.").arg(i + 1));
                return false;
            }
        }
        for (const Bond &existing : bonds) {
            if ((existing.fromIndex == from - 1 && existing.toIndex == to - 1)
                || (existing.fromIndex == to - 1 && existing.toIndex == from - 1)) {
                setErrorString(QString("Molfile bond line %1 duplicates an existing bond.").arg(i + 1));
                return false;
            }
        }
        Bond bond;
        bond.id = m_nextBondId + i;
        bond.fromIndex = from - 1;
        bond.toIndex = to - 1;
        bond.order = order;
        bond.stereo = stereo;
        bonds.append(bond);
    }

    bool foundEnd = false;
    bool foundChargeRecord = false;
    QSet<int> chargedIndices, isotopeIndices;
    bool foundIsotopeRecord = false;
    for (int i = countsLine + 1 + atomTotal + bondTotal; i < lines.size(); ++i) {
        const QString trimmed = lines.at(i).trimmed();
        if (trimmed.isEmpty())
            continue;
        if (trimmed == "M  END") {
            foundEnd = true;
            continue;
        }
        const bool isIsotope = trimmed.startsWith("M  ISO");
        if (foundEnd || (!trimmed.startsWith("M  CHG") && !isIsotope)) {
            setErrorString("Molfile contains an unsupported record.");
            return false;
        }
        const QStringList tokens = trimmed.split(' ', Qt::SkipEmptyParts);
        bool okCount = false;
        const int count = tokens.size() >= 3 ? tokens.at(2).toInt(&okCount) : 0;
        if (tokens.size() < 5 || tokens.at(0) != "M" || tokens.at(1) != (isIsotope ? "ISO" : "CHG")
            || !okCount || count < 1 || count > 8 || tokens.size() != 3 + 2 * count) {
            setErrorString("Molfile charge or isotope record is malformed.");
            return false;
        }
        // V2000 property records override all atom-block charge codes.
        if (isIsotope && !foundIsotopeRecord) {
            for (Atom &atom : atoms) atom.isotope = 0;
            foundIsotopeRecord = true;
        }
        if (!isIsotope && !foundChargeRecord) {
            for (Atom &atom : atoms)
                atom.charge = 0;
            foundChargeRecord = true;
        }
        for (int pair = 0; pair < count; ++pair) {
            bool okIndex = false;
            bool okCharge = false;
            const int index = tokens.at(3 + 2 * pair).toInt(&okIndex) - 1;
            const int value = tokens.at(4 + 2 * pair).toInt(&okCharge);
            if (!okIndex || !okCharge || index < 0 || index >= atoms.size()
                || (isIsotope ? (value < 1 || value > 999 || isotopeIndices.contains(index))
                              : (value < -4 || value > 4 || chargedIndices.contains(index)))) {
                setErrorString("Molfile charge or isotope record is malformed.");
                return false;
            }
            if (isIsotope) {
                isotopeIndices.insert(index);
                atoms[index].isotope = value;
            } else {
                chargedIndices.insert(index);
                atoms[index].charge = value;
            }
        }
    }
    if (!foundEnd) {
        setErrorString("Molfile is missing M  END.");
        return false;
    }

    const Snapshot before = snapshot();
    m_nextAtomId += atomTotal;
    m_nextBondId += bondTotal;
    m_atoms = atoms;
    m_bonds = bonds;
    if (normalize)
        normalizeDisplayCoordinates();
    recordChange(before);
    notifyStructureChanged();
    emit documentChanged();
    return true;
}

QString MoleculeEditorModel::toMolblock() const
{
    if (m_atoms.isEmpty()) {
        return {};
    }

    QString block;
    block += "ChemLab editor structure\n";
    block += "  ChemLab\n";
    block += "\n";
    block += formatInt(m_atoms.size(), 3) + formatInt(m_bonds.size(), 3)
        + "  0  0  0  0  0  0  0  0999 V2000\n";

    for (const Atom &atom : m_atoms) {
        block += formatDouble(atom.x) + formatDouble(atom.y) + formatDouble(0.0)
            + ' ' + atom.element.leftJustified(3)
            + " 0  0  0  0  0  0  0  0  0" + formatInt(atom.atomMap, 3) + "  0  0\n";
    }
    for (const Bond &bond : m_bonds) {
        block += formatInt(bond.fromIndex + 1, 3) + formatInt(bond.toIndex + 1, 3)
            + formatInt(bond.order, 3) + formatInt(bond.stereo, 3) + "  0  0  0\n";
    }

    QList<QPair<int, int>> charges;
    for (int i = 0; i < m_atoms.size(); ++i) {
        if (m_atoms.at(i).charge != 0) {
            charges.append({i + 1, m_atoms.at(i).charge});
        }
    }
    for (int start = 0; start < charges.size(); start += 8) {
        const int count = static_cast<int>(std::min<qsizetype>(8, charges.size() - start));
        block += "M  CHG" + formatInt(count, 3);
        for (int i = start; i < start + count; ++i) {
            block += formatInt(charges.at(i).first, 4) + formatInt(charges.at(i).second, 4);
        }
        block += '\n';
    }

    for (int i = 0; i < m_atoms.size(); ++i) {
        if (m_atoms[i].isotope)
            block += "M  ISO  1" + formatInt(i + 1, 4) + formatInt(m_atoms[i].isotope, 4) + '\n';
    }
    block += "M  END\n";
    return block;
}

int MoleculeEditorModel::indexOfAtom(int atomId) const
{
    for (int i = 0; i < m_atoms.size(); ++i) {
        if (m_atoms.at(i).id == atomId) {
            return i;
        }
    }
    return -1;
}

int MoleculeEditorModel::indexOfBond(int bondId) const
{
    for (int i = 0; i < m_bonds.size(); ++i) {
        if (m_bonds.at(i).id == bondId) {
            return i;
        }
    }
    return -1;
}

int MoleculeEditorModel::bondBetween(int fromIndex, int toIndex) const
{
    for (int i = 0; i < m_bonds.size(); ++i) {
        const Bond &bond = m_bonds.at(i);
        if ((bond.fromIndex == fromIndex && bond.toIndex == toIndex)
            || (bond.fromIndex == toIndex && bond.toIndex == fromIndex)) {
            return i;
        }
    }
    return -1;
}

// Rescales imported structures to the editor's display bond length and moves
// them into the positive quadrant so the QML canvas can render 1:1.
void MoleculeEditorModel::normalizeDisplayCoordinates()
{
    if (m_atoms.isEmpty()) {
        return;
    }

    double lengthSum = 0.0;
    int lengthCount = 0;
    for (const Bond &bond : m_bonds) {
        const Atom &from = m_atoms.at(bond.fromIndex);
        const Atom &to = m_atoms.at(bond.toIndex);
        const double dx = from.x - to.x;
        const double dy = from.y - to.y;
        const double length = std::sqrt(dx * dx + dy * dy);
        if (length > 1e-6) {
            lengthSum += length;
            ++lengthCount;
        }
    }
    const double scale = lengthCount > 0 ? kDisplayBondLength / (lengthSum / lengthCount) : 1.0;

    double minX = std::numeric_limits<double>::max();
    double minY = std::numeric_limits<double>::max();
    for (const Atom &atom : m_atoms) {
        minX = std::min(minX, atom.x);
        minY = std::min(minY, atom.y);
    }
    for (Atom &atom : m_atoms) {
        atom.x = (atom.x - minX) * scale + 80.0;
        atom.y = (atom.y - minY) * scale + 80.0;
    }
}

void MoleculeEditorModel::setErrorString(const QString &error)
{
    if (m_errorString == error) {
        return;
    }
    m_errorString = error;
    emit errorChanged();
}

QString MoleculeEditorModel::normalizedElement(const QString &element)
{
    const auto *entry = findElement(element.trimmed());
    return entry ? QString::fromLatin1(entry->symbol) : QString{};
}

QVariantList MoleculeEditorModel::elements() const
{
    QVariantList table;
    for (const auto &e : ElementCatalog::entries)
        table.append(QVariantMap{{"number", e.number}, {"symbol", QString::fromLatin1(e.symbol)},
                                 {"name", QString::fromLatin1(e.name)}, {"korean", QString::fromUtf8(e.korean)},
                                 {"row", e.row}, {"column", e.column}, {"color", QString::fromLatin1(e.color)}});
    return table;
}

QString MoleculeEditorModel::elementColor(const QString &symbol) const
{
    const auto *entry = findElement(symbol);
    return QString::fromLatin1(entry ? entry->color : ElementCatalog::defaultColor);
}

QString MoleculeEditorModel::formatInt(int value, int width)
{
    QString text = QString::number(value);
    if (text.size() > width) {
        return QString(width, '?');
    }
    return text.rightJustified(width);
}

QString MoleculeEditorModel::formatDouble(double value)
{
    return QString::number(value, 'f', 4).rightJustified(10);
}
