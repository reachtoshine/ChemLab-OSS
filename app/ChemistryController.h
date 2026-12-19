#pragma once

#include <QObject>
#include <QByteArray>
#include <QJsonObject>
#include <QProcess>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

class ChemistryControllerTest;

class ChemistryController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap physicsResult READ workspaceResult NOTIFY resultChanged)
    Q_PROPERTY(QVariantMap explorationResult READ workspaceResult NOTIFY resultChanged)
    Q_PROPERTY(QVariantMap mechanismResult READ workspaceResult NOTIFY resultChanged)
    Q_PROPERTY(QVariantMap depictionResult READ workspaceResult NOTIFY resultChanged)
    Q_PROPERTY(QVariantMap simulationResult READ simulationResult NOTIFY resultChanged)
    Q_PROPERTY(QVariantMap ruleResult READ ruleResult NOTIFY resultChanged)
    Q_PROPERTY(QVariantMap reactionResult READ reactionResult NOTIFY resultChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY stateChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY errorChanged)
    Q_PROPERTY(QString formula READ formula NOTIFY resultChanged)
    Q_PROPERTY(double molecularWeight READ molecularWeight NOTIFY resultChanged)
    Q_PROPERTY(QString canonicalSmiles READ canonicalSmiles NOTIFY resultChanged)
    Q_PROPERTY(QVariantMap aromaticity READ aromaticity NOTIFY resultChanged)
    Q_PROPERTY(QVariantMap conformer READ conformer NOTIFY resultChanged)
    Q_PROPERTY(QVariantMap ensemble READ ensemble NOTIFY resultChanged)
    Q_PROPERTY(QVariantMap descriptors READ descriptors NOTIFY resultChanged)
    Q_PROPERTY(QString samplingProgress READ samplingProgress NOTIFY stateChanged)
    Q_PROPERTY(bool ensembleBusy READ ensembleBusy NOTIFY stateChanged)

public:
    explicit ChemistryController(QObject *parent = nullptr);
    ~ChemistryController() override;

    QVariantMap workspaceResult() const { return m_workspaceResult; }
    Q_INVOKABLE void physics(const QVariantMap &request);
    Q_INVOKABLE void explore(const QVariantMap &request);
    Q_INVOKABLE void mechanism(const QVariantMap &request);
    Q_INVOKABLE void depict(const QVariantMap &request);
    Q_INVOKABLE void cancel();

    QVariantMap simulationResult() const { return m_simulationResult; }
    Q_INVOKABLE void requestSimulation(const QVariantMap &request);
    Q_INVOKABLE bool saveSimulationCsv(const QUrl &url, const QString &text, bool overwrite = false);
    QVariantMap ruleResult() const { return m_ruleResult; }
    Q_INVOKABLE void requestRules(const QVariantMap &request);
    QVariantMap reactionResult() const { return m_reactionResult; }
    Q_INVOKABLE void analyzeReaction(const QVariantMap &reaction);
    bool busy() const;
    QString statusText() const;
    QString errorText() const;
    QString formula() const;
    double molecularWeight() const;
    QString canonicalSmiles() const;
    QVariantMap aromaticity() const { return m_aromaticity; }
    QVariantMap conformer() const { return m_conformer; }
    QVariantMap ensemble() const { return m_ensemble; }
    QVariantMap descriptors() const { return m_descriptors; }
    bool ensembleBusy() const;
    QString samplingProgress() const { return m_samplingProgress; }
    Q_INVOKABLE void generateSampling(const QString &molblock, const QVariantMap &settings);
    Q_INVOKABLE bool saveSampling(const QUrl &url, bool overwrite = false);
    Q_INVOKABLE QVariantMap projectResult() const { return m_projectResult; }
    Q_INVOKABLE bool restoreProjectResult(const QVariantMap &result);
    Q_INVOKABLE QString compareSamplingRuns(const QVariantMap &original, const QVariantMap &repeated) const;
    static bool validateProjectResult(const QVariantMap &result, const QVariantMap &graph, QString *error);

    Q_INVOKABLE void analyze(const QString &smiles);
    Q_INVOKABLE void analyzeMolblock(const QString &molblock, bool generateConformer = false);
    Q_INVOKABLE void importSmiles(const QString &smiles);
    Q_INVOKABLE void generateEnsemble(const QString &molblock, int count = 20,
                                      double pruneRms = 0.35, bool optimize = true);
    Q_INVOKABLE void cancelEnsemble();

signals:
    void stateChanged();
    void errorChanged();
    void resultChanged();
    void structureImported(const QString &molblock);

private slots:
    void onWorkerStarted();
    void onWorkerStandardOutput();
    void onWorkerStandardError();
    void onWorkerFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void handleProcessError(QProcess::ProcessError error);
    void onRequestTimedOut();

private:
    friend class ChemistryControllerTest;

    enum class RequestKind {
        None,
        Reaction,
        Simulation,
        WorkspaceTool,
        RuleCatalog,
        RuleCandidates,
        SmilesAnalysis,
        MolblockAnalysis,
        ConformerGeneration,
        EnsembleGeneration,
        Sampling,
        SmilesImport,
    };

    void startWorker();
    void beginRequest(RequestKind kind, QJsonObject request);
    void sendQueuedRequest();
    void rejectInput(const QString &message);
    void stopCurrentRequest(const QString &status, const QString &error);
    void consumeWorkerOutput(const QByteArray &chunk);
    void consumeWorkerDiagnostic(const QByteArray &diagnostic);
    void handleWorkerLine(const QByteArray &line);
    QString workerPath() const;
    QString pythonExecutable() const;
    void setBusy(bool busy);
    void setStatusText(const QString &status);
    void setErrorText(const QString &error);
    void clearResult();
    void clearRequestState();
    void failCurrentRequest(const QString &message);

    QProcess m_worker;
    QTimer m_requestTimer;
    QByteArray m_standardOutputBuffer;
    QByteArray m_queuedRequest;
    QString m_samplingProgress;
    QString m_currentRequestId;
    RequestKind m_requestKind = RequestKind::None;
    bool m_busy = false;
    bool m_stopping = false;
    QVariantMap m_aromaticity;
    QVariantMap m_conformer;
    QVariantMap m_ensemble;
    QVariantMap m_descriptors;
    QVariantMap m_reactionResult;
    QVariantMap m_ruleResult;
    void requestWorkspaceTool(const QString &name, const QVariantMap &payload);
    QString m_workspaceTool;
    QVariantMap m_workspaceResult;
    QVariantMap m_simulationResult;
    QString m_simulationOperation;
    QVariantMap m_projectResult;
    QString m_statusText = QStringLiteral("준비됨");
    QString m_errorText;
    QString m_formula;
    double m_molecularWeight = 0.0;
    QString m_canonicalSmiles;
};
