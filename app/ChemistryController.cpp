#include "ChemistryController.h"
#include "ConformerModel.h"
#include "EnsembleModel.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QLockFile>
#include <QStandardPaths>
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QProcessEnvironment>
#include <QUuid>
#include <QDebug>
#include <QJsonArray>
#include <QSet>
#include <cmath>
#include <limits>

namespace {
void recordDiagnostic(const QString &message)
{
    const auto folder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (folder.isEmpty() || !QDir().mkpath(folder)) return;
    QFile file(QDir(folder).filePath("worker-diagnostics.log"));
    QLockFile lock(file.fileName()+".lock");
    if (!lock.tryLock()) return;
    const auto mode = file.size() >= 256*1024 ? QIODevice::Truncate : QIODevice::Append;
    if (file.open(QIODevice::WriteOnly | mode)) {
        file.write(QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toUtf8() + " "
                   + message.left(2048).toUtf8() + '\n');
    }
}

bool validCoordinates(const QJsonObject &data)
{
    const auto atoms = data.value("atoms").toArray();
    if (data.value("units").toString() != "angstrom" || atoms.isEmpty()
        || atoms.size() > 200 || !data.value("bonds").isArray())
        return false;
    for (const auto &atom : atoms) {
        const auto item = atom.toObject();
        if (item.value("element").toString().isEmpty())
            return false;
        for (const char *axis : {"x", "y", "z"}) {
            const auto coordinate = item.value(axis);
            if (!coordinate.isDouble() || !std::isfinite(coordinate.toDouble()))
                return false;
        }
    }
    for (const auto &bond : data.value("bonds").toArray()) {
        const auto item = bond.toObject();
        const int a = item.value("from").toInt(-1), b = item.value("to").toInt(-1);
        if (a < 0 || b < 0 || a >= atoms.size() || b >= atoms.size() || a == b)
            return false;
    }
    return true;
}

bool validDescriptors(const QJsonObject &descriptors)
{
    for (const QString &key : {"formula", "molecular_weight", "exact_mass", "logp", "tpsa",
                               "hbd", "hba", "rotatable_bonds", "ring_count", "fraction_csp3"}) {
        const auto row = descriptors.value(key).toObject();
        const auto value = row.value("value");
        const auto error = row.value("error");
        if (!row.value("unit").isString() || row.value("method").toString().isEmpty())
            return false;
        if (value.isNull()) {
            if (error.toString().trimmed().isEmpty())
                return false;
        } else if (!error.isNull() || (key == "formula" ? value.toString().isEmpty()
                                       : !value.isDouble() || !std::isfinite(value.toDouble()))) {
            return false;
        }
    }
    return true;
}

bool validEnsemble(const QJsonObject &ensemble)
{
    const auto members = ensemble.value("members").toArray();
    if (members.isEmpty() || members.size() > 40)
        return false;
    for (qsizetype i = 0; i < members.size(); ++i) {
        const auto member = members[i].toObject();
        if (member.value("id").toInt(-1) != i
            || !validCoordinates(member.value("geometry").toObject()))
            return false;
    }
    return true;
}

bool matchesProjectGraph(const QJsonObject &geometry, const QVariantMap &graph)
{
    const auto atoms = graph.value("atoms").toList();
    const auto points = geometry.value("atoms").toArray();
    QMap<QPair<int,int>,int> bonds;
    for (const auto &entry : graph.value("bonds").toList()) {
        const auto edge = entry.toMap();
        const int a = edge.value("from").toInt(), b = edge.value("to").toInt();
        bonds.insert({qMin(a,b),qMax(a,b)},edge.value("order").toInt());
    }
    for (const auto &entry : geometry.value("bonds").toArray()) {
        const auto edge = entry.toObject();
        const int from = edge.value("from").toInt(-1), to = edge.value("to").toInt(-1);
        if (from < 0 || to < 0 || from >= points.size() || to >= points.size()) return false;
        const int i = points[from].toObject().value("source_index").toInt(-1);
        const int j = points[to].toObject().value("source_index").toInt(-1);
        if (i < 0 || j < 0) continue; // RDKit-added hydrogen.
        if (i >= atoms.size() || j >= atoms.size()) return false;
        const int a = atoms[i].toMap().value("id").toInt(), b = atoms[j].toMap().value("id").toInt();
        const int order = bonds.take({qMin(a,b),qMax(a,b)});
        const auto computedOrder = edge.value("order").toDouble();
        if (!order || (order != computedOrder && !(computedOrder == 1.5 && order <= 2))) return false;
    }
    return bonds.isEmpty();
}
} // namespace

ChemistryController::ChemistryController(QObject *parent)
    : QObject(parent)
    , m_requestTimer(this)
{
    m_worker.setProcessChannelMode(QProcess::SeparateChannels);
    connect(&m_worker, &QProcess::started, this, &ChemistryController::onWorkerStarted);
    connect(&m_worker, &QProcess::readyReadStandardOutput, this, &ChemistryController::onWorkerStandardOutput);
    connect(&m_worker, &QProcess::readyReadStandardError, this, &ChemistryController::onWorkerStandardError);
    connect(&m_worker, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this, &ChemistryController::onWorkerFinished);
    connect(&m_worker, &QProcess::errorOccurred, this, &ChemistryController::handleProcessError);
    m_requestTimer.setSingleShot(true);
    connect(&m_requestTimer, &QTimer::timeout, this, &ChemistryController::onRequestTimedOut);
}

ChemistryController::~ChemistryController()
{
    if (m_worker.state() == QProcess::NotRunning) {
        return;
    }

    m_worker.closeWriteChannel();
    m_worker.terminate();
    if (!m_worker.waitForFinished(1500)) {
        m_worker.kill();
        m_worker.waitForFinished(1500);
    }
}

bool ChemistryController::busy() const { return m_busy; }
QString ChemistryController::statusText() const { return m_statusText; }
QString ChemistryController::errorText() const { return m_errorText; }
QString ChemistryController::formula() const { return m_formula; }
double ChemistryController::molecularWeight() const { return m_molecularWeight; }
QString ChemistryController::canonicalSmiles() const { return m_canonicalSmiles; }

bool ChemistryController::ensembleBusy() const
{
    return m_busy && (m_requestKind == RequestKind::EnsembleGeneration || m_requestKind == RequestKind::Sampling);
}

void ChemistryController::rejectInput(const QString &message)
{
    clearResult();
    setErrorText(message);
    setStatusText(QStringLiteral("입력이 필요합니다."));
}

void ChemistryController::analyze(const QString &smiles)
{
    if (m_busy)
        return;
    if (smiles.trimmed().isEmpty()) {
        rejectInput(QStringLiteral("분석할 SMILES를 입력하세요."));
        return;
    }
    beginRequest(RequestKind::SmilesAnalysis, {{"smiles", smiles}});
}

void ChemistryController::analyzeMolblock(const QString &molblock, bool generateConformer)
{
    if (m_busy)
        return;
    if (molblock.trimmed().isEmpty()) {
        rejectInput(QStringLiteral("분석할 구조를 먼저 그리세요."));
        return;
    }
    QJsonObject request{{"molblock", molblock}, {"include_aromaticity", true}};
    if (generateConformer)
        request.insert("include_conformer", true);
    beginRequest(generateConformer ? RequestKind::ConformerGeneration : RequestKind::MolblockAnalysis,
                 request);
}

void ChemistryController::importSmiles(const QString &smiles)
{
    if (m_busy)
        return;
    if (smiles.trimmed().isEmpty()) {
        rejectInput(QStringLiteral("가져올 SMILES를 입력하세요."));
        return;
    }
    beginRequest(RequestKind::SmilesImport, {{"smiles", smiles}, {"include_aromaticity", true},
                                             {"include_molblock", true}});
}

void ChemistryController::generateEnsemble(const QString &molblock, int count,
                                          double pruneRms, bool optimize)
{
    if (m_busy)
        return;
    if (molblock.trimmed().isEmpty()) {
        rejectInput(QStringLiteral("구조 집합을 생성할 분자를 먼저 그리세요."));
        return;
    }
    const QJsonObject options{{"count", count}, {"prune_rms", pruneRms}, {"optimize", optimize}};
    beginRequest(RequestKind::EnsembleGeneration, {{"molblock", molblock}, {"ensemble", options}});
}

void ChemistryController::generateSampling(const QString &molblock, const QVariantMap &settings)
{
    if (m_busy)
        return;
    if (molblock.trimmed().isEmpty()) {
        rejectInput(QStringLiteral("샘플링할 분자 구조를 먼저 그리세요."));
        return;
    }
    beginRequest(RequestKind::Sampling, {{"molblock", molblock}, {"sampling", QJsonObject::fromVariantMap(settings)}});
}

bool ChemistryController::saveSampling(const QUrl &url, bool overwrite)
{
    auto report = m_ensemble.value("sampling").toMap();
    const auto path = url.toLocalFile();
    const auto csv = report.take("csv").toString().toUtf8();
    const auto suffix = QFileInfo(path).suffix().toLower();
    if (report.isEmpty() || path.isEmpty() || (suffix != "json" && suffix != "csv")
        || (suffix == "csv" && csv.isEmpty()) || (!overwrite && QFileInfo::exists(path))) {
        setErrorText(QStringLiteral("샘플링 결과를 저장할 로컬 .csv 또는 .json 파일을 선택하세요."));
        return false;
    }
    const QByteArray bytes = suffix == "csv" ? csv : QJsonDocument(QJsonObject::fromVariantMap(report)).toJson();
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        setErrorText(file.errorString());
        return false;
    }
    setErrorText({});
    return true;
}

void ChemistryController::cancelEnsemble()
{
    if (ensembleBusy())
        stopCurrentRequest(QStringLiteral("구조 집합 생성을 취소했습니다."), {});
}

void ChemistryController::analyzeReaction(const QVariantMap &reaction)
{
    if (!m_busy)
        beginRequest(RequestKind::Reaction, {{"reaction", QJsonObject::fromVariantMap(reaction)}});
}

void ChemistryController::requestWorkspaceTool(const QString &name, const QVariantMap &payload)
{
    if (m_busy)
        return;
    m_workspaceTool = name;
    beginRequest(RequestKind::WorkspaceTool, {{name, QJsonObject::fromVariantMap(payload)}});
}

void ChemistryController::physics(const QVariantMap &request) { requestWorkspaceTool("physics", request); }
void ChemistryController::explore(const QVariantMap &request) { requestWorkspaceTool("exploration", request); }
void ChemistryController::mechanism(const QVariantMap &request) { requestWorkspaceTool("mechanism", request); }
void ChemistryController::depict(const QVariantMap &request) { requestWorkspaceTool("depiction", request); }

void ChemistryController::cancel()
{
    if (m_busy && !m_stopping)
        stopCurrentRequest(QStringLiteral("요청을 취소했습니다."), {});
}

void ChemistryController::requestSimulation(const QVariantMap &request)
{
    if (m_busy)
        return;
    m_simulationOperation = request.value("operation").toString();
    beginRequest(RequestKind::Simulation, {{"simulation", QJsonObject::fromVariantMap(request)}});
}

bool ChemistryController::saveSimulationCsv(const QUrl &url, const QString &text, bool overwrite)
{
    const QString path = url.toLocalFile();
    if (text.isEmpty() || path.isEmpty() || !path.endsWith(".csv", Qt::CaseInsensitive)
        || (!overwrite && QFileInfo::exists(path))) {
        setErrorText(QStringLiteral("저장할 CSV 파일 경로와 계산 결과를 확인하세요."));
        return false;
    }
    QSaveFile file(path);
    const auto bytes = text.toUtf8();
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        setErrorText(file.errorString());
        return false;
    }
    setErrorText({});
    return true;
}

void ChemistryController::requestRules(const QVariantMap &request)
{
    if (m_busy)
        return;
    const auto operation = request.value("operation").toString();
    if (operation != "catalog" && operation != "generate") {
        rejectInput(QStringLiteral("지원하지 않는 교육용 반응 규칙 작업입니다."));
        return;
    }
    const auto kind = operation == "catalog" ? RequestKind::RuleCatalog : RequestKind::RuleCandidates;
    beginRequest(kind, {{"reaction_rules", QJsonObject::fromVariantMap(request)}});
}

void ChemistryController::beginRequest(RequestKind kind, QJsonObject request)
{
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    request.insert("id", id);
    if (kind != RequestKind::WorkspaceTool && kind != RequestKind::Simulation && kind != RequestKind::Reaction && kind != RequestKind::RuleCatalog && kind != RequestKind::RuleCandidates) {
        request.insert("include_descriptors", true);
        request.insert("include_provenance", true);
    }
    m_currentRequestId = id;
    m_requestKind = kind;
    m_queuedRequest = QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n';
    m_samplingProgress.clear();
    if (kind == RequestKind::EnsembleGeneration || kind == RequestKind::Sampling)
        m_requestTimer.start(60000);
    setBusy(true);
    if (m_currentRequestId != id)
        return;
    clearResult();
    setErrorText({});
    if (m_currentRequestId != id)
        return;
    if (m_worker.state() == QProcess::Running)
        sendQueuedRequest();
    else if (m_worker.state() == QProcess::NotRunning)
        startWorker();
}

void ChemistryController::startWorker()
{
    const QString bundledWorker = QDir(QCoreApplication::applicationDirPath())
                                      .filePath("worker/ChemLabWorker.exe");
    const bool useBundledWorker = qEnvironmentVariableIsEmpty("CHEMLAB_WORKER")
                                  && QFileInfo(bundledWorker).isExecutable();
    const QString scriptPath = useBundledWorker ? QString() : workerPath();
    if (!useBundledWorker && scriptPath.isEmpty()) {
        failCurrentRequest(QStringLiteral("계산 엔진 스크립트를 찾을 수 없습니다. CHEMLAB_WORKER에 스크립트 경로를 지정하세요."));
        return;
    }

    setStatusText(QStringLiteral("로컬 계산 엔진 시작 중…"));
    if (m_queuedRequest.isEmpty())
        return;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert("PYTHONUNBUFFERED", "1");
    m_worker.setProcessEnvironment(environment);
    m_worker.setProgram(useBundledWorker ? bundledWorker : pythonExecutable());
    m_worker.setArguments(useBundledWorker ? QStringList{} : QStringList{"-u", scriptPath});
    m_worker.start();
}

void ChemistryController::sendQueuedRequest()
{
    if (m_queuedRequest.isEmpty())
        return;
    if (m_worker.write(m_queuedRequest) < 0) {
        stopCurrentRequest(QStringLiteral("계산 실패"), QStringLiteral("계산 엔진에 요청을 보낼 수 없습니다."));
        return;
    }
    m_queuedRequest.clear();
    if (!ensembleBusy())
        m_requestTimer.start(15000);
    if (ensembleBusy())
        setStatusText(QStringLiteral("RDKit으로 3D 구조 집합 생성 중…"));
    else if (m_requestKind == RequestKind::SmilesImport)
        setStatusText(QStringLiteral("RDKit으로 구조 가져오는 중…"));
    else
        setStatusText(QStringLiteral("계산 중…"));
}

void ChemistryController::onWorkerStarted()
{
    if (m_stopping) {
        m_worker.kill();
        return;
    }
    sendQueuedRequest();
}

void ChemistryController::onWorkerStandardOutput()
{
    consumeWorkerOutput(m_worker.readAllStandardOutput());
}

void ChemistryController::onWorkerStandardError()
{
    consumeWorkerDiagnostic(m_worker.readAllStandardError());
}

void ChemistryController::consumeWorkerDiagnostic(const QByteArray &diagnostic)
{
    if (!diagnostic.isEmpty()) {
        const auto detail = QString::fromUtf8(diagnostic.left(8192)).trimmed();
        recordDiagnostic(detail);
        qWarning().noquote() << "Chemistry worker:" << detail;
    }
}

void ChemistryController::onWorkerFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    if (m_stopping) {
        m_stopping = false;
        setBusy(false);
        return;
    }
    if (m_busy) {
        const QString detail = exitStatus == QProcess::CrashExit
            ? QStringLiteral("계산 엔진이 예기치 않게 종료되었습니다.")
            : QStringLiteral("응답을 받기 전에 계산 엔진이 종료되었습니다(종료 코드 %1).").arg(exitCode);
        failCurrentRequest(detail);
    }
}

void ChemistryController::clearRequestState()
{
    m_queuedRequest.clear();
    m_standardOutputBuffer.clear();
    m_currentRequestId.clear();
    m_requestKind = RequestKind::None;
    m_requestTimer.stop();
}

void ChemistryController::failCurrentRequest(const QString &message)
{
    clearRequestState();
    clearResult();
    setErrorText(message);
    setStatusText(QStringLiteral("계산 실패"));
    setBusy(false);
}

void ChemistryController::handleProcessError(QProcess::ProcessError error)
{
    if (error == QProcess::FailedToStart) {
        // Qt emits no finished signal when process startup fails.
        if (m_stopping) {
            m_stopping = false;
            setBusy(false);
        } else if (m_busy) {
            failCurrentRequest(QStringLiteral("계산 엔진을 시작할 수 없습니다. CHEMLAB_PYTHON과 CHEMLAB_WORKER 경로를 확인하세요."));
        }
        return;
    }
    // A crash delivers finished next. Keep busy until then so a retry
    // cannot start while the old process is still being torn down.
    if (error != QProcess::Crashed && m_busy && !m_stopping)
        stopCurrentRequest(QStringLiteral("계산 실패"), QStringLiteral("계산 엔진과 통신할 수 없습니다."));
}

void ChemistryController::stopCurrentRequest(const QString &status, const QString &error)
{
    // Invalidate queued writes, the ID, and partial reads before killing the process.
    clearRequestState();
    m_stopping = m_worker.state() != QProcess::NotRunning;
    clearResult();
    setErrorText(error);
    setStatusText(status);
    if (m_stopping)
        m_worker.kill();
    else
        setBusy(false);
}

void ChemistryController::onRequestTimedOut()
{
    if (m_busy && !m_stopping) {
        const int seconds = ensembleBusy() ? 60 : 15;
        stopCurrentRequest(QStringLiteral("계산 실패"),
                           QStringLiteral("계산 엔진이 제한 시간 %1초 안에 응답하지 않았습니다.").arg(seconds));
    }
}

void ChemistryController::consumeWorkerOutput(const QByteArray &chunk)
{
    if (m_currentRequestId.isEmpty())
        return;
    // The largest supported persisted analysis fits within the project size bound.
    if (m_standardOutputBuffer.size() + chunk.size() > 32 * 1024 * 1024) {
        stopCurrentRequest(QStringLiteral("계산 실패"),QStringLiteral("계산 결과가 32 MiB 한도를 초과했습니다. 후보 수를 줄이세요."));
        return;
    }
    m_standardOutputBuffer.append(chunk);
    qsizetype newline = -1;
    while ((newline = m_standardOutputBuffer.indexOf('\n')) >= 0) {
        const QByteArray line = m_standardOutputBuffer.left(newline).trimmed();
        m_standardOutputBuffer.remove(0, newline + 1);
        if (!line.isEmpty()) {
            handleWorkerLine(line);
        }
    }
}

void ChemistryController::handleWorkerLine(const QByteArray &line)
{
    if (!m_busy || m_currentRequestId.isEmpty()) {
        qWarning() << "Ignoring chemistry response without an active request";
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(line, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        failCurrentRequest(QStringLiteral("계산 엔진 응답의 JSON 형식이 올바르지 않습니다."));
        return;
    }

    const QJsonObject response = document.object();
    const QString responseId = response.value("id").toString();
    if (responseId.isEmpty()) {
        failCurrentRequest(QStringLiteral("계산 엔진 응답에 요청 ID가 없습니다."));
        return;
    }
    if (responseId != m_currentRequestId) {
        qWarning() << "Ignoring chemistry response for unknown request" << responseId;
        return;
    }
    if (m_requestKind == RequestKind::Sampling && response.value("event") == "sampling_progress") {
        const int attempted = response.value("attempted").toInt(-1);
        const int total = response.value("total").toInt(-1);
        if (attempted < 0 || total < 1 || total > 40 || attempted > total) {
            failCurrentRequest(QStringLiteral("샘플링 진행 정보가 올바르지 않습니다."));
            return;
        }
        m_samplingProgress = QStringLiteral("후보 %1 / %2개").arg(attempted).arg(total);
        emit stateChanged();
        return;
    }
    if (!response.value("ok").isBool()) {
        failCurrentRequest(QStringLiteral("계산 엔진 응답에 성공 여부가 없습니다."));
        return;
    }
    if (!response.value("ok").toBool()) {
        const QJsonObject error = response.value("error").toObject();
        const QString code = error.value("code").toString();
        QString message = error.value("message").toString(QStringLiteral("분석을 완료할 수 없습니다."));
        recordDiagnostic(code + " " + message);
        if (code == "unsupported_conformer")
            message = message.contains("wildcard")
                ? QStringLiteral("3D 구조를 만들려면 모든 원자의 원소를 지정하세요.")
                : QStringLiteral("3D 계산은 수소 포함 200원자 이하의 연결된 단일 구조를 지원합니다.");
        else if (code == "conformer_failed")
            message = QStringLiteral("주어진 조건에서 3D 좌표를 만들 수 없습니다. 결합과 입체 배치를 확인하세요.");
        else if (code == "calculation_error")
            message = QStringLiteral("분자 특성을 계산할 수 없습니다. 구조를 확인하거나 다른 예제로 시도하세요.");
        else if (code == "invalid_smiles" || code == "invalid_molblock") {
            qWarning().noquote() << "Chemistry worker:" << code << message;
            message = code == "invalid_smiles"
                ? QStringLiteral("SMILES를 읽을 수 없습니다. 원소 기호, 괄호와 고리 번호를 확인하세요.")
                : QStringLiteral("Molfile 구조를 읽을 수 없습니다. 원자가와 결합을 확인하세요.");
        }
        failCurrentRequest(message);
        return;
    }

    if (m_requestKind == RequestKind::WorkspaceTool) {
        const auto result = response.value(m_workspaceTool).toObject();
        if (result.isEmpty()) {
            failCurrentRequest(QStringLiteral("계산 결과가 비어 있습니다."));
            return;
        }
        m_workspaceResult = result.toVariantMap();
        clearRequestState();
        setStatusText(QStringLiteral("계산 완료"));
        setBusy(false);
        emit resultChanged();
        return;
    }
    if (m_requestKind == RequestKind::Simulation) {
        const auto result = response.value("simulation").toObject();
        if (result.isEmpty() || result.value("operation") != m_simulationOperation) {
            failCurrentRequest(QStringLiteral("시뮬레이션 응답 형식이 올바르지 않습니다."));
            return;
        }
        m_simulationResult = result.toVariantMap();
        clearRequestState();
        setStatusText(QStringLiteral("계산 완료"));
        setBusy(false);
        emit resultChanged();
        return;
    }
    if (m_requestKind == RequestKind::RuleCatalog || m_requestKind == RequestKind::RuleCandidates) {
        const auto result = response.value("reaction_rules").toObject();
        const bool catalog = m_requestKind == RequestKind::RuleCatalog;
        const bool valid = catalog
            ? result.value("operation") == "catalog" && result.value("rules").isArray()
            : result.value("operation") == "generate" && result.value("candidates").isArray()
                && result.value("status").isString() && result.value("truncated").isBool();
        if (!valid) {
            failCurrentRequest(QStringLiteral("교육용 반응 규칙 결과의 형식이 올바르지 않습니다."));
            return;
        }
        m_ruleResult = result.toVariantMap();
        clearRequestState();
        setStatusText(QStringLiteral("교육용 반응 규칙 계산 완료"));
        setBusy(false);
        emit resultChanged();
        return;
    }
    if (m_requestKind == RequestKind::Reaction) {
        const auto result = response.value("reaction").toObject();
        if (!result.value("balanced").isBool() || !result.value("rows").isArray()) {
            failCurrentRequest(QStringLiteral("계산 엔진이 반환한 반응 결과의 형식이 올바르지 않습니다."));
            return;
        }
        m_reactionResult = result.toVariantMap();
        clearRequestState();
        setStatusText(QStringLiteral("반응식 분석 완료"));
        setBusy(false);
        emit resultChanged();
        return;
    }

    const QString formula = response.value("formula").toString();
    const QString canonical = response.value("canonical_smiles").toString();
    const QJsonValue weight = response.value("molecular_weight_g_mol");
    if (formula.isEmpty() || canonical.isEmpty() || !weight.isDouble()) {
        failCurrentRequest(QStringLiteral("계산 엔진 응답에 필수 결과 항목이 없습니다."));
        return;
    }

    QString importedMolblock;
    if (m_requestKind == RequestKind::SmilesImport) {
        importedMolblock = response.value("molblock").toString();
        if (importedMolblock.trimmed().isEmpty()) {
            failCurrentRequest(QStringLiteral("계산 엔진 응답에 가져올 구조가 없습니다."));
            return;
        }
    }

    QVariantMap aromaticity;
    if (response.contains("aromaticity")) {
        const auto value = response.value("aromaticity");
        const auto object = value.toObject();
        const auto count = object.value("atom_count");
        const int n = count.toInt(-1);
        bool valid = value.isObject() && count.isDouble() && count.toDouble() == n
                     && n >= 0 && n <= 999 && object.value("bonds").isArray();
        QSet<QString> seen;
        for (const auto &entry : object.value("bonds").toArray()) {
            const auto pair = entry.toArray();
            if (pair.size() != 2) { valid = false; break; }
            const int a = pair[0].toInt(-1), b = pair[1].toInt(-1);
            const QString key = QString::number(qMin(a, b)) + ":" + QString::number(qMax(a, b));
            if (!pair[0].isDouble() || !pair[1].isDouble() || pair[0].toDouble() != a
                || pair[1].toDouble() != b || a < 0 || b < 0 || a >= n || b >= n
                || a == b || seen.contains(key)) { valid = false; break; }
            seen.insert(key);
        }
        if (!valid) {
            failCurrentRequest(QStringLiteral("계산 엔진이 반환한 방향족성 정보가 올바르지 않습니다."));
            return;
        }
        aromaticity = object.toVariantMap();
    }
    QVariantMap descriptors;
    if (response.contains("descriptors")) {
        const auto data = response.value("descriptors").toObject();
        if (!validDescriptors(data)) {
            failCurrentRequest(QStringLiteral("계산 엔진이 반환한 분자 특성 정보가 올바르지 않습니다."));
            return;
        }
        descriptors = data.toVariantMap();
    }
    QVariantMap conformer;
    if (m_requestKind == RequestKind::ConformerGeneration) {
        const auto data = response.value("conformer").toObject();
        if (!validCoordinates(data)) {
            failCurrentRequest(QStringLiteral("계산 엔진이 반환한 3D 구조 좌표가 올바르지 않습니다."));
            return;
        }
        conformer = data.toVariantMap();
    }
    QVariantMap ensemble;
    if (ensembleBusy()) {
        const auto data = response.value("ensemble").toObject();
        if (!validEnsemble(data) || (m_requestKind == RequestKind::Sampling
                                    && !data.value("sampling").isObject())) {
            failCurrentRequest(QStringLiteral("3D 구조 집합 결과가 없거나 형식이 올바르지 않습니다."));
            return;
        }
        ensemble = data.toVariantMap();
    }
    m_projectResult = response.toVariantMap();
    m_projectResult.remove("id");
    m_projectResult.remove("ok");
    m_descriptors = descriptors;
    m_ensemble = ensemble;
    m_conformer = conformer;
    m_aromaticity = aromaticity;
    m_formula = formula;
    m_canonicalSmiles = canonical;
    m_molecularWeight = weight.toDouble();
    clearRequestState();
    setStatusText(QStringLiteral("분석 완료"));
    setBusy(false);
    emit resultChanged();
    if (!importedMolblock.isEmpty()) {
        emit structureImported(importedMolblock);
    }
}

QString ChemistryController::workerPath() const
{
    const QString configured = qEnvironmentVariable("CHEMLAB_WORKER");
    if (!configured.isEmpty()) {
        return QFileInfo(configured).isFile() ? configured : QString();
    }

    const QString deployedRelative = QDir(QCoreApplication::applicationDirPath()).filePath("../engines/chemistry/worker.py");
    if (QFileInfo::exists(deployedRelative)) {
        return deployedRelative;
    }

    const QString sourceRelative = QDir::current().filePath("engines/chemistry/worker.py");
    return QFileInfo::exists(sourceRelative) ? sourceRelative : QString();
}

QString ChemistryController::pythonExecutable() const
{
    const QString configured = qEnvironmentVariable("CHEMLAB_PYTHON");
    return configured.isEmpty() ? QStringLiteral("python") : configured;
}

void ChemistryController::setBusy(bool busy)
{
    if (m_busy != busy) {
        m_busy = busy;
        emit stateChanged();
    }
}

void ChemistryController::setStatusText(const QString &status)
{
    if (m_statusText != status) {
        m_statusText = status;
        emit stateChanged();
    }
}

void ChemistryController::setErrorText(const QString &error)
{
    if (m_errorText != error) {
        m_errorText = error;
        emit errorChanged();
    }
}

void ChemistryController::clearResult()
{
    m_projectResult.clear();
    m_descriptors.clear();
    m_workspaceResult.clear();
    m_simulationResult.clear();
    m_ruleResult.clear();
    m_reactionResult.clear();
    m_ensemble.clear();
    m_aromaticity.clear();
    m_conformer.clear();
    m_formula.clear();
    m_canonicalSmiles.clear();
    m_molecularWeight = 0.0;
    emit resultChanged();
}

bool ChemistryController::validateProjectResult(const QVariantMap &result, const QVariantMap &graph, QString *error)
{
    const auto reject = [error](const QString &message) {
        if (error) *error = message;
        return false;
    };
    if (result.isEmpty())
        return true;
    const auto data = QJsonObject::fromVariantMap(result);
    if (data.value("formula").toString().isEmpty() || data.value("canonical_smiles").toString().isEmpty()
        || !data.value("molecular_weight_g_mol").isDouble() || data.value("molecular_weight_g_mol").toDouble() < 0
        || data.value("rdkit_version").toString().isEmpty())
        return reject("Cached result lacks molecular identity, mass or RDKit version.");
    if (data.contains("descriptors") && !validDescriptors(data.value("descriptors").toObject()))
        return reject("Invalid cached descriptors.");
    const auto atoms = graph.value("atoms").toList();
    ConformerModel geometry;
    if (data.contains("conformer") && (atoms.isEmpty() || !geometry.load(result.value("conformer").toMap(), atoms)
                                    || !matchesProjectGraph(data.value("conformer").toObject(),graph)))
        return reject("Invalid cached geometry or source mapping: " + geometry.errorString());
    if (!data.contains("ensemble"))
        return true;
    EnsembleModel model(&geometry);
    const auto ensemble = data.value("ensemble").toObject();
    if (atoms.isEmpty() || !validEnsemble(ensemble) || !model.load(result.value("ensemble").toMap(), atoms))
        return reject("Invalid cached ensemble: " + model.errorString());
    const auto first = ensemble.value("members").toArray().first().toObject().value("geometry").toObject();
    if (!matchesProjectGraph(first,graph)) return reject("Cached conformer connectivity disagrees with the editor graph.");
    if (!ensemble.contains("sampling"))
        return true;
    const auto s = ensemble.value("sampling").toObject();
    if (s.value("rdkit_version") != data.value("rdkit_version")
        || s.value("source").toObject().value("canonical_smiles") != data.value("canonical_smiles")
        || s.value("source").toObject().value("input_molblock") != data.value("input_molblock"))
        return reject("Incompatible sampling provenance or source molecule.");
    const auto members = ensemble.value("members").toArray();
    QSet<int> scored;
    QSet<QString> methods;
    for (const auto &row : s.value("energy_groups").toArray()) {
        const auto group = row.toObject();
        const auto field = group.value("force_field").toString();
        const auto items = group.value("members").toArray();
        if (items.isEmpty() || group.value("count").toInt(-1) != items.size()
            || methods.contains(field) || (field != "MMFF94" && field != "UFF")
            || group.value("energy_units") != "kcal/mol")
            return reject("Invalid cached energy distribution.");
        methods.insert(field);
        double minimum = std::numeric_limits<double>::infinity();
        QSet<int> groupIds;
        for (const auto &entry : items) {
            const auto item = entry.toObject();
            const int id = item.value("member_id").toInt(-1);
            if (id < 0 || id >= members.size() || scored.contains(id)) return reject("Invalid scored member ID.");
            const auto member = members[id].toObject();
            if (!item.value("energy").isDouble() || item.value("energy") != member.value("energy")
                || member.value("geometry").toObject().value("force_field") != field)
                return reject("Incompatible stored force-field energies.");
            minimum = std::min(minimum,item.value("energy").toDouble());
            scored.insert(id);
            groupIds.insert(id);
        }
        for (const auto &entry : items) {
            const auto item = entry.toObject();
            const auto relative = item.value("relative_energy");
            if (!relative.isDouble() || std::abs(relative.toDouble() - (item.value("energy").toDouble()-minimum)) > 1e-8)
                return reject("Invalid relative energy in saved distribution.");
        }
        const auto checkWeights = [&groupIds](const QJsonArray &weights) {
            double total = 0;
            QSet<int> remaining = groupIds;
            for (const auto &entry : weights) {
                const auto item = entry.toObject();
                const auto w = item.value("weight");
                if (!remaining.remove(item.value("member_id").toInt(-1)) || !w.isDouble()
                    || w.toDouble() < 0 || w.toDouble() > 1) return false;
                total += w.toDouble();
            }
            return remaining.isEmpty() && std::abs(total-1.0) < 1e-8;
        };
        const auto temperature = s.value("settings").toObject().value("temperature");
        if (group.value("temperature_k") != temperature ||
            (temperature.isNull() ? !group.value("weights").toArray().isEmpty() : !checkWeights(group.value("weights").toArray())))
            return reject("Inconsistent cached Boltzmann weights.");
        for (const auto &row : group.value("sensitivity").toArray())
            if (!checkWeights(row.toObject().value("weights").toArray()))
                return reject("Invalid cached temperature sensitivity.");
    }
    for (int i=0;i<members.size();++i)
        if (members[i].toObject().value("energy").isDouble() != scored.contains(i))
            return reject("Incomplete cached energy distribution.");
    return true;
}

bool ChemistryController::restoreProjectResult(const QVariantMap &result)
{
    // ProjectStore validates the detached graph and result before committing either.
    if (m_busy)
        return false;
    m_projectResult = result;
    m_formula = result.value("formula").toString();
    m_canonicalSmiles = result.value("canonical_smiles").toString();
    m_molecularWeight = result.value("molecular_weight_g_mol").toDouble();
    m_descriptors = result.value("descriptors").toMap();
    m_aromaticity = result.value("aromaticity").toMap();
    m_conformer = result.value("conformer").toMap();
    m_ensemble = result.value("ensemble").toMap();
    setErrorText({});
    setStatusText(result.isEmpty() ? QStringLiteral("준비됨") : QStringLiteral("저장한 분석 결과를 불러왔습니다."));
    emit resultChanged();
    return true;
}

QString ChemistryController::compareSamplingRuns(const QVariantMap &original, const QVariantMap &repeated) const
{
    const auto sampling = [](const QVariantMap &r) { return r.value("ensemble").toMap().value("sampling").toMap(); };
    const auto a = sampling(original), b = sampling(repeated);
    if (a.isEmpty() || b.isEmpty() || a.value("source") != b.value("source"))
        return "Cannot compare runs from different source molecules.";
    const auto countsA = a.value("counts").toMap(), countsB = b.value("counts").toMap();
    QStringList lines;
    lines << QString("RDKit %1 → %2").arg(a.value("rdkit_version").toString(), b.value("rdkit_version").toString());
    for (const auto key : {"attempted","retained","failed"})
        lines << QString("%1: %2 → %3").arg(key).arg(countsA.value(key).toInt()).arg(countsB.value(key).toInt());
    lines << QString("clusters: %1 → %2").arg(a.value("clusters").toList().size()).arg(b.value("clusters").toList().size());
    QMap<QString,double> minima;
    for (const auto &group : a.value("energy_groups").toList()) {
        const auto g = group.toMap();
        minima.insert(g.value("force_field").toString(),g.value("absolute").toMap().value("min").toDouble());
    }
    bool comparable = false;
    for (const auto &group : b.value("energy_groups").toList()) {
        const auto g = group.toMap();
        const auto field = g.value("force_field").toString();
        if (!minima.contains(field)) continue;
        comparable = true;
        const auto minimum = g.value("absolute").toMap().value("min").toDouble();
        lines << QString("%1 retained minimum: %2 → %3 kcal/mol (Δ %4)")
            .arg(field).arg(minima[field],0,'g',10).arg(minimum,0,'g',10).arg(minimum-minima[field],0,'g',8);
    }
    if (!comparable) lines << "No common scored force field.";
    return lines.join('\n');
}
