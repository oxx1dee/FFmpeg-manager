cmake_minimum_required(VERSION 3.21)

project(FFmpegManager VERSION 0.3.1 LANGUAGES CXX)

if(WIN32)
    enable_language(RC)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Network Widgets Test)

add_library(ffmpeg_core STATIC
    src/core/TimeUtils.h
    src/core/TimeUtils.cpp
    src/core/OutputNaming.h
    src/core/OutputNaming.cpp
    src/core/ProgressParser.h
    src/core/ProgressParser.cpp
    src/core/FfmpegLocator.h
    src/core/FfmpegLocator.cpp
    src/core/MediaProbe.h
    src/core/MediaProbe.cpp
    src/core/Operation.h
    src/core/Operation.cpp
    src/core/OperationInternals.h
    src/core/OperationCatalog.cpp
    src/core/OperationBuilders.cpp
    src/core/JobPlanner.h
    src/core/JobPlanner.cpp
    src/core/JobRunner.h
    src/core/JobRunner.cpp
    src/core/AppSettings.h
    src/core/AppSettings.cpp
    src/platform/ShellIntegration.h
    src/platform/ShellIntegration.cpp
    src/platform/WindowsShellIntegration.cpp
)
target_include_directories(ffmpeg_core PUBLIC src)
target_link_libraries(ffmpeg_core PUBLIC Qt6::Core Qt6::Network)

add_library(ffmpeg_ui STATIC
    src/ui/Theme.h
    src/ui/Theme.cpp
    resources/resources.qrc
    src/ui/ActionForm.h
    src/ui/ActionForm.cpp
    src/ui/CropEditor.h
    src/ui/CropEditor.cpp
    src/ui/ProgressPanel.h
    src/ui/ProgressPanel.cpp
    src/ui/SettingsDialog.h
    src/ui/SettingsDialog.cpp
    src/ui/MainWindow.h
    src/ui/MainWindow.cpp
)
target_link_libraries(ffmpeg_ui PUBLIC ffmpeg_core Qt6::Widgets)

add_library(ffmpeg_app STATIC
    src/app/SingleInstance.h
    src/app/SingleInstance.cpp
    src/app/AppController.h
    src/app/AppController.cpp
)
target_link_libraries(ffmpeg_app PUBLIC ffmpeg_ui)

set(FFMPEG_MANAGER_SOURCES
    src/main.cpp
    packaging/app.rc.in
)
if(WIN32)
    file(TO_CMAKE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/logo/logo.ico" APP_ICON_PATH)
    configure_file(packaging/app.rc.in "${CMAKE_CURRENT_BINARY_DIR}/app.rc" @ONLY)
    list(APPEND FFMPEG_MANAGER_SOURCES "${CMAKE_CURRENT_BINARY_DIR}/app.rc")
endif()
add_executable(ffmpeg-manager WIN32
    ${FFMPEG_MANAGER_SOURCES}
)
target_link_libraries(ffmpeg-manager PRIVATE ffmpeg_app)

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
