cmake_minimum_required(VERSION 3.21)

project(kode-cmake VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 6.12 REQUIRED COMPONENTS Core Qml Quick Test)
qt_standard_project_setup(REQUIRES 6.12)

# Kode's SDK: KodeSdk_DIR its release's lib/cmake/KodeSdk (tools/fetch-sdk.sh),
# or a Kode build's sdk/.
find_package(KodeSdk 1.10 REQUIRED)

# What the tests reach without Kode.
add_library(cmake_core STATIC src/BuildOutput.h src/BuildOutput.cpp src/Presets.h src/Presets.cpp src/CodeModel.h src/CodeModel.cpp src/Cache.h src/Cache.cpp src/Commands.h src/Commands.cpp src/Running.h src/Running.cpp src/Terminal.h src/Terminal.cpp src/Testing.h src/Testing.cpp src/UserPresets.h src/UserPresets.cpp)
target_include_directories(cmake_core PUBLIC src)
target_link_libraries(cmake_core PUBLIC Qt6::Core)
set_target_properties(cmake_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Laid out in build/plugin as Kode loads it (kode --plugin-folder build/plugin);
# package-plugin makes its zip.
kode_add_plugin(kodeplugin_cmake
    MANIFEST kode-plugin.json
    QML_FILES qml/Service.qml qml/StatusItem.qml qml/OutputPage.qml qml/CMakeSettings.qml qml/RunSettings.qml qml/DevicesPage.qml qml/TestsPage.qml qml/BuildFolderSheet.qml qml/PathList.qml
    SOURCES src/OutputLines.h src/OutputLines.cpp src/CacheSettings.h src/CacheSettings.cpp src/Project.h src/Project.cpp src/Projects.h src/Projects.cpp src/TestList.h src/TestList.cpp src/ProjectTests.cpp
)
target_link_libraries(kodeplugin_cmake PRIVATE cmake_core)

foreach(target cmake_core kodeplugin_cmake)
    target_compile_options(${target} PRIVATE -fno-exceptions -Wall -Wextra)
endforeach()

enable_testing()
add_subdirectory(tests)
