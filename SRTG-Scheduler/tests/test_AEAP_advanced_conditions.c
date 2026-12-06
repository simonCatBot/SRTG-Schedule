/*
 * test_AEAP_advanced_conditions.c
 *
 * Exercise AEAP_advanced branches not reached by the integration tests,
 * including condition-6c scheduling and the condition-5/6 rejection path.
 */

#include "RTGS.h"
#include <stdio.h>
#include <stdlib.h>

extern int AEAP_advanced(
    jobAttributes *jobAttributesList,
    int jobNumber,
    int present_time,
    int processors_available,
    scheduledResourceNode **processorsAllocatedList,
    scheduledResourceNode **jobScheduledQueueList);

extern genericBackupNode *GLOBAL_preScheduleList;

static genericBackupNode *make_pre_schedule_node(int data, int processor_release_time, int processors_requested, int jobNumber)
{
    genericBackupNode *n = (genericBackupNode *)malloc(sizeof(genericBackupNode));
    n->data = data;
    n->processor_release_time = processor_release_time;
    n->processors_requested = processors_requested;
    n->jobNumber = jobNumber;
    n->next = NULL;
    return n;
}

int main(void)
{
    jobAttributes jobs[1];
    scheduledResourceNode *procList = NULL;
    scheduledResourceNode *queueList = NULL;
    int old_gpu, old_cpu, ret;

    GLOBAL_RTGS_DEBUG_MSG = 0;
    GLOBAL_MAX_PROCESSORS = 16;

    // Condition 5/6 fail: preScheduleList exists but job would miss deadline
    jobs[0].processor_req = 4;
    jobs[0].execution_time = 20;
    jobs[0].deadline = 25;
    jobs[0].latest_schedulable_time = 10;
    jobs[0].schedule_hardware = RTGS_HARDWARE_UNKNOWN;
    GLOBAL_preScheduleList = make_pre_schedule_node(0, 10, 16, 999);
    old_cpu = GLOBAL_CPU_JOBS;
    ret = AEAP_advanced(jobs, 0, 0, 16, &procList, &queueList);
    (void)ret;
    if (jobs[0].schedule_hardware != 2 || GLOBAL_CPU_JOBS != old_cpu + 1) {
        printf("FAIL: AEAP_advanced did not reject job that misses deadline\n");
        return 1;
    }
    // clean up preScheduleList
    free(GLOBAL_preScheduleList);
    GLOBAL_preScheduleList = NULL;

    // Condition 6c: preScheduleList exists, enough processors, job fits deadline
    jobs[0].processor_req = 4;
    jobs[0].execution_time = 5;
    jobs[0].deadline = 30;
    jobs[0].latest_schedulable_time = 20;
    jobs[0].schedule_hardware = RTGS_HARDWARE_UNKNOWN;
    GLOBAL_preScheduleList = make_pre_schedule_node(0, 5, 16, 999);
    old_gpu = GLOBAL_GPU_JOBS;
    ret = AEAP_advanced(jobs, 0, 0, 16, &procList, &queueList);
    (void)ret;
    if (jobs[0].schedule_hardware != 1 || GLOBAL_GPU_JOBS != old_gpu + 1) {
        printf("FAIL: AEAP_advanced did not schedule job under condition-6c\n");
        return 1;
    }
    // cleanup preScheduleList (insert_preScheduledJob_list adds a node)
    while (GLOBAL_preScheduleList != NULL) {
        genericBackupNode *next = GLOBAL_preScheduleList->next;
        free(GLOBAL_preScheduleList);
        GLOBAL_preScheduleList = next;
    }

    printf("PASS: AEAP_advanced condition-5/6 and condition-6c branches\n");
    return 0;
}
