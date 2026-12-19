#include <QtTest>

#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include <QQuickStyle>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QVector3D>
#include <QSettings>
#include <QJSValue>
#include <QLineF>
#include <cmath>
#include <QTemporaryDir>
#include <QAccessible>
#include <QCryptographicHash>
#include <QCursor>
#include <QDateTime>
#include <QFontDatabase>
#include <QFontInfo>
#include <QFontMetricsF>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlComponent>
#include <QScopeGuard>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

#include "ChemistryController.h"
#include "LearningLauncher.h"
#include "ProjectStore.h"
#include "WindowUpdates.h"
#include "MoleculeEditorModel.h"
#include "ConformerModel.h"
#include "EnsembleModel.h"

// End-to-end UI test: loads the real application window, drives real mouse
// input through the editor canvas, and verifies the full
// QML -> C++ -> Python/RDKit worker round trip. It requires a Python
// interpreter with RDKit (CHEMLAB_PYTHON or "python" on PATH) and the Qt
// Quick runtime modules; it skips visibly when they are unavailable instead
// of reporting a false pass.
class ChemistryGuiTest : public QObject {
    Q_OBJECT

public:
    static void initMain() { configureWindowUpdates(); }

public slots:
    void initTestCase();
    void cleanupTestCase();

private slots:
    void init();
    void cleanup();
    void usesCustomizableControlStyle();
    void shellNavigationAndAccessibility();
    void workstationThemeAndTextScale();
    void editorIconWorkflow();
    void editorThemeFixtures_data();
    void editorThemeFixtures();
    void editorBondIdentity_data();
    void editorBondIdentity();
    void editorFlyoutAndPanels();
    void editorSelectedCleanup();
    void editorStateSpecimen_data();
    void editorStateSpecimen();
    void importEthanolBySmilesAndAnalyze();
    void drawBenzeneRingAndAnalyze();
    void editingStructureTriggersUpdatedAnalysis();
    void drawEthanolByHandAndAnalyze();
    void invalidStructureIsReportedAndAppRecovers();
    void smilesPageStillAnalyzes();
    void undoRedoControlsRestoreDrawnAtom();
    void zoomedCanvasUsesModelCoordinates();
    void groupMoveIsOneUndoStep();
    void groupDeleteRemovesAllSelectedAtomsAndBonds();
    void clickBondFusesRingAndAnalyzes();
    void pyramidaneImportRoundTripsThroughEditor();
    void editedStructureHidesStaleAnalysis();
    void resultPanelStartsAtTopAndCanScroll();
    void marqueeSelectsOnlyAtomsInsideRectangle();
    void failedEditorAnalysisCannotReuseLegacyResult();
    void bondGeometryTrimsLabelsWithoutChangingAtoms();
    void importGraphRoundTrip_data();
    void importGraphRoundTrip();
    void zoomedGroupDragMovesOnlySelectedAtomsOnce();
    void fitViewShowsWideStructureWithoutChangingMolfile();
    void nativeProjectRestoreAndReplay();
    void reactionWorkspaceRoundTrip();
    void mappedReactionFromSmiles();
    void educationalRuleWorkflow();
    void simulatorWorkflow();
    void closingDirtyDocumentRequiresChoice();
    void conformerPreviewPreservesEditor();
    void conformerCameraAndPicking();
    void conformerMeasurementWorkflow();
    void navigate200AtomConformer();
    void staleAndFailedConformersRecover();
    void ensembleBrowserAndExports();
    void multiSeedSamplingWorkflow();
    void cancelledEnsembleDoesNotReplaceNewDocument();
    void aromaticDisplayTracksCurrentStructure();
    void delayedImportPreservesNewEdits();
    void cleanupWorkflow();
    void cancelledCleanupPreservesNewEdits();
    void chemistryExplorationAndMechanismWorkflow();
    void nuclearPhysicsWorkflow();
    void guidedLearningWorkflow();
    void workspaceFixtures_data();
    void workspaceFixtures();
    void smilesPreviewIsolation();

private:
    QQuickItem *findItem(const QString &objectName);
    bool clickItem(const QString &objectName);
    bool hoverItem(QQuickItem *item);
    bool resetDocument();
    bool clickCanvas(double modelX, double modelY);
    bool dragOnCanvas(double fromX, double fromY, double toX, double toY);
    void typeIntoField(const QString &objectName, const QString &text);
    void analyzeAndWait(const char *file, int line);
    void captureWorkspace(const QString &name);
    void configureEditor(bool light, bool pro, int percent = 100);
    void captureEditor(const QString &name);
    void captureWorkspaceState(const QString &name);
    void importEditorFixture(const QString &smiles, int atomCount);
    QPoint atomScenePoint(const QVariantMap &atom);

    QSize m_beforeEditorEvidence;
    QTemporaryDir m_settingsDir;
    QQmlApplicationEngine *m_engine = nullptr;
    ProjectStore *m_store = nullptr;
    ChemistryController *m_controller = nullptr;
    ChemistryController *m_simulator = nullptr;
    ChemistryController *m_exploration = nullptr;
    ChemistryController *m_mechanism = nullptr;
    ChemistryController *m_depiction = nullptr;
    ChemistryController *m_reaction = nullptr;
    MoleculeEditorModel *m_model = nullptr;
    ConformerModel *m_geometry = nullptr;
    EnsembleModel *m_ensemble = nullptr;
    QQuickWindow *m_window = nullptr;
};

void ChemistryGuiTest::initTestCase()
{
    QVERIFY(m_settingsDir.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settingsDir.path());
    QCoreApplication::setOrganizationName("ChemLabGuiTest");
    QCoreApplication::setApplicationName("ChemLabGuiTest");
    QTest::failOnWarning(QRegularExpression(".*Binding loop detected.*"));
    const QString packagedWorker = QDir(QCoreApplication::applicationDirPath())
                                       .filePath("worker/ChemLabWorker.exe");
    if (!QFileInfo(packagedWorker).isExecutable()) {
        const QString interpreter = qEnvironmentVariableIsEmpty("CHEMLAB_PYTHON")
            ? QStringLiteral("python")
            : qEnvironmentVariable("CHEMLAB_PYTHON");
        QProcess probe;
        probe.start(interpreter, {QStringLiteral("-c"), QStringLiteral("import rdkit")});
        if (!probe.waitForStarted(5000) || !probe.waitForFinished(10000) || probe.exitCode() != 0) {
            QSKIP(qPrintable(QStringLiteral("Python with RDKit (%1) is unavailable; "
                                            "the UI-to-worker workflow cannot run.")
                                 .arg(interpreter)),
                  QTest::SkipAll);
        }
    }

    m_store = new ProjectStore(this);
    m_controller = new ChemistryController(this);
    m_simulator = new ChemistryController(this);
    m_exploration = new ChemistryController(this);
    m_mechanism = new ChemistryController(this);
    m_depiction = new ChemistryController(this);
    m_reaction = new ChemistryController(this);
    m_model = new MoleculeEditorModel(this);
    m_geometry = new ConformerModel(this);
    m_ensemble = new EnsembleModel(m_geometry,this);
    m_engine = new QQmlApplicationEngine(this);
#ifdef CHEMLAB_HAS_QUICK3D
    m_engine->rootContext()->setContextProperty("hasQuick3D", true);
#else
    m_engine->rootContext()->setContextProperty("hasQuick3D", false);
#endif
    m_engine->rootContext()->setContextProperty("nuclidePhysics", new ChemistryController(this));
    m_engine->rootContext()->setContextProperty("decayPhysics", new ChemistryController(this));
    m_engine->rootContext()->setContextProperty("particlePhysics", new ChemistryController(this));
    m_engine->rootContext()->setContextProperty("explorationChemistry", m_exploration);
    m_engine->rootContext()->setContextProperty("previewChemistry", new ChemistryController(this));
    m_engine->rootContext()->setContextProperty("mechanismChemistry", m_mechanism);
    m_engine->rootContext()->setContextProperty("depictionChemistry", m_depiction);
    m_engine->rootContext()->setContextProperty("learningLauncher", new LearningLauncher(this));
    m_engine->rootContext()->setContextProperty("projectStore", m_store);
    m_engine->rootContext()->setContextProperty("chemistry", m_controller);
    m_engine->rootContext()->setContextProperty("simulatorChemistry", m_simulator);
    m_engine->rootContext()->setContextProperty("reactionChemistry", m_reaction);
    m_engine->rootContext()->setContextProperty("moleculeModel", m_model);
    m_engine->rootContext()->setContextProperty("geometryModel", m_geometry);
    m_engine->rootContext()->setContextProperty("ensembleModel", m_ensemble);

#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    m_engine->loadFromModule("ChemLab", "Main");
#else
    m_engine->load(QUrl("qrc:/qt/qml/ChemLab/ui/Main.qml"));
#endif
    QVERIFY2(!m_engine->rootObjects().isEmpty(), "The application QML could not load; see the engine diagnostics.");
    m_window = qobject_cast<QQuickWindow *>(m_engine->rootObjects().constFirst());
    QVERIFY(m_window);
    m_window->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_window));
    QTest::qWait(100);
    QVERIFY(m_window->property("homeVisible").toBool());
    QVERIFY(!m_window->property("proMode").toBool());
    captureWorkspace("welcome");
    QVERIFY(clickItem("welcomeSkip"));
}

void ChemistryGuiTest::init()
{
    auto *project = m_window->findChild<QObject *>("projectWorkspace");
    QVERIFY(project);
    const bool advanced = QByteArray(QTest::currentTestFunction()) != "nuclearPhysicsWorkflow";
    QVERIFY(QMetaObject::invokeMethod(m_window, "setPro", Q_ARG(QVariant, QVariant(advanced))));
    // Each test starts with a separate unsaved workspace and empty run history.
    project->setProperty("pending","new");
    QVERIFY(QMetaObject::invokeMethod(project,"perform"));
}

void ChemistryGuiTest::cleanup()
{
    if (m_beforeEditorEvidence.isValid()) {
        m_window->resize(m_beforeEditorEvidence);
        m_beforeEditorEvidence = QSize();
    }
}

void ChemistryGuiTest::cleanupTestCase()
{
    QTest::failOnWarning(QRegularExpression(".*(Pending resource cleanup queue not empty|TypeError).*"));
    // Let the controller destructor stop the worker cleanly.
    if (m_engine) {
        m_engine->setParent(nullptr);
        delete m_engine;
        m_engine = nullptr;
    }
}

void ChemistryGuiTest::usesCustomizableControlStyle()
{
    QFile configuration(":/qtquickcontrols2.conf");
    QVERIFY(configuration.open(QIODevice::ReadOnly));
    QVERIFY(configuration.readAll().contains("Style=Basic"));
    QCOMPARE(QQuickStyle::name(), QStringLiteral("Basic"));
}

void ChemistryGuiTest::shellNavigationAndAccessibility()
{
    const auto previousSize = m_window->size();
    const auto capture = qEnvironmentVariable("CHEMLAB_CHEMISTRY_CAPTURE");
    QVERIFY(clickItem("navHome"));
    QVERIFY(m_window->property("homeVisible").toBool());
    const auto screen = m_window->screen();
    const auto ratio = m_window->devicePixelRatio();
    for (const auto &pixels : {QSize(1280,720), QSize(1920,1080), QSize(2560,1440), QSize(3840,2160)}) {
        const QSize logical = pixels / ratio;
        if (logical.width() < m_window->minimumWidth() || logical.height() < m_window->minimumHeight())
            continue; // Smaller physical sizes are exercised in a separate 100% DPI run.
        if (logical == screen->size()) m_window->showFullScreen();
        else if (logical.width() <= screen->availableSize().width() && logical.height() <= screen->availableSize().height())
            m_window->resize(logical);
        else continue;
        QCoreApplication::processEvents();
        const auto image = m_window->grabWindow();
        QVERIFY(!image.isNull());
        auto *open = findItem("homeOpen");
        QVERIFY(open && open->isVisible());
        const QPointF center = open->mapToScene(open->boundingRect().center());
        QVERIFY(m_window->contentItem()->contains(center));
        if (!capture.isEmpty())
            QVERIFY(image.save(QDir(capture).filePath(QString("home-%1x%2.png").arg(image.width()).arg(image.height()))));
        qInfo() << "Home window / captured frame / DPR" << m_window->size() << image.size() << ratio;
    }
    m_window->showNormal();
    m_window->resize(previousSize);
    m_window->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(m_window));
    QVERIFY(clickItem("tabEditorButton"));
    QVERIFY(m_model->addAtom("Cl",125,92)>0);
    const auto graph = m_model->projectGraph();
    QVERIFY(clickItem("physicsPro"));
    QVERIFY(!m_window->property("proMode").toBool());
    QVERIFY(!findItem("tabMechanismButton")->isVisible());
    QVERIFY(clickItem("physicsPro"));
    QVERIFY(findItem("tabMechanismButton")->isVisible());
    QCOMPARE(m_model->projectGraph(), graph);
    QVERIFY(clickItem("shellSettings"));
    QVERIFY(clickItem("highContrast"));
    QTest::keyClick(m_window, Qt::Key_Escape);
    auto *settings = m_window->findChild<QObject *>("settingsDialog");
    QVERIFY(settings);
    QTRY_VERIFY(!settings->property("visible").toBool());
    QTest::keyClick(m_window, Qt::Key_K, Qt::ControlModifier);
    QTRY_VERIFY(findItem("learningQuery") && findItem("learningQuery")->isVisible());
    typeIntoField("learningQuery","ethanol");
    QTRY_VERIFY(findItem("learningResults")->property("count").toInt()>0);
    QTest::keyClick(m_window, Qt::Key_Escape);
    QVERIFY(clickItem("shellSettings"));
    QVERIFY(findItem("highContrast")->property("checked").toBool());
    QVERIFY(clickItem("highContrast"));
    QTest::keyClick(m_window, Qt::Key_Escape);
    QCOMPARE(m_model->projectGraph(),graph);
    qInfo() << "Instantiated QObject descendants" << m_window->findChildren<QObject *>().size();
}

void ChemistryGuiTest::captureWorkspace(const QString &name)
{
    const auto output = qEnvironmentVariable("CHEMLAB_CHEMISTRY_CAPTURE");
    if (output.isEmpty())
        return;
    QTest::qWait(180);
    const auto frame = m_window->grabWindow();
    QVERIFY(!frame.isNull());
    QVERIFY(frame.save(QDir(output).filePath(name + ".png")));
}

void ChemistryGuiTest::workstationThemeAndTextScale()
{
    QVERIFY(clickItem("tabEditorButton"));
    typeIntoField("importSmilesField", "CCO");
    QVERIFY(clickItem("importSmilesButton"));
    QTRY_COMPARE_WITH_TIMEOUT(m_model->atomCount(), 3, 20000);
    const auto graph = m_model->projectGraph();
    const auto darkColor = m_window->color();
    QVERIFY(clickItem("shellSettings"));
    captureWorkspace("settings");
    auto *appearance = findItem("themeChoice");
    auto *scale = findItem("textScale");
    QVERIFY(appearance && scale);
    QVERIFY(appearance->setProperty("currentIndex", 1));
    QVERIFY(QMetaObject::invokeMethod(appearance, "activated", Q_ARG(int, 1)));
    QTRY_VERIFY(m_window->color() != darkColor);
    QVERIFY(scale->setProperty("value", 120));
    QVERIFY(QMetaObject::invokeMethod(scale, "valueModified"));
    QTest::keyClick(m_window, Qt::Key_Escape);
    captureWorkspace("editor-light-120");
    QVERIFY(clickItem("tabSmilesButton"));
    captureWorkspace("smiles-light");
    QVERIFY(clickItem("navGallery"));
    captureWorkspace("gallery-light");
    QTest::keyClick(m_window, Qt::Key_Escape);
    QVERIFY(clickItem("shellSettings"));
    QVERIFY(appearance->setProperty("currentIndex", 0));
    QVERIFY(QMetaObject::invokeMethod(appearance, "activated", Q_ARG(int, 0)));
    QVERIFY(scale->setProperty("value", 100));
    QVERIFY(QMetaObject::invokeMethod(scale, "valueModified"));
    QTest::keyClick(m_window, Qt::Key_Escape);
    QCOMPARE(m_window->color(), darkColor);
    QCOMPARE(m_model->projectGraph(), graph);
}

namespace {
// Items instantiated by Repeater delegates of inline components carry no
// QObject parent on Qt 6.4, so findChild cannot reach them. The visual
// childItems tree always contains them.
QQuickItem *findVisual(QQuickItem *root, const QString &objectName)
{
    if (root->objectName() == objectName)
        return root;
    for (QQuickItem *child : root->childItems()) {
        if (QQuickItem *found = findVisual(child, objectName))
            return found;
    }
    return nullptr;
}
} // namespace

QQuickItem *ChemistryGuiTest::findItem(const QString &objectName)
{
    return findVisual(m_window->contentItem(), objectName);
}

bool ChemistryGuiTest::hoverItem(QQuickItem *item)
{
    m_window->grabWindow();
    const QPoint center = item->mapToScene(item->boundingRect().center()).toPoint();
    // Windows refreshes hover from the physical cursor when the scene repaints.
    QCursor::setPos(m_window->mapToGlobal(center));
    QTest::mouseMove(m_window, center);
    return QTest::qWaitFor([item] { return item->property("hovered").toBool(); });
}

bool ChemistryGuiTest::clickItem(const QString &objectName)
{
    QCoreApplication::processEvents();
    QQuickItem *item = findItem(objectName);
    if (!item) {
        qWarning() << "Item not found:" << objectName;
        return false;
    }
    // QML Row and Layout position new controls at polish time. A control can
    // already be visible while its center still overlaps the previous button.
    // Render the pending layout before computing scene coordinates.
    m_window->grabWindow();
    // A Windows font/layout can place action controls below the scroll viewport.
    // Scroll the actual control into view before sending real mouse input.
    for (QQuickItem *parent = item->parentItem(); parent; parent = parent->parentItem()) {
        if (parent->property("contentY").isValid()) {
            const double top = item->mapToItem(parent, QPointF(0, 0)).y();
            const double current = parent->property("contentY").toDouble();
            if (top < 0 || top + item->height() > parent->height()) {
                const double maximum = qMax(0.0, parent->property("contentHeight").toDouble() - parent->height());
                parent->setProperty("contentY", qBound(0.0, current + top - 10, maximum));
                QCoreApplication::processEvents();
                m_window->grabWindow();
            }
        }
    }
    if (!QTest::qWaitFor([&]() { return item->isEnabled() && item->isVisible(); }))
        return false;
    const QPointF center(item->width() / 2.0, item->height() / 2.0);
    const QPointF scene = item->mapToScene(center);
    const int signalIndex = item->metaObject()->indexOfSignal("clicked()");
    if (signalIndex >= 0) {
        QSignalSpy clicked(item, item->metaObject()->method(signalIndex));
        QTest::mouseClick(m_window, Qt::LeftButton, Qt::KeyboardModifiers(), scene.toPoint());
        if (clicked.isEmpty())
            qWarning() << "Button missed" << objectName << "at" << scene;
        return !clicked.isEmpty();
    }
    QTest::mouseClick(m_window, Qt::LeftButton, Qt::KeyboardModifiers(), scene.toPoint());
    return true;
}

bool ChemistryGuiTest::resetDocument()
{
    const bool wasDirty = m_model->dirty();
    if (!clickItem("resetStructureButton"))
        return false;
    return !wasDirty || (QTest::qWaitFor([&]() { return findItem("discardUnsavedButton") != nullptr; })
                        && clickItem("discardUnsavedButton"));
}

bool ChemistryGuiTest::clickCanvas(double modelX, double modelY)
{
    QQuickItem *canvas = findItem("moleculeCanvas");
    if (!canvas) {
        qWarning() << "Canvas not found";
        return false;
    }
    const QPointF scene = canvas->mapToScene(QPointF(modelX, modelY));
    QTest::mouseClick(m_window, Qt::LeftButton, Qt::KeyboardModifiers(), scene.toPoint());
    return true;
}

bool ChemistryGuiTest::dragOnCanvas(double fromX, double fromY, double toX, double toY)
{
    QQuickItem *canvas = findItem("moleculeCanvas");
    if (!canvas) {
        qWarning() << "Canvas not found";
        return false;
    }
    const QPointF from = canvas->mapToScene(QPointF(fromX, fromY)).toPoint();
    const QPointF to = canvas->mapToScene(QPointF(toX, toY)).toPoint();
    QTest::mousePress(m_window, Qt::LeftButton, Qt::KeyboardModifiers(), from.toPoint());
    QTest::mouseMove(m_window, to.toPoint());
    QTest::mouseRelease(m_window, Qt::LeftButton, Qt::KeyboardModifiers(), to.toPoint());
    return true;
}

void ChemistryGuiTest::typeIntoField(const QString &objectName, const QString &text)
{
    QQuickItem *field = findItem(objectName);
    QVERIFY2(field, qPrintable(QStringLiteral("Field not found: %1").arg(objectName)));
    QVERIFY(field->setProperty("text", text));
}

void ChemistryGuiTest::analyzeAndWait(const char *file, int line)
{
    QVERIFY2(clickItem("analyzeStructureButton"), "analyze button click failed");
    if (!QTest::qWaitFor([&]() { return !m_controller->busy(); }, 20000)) {
        QTest::qFail("Worker did not finish within 20 seconds", file, line);
    }
    QTest::qWait(50);
}

void ChemistryGuiTest::configureEditor(bool light, bool pro, int percent)
{
    if (!m_beforeEditorEvidence.isValid())
        m_beforeEditorEvidence = m_window->size();
    m_window->resize(QSize(1560, 880).boundedTo(m_window->screen()->availableSize() - QSize(32, 80)));
    auto frame = m_window->frameGeometry();
    frame.moveCenter(m_window->screen()->availableGeometry().center());
    m_window->setFramePosition(frame.topLeft());
    QVERIFY(clickItem("tabEditorButton"));
    QVERIFY(QMetaObject::invokeMethod(m_window, "setPro", Q_ARG(QVariant, QVariant(pro))));
    QVERIFY(clickItem("shellSettings"));
    auto *choice = findItem("themeChoice");
    auto *scale = findItem("textScale");
    QVERIFY(choice && scale);
    QVERIFY(choice->setProperty("currentIndex", int(light)));
    QVERIFY(QMetaObject::invokeMethod(choice, "activated", Q_ARG(int, int(light))));
    QVERIFY(scale->setProperty("value", percent));
    QVERIFY(QMetaObject::invokeMethod(scale, "valueModified"));
    QTest::keyClick(m_window, Qt::Key_Escape);
    QVERIFY(clickItem("editorPropertiesTab"));
    QVERIFY(clickItem("selectToolButton"));
    QVERIFY(findItem("openEnsemble"));
    QCOMPARE(findItem("openEnsemble")->isVisible(), pro);
    QCOMPARE(m_window->property("proMode").toBool(), pro);
    auto *theme = m_window->property("theme").value<QObject *>();
    QVERIFY(theme);
    QCOMPARE(theme->property("light").toBool(), light);
    QCOMPARE(theme->property("textScale").toReal(), percent / 100.0);
    auto *mode = findItem("physicsPro");
    auto *basicSegment = findItem("basicModeSegment");
    auto *proSegment = findItem("proModeSegment");
    auto *search = findItem("shellSearch");
    QVERIFY(mode && basicSegment && proSegment && search);
    const auto bounds = [mode](QQuickItem *item) { return item->mapRectToItem(mode, item->boundingRect()); };
    QTRY_COMPARE(bounds(basicSegment).left(), 3.0);
    QCOMPARE(bounds(proSegment).right(), mode->width() - 3.0);
    QCOMPARE(bounds(basicSegment).right(), bounds(proSegment).left());
    QCOMPARE(basicSegment->size(), proSegment->size());
    QCOMPARE(bounds(basicSegment).top(), 3.0);
    QCOMPARE(bounds(basicSegment).bottom(), mode->height() - 3.0);
    QCOMPARE(bounds(search).top(), 0.0);
    QCOMPARE(search->height(), mode->height());
    QCOMPARE(-bounds(search).right(), 8.0);
    QCOMPARE(proSegment->property("active").toBool(), pro);
}

void ChemistryGuiTest::captureWorkspaceState(const QString &name)
{
    if (qEnvironmentVariableIsEmpty("CHEMLAB_WORKSPACE_EVIDENCE"))
        return;
    // Leave the pointer on the status strip to dismiss tooltips over the figure.
    const QPoint idle(12,m_window->height()-10);
    QCursor::setPos(m_window->mapToGlobal(idle));
    QTest::mouseMove(m_window,idle);
    QTest::qWait(180);
    captureEditor(name);
}

void ChemistryGuiTest::captureEditor(const QString &name)
{
    const auto output = qEnvironmentVariable("CHEMLAB_EDITOR_EVIDENCE",
        qEnvironmentVariable("CHEMLAB_WORKSPACE_EVIDENCE"));
    if (output.isEmpty())
        return;
#ifdef Q_OS_WIN
    QCOMPARE(QGuiApplication::platformName(), QStringLiteral("windows"));
    QVERIFY(QTest::qWaitForWindowExposed(m_window));
    const HWND hwnd = reinterpret_cast<HWND>(m_window->winId());
    RECT client;
    DWORD pid = 0;
    QVERIFY(GetWindowThreadProcessId(hwnd, &pid));
    QCOMPARE(qint64(pid), QCoreApplication::applicationPid());
    QVERIFY(IsWindowVisible(hwnd) && !IsIconic(hwnd));
    QVERIFY(GetClientRect(hwnd, &client));
    const UINT dpi = GetDpiForWindow(hwnd);
    QVERIFY(dpi > 0);
    const auto awareness = GetAwarenessFromDpiAwarenessContext(GetWindowDpiAwarenessContext(hwnd));
    // frameSwapped can originate on the render thread. Observe it on the GUI thread.
    bool swapped = false;
    QObject receiver;
    connect(m_window, &QQuickWindow::frameSwapped, &receiver,
            [&swapped] { swapped = true; }, Qt::QueuedConnection);
    m_window->update();
    QTRY_VERIFY2(swapped, qPrintable(name));
    const QImage frame = m_window->grabWindow();
    QVERIFY(!frame.isNull());
    const QSize pixels(client.right - client.left, client.bottom - client.top);
    QCOMPARE(frame.size(), pixels);
    QVERIFY(QDir().mkpath(output));
    const auto base = QDir(output).filePath(name);
    QVERIFY2(!QFileInfo::exists(base + ".png"), "Use a fresh evidence folder for each build.");
    QVERIFY(frame.save(base + ".png"));
    QFile png(base + ".png");
    QVERIFY(png.open(QIODevice::ReadOnly));
    QCryptographicHash hash(QCryptographicHash::Sha256);
    QVERIFY(hash.addData(&png));
    auto *theme = m_window->property("theme").value<QObject *>();
    QVERIFY(theme);
    QJsonObject geometry;
    for (const auto &id : {"moleculeCanvas", "editorInspector", "bondGroupTool", "editorContextLabel",
                           "editorDisplayStyle", "tabEditorButton", "importSmilesField", "analyzeStructureButton",
                           "physicsPro", "basicModeSegment", "proModeSegment", "shellSearch",
                           "conformerMouseArea", "nuclideChart", "nucleusViewport", "decayPlot",
                           "particleDiagramCanvas", "smilesPreview", "exploreStructure", "smilesInputField",
                           "simResultSummary", "simForwardRate", "homeOpen", "learningQuery"}) {
        if (auto *control = findItem(id); control && control->isVisible()) {
            const QRectF bounds = control->mapRectToScene(control->boundingRect());
            geometry[id] = QJsonArray{bounds.x(), bounds.y(), bounds.width(), bounds.height()};
        }
    }
    const QJsonObject sidecar{
        {"schema_version", 2}, {"method", "qt-windows-grabwindow"},
        {"captured_utc", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},
        {"real_desktop", true}, {"process_exe", QFileInfo(QCoreApplication::applicationFilePath()).fileName()},
        {"pid", int(pid)}, {"dpi", int(dpi)}, {"dpi_percent", dpi * 100.0 / 96},
        {"sha256", QString::fromLatin1(hash.result().toHex())},
        {"pixel_size", QJsonArray{frame.width(), frame.height()}},
        {"client_pixel_size", QJsonArray{pixels.width(), pixels.height()}},
        {"logical_size", QJsonArray{m_window->width(), m_window->height()}},
        {"window_dpi_awareness", awareness == DPI_AWARENESS_PER_MONITOR_AWARE ? "per-monitor" : "other"},
        {"theme", theme->property("light").toBool() ? "light" : "dark"},
        {"mode", m_window->property("proMode").toBool() ? "pro" : "basic"},
        {"font_percent", qRound(theme->property("textScale").toReal() * 100)},
        {"active_tool", findItem("moleculeCanvas")->property("tool").toString()},
        {"logical_control_rects", geometry},
        {"graph_atoms", m_model->atomCount()}, {"graph_bonds", m_model->bondCount()}
    };
    QFile meta(base + ".capture.json");
    QVERIFY(meta.open(QIODevice::WriteOnly | QIODevice::NewOnly));
    const auto bytes = QJsonDocument(sidecar).toJson();
    QCOMPARE(meta.write(bytes), qint64(bytes.size()));
    qInfo().noquote() << name << frame.size() << "logical" << m_window->size() << "DPI" << dpi;
#else
    QFAIL("Editor capture evidence requires an exposed native Windows application.");
#endif
}

void ChemistryGuiTest::importEditorFixture(const QString &smiles, int atomCount)
{
    typeIntoField("importSmilesField", smiles);
    QVERIFY(clickItem("importSmilesButton"));
    QTRY_COMPARE_WITH_TIMEOUT(m_model->atomCount(), atomCount, 20000);
    QVERIFY(m_controller->errorText().isEmpty());
}

QPoint ChemistryGuiTest::atomScenePoint(const QVariantMap &atom)
{
    auto *canvas = findItem("moleculeCanvas");
    const double zoom = canvas->property("zoom").toDouble();
    const double x = atom.value("x").toDouble() * zoom + canvas->property("panX").toDouble();
    const double y = atom.value("y").toDouble() * zoom + canvas->property("panY").toDouble();
    return canvas->mapToScene(QPointF(x, y)).toPoint();
}

void ChemistryGuiTest::editorThemeFixtures_data()
{
    QTest::addColumn<bool>("light");
    QTest::addColumn<bool>("pro");
    QTest::newRow("editor-dark-basic") << false << false;
    QTest::newRow("editor-dark-pro") << false << true;
    QTest::newRow("editor-light-basic") << true << false;
    QTest::newRow("editor-light-pro") << true << true;
}

void ChemistryGuiTest::editorThemeFixtures()
{
    QFETCH(bool, light);
    QFETCH(bool, pro);
    configureEditor(light, pro);
    const QString name = QString::fromLatin1(QTest::currentDataTag());
    auto *canvas = findItem("moleculeCanvas");
    auto *display = findItem("editorDisplayStyle");
    QVERIFY(canvas && display);
    QVERIFY(display->setProperty("currentIndex", 0));
    QVERIFY(QMetaObject::invokeMethod(canvas, "resetView"));

    QVERIFY(clickItem("elementTool_C"));
    QVERIFY(clickCanvas(160, 180));
    QVERIFY(clickItem("bondVariantsButton"));
    QVERIFY(clickItem("bondTool_1"));
    QVERIFY(dragOnCanvas(160, 180, 230, 180));
    QVERIFY(dragOnCanvas(230, 180, 315, 157));
    QVERIFY(clickItem("elementTool_O"));
    QVERIFY(clickCanvas(315, 157));
    analyzeAndWait(__FILE__, __LINE__);
    QCOMPARE(m_controller->formula(), QString("C2H6O"));
    QCOMPARE(m_controller->molecularWeight(), 46.069);
    const auto drawn = m_model->projectGraph();
    QVERIFY(clickItem("cleanupStructureButton"));
    QTRY_VERIFY_WITH_TIMEOUT(m_model->projectGraph() != drawn, 20000);
    QVERIFY(clickItem("undoButton"));
    QCOMPARE(m_model->projectGraph(), drawn);
    QVERIFY(clickItem("redoButton"));
    QVERIFY(clickItem("selectToolButton"));
    QVERIFY(QMetaObject::invokeMethod(canvas, "fitDrawing", Q_ARG(QVariant, QVariant(1.6))));
    QTest::mouseClick(m_window, Qt::LeftButton, Qt::NoModifier, atomScenePoint(m_model->atoms().last().toMap()));
    QTRY_COMPARE(canvas->property("selectedIds").toList().size(), 1);
    captureEditor(name + "-ethanol");

    QVERIFY(resetDocument());
    importEditorFixture("Cn1c(=O)c2c(ncn2C)n(C)c1=O", 14);
    analyzeAndWait(__FILE__, __LINE__);
    QCOMPARE(m_controller->formula(), QString("C8H10N4O2"));
    QVERIFY(display->setProperty("currentIndex", 1));
    QVERIFY(QMetaObject::invokeMethod(canvas, "fitView"));
    const auto graph = m_model->projectGraph();
    QVERIFY(clickItem("physicsPro"));
    QVERIFY(clickItem("physicsPro"));
    QCOMPARE(m_model->projectGraph(), graph);
    captureEditor(name);
    if (light && pro) {
        auto *mode = findItem("physicsPro");
        auto *surface = mode->property("background").value<QObject *>();
        QVERIFY(surface);
        QCOMPARE(QQmlProperty::read(surface, "border.width").toInt(), 0);
        auto *search = findItem("shellSearch");
        QVERIFY(search);
        search->forceActiveFocus();
        QTRY_VERIFY(search->hasActiveFocus());
        QTest::keyClick(m_window, Qt::Key_Tab);
        QTRY_VERIFY(mode->hasActiveFocus() && mode->property("visualFocus").toBool());
        QCOMPARE(QQmlProperty::read(surface, "border.width").toInt(), 2);
        captureEditor("mode-switch-focus");
        auto *searchSurface = search->property("background").value<QQuickItem *>();
        QVERIFY(searchSurface);
        QCOMPARE(QQmlProperty::read(searchSurface, "border.width").toInt(), 0);
        QTest::keyClick(m_window, Qt::Key_Backtab, Qt::ShiftModifier);
        QTRY_VERIFY(search->hasActiveFocus() && search->property("visualFocus").toBool());
        QCOMPARE(QQmlProperty::read(searchSurface, "border.width").toInt(), 2);
        auto *header = m_window->property("header").value<QQuickItem *>();
        QVERIFY(header);
        const auto searchRect = searchSurface->mapRectToItem(header, searchSurface->boundingRect());
        QVERIFY(header->height() - 1 - searchRect.bottom() >= 4);
        captureEditor("search-focus");
        canvas->forceActiveFocus();
        QTRY_COMPARE(QQmlProperty::read(surface, "border.width").toInt(), 0);
        const QPoint previousPointer = QCursor::pos();
        const auto restorePointer = qScopeGuard([previousPointer] { QCursor::setPos(previousPointer); });
        QVERIFY(hoverItem(search));
        const auto hoverColor = searchSurface->property("color");
        const QPoint center = search->mapToScene(search->boundingRect().center()).toPoint();
        QTest::mousePress(m_window, Qt::LeftButton, Qt::NoModifier, center);
        QVERIFY(search->property("down").toBool());
        QVERIFY(searchSurface->property("color") != hoverColor);
        captureEditor("search-pressed");
        const QPoint outside = canvas->mapToScene(QPointF(10, 10)).toPoint();
        QTest::mouseMove(m_window, outside);
        QTest::mouseRelease(m_window, Qt::LeftButton, Qt::NoModifier, outside);
        QVERIFY(!search->property("down").toBool());
    }
#ifdef Q_OS_WIN
    // Capture the locally available native DPI pair. Other matrix rows
    // require their own actual Windows display configurations.
    if (!qEnvironmentVariableIsEmpty("CHEMLAB_EDITOR_EVIDENCE") && pro == light
        && GetDpiForWindow(reinterpret_cast<HWND>(m_window->winId())) == 192
        && m_window->screen()->availableSize().width() >= 1280
        && m_window->screen()->availableSize().height() >= 720) {
        const QSize previousSize = m_window->size();
        const QSizeF previousCanvas = canvas->size();
        m_window->resize(1280, 720);
        QTRY_COMPARE(m_window->size(), QSize(1280, 720));
        // The native client resizes before the nested Qt Quick layouts polish.
        QTRY_COMPARE(canvas->size(), previousCanvas + QSizeF(m_window->size() - previousSize));
        QVERIFY(QMetaObject::invokeMethod(canvas, "fitView"));
        for (const QVariant &entry : m_model->atoms()) {
            const QPointF point = canvas->mapFromScene(atomScenePoint(entry.toMap()));
            QVERIFY(canvas->boundingRect().adjusted(16, 16, -16, -16).contains(point));
        }
        captureEditor("matrix-1280x720-200-" + name.mid(7));
        m_window->resize(previousSize);
    }
#endif
    QVERIFY(display->setProperty("currentIndex", 0));
}

void ChemistryGuiTest::editorBondIdentity_data()
{
    QTest::addColumn<QString>("tool");
    QTest::addColumn<QString>("mark");
    QTest::addColumn<int>("key");
    QTest::addColumn<int>("order");
    QTest::addColumn<int>("stereo");
    QTest::newRow("editor-solid-wedge") << QString("wedge:up") << QString("wedge") << int(Qt::Key_4) << 1 << 1;
    QTest::newRow("editor-hashed-wedge") << QString("wedge:down") << QString("hash") << int(Qt::Key_5) << 1 << 6;
    QTest::newRow("editor-triple-bond") << QString("bond:3") << QString("triple") << int(Qt::Key_3) << 3 << 0;
    QTest::newRow("editor-single-double") << QString("bond:2") << QString("double") << int(Qt::Key_2) << 2 << 0;
}

void ChemistryGuiTest::editorBondIdentity()
{
    QFETCH(QString, tool);
    QFETCH(QString, mark);
    QFETCH(int, key);
    QFETCH(int, order);
    QFETCH(int, stereo);
    configureEditor(!stereo, stereo || order == 3);
    importEditorFixture(stereo ? "CC(F)Cl" : "CCN", stereo ? 4 : 3);
    auto *canvas = findItem("moleculeCanvas");
    auto *group = findItem("bondGroupTool");
    auto *label = findItem("editorContextLabel");
    QVERIFY(canvas && group && label);
    QVERIFY(QMetaObject::invokeMethod(canvas, "fitDrawing", Q_ARG(QVariant, QVariant(1.8))));
    // Choose the central C–F bond for the stereochemical operation, or
    // the terminal C–N bond for ethanimine/acetonitrile.
    QVariantMap target;
    for (const auto &entry : m_model->bonds()) {
        const auto bond = entry.toMap();
        const auto from = m_model->atomById(bond["from"].toInt()).toMap();
        const auto to = m_model->atomById(bond["to"].toInt()).toMap();
        if (from["element"] == (stereo ? "F" : "N") || to["element"] == (stereo ? "F" : "N"))
            target = bond;
    }
    QVERIFY(!target.isEmpty());
    const int id = target["id"].toInt();
    const QPoint midpoint = (atomScenePoint(m_model->atomById(target["from"].toInt()).toMap())
                           + atomScenePoint(m_model->atomById(target["to"].toInt()).toMap())) / 2;
    canvas->forceActiveFocus();
    if (order == 2) {
        QVERIFY(m_model->setBondOrder(id, 2));
        QTest::keyClick(m_window, Qt::Key_1);
        QTRY_COMPARE(canvas->property("tool").toString(), QString("bond:1"));
        QTest::mouseClick(m_window, Qt::LeftButton, Qt::NoModifier, midpoint);
        QCOMPARE(m_model->bondById(id).toMap()["order"].toInt(), 1);
        captureEditor("single-bond-operation");
    }
    QTest::keyClick(m_window, Qt::Key(key));
    QTRY_COMPARE(canvas->property("tool").toString(), tool);
    QTRY_COMPARE(group->property("mark").toString(), mark);
    const QString caption = label->property("text").toString();
    QVERIFY(!caption.isEmpty());
    QVERIFY(group->property("text").toString().contains(caption));
    QVERIFY(group->property("help").toString().contains(caption));
    auto *accessible = QAccessible::queryAccessibleInterface(group);
    QVERIFY(accessible && accessible->text(QAccessible::Name).contains(caption));
    QVERIFY(clickItem("selectToolButton"));
    QVERIFY(clickItem("bondGroupTool"));
    QCOMPARE(canvas->property("tool").toString(), tool);
    QTest::mouseClick(m_window, Qt::LeftButton, Qt::NoModifier, midpoint);
    QCOMPARE(m_model->bondById(id).toMap()["order"].toInt(), order);
    QCOMPARE(m_model->bondById(id).toMap()["stereo"].toInt(), stereo);
    const auto edited = m_model->projectGraph();
    QVERIFY(clickItem("tabSmilesButton"));
    QVERIFY(clickItem("tabEditorButton"));
    QCOMPARE(m_model->projectGraph(), edited);
    QCOMPARE(canvas->property("tool").toString(), tool);
    captureEditor(QString::fromLatin1(QTest::currentDataTag()));
}

void ChemistryGuiTest::editorFlyoutAndPanels()
{
    const QPoint previousPointer = QCursor::pos();
    const auto restorePointer = qScopeGuard([previousPointer] { QCursor::setPos(previousPointer); });
    configureEditor(false, true);
    importEditorFixture("Cn1c(=O)c2c(ncn2C)n(C)c1=O", 14);
    auto *canvas = findItem("moleculeCanvas");
    auto *display = findItem("editorDisplayStyle");
    QVERIFY(canvas && display && display->setProperty("currentIndex", 1));
    auto *opener = findItem("bondVariantsButton");
    QVERIFY(opener);
    opener->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(m_window, Qt::Key_Space);
    QTRY_VERIFY(findItem("wedgeDownToolButton") && findItem("wedgeDownToolButton")->isVisible());
    auto *menu = m_window->findChild<QObject *>("editorBondMenu");
    QVERIFY(menu);
    QTRY_VERIFY(menu->property("opened").toBool());
    auto *entry = findItem("wedgeDownToolButton");
    QVERIFY(hoverItem(entry));
    captureEditor("editor-flyout-states");
    QTest::keyClick(m_window, Qt::Key_Escape);
    QTRY_VERIFY(!findItem("wedgeDownToolButton") || !findItem("wedgeDownToolButton")->isVisible());
    QVERIFY(clickItem("bondVariantsButton"));
    auto *triple = findItem("bondTool_3");
    QVERIFY(triple && triple->isVisible());
    QTRY_VERIFY(menu->property("opened").toBool());
    QVERIFY(!m_window->grabWindow().isNull());
    triple->forceActiveFocus(Qt::TabFocusReason);
    QTRY_VERIFY(triple->hasActiveFocus());
    QTest::keyClick(m_window, Qt::Key_Space);
    QTRY_COMPARE(canvas->property("tool").toString(), QString("bond:3"));
    QVERIFY(clickItem("selectToolButton"));
    QVERIFY(clickItem("physicsPro"));
    QVERIFY(!m_window->property("proMode").toBool());
    const auto graph = m_model->projectGraph();
    auto *nav = findItem("tabEditorButton");
    auto *navToggle = findItem("editorNavToggle");
    auto *inspector = findItem("editorInspector");
    auto *dockToggle = findItem("editorInspectorToggle");
    QVERIFY(nav && navToggle && inspector && dockToggle);
    const bool initiallyCompact = nav->width() < 60;
    if (initiallyCompact)
        QVERIFY(clickItem("editorNavToggle"));
    QTRY_VERIFY(nav->width() > 60);
    QVERIFY(inspector->isVisible());
    const qreal expandedWidth = canvas->width();
    navToggle->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(m_window, Qt::Key_Space);
    QTRY_VERIFY(nav->width() < 60);
    dockToggle->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(m_window, Qt::Key_Space);
    QTRY_VERIFY(!inspector->isVisible() && canvas->width() > expandedWidth + 200);
    QVERIFY(QMetaObject::invokeMethod(canvas, "fitView"));
    captureEditor("editor-compact-panels");
    QVERIFY(clickItem("editorInspectorToggle"));
    QVERIFY(clickItem("editorNavToggle"));
    QTRY_VERIFY(nav->width() > 60 && inspector->isVisible());
    QVERIFY(QMetaObject::invokeMethod(canvas, "fitView"));
    captureEditor("expanded-panels");
    if (initiallyCompact)
        QVERIFY(clickItem("editorNavToggle"));
    QCOMPARE(m_model->projectGraph(), graph);
    QVERIFY(display->setProperty("currentIndex", 0));
}

void ChemistryGuiTest::editorSelectedCleanup()
{
    configureEditor(true, true);
    importEditorFixture("CCO", 3);
    const auto atoms = m_model->atoms();
    const int a = atoms[0].toMap()["id"].toInt();
    const int b = atoms[1].toMap()["id"].toInt();
    const int c = atoms[2].toMap()["id"].toInt();
    QVERIFY(m_model->moveAtom(a, 165, 160));
    QVERIFY(m_model->moveAtom(b, 237, 152));
    QVERIFY(m_model->moveAtom(c, 287, 125));
    const auto distorted = m_model->projectGraph();
    const auto fixedAtom = m_model->atomById(a).toMap();
    auto *canvas = findItem("moleculeCanvas");
    QVERIFY(canvas);
    QVERIFY(QMetaObject::invokeMethod(canvas, "fitDrawing", Q_ARG(QVariant, QVariant(1.8))));
    QTest::mouseClick(m_window, Qt::LeftButton, Qt::NoModifier, atomScenePoint(m_model->atomById(b).toMap()));
    QTest::mouseClick(m_window, Qt::LeftButton, Qt::ShiftModifier, atomScenePoint(m_model->atomById(c).toMap()));
    QTRY_COMPARE(canvas->property("selectedIds").toList(), (QVariantList{b, c}));
    QVERIFY(clickItem("cleanupSelectionButton"));
    QTRY_VERIFY_WITH_TIMEOUT(!m_depiction->busy() && m_model->projectGraph() != distorted, 20000);
    QCOMPARE(m_model->atomById(a).toMap(), fixedAtom);
    QCOMPARE(canvas->property("selectedIds").toList(), (QVariantList{b, c}));
    const auto after = m_model->projectGraph();
    captureEditor("editor-cleanup-selection");
    QVERIFY(clickItem("undoButton"));
    QCOMPARE(m_model->projectGraph(), distorted);
    QVERIFY(clickItem("redoButton"));
    QCOMPARE(m_model->projectGraph(), after);
    QCOMPARE(m_model->atomById(a).toMap(), fixedAtom);
}

void ChemistryGuiTest::editorStateSpecimen_data()
{
    QTest::addColumn<bool>("light");
    QTest::addColumn<int>("percent");
    QTest::newRow("dark") << false << 100;
    QTest::newRow("light") << true << 140;
    QTest::newRow("light-default") << true << 100;
    QTest::newRow("dark-enlarged") << false << 140;
}

void ChemistryGuiTest::editorStateSpecimen()
{
    const QPoint previousPointer = QCursor::pos();
    const auto restorePointer = qScopeGuard([previousPointer] { QCursor::setPos(previousPointer); });
    QFETCH(bool, light);
    QFETCH(int, percent);
    configureEditor(light, true, percent);
    importEditorFixture("Cn1c(=O)c2c(ncn2C)n(C)c1=O", 14);
    auto *canvas = findItem("moleculeCanvas");
    auto *display = findItem("editorDisplayStyle");
    QVERIFY(canvas && display && display->setProperty("currentIndex", 1));
    QVERIFY(QMetaObject::invokeMethod(canvas, "fitView"));
    if (percent == 140)
        captureEditor(light ? "enlarged-editor" : "enlarged-editor-dark");
    const auto specimenPath = QFINDTESTDATA("qml/EditorSpecimen.qml");
    QVERIFY(!specimenPath.isEmpty());
    QQmlComponent component(m_engine, QUrl::fromLocalFile(specimenPath));
    QScopedPointer<QObject> specimen(component.create());
    QVERIFY2(specimen, qPrintable(component.errorString()));
    auto *item = qobject_cast<QQuickItem *>(specimen.data());
    QVERIFY(item);
    item->setParentItem(m_window->contentItem());
    item->setZ(1000);
    QVERIFY(item->setProperty("light", light));
    QVERIFY(item->setProperty("textScale", percent / 100.0));
    item->setSize(QSizeF(item->implicitWidth(), item->implicitHeight()));
    item->setPosition(QPointF(qRound((m_window->width() - item->width()) / 2),
                              qRound((m_window->height() - item->height()) / 2)));
    m_window->grabWindow();
    auto *hover = findItem("specimenHover");
    auto *press = findItem("specimenPress");
    auto *focus = findItem("specimenFocus");
    auto *selected = findItem("specimenSelected");
    auto *disabled = findItem("specimenDisabled");
    auto *error = findItem("specimenError");
    auto *busy = findItem("specimenBusy");
    QVERIFY(hover && press && focus && selected && disabled && error && busy);
    QVERIFY(!disabled->isEnabled());
    QVERIFY(selected->property("selected").toBool() || selected->property("checked").toBool());
    QVERIFY(error->isVisible() && busy->isVisible());
    focus->forceActiveFocus(Qt::TabFocusReason);
    QTRY_VERIFY(focus->hasActiveFocus() && focus->property("visualFocus").toBool());
    QVERIFY(hoverItem(hover));
    const QString suffix = "-" + QString::fromLatin1(QTest::currentDataTag());
    const QFont font = hover->property("font").value<QFont>();
    const QFontInfo resolved(font);
    const QFontMetricsF metrics(font);
    qInfo() << "Specimen primary family" << resolved.family() << "installed"
            << QFontDatabase::families().contains(resolved.family()) << "height/ascent/descent"
            << metrics.height() << metrics.ascent() << metrics.descent();
    captureEditor(light && percent == 140 ? "editor-mixed-script-enlarged" : "specimen" + suffix);
    const auto point = press->mapToScene(press->boundingRect().center()).toPoint();
    QTest::mousePress(m_window, Qt::LeftButton, Qt::NoModifier, point);
    QVERIFY(press->property("down").toBool());
    captureEditor("specimen-pressed" + suffix);
    QTest::mouseRelease(m_window, Qt::LeftButton, Qt::NoModifier, point);
    QVERIFY(!press->property("down").toBool());
    specimen.reset();
    QVERIFY(display->setProperty("currentIndex", 0));
    configureEditor(false, true);
}

void ChemistryGuiTest::editorIconWorkflow()
{
    m_beforeEditorEvidence = m_window->size();
    const auto available = m_window->screen()->availableSize();
    m_window->resize(QSize(1560,880).boundedTo(available - QSize(32,80)));
    QVERIFY(QMetaObject::invokeMethod(m_window,"setPro",Q_ARG(QVariant,QVariant(false))));
    typeIntoField("importSmilesField","Cn1c(=O)c2c(ncn2C)n(C)c1=O");
    QVERIFY(clickItem("importSmilesButton"));
    QTRY_COMPARE_WITH_TIMEOUT(m_model->atomCount(),14,20000);
    auto *canvas = findItem("moleculeCanvas");
    QVERIFY(canvas);
    QVERIFY(QMetaObject::invokeMethod(canvas,"fitView"));
    analyzeAndWait(__FILE__,__LINE__);
    QCOMPARE(m_controller->formula(),QString("C8H10N4O2"));
    const double zoom = canvas->property("zoom").toDouble();
    const double panY = canvas->property("panY").toDouble();
    for (const auto &atom : m_model->atoms()) {
        const double center = atom.toMap().value("y").toDouble() * zoom + panY;
        QVERIFY(center - 14 * zoom >= canvas->property("topInset").toDouble());
        QVERIFY(center + 14 * zoom <= canvas->height() - canvas->property("bottomInset").toDouble());
    }
    const auto graph = m_model->projectGraph();
    for (const auto &tool : {"panToolButton","bondTool_2","wedgeDownToolButton","selectToolButton"}) {
        if (QString(tool) == "bondTool_2" || QString(tool) == "wedgeDownToolButton")
            QVERIFY(clickItem("bondVariantsButton"));
        auto *button = findItem(tool);
        QVERIFY(button && !button->property("text").toString().isEmpty());
        QVERIFY(clickItem(tool));
    }
    auto *display = findItem("editorDisplayStyle");
    QVERIFY(display && display->setProperty("currentIndex", 1));
    QTRY_VERIFY(canvas->property("skeletal").toBool());
    QCOMPARE(m_model->projectGraph(),graph);
    const auto capture=qEnvironmentVariable("CHEMLAB_CHEMISTRY_CAPTURE");
    if (!capture.isEmpty()) {
        const auto frame=m_window->grabWindow();
        QVERIFY(!frame.isNull());
        QVERIFY(frame.save(QDir(capture).filePath("molecule-editor-icons.png")));
    }
    QVERIFY(display->setProperty("currentIndex", 0));
    const auto firstAtom = m_model->atoms().first().toMap();
    const QPointF local(firstAtom["x"].toDouble()*zoom + canvas->property("panX").toDouble(),
                        firstAtom["y"].toDouble()*zoom + panY);
    QTest::mouseClick(m_window, Qt::LeftButton, Qt::NoModifier, canvas->mapToScene(local).toPoint());
    auto *properties = findItem("selectionProperties");
    QTRY_VERIFY(properties && properties->isVisible());
    QVERIFY(properties->property("text").toString().contains(QStringLiteral("원자 번호")));
    if (!capture.isEmpty())
        QVERIFY(m_window->grabWindow().save(QDir(capture).filePath("editor-inspect-atom.png")));
    auto *handle = findItem("inspectorHandle");
    auto *inspector = findItem("editorInspector");
    QVERIFY(handle && inspector);
    const double initialWidth = inspector->width();
    const QPoint start = handle->mapToScene(handle->boundingRect().center()).toPoint();
    const int shift = initialWidth > 330 ? 32 : -32;
    QTest::mousePress(m_window, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(m_window, start+QPoint(shift,0));
    QTest::mouseRelease(m_window, Qt::LeftButton, Qt::NoModifier, start+QPoint(shift,0));
    // Let the layout apply the new preferred width before reading the handle again.
    QVERIFY(!m_window->grabWindow().isNull());
    QTRY_VERIFY(qAbs(inspector->width()-initialWidth) >= 20);
    const QPoint finish = handle->mapToScene(handle->boundingRect().center()).toPoint();
    QTest::mousePress(m_window, Qt::LeftButton, Qt::NoModifier, finish);
    QTest::mouseMove(m_window, finish-QPoint(shift,0));
    QTest::mouseRelease(m_window, Qt::LeftButton, Qt::NoModifier, finish-QPoint(shift,0));
    QVERIFY(!m_window->grabWindow().isNull());
    QTRY_COMPARE(inspector->width(), initialWidth);
    QVERIFY(QMetaObject::invokeMethod(canvas,"clearSelection"));
    QCOMPARE(m_model->projectGraph(),graph);
    QVERIFY(QMetaObject::invokeMethod(canvas,"resetView"));
}

void ChemistryGuiTest::importEthanolBySmilesAndAnalyze()
{
    QVERIFY(resetDocument());
    QCOMPARE(m_model->atomCount(), 0);

    typeIntoField("importSmilesField", "CCO");
    QVERIFY(clickItem("importSmilesButton"));
    QVERIFY(QTest::qWaitFor([&]() { return !m_controller->busy(); }, 20000));

    // The import loaded the RDKit-laid-out structure into the editor model.
    QCOMPARE(m_model->atomCount(), 3);
    QCOMPARE(m_model->bondCount(), 2);
    QCOMPARE(m_model->errorString(), QString());

    analyzeAndWait(__FILE__, __LINE__);
    QCOMPARE(m_controller->formula(), "C2H6O");
    QCOMPARE(m_controller->canonicalSmiles(), "CCO");
    QCOMPARE(m_controller->molecularWeight(), 46.069);
    QVERIFY(m_controller->errorText().isEmpty());
}

void ChemistryGuiTest::drawBenzeneRingAndAnalyze()
{
    QVERIFY(resetDocument());
    QVERIFY(clickItem("ringToolButton"));
    QVERIFY(clickCanvas(300, 200));

    QCOMPARE(m_model->atomCount(), 6);
    QCOMPARE(m_model->bondCount(), 6);

    analyzeAndWait(__FILE__, __LINE__);
    QCOMPARE(m_controller->formula(), "C6H6");
    QCOMPARE(m_controller->canonicalSmiles(), "c1ccccc1");
    QCOMPARE(m_controller->molecularWeight(), 78.114);
}

void ChemistryGuiTest::editingStructureTriggersUpdatedAnalysis()
{
    QVERIFY(clickItem("ringToolButton"));
    QVERIFY(clickCanvas(300, 200));
    QCOMPARE(m_model->atomCount(), 6);
    const QVariantList atoms = m_model->atoms();
    const QVariantMap first = atoms.first().toMap();
    QVERIFY(clickItem("elementTool_N"));
    QVERIFY(clickCanvas(first.value("x").toDouble(), first.value("y").toDouble()));

    QCOMPARE(m_model->atomCount(), 6);
    QCOMPARE(m_model->atomById(first.value("id").toInt()).toMap().value("element").toString(), "N");

    analyzeAndWait(__FILE__, __LINE__);
    QCOMPARE(m_controller->formula(), "C5H5N");
    QCOMPARE(m_controller->canonicalSmiles(), "c1ccncc1");
    QVERIFY(m_controller->molecularWeight() > 78.0);
    QVERIFY(m_controller->molecularWeight() < 80.0);
}

void ChemistryGuiTest::drawEthanolByHandAndAnalyze()
{
    QVERIFY(resetDocument());

    QVERIFY(clickItem("elementTool_C"));
    QVERIFY(clickCanvas(200, 200));
    QCOMPARE(m_model->atomCount(), 1);

    QVERIFY(clickItem("bondVariantsButton"));
    QVERIFY(clickItem("bondTool_1"));
    QVERIFY(dragOnCanvas(200, 200, 270, 200));
    QVERIFY(dragOnCanvas(270, 200, 340, 200));
    QCOMPARE(m_model->atomCount(), 3);
    QCOMPARE(m_model->bondCount(), 2);

    QVERIFY(clickItem("elementTool_O"));
    QVERIFY(clickCanvas(340, 200));
    QCOMPARE(m_model->atomAt(340.0, 200.0).toMap().value("element").toString(), "O");

    analyzeAndWait(__FILE__, __LINE__);
    QCOMPARE(m_controller->formula(), "C2H6O");
    QCOMPARE(m_controller->canonicalSmiles(), "CCO");
    QCOMPARE(m_controller->molecularWeight(), 46.069);
}

void ChemistryGuiTest::invalidStructureIsReportedAndAppRecovers()
{
    // Build a pentavalent carbon: RDKit must reject the structure.
    QVERIFY(resetDocument());
    QVERIFY(clickItem("elementTool_C"));
    QVERIFY(clickCanvas(260, 200));

    QVERIFY(clickItem("bondVariantsButton"));
    QVERIFY(clickItem("bondTool_1"));
    QVERIFY(dragOnCanvas(260, 200, 330, 200));
    QVERIFY(dragOnCanvas(260, 200, 190, 200));
    QVERIFY(dragOnCanvas(260, 200, 260, 130));
    QVERIFY(dragOnCanvas(260, 200, 260, 270));
    QVERIFY(dragOnCanvas(260, 200, 330, 270));
    QCOMPARE(m_model->bondCount(), 5);

    QVERIFY(clickItem("analyzeStructureButton"));
    QVERIFY(QTest::qWaitFor([&]() { return !m_controller->busy(); }, 20000));
    QVERIFY(!m_controller->errorText().isEmpty());
    QVERIFY(m_controller->formula().isEmpty());

    // Recovery: erase one bond and its now-disconnected carbon, leaving a
    // valid structure (neopentane, C with four carbon substituents), then
    // analyze again successfully.
    QVERIFY(clickItem("eraseToolButton"));
    QVERIFY(clickCanvas(295, 200)); // midpoint of the bond drawn to (330, 200)
    QCOMPARE(m_model->bondCount(), 4);
    QVERIFY(clickCanvas(330, 200)); // the disconnected carbon atom
    QCOMPARE(m_model->atomCount(), 5);

    analyzeAndWait(__FILE__, __LINE__);
    QCOMPARE(m_controller->formula(), "C5H12");
    QVERIFY(m_controller->errorText().isEmpty());
}

void ChemistryGuiTest::smilesPageStillAnalyzes()
{
    QVERIFY(clickItem("tabSmilesButton"));
    QTest::qWait(100);

    typeIntoField("smilesInputField", "O");
    QVERIFY(clickItem("smilesAnalyzeButton"));
    QVERIFY(QTest::qWaitFor([&]() { return !m_controller->busy(); }, 20000));

    QCOMPARE(m_controller->formula(), "H2O");
    QCOMPARE(m_controller->canonicalSmiles(), "O");
    QCOMPARE(m_controller->molecularWeight(), 18.015);
    QCOMPARE(m_controller->descriptors()["exact_mass"].toMap()["unit"].toString(),QString("Da"));
    QCOMPARE(m_controller->descriptors()["ring_count"].toMap()["value"].toInt(),0);
    QVERIFY(clickItem("smilesDescriptors"));
    QTRY_VERIFY(findItem("descriptorValue_exact_mass"));
    QVERIFY(findItem("descriptorValue_exact_mass")->property("text").toString().contains(" Da"));
    QTest::keyClick(m_window,Qt::Key_Escape);

    QVERIFY(clickItem("tabEditorButton"));
    QTest::qWait(100);
}

void ChemistryGuiTest::undoRedoControlsRestoreDrawnAtom()
{
    QVERIFY(resetDocument());
    QVERIFY(clickItem("elementTool_C"));
    QVERIFY(clickCanvas(200, 200));
    QCOMPARE(m_model->atomCount(), 1);
    QVERIFY(clickItem("undoButton"));
    QCOMPARE(m_model->atomCount(), 0);
    QVERIFY(clickItem("redoButton"));
    QCOMPARE(m_model->atomCount(), 1);
}

void ChemistryGuiTest::zoomedCanvasUsesModelCoordinates()
{
    QVERIFY(resetDocument());
    const int atom = m_model->addAtom("C", 200, 180);
    QQuickItem *canvas = findItem("moleculeCanvas");
    QVERIFY(canvas);
    QVERIFY(canvas->setProperty("zoom", 2.0));
    QVERIFY(canvas->setProperty("panX", 20.0));
    QVERIFY(canvas->setProperty("panY", 30.0));
    QVERIFY(clickItem("elementTool_O"));
    const QPointF scene = canvas->mapToScene(QPointF(420, 390));
    QTest::mouseClick(m_window, Qt::LeftButton, Qt::KeyboardModifiers(), scene.toPoint());
    QCOMPARE(m_model->atomById(atom).toMap().value("element").toString(), QStringLiteral("O"));
    canvas->setWidth(canvas->width() - 10);
    QCOMPARE(m_model->atomById(atom).toMap().value("x").toDouble(), 200.0);
    QVERIFY(canvas->setProperty("zoom", 1.0));
    QVERIFY(canvas->setProperty("panX", 0.0));
    QVERIFY(canvas->setProperty("panY", 0.0));
}

void ChemistryGuiTest::groupMoveIsOneUndoStep()
{
    QVERIFY(resetDocument());
    const int a = m_model->addAtom("C", 150, 200);
    const int b = m_model->addAtom("O", 220, 200);
    const int c = m_model->addAtom("N", 300, 200);
    QVERIFY(clickItem("selectToolButton"));
    QQuickItem *canvas = findItem("moleculeCanvas");
    QVERIFY(canvas);
    const QPoint first = canvas->mapToScene(QPointF(150, 200)).toPoint();
    const QPoint second = canvas->mapToScene(QPointF(220, 200)).toPoint();
    QTest::mouseClick(m_window, Qt::LeftButton, Qt::ShiftModifier, first);
    QTest::mouseClick(m_window, Qt::LeftButton, Qt::ShiftModifier, second);
    QTest::mousePress(m_window, Qt::LeftButton, Qt::KeyboardModifiers(), first);
    QTest::mouseMove(m_window, first + QPoint(40, 10));
    QTest::mouseRelease(m_window, Qt::LeftButton, Qt::KeyboardModifiers(), first + QPoint(40, 10));
    QCOMPARE(m_model->atomById(a).toMap().value("x").toDouble(), 190.0);
    QCOMPARE(m_model->atomById(b).toMap().value("x").toDouble(), 260.0);
    QCOMPARE(m_model->atomById(c).toMap().value("x").toDouble(), 300.0);
    QVERIFY(m_model->undo());
    QCOMPARE(m_model->atomById(a).toMap().value("x").toDouble(), 150.0);
    QCOMPARE(m_model->atomById(b).toMap().value("x").toDouble(), 220.0);
}

void ChemistryGuiTest::groupDeleteRemovesAllSelectedAtomsAndBonds()
{
    QVERIFY(resetDocument());
    const int a = m_model->addAtom("C", 150, 200);
    const int b = m_model->addAtom("O", 220, 200);
    const int c = m_model->addAtom("N", 300, 200);
    m_model->connectAtoms(a, b, 1);
    m_model->connectAtoms(b, c, 1);
    QVERIFY(clickItem("selectToolButton"));
    QQuickItem *canvas = findItem("moleculeCanvas");
    QVERIFY(canvas);
    QTest::mouseClick(m_window, Qt::LeftButton, Qt::ShiftModifier,
                      canvas->mapToScene(QPointF(150, 200)).toPoint());
    QTest::mouseClick(m_window, Qt::LeftButton, Qt::ShiftModifier,
                      canvas->mapToScene(QPointF(220, 200)).toPoint());
    QVERIFY(QMetaObject::invokeMethod(canvas, "deleteSelection"));
    QCOMPARE(m_model->atomCount(), 1);
    QCOMPARE(m_model->bondCount(), 0);
    QCOMPARE(m_model->atomById(c).toMap().value("element").toString(), QStringLiteral("N"));
    QVERIFY(m_model->undo());
    QCOMPARE(m_model->atomCount(), 3);
    QCOMPARE(m_model->bondCount(), 2);
}

void ChemistryGuiTest::clickBondFusesRingAndAnalyzes()
{
    QVERIFY(resetDocument());
    const int a = m_model->addAtom("C", 150, 200);
    const int b = m_model->addAtom("C", 220, 200);
    const int shared = m_model->connectAtoms(a, b, 1);
    QVERIFY(clickItem("ringToolButton"));
    QVERIFY(clickCanvas(185, 203));
    QCOMPARE(m_model->atomCount(), 6);
    QCOMPARE(m_model->bondCount(), 6);
    QVERIFY(m_model->bondById(shared).isValid());
    analyzeAndWait(__FILE__, __LINE__);
    QCOMPARE(m_controller->formula(), "C6H6");
    QCOMPARE(m_controller->canonicalSmiles(), "c1ccccc1");
}

void ChemistryGuiTest::pyramidaneImportRoundTripsThroughEditor()
{
    QVERIFY(resetDocument());
    typeIntoField("importSmilesField", "C12C3C4C1C234");
    QVERIFY(clickItem("importSmilesButton"));
    QVERIFY(QTest::qWaitFor([&]() { return !m_controller->busy(); }, 20000));
    QCOMPARE(m_model->atomCount(), 5);
    QCOMPARE(m_model->bondCount(), 8);
    MoleculeEditorModel reopened;
    QVERIFY(reopened.loadFromMolblock(m_model->toMolblock()));
    QCOMPARE(reopened.atomCount(), 5);
    QCOMPARE(reopened.bondCount(), 8);
    analyzeAndWait(__FILE__, __LINE__);
    QCOMPARE(m_controller->formula(), "C5H4");
}

void ChemistryGuiTest::editedStructureHidesStaleAnalysis()
{
    QVERIFY(resetDocument());
    const int atom = m_model->addAtom("C", 180, 180);
    analyzeAndWait(__FILE__, __LINE__);
    QQuickItem *results = findItem("editorResults");
    QVERIFY(results);
    QVERIFY(results->property("showResult").toBool());
    QVERIFY(m_model->setAtomElement(atom, "O"));
    QVERIFY(!results->property("showResult").toBool());
    QVERIFY(m_model->undo());
    QVERIFY(results->property("showResult").toBool());
}

void ChemistryGuiTest::resultPanelStartsAtTopAndCanScroll()
{
    QQuickItem *scroll = findItem("actionScroll");
    QVERIFY(scroll);
    QObject *flickable = qvariant_cast<QObject *>(scroll->property("contentItem"));
    QVERIFY(flickable);
    QCOMPARE(flickable->property("contentY").toDouble(), 0.0);
    // Use a short viewport so compact inspectors also exercise overflow.
    QQmlProperty margin(scroll, "anchors.bottomMargin");
    const auto previousMargin = margin.read();
    QVERIFY(margin.write(scroll->parentItem()->height() - 180));
    QTRY_VERIFY(scroll->height() <= 180);
    QVERIFY(flickable->property("contentHeight").toDouble() > scroll->height());
    QVERIFY(flickable->setProperty("contentY", scroll->height()));
    QVERIFY(flickable->property("contentY").toDouble() > 0.0);
    QVERIFY(flickable->setProperty("contentY", 0.0));
    QVERIFY(margin.write(previousMargin));
}

void ChemistryGuiTest::marqueeSelectsOnlyAtomsInsideRectangle()
{
    QVERIFY(resetDocument());
    const int a = m_model->addAtom("C", 150, 200);
    const int b = m_model->addAtom("O", 220, 200);
    const int c = m_model->addAtom("N", 300, 200);
    QVERIFY(clickItem("selectToolButton"));
    QVERIFY(dragOnCanvas(120, 170, 245, 230));
    QQuickItem *canvas = findItem("moleculeCanvas");
    QVERIFY(canvas);
    const QVariantList selected = canvas->property("selectedIds").toList();
    QCOMPARE(selected.size(), 2);
    QVERIFY(selected.contains(a));
    QVERIFY(selected.contains(b));
    QVERIFY(!selected.contains(c));
}

void ChemistryGuiTest::failedEditorAnalysisCannotReuseLegacyResult()
{
    QVERIFY(resetDocument());
    const int center = m_model->addAtom("C", 250, 210);
    for (int i = 0; i < 5; ++i) {
        const int neighbor = m_model->addAtom("C", 120 + i * 55, 320);
        m_model->connectAtoms(center, neighbor, 1);
    }
    analyzeAndWait(__FILE__, __LINE__);
    QVERIFY(!m_controller->errorText().isEmpty());
    QVERIFY(clickItem("tabSmilesButton"));
    typeIntoField("smilesInputField", "O");
    QVERIFY(clickItem("smilesAnalyzeButton"));
    QVERIFY(QTest::qWaitFor([&]() { return !m_controller->busy(); }, 20000));
    QCOMPARE(m_controller->formula(), "H2O");
    QVERIFY(clickItem("tabEditorButton"));
    QQuickItem *results = findItem("editorResults");
    QVERIFY(results);
    QVERIFY(!results->property("showResult").toBool());
}

void ChemistryGuiTest::bondGeometryTrimsLabelsWithoutChangingAtoms()
{
    QVERIFY(resetDocument());
    const int carbon = m_model->addAtom("C", 150, 200);
    const int oxygen = m_model->addAtom("O", 220, 200);
    m_model->connectAtoms(carbon, oxygen, 2);
    QQuickItem *canvas = findItem("moleculeCanvas");
    QVERIFY(canvas);
    QVariant geometry;
    const QVariant bond = m_model->bonds().first();
    QVERIFY(QMetaObject::invokeMethod(canvas, "bondGeometry", Q_RETURN_ARG(QVariant, geometry),
                                      Q_ARG(QVariant, bond), Q_ARG(QVariant, QVariant(QVariantMap{}))));
    const QVariantMap endpoints = geometry.toMap();
    QCOMPARE(endpoints.value("x1").toDouble(), 166.0);
    QCOMPARE(endpoints.value("x2").toDouble(), 204.0);
    QVERIFY(canvas->setProperty("zoom", 2.0));
    geometry.clear();
    QVERIFY(QMetaObject::invokeMethod(canvas, "bondGeometry", Q_RETURN_ARG(QVariant, geometry),
                                      Q_ARG(QVariant, bond), Q_ARG(QVariant, QVariant(QVariantMap{}))));
    QCOMPARE(geometry.toMap().value("x1").toDouble(), 166.0);
    QCOMPARE(m_model->atomById(carbon).toMap().value("x").toDouble(), 150.0);
    QCOMPARE(m_model->atomById(oxygen).toMap().value("x").toDouble(), 220.0);
    QVERIFY(canvas->setProperty("zoom", 1.0));
}

void ChemistryGuiTest::importGraphRoundTrip_data()
{
    QTest::addColumn<QString>("smiles");
    QTest::addColumn<QString>("formula");
    QTest::addColumn<int>("atoms");
    QTest::addColumn<int>("bonds");
    QTest::addColumn<QString>("stereoMarker");
    QTest::newRow("naphthalene") << "c1ccc2ccccc2c1" << "C10H8" << 10 << 11 << "";
    QTest::newRow("explicit-h") << "[H]O[H]" << "H2O" << 3 << 2 << "";
    QTest::newRow("fragments") << "C.O" << "CH6O" << 2 << 0 << "";
    QTest::newRow("charged") << "[NH4+]" << "H4N+" << 1 << 0 << "";
    QTest::newRow("tetrahedral") << "F[C@](Cl)(Br)I" << "CBrClFI" << 5 << 4 << "@";
    QTest::newRow("double-bond") << "F/C=C/F" << "C2H2F2" << 4 << 3 << "/";
}

void ChemistryGuiTest::importGraphRoundTrip()
{
    QFETCH(QString, smiles);
    QFETCH(QString, formula);
    QFETCH(int, atoms);
    QFETCH(int, bonds);
    QFETCH(QString, stereoMarker);
    QVERIFY(resetDocument());
    typeIntoField("importSmilesField", smiles);
    QVERIFY(clickItem("importSmilesButton"));
    QVERIFY(QTest::qWaitFor([&]() { return !m_controller->busy(); }, 20000));
    QCOMPARE(m_model->atomCount(), atoms);
    QCOMPARE(m_model->bondCount(), bonds);
    MoleculeEditorModel reopened;
    QVERIFY(reopened.loadFromMolblock(m_model->toMolblock()));
    QCOMPARE(reopened.atomCount(), atoms);
    QCOMPARE(reopened.bondCount(), bonds);
    for (int i = 0; i < atoms; ++i) {
        QCOMPARE(reopened.atoms().at(i).toMap().value("element"), m_model->atoms().at(i).toMap().value("element"));
        QCOMPARE(reopened.atoms().at(i).toMap().value("charge"), m_model->atoms().at(i).toMap().value("charge"));
    }
    for (int i = 0; i < bonds; ++i) {
        QCOMPARE(reopened.bonds().at(i).toMap().value("order"), m_model->bonds().at(i).toMap().value("order"));
        QCOMPARE(reopened.bonds().at(i).toMap().value("stereo"), m_model->bonds().at(i).toMap().value("stereo"));
    }
    analyzeAndWait(__FILE__, __LINE__);
    QCOMPARE(m_controller->formula(), formula);
    if (!stereoMarker.isEmpty())
        QVERIFY(m_controller->canonicalSmiles().contains(stereoMarker));
}

void ChemistryGuiTest::zoomedGroupDragMovesOnlySelectedAtomsOnce()
{
    QVERIFY(resetDocument());
    const int a = m_model->addAtom("C", 150, 200);
    const int b = m_model->addAtom("O", 220, 200);
    const int c = m_model->addAtom("N", 300, 200);
    m_model->connectAtoms(a, b, 1);
    m_model->connectAtoms(b, c, 1);
    QQuickItem *canvas = findItem("moleculeCanvas");
    QVERIFY(canvas);
    QVERIFY(canvas->setProperty("zoom", 2.0));
    QVERIFY(canvas->setProperty("panX", 20.0));
    QVERIFY(canvas->setProperty("panY", -100.0));
    QVERIFY(clickItem("selectToolButton"));
    const QPoint first = atomScenePoint(m_model->atomById(a).toMap());
    const QPoint second = atomScenePoint(m_model->atomById(b).toMap());
    QTest::mouseClick(m_window, Qt::LeftButton, Qt::ShiftModifier, first);
    QTest::mouseClick(m_window, Qt::LeftButton, Qt::ShiftModifier, second);
    QTest::mousePress(m_window, Qt::LeftButton, Qt::KeyboardModifiers(), first);
    QTest::mouseMove(m_window, first + QPoint(40, 20), 30);
    QTRY_COMPARE(m_model->atomById(a).toMap().value("x").toDouble(), 170.0);
    QTest::mouseRelease(m_window, Qt::LeftButton, Qt::KeyboardModifiers(), first + QPoint(40, 20));
    QCOMPARE(m_model->atomById(a).toMap().value("x").toDouble(), 170.0);
    QCOMPARE(m_model->atomById(b).toMap().value("x").toDouble(), 240.0);
    QCOMPARE(m_model->atomById(c).toMap().value("x").toDouble(), 300.0);
    QVERIFY(m_model->undo());
    QCOMPARE(m_model->atomById(a).toMap().value("x").toDouble(), 150.0);
    QCOMPARE(m_model->atomById(b).toMap().value("x").toDouble(), 220.0);
    QVERIFY(canvas->setProperty("zoom", 1.0));
    QVERIFY(canvas->setProperty("panX", 0.0));
    QVERIFY(canvas->setProperty("panY", 0.0));
}

void ChemistryGuiTest::fitViewShowsWideStructureWithoutChangingMolfile()
{
    QVERIFY(resetDocument());
    int previous = -1;
    for (int i = 0; i < 58; ++i) {
        const int atom = m_model->addAtom("C", -2000 + 70 * i, 100);
        if (previous >= 0)
            m_model->connectAtoms(previous, atom, 1);
        previous = atom;
    }
    const QString before = m_model->toMolblock();
    QQuickItem *canvas = findItem("moleculeCanvas");
    QVERIFY(canvas);
    QVERIFY(QMetaObject::invokeMethod(canvas, "fitView"));
    const double zoom = canvas->property("zoom").toDouble();
    const double panX = canvas->property("panX").toDouble();
    QVERIFY(zoom < 0.25);
    QVERIFY(-2000 * zoom + panX >= 20);
    QVERIFY(1990 * zoom + panX <= canvas->width() - 20);
    QCOMPARE(m_model->toMolblock(), before);
    QVERIFY(QMetaObject::invokeMethod(canvas, "resetView"));
}

void ChemistryGuiTest::aromaticDisplayTracksCurrentStructure()
{
    m_window->show();
    QVERIFY(resetDocument());
    typeIntoField("importSmilesField", "c1ccccc1");
    QVERIFY(clickItem("importSmilesButton"));
    QTRY_VERIFY_WITH_TIMEOUT(!m_controller->busy(), 20000);
    auto *canvas = findItem("moleculeCanvas");
    QVERIFY(canvas);
    QVERIFY(clickItem("editorViewTab"));
    QVERIFY(clickItem("aromaticDisplayToggle"));
    QVERIFY(clickItem("editorPropertiesTab"));
    QCOMPARE(canvas->property("aromaticity").toMap().value("atom_count").toInt(), 6);
    const QString before = m_model->toMolblock();
    QVariant aromatic;
    QVERIFY(QMetaObject::invokeMethod(canvas, "isAromaticBond", Q_RETURN_ARG(QVariant, aromatic),
                                     Q_ARG(QVariant, m_model->bonds().first())));
    QVERIFY(aromatic.toBool());
    QCOMPARE(m_model->toMolblock(), before);
    QVERIFY(m_model->setAtomElement(m_model->atoms().first().toMap().value("id").toInt(), "N"));
    QVERIFY(canvas->property("aromaticity").toMap().isEmpty());
    QVERIFY(m_model->undo());
    QCOMPARE(canvas->property("aromaticity").toMap().value("atom_count").toInt(), 6);
}

void ChemistryGuiTest::delayedImportPreservesNewEdits()
{
    QVERIFY(resetDocument());
    typeIntoField("importSmilesField", "CCO");
    QVERIFY(clickItem("importSmilesButton"));
    m_model->addAtom("N", 200, 200);
    const QString edited = m_model->toMolblock();
    QTRY_VERIFY_WITH_TIMEOUT(!m_controller->busy(), 20000);
    QCOMPARE(m_model->toMolblock(), edited);
}

void ChemistryGuiTest::conformerPreviewPreservesEditor()
{
#ifndef CHEMLAB_HAS_QUICK3D
    QSKIP("Optional Qt Quick 3D SDK is unavailable.");
#else
    QTest::failOnWarning(QRegularExpression(".*(Pending resource cleanup queue not empty|TypeError).*"));
    m_window->show();
    QVERIFY(resetDocument());
    typeIntoField("importSmilesField", "CCO");
    QVERIFY(clickItem("importSmilesButton"));
    QTRY_VERIFY_WITH_TIMEOUT(!m_controller->busy(), 20000);
    const QString original = m_model->toMolblock();
    QPointer<QQuickItem> retainedViewport;
    for (int cycle = 0; cycle < 3; ++cycle) {
        QVERIFY(clickItem("generateConformerButton"));
        QTRY_VERIFY_WITH_TIMEOUT(!m_controller->busy(), 20000);
        QVERIFY2(m_controller->errorText().isEmpty(), qPrintable(m_controller->errorText()));
        QTRY_VERIFY(findItem("conformerViewport"));
        if (cycle == 0)
            retainedViewport = findItem("conformerViewport");
        else
            QCOMPARE(findItem("conformerViewport"), retainedViewport.data());
        QCOMPARE(findItem("conformerViewport")->property("atomCount").toInt(), 9);
        // Real rendering allocates the resources whose lifetime is under test.
        QVERIFY(!m_window->grabWindow().isNull());
        QCOMPARE(m_model->toMolblock(), original);
        QVERIFY(clickItem("closeConformerButton"));
        QTRY_VERIFY(!retainedViewport || !retainedViewport->isVisible());
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        // Keep the scene registered until window scene-graph invalidation can
        // release its resources on the render thread, including after close.
        QVERIFY(retainedViewport);
    }
#endif
}

void ChemistryGuiTest::conformerCameraAndPicking()
{
#ifndef CHEMLAB_HAS_QUICK3D
    QSKIP("Optional Qt Quick 3D SDK is unavailable.");
#else
    QTest::failOnWarning(QRegularExpression(".*(TypeError|ReferenceError|Binding loop).*"));
    QVERIFY(resetDocument());
    typeIntoField("importSmilesField", "CCCC");
    QVERIFY(clickItem("importSmilesButton"));
    QTRY_VERIFY_WITH_TIMEOUT(!m_controller->busy(), 20000);
    const auto original = m_model->toMolblock();
    QVERIFY(clickItem("generateConformerButton"));
    QTRY_VERIFY_WITH_TIMEOUT(!m_controller->busy(), 20000);
    QQuickItem *viewport = findItem("conformerViewport");
    QVERIFY(viewport);
    QVERIFY(findItem("conformerFitButton"));
    QQuickItem *input = findItem("conformerMouseArea");
    QVERIFY(input);
    const QPoint start = input->mapToScene(QPointF(input->width()/2, input->height()/2)).toPoint();
    QTest::mousePress(m_window, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(m_window, start+QPoint(35,20), 20);
    QTest::mouseRelease(m_window, Qt::LeftButton, Qt::NoModifier, start+QPoint(35,20));
    QVERIFY(viewport->property("yaw").toDouble() != 0.0);
    QTest::mousePress(m_window, Qt::RightButton, Qt::NoModifier, start);
    QTest::mouseMove(m_window, start+QPoint(30,0), 20);
    QTest::mouseRelease(m_window, Qt::RightButton, Qt::NoModifier, start+QPoint(30,0));
    QVERIFY(viewport->property("panX").toDouble() != 0.0);
    QVERIFY(clickItem("conformerResetButton"));
    QCOMPARE(viewport->property("yaw").toDouble(),0.0);
    QCOMPARE(viewport->property("panX").toDouble(),0.0);
    const double fittedDistance = viewport->property("distance").toDouble();
    QVERIFY(clickItem("conformerZoomInButton"));
    QVERIFY(viewport->property("distance").toDouble() < fittedDistance);
    QVERIFY(clickItem("conformerFitButton"));
    QVERIFY(m_geometry->valid());
    QVERIFY(!m_window->grabWindow().isNull());
    // Pick a visible sphere through the actual View3D hit-test and MouseArea.
    for (int i=0; i<m_geometry->atoms().size() && m_geometry->selection().isEmpty(); ++i) {
        QVariant projected;
        QVERIFY(QMetaObject::invokeMethod(viewport,"projectAtom",Q_RETURN_ARG(QVariant,projected),Q_ARG(QVariant,i)));
        const auto position = projected.value<QVector3D>();
        const auto click = input->mapToScene(QPointF(position.x(),position.y())).toPoint();
        QTest::mouseClick(m_window,Qt::LeftButton,Qt::NoModifier,click);
    }
    QVERIFY(!m_geometry->selection().isEmpty());
    QCOMPARE(m_model->toMolblock(),original);
    QVERIFY(!m_window->grabWindow().isNull());
    QVERIFY(clickItem("closeConformerButton"));
    m_model->addAtom("O",300,300);
    QVERIFY(!m_geometry->valid());
    QVERIFY(m_geometry->selection().isEmpty());
#endif
}

void ChemistryGuiTest::conformerMeasurementWorkflow()
{
#ifndef CHEMLAB_HAS_QUICK3D
    QSKIP("Optional Qt Quick 3D SDK is unavailable.");
#else
    QTest::failOnWarning(QRegularExpression(".*(TypeError|ReferenceError|Binding loop).*"));
    QVERIFY(resetDocument());
    typeIntoField("importSmilesField","CCCC");
    QVERIFY(clickItem("importSmilesButton"));
    QTRY_VERIFY_WITH_TIMEOUT(!m_controller->busy(),20000);
    const QString original = m_model->toMolblock();
    QVERIFY(clickItem("generateConformerButton"));
    QTRY_VERIFY_WITH_TIMEOUT(m_geometry->valid(),20000);
    auto *mode = findItem("conformerMeasurementMode");
    QVERIFY(mode);
    auto *chooser = findItem("conformerAtomChooser");
    QVERIFY(chooser);
    for (int n=2; n<=4; ++n) {
        QVERIFY(mode->setProperty("currentIndex",n-1));
        for (int i=0; i<n; ++i) {
            QVERIFY(chooser->setProperty("currentIndex",i));
            QVERIFY(clickItem("conformerSelectAtomButton"));
        }
        QCOMPARE(m_geometry->selection().size(),n);
        QVERIFY(m_geometry->measurement().value("valid").toBool());
        QCOMPARE(findItem("conformerMeasurementReadout")->property("text").toString(),m_geometry->measurementText());
        QCOMPARE(m_geometry->measurement().value("unit").toString(),n==2 ? QStringLiteral("\u00c5") : QStringLiteral("deg"));
    }
    auto *style = findItem("conformerStyle");
    QVERIFY(style);
    auto *input = findItem("conformerMouseArea");
    const QRectF viewportBounds = input->mapRectToScene(input->boundingRect());
    auto captureViewport = [&]() {
        const QImage window = m_window->grabWindow();
        const double scale = double(window.width()) / m_window->width();
        return window.copy(QRectF(viewportBounds.topLeft()*scale,viewportBounds.size()*scale).toAlignedRect());
    };
    const auto selected = m_geometry->selection();
    QSignalSpy geometryChanges(m_geometry, &ConformerModel::geometryChanged);
    auto frame = captureViewport();
    for (int i=1; i<=2; ++i) {
        QVERIFY(style->setProperty("currentIndex",i));
        QTRY_VERIFY(captureViewport() != frame);
        frame = captureViewport();
        QCOMPARE(m_geometry->selection(),selected);
        QVERIFY(m_geometry->measurement().value("valid").toBool());
    }
    QCOMPARE(geometryChanges.count(),0);
    auto *compare = findItem("conformerInitialGeometry");
    QVERIFY(compare);
    QVERIFY(clickItem("conformerEnergyTab"));
    QVERIFY(clickItem("conformerInitialGeometry"));
    QVERIFY(m_geometry->initialGeometry());
    QCOMPARE(m_geometry->selection(),selected);
    QCOMPARE(m_geometry->atoms().first().toMap()["x"],m_controller->conformer()["initial_atoms"].toList().first().toMap()["x"]);
    QVERIFY(findItem("conformerEnergyReadout")->property("text").toString().contains("kcal/mol"));
    QVERIFY(clickItem("conformerInitialGeometry"));
    QVERIFY(!m_geometry->initialGeometry());
    QVERIFY(clickItem("conformerMeasurementTab"));
    // Switching inspector tabs must leave most of the workspace for the molecule.
    QTRY_VERIFY(input->width() > findItem("conformerViewport")->width() * 0.55);
    auto *viewport = findItem("conformerViewport");
    const double automaticDistance = viewport->property("distance").toDouble();
    QVERIFY(QMetaObject::invokeMethod(viewport, "fit"));
    QCOMPARE(automaticDistance, viewport->property("distance").toDouble());
    QVERIFY(findItem("conformerExportSdf"));
    QVERIFY(findItem("conformerExportXyz"));
    QTemporaryDir exports;
    QVERIFY(exports.isValid());
    for (const QString &format : {QString("sdf"),QString("xyz")}) {
        const QUrl url = QUrl::fromLocalFile(exports.filePath("butane."+format));
        QVERIFY(m_geometry->exportFile(url,format));
        QFile saved(url.toLocalFile());
        QVERIFY(saved.open(QIODevice::ReadOnly));
        QCOMPARE(saved.readAll(),m_controller->conformer().value(format).toString().toUtf8());
    }
    const QString capture = qEnvironmentVariable("CHEMLAB_TEST_CAPTURE");
    if (!capture.isEmpty())
        QVERIFY(m_window->grabWindow().save(capture));
    QCOMPARE(m_model->toMolblock(),original);
    QVERIFY(clickItem("closeConformerButton"));
#endif
}

void ChemistryGuiTest::navigate200AtomConformer()
{
#ifndef CHEMLAB_HAS_QUICK3D
    QSKIP("Optional Qt Quick 3D SDK is unavailable.");
#else
    QVERIFY(resetDocument());
    typeIntoField("importSmilesField", QString(66,QLatin1Char('C')));
    QVERIFY(clickItem("importSmilesButton"));
    QTRY_VERIFY_WITH_TIMEOUT(!m_controller->busy(),20000);
    QCOMPARE(m_model->atomCount(),66);
    const QString original = m_model->toMolblock();
    QVERIFY(clickItem("generateConformerButton"));
    QTRY_VERIFY_WITH_TIMEOUT(!m_controller->busy(),20000);
    QVERIFY2(m_geometry->valid(),qPrintable(m_controller->errorText()+m_geometry->errorString()));
    QCOMPARE(m_geometry->atoms().size(),200);
    QSignalSpy geometryChanges(m_geometry,&ConformerModel::geometryChanged);
    auto *viewport = findItem("conformerViewport");
    QVERIFY(viewport);
    QElapsedTimer elapsed;
    elapsed.start();
    for (int angle : {30,60,90}) {
        QVERIFY(viewport->setProperty("yaw",angle));
        QVERIFY(!m_window->grabWindow().isNull());
    }
    qInfo() << "200 atoms, three rendered orientations (ms):" << elapsed.elapsed();
    QCOMPARE(geometryChanges.count(),0);
    QCOMPARE(m_model->toMolblock(),original);
    QVERIFY(clickItem("closeConformerButton"));
#endif
}

void ChemistryGuiTest::staleAndFailedConformersRecover()
{
#ifndef CHEMLAB_HAS_QUICK3D
    QSKIP("Optional Qt Quick 3D SDK is unavailable.");
#else
    QVERIFY(resetDocument());
    const int carbon = m_model->addAtom("C",150,150);
    // Close the preview and edit before the event loop can deliver the reply.
    QVERIFY(QMetaObject::invokeMethod(findItem("generateConformerButton"),"clicked"));
    QVERIFY(m_controller->busy());
    QVERIFY(QMetaObject::invokeMethod(findItem("closeConformerButton"),"clicked"));
    const int oxygen = m_model->addAtom("O",220,150);
    const QString disconnected = m_model->toMolblock();
    QTRY_VERIFY_WITH_TIMEOUT(!m_controller->busy(),20000);
    QVERIFY(!m_controller->conformer().isEmpty());
    QVERIFY(!m_geometry->valid());
    QVERIFY(m_geometry->selection().isEmpty());
    QVERIFY(clickItem("generateConformerButton"));
    QTRY_VERIFY_WITH_TIMEOUT(!m_controller->busy(),20000);
    QVERIFY(!m_controller->errorText().isEmpty());
    QVERIFY(!m_geometry->valid());
    QCOMPARE(m_model->toMolblock(),disconnected);
    QVERIFY(clickItem("closeConformerButton"));
    QVERIFY(m_model->connectAtoms(carbon,oxygen,1) >= 0);
    QVERIFY(clickItem("generateConformerButton"));
    QTRY_VERIFY_WITH_TIMEOUT(m_geometry->valid(),20000);
    QCOMPARE(m_controller->formula(),QString("CH4O"));
    QVERIFY(clickItem("closeConformerButton"));
#endif
}

void ChemistryGuiTest::ensembleBrowserAndExports()
{
#ifndef CHEMLAB_HAS_QUICK3D
    QSKIP("Optional Qt Quick 3D SDK is unavailable.");
#else
    QTest::failOnWarning(QRegularExpression(".*(TypeError|ReferenceError|Binding loop).*"));
    QVERIFY(resetDocument());
    typeIntoField("importSmilesField","CCCC");
    QVERIFY(clickItem("importSmilesButton"));
    QTRY_VERIFY_WITH_TIMEOUT(!m_controller->busy(),20000);
    const auto original=m_model->toMolblock();
    if (!qEnvironmentVariableIsEmpty("CHEMLAB_WORKSPACE_EVIDENCE"))
        configureEditor(false, true);
    QCOMPARE(m_controller->descriptors()["formula"].toMap()["value"].toString(),QString("C4H10"));
    QVERIFY(clickItem("openEnsemble"));
    QCOMPARE(findItem("ensembleCount")->property("value").toInt(),20);
    QCOMPARE(findItem("ensemblePrune")->property("text").toString(),QString("0.35"));
    QVERIFY(clickItem("startEnsemble"));
    QTRY_VERIFY_WITH_TIMEOUT(!m_controller->busy(),65000);
    QVERIFY2(m_controller->errorText().isEmpty(),qPrintable(m_controller->errorText()));
    const int retained=m_ensemble->rows().size();
    QVERIFY2(retained>=3 && retained<20,qPrintable(m_ensemble->errorString()));
    auto *viewport=findItem("conformerViewport");
    QVERIFY(viewport);
    QVERIFY(viewport->setProperty("yaw",34.0));
    // Render the ListView before addressing its virtualized delegates.
    QVERIFY(!m_window->grabWindow().isNull());
    QTRY_VERIFY(findItem("ensembleMember1"));
    QVERIFY(clickItem("ensembleMember1"));
    QCOMPARE(m_ensemble->active(),1);
    QCOMPARE(viewport->property("yaw").toDouble(),34.0);
    QCOMPARE(m_ensemble->reference(),0);
    auto *reference=findItem("ensembleReference");
    QVERIFY(reference && QMetaObject::invokeMethod(reference,"activated",Q_ARG(int,2)));
    QCOMPARE(m_ensemble->reference(),2);
    const auto originalCoordinates=m_geometry->atoms();
    QVERIFY(clickItem("ensembleOverlay"));
    QVERIFY(viewport->property("comparing").toBool());
    QCOMPARE(m_geometry->atoms(),originalCoordinates);
    QVERIFY(!m_ensemble->rmsd().isNull()); QVERIFY(!m_ensemble->difference().isNull());
    captureWorkspaceState("ensemble-comparison");
    const auto capture=qEnvironmentVariable("CHEMLAB_ENSEMBLE_CAPTURE");
    if (!capture.isEmpty()) QVERIFY(m_window->grabWindow().save(capture));
    QTemporaryDir dir;
    for (const QString &format : {QString("csv"), QString("sdf")}) {
        const QUrl url=QUrl::fromLocalFile(dir.filePath("ensemble."+format));
        QVERIFY(m_ensemble->save(url,format)); QVERIFY(!m_ensemble->save(url,format));
        QFile file(url.toLocalFile()); QVERIFY(file.open(QIODevice::ReadOnly));
        const auto bytes=file.readAll();
        if (format=="sdf") QCOMPARE(bytes.count("$$$$"),retained);
        else { QVERIFY(bytes.contains("rmsd_to_reference_angstrom")); QCOMPARE(bytes.count("\r\n"),retained+1); }
    }
    QCOMPARE(m_model->toMolblock(),original);
    QVERIFY(clickItem("closeConformerButton"));
#endif
}

void ChemistryGuiTest::multiSeedSamplingWorkflow()
{
#ifndef CHEMLAB_HAS_QUICK3D
    QSKIP("Optional Qt Quick 3D SDK is unavailable.");
#else
    QTest::failOnWarning(QRegularExpression(".*(TypeError|ReferenceError|Binding loop).*"));
    QVERIFY(resetDocument());
    typeIntoField("importSmilesField","CCCC");
    QVERIFY(clickItem("importSmilesButton"));
    QTRY_VERIFY_WITH_TIMEOUT(!m_controller->busy(),20000);
    const auto original = m_model->toMolblock();
    if (!qEnvironmentVariableIsEmpty("CHEMLAB_WORKSPACE_EVIDENCE"))
        configureEditor(true, true);
    QVERIFY(clickItem("openSampling"));
    auto *seeds = findItem("samplingSeeds");
    auto *candidates = findItem("samplingCandidates");
    auto *start = findItem("startSampling");
    QVERIFY(seeds && candidates && start);
    QCOMPARE(seeds->property("value").toInt(),4);
    QCOMPARE(candidates->property("value").toInt(),5);
    QVERIFY(seeds->setProperty("value",9));
    QVERIFY(!start->isEnabled());
    QVERIFY(seeds->setProperty("value",2));
    QVERIFY(start->isEnabled());
    typeIntoField("samplingPrune","0");
    typeIntoField("samplingClusterThreshold","0");
    QVERIFY(clickItem("samplingWeights"));
    QCOMPARE(findItem("samplingTemperature")->property("text").toString(),QString("298.15"));
    QVERIFY(clickItem("startSampling"));
    QTRY_VERIFY_WITH_TIMEOUT(!m_controller->busy(),65000);
    QVERIFY2(m_controller->errorText().isEmpty(),qPrintable(m_controller->errorText()));
    const auto sampling = m_controller->ensemble().value("sampling").toMap();
    QCOMPARE(sampling.value("history").toList().size(),2);
    const auto clusters = sampling.value("clusters").toList();
    QVERIFY(clusters.size() > 1);
    QTRY_VERIFY(findItem("samplingDiscoveryPlot"));
    QVERIFY(findItem("samplingDiscoveryPlot")->isVisible());
    auto *weight = findItem("samplingWeightMember");
    QVERIFY(weight && weight->property("count").toInt() > 0);
    auto *plot = findItem("samplingDiscoveryPlot");
    QVERIFY(plot->width() > 32 && plot->height() > 32);
    QVERIFY(clickItem("samplingDiscoveryPlot"));
    // The native canvas paints after layout. Verify a cluster-colored pixel
    // inside the actual plot before saving the full-window evidence.
    QVERIFY(findItem("samplingClusterLegend"));
    const auto containsClusterLine = [&]() {
        const auto frame = m_window->grabWindow();
        const qreal scale = qreal(frame.width()) / m_window->width();
        const auto rect = plot->mapRectToScene(plot->boundingRect());
        const QRect pixels(qRound(rect.x()*scale),qRound(rect.y()*scale),
                           qRound(rect.width()*scale),qRound(rect.height()*scale));
        const auto region = frame.copy(pixels.intersected(frame.rect()));
        const QColor line = findItem("samplingClusterLegend")->property("color").value<QColor>();
        for (int y = 0; y < region.height(); ++y)
            for (int x = 0; x < region.width(); ++x)
                if (region.pixelColor(x,y) == line) return true;
        return false;
    };
    QTRY_VERIFY_WITH_TIMEOUT(containsClusterLine(),5000);
    captureWorkspaceState("sampling");
    const auto capture = qEnvironmentVariable("CHEMLAB_SAMPLING_CAPTURE");
    if (!capture.isEmpty()) QVERIFY(m_window->grabWindow().save(capture));
    auto *compare = findItem("samplingCompareRepresentatives");
    QVERIFY(compare && compare->isEnabled());
    QVERIFY(QMetaObject::invokeMethod(compare,"clicked"));
    QCOMPARE(m_ensemble->rows()[m_ensemble->active()].toMap()["id"],clusters[0].toMap()["representative_id"]);
    QCOMPARE(m_ensemble->rows()[m_ensemble->reference()].toMap()["id"],clusters[1].toMap()["representative_id"]);
    QVERIFY(findItem("conformerViewport")->property("comparing").toBool());
    QTemporaryDir dir;
    for (const QString &suffix : {QString("csv"),QString("json")}) {
        const auto url = QUrl::fromLocalFile(dir.filePath("sampling."+suffix));
        QVERIFY(m_controller->saveSampling(url,false));
        QVERIFY(!m_controller->saveSampling(url,false));
        QVERIFY(m_controller->saveSampling(url,true));
        QFile file(url.toLocalFile());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(!file.readAll().isEmpty());
    }
    QCOMPARE(m_model->toMolblock(),original);
    QVERIFY(clickItem("closeConformerButton"));
#endif
}

void ChemistryGuiTest::cancelledEnsembleDoesNotReplaceNewDocument()
{
#ifndef CHEMLAB_HAS_QUICK3D
    QSKIP("Optional Qt Quick 3D SDK is unavailable.");
#else
    QVERIFY(resetDocument());
    int carbon=m_model->addAtom("C",100,100);
    QVERIFY(clickItem("openEnsemble"));
    QVERIFY(QMetaObject::invokeMethod(findItem("startEnsemble"),"clicked"));
    QVERIFY(m_controller->ensembleBusy());
    QVERIFY(QMetaObject::invokeMethod(findItem("cancelEnsemble"),"clicked"));
    QTRY_VERIFY_WITH_TIMEOUT(!m_controller->busy(),10000);
    QVERIFY(m_controller->ensemble().isEmpty()); QVERIFY(m_ensemble->rows().isEmpty());
    QVERIFY(clickItem("closeConformerButton"));
    int oxygen=m_model->addAtom("O",170,100);
    QVERIFY(m_model->connectAtoms(carbon,oxygen,1)>=0);
    QVERIFY(clickItem("generateConformerButton"));
    QTRY_VERIFY_WITH_TIMEOUT(m_geometry->valid(),20000);
    QCOMPARE(m_controller->formula(),QString("CH4O")); QVERIFY(m_ensemble->rows().isEmpty());
    QVERIFY(clickItem("closeConformerButton"));
#endif
}

void ChemistryGuiTest::nativeProjectRestoreAndReplay()
{
#ifndef CHEMLAB_HAS_QUICK3D
    QSKIP("Optional Qt Quick 3D SDK is unavailable.");
#else
    QObject *project = m_window->findChild<QObject *>("projectWorkspace");
    QVERIFY(project);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QUrl ethanolUrl = QUrl::fromLocalFile(dir.filePath(QStringLiteral("에탄올.chemlab")));
    QSignalSpy saves(m_store,&ProjectStore::saved), loads(m_store,&ProjectStore::loaded);
    auto save = [&](const QUrl &url) {
        const int before = saves.count();
        return QMetaObject::invokeMethod(project,"saveTo",Q_ARG(QVariant,QVariant(url)))
            && QTest::qWaitFor([&]{return saves.count() > before || !m_store->errorString().isEmpty();})
            && saves.count() > before;
    };
    typeIntoField("importSmilesField","CCO");
    QVERIFY(clickItem("importSmilesButton"));
    QTRY_COMPARE(m_model->atomCount(),3);
    analyzeAndWait(__FILE__,__LINE__);
    const auto ethanolGraph = m_model->projectGraph();
    QVERIFY2(save(ethanolUrl),qPrintable(m_store->errorString()));
    m_model->addAtom("F",520,350);
    m_store->open(ethanolUrl);
    QTRY_COMPARE(loads.count(),1);
    QCOMPARE(m_model->projectGraph(),ethanolGraph);
    QCOMPARE(m_controller->formula(),QString("C2H6O"));
    QCOMPARE(project->property("dirty").toBool(),false);
    QVERIFY(resetDocument());
    typeIntoField("importSmilesField","CCCC");
    QVERIFY(clickItem("importSmilesButton"));
    QTRY_COMPARE(m_model->atomCount(),4);
    QVERIFY(clickItem("openSampling"));
    QVERIFY(clickItem("startSampling"));
    QTRY_VERIFY_WITH_TIMEOUT(!m_controller->busy() && m_ensemble->rows().size()>1,65000);
    m_ensemble->setActive(1);
    m_ensemble->setReference(0);
    const auto original = m_controller->projectResult();
    const auto coords = m_geometry->atoms();
    const int first = project->property("activeRun").toInt();
    QVERIFY(first >= 0);
    QVERIFY(clickItem("closeConformerButton"));
    const QString capture = qEnvironmentVariable("CHEMLAB_PROJECT_CAPTURE");
    const QUrl url = QUrl::fromLocalFile(capture.isEmpty() ? dir.filePath(QStringLiteral("부탄 실험.chemlab")) : capture);
    QVERIFY2(save(url),qPrintable(m_store->errorString()));
    m_model->newDocument();
    bool workerStarted = false;
    const auto watch = connect(m_controller,&ChemistryController::stateChanged,this,[&]{ workerStarted |= m_controller->busy(); });
    m_store->open(url);
    QTRY_COMPARE(loads.count(),2);
    disconnect(watch);
    QVERIFY(!workerStarted);
    QCOMPARE(m_controller->projectResult(),original);
    QCOMPARE(m_ensemble->active(),1);
    QCOMPARE(m_ensemble->reference(),0);
    QCOMPARE(m_geometry->atoms(),coords);
    QVERIFY(!project->property("dirty").toBool());
    QVERIFY(QMetaObject::invokeMethod(project,"replay",Q_ARG(QVariant,QVariant(first))));
    QTRY_VERIFY_WITH_TIMEOUT(!m_controller->busy() && project->property("activeRun").toInt()==first+1,65000);
    QVERIFY(project->property("dirty").toBool());
    QVERIFY(clickItem("closeConformerButton"));
    QVERIFY2(save(url),qPrintable(m_store->errorString()));
    m_store->open(url);
    QTRY_COMPARE(loads.count(),3);
    const auto runs = loads.last()[0].toMap()["runs"].toList();
    QCOMPARE(runs[first].toMap()["result"].toMap(),original);
    QCOMPARE(runs[first+1].toMap()["replay_of"].toInt(),first);
    const auto previousSettings = original["ensemble"].toMap()["sampling"].toMap()["settings"];
    QCOMPARE(m_controller->ensemble()["sampling"].toMap()["settings"],previousSettings);
#endif
}

void ChemistryGuiTest::reactionWorkspaceRoundTrip()
{
    QObject *project = m_window->findChild<QObject *>("projectWorkspace");
    QVERIFY(project);
    QVERIFY(clickItem("tabReactionButton"));
    QVERIFY(clickItem("reactionExample"));
    QVERIFY(clickItem("reactionSolve"));
    QTRY_COMPARE_WITH_TIMEOUT(m_reaction->reactionResult().value("balanced").toBool(), true, 15000);
    QCOMPARE(m_reaction->reactionResult().value("solution_status").toString(), QString("unique"));
    project->setProperty("pending", "new");
    QVERIFY(QMetaObject::invokeMethod(project, "perform"));

    QVERIFY(clickItem("openPeriodicTable"));
    typeIntoField("elementSearch", "Xe");
    QVERIFY(clickItem("periodicElement_Xe"));
    QVERIFY(clickCanvas(220, 170));
    QTRY_COMPARE(m_model->atomCount(), 1);
    QCOMPARE(m_model->atoms().first().toMap().value("element").toString(), QString("Xe"));
    const QVariantMap graph = m_model->projectGraph();
    QVERIFY(clickItem("tabReactionButton"));
    QVERIFY(clickItem("reactantsAddStructure"));
    typeIntoField("productsFormula", "Xe");
    QVERIFY(clickItem("productsAddFormula"));
    QQuickItem *coefficient = findItem("reactantsCoefficient0");
    QVERIFY(coefficient);
    coefficient->forceActiveFocus();
    QTest::keyClick(m_window, Qt::Key_Up);
    QTRY_COMPARE(findItem("reactantsCoefficient0")->property("value").toInt(), 2);
    QVERIFY(clickItem("reactionSolve"));
    QTRY_VERIFY_WITH_TIMEOUT(!m_reaction->busy() && m_reaction->reactionResult().contains("balanced"), 15000);
    QVERIFY(!m_reaction->reactionResult().value("balanced").toBool());
    QVERIFY(clickItem("reactionApply"));
    QTRY_VERIFY_WITH_TIMEOUT(!m_reaction->busy() && m_reaction->reactionResult().value("balanced").toBool(), 15000);
    QCOMPARE(m_model->projectGraph(), graph);
    QVERIFY(project->property("dirty").toBool());
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString capture = qEnvironmentVariable("CHEMLAB_REACTION_CAPTURE");
    const QUrl url = QUrl::fromLocalFile(capture.isEmpty() ? dir.filePath(QStringLiteral("제논 반응.chemlab")) : capture);
    QSignalSpy saves(m_store, &ProjectStore::saved), loads(m_store, &ProjectStore::loaded);
    QVERIFY(QMetaObject::invokeMethod(project, "saveTo", Q_ARG(QVariant, QVariant(url))));
    QTRY_VERIFY(saves.count() || !m_store->errorString().isEmpty());
    QVERIFY2(saves.count() == 1, qPrintable(m_store->errorString()));
    project->setProperty("pending", "new");
    QVERIFY(QMetaObject::invokeMethod(project, "perform"));
    m_store->open(url);
    QTRY_COMPARE(loads.count(), 1);
    const QVariantMap reaction = loads.first().first().toMap().value("reaction").toMap();
    const auto reactants = reaction.value("reactants").toList();
    const auto products = reaction.value("products").toList();
    QCOMPARE(reactants.size(), 1);
    QCOMPARE(products.size(), 1);
    QCOMPARE(reactants.first().toMap().value("graph").toMap(), graph);
    QCOMPARE(reactants.first().toMap().value("coefficient").toInt(), 1);
    QCOMPARE(products.first().toMap().value("formula").toString(), QString("Xe"));
    QCOMPARE(findItem("workspaceTabs")->property("currentIndex").toInt(), 2);
    QVERIFY(!project->property("dirty").toBool());
    QVERIFY(clickItem("reactionVerify"));
    QTRY_VERIFY_WITH_TIMEOUT(findItem("reactionStatus")->property("text").toString().contains(QStringLiteral("보존됩니다")), 15000);
}

void ChemistryGuiTest::mappedReactionFromSmiles()
{
    QObject *project = m_window->findChild<QObject *>("projectWorkspace");
    QVERIFY(project);
    project->setProperty("pending", "new");
    QVERIFY(QMetaObject::invokeMethod(project, "perform"));
    typeIntoField("importSmilesField", "[13CH3:7][OH:8]");
    QVERIFY(clickItem("importSmilesButton"));
    QTRY_COMPARE_WITH_TIMEOUT(m_model->atomCount(), 2, 15000);
    const auto graph = m_model->projectGraph();
    QCOMPARE(m_model->atoms().first().toMap()["atomMap"].toInt(), 7);
    QCOMPARE(m_model->atoms().first().toMap()["isotope"].toInt(), 13);
    QVERIFY(clickItem("tabReactionButton"));
    QVERIFY(clickItem("reactantsAddStructure"));
    QVERIFY(clickItem("productsAddStructure"));
    QVERIFY(clickItem("reactionVerify"));
    QTRY_COMPARE_WITH_TIMEOUT(m_reaction->reactionResult().value("mapping").toMap()["status"].toString(),
                              QString("valid"), 15000);
    QVERIFY(m_reaction->reactionResult().value("balanced").toBool());
    QTemporaryDir dir;
    const auto url = QUrl::fromLocalFile(dir.filePath("mapped.chemlab"));
    QSignalSpy saves(m_store, &ProjectStore::saved), loads(m_store, &ProjectStore::loaded);
    QVERIFY(QMetaObject::invokeMethod(project, "saveTo", Q_ARG(QVariant, QVariant(url))));
    QTRY_COMPARE(saves.size(), 1);
    m_store->open(url);
    QTRY_COMPARE(loads.size(), 1);
    const auto reaction = loads.first().first().toMap()["reaction"].toMap();
    for (const auto side : {"reactants", "products"})
        QCOMPARE(reaction[side].toList().first().toMap()["graph"].toMap(), graph);
}

void ChemistryGuiTest::educationalRuleWorkflow()
{
    auto *project = m_window->findChild<QObject *>("projectWorkspace");
    auto *page = findItem("reactionWorkspace");
    QVERIFY(project && page);
    typeIntoField("importSmilesField", "CCOC(=O)C");
    QVERIFY(clickItem("importSmilesButton"));
    QTRY_COMPARE_WITH_TIMEOUT(m_model->atomCount(), 6, 15000);
    const auto ester = m_model->projectGraph();
    QVERIFY(clickItem("tabReactionButton"));
    QVERIFY(clickItem("reactantsAddStructure"));
    QVERIFY(clickItem("tabEditorButton"));
    typeIntoField("importSmilesField", "O");
    QVERIFY(clickItem("importSmilesButton"));
    QVERIFY(clickItem("discardUnsavedButton"));
    QTRY_COMPARE_WITH_TIMEOUT(m_model->atomCount(), 1, 15000);
    const auto water = m_model->projectGraph();
    QVERIFY(clickItem("tabReactionButton"));
    QVERIFY(clickItem("reactantsAddStructure"));
    QVERIFY(clickItem("loadReactionRules"));
    QTRY_VERIFY_WITH_TIMEOUT(findItem("reactionRulePicker")->isVisible(), 15000);
    const auto rules = m_reaction->ruleResult().value("rules").toList();
    int esterIndex = -1;
    for (int i = 0; i < rules.size(); ++i) {
        if (rules[i].toMap().value("id") == QStringLiteral("ester-hydrolysis"))
            esterIndex = i;
    }
    QVERIFY(esterIndex >= 0);
    QVERIFY(findItem("reactionRulePicker")->setProperty("currentIndex", esterIndex));
    const int revision = project->property("revision").toInt();
    QVERIFY(clickItem("generateRuleCandidates"));
    QTRY_VERIFY_WITH_TIMEOUT(findItem("acceptRuleCandidate")->isVisible(), 15000);
    const auto productsText = findItem("rulePreviewProducts")->property("text").toString();
    QCOMPARE(productsText.split('\n').size(), 2);
    const auto changesText = findItem("rulePreviewBalance")->property("text").toString();
    QVERIFY(changesText.contains(QStringLiteral("형성")));
    QVERIFY(changesText.contains(QStringLiteral("절단")));
    QCOMPARE(project->property("revision").toInt(), revision);
    QVERIFY(clickItem("dismissRulePreview"));
    QVERIFY(!findItem("acceptRuleCandidate")->isVisible());
    QCOMPARE(project->property("revision").toInt(), revision);
    QCOMPARE(m_model->projectGraph(), water);

    // Edit the equation before the event loop can deliver the worker reply.
    QVERIFY(QMetaObject::invokeMethod(page, "requestRules", Q_ARG(QVariant, QVariant("generate"))));
    QVERIFY(m_reaction->busy());
    const QVariantList oldProducts{QVariantMap{{"formula","C"},{"coefficient",1}}};
    QVERIFY(QMetaObject::invokeMethod(page, "change", Q_ARG(QVariant, QVariant("products")), Q_ARG(QVariant, QVariant(oldProducts))));
    QTRY_VERIFY_WITH_TIMEOUT(!m_reaction->busy(), 15000);
    QVERIFY(!findItem("acceptRuleCandidate")->isVisible());
    QVERIFY(!findItem("ruleProvenance")->isVisible());

    QVERIFY(clickItem("generateRuleCandidates"));
    QTRY_VERIFY_WITH_TIMEOUT(findItem("acceptRuleCandidate")->isVisible(), 15000);
    QVERIFY(clickItem("acceptRuleCandidate"));
    QTRY_VERIFY(findItem("ruleProvenance")->isVisible());
    QCOMPARE(m_model->projectGraph(), water);
    QVERIFY(clickItem("reactionVerify"));
    QTRY_VERIFY_WITH_TIMEOUT(m_reaction->reactionResult().value("balanced").toBool(), 15000);
    const auto mapping = m_reaction->reactionResult().value("mapping").toMap();
    QCOMPARE(mapping.value("status").toString(), QString("valid"));
    QCOMPARE(mapping.value("formed").toList().size(), 1);
    QCOMPARE(mapping.value("broken").toList().size(), 1);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto capture = qEnvironmentVariable("CHEMLAB_RULE_CAPTURE");
    const auto url = QUrl::fromLocalFile(capture.isEmpty() ? dir.filePath(QStringLiteral("규칙 반응.chemlab")) : capture);
    QSignalSpy saves(m_store, &ProjectStore::saved), loads(m_store, &ProjectStore::loaded);
    QVERIFY(QMetaObject::invokeMethod(project, "saveTo", Q_ARG(QVariant, QVariant(url))));
    QTRY_VERIFY(saves.count() || !m_store->errorString().isEmpty());
    QVERIFY2(saves.count() == 1, qPrintable(m_store->errorString()));
    QSignalSpy workerActivity(m_reaction, &ChemistryController::stateChanged);
    project->setProperty("pending", "new");
    QVERIFY(QMetaObject::invokeMethod(project, "perform"));
    m_store->open(url);
    QTRY_COMPARE(loads.count(), 1);
    QCOMPARE(workerActivity.count(), 0);
    QVERIFY(findItem("ruleProvenance")->isVisible());
    QVERIFY(!findItem("acceptRuleCandidate")->isVisible());
    QCOMPARE(m_model->projectGraph(), water);
    const auto reaction = loads.first().first().toMap().value("reaction").toMap();
    const auto provenance = reaction.value("provenance").toMap();
    QCOMPARE(provenance.value("rule_id").toString(), QString("ester-hydrolysis"));
    QCOMPARE(provenance.value("version").toInt(), 1);
    QCOMPARE(provenance.value("name"), rules[esterIndex].toMap().value("name"));
    QCOMPARE(provenance.value("mapping_scope").toString(), QString("partial"));
    const auto reactants = reaction.value("reactants").toList();
    QCOMPARE(reactants.size(), 2);
    const auto mappedAtoms = reactants.first().toMap().value("graph").toMap().value("atoms").toList();
    const auto oldAtoms = ester.value("atoms").toList();
    QCOMPARE(mappedAtoms.size(), oldAtoms.size());
    for (int i = 0; i < mappedAtoms.size(); ++i) {
        auto atom = mappedAtoms[i].toMap();
        QVERIFY(atom.value("atomMap").toInt() > 0);
        atom.remove("atomMap");
        QCOMPARE(atom, oldAtoms[i].toMap());
    }
    const auto products = reaction.value("products").toList();
    QCOMPARE(products.size(), 2);
    QVERIFY(clickItem("simulatorTab"));
    QVERIFY(clickItem("simRunStoich"));
    QTRY_COMPARE_WITH_TIMEOUT(m_simulator->simulationResult().value("operation").toString(), QString("amounts"), 15000);
    const auto candidateProducts = m_simulator->simulationResult()["products"].toList();
    QCOMPARE(candidateProducts.size(), 2);
    for (const auto &product : candidateProducts)
        QCOMPARE(product.toMap()["theoretical_mol"].toDouble(), 1.0);
    QVERIFY(clickItem("equationEditorTab"));
    QVERIFY(clickItem("openRuleProduct0"));
    QVERIFY(clickItem("cancelOpenRuleProduct"));
    QCOMPARE(m_model->projectGraph(), water);
    QVERIFY(clickItem("openRuleProduct0"));
    QVERIFY(clickItem("confirmOpenRuleProduct"));
    QCOMPARE(findItem("workspaceTabs")->property("currentIndex").toInt(), 0);
    QCOMPARE(m_model->atomCount(), products[0].toMap().value("graph").toMap().value("atoms").toList().size());
    QVERIFY(m_model->undo());
    QCOMPARE(m_model->projectGraph(), water);
    QVERIFY(clickItem("tabReactionButton"));
    typeIntoField("productsFormula", "C");
    QVERIFY(clickItem("productsAddFormula"));
    QVERIFY(!findItem("ruleProvenance")->isVisible());
}

void ChemistryGuiTest::simulatorWorkflow()
{
    auto *project = m_window->findChild<QObject *>("projectWorkspace");
    QVERIFY(project);
    QVERIFY(clickItem("tabReactionButton"));
    QVERIFY(clickItem("simulatorTab"));
    QVERIFY(clickItem("simLoadPresets"));
    QTRY_VERIFY_WITH_TIMEOUT(findItem("simPresetPicker") && findItem("simPresetPicker")->property("count").toInt() >= 5, 15000);
    QVERIFY(clickItem("simUsePreset"));
    QVERIFY(clickItem("simRunStoich"));
    QTRY_COMPARE_WITH_TIMEOUT(m_simulator->simulationResult().value("operation").toString(), QString("amounts"), 15000);
    const auto amounts = m_simulator->simulationResult();
    QCOMPARE(amounts["limiting_indices"].toList(), QVariantList{1});
    QCOMPARE(amounts["reactants"].toList().first().toMap()["remaining_mol"].toDouble(), 1.0);
    QCOMPARE(amounts["products"].toList().first().toMap()["theoretical_mol"].toDouble(), 2.0);
    QVERIFY(clickItem("simKineticsTab"));
    QVERIFY(clickItem("simRunKinetics"));
    QTRY_COMPARE_WITH_TIMEOUT(m_simulator->simulationResult().value("operation").toString(), QString("kinetics"), 15000);
    const auto first = m_simulator->simulationResult();
    QVERIFY(clickItem("simRunComparison"));
    auto *rate = findItem("simForwardRate");
    QVERIFY(rate);
    rate->forceActiveFocus();
    QTest::keyClick(m_window, Qt::Key_A, Qt::ControlModifier);
    for (auto key : {Qt::Key_0, Qt::Key_Period, Qt::Key_2, Qt::Key_7})
        QTest::keyClick(m_window, key);
    QTest::keyClick(m_window, Qt::Key_Tab);
    QVERIFY(clickItem("simRunKinetics"));
    QTRY_VERIFY_WITH_TIMEOUT(!m_simulator->busy() && !m_simulator->simulationResult().isEmpty()
                             && first != m_simulator->simulationResult(), 15000);
    const auto second = m_simulator->simulationResult();
    QCOMPARE(second["inputs"].toMap()["kf_s"].toDouble(), 0.27);
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const auto capture = qEnvironmentVariable("CHEMLAB_SIM_CAPTURE");
    const auto url = QUrl::fromLocalFile(capture.isEmpty() ? temp.filePath(QStringLiteral("비교.chemlab")) : capture);
    QSignalSpy saves(m_store, &ProjectStore::saved), loads(m_store, &ProjectStore::loaded);
    QVERIFY(QMetaObject::invokeMethod(project, "saveTo", Q_ARG(QVariant, QVariant(url))));
    QTRY_VERIFY(saves.count() || !m_store->errorString().isEmpty());
    QVERIFY2(saves.count() == 1, qPrintable(m_store->errorString()));
    project->setProperty("pending", "new");
    QVERIFY(QMetaObject::invokeMethod(project, "perform"));
    QSignalSpy worker(m_simulator, &ChemistryController::stateChanged);
    m_store->open(url);
    QTRY_COMPARE(loads.size(), 1);
    const auto session = loads.first().first().toMap();
    const auto state = session["reaction"].toMap()["simulation"].toMap();
    QCOMPARE(state["stoich_result"].toMap(), amounts);
    QCOMPARE(state["comparison"].toMap(), first);
    QCOMPARE(state["kinetic_result"].toMap(), second);
    auto *panel = findItem("simulatorPanel");
    QVERIFY(panel);
    QVariant csv;
    QVERIFY(QMetaObject::invokeMethod(panel, "csvText", Q_RETURN_ARG(QVariant, csv),
                                      Q_ARG(QVariant, QVariant("amounts"))));
    QCOMPARE(csv.toString().trimmed(), amounts.value("csv").toString().trimmed());
    QVERIFY(QMetaObject::invokeMethod(panel, "csvText", Q_RETURN_ARG(QVariant, csv),
                                      Q_ARG(QVariant, QVariant("kinetics"))));
    const auto header = first.value("csv").toString().section('\n', 0, 0).trimmed();
    QCOMPARE(csv.toString().count(header), 1);
    for (const auto &report : {first, second})
        QVERIFY(csv.toString().contains(report.value("run_label").toString()));
    QCOMPARE(worker.count(), 0);
    QVERIFY(clickItem("simAmountsTab"));
    QVERIFY(clickItem("simAmount0"));
    QTest::keyClick(m_window, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClick(m_window, Qt::Key_2);
    QTest::keyClick(m_window, Qt::Key_Tab);
    QTRY_VERIFY(!findItem("simResultSummary")->isVisible());
    QVERIFY(clickItem("simRunStoich"));
    QTRY_VERIFY_WITH_TIMEOUT(!m_simulator->busy() && m_simulator->simulationResult()["limiting_indices"].toList().size() == 2, 15000);
}

void ChemistryGuiTest::closingDirtyDocumentRequiresChoice()
{
    QVERIFY(resetDocument());
    m_model->addAtom("C", 180, 180);
    QVERIFY(m_model->dirty());
    QVERIFY(clickItem("tabSmilesButton"));
    m_window->close();
    QVERIFY(m_window->isVisible());
    QCOMPARE(findItem("workspaceTabs")->property("currentIndex").toInt(), 0);
    QVERIFY(findItem("discardProjectChanges"));
    QVERIFY(clickItem("cancelProjectChanges"));
    QVERIFY(m_window->isVisible());
    m_window->close();
    QVERIFY(m_window->isVisible());
    QVERIFY(clickItem("discardProjectChanges"));
    QTRY_VERIFY(!m_window->isVisible());
}

void ChemistryGuiTest::cleanupWorkflow()
{
    auto *project = findItem("projectWorkspace");
    auto *canvas = findItem("moleculeCanvas");
    QVERIFY(project && canvas);
    typeIntoField("importSmilesField", "CCO");
    QVERIFY(clickItem("importSmilesButton"));
    QTRY_COMPARE_WITH_TIMEOUT(m_model->atomCount(), 3, 20000);
    const auto rows = m_model->atoms();
    const int a = rows[0].toMap()["id"].toInt(), b = rows[1].toMap()["id"].toInt(), c = rows[2].toMap()["id"].toInt();
    m_model->moveAtom(a, 130, 180); m_model->moveAtom(b, 159, 181); m_model->moveAtom(c, 324, 194);
    const auto untidy = m_model->projectGraph();
    analyzeAndWait(__FILE__, __LINE__);
    QCOMPARE(m_controller->formula(), QString("C2H6O"));
    const auto history = project->property("runs").toList();
    const auto capture = qEnvironmentVariable("CHEMLAB_CHEMISTRY_CAPTURE");
    auto screenshot = [&](const QString &name) {
        QTest::qWait(120);
        const auto image = m_window->grabWindow();
        return !image.isNull() && (capture.isEmpty() || image.save(QDir(capture).filePath(name + ".png")));
    };
    QVERIFY(screenshot("cleanup-before"));
    QSignalSpy science(m_controller, &ChemistryController::stateChanged);
    QVERIFY(clickItem("cleanupStructureButton"));
    QTRY_VERIFY_WITH_TIMEOUT(!m_depiction->busy(), 20000);
    QVERIFY2(m_depiction->errorText().isEmpty(), qPrintable(m_depiction->errorText()));
    const auto clean = m_model->projectGraph();
    QVERIFY2(clean != untidy, qPrintable(m_model->errorString()));
    auto point = [&](int id) {
        const auto atom = m_model->atomById(id).toMap();
        return QPointF(atom["x"].toDouble(), atom["y"].toDouble());
    };
    QVERIFY(std::abs(QLineF(point(a), point(b)).length() - 70.0) < 0.01);
    QVERIFY(std::abs(QLineF(point(b), point(c)).length() - 70.0) < 0.01);
    QVERIFY(screenshot("cleanup-after"));
    QVERIFY(m_model->undo()); QCOMPARE(m_model->projectGraph(), untidy);
    QVERIFY(m_model->redo()); QCOMPARE(m_model->projectGraph(), clean);
    QCOMPARE(science.count(), 0);
    QCOMPARE(project->property("runs").toList(), history);
    QVERIFY(project->property("activeRun").toInt() >= 0);
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const auto file = QUrl::fromLocalFile(tmp.filePath(QStringLiteral("도면 정렬.chemlab")));
    QSignalSpy saved(m_store, &ProjectStore::saved), loaded(m_store, &ProjectStore::loaded);
    QVERIFY(QMetaObject::invokeMethod(project, "saveTo", Q_ARG(QVariant, QVariant(file))));
    QTRY_VERIFY(saved.count() || !m_store->errorString().isEmpty());
    QVERIFY2(saved.count(), qPrintable(m_store->errorString()));
    m_store->open(file); QTRY_COMPARE(loaded.count(), 1);
    QCOMPARE(m_model->projectGraph(), clean);
    QCOMPARE(m_controller->formula(), QString("C2H6O"));
    QCOMPARE(project->property("runs").toList(), history);

    const auto fixed = point(a);
    m_model->moveAtom(c, point(c).x()+33, point(c).y()-12);
    QVERIFY(canvas->setProperty("selectedIds", QVariantList{b,c}));
    QVERIFY(clickItem("cleanupSelectionButton"));
    QTRY_VERIFY_WITH_TIMEOUT(!m_depiction->busy(), 20000);
    QVERIFY2(m_model->errorString().isEmpty(), qPrintable(m_model->errorString()));
    QCOMPARE(point(a), fixed);
    const auto selection = canvas->property("selectedIds");
    QCOMPARE(selection.canConvert<QJSValue>() ? selection.value<QJSValue>().toVariant().toList() : selection.toList(),
             (QVariantList{b,c}));
    QVERIFY(std::abs(QLineF(point(b), point(c)).length()-70.0) < 0.01);
#ifdef CHEMLAB_HAS_QUICK3D
    QVERIFY(clickItem("generateConformerButton"));
    QTRY_VERIFY_WITH_TIMEOUT(m_geometry->valid(), 20000);
    const auto xyz = m_geometry->atoms();
    QVERIFY(clickItem("closeConformerButton"));
    QVERIFY(m_model->undo());
    QCOMPARE(m_geometry->atoms(), xyz);
#endif
    QVERIFY(QMetaObject::invokeMethod(canvas, "resetView"));
}

void ChemistryGuiTest::cancelledCleanupPreservesNewEdits()
{
    const int a = m_model->addAtom("C", 140, 90), b = m_model->addAtom("O", 175, 96);
    m_model->connectAtoms(a,b,1);
    auto snapshot = m_model->projectGraph();
    auto *cleanup = findItem("cleanupStructureButton");
    QVERIFY(cleanup && cleanup->isEnabled());
    // Handle cancellation before the event loop can deliver a fast worker reply.
    QVERIFY(QMetaObject::invokeMethod(cleanup, "clicked", Qt::DirectConnection));
    QVERIFY(m_depiction->busy());
    m_depiction->cancel();
    QTRY_VERIFY_WITH_TIMEOUT(!m_depiction->busy(), 20000);
    QCOMPARE(m_model->projectGraph(), snapshot);
    QVERIFY(QMetaObject::invokeMethod(cleanup, "clicked", Qt::DirectConnection));
    QVERIFY(m_depiction->busy());
    m_model->moveAtom(a, 350, 210);
    snapshot = m_model->projectGraph();
    QTRY_VERIFY_WITH_TIMEOUT(!m_depiction->busy(), 20000);
    QCOMPARE(m_model->projectGraph(), snapshot);
}

void ChemistryGuiTest::chemistryExplorationAndMechanismWorkflow()
{
    auto *project = findItem("projectWorkspace");
    QVERIFY(project);
    const auto capture = qEnvironmentVariable("CHEMLAB_CHEMISTRY_CAPTURE");
    auto captureWindow = [&](const QString &name) {
        QTest::qWait(100);
        const auto image = m_window->grabWindow();
        return !image.isNull() && (capture.isEmpty() || image.save(QDir(capture).filePath(name + ".png")));
    };
    QVERIFY(clickItem("tabExplorationButton"));
    auto *query = findItem("exploreQuery");
    QVERIFY(query);
    query->forceActiveFocus();
    QTest::keyClick(m_window, Qt::Key_A, Qt::ControlModifier);
    for (auto key : {Qt::Key_E,Qt::Key_T,Qt::Key_H,Qt::Key_A,Qt::Key_N,Qt::Key_O,Qt::Key_L})
        QTest::keyClick(m_window, key);
    QVERIFY(clickItem("exploreSearch"));
    QTRY_COMPARE_WITH_TIMEOUT(m_exploration->workspaceResult()["inputs"].toMap()["query"].toString(),QString("ethanol"),20000);
    const QStringList sources = {"online","cached","offline_fallback"};
    const auto named = m_exploration->workspaceResult();
    QCOMPARE(named["operation"].toString(),QString("pubchem"));
    QVERIFY2(sources.contains(named["status"].toString()),qPrintable(named["status"].toString()+" "+named["note"].toString()));
    QVERIFY(!named["rows"].toList().isEmpty());
    QCOMPARE(named["rows"].toList().first().toMap()["cid"].toInt(),702);
    QVERIFY(clickItem("exploreRow0"));
    QVERIFY(captureWindow("compound-library"));
    QVERIFY(clickItem("exploreImport"));
    QTRY_COMPARE_WITH_TIMEOUT(m_model->atomCount(), 3, 20000);
    const auto drawn = m_model->toMolblock();
    QVERIFY(clickItem("findEditorCompoundButton"));
    QTRY_COMPARE_WITH_TIMEOUT(m_exploration->workspaceResult()["inputs"].toMap()["molblock"].toString(),drawn,20000);
    const auto structural = m_exploration->workspaceResult();
    QCOMPARE(structural["operation"].toString(),QString("pubchem"));
    QVERIFY2(sources.contains(structural["status"].toString()),qPrintable(structural["status"].toString()+" "+structural["note"].toString()));
    QVERIFY(!structural["rows"].toList().isEmpty());
    QCOMPARE(structural["rows"].toList().first().toMap()["cid"].toInt(),702);
    qInfo() << "Ethanol CID 702 lookup sources, name and editor" << named["status"] << structural["status"];
    QCOMPARE(query->property("text").toString(), QString());
    QCOMPARE(m_model->toMolblock(), drawn);
    QVERIFY(clickItem("exploreMode1"));
    QVERIFY(clickItem("exploreIsomers"));
    QTRY_COMPARE_WITH_TIMEOUT(m_exploration->workspaceResult()["rows"].toList().size(), 2, 20000);
    QVERIFY(clickItem("exploreMode2"));
    QVERIFY(clickItem("exploreAssessEditor"));
    QTRY_COMPARE_WITH_TIMEOUT(m_exploration->workspaceResult()["operation"].toString(), QString("assess"), 20000);

    QVERIFY(clickItem("tabMechanismButton"));
    QVERIFY(clickItem("mechanismRun"));
    QTRY_COMPARE_WITH_TIMEOUT(m_mechanism->workspaceResult()["points"].toList().size(), 101, 20000);
    const auto first = m_mechanism->workspaceResult();
    QVERIFY(clickItem("mechanismPin"));
    auto *field = findItem("mechanismK1");
    field->forceActiveFocus();
    QTest::keyClick(m_window, Qt::Key_A, Qt::ControlModifier);
    for (auto key : {Qt::Key_0,Qt::Key_Period,Qt::Key_2}) QTest::keyClick(m_window, key);
    QTest::keyClick(m_window, Qt::Key_Tab);
    QVERIFY(clickItem("mechanismRun"));
    QTRY_COMPARE_WITH_TIMEOUT(m_mechanism->workspaceResult()["inputs"].toMap()["k1_s"].toDouble(), 0.2, 20000);
    const auto second = m_mechanism->workspaceResult();
    QVERIFY(captureWindow("mechanism-comparison"));
    QVERIFY(clickItem("mechanismEquilibriumRun"));
    QTRY_COMPARE_WITH_TIMEOUT(m_mechanism->workspaceResult()["operation"].toString(), QString("equilibrium"), 20000);
    QTemporaryDir tmp;
    const auto path = (capture.isEmpty() ? QDir(tmp.path()) : QDir(capture)).filePath(QStringLiteral("물질과 반응 단계.chemlab"));
    const auto url = QUrl::fromLocalFile(path);
    QSignalSpy saved(m_store, &ProjectStore::saved), loaded(m_store, &ProjectStore::loaded);
    QVERIFY(QMetaObject::invokeMethod(project, "saveTo", Q_ARG(QVariant, QVariant(url))));
    QTRY_VERIFY(saved.count() || !m_store->errorString().isEmpty());
    QVERIFY2(saved.count(), qPrintable(m_store->errorString()));
    project->setProperty("pending","new");
    QVERIFY(QMetaObject::invokeMethod(project,"perform"));
    QSignalSpy me(m_mechanism,&ChemistryController::stateChanged), ex(m_exploration,&ChemistryController::stateChanged);
    m_store->open(url);
    QTRY_COMPARE(loaded.size(), 1);
    const auto restored = loaded.first().first().toMap();
    const auto state = restored["mechanism"].toMap();
    QCOMPARE(state["current"].toMap(),second);
    QCOMPARE(state["reference"].toMap(),first);
    QCOMPARE(findItem("workspaceTabs")->property("currentIndex").toInt(), 4);
    QCOMPARE(me.count(),0); QCOMPARE(ex.count(),0);
    QVERIFY(clickItem("tabExplorationButton"));
    QVERIFY(findItem("exploreEvidence")->isVisible());
    QVERIFY(clickItem("tabReactionButton"));
    QVERIFY(clickItem("simulatorTab"));
    QVERIFY(captureWindow("reaction-workspace"));
}

void ChemistryGuiTest::nuclearPhysicsWorkflow()
{
    auto *project = findItem("projectWorkspace");
    QVERIFY(clickItem("openPeriodicTable"));
    QVERIFY(clickItem("periodicElement_C"));
    QVERIFY(clickCanvas(220,170));
    const auto graph = m_model->projectGraph();
    QVERIFY(clickItem("editorIsotopesButton"));
    auto *page = findItem("nuclidesPage");
    QVERIFY(page);
    QTRY_VERIFY_WITH_TIMEOUT(page->property("snapshot").toMap()["ids"].toStringList().contains("C-14"),15000);
    typeIntoField("nuclideQuery","C-14");
    QVERIFY(clickItem("nuclideSearch"));
    QTRY_COMPARE(page->property("nucleus").toMap()["n"].toInt(),8);
    QCOMPARE(page->property("nucleus").toMap()["z"].toInt(),6);
    const auto capture = qEnvironmentVariable("CHEMLAB_CHEMISTRY_CAPTURE");
    auto frame = [&](const QString &name) {
        QTest::qWait(100);
        auto img = m_window->grabWindow();
        return !img.isNull() && (capture.isEmpty() || img.save(QDir(capture).filePath(name+".png")));
    };
#ifdef CHEMLAB_HAS_QUICK3D
    QVERIFY(clickItem("nucleus3d"));
    QTRY_VERIFY(findItem("nucleusViewport"));
    auto *view = findItem("nucleusViewport");
    const auto pos = view->mapToScene(QPointF(view->width()/2,view->height()/2)).toPoint();
    QTest::mousePress(m_window,Qt::LeftButton,{},pos);
    QTest::mouseMove(m_window,pos+QPoint(45,8),40);
    QTest::mouseRelease(m_window,Qt::LeftButton,{},pos+QPoint(45,8));
    QTRY_VERIFY(qAbs(view->property("yaw").toDouble())>10);
    QVERIFY(frame("nucleus-carbon14"));
    QVERIFY(clickItem("nucleus3d"));
#endif
    QVERIFY(clickItem("physicsPro"));
    QVERIFY(clickItem("nuclideChartLoad"));
    QTRY_VERIFY_WITH_TIMEOUT(page->property("cells").value<QJSValue>().property("length").toInt()>3000
        || page->property("cells").toList().size()>3000,15000);
    if (!capture.isEmpty()) {
        auto *chart = findItem("nuclideChart");
        QVERIFY(chart && chart->isVisible());
        captureWorkspace("nuclide-chart");
    }
    auto *choice=findItem("nuclearReactionChoice");
    QVERIFY(choice);
    choice->setProperty("currentIndex",5);
    QVERIFY(clickItem("nuclearReactionRun"));
    QTRY_VERIFY(page->property("reaction").toMap()["conserved"].toBool());
    QVERIFY(clickItem("nuclideDecay"));
    auto *decay=findItem("decayPage");
    QVERIFY(clickItem("decayRun"));
    QTRY_COMPARE(decay->property("current").toMap()["operation"].toString(),QString("decaySingle"));
    QVERIFY(clickItem("storeDecay"));
    auto *kind=findItem("decayMode");
    kind->setProperty("currentIndex",1);
    QVERIFY(clickItem("decayRun"));
    QTRY_COMPARE(decay->property("current").toMap()["operation"].toString(),QString("decayStochastic"));
    QVERIFY(frame("decay-runs"));
    kind->setProperty("currentIndex",2);
    QVERIFY(clickItem("decayRun"));
    QTRY_COMPARE(decay->property("current").toMap()["operation"].toString(),QString("decayChain"));
    QVERIFY(clickItem("physicsSection2"));
    QTRY_VERIFY_WITH_TIMEOUT(findItem("atlas_p"),15000);
    captureWorkspace("atlas");
    QVERIFY(clickItem("atlas_p")); QVERIFY(clickItem("atlas_n"));
    QVERIFY(clickItem("particleBetaDiagram"));
    QVERIFY(clickItem("particleDiagramCanvas"));
    QCOMPARE(findItem("particlesPage")->property("selected").toString(),QString("w-"));
    QVERIFY(frame("beta-diagram"));
    QTemporaryDir tmp;
    const QUrl url=QUrl::fromLocalFile(QDir(capture.isEmpty()?tmp.path():capture).filePath(QStringLiteral("핵과 입자.chemlab")));
    QSignalSpy saved(m_store,&ProjectStore::saved),loaded(m_store,&ProjectStore::loaded);
    QVERIFY(QMetaObject::invokeMethod(project,"saveTo",Q_ARG(QVariant,QVariant(url))));
    QTRY_VERIFY(saved.count() || !m_store->errorString().isEmpty());
    QVERIFY2(saved.count(),qPrintable(m_store->errorString()));
    project->setProperty("pending","new");
    QVERIFY(QMetaObject::invokeMethod(project,"perform"));
    const auto ctx=m_engine->rootContext();
    QSignalSpy nuclearRequests(ctx->contextProperty("nuclidePhysics").value<QObject *>(),SIGNAL(stateChanged()));
    QSignalSpy decayRequests(ctx->contextProperty("decayPhysics").value<QObject *>(),SIGNAL(stateChanged()));
    QSignalSpy particleRequests(ctx->contextProperty("particlePhysics").value<QObject *>(),SIGNAL(stateChanged()));
    m_store->open(url);
    QTRY_COMPARE(loaded.count(),1);
    QCOMPARE(nuclearRequests.count()+decayRequests.count()+particleRequests.count(),0);
    QCOMPARE(page->property("nucleus").toMap()["id"].toString(),QString("C-14"));
    QCOMPARE(decay->property("current").toMap()["operation"].toString(),QString("decayChain"));
    QVERIFY(clickItem("physicsReturn"));
    QCOMPARE(m_model->projectGraph(),graph);
}

QTEST_MAIN(ChemistryGuiTest)
void ChemistryGuiTest::guidedLearningWorkflow()
{
    QTest::failOnWarning(QRegularExpression(".*(TypeError|ReferenceError|Binding loop).*"));
    auto *hub = findItem("learningHub");
    QVERIFY(hub);
    QVERIFY(QMetaObject::invokeMethod(m_window, "setPro", Q_ARG(QVariant, QVariant(false))));
    if (!qEnvironmentVariableIsEmpty("CHEMLAB_WORKSPACE_EVIDENCE"))
        configureEditor(false, false);
    QVERIFY(QMetaObject::invokeMethod(hub, "startTour"));
    captureWorkspace("tour");
    captureWorkspaceState("welcome-tour");
    auto advance = [&]() {
        const int previous = hub->property("tourStep").toInt();
        QTRY_VERIFY_WITH_TIMEOUT(hub->property("observed").toBool(), 20000);
        QVERIFY(clickItem("nextTourStep"));
        QTRY_COMPARE(hub->property("tourStep").toInt(), previous + 1);
    };
    for (int step=0; step<=3; ++step) {
        QCOMPARE(hub->property("tourStep").toInt(), step);
        QVERIFY(clickItem("tourAction"));
        advance();
    }
    QCOMPARE(m_controller->formula(), QStringLiteral("C2H6O"));
    QCOMPARE(m_model->atoms().size(), 3);
#ifdef CHEMLAB_HAS_QUICK3D
    QVERIFY(clickItem("tourAction"));
    advance();
    auto *viewport = findItem("conformerMouseArea");
    QVERIFY(viewport && viewport->isVisible());
    const QPoint start = viewport->mapToScene(viewport->boundingRect().center()).toPoint();
    QTest::mousePress(m_window, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(m_window, start+QPoint(45,22), 20);
    QTest::mouseRelease(m_window, Qt::LeftButton, Qt::NoModifier, start+QPoint(45,22));
    advance();
    auto *atom = findItem("conformerAtomChooser");
    QVERIFY(atom);
    for (int i=0; i<2; ++i) {
        QVERIFY(atom->setProperty("currentIndex", i));
        QVERIFY(clickItem("conformerSelectAtomButton"));
    }
    advance();
    QCOMPARE(m_geometry->measurement().value("unit").toString(), QStringLiteral("\u00c5"));
    QVERIFY(clickItem("tourAction"));
    advance();
    QVERIFY(clickItem("tourFinish"));
    QCOMPARE(hub->property("tourStep").toInt(), -1);
    QVERIFY(QSettings().value("Interface/tourCompleted").toBool());
#else
    QVERIFY(QMetaObject::invokeMethod(hub, "endTour", Q_ARG(QVariant, QVariant(false))));
#endif
    // In production this entry point is invoked in the fresh --lesson window.
    // A Pro lesson must request a mode switch even when launched by its ID.
    QVERIFY(QMetaObject::invokeMethod(hub, "startLesson", Q_ARG(QVariant, QVariant("leptons"))));
    QVERIFY(!m_window->property("proMode").toBool());
    QVERIFY(clickItem("learningConfirmPro"));
    QTRY_VERIFY(m_window->property("proMode").toBool());
    QTRY_COMPARE(m_window->property("tourIndex").toInt(), 5);
    QTRY_VERIFY(findItem("learningCoach")->isVisible());
    QVERIFY(hub->setProperty("activeLesson", QVariant()));
}

void ChemistryGuiTest::smilesPreviewIsolation()
{
#ifdef CHEMLAB_HAS_QUICK3D
    configureEditor(false, true);
    importEditorFixture("CCCC", 4);
    QVERIFY(clickItem("generateConformerButton"));
    QTRY_VERIFY_WITH_TIMEOUT(m_geometry->valid(), 20000);
#endif
    const auto original = m_model->projectGraph();
    QVERIFY(clickItem("tabSmilesButton"));
    typeIntoField("smilesInputField", "CCO");
    auto *field = findItem("smilesInputField");
    QVERIFY(field);
    field->forceActiveFocus();
    QTest::keyClick(m_window, Qt::Key_Return);
    QVERIFY(clickItem("tabEditorButton"));
    QVERIFY(findItem("moleculeCanvas")->isVisible());
    QVERIFY(clickItem("tabSmilesButton"));
    QTRY_COMPARE_WITH_TIMEOUT(m_controller->formula(), QString("C2H6O"), 20000);
    auto *image = findItem("smilesPreview");
    QVERIFY(image);
    QTRY_VERIFY_WITH_TIMEOUT(image->isVisible(), 20000);
    typeIntoField("smilesInputField", "C(");
    QVERIFY(!image->isVisible());
    field->forceActiveFocus();
    QTest::keyClick(m_window, Qt::Key_Return);
    typeIntoField("smilesInputField", "CCO");
    QTRY_VERIFY_WITH_TIMEOUT(!m_controller->errorText().isEmpty(), 20000);
    auto *feedback = findItem("smilesFeedback");
    QVERIFY(feedback && feedback->property("text").toString() != m_controller->errorText());
    typeIntoField("smilesInputField", "C(");
    QCOMPARE(feedback->property("text").toString(), m_controller->errorText());
    m_controller->analyzeMolblock(QString());
    QVERIFY(!m_controller->errorText().isEmpty());
    QVERIFY(feedback->property("text").toString() != m_controller->errorText());
    typeIntoField("smilesInputField", "[H]O[H]");
    QVERIFY(clickItem("smilesAnalyzeButton"));
    QTRY_COMPARE_WITH_TIMEOUT(m_controller->formula(), QString("H2O"), 20000);
    QCOMPARE(m_model->projectGraph(), original);
    QTRY_VERIFY_WITH_TIMEOUT(image->isVisible(), 20000);
}

void ChemistryGuiTest::workspaceFixtures_data()
{
    QTest::addColumn<QString>("group");
    QTest::addColumn<bool>("light");
    QTest::addColumn<bool>("pro");
    for (const auto &group : {"shell", "molecule", "reaction", "physics"}) {
        for (bool light : {false,true}) {
            for (bool pro : {false,true}) {
                const auto name = QByteArray(group) + (light ? "-light" : "-dark") + (pro ? "-pro" : "-basic");
                QTest::newRow(name.constData()) << QString(group) << light << pro;
            }
        }
    }
}

void ChemistryGuiTest::workspaceFixtures()
{
    QFETCH(QString, group);
    QFETCH(bool, light);
    QFETCH(bool, pro);
    configureEditor(light, pro);
    const QString variant = QString(light ? "-light" : "-dark") + (pro ? "-pro" : "-basic");
    auto *theme = m_window->property("theme").value<QObject *>();
    const auto record = [&](const QString &name) {
        QCOMPARE(theme->property("light").toBool(), light);
        QCOMPARE(m_window->property("proMode").toBool(), pro);
        captureWorkspaceState(name);
    };
    if (group == "shell") {
        QVERIFY(clickItem("navHome"));
        record("home-gallery" + variant);
        QVERIFY(clickItem("shellSettings"));
        record("settings-help-tour" + variant);
        if (light && pro) {
            auto *scale = findItem("textScale");
            QVERIFY(scale && scale->setProperty("value",140));
            QVERIFY(QMetaObject::invokeMethod(scale,"valueModified"));
            record("settings-font");
            QVERIFY(scale->setProperty("value",100));
            QVERIFY(QMetaObject::invokeMethod(scale,"valueModified"));
        }
        QTest::keyClick(m_window,Qt::Key_Escape);
        if (light != pro) {
            QVERIFY(clickItem("navGallery"));
            typeIntoField("learningQuery",pro ? QStringLiteral("전자와 뮤온") : QStringLiteral("물의 굽은 구조"));
            QTRY_COMPARE(findItem("learningResults")->property("count").toInt(),1);
            findItem("learningQuery")->forceActiveFocus();
            QTest::keyClick(m_window,Qt::Key_Return);
            auto *hub = findItem("learningHub");
            QVERIFY(hub);
            QTRY_COMPARE(m_engine->toScriptValue(hub->property("shownLesson")).property("id").toString(),
                         pro ? QString("leptons") : QString("water"));
            record(pro ? "gallery-pro" : "gallery-basic");
            QTest::keyClick(m_window,Qt::Key_Escape);
        }
        if (light && !pro) {
            QVERIFY(QMetaObject::invokeMethod(findItem("learningHub"),"openHelp",Q_ARG(QVariant,QVariant(""))));
            record("help-replay");
            QTest::keyClick(m_window,Qt::Key_Escape);
            QVERIFY(clickItem("shellSearch"));
            typeIntoField("learningQuery", "ethanol");
            QTRY_VERIFY(findItem("learningResults")->property("count").toInt() > 0);
            record("help-search");
            QTest::keyClick(m_window,Qt::Key_Escape);
        }
        if (!light && pro) {
            QTemporaryDir dir;
            const auto url = QUrl::fromLocalFile(dir.filePath(QStringLiteral("부탄 구조.chemlab")));
            QVERIFY(clickItem("tabEditorButton"));
            importEditorFixture("CCCC",4);
            auto *project = findItem("projectWorkspace");
            QSignalSpy saved(m_store,&ProjectStore::saved), loaded(m_store,&ProjectStore::loaded);
            QVERIFY(QMetaObject::invokeMethod(project,"saveTo",Q_ARG(QVariant,QVariant(url))));
            QTRY_COMPARE(saved.size(),1);
            m_store->open(url);
            QTRY_COMPARE(loaded.size(),1);
            QCOMPARE(m_model->atomCount(),4);
            QVERIFY(clickItem("navProjects"));
            record("project-reopen");
        }
        return;
    }
    if (group == "molecule") {
        QVERIFY(clickItem("tabSmilesButton"));
        typeIntoField("smilesInputField","C(");
        QVERIFY(clickItem("smilesAnalyzeButton"));
        QTRY_VERIFY_WITH_TIMEOUT(!m_controller->errorText().isEmpty(),20000);
        if (light && !pro) record("smiles-invalid");
        typeIntoField("smilesInputField","CCO");
        QVERIFY(clickItem("smilesAnalyzeButton"));
        QTRY_COMPARE_WITH_TIMEOUT(m_controller->formula(),QString("C2H6O"),20000);
        QTRY_VERIFY_WITH_TIMEOUT(findItem("smilesPreview") && findItem("smilesPreview")->isVisible(),20000);
        record("smiles" + variant);
        QVERIFY(clickItem("tabExplorationButton"));
        auto *explore = findItem("explorationPage");
        QVERIFY(explore && explore->setProperty("query","xyzzy"));
        QVERIFY(clickItem("exploreLocal"));
        QTRY_COMPARE_WITH_TIMEOUT(m_exploration->workspaceResult()["inputs"].toMap()["query"].toString(),QString("xyzzy"),20000);
        QVERIFY(m_exploration->workspaceResult()["rows"].toList().isEmpty());
        if (light && !pro) record("compound-error");
        QVERIFY(explore->setProperty("query",QStringLiteral("에틸알코올")));
        QVERIFY(clickItem("exploreLocal"));
        QTRY_VERIFY_WITH_TIMEOUT(!m_exploration->workspaceResult()["rows"].toList().isEmpty(),20000);
        QCOMPARE(m_exploration->workspaceResult()["rows"].toList().first().toMap()["cid"].toInt(),702);
        QVERIFY(clickItem("exploreRow0"));
        record("compound-search" + variant);
        QVERIFY(explore->setProperty("query","ethanol"));
        QVERIFY(clickItem("exploreSearch"));
        QTRY_COMPARE_WITH_TIMEOUT(m_exploration->workspaceResult()["operation"].toString(),QString("pubchem"),25000);
        const auto result=m_exploration->workspaceResult();
        qInfo() << "PubChem ethanol" << result["status"];
        QVERIFY(!result["rows"].toList().isEmpty());
        QCOMPARE(result["rows"].toList().first().toMap()["cid"].toInt(),702);
        QVERIFY(clickItem("exploreRow0"));
        if (!light && !pro) record("compound-pubchem");
#ifdef CHEMLAB_HAS_QUICK3D
        QVERIFY(clickItem("tabEditorButton"));
        importEditorFixture("CCCC",4);
        const auto graph = m_model->projectGraph();
        QVERIFY(clickItem("generateConformerButton"));
        QTRY_VERIFY_WITH_TIMEOUT(m_geometry->valid(),20000);
        QVERIFY(clickItem("conformerFitButton"));
        auto *view = findItem("conformerMouseArea");
        QVERIFY(view);
        QTRY_VERIFY(view->width() > m_window->width() * 0.55);
        const auto start = view->mapToScene(view->boundingRect().center()).toPoint();
        QTest::mousePress(m_window,Qt::LeftButton,{},start);
        QTest::mouseMove(m_window,start+QPoint(60,24),50);
        QTest::mouseRelease(m_window,Qt::LeftButton,{},start+QPoint(60,24));
        QTRY_VERIFY(qAbs(findItem("conformerViewport")->property("yaw").toDouble()) > 0);
        auto *mode = findItem("conformerMeasurementMode");
        QVERIFY(mode && mode->setProperty("currentIndex", 1));
        m_geometry->clearSelection();
        for (int i : {0,1}) {
            QVERIFY(findItem("conformerAtomChooser")->setProperty("currentIndex",i));
            QVERIFY(clickItem("conformerSelectAtomButton"));
        }
        QCOMPARE(m_geometry->measurement()["unit"].toString(),QStringLiteral("Å"));
        record("molecule-3d" + variant);
        QVERIFY(clickItem("closeConformerButton"));
        QCOMPARE(graph,m_model->projectGraph());
#endif
        return;
    }
    if (group == "reaction") {
        QVERIFY(clickItem("tabReactionButton"));
        QVERIFY(clickItem("reactionExample"));
        QVERIFY(clickItem("reactionSolve"));
        QTRY_VERIFY_WITH_TIMEOUT(m_reaction->reactionResult()["balanced"].toBool(),15000);
        record("reaction" + variant);
        auto *coefficient=findItem("reactantsCoefficient0");
        QVERIFY(coefficient);
        coefficient->forceActiveFocus();
        QTest::keyClick(m_window,Qt::Key_Up);
        QVERIFY(clickItem("reactionVerify"));
        QTRY_VERIFY_WITH_TIMEOUT(!m_reaction->busy() && m_reaction->reactionResult().contains("balanced"),15000);
        QVERIFY(!m_reaction->reactionResult()["balanced"].toBool());
        if (light && !pro) record("reaction-invalid");
        // Changing a coefficient replaces its row delegate.
        coefficient = findItem("reactantsCoefficient0");
        QVERIFY(coefficient);
        QCOMPARE(coefficient->property("value").toInt(),2);
        coefficient->forceActiveFocus();
        QTest::keyClick(m_window,Qt::Key_Down);
        QTRY_COMPARE(findItem("reactantsCoefficient0")->property("value").toInt(),1);
        QVERIFY(clickItem("reactionVerify"));
        QTRY_VERIFY_WITH_TIMEOUT(m_reaction->reactionResult()["balanced"].toBool(),15000);
        QVERIFY(clickItem("simulatorTab"));
        QVERIFY(clickItem("simAmountsTab"));
        auto *load = findItem("simLoadPresets");
        QVERIFY(load);
        if (load->isVisible())
            QVERIFY(clickItem("simLoadPresets"));
        auto *picker = findItem("simPresetPicker");
        QVERIFY(picker);
        QTRY_VERIFY_WITH_TIMEOUT(picker->property("count").toInt() >= 5, 15000);
        QVERIFY(picker->setProperty("currentIndex", 0));
        QVERIFY(clickItem("simUsePreset"));
        QVERIFY(clickItem("simRunStoich"));
        QTRY_COMPARE_WITH_TIMEOUT(m_simulator->simulationResult()["operation"].toString(),QString("amounts"),15000);
        QCOMPARE(m_simulator->simulationResult()["limiting_indices"].toList(),QVariantList{1});
        if (!light && !pro) record("reaction-stoichiometry");
        QVERIFY(clickItem("simKineticsTab"));
        QVERIFY(clickItem("simRunKinetics"));
        QTRY_COMPARE_WITH_TIMEOUT(m_simulator->simulationResult()["operation"].toString(),QString("kinetics"),15000);
        QVERIFY(clickItem("simRunComparison"));
        typeIntoField("simForwardRate","0.27");
        QVERIFY(QMetaObject::invokeMethod(findItem("simForwardRate"),"textEdited"));
        QVERIFY(clickItem("simRunKinetics"));
        QTRY_COMPARE_WITH_TIMEOUT(m_simulator->simulationResult()["inputs"].toMap()["kf_s"].toDouble(),0.27,15000);
        record("kinetics-mechanism" + variant);
        if (pro && !light) {
            QVERIFY(clickItem("tabMechanismButton"));
            QVERIFY(clickItem("mechanismRun"));
            QTRY_COMPARE_WITH_TIMEOUT(m_mechanism->workspaceResult()["points"].toList().size(),101,20000);
            QVERIFY(clickItem("mechanismPin"));
            typeIntoField("mechanismK1","0.040000001");
            QVERIFY(clickItem("mechanismRun"));
            QTRY_COMPARE_WITH_TIMEOUT(m_mechanism->workspaceResult()["inputs"].toMap()["k1_s"].toDouble(),0.040000001,20000);
            record("mechanism-comparison");
        }
        return;
    }
    QVERIFY(clickItem("tabPhysicsButton"));
    auto *page=findItem("nuclidesPage");
    QVERIFY(page);
    typeIntoField("nuclideQuery","C-14");
    QVERIFY(clickItem("nuclideSearch"));
    QTRY_COMPARE_WITH_TIMEOUT(page->property("nucleus").toMap()["n"].toInt(),8,20000);
#ifdef CHEMLAB_HAS_QUICK3D
    QVERIFY(clickItem("nucleus3d"));
    QTRY_VERIFY(findItem("nucleusViewport") && findItem("nucleusViewport")->isVisible());
    QVERIFY(clickItem("nucleusFit"));
#endif
    record("nucleus-decay" + variant);
    {
        QVERIFY(clickItem("nuclideChartLoad"));
        QTRY_VERIFY_WITH_TIMEOUT(findItem("nuclideChart")->isVisible(),20000);
        record("nuclide-chart" + variant);
        QVERIFY(clickItem("nuclideChartLoad"));
        if (light && pro) {
            typeIntoField("nuclideQuery","Tc-99m");
            QVERIFY(clickItem("nuclideSearch"));
            QTRY_VERIFY_WITH_TIMEOUT(page->property("nucleus").toMap()["id"].toString().startsWith("Tc-99m"),15000);
            record("nuclide-isomer");
            typeIntoField("nuclideQuery","C-14");
            QVERIFY(clickItem("nuclideSearch"));
            QTRY_COMPARE(page->property("nucleus").toMap()["id"].toString(),QString("C-14"));
            QVERIFY(clickItem("nuclearReactionRun"));
            QTRY_VERIFY(page->property("reaction").toMap()["conserved"].toBool());
            record("nuclear-reaction-binding");
        }
    }
    QVERIFY(clickItem("nuclideDecay"));
    auto *decay=findItem("decayPage");
    QVERIFY(clickItem("decayRun"));
    QTRY_COMPARE(decay->property("current").toMap()["operation"].toString(),QString("decaySingle"));
    if (!pro && !light) record("decay-curve");
    if (!pro) return;
    auto *kind = findItem("decayMode");
    QVERIFY(kind && kind->setProperty("currentIndex",2));
    QVERIFY(QMetaObject::invokeMethod(kind, "activated", Q_ARG(int, 2)));
    auto *example = findItem("decayExample");
    QVERIFY(example && example->setProperty("currentIndex",1));
    QVERIFY(QMetaObject::invokeMethod(example, "activated", Q_ARG(int, 1)));
    QVERIFY(clickItem("decayRun"));
    QTRY_COMPARE(decay->property("current").toMap()["operation"].toString(),QString("decayChain"));
    const auto chain = decay->property("current").toMap();
    QVERIFY(!chain["points"].toList().isEmpty());
    QCOMPARE(chain["nodes"].toList().size(),3);
    QCOMPARE(chain["points"].toList().last().toMap()["time_s"].toDouble(),50.0);
    QCOMPARE(chain["nodes"].toList().first().toMap()["branches"].toList().size(),2);
    QVERIFY(clickItem("decaySeries1"));
    QTRY_COMPARE(decay->property("selectedNode").toInt(),1);
    if (!light) record("decay-chain");
    QVERIFY(clickItem("physicsSection2"));
    QTRY_VERIFY_WITH_TIMEOUT(findItem("atlas_p"),15000);
    QVERIFY(clickItem("atlas_p"));
    if (light) {
        QVERIFY(clickItem("quarkViewToggle"));
        record("particle-composite");
        QVERIFY(clickItem("quarkViewToggle"));
    }
    QVERIFY(clickItem("atlas_n"));
    if (light) {
        QVERIFY(clickItem("quarkViewToggle"));
        record("neutron-composite");
        QVERIFY(clickItem("quarkViewToggle"));
    }
    QVERIFY(clickItem("atlas_gamma"));
    QVERIFY(clickItem("atlas_nue"));
    record("neutrino" + variant);
    QVERIFY(clickItem("atlas_w+"));
    if (light) record("positive-w");
    QVERIFY(clickItem("atlas_w-"));
    record("particle-atlas" + variant);
    QVERIFY(clickItem("particleBetaDiagram"));
    QVERIFY(clickItem("particleDiagramCanvas"));
    QCOMPARE(findItem("particlesPage")->property("selected").toString(),QString("w-"));
    record("feynman" + variant);
    if (light) {
        auto *section=findItem("particleSection");
        QVERIFY(section && section->setProperty("currentIndex",3));
        QVERIFY(QMetaObject::invokeMethod(section,"activated",Q_ARG(int,3)));
        auto *outgoing = findItem("vertexOutgoing2");
        QVERIFY(outgoing);
        const auto particles=findItem("particlesPage")->property("particles").toList();
        int photon = -1;
        for (int i = 0; i < particles.size(); ++i) {
            if (particles[i].toMap()["id"].toString() == "gamma") photon = i;
        }
        QVERIFY(photon >= 0);
        QVERIFY(outgoing->setProperty("currentIndex",photon));
        QVERIFY(QMetaObject::invokeMethod(outgoing,"activated",Q_ARG(int,photon)));
        QVERIFY(clickItem("vertexCheck"));
        QTRY_VERIFY(findItem("particlesPage")->property("custom").toMap()["supported"].toBool());
        record("feynman-editor");
    }
}
#include "tst_chemistrygui.moc"
