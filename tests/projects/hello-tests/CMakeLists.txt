cmake_minimum_required(VERSION 3.21)

# Tests without a compiler: each a shell script writing as QtTest or GoogleTest would.
project(hello-tests LANGUAGES NONE)

enable_testing()

add_test(NAME Math.Adds COMMAND sh -c "echo '[       OK ] Math.Adds (0 ms)'")
add_test(NAME Math.Divides COMMAND sh -c
    "echo '[ RUN      ] Math.Divides'; echo '${CMAKE_CURRENT_SOURCE_DIR}/math_test.cpp:12: Failure'; echo 'Expected equality of these values:'; echo '  divide(4, 2)'; echo '[  FAILED  ] Math.Divides (0 ms)'; exit 1")
add_test(NAME greeting COMMAND sh -c
    "echo 'FAIL!  : Greeting::says() Compared values are not the same'; echo '   Loc: [${CMAKE_CURRENT_SOURCE_DIR}/greeting.cpp(7)]'; exit 1")
set_tests_properties(greeting PROPERTIES LABELS "qt")
add_test(NAME skipped COMMAND sh -c "exit 0")
set_tests_properties(skipped PROPERTIES DISABLED TRUE)
