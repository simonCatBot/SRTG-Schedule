/*
 * RTGS-context.c
 *
 * Phase 2 data-structure refactor:
 *   - SchedulerContext replaces raw process globals.
 *   - Timeline/bucket array tracks reserved GCUs per time tick.
 *   - New runningJobNode / dispatchQueueNode list helpers.
 */

#include "RTGS.h"
#include <stdlib.h>
#include <string.h>

static int clamp(int value, int min, int max)
{
	if (value < min) return min;
	if (value > max) return max;
	return value;
}

SchedulerContext *SchedulerContext_create(int max_processors, int delay_limit, int debug_level)
{
	SchedulerContext *ctx = (SchedulerContext *)malloc(sizeof(SchedulerContext));
	if (ctx == NULL) return NULL;

	ctx->max_processors = clamp(max_processors, 1, MAX_GPU_PROCESSOR);
	ctx->delay_limit = clamp(delay_limit, 0, 100);
	ctx->gpu_jobs_count = 0;
	ctx->cpu_jobs_count = 0;
	ctx->debug_level = clamp(debug_level, 0, 3);
	ctx->rtgs_method = RTGS_METHOD_BASE;
	ctx->pre_schedule_list = NULL;
	ctx->timeline_size = MAX_RUN_TIME;
	ctx->timeline_used = (int *)calloc(ctx->timeline_size, sizeof(int));

	if (ctx->timeline_used == NULL) {
		free(ctx);
		return NULL;
	}
	return ctx;
}

void SchedulerContext_destroy(SchedulerContext *ctx)
{
	if (ctx == NULL) return;
	if (ctx->pre_schedule_list != NULL) {
		genericBackupNode *node = ctx->pre_schedule_list;
		while (node != NULL) {
			genericBackupNode *next = node->next;
			free(node);
			node = next;
		}
	}
	free(ctx->timeline_used);
	free(ctx);
}

void SchedulerContext_reset(SchedulerContext *ctx)
{
	if (ctx == NULL) return;
	ctx->gpu_jobs_count = 0;
	ctx->cpu_jobs_count = 0;
	if (ctx->timeline_used != NULL) {
		memset(ctx->timeline_used, 0, ctx->timeline_size * sizeof(int));
	}
}

void timeline_add_reservation(SchedulerContext *ctx, int start, int duration, int processors, int job_number)
{
	(void)job_number;
	if (ctx == NULL || ctx->timeline_used == NULL) return;
	if (start < 0 || duration <= 0 || processors <= 0) return;
	int end = start + duration;
	if (end > ctx->timeline_size) end = ctx->timeline_size;
	for (int t = start; t < end; ++t) {
		ctx->timeline_used[t] += processors;
	}
}

void timeline_remove_reservation(SchedulerContext *ctx, int start, int duration, int processors, int job_number)
{
	(void)job_number;
	if (ctx == NULL || ctx->timeline_used == NULL) return;
	if (start < 0 || duration <= 0 || processors <= 0) return;
	int end = start + duration;
	if (end > ctx->timeline_size) end = ctx->timeline_size;
	for (int t = start; t < end; ++t) {
		ctx->timeline_used[t] -= processors;
		if (ctx->timeline_used[t] < 0) ctx->timeline_used[t] = 0;
	}
}

int timeline_free_at(SchedulerContext *ctx, int time)
{
	if (ctx == NULL || ctx->timeline_used == NULL) return 0;
	if (time < 0 || time >= ctx->timeline_size) return 0;
	int free = ctx->max_processors - ctx->timeline_used[time];
	return free > 0 ? free : 0;
}

int timeline_earliest_fit(SchedulerContext *ctx, int earliest, int deadline, int duration, int processors)
{
	if (ctx == NULL || ctx->timeline_used == NULL) return -1;
	if (earliest < 0) earliest = 0;
	if (deadline > ctx->timeline_size) deadline = ctx->timeline_size;
	if (earliest + duration > deadline) return -1;

	for (int start = earliest; start + duration <= deadline; ++start) {
		int ok = 1;
		for (int t = start; t < start + duration; ++t) {
			if (ctx->timeline_used[t] + processors > ctx->max_processors) {
				ok = 0;
				break;
			}
		}
		if (ok) return start;
	}
	return -1;
}

int ReservationToken_assign(SchedulerContext *ctx, int job_number, int earliest, int deadline, int duration, int processors)
{
	int start = timeline_earliest_fit(ctx, earliest, deadline, duration, processors);
	if (start >= 0) {
		timeline_add_reservation(ctx, start, duration, processors, job_number);
	}
	return start;
}

void ReservationToken_revoke(SchedulerContext *ctx, int job_number, int start_time, int duration, int processors)
{
	timeline_remove_reservation(ctx, start_time, duration, processors, job_number);
}

int ReservationToken_exists(SchedulerContext *ctx, int job_number, int time)
{
	(void)job_number;
	return timeline_free_at(ctx, time) < ctx->max_processors;
}

runningJobNode *runningJobList_insert(runningJobNode *head, runningJobNode *node)
{
	if (node == NULL) return head;
	if (head == NULL || node->completion_time < head->completion_time) {
		node->next = head;
		return node;
	}
	runningJobNode *cur = head;
	while (cur->next != NULL && cur->next->completion_time <= node->completion_time) {
		cur = cur->next;
	}
	node->next = cur->next;
	cur->next = node;
	return head;
}

runningJobNode *runningJobList_retrieve(runningJobNode *head, int present_time)
{
	while (head != NULL && head->completion_time <= present_time) {
		runningJobNode *next = head->next;
		free(head);
		head = next;
	}
	return head;
}

void runningJobList_free(runningJobNode *head)
{
	while (head != NULL) {
		runningJobNode *next = head->next;
		free(head);
		head = next;
	}
}

dispatchQueueNode *dispatchQueue_insert(dispatchQueueNode *head, dispatchQueueNode *node)
{
	if (node == NULL) return head;
	if (head == NULL || node->scheduled_release_time < head->scheduled_release_time) {
		node->next = head;
		return node;
	}
	dispatchQueueNode *cur = head;
	while (cur->next != NULL && cur->next->scheduled_release_time <= node->scheduled_release_time) {
		cur = cur->next;
	}
	node->next = cur->next;
	cur->next = node;
	return head;
}

dispatchQueueNode *dispatchQueue_dispatch(dispatchQueueNode *head, int present_time)
{
	while (head != NULL && head->scheduled_release_time <= present_time) {
		dispatchQueueNode *next = head->next;
		free(head);
		head = next;
	}
	return head;
}

void dispatchQueue_free(dispatchQueueNode *head)
{
	while (head != NULL) {
		dispatchQueueNode *next = head->next;
		free(head);
		head = next;
	}
}
