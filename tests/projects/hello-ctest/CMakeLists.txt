cmake_minimum_required(VERSION 3.24)

project(hello-ctest VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Test)
qt_standard_project_setup(REQUIRES 6.5)

# What the tests test.
add_library(calculator STATIC src/calculator.h src/calculator.cpp src/greeter.h src/greeter.cpp)
target_include_directories(calculator PUBLIC src)
target_link_libraries(calculator PUBLIC Qt6::Core)

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
