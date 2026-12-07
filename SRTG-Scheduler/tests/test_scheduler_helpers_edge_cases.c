/*
 * test_scheduler_helpers_edge_cases.c
 *
 * Exercises scheduler helper functions with edge inputs to hit branches
 * not reached by the existing integration tests.
 */

#include "RTGS.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TEST_DATA_DIR "../bin/tests/data"

static int test_job_queue_handler_invalid_method(void)
{
    scheduledResourceNode *list = NULL;
    job_queue_handler(4, 0, 10, RTGS_SCHEDULE_METHOD_NOT_DEFINED, 0, &list);
    // The list should remain NULL because the unknown method only prints and
    // does not insert.
    if (list != NULL) {
        printf("FAIL: job_queue_handler invalid method altered list\n");
        return 1;
    }
    printf("PASS: job_queue_handler invalid method handled\n");
    return 0;
}

static int test_position_delete_out_of_range(void)
{
    scheduledResourceNode *head = NULL;
    head = ascending_insert(head, 0, 10, 4, 1, RTGS_SCHEDULE_METHOD_ALAP);
    head = ascending_insert(head, 0, 20, 2, 2, RTGS_SCHEDULE_METHOD_ALAP);

    // position beyond list length should return the list unchanged
    scheduledResourceNode *result = position_delete(head, 10);
    if (result != head) {
        printf("FAIL: position_delete out-of-range changed head\n");
        return 1;
    }
    printf("PASS: position_delete out-of-range handled\n");
    return 0;
}

static int test_position_delete_preScheduledJob_out_of_range(void)
{
    genericBackupNode *head = NULL;
    head = insert_node(head, 1);
    head = insert_node(head, 2);

    genericBackupNode *result = position_delete_preScheduledJob(head, 10);
    if (result != head) {
        printf("FAIL: position_delete_preScheduledJob out-of-range changed head\n");
        return 1;
    }
    printf("PASS: position_delete_preScheduledJob out-of-range handled\n");
    return 0;
}

static int test_get_environment_variable_missing(void)
{
    char value[128] = {0};
    int found = RTGS_GetEnvironmentVariable("THIS_VAR_SHOULD_NOT_EXIST_12345", value, sizeof(value));
    if (found) {
        printf("FAIL: missing environment variable reported as found\n");
        return 1;
    }
    printf("PASS: missing environment variable handled\n");
    return 0;
}

static int test_file_handler_invalid_files(void)
{
    jobAttributes jobs[1];
    jobReleaseInfo release[1];

    int ret1 = get_job_information(jobs, "/nonexistent/path/to/jobs.txt");
    if (ret1 == RTGS_SUCCESS) {
        printf("FAIL: get_job_information accepted missing file\n");
        return 1;
    }

    int ret2 = get_job_release_times(release, "/nonexistent/path/to/releases.txt");
    if (ret2 == RTGS_SUCCESS) {
        printf("FAIL: get_job_release_times accepted missing file\n");
        return 1;
    }

    printf("PASS: file handlers rejected missing files\n");
    return 0;
}

static int test_file_handler_malformed_inputs(void)
{
    jobAttributes jobs[4];
    jobReleaseInfo release[4];

    int ret1 = get_job_information(jobs, TEST_DATA_DIR "/jobs-too-few-fields.csv");
    if (ret1 != RTGS_ERROR_NOT_SUFFICIENT) {
        printf("FAIL: get_job_information did not reject too-few fields (got %d)\n", ret1);
        return 1;
    }

    int ret2 = get_job_information(jobs, TEST_DATA_DIR "/jobs-negative-id.csv");
    if (ret2 != RTGS_ERROR_INVALID_PARAMETERS) {
        printf("FAIL: get_job_information did not reject negative job id (got %d)\n", ret2);
        return 1;
    }

    int ret3 = get_job_information(jobs, TEST_DATA_DIR "/jobs-mismatched-levels.csv");
    if (ret3 != RTGS_ERROR_INVALID_PARAMETERS) {
        printf("FAIL: get_job_information did not reject mismatched levels (got %d)\n", ret3);
        return 1;
    }

    int ret6 = get_job_information(jobs, TEST_DATA_DIR "/jobs-too-many.csv");
    if (ret6 != RTGS_ERROR_INVALID_PARAMETERS) {
        printf("FAIL: get_job_information did not reject job id out of bounds (got %d)\n", ret6);
        return 1;
    }

    int ret4 = get_job_release_times(release, TEST_DATA_DIR "/releases-too-few-fields.csv");
    if (ret4 != RTGS_ERROR_NOT_SUFFICIENT) {
        printf("FAIL: get_job_release_times did not reject too-few fields (got %d)\n", ret4);
        return 1;
    }

    int ret5 = get_job_release_times(release, TEST_DATA_DIR "/releases-negative-time.csv");
    if (ret5 != RTGS_ERROR_INVALID_PARAMETERS) {
        printf("FAIL: get_job_release_times did not reject negative time (got %d)\n", ret5);
        return 1;
    }

    int ret7 = get_job_release_times(release, TEST_DATA_DIR "/releases-too-large-time.csv");
    if (ret7 != RTGS_ERROR_INVALID_PARAMETERS) {
        printf("FAIL: get_job_release_times did not reject out-of-bounds time (got %d)\n", ret7);
        return 1;
    }

    printf("PASS: file handlers rejected malformed inputs\n");
    return 0;
}

static int test_list_insertion_edge_cases(void)
{
    // insert_node on empty list hits the first-insertion branch
    genericBackupNode *ghead = NULL;
    ghead = insert_node(ghead, 42);
    if (ghead == NULL || ghead->data != 42) {
        printf("FAIL: insert_node first insertion failed\n");
        return 1;
    }

    // ascending_insert on empty list
    scheduledResourceNode *shead = NULL;
    shead = ascending_insert(shead, 0, 10, 4, 1, RTGS_SCHEDULE_METHOD_ALAP);
    if (shead == NULL || shead->jobNumber != 1) {
        printf("FAIL: ascending_insert first insertion failed\n");
        return 1;
    }

    // position_insert_preScheduledJobs with a position that forces the
    // "position insert failed" branch (position < 1)
    genericBackupNode insertNode = {0};
    genericBackupNode *result = position_insert_preScheduledJobs(ghead, &insertNode, 0);
    if (result != ghead) {
        printf("FAIL: position_insert_preScheduledJobs invalid position changed head\n");
        return 1;
    }

    printf("PASS: list insertion edge cases handled\n");
    return 0;
}

int main(void)
{
    int failures = 0;
    failures += test_job_queue_handler_invalid_method();
    failures += test_position_delete_out_of_range();
    failures += test_position_delete_preScheduledJob_out_of_range();
    failures += test_get_environment_variable_missing();
    failures += test_file_handler_invalid_files();
    failures += test_file_handler_malformed_inputs();
    failures += test_list_insertion_edge_cases();

    if (failures) {
        printf("%d helper edge-case test(s) failed\n", failures);
        return 1;
    }
    printf("All helper edge-case tests passed\n");
    return 0;
}
