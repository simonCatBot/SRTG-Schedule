/*
 * test_BookKeeper_rejection.c
 *
 * Exercise the book-keeper rejection paths when a job cannot meet its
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

    jobs[0].processor_req = 4;
    jobs[0].execution_time = 20;
    jobs[0].deadline = 15;
    jobs[0].latest_schedulable_time = 10;
    jobs[0].release_time = 0;
    jobs[0].schedule_hardware = RTGS_HARDWARE_UNKNOWN;

    GLOBAL_preScheduleList = NULL;
    GLOBAL_RTGS_DEBUG_MSG = 3;
    GLOBAL_MAX_PROCESSORS = 16;
    GLOBAL_DELAY_SCHEDULE_PROCESSOR_LIMIT = 100;
    int old_cpu = GLOBAL_CPU_JOBS;

    int ret = Kernel_book_keeper(jobs, 0, 16, 0, &procList, &queueList);
    (void)ret;

    if (jobs[0].schedule_hardware != 2 || GLOBAL_CPU_JOBS != old_cpu + 1) {
        printf("FAIL: Kernel_book_keeper (NULL preScheduleList) did not reject deadline-missing job\n");
        return 1;
    }

    // Rejection inside the ALAP-set branch (lines 125-126)
    jobs[0].schedule_hardware = RTGS_HARDWARE_UNKNOWN;
    jobs[0].processor_req = 2;
    jobs[0].execution_time = 20;
    jobs[0].deadline = 15;
    GLOBAL_preScheduleList = make_pre_schedule_node(50, 10, 4, 0);
    old_cpu = GLOBAL_CPU_JOBS;

    ret = Kernel_book_keeper(jobs, 0, 16, 0, &procList, &queueList);
    (void)ret;
    free(GLOBAL_preScheduleList);
    GLOBAL_preScheduleList = NULL;

    if (jobs[0].schedule_hardware != 2 || GLOBAL_CPU_JOBS != old_cpu + 1) {
        printf("FAIL: Kernel_book_keeper (ALAP set) did not reject deadline-missing job\n");
        return 1;
    }

    printf("PASS: Kernel_book_keeper deadline rejection paths\n");
    return 0;
}
