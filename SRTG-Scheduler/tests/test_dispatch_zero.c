/*
 * test_dispatch_zero.c
 *
 * Verify that Dispatch_queued_kernels rejects jobs when the pre-scheduled
 * processor entry cannot be found (covers the zero-processor guard added
 * for issue #12), and that unknown schedule methods return an error.
 */

#include "RTGS.h"
#include <stdio.h>
#include <stdlib.h>

extern genericBackupNode *GLOBAL_preScheduleList;

int main(void)
{
    scheduledResourceNode *procList = NULL;
    scheduledResourceNode *queueList = NULL;
    int ret;

    GLOBAL_preScheduleList = NULL;
    GLOBAL_RTGS_DEBUG_MSG = 0;
    GLOBAL_MAX_PROCESSORS = 16;

    // ALAP with job_next chain
    queueList = ascending_insert(queueList, 0, 10, 4, 0, RTGS_SCHEDULE_METHOD_ALAP);
    ret = Dispatch_queued_kernels(0, 16, &queueList, &procList);
    if (ret != RTGS_FAILURE) {
        printf("FAIL: ALAP job_next missing preScheduleList not rejected (got %d)\n", ret);
        return 1;
    }

    // AEAP_ADVANCED with job_next chain
    queueList = NULL;
    queueList = ascending_insert(queueList, 0, 10, 4, 0, RTGS_SCHEDULE_METHOD_AEAP_ADVANCED);
    queueList->job_next = ascending_insert(queueList->job_next, 0, 10, 4, 1, RTGS_SCHEDULE_METHOD_AEAP_ADVANCED);
    ret = Dispatch_queued_kernels(0, 16, &queueList, &procList);
    if (ret != RTGS_FAILURE) {
        printf("FAIL: AEAP_ADVANCED job_next missing preScheduleList not rejected (got %d)\n", ret);
        return 1;
    }

    // ALAP single node
    queueList = NULL;
    queueList = ascending_insert(queueList, 5, 15, 4, 2, RTGS_SCHEDULE_METHOD_ALAP);
    ret = Dispatch_queued_kernels(5, 16, &queueList, &procList);
    if (ret != RTGS_FAILURE) {
        printf("FAIL: ALAP single missing preScheduleList not rejected (got %d)\n", ret);
        return 1;
    }

    // AEAP_ADVANCED single node
    queueList = NULL;
    queueList = ascending_insert(queueList, 5, 15, 4, 3, RTGS_SCHEDULE_METHOD_AEAP_ADVANCED);
    ret = Dispatch_queued_kernels(5, 16, &queueList, &procList);
    if (ret != RTGS_FAILURE) {
        printf("FAIL: AEAP_ADVANCED single missing preScheduleList not rejected (got %d)\n", ret);
        return 1;
    }

    // Unknown schedule method
    queueList = NULL;
    queueList = ascending_insert(queueList, 5, 15, 4, 4, RTGS_SCHEDULE_METHOD_IMMEDIATE);
    ret = Dispatch_queued_kernels(5, 16, &queueList, &procList);
    if (ret != RTGS_ERROR_NOT_IMPLEMENTED) {
        printf("FAIL: unknown schedule method not rejected (got %d)\n", ret);
        return 1;
    }

    printf("PASS: Dispatch_queued_kernels zero-processor and unknown-method guards\n");
    return 0;
}
