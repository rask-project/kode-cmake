cmake_minimum_required(VERSION 3.21)

project(hello-qt-presets VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Where Qt is: the preset's (hello-qt-presets); hello-qt says nothing, so its first configure fails here.
find_package(Qt6 6.5 REQUIRED COMPONENTS Quick)
qt_standard_project_setup(REQUIRES 6.5)

option(HELLO_GREETING_LOUD "Greet in capitals" OFF)
set(HELLO_NAME "Kode" CACHE STRING "Who is greeted")
set(HELLO_STYLE "Plain" CACHE STRING "How the greeting looks")
set_property(CACHE HELLO_STYLE PROPERTY STRINGS Plain Bold Italic)

message(STATUS "Hello ${HELLO_NAME}")
message(STATUS "Greeting style: ${HELLO_STYLE}")

qt_add_executable(hello-qt MACOSX_BUNDLE main.cpp)
qt_add_qml_module(hello-qt URI Hello VERSION 1.0 QML_FILES Main.qml)
target_link_libraries(hello-qt PRIVATE Qt6::Quick)
target_compile_definitions(hello-qt PRIVATE
    HELLO_NAME="${HELLO_NAME}" HELLO_STYLE="${HELLO_STYLE}" $<$<BOOL:${HELLO_GREETING_LOUD}>:HELLO_LOUD>)

# A second executable, for Run Target's menu.
qt_add_executable(hello-cli cli.cpp)
target_link_libraries(hello-cli PRIVATE Qt6::Core)

# What Deploy copies to a device when it uses the install rules.
include(GNUInstallDirs)
install(TARGETS hello-qt hello-cli BUNDLE DESTINATION . RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
