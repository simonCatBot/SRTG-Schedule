# Regression tests for SRTG-Scheduler

find_package(Python3 COMPONENTS Interpreter REQUIRED)

set(SCHEDULER_EXE "$<TARGET_FILE:SRTG-Scheduler>")
set(TEST_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(TEST_DATA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../testData")

# direct coverage test for the currently-unwired AEAP_ALAP_improve stub
add_executable(test_AEAP_ALAP_improve test_AEAP_ALAP_improve.c ../source/RTGS-AEAP_ALAP_improve.c)
target_include_directories(test_AEAP_ALAP_improve PRIVATE ../include)
add_test(NAME aeap_alap_improve_stub COMMAND test_AEAP_ALAP_improve)

add_test(
    NAME mode_regression_set1
    COMMAND Python3::Interpreter
            "${TEST_DIR}/run_mode_tests.py"
            --exe "${SCHEDULER_EXE}"
            --jobs "${TEST_DATA_DIR}/set1-jobs.txt"
            --releases "${TEST_DATA_DIR}/set1-jobReleaseTimes.txt"
            --modes "1,2,3,4,5,99"
            --debug 1
)

add_test(
    NAME mode_regression_aperiodic_csv
    COMMAND Python3::Interpreter
            "${TEST_DIR}/run_mode_tests.py"
            --exe "${SCHEDULER_EXE}"
            --jobs "${TEST_DATA_DIR}/aperiodic-set-0-syntheticJobs.csv"
            --releases "${TEST_DATA_DIR}/aperiodic-set-0-syntheticJobReleaseTimes.csv"
            --modes "1,2,3,4,5,99"
            --debug 1
)
