cmake_minimum_required(VERSION 3.21)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/CHEMLAB_VERSION.txt" CHEMLAB_RELEASE_VERSION LIMIT_COUNT 1)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/CHEMLAB_VERSION.txt")
if(NOT CHEMLAB_RELEASE_VERSION MATCHES "^([0-9]+\\.[0-9]+\\.[0-9]+)(-rc\\.[0-9]+)?$")
    message(FATAL_ERROR "Invalid ChemLab release version: ${CHEMLAB_RELEASE_VERSION}")
endif()
project(ChemLab VERSION ${CMAKE_MATCH_1} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTORCC ON)

# Qt 6.4 supports URL-based loading. Qt 6.5+ uses loadFromModule.
find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 Test)
qt_standard_project_setup(REQUIRES 6.4)
find_package(Qt6 6.4 QUIET COMPONENTS Quick3D)
enable_testing()

add_library(ChemLabCore STATIC
    app/ChemistryController.cpp app/ChemistryController.h
    app/MoleculeEditorModel.cpp app/MoleculeEditorModel.h
    app/ProjectStore.cpp app/ProjectStore.h
    app/ConformerModel.cpp app/ConformerModel.h
    app/EnsembleModel.cpp app/EnsembleModel.h
    app/GeometryMeasurements.cpp app/GeometryMeasurements.h
)
target_include_directories(ChemLabCore PUBLIC app)
target_compile_definitions(ChemLabCore PUBLIC CHEMLAB_RELEASE_VERSION="${CHEMLAB_RELEASE_VERSION}")
target_link_libraries(ChemLabCore PUBLIC Qt6::Core)

file(GLOB_RECURSE physics_files CONFIGURE_DEPENDS RELATIVE "${CMAKE_SOURCE_DIR}"
    engines/nuclear/*.py engines/nuclear/*.txt engines/nuclear/*.json engines/particles/*.py)
foreach(path IN LISTS physics_files)
    configure_file("${path}" "${CMAKE_BINARY_DIR}/${path}" COPYONLY)
endforeach()
foreach(module IN ITEMS worker depiction ensemble_analysis exploration exploration_data
        mechanisms reaction reaction_rules sampling_analysis simulator)
    configure_file("engines/chemistry/${module}.py" "${CMAKE_BINARY_DIR}/engines/chemistry/${module}.py" COPYONLY)
endforeach()

set(CHEMLAB_QML_FILES
    ui/Main.qml
    ui/ChemTheme.qml
    ui/HomePage.qml
    ui/ShellNavItem.qml
    ui/LearningHub.qml
    ui/LearningIndex.mjs
    ui/LearningCatalog.mjs
    ui/ExplorationPage.qml
    ui/MechanismPage.qml
    ui/PhysicsWorkspace.qml
    ui/PhysicsWorkbench.qml
    ui/StudioField.qml
    ui/PhysicsClient.qml
    ui/NuclidesPage.qml
    ui/NuclideChart.qml
    ui/DecayPage.qml
    ui/ParticlesPage.qml
    ui/ParticleDiagram.qml
    ui/ProjectWorkspace.qml
    ui/ReactionWorkspace.qml
    ui/SimulatorPanel.qml
    ui/ConcentrationPlot.qml
    ui/SmilesInputPage.qml
    ui/StudioAction.qml
    ui/StudioPalette.mjs
    ui/EditorTools.mjs
    ui/EditorPage.qml
    ui/ToolRailButton.qml
    ui/EditorAction.qml
    ui/LabIcons.mjs
    ui/MoleculeCanvas.qml
    ui/WorkspaceTab.qml
    ui/WorkbenchButton.qml
    ui/CopyResultLabel.qml
    ui/AnalysisResultPanel.qml
)

qt_add_executable(ChemLab app/main.cpp)
if(WIN32)
    target_sources(ChemLab PRIVATE app/chemlab.rc)
endif()

qt_add_executable(ChemistryGuiTests tests/tst_chemistrygui.cpp)
target_link_libraries(ChemistryGuiTests PRIVATE Qt6::Test)

foreach(target ChemLab ChemistryGuiTests)
    target_sources(${target} PRIVATE app/controls-style.qrc app/LearningLauncher.h)
    target_link_libraries(${target} PRIVATE ChemLabCore Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2)
    qt_add_qml_module(${target}
        URI ChemLab
        VERSION 1.0
        RESOURCE_PREFIX /qt/qml
        OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/${target}QmlModule"
        QML_FILES ${CHEMLAB_QML_FILES}
        RESOURCES ui/ChemLabMark.svg
    )
    if(TARGET Qt6::Quick3D)
        target_link_libraries(${target} PRIVATE Qt6::Quick3D)
        target_compile_definitions(${target} PRIVATE CHEMLAB_HAS_QUICK3D)
        qt_add_resources(${target} "conformer_view" PREFIX "/qt/qml/ChemLab"
            FILES ui/NucleusView.qml ui/ConformerView.qml ui/EnsembleBrowser.qml)
    endif()
endforeach()

qt_add_executable(GeometryMeasurementsTests tests/tst_geometrymeasurements.cpp)
qt_add_executable(ConformerModelTests tests/tst_conformermodel.cpp)
qt_add_executable(ChemLabControllerTests tests/tst_chemistrycontroller.cpp)
qt_add_executable(MoleculeEditorModelTests tests/tst_moleculeeditormodel.cpp)
qt_add_executable(ProjectStoreTests tests/tst_projectstore.cpp)
foreach(target GeometryMeasurementsTests ConformerModelTests ChemLabControllerTests
        MoleculeEditorModelTests ProjectStoreTests)
    target_link_libraries(${target} PRIVATE ChemLabCore Qt6::Test)
endforeach()

add_test(NAME GeometryMeasurementsTests COMMAND GeometryMeasurementsTests)
add_test(NAME ConformerModelTests COMMAND ConformerModelTests)
add_test(NAME ChemistryControllerTests COMMAND ChemLabControllerTests)
add_test(NAME MoleculeEditorModelTests COMMAND MoleculeEditorModelTests)
add_test(NAME ProjectStoreTests COMMAND ProjectStoreTests)
add_test(NAME ChemistryGuiTests COMMAND ChemistryGuiTests)
set_tests_properties(ChemistryControllerTests MoleculeEditorModelTests
    PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

# GUI tests use the real worker. The optional QML path supports minimized Qt installs.
find_program(CHEMLAB_TEST_PYTHON NAMES python3 python)
set(CHEMLAB_EXTRA_QML_IMPORT_PATH "" CACHE PATH "Optional extra QML import path for GUI tests")
set(CHEMLAB_GUI_TEST_ENV "CHEMLAB_WORKER=${CMAKE_SOURCE_DIR}/engines/chemistry/worker.py")
if(NOT TARGET Qt6::Quick3D)
    string(APPEND CHEMLAB_GUI_TEST_ENV ";QT_QPA_PLATFORM=offscreen")
elseif(WIN32)
    # Quick 3D picking requires a graphics-backed Qt platform.
    string(APPEND CHEMLAB_GUI_TEST_ENV ";QT_QPA_PLATFORM=windows")
endif()
if(CHEMLAB_TEST_PYTHON)
    string(APPEND CHEMLAB_GUI_TEST_ENV ";CHEMLAB_PYTHON=${CHEMLAB_TEST_PYTHON}")
endif()
if(CHEMLAB_EXTRA_QML_IMPORT_PATH)
    string(APPEND CHEMLAB_GUI_TEST_ENV ";QML2_IMPORT_PATH=${CHEMLAB_EXTRA_QML_IMPORT_PATH}")
endif()
set_tests_properties(ChemistryGuiTests PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    ENVIRONMENT "${CHEMLAB_GUI_TEST_ENV}")
