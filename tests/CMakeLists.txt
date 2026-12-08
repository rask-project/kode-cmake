qt_add_executable(tst_cmake tst_cmake.cpp ../src/CacheSettings.h ../src/CacheSettings.cpp ../src/OutputLines.h ../src/OutputLines.cpp ../src/TestList.h ../src/TestList.cpp ../src/Project.h ../src/Project.cpp ../src/ProjectTests.cpp ../src/Projects.h ../src/Projects.cpp)
target_include_directories(tst_cmake PRIVATE ../src)
target_link_libraries(tst_cmake PRIVATE cmake_core KodeSdk::Sdk Qt6::Qml Qt6::Quick Qt6::Test)
target_compile_options(tst_cmake PRIVATE -fno-exceptions)
add_test(NAME tst_cmake COMMAND tst_cmake)
set_tests_properties(tst_cmake PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
# The real projects (tests/projects) configured and built: Qt where the preset says.
target_compile_definitions(tst_cmake PRIVATE PROJECTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/projects")
set_tests_properties(tst_cmake PROPERTIES TIMEOUT 600)
