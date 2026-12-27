cmake_minimum_required(VERSION 3.24)

project(Kadron VERSION 0.9.5 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickControls2 Multimedia Network Concurrent ShaderTools)
qt_standard_project_setup(REQUIRES 6.8)

# The C++ core as a QML module, Kadron.Backend: the app and both test suites
# link it, and its types tell qmllint and the QML compiler what `Core` holds.
qt_add_library(kadron_backend STATIC)
qt_add_qml_module(kadron_backend
    URI Kadron.Backend
    VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/Kadron/Backend
    SOURCES
        src/EditorProject.cpp
        src/EditorProject.h
        src/ExportController.cpp
        src/ExportController.h
        src/TextOverlay.cpp
        src/TextOverlay.h
        src/ThumbnailStrip.cpp
        src/ThumbnailStrip.h
        src/MediaTools.h
        src/ToolsClient.cpp
        src/ToolsClient.h
        src/LocalMediaTools.cpp
        src/LocalMediaTools.h
        src/LocalDownload.cpp
        src/LocalDownload.h
        src/LocalPdfTools.cpp
        src/LocalPdfTools.h
        src/LocalQr.cpp
        src/LocalQr.h
        src/LocalImageTools.cpp
        src/LocalImageTools.h
        src/WindowChrome.cpp
        src/WindowChrome.h
        src/ShellIntegration.cpp
        src/ShellIntegration.h
        src/SingleInstance.cpp
        src/SingleInstance.h
        src/AppUpdater.cpp
        src/AppUpdater.h
        src/TrayIcon.cpp
        src/TrayIcon.h
        src/TaskbarProgress.cpp
        src/TaskbarProgress.h
        src/RemoteJobsClient.cpp
        src/RemoteJobsClient.h
        src/AppCore.cpp
        src/AppCore.h
        src/Startup.cpp
        src/Startup.h
)
target_include_directories(kadron_backend PUBLIC src)
target_link_libraries(kadron_backend PUBLIC
    Qt6::Quick
    Qt6::Multimedia
    Qt6::Network
    Qt6::Concurrent
)
if(WIN32)
    target_link_libraries(kadron_backend PUBLIC dwmapi d3d11 advapi32 shell32 ole32 uuid)
    # Startup.cpp fills Qt's font database itself, which takes Qt's private
    # headers; without them it leaves the job to Qt.
    if(Qt6Gui_VERSION VERSION_GREATER_EQUAL 6.10)
        find_package(Qt6 QUIET OPTIONAL_COMPONENTS GuiPrivate)
    endif()
    # A trial compile, as the headers can be missing or change with Qt.
    if(TARGET Qt6::GuiPrivate)
        set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
        try_compile(KADRON_OWN_FONTS SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/Startup.cpp
            COMPILE_DEFINITIONS -DKADRON_QT_PRIVATE_FONTS
            LINK_LIBRARIES Qt6::Quick Qt6::Concurrent Qt6::GuiPrivate
            CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON
        )
        unset(CMAKE_TRY_COMPILE_TARGET_TYPE)
    endif()
    if(KADRON_OWN_FONTS)
        message(STATUS "Startup fonts: only the ones Kadron uses (Qt private headers found)")
        target_link_libraries(kadron_backend PRIVATE Qt6::GuiPrivate dwrite)
        target_compile_definitions(kadron_backend PRIVATE KADRON_QT_PRIVATE_FONTS)
    else()
        message(STATUS "Startup fonts: all installed ones, loaded by Qt (no usable Qt private headers)")
    endif()
endif()

qt_add_executable(kadron
    src/main.cpp
)

qt_add_resources(kadron "kadron_assets" PREFIX "/" FILES assets/kadron-mark.png)
if(WIN32)
    target_sources(kadron PRIVATE assets/kadron.rc)
endif()
target_compile_definitions(kadron PRIVATE
    KADRON_VERSION="${PROJECT_VERSION}"
    KADRON_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    KADRON_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    KADRON_VERSION_PATCH=${PROJECT_VERSION_PATCH})

set_source_files_properties(qml/Theme.qml qml/Prefs.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

# QML lives in a static module so the UI tests load exactly what the app ships.
qt_add_library(kadron_ui STATIC)
qt_add_qml_module(kadron_ui
    URI Kadron
    VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/Kadron
    DEPENDENCIES Kadron.Backend
    QML_FILES
        qml/Main.qml
        qml/EditorButton.qml
        qml/DragOutFile.qml
        qml/CopyButton.qml
        qml/ResultEntrance.qml
        qml/Collapsible.qml
        qml/SoftBounds.qml
        qml/RememberedOptions.qml
        qml/EditorField.qml
        qml/Timeline.qml
        qml/ClipInspector.qml
        qml/ExportSheet.qml
        qml/PublishPanel.qml
        qml/Sidebar.qml
        qml/TimelinePanel.qml
        qml/PreviewPane.qml
        qml/PreviewVideo.qml
        qml/EditorPlayer.qml
        qml/EditorPlayerMedia.qml
        qml/LazyPart.qml
        qml/LazyDialog.qml
        qml/ToolsWorkspace.qml
        qml/DownloadPanel.qml
        qml/AudioPanel.qml
        qml/CompressPanel.qml
        qml/GifPanel.qml
        qml/PdfPanel.qml
        qml/QrPanel.qml
        qml/ShareWorkspace.qml
        qml/ToolCombo.qml
        qml/ToolCheck.qml
        qml/BrandMark.qml
        qml/ToolIcon.qml
        qml/NavItem.qml
        qml/StudioProgress.qml
        qml/Theme.qml
        qml/SnapSpring.qml
        qml/SmoothSpring.qml
        qml/SegmentedControl.qml
        qml/RevealAnimation.qml
        qml/StudioDialog.qml
        qml/DropZone.qml
        qml/ToolEmptyState.qml
        qml/RangeStrip.qml
        qml/SkeletonBlock.qml
        qml/UpdateCard.qml
        qml/Prefs.qml
        qml/VolumeControl.qml
        qml/SettingsDialog.qml
        qml/CommandPalette.qml
        qml/FileBoard.qml
        qml/Fireworks.qml
        qml/PagePicker.qml
        qml/Intro.qml
        qml/Tutorial.qml
        qml/TextOverlayLayer.qml
        qml/TextStyleEditor.qml
        qml/ImagesWorkspace.qml
        qml/ReframeWorkspace.qml
        qml/RegionFrame.qml
        qml/CropOverlay.qml
        qml/ToolSlider.qml
        qml/CheckerBoard.qml
)
target_link_libraries(kadron_ui PRIVATE kadron_backend Qt6::Quick Qt6::QuickControls2 Qt6::Multimedia)
qt_add_shaders(kadron_ui "kadron_shaders"
    PREFIX "/"
    FILES shaders/intro.frag
)

target_link_libraries(kadron PRIVATE
    kadron_uiplugin
    kadron_backendplugin
    kadron_backend
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Multimedia
    Qt6::Network
    Qt6::Concurrent
)

set_target_properties(kadron PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE TRUE
)

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
        qt_add_executable(kadron_core_tests tests/core_tests.cpp)
    target_link_libraries(kadron_core_tests PRIVATE kadron_backend Qt6::Test)
    add_test(NAME core COMMAND kadron_core_tests)

    qt_add_executable(kadron_ui_tests tests/ui_tests.cpp)
    target_link_libraries(kadron_ui_tests PRIVATE kadron_uiplugin kadron_backendplugin kadron_backend Qt6::Test)
    target_compile_definitions(kadron_ui_tests PRIVATE KADRON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME ui COMMAND kadron_ui_tests)
endif()
