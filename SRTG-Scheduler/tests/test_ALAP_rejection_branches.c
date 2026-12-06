/*
 * test_ALAP_rejection_branches.c
 *
 * Exercise the ALAP rejection path when present_time is already past the
 * calculated job release time.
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

    jobs[0].processor_req = 4;
    jobs[0].execution_time = 10;
    jobs[0].deadline = 20;
    jobs[0].latest_schedulable_time = 10;
    jobs[0].release_time = 0;
    jobs[0].schedule_hardware = RTGS_HARDWARE_UNKNOWN;

    GLOBAL_preScheduleList = NULL;
    GLOBAL_RTGS_DEBUG_MSG = 3;
    GLOBAL_MAX_PROCESSORS = 16;
    GLOBAL_CPU_JOBS = 0;

    int ret = ALAP(jobs, 0, 15, 16, &procList, &queueList);
    (void)ret;
    if (jobs[0].schedule_hardware != 2 || GLOBAL_CPU_JOBS != 1) {
        printf("FAIL: ALAP did not reject job when present_time >= job_release_time\n");
        return 1;
    }

    printf("PASS: ALAP rejection path (present_time >= job_release_time)\n");
    return 0;
}
