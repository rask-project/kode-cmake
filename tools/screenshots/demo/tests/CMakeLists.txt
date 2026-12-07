find_package(Qt6 REQUIRED COMPONENTS Test)

qt_add_executable(tst_forecast tst_forecast.cpp ../src/Forecast.cpp ../src/Forecast.h)
target_include_directories(tst_forecast PRIVATE ../src)
target_link_libraries(tst_forecast PRIVATE Qt6::Quick Qt6::Test)
add_test(NAME tst_forecast COMMAND tst_forecast)
set_tests_properties(tst_forecast PROPERTIES LABELS forecast)
