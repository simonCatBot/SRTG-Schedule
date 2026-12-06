/*
 * test_BookKeeper_rejection.c
 *
 * Exercise the book-keeper rejection path when a job cannot meet its
 * deadline with immediate scheduling.
 */

#include "RTGS.h"
#include <stdio.h>
#include <stdlib.h>

extern int Kernel_book_keeper(
    jobAttributes *jobAttributesList,
    int jobNumber,
    int processors_available,
    int present_time,
    scheduledResourceNode **processorsAllocatedList,
    scheduledResourceNode **jobScheduledQueueList);

int main(void)
{
    jobAttributes jobs[1];
    scheduledResourceNode *procList = NULL;
    scheduledResourceNode *queueList = NULL;

    jobs[0].processor_req = 4;
    jobs[0].execution_time = 20;
    jobs[0].deadline = 15;
    jobs[0].latest_schedulable_time = 10;
    jobs[0].release_time = 0;
    jobs[0].schedule_hardware = RTGS_HARDWARE_UNKNOWN;

    GLOBAL_preScheduleList = NULL;
    GLOBAL_RTGS_DEBUG_MSG = 3;
    GLOBAL_MAX_PROCESSORS = 16;
    int old_cpu = GLOBAL_CPU_JOBS;

    int ret = Kernel_book_keeper(jobs, 0, 16, 0, &procList, &queueList);
    (void)ret;

    if (jobs[0].schedule_hardware != 2 || GLOBAL_CPU_JOBS != old_cpu + 1) {
        printf("FAIL: Kernel_book_keeper did not reject deadline-missing job\n");
        return 1;
    }

    printf("PASS: Kernel_book_keeper deadline rejection path\n");
    return 0;
}
