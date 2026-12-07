/*
 * test_AEAP_ALAP_improve.c
 *
 * Tests the real AEAP_ALAP_improve gap-filling implementation.
 */

#include "RTGS.h"
#include <stdio.h>
#include <stdlib.h>

extern int AEAP_ALAP_improve(
    jobAttributes *jobAttributesList,
    int jobNumber,
    int present_time,
    int processors_available,
    scheduledResourceNode **processorsAllocatedList,
    scheduledResourceNode **jobScheduledQueueList);

static genericBackupNode *make_pre_schedule_node(int data, int processor_release_time, int processors_allocated, int jobNumber)
{
    genericBackupNode *n = (genericBackupNode *)malloc(sizeof(genericBackupNode));
    n->data = data;
    n->processor_release_time = processor_release_time;
    n->processors_allocated = processors_allocated;
    n->processors_requested = processors_allocated;
    n->jobNumber = jobNumber;
    n->next = NULL;
    return n;
}

int main(void)
{
    jobAttributes jobs[1];
    scheduledResourceNode *procList = NULL;
    scheduledResourceNode *queueList = NULL;

    jobs[0].processor_req = 4;
    jobs[0].execution_time = 5;
    jobs[0].deadline = 30;
    jobs[0].latest_schedulable_time = 20;
    jobs[0].release_time = 0;
    jobs[0].schedule_hardware = RTGS_HARDWARE_UNKNOWN;

    GLOBAL_preScheduleList = make_pre_schedule_node(10, 15, 8, 99);
    GLOBAL_RTGS_DEBUG_MSG = 0;
    GLOBAL_MAX_PROCESSORS = 16;
    GLOBAL_GPU_JOBS = 0;
    GLOBAL_CPU_JOBS = 0;

    int ret = AEAP_ALAP_improve(jobs, 0, 0, 16, &procList, &queueList);
    (void)ret;

    if (jobs[0].schedule_hardware != RTGS_HARDWARE_GPU || GLOBAL_GPU_JOBS != 1) {
        printf("FAIL: AEAP_ALAP_improve did not schedule job in gap before first reservation\n");
        return 1;
    }

    while (GLOBAL_preScheduleList != NULL) {
        genericBackupNode *next = GLOBAL_preScheduleList->next;
        free(GLOBAL_preScheduleList);
        GLOBAL_preScheduleList = next;
    }

    jobAttributes jobs_reject[1];
    scheduledResourceNode *procList2 = NULL;
    scheduledResourceNode *queueList2 = NULL;

    jobs_reject[0].processor_req = 4;
    jobs_reject[0].execution_time = 15;
    jobs_reject[0].deadline = 30;
    jobs_reject[0].latest_schedulable_time = 20;
    jobs_reject[0].release_time = 0;
    jobs_reject[0].schedule_hardware = RTGS_HARDWARE_UNKNOWN;

    GLOBAL_preScheduleList = make_pre_schedule_node(10, 15, 8, 99);
    GLOBAL_GPU_JOBS = 0;
    GLOBAL_CPU_JOBS = 0;

    AEAP_ALAP_improve(jobs_reject, 0, 0, 16, &procList2, &queueList2);

    if (jobs_reject[0].schedule_hardware != RTGS_HARDWARE_CPU || GLOBAL_CPU_JOBS != 1) {
        printf("FAIL: AEAP_ALAP_improve did not reject job that does not fit in gap\n");
        return 1;
    }

    while (GLOBAL_preScheduleList != NULL) {
        genericBackupNode *next = GLOBAL_preScheduleList->next;
        free(GLOBAL_preScheduleList);
        GLOBAL_preScheduleList = next;
    }

    jobAttributes jobs_fallback[1];
    scheduledResourceNode *procList3 = NULL;
    scheduledResourceNode *queueList3 = NULL;

    jobs_fallback[0].processor_req = 4;
    jobs_fallback[0].execution_time = 5;
    jobs_fallback[0].deadline = 30;
    jobs_fallback[0].latest_schedulable_time = 20;
    jobs_fallback[0].release_time = 0;
    jobs_fallback[0].schedule_hardware = RTGS_HARDWARE_UNKNOWN;

    GLOBAL_preScheduleList = NULL;
    GLOBAL_GPU_JOBS = 0;
    GLOBAL_CPU_JOBS = 0;
    GLOBAL_MAX_PROCESSORS = 16;

    AEAP_ALAP_improve(jobs_fallback, 0, 0, 16, &procList3, &queueList3);

    if (jobs_fallback[0].schedule_hardware != RTGS_HARDWARE_CPU || GLOBAL_CPU_JOBS != 1) {
        printf("FAIL: AEAP_ALAP_improve did not fall back to AEAP when preScheduleList is empty\n");
        return 1;
    }

    printf("PASS: AEAP_ALAP_improve gap-fill, reject, and AEAP fallback paths work\n");
    return 0;
}
