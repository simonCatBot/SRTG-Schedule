/*
 * test_ALAP_loop_rejection.c
 *
 * Exercise the ALAP rejection path after the processor-distribution loop
 * (lines 138-139) when processors_available is insufficient.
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

    jobs[0].processor_req = 20;
    jobs[0].execution_time = 5;
    jobs[0].deadline = 20;
    jobs[0].latest_schedulable_time = 15;
    jobs[0].release_time = 0;
    jobs[0].schedule_hardware = RTGS_HARDWARE_UNKNOWN;

    GLOBAL_preScheduleList = NULL;
    GLOBAL_RTGS_DEBUG_MSG = 3;
    GLOBAL_MAX_PROCESSORS = 16;
    GLOBAL_CPU_JOBS = 0;

    int ret = ALAP(jobs, 0, 5, 16, &procList, &queueList);
    (void)ret;
    if (jobs[0].schedule_hardware != 2 || GLOBAL_CPU_JOBS != 1) {
        printf("FAIL: ALAP did not reject job after distribution loop\n");
        return 1;
    }

    printf("PASS: ALAP rejection after distribution loop\n");
    return 0;
}
