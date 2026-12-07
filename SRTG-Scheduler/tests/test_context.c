/*
 * test_context.c
 *
 * Unit tests for SchedulerContext and timeline introduced in Phase 2.
 */

#include "RTGS.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void)
{
	SchedulerContext *ctx = SchedulerContext_create(16, 60, 2);
	if (ctx == NULL) {
		printf("FAIL: SchedulerContext_create returned NULL\n");
		return 1;
	}
	if (ctx->max_processors != 16 || ctx->delay_limit != 60 || ctx->debug_level != 2) {
		printf("FAIL: SchedulerContext fields not initialized\n");
		return 1;
	}
	if (ctx->gpu_jobs_count != 0 || ctx->cpu_jobs_count != 0) {
		printf("FAIL: SchedulerContext counts not zeroed\n");
		return 1;
	}

	// Timeline free after creation
	if (timeline_free_at(ctx, 0) != 16) {
		printf("FAIL: timeline_free_at at time 0 expected 16, got %d\n", timeline_free_at(ctx, 0));
		return 1;
	}

	// Add a reservation and check free GCUs
	timeline_add_reservation(ctx, 5, 10, 4, 0);
	if (timeline_free_at(ctx, 5) != 12 || timeline_free_at(ctx, 9) != 12) {
		printf("FAIL: free GCUs inside reservation wrong\n");
		return 1;
	}
	if (timeline_free_at(ctx, 4) != 16 || timeline_free_at(ctx, 15) != 16) {
		printf("FAIL: free GCUs outside reservation wrong\n");
		return 1;
	}

	// Earliest fit (0..4 is free, so 5 GCUs fit at time 0)
	int fit = timeline_earliest_fit(ctx, 0, 50, 5, 5);
	if (fit != 0) {
		printf("FAIL: earliest fit expected 0, got %d\n", fit);
		return 1;
	}
	// Constrain earliest to inside a nearly-full reservation; should find 15
	timeline_add_reservation(ctx, 5, 10, 12, 2);
	fit = timeline_earliest_fit(ctx, 5, 50, 5, 5);
	if (fit != 15) {
		printf("FAIL: earliest fit (constrained) expected 15, got %d\n", fit);
		return 1;
	}
	timeline_remove_reservation(ctx, 5, 10, 12, 2);

	// Remove reservation
	timeline_remove_reservation(ctx, 5, 10, 4, 0);
	if (timeline_free_at(ctx, 5) != 16) {
		printf("FAIL: free GCUs after remove wrong\n");
		return 1;
	}

	// Reset
	ctx->gpu_jobs_count = 5;
	ctx->cpu_jobs_count = 3;
	timeline_add_reservation(ctx, 0, 5, 8, 1);
	SchedulerContext_reset(ctx);
	if (ctx->gpu_jobs_count != 0 || ctx->cpu_jobs_count != 0 || timeline_free_at(ctx, 0) != 16) {
		printf("FAIL: SchedulerContext_reset did not clear state\n");
		return 1;
	}

	// Running-job list
	runningJobNode *running = NULL;
	runningJobNode *rj1 = (runningJobNode *)malloc(sizeof(runningJobNode));
	rj1->job_number = 1; rj1->completion_time = 20; rj1->processors_allocated = 4; rj1->schedule_method = RTGS_SCHEDULE_METHOD_ALAP; rj1->next = NULL;
	runningJobNode *rj2 = (runningJobNode *)malloc(sizeof(runningJobNode));
	rj2->job_number = 2; rj2->completion_time = 10; rj2->processors_allocated = 2; rj2->schedule_method = RTGS_SCHEDULE_METHOD_AEAP; rj2->next = NULL;
	running = runningJobList_insert(running, rj1);
	running = runningJobList_insert(running, rj2);
	if (running->completion_time != 10 || running->next->completion_time != 20) {
		printf("FAIL: runningJobList not sorted by completion_time\n");
		return 1;
	}
	running = runningJobList_retrieve(running, 15);
	if (running == NULL || running->completion_time != 20) {
		printf("FAIL: runningJobList_retrieve removed wrong node\n");
		return 1;
	}
	runningJobList_free(running);

	// Dispatch queue
	dispatchQueueNode *queue = NULL;
	dispatchQueueNode *dq1 = (dispatchQueueNode *)malloc(sizeof(dispatchQueueNode));
	dq1->job_number = 1; dq1->scheduled_release_time = 30; dq1->processor_release_time = 40; dq1->processors_allocated = 4; dq1->schedule_method = RTGS_SCHEDULE_METHOD_ALAP; dq1->next = NULL;
	dispatchQueueNode *dq2 = (dispatchQueueNode *)malloc(sizeof(dispatchQueueNode));
	dq2->job_number = 2; dq2->scheduled_release_time = 15; dq2->processor_release_time = 25; dq2->processors_allocated = 2; dq2->schedule_method = RTGS_SCHEDULE_METHOD_AEAP; dq2->next = NULL;
	queue = dispatchQueue_insert(queue, dq1);
	queue = dispatchQueue_insert(queue, dq2);
	if (queue->scheduled_release_time != 15 || queue->next->scheduled_release_time != 30) {
		printf("FAIL: dispatchQueue not sorted by scheduled_release_time\n");
		return 1;
	}
	queue = dispatchQueue_dispatch(queue, 20);
	if (queue == NULL || queue->scheduled_release_time != 30) {
		printf("FAIL: dispatchQueue_dispatch removed wrong node\n");
		return 1;
	}
	dispatchQueue_free(queue);

	SchedulerContext_destroy(ctx);

	// ReservationToken assignment / revocation
	ctx = SchedulerContext_create(8, 50, 0);
	int token = ReservationToken_assign(ctx, 7, 0, 20, 5, 4);
	if (token != 0) {
		printf("FAIL: ReservationToken_assign expected 0, got %d\n", token);
		return 1;
	}
	if (timeline_free_at(ctx, 0) != 4) {
		printf("FAIL: free GCUs after token assignment wrong\n");
		return 1;
	}
	if (!ReservationToken_exists(ctx, 7, 2)) {
		printf("FAIL: ReservationToken_exists should report token at time 2\n");
		return 1;
	}
	if (ReservationToken_exists(ctx, 7, 6)) {
		printf("FAIL: ReservationToken_exists should not report token at time 6 (token is 0..4)\n");
		return 1;
	}
	ReservationToken_revoke(ctx, 7, token, 5, 4);
	if (timeline_free_at(ctx, 0) != 8) {
		printf("FAIL: free GCUs after token revoke wrong\n");
		return 1;
	}
	SchedulerContext_destroy(ctx);

	printf("PASS: SchedulerContext and timeline tests\n");
	return 0;
}
