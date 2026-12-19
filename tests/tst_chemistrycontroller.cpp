#include <QtTest>

#include "ChemistryController.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <cstdio>
#include <iostream>

class ChemistryControllerTest : public QObject {
    Q_OBJECT

private slots:
    void blankSmilesShowsValidationError();
    void simulatorCsvExport();
    void blankMolblockShowsValidationError();
    void blankImportSmilesShowsValidationError();
    void partialWorkerOutputIsBuffered();
    void malformedWorkerOutputShowsError();
    void oversizedReplyClearsRequest();
    void embeddingFailureExplainsRecovery();
    void workerStartupFailureShowsError();
    void workerCrashClearsPartialResponseBuffer();
    void workerDiagnosticIsNeverParsedAsProtocol();
    void requestTimeoutClearsWorkerState();
    void molblockResponseUpdatesResults();
    void importResponseEmitsStructureImported();
    void importResponseWithoutMolblockFails();
    void aromaticityIsExposedAndCleared();
    void malformedAromaticityIsRejected_data();
    void malformedAromaticityIsRejected();
    void staleAromaticityResponseIsIgnored();
    void ruleResponsesMatchRequest();
    void missingWorkerOverrideDoesNotFallBack();
    void timeoutKeepsWorkerBusyUntilStopped();
    void ensembleProtocolAndTimeout();
    void cancelPendingAndRunningEnsemble_data();
    void cancelPendingAndRunningEnsemble();
    void incompatibleEnsembleAndDescriptors_data();
    void incompatibleEnsembleAndDescriptors();
    void unexpectedExitDuringEnsemble();
    void restoreOfflineResultAndCompareRuns();
};

void ChemistryControllerTest::simulatorCsvExport()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    ChemistryController controller;
    const auto url = QUrl::fromLocalFile(dir.filePath(QStringLiteral("실험 결과.csv")));
    const QString csv = QStringLiteral("실험,농도 (mol/L)\r\nA,0.5\r\n");
    QVERIFY(controller.saveSimulationCsv(url, csv));
    QVERIFY(!controller.saveSimulationCsv(url, "replacement"));
    QFile file(url.toLocalFile());
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), csv.toUtf8());
    file.close();
    QVERIFY(controller.saveSimulationCsv(url, "confirmed", true));
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), QByteArray("confirmed"));
}

void ChemistryControllerTest::blankSmilesShowsValidationError()
{
    ChemistryController controller;

    controller.analyze("   ");

    QCOMPARE(controller.errorText(), QStringLiteral("분석할 SMILES를 입력하세요."));
    QVERIFY(!controller.busy());
}

void ChemistryControllerTest::blankMolblockShowsValidationError()
{
    ChemistryController controller;

    controller.analyzeMolblock("   ");

    QCOMPARE(controller.errorText(), QStringLiteral("분석할 구조를 먼저 그리세요."));
    QVERIFY(!controller.busy());
}

void ChemistryControllerTest::blankImportSmilesShowsValidationError()
{
    ChemistryController controller;

    controller.importSmiles("");

    QCOMPARE(controller.errorText(), QStringLiteral("가져올 SMILES를 입력하세요."));
    QVERIFY(!controller.busy());
}

void ChemistryControllerTest::partialWorkerOutputIsBuffered()
{
    ChemistryController controller;
    controller.m_currentRequestId = "request-1";
    controller.setBusy(true);

    controller.consumeWorkerOutput("{\"id\":\"request-1\",\"ok\":true,\"input_smiles\":\"CCO\",");
    QVERIFY(controller.busy());

    controller.consumeWorkerOutput("\"canonical_smiles\":\"CCO\",\"formula\":\"C2H6O\",\"molecular_weight_g_mol\":46.069}\n");

    QCOMPARE(controller.formula(), "C2H6O");
    QCOMPARE(controller.canonicalSmiles(), "CCO");
    QCOMPARE(controller.molecularWeight(), 46.069);
    QVERIFY(!controller.busy());
}

void ChemistryControllerTest::malformedWorkerOutputShowsError()
{
    ChemistryController controller;
    controller.m_currentRequestId = "request-2";
    controller.setBusy(true);

    controller.consumeWorkerOutput("not-json\n");

    QCOMPARE(controller.errorText(), QStringLiteral("계산 엔진 응답의 JSON 형식이 올바르지 않습니다."));
    QVERIFY(!controller.busy());
}

void ChemistryControllerTest::oversizedReplyClearsRequest()
{
    ChemistryController controller;
    controller.m_currentRequestId = "large";
    controller.setBusy(true);
    controller.consumeWorkerOutput(QByteArray(32 * 1024 * 1024, ' '));
    QVERIFY(controller.busy());
    controller.consumeWorkerOutput("x");
    QVERIFY(!controller.busy());
    QVERIFY(controller.m_standardOutputBuffer.isEmpty());
    QVERIFY(controller.errorText().contains("32 MiB"));
}

void ChemistryControllerTest::embeddingFailureExplainsRecovery()
{
    ChemistryController controller;
    controller.m_currentRequestId = "embed";
    controller.setBusy(true);
    controller.consumeWorkerOutput(R"({"id":"embed","ok":false,"error":{"code":"conformer_failed","message":"embedding failed"}})");
    controller.consumeWorkerOutput("\n");
    QVERIFY(!controller.busy());
    QVERIFY(controller.errorText().contains(QStringLiteral("입체 배치")));
}

void ChemistryControllerTest::workerStartupFailureShowsError()
{
    ChemistryController controller;
    controller.setBusy(true);

    controller.handleProcessError(QProcess::FailedToStart);

    QVERIFY(controller.errorText().contains(QStringLiteral("시작할 수 없습니다")));
    QVERIFY(!controller.busy());
}

void ChemistryControllerTest::workerCrashClearsPartialResponseBuffer()
{
    ChemistryController controller;
    controller.m_currentRequestId = "request-3";
    controller.setBusy(true);
    controller.consumeWorkerOutput("{\"id\":\"request-3\"");

    controller.onWorkerFinished(1, QProcess::CrashExit);

    QVERIFY(controller.m_standardOutputBuffer.isEmpty());
    QVERIFY(controller.m_currentRequestId.isEmpty());
    QVERIFY(!controller.busy());
}

void ChemistryControllerTest::workerDiagnosticIsNeverParsedAsProtocol()
{
    ChemistryController controller;
    controller.m_currentRequestId = "request-4";
    controller.setBusy(true);

    controller.consumeWorkerDiagnostic("{\"id\":\"request-4\",\"ok\":true}\n");

    QVERIFY(controller.busy());
    QVERIFY(controller.formula().isEmpty());
}

void ChemistryControllerTest::requestTimeoutClearsWorkerState()
{
    ChemistryController controller;
    controller.m_currentRequestId = "request-5";
    controller.m_standardOutputBuffer = "partial";
    controller.setBusy(true);

    controller.onRequestTimedOut();

    QVERIFY(controller.errorText().contains(QStringLiteral("제한 시간")));
    QVERIFY(controller.m_standardOutputBuffer.isEmpty());
    QVERIFY(controller.m_currentRequestId.isEmpty());
    QVERIFY(!controller.busy());
}

void ChemistryControllerTest::molblockResponseUpdatesResults()
{
    ChemistryController controller;
    QSignalSpy structureSpy(&controller, &ChemistryController::structureImported);

    controller.m_currentRequestId = "molblock-1";
    controller.m_requestKind = ChemistryController::RequestKind::MolblockAnalysis;
    controller.setBusy(true);

    controller.consumeWorkerOutput(
        "{\"id\":\"molblock-1\",\"ok\":true,\"input_molblock\":\"x\",\"canonical_smiles\":\"CCO\","
        "\"formula\":\"C2H6O\",\"molecular_weight_g_mol\":46.069}\n");

    QCOMPARE(controller.formula(), "C2H6O");
    QCOMPARE(controller.canonicalSmiles(), "CCO");
    QCOMPARE(controller.molecularWeight(), 46.069);
    QVERIFY(!controller.busy());
    QCOMPARE(structureSpy.count(), 0); // molblock analysis never emits import.
}

void ChemistryControllerTest::importResponseEmitsStructureImported()
{
    ChemistryController controller;
    QSignalSpy structureSpy(&controller, &ChemistryController::structureImported);

    controller.m_currentRequestId = "import-1";
    controller.m_requestKind = ChemistryController::RequestKind::SmilesImport;
    controller.setBusy(true);

    const QString molblock = QStringLiteral("ChemLab editor structure\nM  END\n");

    // The molblock itself must survive a JSON round-trip exactly.
    const QByteArray proper = QByteArrayLiteral("{\"id\":\"import-1\",\"ok\":true,\"input_smiles\":\"CCO\",")
        + "\"canonical_smiles\":\"CCO\",\"formula\":\"C2H6O\",\"molecular_weight_g_mol\":46.069,"
        + "\"molblock\":\"ChemLab editor structure\\nM  END\\n\"}\n";

    controller.consumeWorkerOutput(proper);

    QCOMPARE(controller.formula(), "C2H6O");
    QVERIFY(!controller.busy());
    QCOMPARE(structureSpy.count(), 1);
    QCOMPARE(structureSpy.first().at(0).toString(), molblock);
}

void ChemistryControllerTest::importResponseWithoutMolblockFails()
{
    ChemistryController controller;
    QSignalSpy structureSpy(&controller, &ChemistryController::structureImported);

    controller.m_currentRequestId = "import-2";
    controller.m_requestKind = ChemistryController::RequestKind::SmilesImport;
    controller.setBusy(true);

    controller.consumeWorkerOutput(
        "{\"id\":\"import-2\",\"ok\":true,\"input_smiles\":\"CCO\",\"canonical_smiles\":\"CCO\","
        "\"formula\":\"C2H6O\",\"molecular_weight_g_mol\":46.069}\n");

    QVERIFY(!controller.busy());
    QVERIFY(controller.errorText().contains(QStringLiteral("가져올 구조")));
    QCOMPARE(structureSpy.count(), 0);
}

void ChemistryControllerTest::aromaticityIsExposedAndCleared()
{
    ChemistryController controller;
    controller.m_currentRequestId = "aromatic";
    controller.m_requestKind = ChemistryController::RequestKind::MolblockAnalysis;
    controller.setBusy(true);
    controller.consumeWorkerOutput(
        "{\"id\":\"aromatic\",\"ok\":true,\"canonical_smiles\":\"c1ccccc1\","
        "\"formula\":\"C6H6\",\"molecular_weight_g_mol\":78.114,"
        "\"aromaticity\":{\"atom_count\":6,\"bonds\":[[0,1],[1,2],[2,3],[3,4],[4,5],[5,0]]}}\n");
    const auto data = controller.property("aromaticity").toMap();
    QCOMPARE(data.value("atom_count").toInt(), 6);
    QCOMPARE(data.value("bonds").toList().size(), 6);
    controller.clearResult();
    QVERIFY(controller.property("aromaticity").toMap().isEmpty());
}

void ChemistryControllerTest::malformedAromaticityIsRejected_data()
{
    QTest::addColumn<QByteArray>("aromaticity");
    QTest::newRow("not-object") << QByteArray("[]");
    QTest::newRow("fractional-count") << QByteArray("{\"atom_count\":6.5,\"bonds\":[]}");
    QTest::newRow("missing-bonds") << QByteArray("{\"atom_count\":6}");
    QTest::newRow("out-of-range") << QByteArray("{\"atom_count\":6,\"bonds\":[[0,6]]}");
    QTest::newRow("self-bond") << QByteArray("{\"atom_count\":6,\"bonds\":[[0,0]]}");
    QTest::newRow("fractional-index") << QByteArray("{\"atom_count\":6,\"bonds\":[[0,1.5]]}");
    QTest::newRow("duplicate") << QByteArray("{\"atom_count\":6,\"bonds\":[[0,1],[1,0]]}");
}

void ChemistryControllerTest::malformedAromaticityIsRejected()
{
    QFETCH(QByteArray, aromaticity);
    ChemistryController controller;
    controller.m_currentRequestId = "bad";
    controller.m_requestKind = ChemistryController::RequestKind::MolblockAnalysis;
    controller.setBusy(true);
    controller.consumeWorkerOutput(
        "{\"id\":\"bad\",\"ok\":true,\"canonical_smiles\":\"c1ccccc1\","
        "\"formula\":\"C6H6\",\"molecular_weight_g_mol\":78.114,\"aromaticity\":" + aromaticity + "}\n");
    QVERIFY(controller.errorText().contains(QStringLiteral("방향족성")));
    QVERIFY(controller.formula().isEmpty());
    QVERIFY(controller.property("aromaticity").toMap().isEmpty());
}

void ChemistryControllerTest::ruleResponsesMatchRequest()
{
    ChemistryController controller;
    controller.m_currentRequestId = "active";
    controller.m_requestKind = ChemistryController::RequestKind::RuleCandidates;
    controller.setBusy(true);
    controller.consumeWorkerOutput(R"({"id":"stale","ok":true,"reaction_rules":{"operation":"generate","status":"no_match","truncated":false,"candidates":[]}})" "\n");
    QVERIFY(controller.busy());
    QVERIFY(controller.ruleResult().isEmpty());
    controller.consumeWorkerOutput(R"({"id":"active","ok":true,"reaction_rules":{"operation":"catalog","rules":[]}})" "\n");
    QVERIFY(!controller.busy());
    QVERIFY(!controller.errorText().isEmpty());
    QVERIFY(controller.ruleResult().isEmpty());
}

void ChemistryControllerTest::staleAromaticityResponseIsIgnored()
{
    ChemistryController controller;
    controller.m_currentRequestId = "current";
    controller.setBusy(true);
    controller.consumeWorkerOutput(
        "{\"id\":\"stale\",\"ok\":true,\"canonical_smiles\":\"c1ccccc1\","
        "\"formula\":\"C6H6\",\"molecular_weight_g_mol\":78.114,"
        "\"aromaticity\":{\"atom_count\":6,\"bonds\":[[0,1]]}}\n");
    QVERIFY(controller.busy());
    QVERIFY(controller.formula().isEmpty());
    QVERIFY(controller.property("aromaticity").toMap().isEmpty());
}

void ChemistryControllerTest::missingWorkerOverrideDoesNotFallBack()
{
    ChemistryController controller;
    const bool wasSet = qEnvironmentVariableIsSet("CHEMLAB_WORKER");
    const QByteArray oldValue = qgetenv("CHEMLAB_WORKER");
    qputenv("CHEMLAB_WORKER", "missing-explicit-worker-for-test.py");
    const QString path = controller.workerPath();
    if (wasSet) qputenv("CHEMLAB_WORKER", oldValue);
    else qunsetenv("CHEMLAB_WORKER");
    QVERIFY(path.isEmpty());
}

void ChemistryControllerTest::timeoutKeepsWorkerBusyUntilStopped()
{
    ChemistryController controller;
    controller.m_worker.start(QCoreApplication::applicationFilePath(), {"--stall-worker"});
    QVERIFY(controller.m_worker.waitForStarted());
    controller.m_currentRequestId = "timed-out";
    controller.setBusy(true);
    controller.onRequestTimedOut();
    // A new request must never be sent to the process being terminated.
    QVERIFY(controller.busy() || controller.m_worker.state() == QProcess::NotRunning);
    QTRY_VERIFY(!controller.busy());
    QCOMPARE(controller.m_worker.state(), QProcess::NotRunning);
    QVERIFY(controller.errorText().contains(QStringLiteral("제한 시간")));
}

void ChemistryControllerTest::ensembleProtocolAndTimeout()
{
    ChemistryController controller;
    controller.m_worker.start(QCoreApplication::applicationFilePath(), {"--ensemble-fixture"});
    QVERIFY(controller.m_worker.waitForStarted());
    controller.generateEnsemble("input molecule", 3, 0.25, false);
    QVERIFY(controller.ensembleBusy());
    QCOMPARE(controller.m_requestTimer.interval(), 60000);
    QTRY_VERIFY(!controller.busy());
    QVERIFY2(controller.errorText().isEmpty(), qPrintable(controller.errorText()));
    QCOMPARE(controller.ensemble().value("members").toList().size(), 1);
    QCOMPARE(controller.descriptors().value("formula").toMap().value("value").toString(), "CH4");

    controller.analyze("C");
    QCOMPARE(controller.m_requestTimer.interval(), 15000);
    QTRY_VERIFY(!controller.busy());
    QVERIFY2(controller.errorText().isEmpty(), qPrintable(controller.errorText()));
    QVERIFY(controller.ensemble().isEmpty());
    QVERIFY(controller.descriptors().isEmpty()); // Legacy worker response.
    QCOMPARE(controller.formula(), "CH4");
}

void ChemistryControllerTest::cancelPendingAndRunningEnsemble_data()
{
    QTest::addColumn<bool>("waitForStart");
    QTest::addColumn<bool>("sampling");
    QTest::newRow("sampling startup") << false << true;
    QTest::newRow("sampling running") << true << true;
    QTest::newRow("during startup") << false << false;
    QTest::newRow("while running") << true << false;
}

void ChemistryControllerTest::cancelPendingAndRunningEnsemble()
{
    QFETCH(bool, waitForStart);
    ChemistryController controller;
    controller.m_worker.start(QCoreApplication::applicationFilePath(), {"--stall-worker"});
    if (waitForStart)
        QVERIFY(controller.m_worker.waitForStarted());
    QFETCH(bool, sampling);
    if (sampling)
        controller.generateSampling("cancel this", {});
    else
        controller.generateEnsemble("cancel this");
    QVERIFY(controller.ensembleBusy());
    const QString oldId = controller.m_currentRequestId;
    QVERIFY(!oldId.isEmpty());
    if (sampling) {
        QJsonObject event{{"id", "obsolete"}, {"event", "sampling_progress"}, {"attempted", 2}, {"total", 4}};
        controller.handleWorkerLine(QJsonDocument(event).toJson());
        QVERIFY(controller.samplingProgress().isEmpty());
        event.insert("id", oldId);
        controller.handleWorkerLine(QJsonDocument(event).toJson());
        QCOMPARE(controller.samplingProgress(), QStringLiteral("후보 2 / 4개"));
        QVERIFY(controller.busy());
    }
    controller.cancelEnsemble();
    QVERIFY(controller.m_currentRequestId.isEmpty());
    QVERIFY(controller.m_queuedRequest.isEmpty());
    QVERIFY(controller.busy() || controller.m_worker.state() == QProcess::NotRunning);
    controller.consumeWorkerOutput("partial abandoned line");
    QTRY_VERIFY(!controller.busy());
    QVERIFY(controller.statusText().contains(QStringLiteral("취소"), Qt::CaseInsensitive));
    QVERIFY(controller.errorText().isEmpty());
    QVERIFY(controller.m_standardOutputBuffer.isEmpty());
    QVERIFY(controller.ensemble().isEmpty());
    QVERIFY(controller.descriptors().isEmpty());

    controller.m_worker.start(QCoreApplication::applicationFilePath(), {"--ensemble-fixture"});
    QVERIFY(controller.m_worker.waitForStarted());
    controller.analyze("C");
    const QJsonObject late{{"id", oldId}, {"ok", false}, {"error", QJsonObject{{"message", "stale"}}}};
    controller.consumeWorkerOutput(QJsonDocument(late).toJson(QJsonDocument::Compact) + '\n');
    QVERIFY(controller.busy());
    QTRY_VERIFY(!controller.busy());
    QCOMPARE(controller.formula(), "CH4");
    QVERIFY(controller.errorText().isEmpty());
}

void ChemistryControllerTest::incompatibleEnsembleAndDescriptors_data()
{
    QTest::addColumn<QByteArray>("extension");
    QTest::addColumn<bool>("ensembleRequest");
    QTest::newRow("old worker omits ensemble") << QByteArray() << true;
    QTest::newRow("empty members") << QByteArray(R"(,"ensemble":{"members":[]})") << true;
    QTest::newRow("invalid member ID") << QByteArray(R"(,"ensemble":{"members":[{"id":1,"geometry":{"atoms":[]}}]})") << true;
    QTest::newRow("missing geometry") << QByteArray(R"(,"ensemble":{"members":[{"id":0}]})") << true;
    QTest::newRow("invalid descriptor value") << QByteArray(R"(,"descriptors":{"formula":{"value":{},"unit":"","method":"x","error":null}})") << false;
    QTest::newRow("missing descriptor rows") << QByteArray(R"(,"descriptors":{})") << false;
}

void ChemistryControllerTest::incompatibleEnsembleAndDescriptors()
{
    QFETCH(QByteArray, extension);
    QFETCH(bool, ensembleRequest);
    ChemistryController controller;
    controller.m_currentRequestId = "req";
    controller.m_requestKind = ensembleRequest ? ChemistryController::RequestKind::EnsembleGeneration
                                               : ChemistryController::RequestKind::MolblockAnalysis;
    controller.setBusy(true);
    controller.consumeWorkerOutput(R"({"id":"req","ok":true,"canonical_smiles":"C","formula":"CH4","molecular_weight_g_mol":16)" + extension + "}\n");
    QVERIFY(!controller.busy());
    QVERIFY(!controller.errorText().isEmpty());
    QVERIFY(controller.ensemble().isEmpty());
    QVERIFY(controller.descriptors().isEmpty());
    QVERIFY(controller.formula().isEmpty());
}

void ChemistryControllerTest::unexpectedExitDuringEnsemble()
{
    ChemistryController controller;
    controller.m_worker.start(QCoreApplication::applicationFilePath(), {"--stall-worker"});
    QVERIFY(controller.m_worker.waitForStarted());
    controller.generateEnsemble("unfinished");
    controller.m_worker.kill();
    QTRY_VERIFY(!controller.busy());
    QVERIFY(!controller.errorText().isEmpty());
    QVERIFY(controller.ensemble().isEmpty());
    QVERIFY(controller.m_queuedRequest.isEmpty());
    QVERIFY(!controller.m_requestTimer.isActive());
}

static int runEnsembleFixture()
{
    std::string line;
    while (std::getline(std::cin, line)) {
        const auto request = QJsonDocument::fromJson(QByteArray::fromStdString(line)).object();
        QJsonObject response{{"id", request.value("id")}, {"ok", true}, {"canonical_smiles", "C"},
                             {"formula", "CH4"}, {"molecular_weight_g_mol", 16.043}};
        bool valid = request.value("include_descriptors").toBool();
        if (request.contains("ensemble")) {
            const QJsonObject options{{"count", 3}, {"prune_rms", 0.25}, {"optimize", false}};
            valid = valid && request.value("ensemble").toObject() == options
                    && request.value("molblock").toString() == "input molecule";
            QJsonObject descriptors;
            for (const char *key : {"formula", "molecular_weight", "exact_mass", "logp", "tpsa",
                                    "hbd", "hba", "rotatable_bonds", "ring_count", "fraction_csp3"}) {
                const QJsonValue value = QByteArray(key) == "formula" ? QJsonValue("CH4") : QJsonValue(0);
                descriptors.insert(key, QJsonObject{{"value", value}, {"unit", ""}, {"method", "fixture"},
                                                    {"error", QJsonValue::Null}});
            }
            response.insert("descriptors", descriptors);
            const QJsonObject geometry{{"units", "angstrom"}, {"atoms", QJsonArray{QJsonObject{{"id", 0}, {"element","C"}, {"x",0}, {"y",0}, {"z",0}}}}, {"bonds", QJsonArray{}}};
            response.insert("ensemble", QJsonObject{{"members", QJsonArray{QJsonObject{{"id", 0}, {"geometry", geometry}}}}});
        } else {
            valid = valid && request.value("smiles").toString() == "C";
        }
        if (!valid) {
            response.insert("ok", false);
            response.insert("error", QJsonObject{{"message", "Incorrect request fields"}});
        }
        std::cout << QJsonDocument(response).toJson(QJsonDocument::Compact).toStdString() << std::endl;
    }
    return 0;
}

void ChemistryControllerTest::restoreOfflineResultAndCompareRuns()
{
    ChemistryController controller;
    QVariantMap data{{"formula","C2H6O"},{"canonical_smiles","CCO"},{"molecular_weight_g_mol",46.069},
                     {"rdkit_version","foreign-version"},{"input_smiles","CCO"}};
    QString error;
    QVERIFY(ChemistryController::validateProjectResult(data,{},&error));
    QVERIFY(controller.restoreProjectResult(data));
    QCOMPARE(controller.formula(),QString("C2H6O"));
    QCOMPARE(controller.projectResult(),data);
    QCOMPARE(controller.m_worker.state(),QProcess::NotRunning);
    data["molecular_weight_g_mol"] = "bad";
    QVERIFY(!ChemistryController::validateProjectResult(data,{},&error));
    QVERIFY(!error.isEmpty());

    const auto run = [](QString field, double energy, int count) {
        const QVariantMap stats{{"force_field",field},{"absolute",QVariantMap{{"min",energy}}}};
        const QVariantMap sample{{"source",QVariantMap{{"input_molblock","same"}}},{"rdkit_version","v"},
                                 {"counts",QVariantMap{{"retained",count}}},{"energy_groups",QVariantList{stats}}};
        return QVariantMap{{"ensemble",QVariantMap{{"sampling",sample}}}};
    };
    const auto original = run("MMFF94",-1,1);
    QVERIFY(controller.compareSamplingRuns(original,run("MMFF94",-2,2)).contains("Δ -1"));
    QVERIFY(controller.compareSamplingRuns(original,run("UFF",-2,2)).contains("No common scored force field"));
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (app.arguments().contains("--stall-worker"))
        return app.exec();
    if (app.arguments().contains("--ensemble-fixture"))
        return runEnsembleFixture();
    ChemistryControllerTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_chemistrycontroller.moc"
