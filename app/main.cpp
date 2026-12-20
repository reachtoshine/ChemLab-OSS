#include <QGuiApplication>
#include <QIcon>
#include "LearningLauncher.h"
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QFileInfo>
#include <QTimer>
#include "ProjectStore.h"
#include "WindowUpdates.h"

#include "ChemistryController.h"
#include "MoleculeEditorModel.h"
#include "ConformerModel.h"
#include "EnsembleModel.h"

int main(int argc, char *argv[])
{
    configureWindowUpdates();
    QGuiApplication application(argc, argv);
    application.setOrganizationName("ChemLab");
    application.setApplicationName("ChemLab");
    application.setApplicationVersion(QStringLiteral(CHEMLAB_RELEASE_VERSION));
    application.setWindowIcon(QIcon(QStringLiteral(":/qt/qml/ChemLab/ui/ChemLabMark.svg")));
    LearningLauncher learningLauncher;
    ProjectStore projectStore;
    ChemistryController nuclidePhysics;
    ChemistryController decayPhysics;
    ChemistryController particlePhysics;
    ChemistryController explorationChemistry;
    ChemistryController previewChemistry;
    ChemistryController mechanismChemistry;
    ChemistryController depictionChemistry;
    ChemistryController reactionChemistry;
    ChemistryController simulatorChemistry;
    ChemistryController chemistry;
    MoleculeEditorModel moleculeModel;
    ConformerModel geometryModel;
    EnsembleModel ensembleModel(&geometryModel);
    // Release QML bindings before their C++ context objects are destroyed.
    QQmlApplicationEngine engine;
#ifdef CHEMLAB_HAS_QUICK3D
    engine.rootContext()->setContextProperty("hasQuick3D", true);
#else
    engine.rootContext()->setContextProperty("hasQuick3D", false);
#endif
    engine.rootContext()->setContextProperty("nuclidePhysics", &nuclidePhysics);
    engine.rootContext()->setContextProperty("decayPhysics", &decayPhysics);
    engine.rootContext()->setContextProperty("particlePhysics", &particlePhysics);
    engine.rootContext()->setContextProperty("explorationChemistry", &explorationChemistry);
    engine.rootContext()->setContextProperty("previewChemistry", &previewChemistry);
    engine.rootContext()->setContextProperty("mechanismChemistry", &mechanismChemistry);
    engine.rootContext()->setContextProperty("depictionChemistry", &depictionChemistry);
    engine.rootContext()->setContextProperty("learningLauncher", &learningLauncher);
    engine.rootContext()->setContextProperty("projectStore", &projectStore);
    engine.rootContext()->setContextProperty("simulatorChemistry", &simulatorChemistry);
    engine.rootContext()->setContextProperty("reactionChemistry", &reactionChemistry);
    engine.rootContext()->setContextProperty("chemistry", &chemistry);
    engine.rootContext()->setContextProperty("moleculeModel", &moleculeModel);
    engine.rootContext()->setContextProperty("geometryModel", &geometryModel);
    engine.rootContext()->setContextProperty("ensembleModel", &ensembleModel);

#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    engine.loadFromModule("ChemLab", "Main");
#else
    // Qt 6.4 has no loadFromModule(); RESOURCE_PREFIX in CMake registers
    // this module at the same standard path used by Qt 6.5+.
    engine.load(QUrl("qrc:/qt/qml/ChemLab/ui/Main.qml"));
#endif
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }

    const auto args = application.arguments();
    if (args.size() == 2 && args.at(1).endsWith(".chemlab", Qt::CaseInsensitive)) {
        const auto url = QUrl::fromLocalFile(QFileInfo(args.at(1)).absoluteFilePath());
        QTimer::singleShot(0, &projectStore, [&projectStore, url] { projectStore.open(url); });
    }
    return application.exec();
}
