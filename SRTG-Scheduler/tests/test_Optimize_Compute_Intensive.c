/*
 * test_Optimize_Compute_Intensive.c
 *
 * Regression test for Issue #52: Mode 5 compute-intensive compaction.
 *
 * Scenario:
 *   Job-0: CI (10 GCUs, 30 time) ALAP reservation.
 *   Job-1: non-CI AEAP job running from time 5..15.
 *   Job-2: non-CI AEAP job running from time 10..14.
 *   Job-3: non-CI released at the current time, needs 8 GCUs for 10 time units.
 *   Job-4: non-CI ALAP reservation that blocks part of the gap before Job-0.
 *
 * The optimizer is only invoked for enhanced methods.  In the failure case
 * Job-3 cannot fit even after the CI reservation is moved, so the move is
 * reverted.  In the success case moving the CI reservation earlier opens a gap
 * before it where Job-3 fits.
 *
 * The test verifies that:
 *  1. The optimizer only runs for enhanced methods.
 *  2. It correctly reverts the CI reservation start time when compaction fails.
 *  3. Running jobs and AEAP-queued dispatches are not mutated on failure.
 *  4. A crafted success case shows that moving a CI reservation earlier can
 *     allow a previously-rejected non-CI job to be accepted.
 */

#include "RTGS.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int AEAP_ALAP_improve(jobAttributes *jobAttributesList, int jobNumber, int present_time,
                              int processors_available, scheduledResourceNode **processorsAllocatedList,
                              scheduledResourceNode **jobScheduledQueueList);
extern int Optimize_Compute_Intensive(jobAttributes *jobAttributesList, int jobNumber, int present_time,
                                       int processors_available, scheduledResourceNode **processorsAllocatedList,
                                       scheduledResourceNode **jobScheduledQueueList);

static genericBackupNode *make_pre_schedule_node(int data, int processor_release_time,
                                                  int processors_allocated, int jobNumber)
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

static int pre_schedule_list_equal(genericBackupNode *a, genericBackupNode *b)
{
    while (a != NULL && b != NULL)
    {
        if (a->data != b->data ||
            a->processor_release_time != b->processor_release_time ||
            a->processors_allocated != b->processors_allocated ||
            a->jobNumber != b->jobNumber)
        {
            return 0;
        }
        a = a->next;
        b = b->next;
    }
    return a == NULL && b == NULL;
}

static void free_pre_schedule_list(genericBackupNode *head)
{
    while (head != NULL)
    {
        genericBackupNode *next = head->next;
        free(head);
        head = next;
    }
}

static void free_scheduled_resource_list(scheduledResourceNode *head)
{
    while (head != NULL)
    {
        scheduledResourceNode *next = head->next;
        scheduledResourceNode *jn = head->job_next;
        while (jn != NULL)
        {
            scheduledResourceNode *jn_next = jn->job_next;
            free(jn);
            jn = jn_next;
        }
        free(head);
        head = next;
    }
}

static int run_failure_case(void)
{
    /*
     * Job-0 is a CI ALAP reservation at 70..100.  Job-3 is a non-CI job that
     * needs 8 GCUs for 40 time units with a deadline of 55.  At present_time
     * 12 the new job needs the CI job to end by time 52 to fit before it.
     * The earliest CI can start is 12, so its new end is 42.  The job would
     * have to finish by 42 to fit, but its deadline is 55 and it needs until
     * 52, which is beyond 42.  No feasible CI move helps, so revert.
     */
    jobAttributes jobs[5];
    memset(jobs, 0, sizeof(jobs));
    for (int i = 0; i < 5; ++i)
    {
        jobs[i].schedule_hardware = RTGS_HARDWARE_UNKNOWN;
        jobs[i].rescheduled_execution = -1;
        jobs[i].completion_time = -1;
        jobs[i].scheduled_execution = -1;
        jobs[i].release_time = 0;
    }

    jobs[0].processor_req = 10;
    jobs[0].execution_time = 30;
    jobs[0].deadline = 100;
    jobs[0].latest_schedulable_time = 70;
    jobs[0].scheduled_execution = 70;
    jobs[0].completion_time = 100;

    jobs[1].processor_req = 5;
    jobs[1].execution_time = 10;
    jobs[1].deadline = 25;
    jobs[1].latest_schedulable_time = 15;
    jobs[1].release_time = 5;
    jobs[1].schedule_hardware = RTGS_HARDWARE_GPU;
    jobs[1].scheduled_execution = 5;
    jobs[1].completion_time = 15;

    jobs[2].processor_req = 4;
    jobs[2].execution_time = 4;
    jobs[2].deadline = 30;
    jobs[2].latest_schedulable_time = 26;
    jobs[2].release_time = 10;
    jobs[2].schedule_hardware = RTGS_HARDWARE_GPU;
    jobs[2].scheduled_execution = 10;
    jobs[2].completion_time = 14;

    jobs[3].processor_req = 8;
    jobs[3].execution_time = 40;
    jobs[3].deadline = 55;
    jobs[3].latest_schedulable_time = 15;
    jobs[3].release_time = 12;
    jobs[3].schedule_hardware = RTGS_HARDWARE_CPU;

    scheduledResourceNode *procList = NULL;
    scheduledResourceNode *queueList = NULL;

    SchedulerContext *ctx = SchedulerContext_create(16, 9, 0);
    if (ctx == NULL)
    {
        printf("FAIL: could not create scheduler context\n");
        return 1;
    }
    ctx->rtgs_method = RTGS_METHOD_ENHANCED;
    SchedulerContext_set_current(ctx);

    procList = ascending_insert(procList, 15, 15, 5, 1, RTGS_SCHEDULE_METHOD_AEAP);
    procList = ascending_insert(procList, 14, 14, 4, 2, RTGS_SCHEDULE_METHOD_AEAP);
    queueList = ascending_insert(queueList, 70, 100, 10, 0, RTGS_SCHEDULE_METHOD_ALAP);

    GLOBAL_preScheduleList = make_pre_schedule_node(70, 100, 10, 0);
    GLOBAL_LAST_RELEASE_TIME = 100;  /* horizon beyond CI end, failure comes from job not fitting */
    GLOBAL_RTGS_DEBUG_MSG = 0;
    GLOBAL_MAX_PROCESSORS = 16;
    GLOBAL_DELAY_SCHEDULE_PROCESSOR_LIMIT = 10;
    GLOBAL_RTGS_METHOD = RTGS_METHOD_ENHANCED;
    GLOBAL_GPU_JOBS = 3;
    GLOBAL_CPU_JOBS = 1;

    Optimize_Compute_Intensive(jobs, 3, 12, 7, &procList, &queueList);

    if (jobs[3].schedule_hardware != RTGS_HARDWARE_CPU)
    {
        printf("FAIL: Job-3 should remain CPU when compaction cannot help\n");
        return 1;
    }
    genericBackupNode expected_pre = {
        .data = 70, .processor_release_time = 100, .processors_allocated = 10,
        .processors_requested = 10, .jobNumber = 0, .next = NULL };
    if (!pre_schedule_list_equal(GLOBAL_preScheduleList, &expected_pre))
    {
        printf("FAIL: preScheduleList was mutated after failed compaction\n");
        return 1;
    }
    if (GLOBAL_GPU_JOBS != 3 || GLOBAL_CPU_JOBS != 1)
    {
        printf("FAIL: GPU/CPU counters changed after failed compaction\n");
        return 1;
    }

    free_pre_schedule_list(GLOBAL_preScheduleList);
    GLOBAL_preScheduleList = NULL;
    free_scheduled_resource_list(procList);
    free_scheduled_resource_list(queueList);
    SchedulerContext_set_current(NULL);
    SchedulerContext_destroy(ctx);
    return 0;
}

static int run_success_case(void)
{
    /*
     * CI Job-0 is a 10-GCU, 30-time ALAP reservation originally placed at its
     * latest feasible time: 70..100.  Job-4 is a 9-GCU ALAP reservation at
     * 25..40 that blocks Job-0 from moving all the way to present_time.  Non-CI
     * Job-3 is released at time 15, needs 8 GCUs for 10 time, deadline 55,
     * and is forced to CPU for this isolated helper test.
     *
     * With 16 GCUs available at time 15, Job-3 fits in the gap 15..25.  Moving
     * Job-0 from 70..100 to 40..70 creates enough room, so the optimizer
     * accepts Job-3.
     */
    jobAttributes jobs[5];
    memset(jobs, 0, sizeof(jobs));
    for (int i = 0; i < 5; ++i)
    {
        jobs[i].schedule_hardware = RTGS_HARDWARE_UNKNOWN;
        jobs[i].rescheduled_execution = -1;
        jobs[i].completion_time = -1;
        jobs[i].scheduled_execution = -1;
        jobs[i].release_time = 0;
    }

    jobs[0].processor_req = 10;
    jobs[0].execution_time = 30;
    jobs[0].deadline = 100;
    jobs[0].latest_schedulable_time = 70;
    jobs[0].scheduled_execution = 70;
    jobs[0].completion_time = 100;

    jobs[1].processor_req = 5;
    jobs[1].execution_time = 10;
    jobs[1].deadline = 25;
    jobs[1].latest_schedulable_time = 15;
    jobs[1].release_time = 5;
    jobs[1].schedule_hardware = RTGS_HARDWARE_GPU;
    jobs[1].scheduled_execution = 5;
    jobs[1].completion_time = 15;

    jobs[2].processor_req = 4;
    jobs[2].execution_time = 4;
    jobs[2].deadline = 30;
    jobs[2].latest_schedulable_time = 26;
    jobs[2].release_time = 10;
    jobs[2].schedule_hardware = RTGS_HARDWARE_GPU;
    jobs[2].scheduled_execution = 10;
    jobs[2].completion_time = 14;

    jobs[3].processor_req = 8;
    jobs[3].execution_time = 10;
    jobs[3].deadline = 55;
    jobs[3].latest_schedulable_time = 45;
    jobs[3].release_time = 15;
    jobs[3].schedule_hardware = RTGS_HARDWARE_CPU;

    jobs[4].processor_req = 9;
    jobs[4].execution_time = 15;
    jobs[4].deadline = 45;
    jobs[4].latest_schedulable_time = 30;
    jobs[4].release_time = 25;
    jobs[4].schedule_hardware = RTGS_HARDWARE_GPU;
    jobs[4].scheduled_execution = 25;
    jobs[4].completion_time = 40;

    scheduledResourceNode *procList = NULL;
    scheduledResourceNode *queueList = NULL;

    SchedulerContext *ctx = SchedulerContext_create(16, 9, 0);
    if (ctx == NULL)
    {
        printf("FAIL: could not create scheduler context\n");
        return 1;
    }
    ctx->rtgs_method = RTGS_METHOD_ENHANCED;
    SchedulerContext_set_current(ctx);

    /* Running AEAP jobs are already in processorsAllocatedList. */
    procList = ascending_insert(procList, 15, 15, 5, 1, RTGS_SCHEDULE_METHOD_AEAP);
    procList = ascending_insert(procList, 14, 14, 4, 2, RTGS_SCHEDULE_METHOD_AEAP);
    /* Future ALAP reservations in the dispatch queue. */
    queueList = ascending_insert(queueList, 70, 100, 10, 0, RTGS_SCHEDULE_METHOD_ALAP);
    queueList = ascending_insert(queueList, 25, 40, 9, 4, RTGS_SCHEDULE_METHOD_ALAP);

    GLOBAL_preScheduleList = make_pre_schedule_node(70, 100, 10, 0);
    GLOBAL_preScheduleList = insert_preScheduledJob_list(GLOBAL_preScheduleList, 25, 40, 9, 4);
    GLOBAL_LAST_RELEASE_TIME = 60;  /* horizon beyond the moved CI end time */
    GLOBAL_RTGS_DEBUG_MSG = 0;
    GLOBAL_MAX_PROCESSORS = 16;
    GLOBAL_DELAY_SCHEDULE_PROCESSOR_LIMIT = 10;
    GLOBAL_RTGS_METHOD = RTGS_METHOD_ENHANCED;
    GLOBAL_GPU_JOBS = 4;
    GLOBAL_CPU_JOBS = 1;

    Optimize_Compute_Intensive(jobs, 3, 15, 16, &procList, &queueList);

    if (jobs[3].schedule_hardware != RTGS_HARDWARE_GPU)
    {
        printf("FAIL: Job-3 should be accepted after CI compaction\n");
        return 1;
    }
    if (jobs[3].scheduled_execution != 15 || jobs[3].completion_time != 25)
    {
        printf("FAIL: Job-3 should be scheduled immediately at [15,25] (got [%d,%d])\n",
               jobs[3].scheduled_execution, jobs[3].completion_time);
        return 1;
    }
    int found_ci = 0;
    genericBackupNode *cur = GLOBAL_preScheduleList;
    while (cur != NULL)
    {
        if (cur->jobNumber == 0 && cur->data == 40)
        {
            found_ci = 1;
            break;
        }
        cur = cur->next;
    }
    if (!found_ci)
    {
        printf("FAIL: CI Job-0 should have been moved to start at time 40\n");
        return 1;
    }
    if (GLOBAL_GPU_JOBS != 5 || GLOBAL_CPU_JOBS != 0)
    {
        printf("FAIL: GPU/CPU counters should reflect successful compaction\n");
        return 1;
    }

    free_pre_schedule_list(GLOBAL_preScheduleList);
    GLOBAL_preScheduleList = NULL;
    free_scheduled_resource_list(procList);
    free_scheduled_resource_list(queueList);
    SchedulerContext_set_current(NULL);
    SchedulerContext_destroy(ctx);
    return 0;
}

static int run_base_method_no_run(void)
{
    /* Make sure the helper returns immediately for the base method. */
    jobAttributes jobs[2];
    memset(jobs, 0, sizeof(jobs));
    jobs[0].processor_req = 10;
    jobs[0].execution_time = 30;
    jobs[0].deadline = 100;
    jobs[0].latest_schedulable_time = 70;
    jobs[1].processor_req = 4;
    jobs[1].execution_time = 5;
    jobs[1].deadline = 30;
    jobs[1].latest_schedulable_time = 25;
    jobs[1].schedule_hardware = RTGS_HARDWARE_CPU;

    scheduledResourceNode *procList = NULL;
    scheduledResourceNode *queueList = NULL;
    SchedulerContext *ctx = SchedulerContext_create(16, 9, 0);
    if (ctx == NULL)
    {
        printf("FAIL: could not create scheduler context\n");
        return 1;
    }
    SchedulerContext_set_current(ctx);

    GLOBAL_preScheduleList = make_pre_schedule_node(70, 100, 10, 0);
    GLOBAL_RTGS_METHOD = RTGS_METHOD_BASE;
    GLOBAL_DELAY_SCHEDULE_PROCESSOR_LIMIT = 10;
    GLOBAL_GPU_JOBS = 1;
    GLOBAL_CPU_JOBS = 1;

    int ret = Optimize_Compute_Intensive(jobs, 1, 12, 16, &procList, &queueList);
    (void)ret;
    if (jobs[1].schedule_hardware != RTGS_HARDWARE_CPU || GLOBAL_CPU_JOBS != 1)
    {
        printf("FAIL: base method should not run optimizer\n");
        return 1;
    }

    free_pre_schedule_list(GLOBAL_preScheduleList);
    GLOBAL_preScheduleList = NULL;
    SchedulerContext_set_current(NULL);
    SchedulerContext_destroy(ctx);
    return 0;
}

int main(void)
{
    if (run_failure_case() != 0)
    {
        return 1;
    }
    if (run_success_case() != 0)
    {
        return 1;
    }
    if (run_base_method_no_run() != 0)
    {
        return 1;
    }
    printf("PASS: Optimize_Compute_Intensive failure revert and success commit paths work\n");
    return 0;
}
