# Regression tests for SRTG-Scheduler

find_package(Python3 COMPONENTS Interpreter REQUIRED)

set(SCHEDULER_EXE "$<TARGET_FILE:SRTG-Scheduler>")
set(TEST_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(TEST_DATA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../testData")

# Copy unit-test fixture data into the build output directory so tests can use
# relative paths regardless of the build tree location.
file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/data" DESTINATION "${CMAKE_BINARY_DIR}/bin/tests")

# direct coverage test for scheduler helper edge cases
add_executable(test_scheduler_helpers_edge_cases test_scheduler_helpers_edge_cases.c)
target_include_directories(test_scheduler_helpers_edge_cases PRIVATE ../include)
target_link_libraries(test_scheduler_helpers_edge_cases srtg_core)
add_test(NAME scheduler_helpers_edge_cases COMMAND test_scheduler_helpers_edge_cases)

# Phase 2 regression test: AEAP must not mutate the original list on failure
add_executable(test_AEAP_no_mutation test_AEAP_no_mutation.c)
target_include_directories(test_AEAP_no_mutation PRIVATE ../include)
target_link_libraries(test_AEAP_no_mutation srtg_core)
add_test(NAME aeap_no_mutation COMMAND test_AEAP_no_mutation)

# Phase 2 unit tests for new data structures
add_executable(test_context test_context.c)
target_include_directories(test_context PRIVATE ../include)
target_link_libraries(test_context srtg_core)
add_test(NAME context COMMAND test_context)

# direct coverage test for ALAP_advanced rejection message
add_executable(test_ALAP_ALT_rejection test_ALAP_ALT_rejection.c)
target_include_directories(test_ALAP_ALT_rejection PRIVATE ../include)
target_link_libraries(test_ALAP_ALT_rejection srtg_core)
add_test(NAME alap_alt_rejection COMMAND test_ALAP_ALT_rejection)

# direct coverage test for ALAP rejection after distribution loop
add_executable(test_ALAP_loop_rejection test_ALAP_loop_rejection.c)
target_include_directories(test_ALAP_loop_rejection PRIVATE ../include)
target_link_libraries(test_ALAP_loop_rejection srtg_core)
add_test(NAME alap_loop_rejection COMMAND test_ALAP_loop_rejection)

# direct coverage test for ALAP rejection branch
add_executable(test_ALAP_rejection_branches test_ALAP_rejection_branches.c)
target_include_directories(test_ALAP_rejection_branches PRIVATE ../include)
target_link_libraries(test_ALAP_rejection_branches srtg_core)
add_test(NAME alap_rejection_branches COMMAND test_ALAP_rejection_branches)

# direct coverage test for ALAP_improve bad entry and deadline-miss branches
add_executable(test_ALAP_improve_branches test_ALAP_improve_branches.c)
target_include_directories(test_ALAP_improve_branches PRIVATE ../include)
target_link_libraries(test_ALAP_improve_branches srtg_core)
add_test(NAME alap_improve_branches COMMAND test_ALAP_improve_branches)

# direct coverage test for Kernel_book_keeper deadline rejection
add_executable(test_BookKeeper_rejection test_BookKeeper_rejection.c)
target_include_directories(test_BookKeeper_rejection PRIVATE ../include)
target_link_libraries(test_BookKeeper_rejection srtg_core)
add_test(NAME bookkeeper_rejection COMMAND test_BookKeeper_rejection)

# direct coverage test for AEAP_advanced condition branches
add_executable(test_AEAP_advanced_conditions test_AEAP_advanced_conditions.c)
target_include_directories(test_AEAP_advanced_conditions PRIVATE ../include)
target_link_libraries(test_AEAP_advanced_conditions srtg_core)
add_test(NAME aeap_advanced_conditions COMMAND test_AEAP_advanced_conditions)

# direct coverage test for Dispatch_queued_kernels zero-processor guard
add_executable(test_dispatch_zero test_dispatch_zero.c)
target_include_directories(test_dispatch_zero PRIVATE ../include)
target_link_libraries(test_dispatch_zero srtg_core)
add_test(NAME dispatch_zero_guard COMMAND test_dispatch_zero)

# direct coverage test for helper function list branches
add_executable(test_helper_functions_branches test_helper_functions_branches.c)
target_include_directories(test_helper_functions_branches PRIVATE ../include)
target_link_libraries(test_helper_functions_branches srtg_core)
add_test(NAME helper_functions_branches COMMAND test_helper_functions_branches)

# direct coverage test for job_queue_handler additional schedule methods
add_executable(test_job_queue_handler_methods test_job_queue_handler_methods.c)
target_include_directories(test_job_queue_handler_methods PRIVATE ../include)
target_link_libraries(test_job_queue_handler_methods srtg_core)
add_test(NAME job_queue_handler_methods COMMAND test_job_queue_handler_methods)

# direct coverage test for ALAP rejection path
add_executable(test_ALAP_rejection test_ALAP_rejection.c)
target_include_directories(test_ALAP_rejection PRIVATE ../include)
target_link_libraries(test_ALAP_rejection srtg_core)
add_test(NAME alap_rejection COMMAND test_ALAP_rejection)

# direct coverage test for ALAP_advanced rollback helpers
add_executable(test_ALAP_ALT_helpers test_ALAP_ALT_helpers.c)
target_include_directories(test_ALAP_ALT_helpers PRIVATE ../include)
target_link_libraries(test_ALAP_ALT_helpers srtg_core)
add_test(NAME alap_alt_helpers COMMAND test_ALAP_ALT_helpers)

# direct coverage test for AEAP_advanced entry guard
add_executable(test_AEAP_advanced_edge_cases test_AEAP_advanced_edge_cases.c)
target_include_directories(test_AEAP_advanced_edge_cases PRIVATE ../include)
target_link_libraries(test_AEAP_advanced_edge_cases srtg_core)
add_test(NAME aeap_advanced_entry_guard COMMAND test_AEAP_advanced_edge_cases)

# direct coverage test for the currently-unwired AEAP_ALAP_improve stub
add_executable(test_AEAP_ALAP_improve test_AEAP_ALAP_improve.c)
target_include_directories(test_AEAP_ALAP_improve PRIVATE ../include)
target_link_libraries(test_AEAP_ALAP_improve srtg_core)
add_test(NAME aeap_alap_improve_stub COMMAND test_AEAP_ALAP_improve)

# direct coverage test for RTGS_PrintScheduleSummary edge-case branches
add_executable(test_PrintScheduleSummary_edge_cases test_PrintScheduleSummary_edge_cases.c)
target_include_directories(test_PrintScheduleSummary_edge_cases PRIVATE ../include)
target_link_libraries(test_PrintScheduleSummary_edge_cases srtg_core)
add_test(NAME print_schedule_summary_edge_cases COMMAND test_PrintScheduleSummary_edge_cases)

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

add_test(
    NAME mode_regression_aperiodic_csv_enhanced_method1
    COMMAND Python3::Interpreter
            "${TEST_DIR}/run_mode_tests.py"
            --exe "${SCHEDULER_EXE}"
            --jobs "${TEST_DATA_DIR}/aperiodic-set-0-syntheticJobs.csv"
            --releases "${TEST_DATA_DIR}/aperiodic-set-0-syntheticJobReleaseTimes.csv"
            --modes "5"
            --method 1
            --debug 1
)

# Issue #46: batch release regression — releases up to 4 jobs per tick.
add_test(
    NAME mode_regression_batch_release
    COMMAND Python3::Interpreter
            "${TEST_DIR}/run_mode_tests_batch.py"
            --exe "${SCHEDULER_EXE}"
            --jobs "${CMAKE_CURRENT_BINARY_DIR}/batch-jobs.csv"
            --releases "${CMAKE_CURRENT_BINARY_DIR}/batch-releases.csv"
            --modes "1,2,3,4,5,99"
            --count 50 --max-gcu 16 --max-time 300 --max-per-release 4
)

# Issue #46: randomized invariants with batched releases (1-4 jobs per tick).
add_test(
    NAME randomized_invariants_batch
    COMMAND Python3::Interpreter
            "${TEST_DIR}/test_invariants.py"
            --exe "${SCHEDULER_EXE}"
            --runs 30 --count 30 --seed 2026
            --max-per-release 4
    WORKING_DIRECTORY "${TEST_DIR}"
)

# Phase 4: randomized property-based invariant tests.
# The generator and checker are kept in the tests source directory so imports
# resolve without extra PYTHONPATH setup.
add_test(
    NAME randomized_invariants
    COMMAND Python3::Interpreter
            "${TEST_DIR}/test_invariants.py"
            --exe "${SCHEDULER_EXE}"
            --runs 50 --count 30 --seed 42
    WORKING_DIRECTORY "${TEST_DIR}"
)

# Phase 4: small stress/performance test (kept short for CI).
add_test(
    NAME stress_test_small
    COMMAND Python3::Interpreter
            "${TEST_DIR}/stress_test.py"
            --exe "${SCHEDULER_EXE}"
            --sizes 100,200
            --output "${CMAKE_CURRENT_BINARY_DIR}/stress_small.csv"
    WORKING_DIRECTORY "${TEST_DIR}"
)

# Regression test for jobs requesting more GCUs than the scheduler has.
add_test(
    NAME over_request_regression
    COMMAND Python3::Interpreter
            "${TEST_DIR}/test_over_request.py"
            --exe "${SCHEDULER_EXE}"
    WORKING_DIRECTORY "${TEST_DIR}"
)

# Phase 4: CLI argument tests to cover entry-point error/help/hardware paths.
add_test(
    NAME cli_args
    COMMAND Python3::Interpreter
            "${TEST_DIR}/test_cli_args.py"
            --exe "${SCHEDULER_EXE}"
            --data-dir "${TEST_DATA_DIR}"
    WORKING_DIRECTORY "${TEST_DIR}"
)

