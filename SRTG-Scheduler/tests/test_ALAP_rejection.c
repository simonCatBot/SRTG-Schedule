/*
 * test_ALAP_rejection.c
 *
 * Verify that ALAP rejects a job to CPU when the scheduled-resource list
 * cannot satisfy the processor requirement.
 */

#include "RTGS.h"
#include <stdio.h>
#include <stdlib.h>

extern int ALAP(
    jobAttributes *jobAttributesList,
    int jobNumber,
    int present_time,
    int processors_available,
    scheduledResourceNode **processorsAllocatedList,
    scheduledResourceNode **jobScheduledQueueList);

int main(void)
{
    jobAttributes jobs[1];
    scheduledResourceNode *procList = NULL;
    scheduledResourceNode *queueList = NULL;

    jobs[0].processor_req = 8;
    jobs[0].execution_time = 10;
    jobs[0].deadline = 20;
    jobs[0].latest_schedulable_time = 15;
    jobs[0].processor_req_h = 8;
    jobs[0].execution_time_h = 10;
    jobs[0].schedule_hardware = RTGS_HARDWARE_UNKNOWN;

    GLOBAL_RTGS_DEBUG_MSG = 0;
    int old_cpu = GLOBAL_CPU_JOBS;

    int ret = ALAP(jobs, 0, 0, 4, &procList, &queueList);
    (void)ret;

    if (jobs[0].schedule_hardware != 2) {
        printf("FAIL: ALAP did not reject job when processors were insufficient\n");
        return 1;
    }
    if (GLOBAL_CPU_JOBS != old_cpu + 1) {
        printf("FAIL: GLOBAL_CPU_JOBS not incremented\n");
        return 1;
    }

    printf("PASS: ALAP rejects job when insufficient GCUs available\n");
    return 0;
}
