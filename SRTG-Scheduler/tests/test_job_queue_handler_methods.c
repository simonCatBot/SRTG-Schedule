/*
 * test_job_queue_handler_methods.c
 *
 * Verify that job_queue_handler accepts IMMEDIATE and ALAP_ADVANCED methods.
 */

#include "RTGS.h"
#include <stdio.h>

extern void job_queue_handler(
    int processorReleased,
    int job_release_time,
    int processor_release_time,
    int schedule_method,
    int jobNumber,
    scheduledResourceNode **jobScheduledQueueList);

static int count_nodes(scheduledResourceNode *head)
{
    int c = 0;
    while (head != NULL) {
        c++;
        head = head->next;
    }
    return c;
}

int main(void)
{
    scheduledResourceNode *list = NULL;

    job_queue_handler(4, 5, 15, RTGS_SCHEDULE_METHOD_IMMEDIATE, 1, &list);
    if (count_nodes(list) != 1) {
        printf("FAIL: IMMEDIATE method was not queued\n");
        return 1;
    }

    job_queue_handler(2, 10, 20, RTGS_SCHEDULE_METHOD_ALAP_ADVANCED, 2, &list);
    if (count_nodes(list) != 2) {
        printf("FAIL: ALAP_ADVANCED method was not queued\n");
        return 1;
    }

    printf("PASS: job_queue_handler handles IMMEDIATE and ALAP_ADVANCED\n");
    return 0;
}
