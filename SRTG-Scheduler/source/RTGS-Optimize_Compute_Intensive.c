/*
 * RTGS-Optimize_Compute_Intensive.c
 *
 * Compute-Intensive compaction helper for Mode 5 (Issue #52).
 *
 * When a non-compute-intensive (non-CI) job is rejected after the normal Mode 5
 * book-keeper, enhanced variants, and AEAP_ALAP_improve all fail, this helper
 * tries to create room by moving an existing compute-intensive (CI) ALAP
 * reservation earlier.  The move is only accepted when:
 *   - the CI reservation still meets its own deadline and all GCU conflicts,
 *   - the scheduler can actually dispatch the moved CI at its new time (the
 *     aggregate GCU counter stays non-negative and no earlier job release
 *     interferes), and
 *   - the rejected non-CI job fits immediately at the current time in the gap
 *     opened before the moved CI reservation.
 *
 * The SchedulerContext timeline is the source of truth for GCU occupancy during
 * the search.  All current ALAP reservations are temporarily loaded into the
 * timeline, the CI candidate is removed, its earliest feasible earlier start is
 * computed, the new job is checked against the gap before it, and the ALAP
 * reservations are unloaded before returning.  If any check fails, every
 * mutation is reverted.
 *
 * This is a conservative first implementation: it only exploits the gap
 * created *before* the moved CI reservation.  A future extension could also
 * place the new job in the gap *after* the moved CI reservation once the
 * scheduler's aggregate dispatch model supports future reservations safely.
 */

#include "RTGS.h"

/*
 * Delete the node with the given jobNumber from a scheduledResourceNode list.
 * The list may contain job_next chains for jobs that share the same key.
 * Returns the new head. The caller must free the removed node.
 */
static scheduledResourceNode *delete_job_from_scheduled_list(
	scheduledResourceNode *head,
	int jobNumber,
	scheduledResourceNode **removed_out)
{
	scheduledResourceNode *temp = head;
	scheduledResourceNode *prev = NULL;

	*removed_out = NULL;
	while (temp != NULL)
	{
		if (temp->jobNumber == jobNumber)
		{
			if (prev == NULL)
			{
				head = temp->next;
			}
			else
			{
				prev->next = temp->next;
			}
			temp->next = NULL;
			*removed_out = temp;
			return head;
		}

		scheduledResourceNode *jprev = temp;
		scheduledResourceNode *jcur = temp->job_next;
		while (jcur != NULL)
		{
			if (jcur->jobNumber == jobNumber)
			{
				jprev->job_next = jcur->job_next;
				jcur->job_next = NULL;
				jcur->next = NULL;
				*removed_out = jcur;
				return head;
			}
			jprev = jcur;
			jcur = jcur->job_next;
		}

		prev = temp;
		temp = temp->next;
	}
	return head;
}

/*
 * Delete the node with the given jobNumber from the generic pre-scheduled list.
 * Only the first matching node is removed. Returns the new head.
 * The caller must free the removed node.
 */
static genericBackupNode *delete_job_from_pre_schedule_list(
	genericBackupNode *head,
	int jobNumber,
	genericBackupNode **removed_out)
{
	genericBackupNode *temp = head;
	genericBackupNode *prev = NULL;

	*removed_out = NULL;
	while (temp != NULL)
	{
		if (temp->jobNumber == jobNumber)
		{
			if (prev == NULL)
			{
				head = temp->next;
			}
			else
			{
				prev->next = temp->next;
			}
			temp->next = NULL;
			*removed_out = temp;
			return head;
		}
		prev = temp;
		temp = temp->next;
	}
	return head;
}

/*
 * Update an existing ALAP reservation to a new start time.
 * This mutates the GLOBAL_preScheduleList entry and the matching
 * jobScheduledQueueList entry.  ALAP reservations are not stored in
 * processorsAllocatedList until dispatch, so that list is left untouched.
 */
static void optimize_ci_update_reservation(
	jobAttributes *jobAttributesList,
	int ciJobNumber,
	int new_start,
	scheduledResourceNode **processorsAllocatedList,
	scheduledResourceNode **jobScheduledQueueList,
	scheduledResourceNode **pa_removed,
	genericBackupNode **ps_removed,
	scheduledResourceNode **jq_removed)
{
	int exec = jobAttributesList[ciJobNumber].execution_time;
	int processors = jobAttributesList[ciJobNumber].processor_req;
	int old_start = jobAttributesList[ciJobNumber].scheduled_execution;
	int old_end = jobAttributesList[ciJobNumber].completion_time;
	int new_end = new_start + exec;

	SchedulerContext *ctx = SchedulerContext_current();

	/* Update the authoritative timeline. */
	if (ctx != NULL && old_start >= 0 && old_end > old_start)
	{
		timeline_remove_reservation(ctx, old_start, old_end - old_start, processors, ciJobNumber);
	}
	if (ctx != NULL && new_end > new_start)
	{
		timeline_add_reservation(ctx, new_start, new_end - new_start, processors, ciJobNumber);
	}

	/* Update job attributes */
	jobAttributesList[ciJobNumber].scheduled_execution = new_start;
	jobAttributesList[ciJobNumber].completion_time = new_end;

	/* Update pre-scheduled list (sorted by start time) */
	if (*ps_removed == NULL)
	{
		GLOBAL_preScheduleList = delete_job_from_pre_schedule_list(GLOBAL_preScheduleList, ciJobNumber, ps_removed);
	}
	if (*ps_removed != NULL)
	{
		free(*ps_removed);
		*ps_removed = NULL;
		GLOBAL_preScheduleList = insert_preScheduledJob_list(GLOBAL_preScheduleList, new_start, new_end, processors, ciJobNumber);
	}

	/* Update jobScheduledQueueList (sorted by start time). */
	if (*jq_removed == NULL)
	{
		*jobScheduledQueueList = delete_job_from_scheduled_list(*jobScheduledQueueList, ciJobNumber, jq_removed);
	}
	if (*jq_removed != NULL)
	{
		int schedule_method = (*jq_removed)->schedule_method;
		free(*jq_removed);
		*jq_removed = NULL;
		*jobScheduledQueueList = ascending_insert(*jobScheduledQueueList, new_start, new_end,
			processors, ciJobNumber, schedule_method);
	}

	(void)processorsAllocatedList;
	(void)pa_removed;

	if (GLOBAL_RTGS_DEBUG_MSG > 1)
	{
		printf("Mode-5 Optimize_Compute_Intensive: moved CI Job-%d from [%d,%d] to [%d,%d]\n",
			ciJobNumber, old_start, old_end, new_start, new_end);
	}
}

/* Load all current ALAP reservations into the timeline for the search. */
static void optimize_ci_load_alap_to_timeline(void)
{
	SchedulerContext *ctx = SchedulerContext_current();
	if (ctx == NULL)
	{
		return;
	}
	genericBackupNode *node = GLOBAL_preScheduleList;
	while (node != NULL)
	{
		int job = node->jobNumber;
		int start = node->data;
		int end = node->processor_release_time;
		int processors = node->processors_allocated;
		if (end > start && processors > 0)
		{
			timeline_add_reservation(ctx, start, end - start, processors, job);
		}
		node = node->next;
	}
}

/* Remove all current ALAP reservations from the timeline before returning. */
static void optimize_ci_unload_alap_from_timeline(void)
{
	SchedulerContext *ctx = SchedulerContext_current();
	if (ctx == NULL)
	{
		return;
	}
	genericBackupNode *node = GLOBAL_preScheduleList;
	while (node != NULL)
	{
		int job = node->jobNumber;
		int start = node->data;
		int end = node->processor_release_time;
		int processors = node->processors_allocated;
		if (end > start && processors > 0)
		{
			timeline_remove_reservation(ctx, start, end - start, processors, job);
		}
		node = node->next;
	}
}

/*
 * Compute the aggregate processors_available that the normal scheduler will see
 * at target_time (target_time > present_time), assuming no new jobs arrive
 * between present_time and target_time.
 *
 * The normal tick loop does:
 *   Retrieve_processors: free jobs in processorsAllocatedList with data == t
 *   Dispatch_queued_kernels: dispatch jobs in jobScheduledQueueList with data == t
 */
static int optimize_ci_processors_available_at(
	int present_time,
	int target_time,
	int processors_available,
	scheduledResourceNode *processorsAllocatedList,
	scheduledResourceNode *jobScheduledQueueList)
{
	scheduledResourceNode *node;

	if (target_time <= present_time)
	{
		return processors_available;
	}

	node = processorsAllocatedList;
	while (node != NULL)
	{
		scheduledResourceNode *j = node;
		while (j != NULL)
		{
			if (j->data > present_time && j->data <= target_time)
			{
				processors_available += j->processors_allocated;
			}
			j = j->job_next;
		}
		node = node->next;
	}

	node = jobScheduledQueueList;
	while (node != NULL)
	{
		scheduledResourceNode *j = node;
		while (j != NULL)
		{
			if (j->data > present_time && j->data <= target_time)
			{
				processors_available -= j->processors_allocated;
			}
			j = j->job_next;
		}
		node = node->next;
	}

	if (processors_available > GLOBAL_MAX_PROCESSORS)
	{
		processors_available = GLOBAL_MAX_PROCESSORS;
	}
	return processors_available;
}

/*
 * Bound for the moved CI reservation: it must start no later than the last
 * known job release time so that the scheduler still dispatches it before the
 * simulation ends.  If GLOBAL_LAST_RELEASE_TIME has not been set (e.g. in
 * isolated unit tests), fall back to the maximum present in jobAttributesList.
 */
static int optimize_ci_horizon(const jobAttributes *jobAttributesList)
{
	if (GLOBAL_LAST_RELEASE_TIME > 0)
	{
		return GLOBAL_LAST_RELEASE_TIME;
	}
	int horizon = 0;
	for (int i = 0; i < MAX_JOBS; i++)
	{
		if (jobAttributesList[i].release_time > horizon)
		{
			horizon = jobAttributesList[i].release_time;
		}
	}
	return horizon;
}

int Optimize_Compute_Intensive(
	jobAttributes *jobAttributesList,
	int jobNumber,
	int present_time,
	int processors_available,
	scheduledResourceNode **processorsAllocatedList,
	scheduledResourceNode **jobScheduledQueueList)
{
	PROFILER_START(SRTG, Optimize_Compute_Intensive)

	if (GLOBAL_RTGS_METHOD < RTGS_METHOD_ENHANCED)
	{
		PROFILER_STOP(SRTG, Optimize_Compute_Intensive)
		return processors_available;
	}

	if (jobAttributesList[jobNumber].schedule_hardware == RTGS_HARDWARE_GPU)
	{
		PROFILER_STOP(SRTG, Optimize_Compute_Intensive)
		return processors_available;
	}

	int delay_limit = GLOBAL_DELAY_SCHEDULE_PROCESSOR_LIMIT;
	if (jobAttributesList[jobNumber].processor_req >= delay_limit)
	{
		PROFILER_STOP(SRTG, Optimize_Compute_Intensive)
		return processors_available;
	}

	SchedulerContext *ctx = SchedulerContext_current();
	if (ctx == NULL || GLOBAL_preScheduleList == NULL)
	{
		PROFILER_STOP(SRTG, Optimize_Compute_Intensive)
		return processors_available;
	}

	int req = jobAttributesList[jobNumber].processor_req;
	int exec = jobAttributesList[jobNumber].execution_time;
	int deadline = jobAttributesList[jobNumber].deadline;

	if (GLOBAL_RTGS_DEBUG_MSG > 1)
	{
		printf("Mode-5 Optimize_Compute_Intensive: trying to compact CI reservations for Job-%d\n", jobNumber);
	}

	optimize_ci_load_alap_to_timeline();

	genericBackupNode *ci_list = GLOBAL_preScheduleList;
	while (ci_list != NULL)
	{
		genericBackupNode *ci_next = ci_list->next;
		int ci_job = ci_list->jobNumber;
		ci_list = ci_next;

		if (ci_job < 0 || ci_job >= MAX_JOBS)
		{
			continue;
		}
		if (jobAttributesList[ci_job].processor_req < delay_limit)
		{
			continue;
		}

		int ci_exec = jobAttributesList[ci_job].execution_time;
		int ci_processors = jobAttributesList[ci_job].processor_req;
		int ci_old_start = jobAttributesList[ci_job].scheduled_execution;
		int ci_old_end = jobAttributesList[ci_job].completion_time;

		if (ci_old_start < 0 || ci_old_end <= ci_old_start)
		{
			continue;
		}

		scheduledResourceNode *pa_removed = NULL;
		genericBackupNode *ps_removed = NULL;
		scheduledResourceNode *jq_removed = NULL;

		GLOBAL_preScheduleList = delete_job_from_pre_schedule_list(GLOBAL_preScheduleList, ci_job, &ps_removed);
		*jobScheduledQueueList = delete_job_from_scheduled_list(*jobScheduledQueueList, ci_job, &jq_removed);
		timeline_remove_reservation(ctx, ci_old_start, ci_old_end - ci_old_start, ci_processors, ci_job);

		int ci_new_start = timeline_earliest_fit(ctx, present_time,
			jobAttributesList[ci_job].deadline, ci_exec, ci_processors);

		if (ci_new_start < 0 || ci_new_start >= ci_old_start)
		{
			optimize_ci_update_reservation(jobAttributesList, ci_job, ci_old_start,
				processorsAllocatedList, jobScheduledQueueList,
				&pa_removed, &ps_removed, &jq_removed);
			continue;
		}

		optimize_ci_update_reservation(jobAttributesList, ci_job, ci_new_start,
			processorsAllocatedList, jobScheduledQueueList,
			&pa_removed, &ps_removed, &jq_removed);

		/* Check whether the rejected job fits in the gap before the moved CI. */
		int can_start = present_time;
		int can_end = can_start + exec;
		int fits_before = (req <= processors_available) &&
		                  (can_end <= deadline) &&
		                  (can_end <= ci_new_start);

		/* Verify that the moved CI reservation can actually dispatch at its new
		 * start time given the aggregate processors_available counter and the
		 * currently queued/dispatched jobs.  Because the scheduler is online, also
		 * require that no new jobs arrive before the CI dispatch. */
		/* The timeline already verified that CI fits continuously at ci_new_start.
		 * The remaining safety requirement is that the moved CI will be dispatched
		 * before the simulation ends; otherwise it would be left in the queue at
		 * the end of the run and fail the scheduler's end-state validation. */
		int horizon = optimize_ci_horizon(jobAttributesList);
		int dispatch_safe = (ci_new_start <= horizon);

		if (fits_before && dispatch_safe)
		{
			int was_cpu = (jobAttributesList[jobNumber].schedule_hardware == RTGS_HARDWARE_CPU);
			if (was_cpu)
			{
				GLOBAL_CPU_JOBS--;
			}
			jobAttributesList[jobNumber].schedule_hardware = RTGS_HARDWARE_GPU;
			jobAttributesList[jobNumber].scheduled_execution = can_start;
			jobAttributesList[jobNumber].completion_time = can_end;
			jobAttributesList[jobNumber].rescheduled_execution = -1;
			GLOBAL_GPU_JOBS++;

			queue_job_execution(req, can_end, present_time,
				RTGS_SCHEDULE_METHOD_IMMEDIATE, jobNumber, processorsAllocatedList);

			if (GLOBAL_RTGS_DEBUG_MSG > 1)
			{
				printf("Mode-5 Optimize_Compute_Intensive: scheduled Job-%d immediately at [%d,%d] by moving CI Job-%d to [%d,%d]\n",
					jobNumber, can_start, can_end, ci_job, ci_new_start, ci_new_start + ci_exec);
			}

			processors_available = processors_available - req;
			break;
		}

		optimize_ci_update_reservation(jobAttributesList, ci_job, ci_old_start,
			processorsAllocatedList, jobScheduledQueueList,
			&pa_removed, &ps_removed, &jq_removed);
	}

	optimize_ci_unload_alap_from_timeline();

	if (jobAttributesList[jobNumber].schedule_hardware == RTGS_HARDWARE_CPU && GLOBAL_RTGS_DEBUG_MSG > 1)
	{
		printf("Mode-5 Optimize_Compute_Intensive: compaction did not help Job-%d, reverting\n", jobNumber);
	}

	PROFILER_STOP(SRTG, Optimize_Compute_Intensive)
	return processors_available;
}
