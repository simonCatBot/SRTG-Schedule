/*
 * test_AEAP_no_mutation.c
 *
 * Verify that AEAP does not mutate the original processorsAllocatedList
 * when it cannot schedule the job (issue #9).
 */

#include "RTGS.h"
#include <stdio.h>
#include <stdlib.h>

extern int AEAP(
    jobAttributes *jobAttributesList,
    int jobNumber,
    int present_time,
    int processors_available,
    scheduledResourceNode **processorsAllocatedList,
    scheduledResourceNode **jobScheduledQueueList);

static scheduledResourceNode *make_node(int release_time, int proc_release, int allocated, int jobNumber)
{
    scheduledResourceNode *n = (scheduledResourceNode *)malloc(sizeof(scheduledResourceNode));
    n->job_release_time = release_time;
    n->processor_release_time = proc_release;
    n->processors_allocated = allocated;
    n->jobNumber = jobNumber;
    n->data = proc_release;
    n->schedule_method = RTGS_SCHEDULE_METHOD_AEAP;
    n->next = NULL;
    n->job_next = NULL;
    return n;
}

int main(void)
{
    jobAttributes jobs[1];
    scheduledResourceNode *procList = NULL;
    scheduledResourceNode *queueList = NULL;

    // Running job holds 8 GCUs until time 50; new job needs 4, executes 10, deadline 20
    procList = make_node(0, 50, 8, 99);

    jobs[0].processor_req = 4;
    jobs[0].execution_time = 10;
    jobs[0].deadline = 20;
    jobs[0].latest_schedulable_time = 10;
    jobs[0].release_time = 0;
    jobs[0].schedule_hardware = RTGS_HARDWARE_UNKNOWN;

    GLOBAL_preScheduleList = NULL;
    GLOBAL_RTGS_DEBUG_MSG = 0;
    GLOBAL_MAX_PROCESSORS = 16;
    GLOBAL_CPU_JOBS = 0;

    int ret = AEAP(jobs, 0, 0, 8, &procList, &queueList);
    (void)ret;

    if (jobs[0].schedule_hardware != 2 || GLOBAL_CPU_JOBS != 1) {
        printf("FAIL: AEAP did not reject job that misses deadline\n");
        return 1;
    }
    if (procList == NULL || procList->processors_allocated != 8) {
        printf("FAIL: AEAP mutated processorsAllocatedList on failure (allocated=%d)\n",
               procList ? procList->processors_allocated : -1);
        return 1;
    }

    // cleanup
    scheduledResourceNode *next = procList->next;
    free(procList);
    free(next);

    printf("PASS: AEAP leaves processorsAllocatedList intact on failure\n");
    return 0;
}
