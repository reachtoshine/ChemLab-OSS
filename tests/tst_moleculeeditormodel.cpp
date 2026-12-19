#include <QtTest>

#include "MoleculeEditorModel.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QUrl>

#include <cmath>
#include <limits>

class MoleculeEditorModelTest : public QObject {
    Q_OBJECT

private slots:
    void startsEmpty();
    void allElementsAndReplacement();
    void mappedParticipantsLeaveEditorIntact();
    void projectPreservesIdentityStereoAndExactCoordinates();
    void cleanupPreservesIdentityAndFormsOneHistoryStep();
    void cleanupRejectsStaleAndOutOfScopeResultsAtomically();
    void addAtomProducesListEntryAndCounts();
    void connectAtomsCreatesBondsAndPreventsDuplicates();
    void connectAtomsRejectsSelfBonds();
    void bondOrdersAreClampedAndWedgesOnlyApplyToSingleBonds();
    void removeAtomRemovesIncidentBonds();
    void atomAndBondHitTesting();
    void molblockWritesV2000WithCountsChargesAndStereo();
    void molblockRoundTripPreservesStructure();
    void molblockImportNormalizesBondLength();
    void molblockImportRejectsMalformedInput();
    void benzeneRingTemplateBuildsKekuleRing();
    void benzeneRingAttachReusesExistingAtom();
    void elementNamesAreNormalized();
    void displayListsExposeModelData();
    void undoRedoRestoresGraphAndStableIds();
    void compoundEditIsOneHistoryStepAndNoOpsAreIgnored();
    void savedMolfileReopensWithCoordinatesAndAttributes();
    void failedOpenKeepsCurrentDocument();
    void fusedBenzeneReusesSharedBondAndUndoesAtomically();
    void historyIsBoundedAtOneHundredEdits();
    void repeatedSaveOpenTracksDirtyAndUndo();
    void atomBlockChargeCodeSurvivesRoundTrip();
    void malformedOrUnsupportedMolfileKeepsDocument();
    void chargeRecordsOverrideAllAtomBlockCharges();
    void unsupportedCoordinatesKeepDocument_data();
    void unsupportedCoordinatesKeepDocument();
    void nonFiniteEditsKeepGraphAndHistory();
    void ringOutsideCanvasBoundsKeepsGraph();
    void failedSaveKeepsCurrentPathAndDirtyState();
};

void MoleculeEditorModelTest::cleanupPreservesIdentityAndFormsOneHistoryStep()
{
    MoleculeEditorModel model;
    const int carbon = model.addAtom("C", 10.012345678, 13);
    const int oxygen = model.addAtom("O", 24, 17, -1);
    const int bond = model.connectAtoms(carbon, oxygen, 1);
    QVERIFY(model.setAtomMap(carbon, 87));
    auto graph = model.projectGraph();
    auto atoms = graph["atoms"].toList();
    auto first = atoms.first().toMap();
    first["isotope"] = 13;
    atoms.first() = first;
    graph["atoms"] = atoms;
    QVERIFY(model.restoreProjectGraph(graph));
    const auto before = model.projectGraph();
    const auto request = model.cleanupSnapshot(true, {oxygen});
    QVERIFY(!request.isEmpty());
    QVariantList positions{
        QVariantMap{{"id", carbon}, {"x", 10.012345678}, {"y", 13}},
        QVariantMap{{"id", oxygen}, {"x", 80.012345678}, {"y", 13}}
    };
    QVariantMap result{{"atoms", positions},
                       {"bonds", QVariantList{QVariantMap{{"id", bond}, {"stereo", 0}}}}};
    QSignalSpy structureChanges(&model, &MoleculeEditorModel::structureChanged);
    QVERIFY(model.applyCleanup(request, result));
    QCOMPARE(structureChanges.count(), 1);
    QVERIFY(model.depictionOnlyChange());
    QVERIFY(model.dirty());
    QCOMPARE(model.atomById(carbon).toMap()["x"].toDouble(), 10.012345678);
    QCOMPARE(model.atomById(carbon).toMap()["isotope"].toInt(), 13);
    QCOMPARE(model.atomById(carbon).toMap()["atomMap"].toInt(), 87);
    QCOMPARE(model.atomById(oxygen).toMap()["charge"].toInt(), -1);
    QCOMPARE(model.bondById(bond).toMap()["from"].toInt(), carbon);
    const auto after = model.projectGraph();
    QVERIFY(model.applyCleanup(model.cleanupSnapshot(true, {oxygen}), result));
    QCOMPARE(structureChanges.count(), 1);
    QVERIFY(model.undo());
    QVERIFY(model.depictionOnlyChange());
    QCOMPARE(model.projectGraph(), before);
    QVERIFY(!model.dirty());
    QVERIFY(!model.canUndo());
    QVERIFY(model.redo());
    QVERIFY(model.depictionOnlyChange());
    QCOMPARE(model.projectGraph(), after);
    QVERIFY(model.moveAtom(carbon, 55, 45));
    QVERIFY(!model.depictionOnlyChange());
    QVERIFY(model.undo());
    QVERIFY(!model.depictionOnlyChange());
    QVERIFY(model.undo());
    QVERIFY(model.depictionOnlyChange());
}

void MoleculeEditorModelTest::cleanupRejectsStaleAndOutOfScopeResultsAtomically()
{
    MoleculeEditorModel model;
    QVERIFY(model.cleanupSnapshot(false, {}).isEmpty());
    const int a = model.addAtom("C", 1, 2), b = model.addAtom("C", 15, 20);
    const int edge = model.connectAtoms(a, b, 1);
    QVERIFY(model.cleanupSnapshot(true, {}).isEmpty());
    QVERIFY(model.cleanupSnapshot(true, {a, a}).isEmpty());
    QVERIFY(model.cleanupSnapshot(true, {9999}).isEmpty());
    const auto req = model.cleanupSnapshot(true, {b});
    const auto initial = model.projectGraph();
    QVariantList altered{
        QVariantMap{{"id", a}, {"x", 2}, {"y", 2}},
        QVariantMap{{"id", b}, {"x", 55}, {"y", 33}}
    };
    const QVariantList wedges{QVariantMap{{"id", edge}, {"stereo", 0}}};
    QVERIFY(!model.applyCleanup(req, {{"atoms", altered}, {"bonds", wedges}}));
    QCOMPARE(model.projectGraph(), initial);
    altered[0] = QVariantMap{{"id", a}, {"x", 1}, {"y", 2}};
    QVERIFY(!model.applyCleanup(req, {{"atoms", altered}, {"bonds", QVariantList{QVariantMap{{"id",edge},{"stereo",6}}}}}));
    QCOMPARE(model.projectGraph(), initial);
    QVERIFY(model.moveAtom(b, 11, 41));
    QVERIFY(model.undo());
    QCOMPARE(model.projectGraph(), initial);
    QVERIFY(!model.applyCleanup(req, {{"atoms", altered}, {"bonds", wedges}}));
    QVERIFY(model.canRedo());
    QCOMPARE(model.projectGraph(), initial);
    QVERIFY(model.restoreProjectGraph(initial));
    QVERIFY(!model.applyCleanup(req, {{"atoms", altered}, {"bonds", wedges}}));
    QVERIFY(!model.canUndo());
}

void MoleculeEditorModelTest::mappedParticipantsLeaveEditorIntact()
{
    MoleculeEditorModel editor;
    const auto first = editor.addAtom("C", 11.625, 22.5);
    const auto second = editor.addAtom("O", 88.5, 30.75);
    editor.connectAtoms(first, second, 1);
    editor.setAtomMap(first, 17);
    const auto original = editor.projectGraph();
    QVariantMap participant{{"coefficient", 1}, {"graph", original}, {"molblock", editor.toMolblock()}};
    const auto mapped = editor.participantWithMaps(participant, {17, 3});
    QVERIFY(!mapped.isEmpty());
    auto expected = original;
    auto atoms = expected["atoms"].toList();
    auto end = atoms.last().toMap();
    end["atomMap"] = 3;
    atoms.last() = end;
    expected["atoms"] = atoms;
    QCOMPARE(mapped["graph"].toMap(), expected);
    const auto product = editor.participantFromMolblock(mapped["molblock"].toString());
    QVERIFY(!product.isEmpty());
    QCOMPARE(product["graph"].toMap()["atoms"].toList().last().toMap()["atomMap"].toInt(), 3);
    QVERIFY(editor.participantWithMaps(participant, {1, 2}).isEmpty());
    QVERIFY(editor.participantWithMaps(participant, {17, 17}).isEmpty());
    QVERIFY(editor.participantWithMaps(participant, {17, 2.5}).isEmpty());
    QVERIFY(editor.participantFromMolblock("malformed").isEmpty());
    QCOMPARE(editor.projectGraph(), original);
}

void MoleculeEditorModelTest::allElementsAndReplacement()
{
    MoleculeEditorModel model;
    const auto catalog = model.elements();
    QCOMPARE(catalog.size(), 118);
    QSet<QString> symbols;
    for (const auto &entry : catalog) {
        const auto e = entry.toMap();
        const QString symbol = e.value("symbol").toString();
        QVERIFY(!symbols.contains(symbol));
        symbols.insert(symbol);
        QCOMPARE(e.value("number").toInt(), symbols.size());
        QVERIFY(!e.value("korean").toString().isEmpty());
        QVERIFY(model.addAtom(symbol.toLower(), 10, 20) >= 0);
    }
    MoleculeEditorModel reopened;
    QVERIFY(reopened.loadFromMolblock(model.toMolblock()));
    const auto atoms = reopened.atoms();
    for (int i = 0; i < atoms.size(); ++i)
        QCOMPARE(atoms[i].toMap()["element"], catalog[i].toMap()["symbol"]);

    model.newDocument();
    const int fe = model.addAtom("Fe", 100, 160, 2);
    model.connectAtoms(fe, model.addAtom("Cl", 160, 160), 1);
    QVERIFY(model.setAtomMap(fe, 42));
    QString block = model.toMolblock();
    block.replace("M  END", "M  ISO  1   1  57\nM  END");
    QVERIFY(reopened.loadFromMolblock(block));
    const int id = reopened.atoms().first().toMap()["id"].toInt();
    const auto before = reopened.projectGraph();
    const auto importedBlock = reopened.toMolblock();
    QCOMPARE(reopened.atomById(id).toMap()["isotope"].toInt(), 57);
    QVERIFY(reopened.setAtomElement(id, "xE"));
    auto atom = reopened.atomById(id).toMap();
    QCOMPARE(atom["element"].toString(), QString("Xe"));
    QCOMPARE(atom["charge"].toInt(), 2);
    QCOMPARE(atom["atomMap"].toInt(), 42);
    QCOMPARE(atom["isotope"].toInt(), 0);
    QCOMPARE(reopened.projectGraph()["bonds"], before["bonds"]);
    QCOMPARE(atom["x"], before["atoms"].toList().first().toMap()["x"]);
    QCOMPARE(atom["y"], before["atoms"].toList().first().toMap()["y"]);
    auto after = reopened.projectGraph();
    QVERIFY(reopened.undo());
    QCOMPARE(reopened.projectGraph(), before);
    QVERIFY(reopened.redo());
    QCOMPARE(reopened.projectGraph(), after);
    MoleculeEditorModel restored;
    QVERIFY(restored.restoreProjectGraph(before));
    QCOMPARE(restored.toMolblock(), importedBlock);
}

void MoleculeEditorModelTest::startsEmpty()
{
    MoleculeEditorModel model;

    QVERIFY(model.isEmpty());
    QCOMPARE(model.atomCount(), 0);
    QCOMPARE(model.bondCount(), 0);
    QCOMPARE(model.errorString(), QString());
    QVERIFY(model.toMolblock().isEmpty());
}

void MoleculeEditorModelTest::addAtomProducesListEntryAndCounts()
{
    MoleculeEditorModel model;

    const int first = model.addAtom("C", 10.0, 20.0);
    const int second = model.addAtom("oxygen", 30.0, 40.0);

    QVERIFY(first >= 0);
    QCOMPARE(second, -1); // "oxygen" is not a valid element symbol.

    QCOMPARE(model.atomCount(), 1);
    QVERIFY(!model.isEmpty());

    const QVariantList atoms = model.atoms();
    QCOMPARE(atoms.size(), 1);
    const QVariantMap atom = atoms.first().toMap();
    QCOMPARE(atom.value("id").toInt(), first);
    QCOMPARE(atom.value("element").toString(), QStringLiteral("C"));
    QCOMPARE(atom.value("x").toDouble(), 10.0);
    QCOMPARE(atom.value("y").toDouble(), 20.0);
    QCOMPARE(atom.value("charge").toInt(), 0);

    QVERIFY(model.moveAtom(first, 50.0, 60.0));
    QCOMPARE(model.atomById(first).toMap().value("x").toDouble(), 50.0);
}

void MoleculeEditorModelTest::connectAtomsCreatesBondsAndPreventsDuplicates()
{
    MoleculeEditorModel model;
    const int a = model.addAtom("C", 0, 0);
    const int b = model.addAtom("C", 70, 0);
    const int c = model.addAtom("C", 140, 0);

    const int bond = model.connectAtoms(a, b, 1);
    QVERIFY(bond >= 0);
    QCOMPARE(model.bondCount(), 1);

    // Connecting an existing pair updates the order instead of duplicating.
    const int second = model.connectAtoms(b, a, 2);
    QCOMPARE(second, bond);
    QCOMPARE(model.bondCount(), 1);
    QCOMPARE(model.bondById(bond).toMap().value("order").toInt(), 2);

    const int other = model.connectAtoms(b, c, 1);
    QVERIFY(other >= 0);
    QVERIFY(other != bond);
    QCOMPARE(model.bondCount(), 2);

    QVERIFY(model.removeBond(bond));
    QCOMPARE(model.bondCount(), 1);
}

void MoleculeEditorModelTest::connectAtomsRejectsSelfBonds()
{
    MoleculeEditorModel model;
    const int a = model.addAtom("C", 0, 0);

    QCOMPARE(model.connectAtoms(a, a, 1), -1);
    QCOMPARE(model.bondCount(), 0);
}

void MoleculeEditorModelTest::bondOrdersAreClampedAndWedgesOnlyApplyToSingleBonds()
{
    MoleculeEditorModel model;
    const int a = model.addAtom("C", 0, 0);
    const int b = model.addAtom("C", 70, 0);
    const int bond = model.connectAtoms(a, b, 9);
    QCOMPARE(model.bondById(bond).toMap().value("order").toInt(), 3);

    QVERIFY(!model.setBondStereo(bond, 1)); // wedge on a triple bond is rejected

    QVERIFY(model.setBondOrder(bond, 1));
    QVERIFY(model.setBondStereo(bond, 1));
    QCOMPARE(model.bondById(bond).toMap().value("stereo").toInt(), 1);

    QVERIFY(model.setBondOrder(bond, 2));
    QCOMPARE(model.bondById(bond).toMap().value("order").toInt(), 2);
    QCOMPARE(model.bondById(bond).toMap().value("stereo").toInt(), 0); // cleared for non-single bonds

    QVERIFY(!model.setBondStereo(bond, 1)); // wedge on double bond is rejected
    QVERIFY(!model.setBondStereo(bond, 7)); // unknown stereo value
}

void MoleculeEditorModelTest::removeAtomRemovesIncidentBonds()
{
    MoleculeEditorModel model;
    const int a = model.addAtom("C", 0, 0);
    const int b = model.addAtom("C", 70, 0);
    const int c = model.addAtom("C", 140, 0);
    model.connectAtoms(a, b, 1);
    model.connectAtoms(b, c, 1);

    QCOMPARE(model.bondCount(), 2);
    QVERIFY(model.removeAtom(b));
    QCOMPARE(model.atomCount(), 2);
    QCOMPARE(model.bondCount(), 0);

    QVERIFY(!model.removeAtom(b)); // already gone
}

void MoleculeEditorModelTest::atomAndBondHitTesting()
{
    MoleculeEditorModel model;
    const int a = model.addAtom("C", 100, 100);
    const int b = model.addAtom("C", 170, 100);
    model.connectAtoms(a, b, 1);

    const QVariantMap hit = model.atomAt(103.0, 102.0).toMap();
    QCOMPARE(hit.value("id").toInt(), a);

    QVERIFY(!model.atomAt(200.0, 200.0).isValid());

    const QVariantMap bondHit = model.bondAt(135.0, 100.0).toMap();
    QCOMPARE(bondHit.value("from").toInt(), a);
    QCOMPARE(bondHit.value("to").toInt(), b);

    QVERIFY(!model.bondAt(100.0, 250.0).isValid());

    // A miss is an invalid variant (undefined in QML), never an empty map,
    // because JavaScript treats {} as truthy.
    QVERIFY(QVariant(QVariantMap()).isValid());

    // The raw geometry layer also reports bonds under their atoms; the
    // canvas layers atom hits above bond hits (see MoleculeCanvas.qml).
    QVERIFY(model.bondAt(100.0, 100.0).isValid());
}

void MoleculeEditorModelTest::molblockWritesV2000WithCountsChargesAndStereo()
{
    MoleculeEditorModel model;
    const int a = model.addAtom("C", 100, 100);
    const int b = model.addAtom("O", 170, 100, -1);
    const int c = model.addAtom("N", 100, 170, 1);
    const int single = model.connectAtoms(a, b, 1);
    model.connectAtoms(a, c, 2);
    model.setBondStereo(single, 1);

    const QString molblock = model.toMolblock();
    QVERIFY(molblock.contains("V2000"));
    const QStringList lines = molblock.split('\n');

    // Header: three lines, then counts.
    QCOMPARE(lines.at(3).mid(0, 6), QStringLiteral("  3  2"));

    // Atom columns: coordinates then element at column 32 (index 31).
    QCOMPARE(lines.at(4).mid(31, 1), QStringLiteral("C"));
    QCOMPARE(lines.at(5).mid(31, 1), QStringLiteral("O"));
    QCOMPARE(lines.at(6).mid(31, 1), QStringLiteral("N"));

    // Bond lines: 1-2 single wedge up, 1-3 double.
    QCOMPARE(lines.at(7), QStringLiteral("  1  2  1  1  0  0  0"));
    QCOMPARE(lines.at(8), QStringLiteral("  1  3  2  0  0  0  0"));

    // Charges block for both charged atoms.
    QVERIFY(molblock.contains("M  CHG  2   2  -1   3   1"));
    QVERIFY(molblock.endsWith("M  END\n"));
}

void MoleculeEditorModelTest::molblockRoundTripPreservesStructure()
{
    MoleculeEditorModel source;
    const int a = source.addAtom("C", 100, 100);
    const int b = source.addAtom("O", 170, 100, -1);
    const int c = source.addAtom("Cl", 30, 100);
    const int bond = source.connectAtoms(a, b, 1);
    source.connectAtoms(a, c, 2);
    source.setBondStereo(bond, 6);

    MoleculeEditorModel target;
    QVERIFY(target.loadFromMolblock(source.toMolblock()));

    QCOMPARE(target.errorString(), QString());
    QCOMPARE(target.atomCount(), 3);
    QCOMPARE(target.bondCount(), 2);

    const QVariantList atoms = target.atoms();
    QCOMPARE(atoms.at(0).toMap().value("element").toString(), QStringLiteral("C"));
    QCOMPARE(atoms.at(1).toMap().value("element").toString(), QStringLiteral("O"));
    QCOMPARE(atoms.at(1).toMap().value("charge").toInt(), -1);
    QCOMPARE(atoms.at(2).toMap().value("element").toString(), QStringLiteral("Cl"));

    const QVariantList bonds = target.bonds();
    const QVariantMap wedge = bonds.first().toMap();
    QCOMPARE(wedge.value("order").toInt(), 1);
    QCOMPARE(wedge.value("stereo").toInt(), 6);
    QCOMPARE(bonds.at(1).toMap().value("order").toInt(), 2);
}

void MoleculeEditorModelTest::molblockImportNormalizesBondLength()
{
    const QString smallMolblock =
        "tiny\n"
        "  ChemLab\n"
        "\n"
        "  2  1  0  0  0  0  0  0  0  0999 V2000\n"
        "    0.0000    0.0000    0.0000 C   0  0  0  0  0  0  0  0  0  0  0  0\n"
        "    1.5000    0.0000    0.0000 O   0  0  0  0  0  0  0  0  0  0  0  0\n"
        "  1  2  1  0  0  0  0\n"
        "M  END\n";

    MoleculeEditorModel model;
    QVERIFY(model.loadFromMolblock(smallMolblock));

    const QVariantList atoms = model.atoms();
    const double dx = atoms.at(1).toMap().value("x").toDouble() - atoms.at(0).toMap().value("x").toDouble();
    const double dy = atoms.at(1).toMap().value("y").toDouble() - atoms.at(0).toMap().value("y").toDouble();
    const double bondLength = std::sqrt(dx * dx + dy * dy);
    QCOMPARE(bondLength, MoleculeEditorModel::kDisplayBondLength);
}

void MoleculeEditorModelTest::molblockImportRejectsMalformedInput()
{
    MoleculeEditorModel model;

    QVERIFY(!model.loadFromMolblock("not a molblock"));
    QVERIFY(!model.errorString().isEmpty());

    QVERIFY(!model.loadFromMolblock(
        "v3000\n"
        "  ChemLab\n"
        "\n"
        "  0  0  0  0  0  0  0  0  0  0999 V3000\n"));
    QVERIFY(model.errorString().contains("V2000"));

    QVERIFY(!model.loadFromMolblock(
        "truncated\n"
        "  ChemLab\n"
        "\n"
        "  5  5  0  0  0  0  0  0  0  0999 V2000\n"
        "    0.0000    0.0000    0.0000 C   0  0  0  0  0  0  0  0  0  0  0  0\n"));
    QVERIFY(model.errorString().contains("truncated"));

    // The model is unchanged by failed imports.
    QCOMPARE(model.atomCount(), 0);
}

void MoleculeEditorModelTest::benzeneRingTemplateBuildsKekuleRing()
{
    MoleculeEditorModel model;
    QVERIFY(model.addBenzeneRing(300.0, 240.0, -1));

    QCOMPARE(model.atomCount(), 6);
    QCOMPARE(model.bondCount(), 6);

    int singleCount = 0;
    int doubleCount = 0;
    const QVariantList bonds = model.bonds();
    for (const QVariant &entry : bonds) {
        const int order = entry.toMap().value("order").toInt();
        if (order == 1)
            ++singleCount;
        else if (order == 2)
            ++doubleCount;
    }
    QCOMPARE(singleCount, 3);
    QCOMPARE(doubleCount, 3);

    // Every atom participates in exactly two ring bonds.
    QVariantMap degree;
    for (const QVariant &entry : bonds) {
        const QVariantMap bond = entry.toMap();
        const QString from = QString::number(bond.value("from").toInt());
        const QString to = QString::number(bond.value("to").toInt());
        degree[from] = degree.value(from, 0).toInt() + 1;
        degree[to] = degree.value(to, 0).toInt() + 1;
    }
    QCOMPARE(degree.size(), 6);
    for (auto it = degree.begin(); it != degree.end(); ++it) {
        QCOMPARE(it.value().toInt(), 2);
    }
}

void MoleculeEditorModelTest::benzeneRingAttachReusesExistingAtom()
{
    MoleculeEditorModel model;
    const int anchor = model.addAtom("N", 300.0, 240.0);

    QVERIFY(model.addBenzeneRing(0.0, 0.0, anchor));

    // The attached ring adds five new atoms, not six.
    QCOMPARE(model.atomCount(), 6);
    QCOMPARE(model.bondCount(), 6);

    // The anchor is still an N atom at its original position.
    const QVariantMap anchorAtom = model.atomById(anchor).toMap();
    QCOMPARE(anchorAtom.value("element").toString(), QStringLiteral("N"));
    QCOMPARE(anchorAtom.value("x").toDouble(), 300.0);
    QCOMPARE(anchorAtom.value("y").toDouble(), 240.0);

    // Every edge must retain the same display length after reusing the anchor.
    bool anchorHasRingBond = false;
    const QVariantList bonds = model.bonds();
    for (const QVariant &entry : bonds) {
        const QVariantMap bond = entry.toMap();
        const double dx = bond.value("x2").toDouble() - bond.value("x1").toDouble();
        const double dy = bond.value("y2").toDouble() - bond.value("y1").toDouble();
        QVERIFY(std::abs(std::hypot(dx, dy) - MoleculeEditorModel::kDisplayBondLength) < 1e-6);
        if (bond.value("from").toInt() == anchor || bond.value("to").toInt() == anchor) {
            anchorHasRingBond = true;
        }
    }
    QVERIFY(anchorHasRingBond);
    const QVariantMap opposite = model.atoms().at(3).toMap();
    QVERIFY(std::abs(std::hypot(opposite.value("x").toDouble() - 300.0,
                                opposite.value("y").toDouble() - 240.0)
                     - 2 * MoleculeEditorModel::kDisplayBondLength) < 1e-6);
    QVERIFY(!model.addBenzeneRing(0.0, 0.0, 99999));
    QCOMPARE(model.atomCount(), 6);
}

void MoleculeEditorModelTest::elementNamesAreNormalized()
{
    MoleculeEditorModel model;

    QCOMPARE(model.addAtom("c", 0, 0) >= 0, true);
    QCOMPARE(model.atoms().first().toMap().value("element").toString(), QStringLiteral("C"));

    const int id = model.atoms().first().toMap().value("id").toInt();
    QVERIFY(model.setAtomElement(id, "BR"));
    QCOMPARE(model.atomById(id).toMap().value("element").toString(), QStringLiteral("Br"));

    QVERIFY(!model.setAtomElement(id, "Xe1")); // digits are rejected
    QVERIFY(!model.setAtomElement(id, ""));     // blank is rejected
}

void MoleculeEditorModelTest::displayListsExposeModelData()
{
    MoleculeEditorModel model;
    const int a = model.addAtom("C", 100, 100);
    const int b = model.addAtom("O", 170, 100);
    model.connectAtoms(a, b, 3);

    const QVariantList bonds = model.bonds();
    QCOMPARE(bonds.size(), 1);
    const QVariantMap bond = bonds.first().toMap();
    QCOMPARE(bond.value("order").toInt(), 3);
    QCOMPARE(bond.value("x1").toDouble(), 100.0);
    QCOMPARE(bond.value("y2").toDouble(), 100.0);

    model.clear();
    QVERIFY(model.isEmpty());
    QCOMPARE(model.atoms().size(), 0);
    QCOMPARE(model.bonds().size(), 0);
}

void MoleculeEditorModelTest::undoRedoRestoresGraphAndStableIds()
{
    MoleculeEditorModel model;
    const int carbon = model.addAtom("C", 100, 100);
    const int oxygen = model.addAtom("O", 170, 100);
    const int bond = model.connectAtoms(carbon, oxygen, 1);
    QVERIFY(model.setAtomCharge(oxygen, -1));
    QVERIFY(model.setBondStereo(bond, 1));
    QVERIFY(model.canUndo());
    QVERIFY(model.undo());
    QCOMPARE(model.bondById(bond).toMap().value("stereo").toInt(), 0);
    QVERIFY(model.undo());
    QCOMPARE(model.atomById(oxygen).toMap().value("charge").toInt(), 0);
    QVERIFY(model.undo());
    QCOMPARE(model.bondCount(), 0);
    QVERIFY(model.redo());
    QCOMPARE(model.bondById(bond).toMap().value("from").toInt(), carbon);
    QCOMPARE(model.bondById(bond).toMap().value("to").toInt(), oxygen);
    QVERIFY(model.setBondOrder(bond, 2));
    QVERIFY(!model.canRedo());
}

void MoleculeEditorModelTest::compoundEditIsOneHistoryStepAndNoOpsAreIgnored()
{
    MoleculeEditorModel model;
    QVERIFY(!model.canUndo());
    QCOMPARE(model.addAtom("invalid", 0, 0), -1);
    QVERIFY(!model.canUndo());
    const int id = model.addAtom("C", 10, 20);
    QVERIFY(model.moveAtom(id, 10, 20));
    model.beginEdit();
    QVERIFY(model.moveAtom(id, 20, 30));
    QVERIFY(model.moveAtom(id, 30, 40));
    model.endEdit();
    QVERIFY(model.undo());
    QCOMPARE(model.atomById(id).toMap().value("x").toDouble(), 10.0);
    QVERIFY(model.undo());
    QCOMPARE(model.atomCount(), 0);
    QVERIFY(!model.undo());
    QVERIFY(model.redo());
    QCOMPARE(model.atomById(id).toMap().value("x").toDouble(), 10.0);
    QVERIFY(model.addBenzeneRing(300, 240));
    QCOMPARE(model.atomCount(), 7);
    QVERIFY(model.undo());
    QCOMPARE(model.atomCount(), 1);
}

void MoleculeEditorModelTest::savedMolfileReopensWithCoordinatesAndAttributes()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QUrl url = QUrl::fromLocalFile(directory.filePath("sample.mol"));
    MoleculeEditorModel model;
    const int c = model.addAtom("C", 123.0, 234.0);
    const int o = model.addAtom("O", 193.0, 234.0, -1);
    const int bond = model.connectAtoms(c, o, 1);
    QVERIFY(model.setBondStereo(bond, 1));
    QVERIFY(model.dirty());
    QVERIFY(model.saveFile(url));
    QVERIFY(!model.dirty());
    QCOMPARE(model.filePath(), url.toLocalFile());
    QVERIFY(model.moveAtom(o, 220, 234));
    QVERIFY(model.dirty());
    QVERIFY(model.openFile(url));
    QVERIFY(!model.dirty());
    QCOMPARE(model.atomCount(), 2);
    QCOMPARE(model.atoms().at(0).toMap().value("x").toDouble(), 123.0);
    QCOMPARE(model.atoms().at(1).toMap().value("charge").toInt(), -1);
    QCOMPARE(model.bonds().at(0).toMap().value("stereo").toInt(), 1);
}

void MoleculeEditorModelTest::failedOpenKeepsCurrentDocument()
{
    QTemporaryDir directory;
    MoleculeEditorModel model;
    const int id = model.addAtom("C", 10, 20);
    QVERIFY(model.dirty());
    QVERIFY(!model.openFile(QUrl::fromLocalFile(directory.filePath("missing.mol"))));
    QCOMPARE(model.atomById(id).toMap().value("element").toString(), QStringLiteral("C"));
    QVERIFY(model.dirty());
    QVERIFY(!model.errorString().isEmpty());
}

void MoleculeEditorModelTest::fusedBenzeneReusesSharedBondAndUndoesAtomically()
{
    MoleculeEditorModel model;
    const int a = model.addAtom("C", 100, 100);
    const int b = model.addAtom("C", 170, 100);
    const int shared = model.connectAtoms(a, b, 1);
    QVERIFY(model.fuseBenzeneRing(shared, 1));
    QCOMPARE(model.atomCount(), 6);
    QCOMPARE(model.bondCount(), 6);
    QCOMPARE(model.bondById(shared).toMap().value("from").toInt(), a);
    QCOMPARE(model.bondById(shared).toMap().value("to").toInt(), b);
    QVERIFY(model.undo());
    QCOMPARE(model.atomCount(), 2);
    QCOMPARE(model.bondCount(), 1);
    QVERIFY(!model.fuseBenzeneRing(-1, 1));
    QCOMPARE(model.atomCount(), 2);
    QVERIFY(model.setBondStereo(shared, 1));
    QVERIFY(!model.fuseBenzeneRing(shared, 1));
    QCOMPARE(model.atomCount(), 2);
}

void MoleculeEditorModelTest::historyIsBoundedAtOneHundredEdits()
{
    MoleculeEditorModel model;
    for (int i = 0; i < 110; ++i)
        QVERIFY(model.addAtom("C", i * 20, 10) > 0);
    for (int i = 0; i < 100; ++i)
        QVERIFY(model.undo());
    QCOMPARE(model.atomCount(), 10);
    QVERIFY(!model.undo());
    for (int i = 0; i < 100; ++i)
        QVERIFY(model.redo());
    QCOMPARE(model.atomCount(), 110);
    QVERIFY(!model.redo());
}

void MoleculeEditorModelTest::repeatedSaveOpenTracksDirtyAndUndo()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QUrl url = QUrl::fromLocalFile(directory.filePath("cycles.mol"));
    MoleculeEditorModel model;
    const int atom = model.addAtom("C", 100, 100);
    QVERIFY(model.saveFile(url));
    QVERIFY(!model.dirty());
    QVERIFY(model.moveAtom(atom, 200, 100));
    QVERIFY(model.dirty());
    QVERIFY(model.undo());
    QVERIFY(!model.dirty());
    QVERIFY(model.redo());
    QVERIFY(model.dirty());
    QVERIFY(model.saveCurrent());
    QVERIFY(!model.dirty());
    QVERIFY(model.openFile(url));
    QVERIFY(!model.dirty());
    QCOMPARE(model.atoms().first().toMap().value("x").toDouble(), 200.0);
    QVERIFY(model.setAtomElement(model.atoms().first().toMap().value("id").toInt(), "N"));
    QVERIFY(model.dirty());
    QVERIFY(model.openFile(url));
    QVERIFY(!model.dirty());
    QCOMPARE(model.atoms().first().toMap().value("element").toString(), QStringLiteral("C"));
}

void MoleculeEditorModelTest::atomBlockChargeCodeSurvivesRoundTrip()
{
    MoleculeEditorModel source;
    source.addAtom("N", 100, 100);
    QStringList lines = source.toMolblock().split('\n');
    lines[4].replace(36, 3, "  3"); // V2000 charge code 3 means +1.
    MoleculeEditorModel imported;
    QVERIFY(imported.loadFromMolblock(lines.join('\n')));
    QCOMPARE(imported.atoms().first().toMap().value("charge").toInt(), 1);
    MoleculeEditorModel reopened;
    QVERIFY(reopened.loadFromMolblock(imported.toMolblock()));
    QCOMPARE(reopened.atoms().first().toMap().value("charge").toInt(), 1);
}

void MoleculeEditorModelTest::malformedOrUnsupportedMolfileKeepsDocument()
{
    MoleculeEditorModel model;
    const int a = model.addAtom("C", 100, 100);
    const int b = model.addAtom("O", 170, 100);
    model.connectAtoms(a, b, 1);
    const QString original = model.toMolblock();
    QStringList lines = original.split('\n');

    QString badCharge = original;
    badCharge.replace("M  END\n", "M  CHG  1   2  x\nM  END\n");
    QVERIFY(!model.loadFromMolblock(badCharge));
    QCOMPARE(model.toMolblock(), original);

    QString unsupported = original;
    unsupported.replace("M  END\n", "M  RAD  1   1   2\nM  END\n");
    QVERIFY(!model.loadFromMolblock(unsupported));
    QCOMPARE(model.toMolblock(), original);

    QStringList badStereo = lines;
    badStereo[6].replace(9, 3, "  4");
    QVERIFY(!model.loadFromMolblock(badStereo.join('\n')));
    QCOMPARE(model.toMolblock(), original);

    QStringList badEndpoint = lines;
    badEndpoint[6].replace(0, 3, "  9");
    QVERIFY(!model.loadFromMolblock(badEndpoint.join('\n')));
    QCOMPARE(model.toMolblock(), original);

    QVERIFY(!model.loadFromMolblock(original.left(original.indexOf("M  END"))));
    QCOMPARE(model.toMolblock(), original);
}

void MoleculeEditorModelTest::chargeRecordsOverrideAllAtomBlockCharges()
{
    MoleculeEditorModel source;
    source.addAtom("N", 100, 100);
    source.addAtom("Cl", 170, 100, -1);
    QStringList lines = source.toMolblock().split('\n');
    lines[4].replace(36, 3, "  3");
    MoleculeEditorModel imported;
    QVERIFY(imported.loadFromMolblock(lines.join('\n')));
    QCOMPARE(imported.atoms().at(0).toMap().value("charge").toInt(), 0);
    QCOMPARE(imported.atoms().at(1).toMap().value("charge").toInt(), -1);
}

void MoleculeEditorModelTest::unsupportedCoordinatesKeepDocument_data()
{
    QTest::addColumn<int>("offset");
    QTest::addColumn<QString>("value");
    QTest::newRow("nonzero-z") << 20 << QString("    1.0000");
    QTest::newRow("invalid-z") << 20 << QString("       nan");
    QTest::newRow("unserializable-x") << 0 << QString("       1e9");
}

void MoleculeEditorModelTest::unsupportedCoordinatesKeepDocument()
{
    QFETCH(int, offset);
    QFETCH(QString, value);
    MoleculeEditorModel model;
    model.addAtom("C", 100, 100);
    const QString original = model.toMolblock();
    QStringList lines = original.split('\n');
    lines[4].replace(offset, 10, value);
    QVERIFY(!model.loadFromMolblock(lines.join('\n')));
    QCOMPARE(model.toMolblock(), original);
    QVERIFY(!model.errorString().isEmpty());
    QVERIFY(model.undo());
    QVERIFY(model.isEmpty());
}

void MoleculeEditorModelTest::nonFiniteEditsKeepGraphAndHistory()
{
    MoleculeEditorModel model;
    const int id = model.addAtom("C", 100, 100);
    const QString original = model.toMolblock();
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double infinity = std::numeric_limits<double>::infinity();
    QCOMPARE(model.addAtom("C", nan, 0), -1);
    QCOMPARE(model.addAtom("C", 0, infinity), -1);
    QVERIFY(!model.moveAtom(id, nan, 100));
    QVERIFY(!model.moveAtom(id, 100, infinity));
    QVERIFY(!model.addBenzeneRing(nan, 100));
    QCOMPARE(model.toMolblock(), original);
    QVERIFY(model.undo());
    QVERIFY(model.isEmpty());
}

void MoleculeEditorModelTest::ringOutsideCanvasBoundsKeepsGraph()
{
    MoleculeEditorModel model;
    const int first = model.addAtom("C", 1900, 1980);
    const int second = model.addAtom("C", 1970, 1980);
    const int bond = model.connectAtoms(first, second, 1);
    const QString original = model.toMolblock();
    QVERIFY(!model.addBenzeneRing(1990, 100));
    QVERIFY(!model.fuseBenzeneRing(bond, 1));
    QCOMPARE(model.toMolblock(), original);
    QVERIFY(model.undo());
    QCOMPARE(model.bondCount(), 0);
}

void MoleculeEditorModelTest::failedSaveKeepsCurrentPathAndDirtyState()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    MoleculeEditorModel model;
    const int atom = model.addAtom("C", 100, 100);
    const QUrl saved = QUrl::fromLocalFile(directory.filePath("saved.mol"));
    QVERIFY(model.saveFile(saved));
    QVERIFY(model.setAtomElement(atom, "N"));
    QVERIFY(!model.saveFile(QUrl::fromLocalFile(directory.filePath("missing/failed.mol"))));
    QCOMPARE(model.filePath(), saved.toLocalFile());
    QVERIFY(model.dirty());
    MoleculeEditorModel reopened;
    QVERIFY(reopened.openFile(saved));
    QCOMPARE(reopened.atoms().first().toMap().value("element").toString(), QString("C"));
    QVERIFY(model.undo());
    QVERIFY(!model.dirty());
}

void MoleculeEditorModelTest::projectPreservesIdentityStereoAndExactCoordinates()
{
    MoleculeEditorModel source, opened;
    const int discarded = source.addAtom("C",4,5);
    const int n = source.addAtom("N",12.345678912345,34.987654321,1);
    const int c = source.addAtom("C",99.12345678,42);
    QVERIFY(source.removeAtom(discarded));
    const int edge = source.connectAtoms(n,c,1);
    QVERIFY(source.setBondStereo(edge,6));
    const auto graph = source.projectGraph();
    const auto bytes = QJsonDocument(QJsonObject::fromVariantMap(graph)).toJson();
    QVERIFY(opened.restoreProjectGraph(QJsonDocument::fromJson(bytes).object().toVariantMap()));
    QCOMPARE(opened.projectGraph(),graph);
    QCOMPARE(opened.atomById(n).toMap().value("x").toDouble(),12.345678912345);
    QCOMPARE(opened.bondById(edge).toMap().value("stereo").toInt(),6);
    auto corrupt = graph;
    auto edges = corrupt["bonds"].toList();
    auto bond = edges[0].toMap();
    bond["from"] = discarded;
    edges[0] = bond;
    corrupt["bonds"] = edges;
    QVERIFY(!opened.restoreProjectGraph(corrupt));
    QCOMPARE(opened.projectGraph(),graph);
    QVERIFY(!opened.canUndo());
    QCOMPARE(opened.addAtom("F",5,8),graph.value("next_atom_id").toInt());
}

QTEST_MAIN(MoleculeEditorModelTest)
#include "tst_moleculeeditormodel.moc"
