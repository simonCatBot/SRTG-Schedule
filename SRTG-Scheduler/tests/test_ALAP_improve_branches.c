/*
 * test_ALAP_improve_branches.c
 *
 * Exercise ALAP_improve branches: bad entry (NULL preScheduleList) and
 * deadline-miss debug print paths.
 */

#include "RTGS.h"
#include <stdio.h>
#include <stdlib.h>

extern int ALAP_improve(
    jobAttributes *jobAttributesList,
    int jobNumber,
    int present_time,
    int processors_available,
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

static scheduledResourceNode *make_scheduled_node(int job_release_time, int processor_release_time, int processors_allocated, int jobNumber, int schedule_method)
{
    scheduledResourceNode *n = (scheduledResourceNode *)malloc(sizeof(scheduledResourceNode));
    n->job_release_time = job_release_time;
    n->processor_release_time = processor_release_time;
    n->processors_allocated = processors_allocated;
    n->jobNumber = jobNumber;
    n->data = processor_release_time;
    n->schedule_method = schedule_method;
    n->next = NULL;
    n->job_next = NULL;
    return n;
}

int main(void)
{
    jobAttributes jobs[1];
    scheduledResourceNode *procList = NULL;
    scheduledResourceNode *queueList = NULL;

    // Bad entry: NULL preScheduleList
    GLOBAL_preScheduleList = NULL;
    GLOBAL_RTGS_DEBUG_MSG = 0;
    int ret = ALAP_improve(jobs, 0, 0, 16, &procList, &queueList);
    if (ret != RTGS_FAILURE) {
        printf("FAIL: ALAP_improve did not reject bad entry\n");
        return 1;
    }

    // Deadline-miss debug path
    jobs[0].execution_time = 30;
    jobs[0].deadline = 20;
    GLOBAL_preScheduleList = make_pre_schedule_node(10, 40, 4, 0);
    queueList = make_scheduled_node(10, 40, 4, 0, RTGS_SCHEDULE_METHOD_ALAP);
    GLOBAL_RTGS_DEBUG_MSG = 3;
    ret = ALAP_improve(jobs, 0, 0, 16, &procList, &queueList);
    (void)ret;

    printf("PASS: ALAP_improve bad entry and deadline-miss branches\n");
    return 0;
}
