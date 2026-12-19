#include "ProjectStore.h"
#include "MoleculeEditorModel.h"
#include <QtTest>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QTemporaryDir>

namespace {
QVariantMap ethanol(bool charge = false)
{
    MoleculeEditorModel editor;
    const int a=editor.addAtom("C",6.123456789,8.987654321);
    const int b=editor.addAtom("C",41.234567890,12.345678901);
    const int c=editor.addAtom("O",83.333333333,54.567890123,charge?-1:0);
    const int bond=editor.connectAtoms(a,b,1);
    if (charge) editor.setBondStereo(bond,6);
    editor.connectAtoms(b,c,1);
    const QVariantMap workspace{{"active_run",-1},{"active_conformer",-1},{"reference_conformer",-1},
                               {"tab",0},{"view",QVariantMap{}},{"smiles","CCO"},
                               {"aromatic",false},{"viewer_open",false}};
    return {{"graph",editor.projectGraph()},{"runs",QVariantList{}},{"workspace",workspace}};
}
QByteArray bytesAt(const QUrl &url)
{
    QFile f(url.toLocalFile());
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray{};
}
bool write(const QUrl &url,const QByteArray &bytes)
{
    QFile f(url.toLocalFile());
    return f.open(QIODevice::WriteOnly) && f.write(bytes)==bytes.size();
}
}

class ProjectStoreTest : public QObject {
    Q_OBJECT
    QTemporaryDir dir;
private slots:
    void initTestCase()
    {
        QVERIFY(dir.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,dir.path());
    }
    void rejectCorruptPhysicsWithoutReplacingProject()
    {
        const auto good=QUrl::fromLocalFile(dir.filePath(QStringLiteral("핵 탐색.chemlab")));
        const auto bad=QUrl::fromLocalFile(dir.filePath("bad-physics.chemlab"));
        ProjectStore store;
        QSignalSpy saved(&store,&ProjectStore::saved), failed(&store,&ProjectStore::failed);
        auto session=ethanol();
        QVariantMap nucleus{{"z",6},{"n",8},{"a",14}};
        QVariantMap physics{{"version",1},{"used",true},{"pro",false},{"section",0},
                            {"decay",QVariantMap{}},{"particles",QVariantMap{}},
                            {"nuclides",QVariantMap{{"snapshot",QVariantMap{{"selected",nucleus}}}}}};
        session.insert("physics",physics);
        store.save(good,session);
        QTRY_COMPARE(saved.size(),1);
        const auto original=bytesAt(good);
        auto doc=QJsonDocument::fromJson(original).object();
        QCOMPARE(doc["schema_version"].toInt(),6);
        const auto meta=store.metadata();
        nucleus["a"]=13;
        physics["nuclides"]=QVariantMap{{"snapshot",QVariantMap{{"selected",nucleus}}}};
        session["physics"]=physics;
        doc["session"]=QJsonObject::fromVariantMap(session);
        QVERIFY(write(bad,QJsonDocument(doc).toJson()));
        store.open(bad);
        QTRY_COMPARE(failed.size(),1);
        QCOMPARE(store.fileUrl(),good);
        QCOMPARE(store.metadata(),meta);
        QCOMPARE(bytesAt(good),original);
    }

    void opensWebMoleculeProject()
    {
        const auto path = QFINDTESTDATA("fixtures/web-ethanol.chemlab");
        QVERIFY(!path.isEmpty());
        const auto target = QUrl::fromLocalFile(dir.filePath(QStringLiteral("웹 에탄올.chemlab")));
        QVERIFY(QFile::copy(path, target.toLocalFile()));
        ProjectStore store;
        QSignalSpy loaded(&store, &ProjectStore::loaded);
        store.open(target);
        QTRY_COMPARE(loaded.size(), 1);
        const auto graph = loaded.first().first().toMap()["graph"].toMap();
        MoleculeEditorModel editor;
        QVERIFY(editor.restoreProjectGraph(graph));
        QCOMPARE(editor.projectGraph(), graph);
        QCOMPARE(graph["atoms"].toList().size(), 3);
        QCOMPARE(graph["bonds"].toList().size(), 2);
        QCOMPARE(graph["atoms"].toList().last().toMap()["element"].toString(), QStringLiteral("O"));
    }
    void renamedProjectKeepsContentsAndCanBeForgotten()
    {
        ProjectStore store;
        const auto url = QUrl::fromLocalFile(dir.filePath("original.chemlab"));
        QSignalSpy saved(&store,&ProjectStore::saved);
        store.save(url,ethanol());
        QTRY_COMPARE(saved.size(),1);
        const auto contents = bytesAt(url);
        QVERIFY(!store.renameCurrent("../outside"));
        const auto other = QUrl::fromLocalFile(dir.filePath("occupied.chemlab"));
        QVERIFY(write(other,"occupied"));
        QVERIFY(!store.renameCurrent("occupied"));
        QCOMPARE(bytesAt(other),QByteArray("occupied"));
        QVERIFY(store.renameCurrent(QStringLiteral("새 이름")));
        const auto renamed = store.fileUrl();
        QVERIFY(!QFileInfo::exists(url.toLocalFile()));
        QCOMPARE(bytesAt(renamed),contents);
        QCOMPARE(store.recentEntries().first().toMap()["url"].toUrl(),renamed);
        const auto row = store.recentEntries().first().toMap();
        QVERIFY(!row["workspace"].toString().isEmpty());
        QVERIFY(!row["preview"].toString().isEmpty());
        store.forgetRecent(renamed);
        QVERIFY(!store.recentProjects().contains(renamed));
        QCOMPARE(bytesAt(renamed),contents);
    }

    void unicodeRoundTrip_data()
    {
        QTest::addColumn<bool>("charged");
        QTest::newRow("ethanol")<<false;
        QTest::newRow("charged-graph-with-stereo")<<true;
    }
    void unicodeRoundTrip()
    {
        QFETCH(bool,charged);
        const auto url=QUrl::fromLocalFile(dir.filePath(QString::fromUtf8("에탄올 분자.chemlab")));
        ProjectStore store;
        QSignalSpy saved(&store,&ProjectStore::saved), loaded(&store,&ProjectStore::loaded);
        const auto input=ethanol(charged);
        store.save(url,input);
        QVERIFY(store.busy());
        QTRY_COMPARE(saved.size(),1);
        const auto created=store.metadata().value("created_utc");
        QVERIFY(!created.toString().isEmpty());
        store.reset();
        QVERIFY(store.fileUrl().isEmpty());
        store.open(url);
        QTRY_COMPARE(loaded.size(),1);
        QCOMPARE(store.fileUrl(),url);
        QCOMPARE(store.metadata().value("created_utc"),created);
        QCOMPARE(QJsonObject::fromVariantMap(loaded.takeFirst().at(0).toMap()),QJsonObject::fromVariantMap(input));
        QCOMPARE(store.recentProjects().first().toUrl(),url);
    }
    void rejectAndKeepCurrent_data()
    {
        QTest::addColumn<QString>("damage");
        for (const char *name: {"invalid-json","truncated","future-schema","future-reader","depth","size",
                               "units","bad-run","bad-selection","missing-atom","non-local","bad-created","fractional-coefficient","conflicting-structure","bad-side"})
            QTest::newRow(name)<<QString::fromLatin1(name);
    }
    void rejectAndKeepCurrent()
    {
        QFETCH(QString,damage);
        ProjectStore store;
        const QUrl good=QUrl::fromLocalFile(dir.filePath("current.chemlab"));
        auto bad=QUrl::fromLocalFile(dir.filePath("broken.chemlab"));
        QSignalSpy saved(&store,&ProjectStore::saved), failed(&store,&ProjectStore::failed), loaded(&store,&ProjectStore::loaded);
        store.save(good,ethanol());
        QTRY_COMPARE(saved.size(),1);
        const auto original=bytesAt(good);
        const auto metadata=store.metadata();
        auto root=QJsonDocument::fromJson(original).object();
        auto session=root.value("session").toObject(), ws=session.value("workspace").toObject();
        auto meta=root.value("metadata").toObject();
        if (damage=="future-schema") { root["schema_version"]=7; root["min_reader_version"]=7; }
        if (damage=="future-reader") root["min_reader_version"]=7;
        if (damage=="units") meta["units"]=QJsonObject{{"energy","joule"}};
        if (damage=="bad-created") meta["created_utc"]=42;
        if (damage=="bad-run") ws["active_run"]=0;
        if (damage=="bad-selection") ws["active_conformer"]=0;
        if (damage=="missing-atom") {
            auto graph=session.value("graph").toObject();
            graph["atoms"]=QJsonArray{};
            session["graph"]=graph;
        }
        if (damage=="fractional-coefficient" || damage=="conflicting-structure" || damage=="bad-side") {
            QJsonObject p{{"coefficient", 1}, {"formula", "Xe"}};
            if (damage=="fractional-coefficient") p["coefficient"]=1.5;
            if (damage=="conflicting-structure") {
                p.remove("formula"); p["graph"]=session.value("graph"); p["molblock"]="inconsistent";
            }
            QJsonObject reaction{{"reactants", QJsonArray{p}}, {"products", QJsonArray{}}};
            if (damage=="bad-side") reaction["products"]=false;
            session["reaction"]=reaction;
        }
        root["metadata"]=meta; session["workspace"]=ws; root["session"]=session;
        auto bytes=QJsonDocument(root).toJson();
        if (damage=="invalid-json") bytes="null";
        if (damage=="truncated") bytes.truncate(bytes.size()/2);
        if (damage=="depth") bytes=QByteArray(65,'[')+QByteArray(65,']');
        if (damage=="size") bytes=QByteArray(32*1024*1024+1,' ');
        QVERIFY(write(bad,bytes));
        if (damage=="non-local") bad=QUrl("https://example.invalid/project");
        store.open(bad);
        QTRY_COMPARE(failed.size(),1);
        QCOMPARE(loaded.size(),0);
        QVERIFY(!store.errorString().isEmpty());
        QCOMPARE(store.fileUrl(),good);
        QCOMPARE(store.metadata(),metadata);
        QCOMPARE(bytesAt(good),original);
        store.open(good);
        QTRY_COMPARE(loaded.size(),1);
        QVERIFY(store.errorString().isEmpty());
    }
    void invalidChemistryWorkspace_data()
    {
        QTest::addColumn<QString>("field");
        for (const auto *field : {"exploration", "mechanism", "depiction_link", "tab"})
            QTest::newRow(field) << QString::fromLatin1(field);
    }
    void invalidChemistryWorkspace()
    {
        QFETCH(QString, field);
        ProjectStore store;
        const auto url = QUrl::fromLocalFile(dir.filePath("보호.chemlab"));
        QSignalSpy saved(&store, &ProjectStore::saved), failed(&store, &ProjectStore::failed);
        auto doc = ethanol();
        store.save(url, doc);
        QTRY_COMPARE(saved.size(), 1);
        const auto original = bytesAt(url);
        auto ws = doc["workspace"].toMap();
        if (field == "tab") ws[field] = 5;
        else if (field == "depiction_link") ws[field] = "bad";
        else doc[field] = QVariantMap{{"version", -1}};
        doc["workspace"] = ws;
        store.save(url, doc);
        QTRY_COMPARE(failed.size(), 1);
        QCOMPARE(bytesAt(url), original);
    }
    void savedPubChemLookup_data()
    {
        QTest::addColumn<QString>("status");
        QTest::addColumn<QString>("inputKey");
        QTest::newRow("online-name") << QString("online") << QString("query");
        QTest::newRow("offline-editor") << QString("offline_fallback") << QString("molblock");
        QTest::newRow("cached-smiles") << QString("cached") << QString("smiles");
    }

    void savedPubChemLookup()
    {
        QFETCH(QString,status);
        QFETCH(QString,inputKey);
        const auto fixture = QUrl::fromLocalFile(QFINDTESTDATA("fixtures/r14-exploration.chemlab"));
        auto session = QJsonDocument::fromJson(bytesAt(fixture)).object()["session"].toObject();
        auto exploration = session["exploration"].toObject();
        auto results = exploration["results"].toObject();
        auto library = results["library"].toObject();
        QVERIFY(!library["rows"].toArray().isEmpty());
        auto inputs = QJsonObject{{"operation","pubchem"}};
        const auto value = inputKey == "molblock" ? session["runs"].toArray().first().toObject()["result"].toObject()["molblock"].toString()
            : inputKey == "smiles" ? QString("CCO") : QString("ethanol");
        QVERIFY(!value.isEmpty());
        inputs.insert(inputKey,value);
        library["inputs"]=inputs;
        library["operation"]="pubchem";
        library["status"]=status;
        results["library"]=library;
        exploration["results"]=results;
        session["exploration"]=exploration;

        ProjectStore store;
        const auto file = QUrl::fromLocalFile(dir.filePath("조회-"+status+".chemlab"));
        QSignalSpy saved(&store,&ProjectStore::saved), opened(&store,&ProjectStore::loaded), failed(&store,&ProjectStore::failed);
        store.save(file,session.toVariantMap());
        QTRY_COMPARE(saved.count(),1);
        store.open(file);
        QTRY_COMPARE(opened.count(),1);
        QCOMPARE(QJsonObject::fromVariantMap(opened.first().first().toMap()),session);

        const auto original = bytesAt(file);
        inputs[inputKey]=QString(32769,'C');
        library["inputs"]=inputs;
        results["library"]=library;
        exploration["results"]=results;
        session["exploration"]=exploration;
        store.save(file,session.toVariantMap());
        QTRY_COMPARE(failed.count(),1);
        QCOMPARE(bytesAt(file),original);
    }

    void migratesR10WithoutChangingScience() {
        ProjectStore store;
        const auto path = QFINDTESTDATA("fixtures/r10-butane.chemlab");
        QVERIFY(!path.isEmpty());
        const auto url = QUrl::fromLocalFile(path);
        const auto old = QJsonDocument::fromJson(bytesAt(url)).object()["session"].toObject();
        QSignalSpy loaded(&store, &ProjectStore::loaded);
        store.open(url);
        QTRY_COMPARE(loaded.size(), 1);
        auto migrated = QJsonObject::fromVariantMap(loaded.first().first().toMap());
        QVERIFY(migrated.take("reaction").toObject()["reactants"].toArray().isEmpty());
        QCOMPARE(migrated, old);
        QVERIFY(old["runs"].toArray().last().toObject()["replay_of"].toInt(-1) >= 0);
    }

    void legacySessionRoundTrip_data()
    {
        QTest::addColumn<QString>("filename");
        QTest::addColumn<int>("schema");
        QTest::newRow("xenon-reaction") << QString("r11-xenon.chemlab") << 2;
        QTest::newRow("isotope-and-atom-maps") << QString("r11-mapped.chemlab") << 2;
        QTest::newRow("five-runs-and-replay") << QString("r11-history.chemlab") << 2;
        QTest::newRow("r15-nuclear-physics") << QString("r15-physics.chemlab") << 6;
        QTest::newRow("r14-exploration-and-mechanism") << QString("r14-exploration.chemlab") << 5;
        QTest::newRow("r12-accepted-hydrolysis") << QString("r12-accepted.chemlab") << 3;
    }
    void legacySessionRoundTrip()
    {
        QFETCH(QString,filename);
        QFETCH(int,schema);
        const QString path = QFINDTESTDATA("fixtures/" + filename);
        QVERIFY(!path.isEmpty());
        const auto url = QUrl::fromLocalFile(path);
        const auto original = bytesAt(url);
        const auto root = QJsonDocument::fromJson(original).object();
        QCOMPARE(root["schema_version"].toInt(), schema);
        QCOMPARE(root["metadata"].toObject()["chemlab_version"].toString(),
                 schema == 6 ? QString("0.2.0-r15") : schema == 5 ? QString("0.2.0-r14") : schema == 3 ? QString("0.2.0-r12") : QString("0.2.0-r11"));
        const auto expected = root["session"].toObject();
        ProjectStore store;
        QSignalSpy loaded(&store, &ProjectStore::loaded), saved(&store, &ProjectStore::saved);
        store.open(url);
        QTRY_COMPARE(loaded.size(), 1);
        const auto session = loaded.takeFirst().first().toMap();
        QCOMPARE(QJsonObject::fromVariantMap(session), expected);
        const auto copy = QUrl::fromLocalFile(dir.filePath(filename));
        store.save(copy, session);
        QTRY_COMPARE(saved.size(), 1);
        const auto written = QJsonDocument::fromJson(bytesAt(copy)).object();
        QCOMPARE(written["schema_version"].toInt(), schema);
        QCOMPARE(written["min_reader_version"].toInt(), schema);
        QCOMPARE(written["session"].toObject(), expected);
        QCOMPARE(bytesAt(url), original);
    }

    void acceptedRuleRoundTrip_data()
    {
        QTest::addColumn<QString>("scope");
        QTest::newRow("complete") << QString("complete");
        QTest::newRow("partial") << QString("partial");
    }

    void simulationRoundTrip()
    {
        const QString path = QFINDTESTDATA("fixtures/r13-simulation.chemlab");
        QVERIFY(!path.isEmpty());
        const auto original = QUrl::fromLocalFile(path);
        const auto expected = QJsonDocument::fromJson(bytesAt(original)).object()["session"].toObject();
        ProjectStore store;
        QSignalSpy loaded(&store, &ProjectStore::loaded), saved(&store, &ProjectStore::saved);
        store.open(original);
        QTRY_COMPARE_WITH_TIMEOUT(loaded.size(), 1, 3000);
        const auto snapshot = loaded.takeFirst().first().toMap();
        QCOMPARE(QJsonObject::fromVariantMap(snapshot), expected);
        const auto copy = QUrl::fromLocalFile(dir.filePath("simulation-copy.chemlab"));
        store.save(copy, snapshot);
        QTRY_COMPARE(saved.size(), 1);
        const auto written = QJsonDocument::fromJson(bytesAt(copy)).object();
        QCOMPARE(written["schema_version"].toInt(), 4);
        QCOMPARE(written["min_reader_version"].toInt(), 4);
        QCOMPARE(written["session"].toObject(), expected);
        const auto state = expected["reaction"].toObject()["simulation"].toObject();
        const auto amounts = state["stoich_result"].toObject();
        QCOMPARE(amounts["gas"].toObject()["basis"].toString(), QString("theoretical"));
        QCOMPARE(amounts["measured"].toObject()["yield_percent"].toDouble(), 75.0);
        QVERIFY(state["kinetic_result"].toObject()["half_life_s"].isNull());
        QVERIFY(state["kinetic_result"].toObject()["equilibrium_constant"].isNull());
        QVERIFY(state["kinetic_result"].toObject()["points"] != state["comparison"].toObject()["points"]);
        QVERIFY(!state["comparison"].toObject()["points"].toArray().isEmpty());
        store.reset();
        store.open(copy);
        QTRY_COMPARE(loaded.size(), 1);
        QCOMPARE(QJsonObject::fromVariantMap(loaded.first().first().toMap()), expected);
    }

    void invalidSimulation_data()
    {
        QTest::addColumn<QString>("damage");
        for (auto name : {"old-schema", "wrong-units", "missing-amount", "bad-quantity-unit", "bad-selection",
                          "null-concentration", "result-type", "negative-duration", "bad-time-order", "point-count",
                          "non-numeric-rate", "bad-equation", "bad-yield", "bad-gas", "wrong-gas-basis",
                          "unmarked-gas", "bad-gas-side", "fractional-points", "zero-rate-half-life", "long-draft"})
            QTest::newRow(name) << QString(name);
    }
    void invalidSimulation()
    {
        QFETCH(QString,damage);
        const QString path = QFINDTESTDATA("fixtures/r13-simulation.chemlab");
        QVERIFY(!path.isEmpty());
        const auto original = QUrl::fromLocalFile(path);
        auto root = QJsonDocument::fromJson(bytesAt(original)).object();
        auto session = root["session"].toObject(), reaction = session["reaction"].toObject();
        auto state = reaction["simulation"].toObject(), current = state["kinetic_result"].toObject();
        auto amounts = state["stoich_result"].toObject(), reference = state["comparison"].toObject();
        auto points = reference["points"].toArray();
        auto input = reference["inputs"].toObject();
        QVERIFY(points.size() >= 2);
        auto point = points[1].toObject();
        if (damage == "old-schema") { root["schema_version"] = 3; root["min_reader_version"] = 3; }
        if (damage == "wrong-units") current["units"] = QJsonObject{{"time","min"}};
        if (damage == "missing-amount") state["amounts"] = QJsonArray{};
        if (damage == "bad-quantity-unit" || damage == "bad-selection" || damage == "long-draft") {
            auto measured = state["measured"].toObject();
            if (damage == "bad-quantity-unit") measured["unit"] = "mg";
            if (damage == "bad-selection") measured["index"] = 1.5;
            if (damage == "long-draft") measured["value"] = QString(65, QChar('1'));
            state["measured"] = measured;
        }
        if (damage == "null-concentration") point["a_m"] = QJsonValue::Null;
        if (damage == "non-numeric-rate") point["forward_m_s"] = "NaN";
        if (damage == "bad-time-order") point["time_s"] = 0;
        if (damage == "negative-duration") input["duration_s"] = -1;
        if (damage == "fractional-points") input["points"] = 4.5;
        if (damage == "zero-rate-half-life") current["half_life_s"] = 0;
        points[1] = point;
        if (damage == "point-count") points.removeLast();
        reference["points"] = points;
        reference["inputs"] = input;
        if (damage == "bad-equation") {
            auto rows = reaction["products"].toArray();
            auto first = rows[0].toObject();
            first["coefficient"] = 99;
            rows[0] = first;
            reaction["products"] = rows;
        }
        if (damage == "bad-yield" || damage == "bad-gas") {
            const QString key = damage == "bad-yield" ? "measured" : "gas";
            auto row = amounts[key].toObject();
            QVERIFY(!row.isEmpty());
            row[damage == "bad-yield" ? "yield_percent" : "pressure_atm"] = -1;
            amounts[key] = row;
        }
        if (damage == "wrong-gas-basis") {
            auto gas = amounts["gas"].toObject();
            gas["basis"] = "initial";
            amounts["gas"] = gas;
        }
        if (damage == "unmarked-gas") {
            auto submitted = amounts["inputs"].toObject();
            submitted["gas_product_indices"] = QJsonArray{};
            amounts["inputs"] = submitted;
        }
        if (damage == "bad-gas-side") {
            auto gas = state["gas"].toObject();
            gas["side"] = "both";
            state["gas"] = gas;
        }
        state["stoich_result"] = amounts;
        state["kinetic_result"] = current;
        state["comparison"] = damage == "result-type" ? QJsonValue(false) : QJsonValue(reference);
        reaction["simulation"] = state;
        session["reaction"] = reaction;
        root["session"] = session;
        const auto bad = QUrl::fromLocalFile(dir.filePath("invalid-simulation.chemlab"));
        QVERIFY(write(bad, QJsonDocument(root).toJson()));
        ProjectStore store;
        QSignalSpy saved(&store, &ProjectStore::saved), loaded(&store, &ProjectStore::loaded), failed(&store, &ProjectStore::failed);
        const auto good = QUrl::fromLocalFile(dir.filePath("current-simulation-test.chemlab"));
        store.save(good, ethanol());
        QTRY_COMPARE(saved.size(), 1);
        const auto metadata = store.metadata();
        store.open(bad);
        QTRY_COMPARE(failed.size(), 1);
        QCOMPARE(loaded.size(), 0);
        QCOMPARE(store.fileUrl(), good);
        QCOMPARE(store.metadata(), metadata);
    }
    void acceptedRuleRoundTrip()
    {
        QFETCH(QString,scope);
        const QString path = QFINDTESTDATA("fixtures/r11-mapped.chemlab");
        QVERIFY(!path.isEmpty());
        auto session = QJsonDocument::fromJson(bytesAt(QUrl::fromLocalFile(path))).object()["session"].toObject();
        auto reaction = session["reaction"].toObject();
        const QJsonObject provenance{{"rule_id", "archived.example"}, {"version", 27},
                                     {"name", QStringLiteral("보관된 규칙")}, {"mapping_scope", scope}};
        reaction["provenance"] = provenance;
        session["reaction"] = reaction;
        const auto url = QUrl::fromLocalFile(dir.filePath("accepted.chemlab"));
        ProjectStore store;
        QSignalSpy saved(&store, &ProjectStore::saved), loaded(&store, &ProjectStore::loaded);
        store.save(url, session.toVariantMap());
        QTRY_COMPARE(saved.size(), 1);
        auto written = QJsonDocument::fromJson(bytesAt(url)).object();
        QCOMPARE(written["min_reader_version"].toInt(), 3);
        QCOMPARE(written["schema_version"].toInt(), 3);
        store.open(url);
        QTRY_COMPARE(loaded.size(), 1);
        QCOMPARE(QJsonObject::fromVariantMap(loaded.takeFirst().first().toMap()), session);
    }

    void invalidProvenance_data()
    {
        QTest::addColumn<QJsonValue>("provenance");
        QTest::addColumn<QString>("invalidSide");
        QTest::addColumn<int>("schema");
        const QJsonObject valid{{"rule_id", "archived.example"}, {"version", 1},
                                {"name", "Archived example"}, {"mapping_scope", "complete"}};
        QTest::newRow("null") << QJsonValue(QJsonValue::Null) << QString() << 3;
        for (const auto key : {"rule_id", "version", "name", "mapping_scope"}) {
            auto missing = valid;
            missing.remove(key);
            QTest::newRow(key) << QJsonValue(missing) << QString() << 3;
        }
        auto changed = valid;
        changed["version"] = 1.5;
        QTest::newRow("fractional-version") << QJsonValue(changed) << QString() << 3;
        changed["version"] = 0;
        QTest::newRow("zero-version") << QJsonValue(changed) << QString() << 3;
        changed = valid;
        changed["rule_id"] = "  ";
        QTest::newRow("blank-id") << QJsonValue(changed) << QString() << 3;
        changed = valid;
        changed["mapping_scope"] = "all";
        QTest::newRow("unknown-scope") << QJsonValue(changed) << QString() << 3;
        QTest::newRow("missing-products") << QJsonValue(valid) << QString("products") << 3;
        QTest::newRow("formula-reactant") << QJsonValue(valid) << QString("reactants") << 3;
        QTest::newRow("r11-envelope") << QJsonValue(valid) << QString() << 2;
        QTest::newRow("r10-envelope") << QJsonValue(valid) << QString() << 1;
    }
    void invalidProvenance()
    {
        QFETCH(QJsonValue,provenance);
        QFETCH(QString,invalidSide);
        QFETCH(int,schema);
        const QString path = QFINDTESTDATA("fixtures/r11-mapped.chemlab");
        QVERIFY(!path.isEmpty());
        const auto original = QUrl::fromLocalFile(path);
        auto root = QJsonDocument::fromJson(bytesAt(original)).object();
        auto session = root["session"].toObject();
        auto reaction = session["reaction"].toObject();
        reaction["provenance"] = provenance;
        if (invalidSide == "products") reaction["products"] = QJsonArray{};
        if (invalidSide == "reactants")
            reaction["reactants"] = QJsonArray{QJsonObject{{"formula","CH4O"},{"coefficient",1}}};
        session["reaction"] = reaction;
        root["session"] = session;
        root["schema_version"] = schema;
        root["min_reader_version"] = schema;
        const auto url = QUrl::fromLocalFile(dir.filePath("invalid-rule.chemlab"));
        QVERIFY(write(url, QJsonDocument(root).toJson()));
        ProjectStore store;
        QSignalSpy loaded(&store, &ProjectStore::loaded), failed(&store, &ProjectStore::failed);
        store.open(original);
        QTRY_COMPARE(loaded.size(), 1);
        store.open(url);
        QTRY_COMPARE(failed.size(), 1);
        QCOMPARE(loaded.size(), 1);
        QCOMPARE(store.fileUrl(), original);
    }

    void failedSavePreservesBytes()
    {
        ProjectStore store;
        const auto url=QUrl::fromLocalFile(dir.filePath("atomic.chemlab"));
        QSignalSpy saved(&store,&ProjectStore::saved), failed(&store,&ProjectStore::failed);
        store.save(url,ethanol());
        QTRY_COMPARE(saved.size(),1);
        const auto bytes=bytesAt(url);
        auto input=ethanol(); input.remove("graph");
        store.save(url,input);
        QTRY_COMPARE(failed.size(),1);
        QCOMPARE(bytesAt(url),bytes);
        QCOMPARE(saved.size(),1);
    }
};
QTEST_GUILESS_MAIN(ProjectStoreTest)
#include "tst_projectstore.moc"
