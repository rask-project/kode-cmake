# GoogleTest: each case a test of its own (gtest_discover_tests(), listed after the build).
include(FetchContent)
FetchContent_Declare(googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.15.2
    GIT_SHALLOW TRUE
    FIND_PACKAGE_ARGS NAMES GTest)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)
include(GoogleTest)

add_executable(calculator_test gtest/calculator_test.cpp)
target_link_libraries(calculator_test PRIVATE calculator GTest::gtest_main)
gtest_discover_tests(calculator_test PROPERTIES LABELS "gtest")

# QtTest: one test per executable, as ctest runs it (its functions are not cases of their own).
qt_add_executable(greeter_test qtest/greeter_test.cpp)
target_link_libraries(greeter_test PRIVATE calculator Qt6::Test)
add_test(NAME greeter_test COMMAND greeter_test)
set_tests_properties(greeter_test PROPERTIES LABELS "qtest")

qt_add_executable(slow_test qtest/slow_test.cpp)
target_link_libraries(slow_test PRIVATE Qt6::Test)
add_test(NAME slow_test COMMAND slow_test)
set_tests_properties(slow_test PROPERTIES LABELS "qtest;slow" TIMEOUT 10)
