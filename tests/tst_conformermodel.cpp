#include <QtTest>
#include <QTemporaryDir>
#include <QFile>
#include <limits>
#include "ConformerModel.h"
#include "EnsembleModel.h"

class ConformerModelTest : public QObject {
    Q_OBJECT
private:
    QVariantMap data() {
        QVariantList atoms;
        const double xyz[4][3] = {{0,0,0}, {1,0,0}, {1,1,0}, {1,1,1}};
        for (int i=0; i<4; ++i)
            atoms.append(QVariantMap{{"id",i}, {"source_index", i<3 ? QVariant(i) : QVariant()},
                {"atomic_number",i < 3 ? 6 : 1}, {"element",i < 3 ? "C" : "H"}, {"formal_charge",0},
                {"covalent_radius",i < 3 ? 0.76 : 0.31}, {"vdw_radius",i < 3 ? 1.7 : 1.2},
                {"x",xyz[i][0]}, {"y",xyz[i][1]}, {"z",xyz[i][2]}});
        auto initial = atoms;
        auto first = initial[0].toMap(); first["x"] = -1.0; initial[0] = first;
        return {{"units","angstrom"}, {"atoms",atoms}, {"initial_atoms",initial},
            {"bonds",QVariantList{QVariantMap{{"from",0},{"to",1},{"order",1}}}},
            {"sdf","final sdf\n$$$$\n"}, {"xyz","4\nfinal\n"},
            {"initial_sdf","initial sdf\n$$$$\n"}, {"initial_xyz","4\ninitial\n"}};
    }
private slots:
    void ensembleComparisonKeepsOriginalAndExportsReference() {
        ConformerModel geometry;
        EnsembleModel ensemble(&geometry);
        auto g=data();
        g["force_field"]="MMFF94"; g["optimization"]="converged";
        g["energy_units"]="kcal/mol"; g["initial_energy"]=3.; g["final_energy"]=2.; g["energy_delta"]=-1.;
        QVariantMap member{{"id",3},{"geometry",g},{"rank",2},{"relative_energy",1.0},{"energy",2.0}};
        auto other=member; other["id"]=8; other["rank"]=1; other["relative_energy"]=0.;
        g["final_energy"]=1.; g["energy_delta"]=-2.; other["geometry"]=g; other["energy"]=1.;
        const QVariantList transform={QVariantList{1,0,0,0},QVariantList{0,1,0,0},
            QVariantList{0,0,1,0},QVariantList{0,0,0,1}};
        const QVariantList matrices={QVariantList{transform,transform},QVariantList{transform,transform}};
        QVariantMap group{{"requested",2},{"members",QVariantList{member,other}},
            {"comparison",QVariantMap{{"rmsd",QVariantList{QVariantList{0.,0.},QVariantList{0.,0.}}},
                                      {"transforms",matrices}}},{"sdf","two records"}};
        QVERIFY(ensemble.load(group,{}));
        geometry.selectAtom(0);
        ensemble.setActive(1);
        QCOMPARE(geometry.selection(),QVariantList{0});
        QCOMPARE(ensemble.difference().toDouble(),-1.);
        const auto before=geometry.atoms(); QCOMPARE(ensemble.alignedAtoms().size(),4); QCOMPARE(geometry.atoms(),before);
        ensemble.setReference(1); QTemporaryDir dir; auto url=QUrl::fromLocalFile(dir.filePath("sample.csv"));
        QVERIFY(ensemble.save(url,"csv")); QVERIFY(!ensemble.save(url,"csv"));
        QFile csv(url.toLocalFile()); QVERIFY(csv.open(QIODevice::ReadOnly)); QVERIFY(csv.readAll().contains("3,8,MMFF94,2,1,0,converged,2"));
        auto mismatch=g; mismatch["bonds"]=QVariantList{}; other["geometry"]=mismatch;
        group["members"]=QVariantList{member,other}; QVERIFY(!ensemble.load(group,{}));
        QVERIFY(!geometry.valid()); QVERIFY(ensemble.rows().isEmpty());
    }
    void selectionMeasuresWithoutMutatingCoordinates() {
        ConformerModel model;
        QVERIFY(model.load(data(), {QVariantMap{{"id",10}}, QVariantMap{{"id",30}}, QVariantMap{{"id",70}}}));
        const auto before = model.atoms();
        model.setMeasurementMode("distance"); model.selectAtom(0); model.selectAtom(1);
        QVERIFY(model.measurement().value("valid").toBool());
        QCOMPARE(model.measurement().value("value").toDouble(), 1.0);
        QCOMPARE(model.atoms(), before);
        QCOMPARE(model.atoms()[1].toMap().value("editor_id").toInt(), 30);
        QVERIFY(model.atoms()[3].toMap().value("editor_id").isNull());
        model.selectAtom(199); QCOMPARE(model.selection().size(), 2);
        model.setInitialGeometry(true);
        QCOMPARE(model.measurement().value("value").toDouble(), 2.0);
        model.clear(); QVERIFY(!model.valid()); QVERIFY(model.selection().isEmpty());
        QVERIFY(!model.measurement().value("valid").toBool());
    }
    void angleAndDihedralSelectionOrder() {
        ConformerModel model; QVERIFY(model.load(data()));
        model.setMeasurementMode("angle");
        model.selectAtom(0); model.selectAtom(1); model.selectAtom(2);
        QCOMPARE(model.measurement().value("value").toDouble(), 90.0);
        model.setMeasurementMode("dihedral");
        for (int i=0;i<4;++i) model.selectAtom(i);
        QCOMPARE(qAbs(model.measurement().value("value").toDouble()), 90.0);
        model.selectAtom(3); QCOMPARE(model.selection().size(), 3);
    }
    void selectionRestartAndSignalsFollowActiveGeometry() {
        ConformerModel model; QVERIFY(model.load(data()));
        QSignalSpy geometry(&model, &ConformerModel::geometryChanged);
        QSignalSpy selection(&model, &ConformerModel::selectionChanged);
        model.setMeasurementMode("distance");
        model.selectAtom(0); model.selectAtom(1); model.selectAtom(2);
        QCOMPARE(model.selection(), QVariantList{2});
        QVERIFY(!model.measurement().value("valid").toBool());
        QVERIFY(!model.measurementText().isEmpty());
        model.selectAtom(1);
        QVERIFY(model.measurement().value("valid").toBool());
        model.setInitialGeometry(true);
        QCOMPARE(geometry.count(), 1);
        QVERIFY(selection.count() >= 6);
        QVERIFY(!model.selectionText().isEmpty());
        model.setMeasurementMode("invalid");
        QCOMPARE(model.measurementMode(), QString("distance"));
        model.setMeasurementMode("inspect");
        QVERIFY(model.selection().isEmpty());
        model.selectAtom(0); model.selectAtom(1);
        QCOMPARE(model.selection(), QVariantList{1});
    }
    void rejectsBadMappingAndCoordinates() {
        ConformerModel model; QVERIFY(model.load(data()));
        auto bad=data(); auto atoms=bad["atoms"].toList(); auto a=atoms[0].toMap();
        a["x"]=std::numeric_limits<double>::infinity(); atoms[0]=a; bad["atoms"]=atoms;
        QVERIFY(!model.load(bad)); QVERIFY(!model.valid()); QVERIFY(!model.errorString().isEmpty());
        bad=data(); atoms=bad["initial_atoms"].toList(); a=atoms[0].toMap();
        a["id"]=2; atoms[0]=a; bad["initial_atoms"]=atoms;
        QVERIFY(!model.load(bad));
    }
    void rejectsInvalidAtomMetadata_data() {
        QTest::addColumn<QString>("field");
        QTest::addColumn<QVariant>("value");
        QTest::newRow("fractional-id") << QString("id") << QVariant(0.5);
        QTest::newRow("missing-coordinate") << QString("x") << QVariant();
        QTest::newRow("text-coordinate") << QString("x") << QVariant("1.0");
        QTest::newRow("negative-radius") << QString("vdw_radius") << QVariant(-1.0);
        QTest::newRow("infinite-radius") << QString("covalent_radius") << QVariant(std::numeric_limits<double>::infinity());
        QTest::newRow("missing-element") << QString("element") << QVariant("");
        QTest::newRow("invalid-atomic-number") << QString("atomic_number") << QVariant(0);
        QTest::newRow("fractional-charge") << QString("formal_charge") << QVariant(0.5);
        QTest::newRow("duplicate-source") << QString("source_index") << QVariant(1);
        QTest::newRow("added-carbon") << QString("source_index") << QVariant();
    }
    void rejectsInvalidAtomMetadata() {
        QFETCH(QString, field);
        QFETCH(QVariant, value);
        auto bad = data();
        auto atoms = bad["atoms"].toList();
        auto atom = atoms[0].toMap(); atom[field] = value; atoms[0] = atom; bad["atoms"] = atoms;
        auto initial = bad["initial_atoms"].toList();
        atom = initial[0].toMap(); atom[field] = value; initial[0] = atom; bad["initial_atoms"] = initial;
        ConformerModel model; QVERIFY(model.load(data())); model.selectAtom(0);
        QVERIFY(!model.load(bad));
        QVERIFY(!model.valid()); QVERIFY(model.atoms().isEmpty()); QVERIFY(model.selection().isEmpty());
        QVERIFY(!model.errorString().isEmpty());
    }
    void rejectsInvalidMappingAndBonds() {
        ConformerModel model;
        QVERIFY(!model.load(data(), {QVariantMap{{"id",1}}}));
        QVERIFY(!model.load(data(), {QVariantMap{{"id",1}}, QVariantMap{{"id",1}}, QVariantMap{{"id",2}}}));
        QVERIFY(!model.load(data(), {QVariantMap{{"id",1},{"element","O"}}, QVariantMap{{"id",2}}, QVariantMap{{"id",3}}}));
        QVERIFY(!model.load(data(), {QVariantMap{{"id",1},{"charge",1}}, QVariantMap{{"id",2}}, QVariantMap{{"id",3}}}));
        for (const QVariantMap &bond : {QVariantMap{{"from",0},{"to",0},{"order",1}},
                                       QVariantMap{{"from",0},{"to",9},{"order",1}},
                                       QVariantMap{{"from",0.5},{"to",1},{"order",1}},
                                       QVariantMap{{"from",0},{"to",1},{"order",0}}}) {
            auto bad = data(); bad["bonds"] = QVariantList{bond}; QVERIFY(!model.load(bad));
        }
        auto bad = data(); bad["units"] = "nm"; QVERIFY(!model.load(bad));
        bad = data(); bad["initial_atoms"] = QVariantList{}; QVERIFY(!model.load(bad));
    }
    void validatesEnergyComparisonAndPreservesMetadata() {
        auto energy = data();
        energy["force_field"] = "MMFF94"; energy["energy_units"] = "kcal/mol";
        energy["initial_energy"] = 10.0; energy["final_energy"] = 7.5; energy["energy_delta"] = -2.5;
        energy["custom_metadata"] = "preserved";
        ConformerModel model; QVERIFY(model.load(energy));
        QCOMPARE(model.metadata().value("custom_metadata").toString(), QString("preserved"));
        auto bad = energy; bad["energy_delta"] = 2.5; QVERIFY(!model.load(bad));
        bad = energy; bad["force_field"] = "none"; QVERIFY(!model.load(bad));
        bad = energy; bad["energy_units"] = "kJ/mol"; QVERIFY(!model.load(bad));
        bad = energy; bad["final_energy"] = std::numeric_limits<double>::quiet_NaN(); QVERIFY(!model.load(bad));
        bad = energy; bad["initial_energy"] = QVariant(); QVERIFY(!model.load(bad));
        energy["final_energy"] = QVariant(); energy["energy_delta"] = QVariant();
        QVERIFY(model.load(energy));
        energy["initial_energy"] = QVariant(); energy["force_field"] = "none";
        QVERIFY(model.load(energy));
    }
    void exportsChosenGeometryAndProtectsExistingFile() {
        ConformerModel model; QVERIFY(model.load(data())); QTemporaryDir dir;
        const auto url=QUrl::fromLocalFile(dir.filePath("geometry.xyz"));
        QVERIFY(model.exportFile(url,"xyz"));
        model.setInitialGeometry(true);
        QVERIFY(!model.exportFile(url,"xyz"));
        QFile existing(url.toLocalFile()); QVERIFY(existing.open(QIODevice::ReadOnly));
        QCOMPARE(existing.readAll(), QByteArray("4\nfinal\n")); existing.close();
        QVERIFY(model.exportFile(url,"xyz",true));
        QFile file(url.toLocalFile()); QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(),QByteArray("4\ninitial\n"));
        QVERIFY(!model.exportFile(QUrl("https://example.com/atom.xyz"),"xyz"));
        QVERIFY(!model.exportFile(url,"invalid",true));
        file.close();
        QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(), QByteArray("4\ninitial\n"));
        model.clear(); QVERIFY(!model.exportFile(url,"xyz",true));
    }
};
QTEST_GUILESS_MAIN(ConformerModelTest)
#include "tst_conformermodel.moc"
