/*
 * RTGS-Optimize_Compute_Intensive.c
 *      Author: Kiriti Nagesh Gowda
 *
 * Mode 5 "Optimize Compute Intensive" implementation.
 *
 * Paper reference (Section V-E, Algorithm 6):
 *   "Mode 5 expands on mode 4 by looking for time gaps in between
 *    compute-intensive jobs. It evaluates if an incoming non-compute-intensive
 *    job can be reliably scheduled in between compute-intensive jobs. If not,
 *    it moves the compute-intensive jobs up in the smart queue to close the
 *    time gaps (function, Optimize Compute Intensive). This would allow jobs
 *    to complete execution sooner and allow the scheduler to schedule other
 *    jobs at the end of the smart queue."
 *
 * Implementation strategy:
 *   The optimizer is invoked in Mode 5 only after the normal book-keeper and
 *   the AEAP_ALAP_improve back-filler have failed to schedule a
 *   non-compute-intensive job.
 *
 *   It attempts to create room for the new job by moving one existing
 *   compute-intensive (ALAP) reservation earlier in time. A reservation can be
 *   moved earlier only if:
 *     1. it still meets its own deadline (new_start + exec_time <= deadline),
 *     2. it does not start before present_time,
 *     3. enough GCUs are continuously available for its full execution time,
 *        taking into account all currently scheduled reservations (including
 *        future ALAP reservations, because the SchedulerContext timeline is
 *        now authoritative),
 *     4. the move creates a feasible slot for the new non-CI job.
 *
 *   The SchedulerContext timeline is the source of truth for GCU occupancy.
 *   Future ALAP reservations are added to the timeline when they are scheduled
 *   (see RTGS-queue_handler.c) and remain there until completion or explicit
 *   cancellation. Therefore the optimizer can query the timeline directly
 *   without loading/unloading reservations.
 *
 *   This first implementation only exploits the gap created *before* the moved
 *   CI reservation (the new job runs immediately at present_time). A more
 *   aggressive version could also schedule the new job in the gap created
 *   *after* the moved CI reservation (because it now finishes earlier).
 */

#include "RTGS.h"

/*
 * Internal helpers
 */

/* Delete the node with the given jobNumber from a scheduledResourceNode list.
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

		/* Search the job_next chain attached to this time node. */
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

/* Delete the node with the given jobNumber from the generic pre-scheduled list.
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

/* Update an existing ALAP reservation to a new start time.
 * This mutates the GLOBAL_preScheduleList entry and the matching
 * jobScheduledQueueList entry. ALAP reservations are not stored in
 * processorsAllocatedList until dispatch, so that list is left untouched.
 *
 * The SchedulerContext timeline is also updated directly: the old interval
 * is removed and the new interval is added. The removed_out parameters must
 * point to the previously extracted nodes for the CI job, or NULL if the
 * caller has not extracted them yet.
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

	/* Update jobScheduledQueueList (sorted by start time).
	 * ALAP jobs live here until dispatch. */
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

	/* processorsAllocatedList is for dispatched jobs only; leave it alone. */
	(void)processorsAllocatedList;
	(void)pa_removed;

	if (GLOBAL_RTGS_DEBUG_MSG > 1)
	{
		printf("Optimize CI: Moved CI Job-%d from [%d,%d] to [%d,%d]\n",
			ciJobNumber, old_start, old_end, new_start, new_end);
	}
}

/* Load all current ALAP reservations into the timeline so that
 * timeline_earliest_fit sees the true GCU occupancy. */
static void optimize_ci_load_alap_to_timeline(jobAttributes *jobAttributesList)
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
		if (job >= 0 && job < MAX_JOBS)
		{
			int start = node->data;
			int end = node->processor_release_time;
			int processors = node->processors_allocated;
			if (end > start && processors > 0)
			{
				timeline_add_reservation(ctx, start, end - start, processors, job);
			}
		}
		node = node->next;
	}
	(void)jobAttributesList;
}

/* Remove all current ALAP reservations from the timeline.
 * Call this before returning to the normal scheduler flow. */
static void optimize_ci_unload_alap_from_timeline(jobAttributes *jobAttributesList)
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
		if (job >= 0 && job < MAX_JOBS)
		{
			int start = node->data;
			int end = node->processor_release_time;
			int processors = node->processors_allocated;
			if (end > start && processors > 0)
			{
				timeline_remove_reservation(ctx, start, end - start, processors, job);
			}
		}
		node = node->next;
	}
	(void)jobAttributesList;
}

/* Compute the aggregate processors_available that the normal scheduler will
 * see at target_time (target_time > present_time), assuming no new jobs arrive
 * between present_time and target_time.
 *
 * The normal tick loop does:
 *   Retrieve_processors: free jobs in processorsAllocatedList with data == t
 *   Dispatch_queued_kernels: dispatch jobs in jobScheduledQueueList with data == t
 *
 * So starting from processors_available at present_time, we add GCUs of jobs
 * completing in (present_time, target_time] and subtract GCUs of jobs dispatching
 * in (present_time, target_time].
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

	/* Free completed jobs. */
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

	/* Dispatch queued jobs. */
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

/* Find the earliest job release time strictly greater than present_time.
 * Returns MAX_RUN_TIME if no future releases are known. */
static int optimize_ci_next_release_time(jobAttributes *jobAttributesList, int present_time)
{
	int next = MAX_RUN_TIME;
	for (int i = 0; i < MAX_JOBS; i++)
	{
		if (jobAttributesList[i].release_time > present_time && jobAttributesList[i].release_time < next)
		{
			next = jobAttributesList[i].release_time;
		}
	}
	return next;
}

/*
 * Main entry point for the Mode 5 Optimize Compute Intensive heuristic.
 */
int optimize_compute_intensive(
	jobAttributes *jobAttributesList,
	int jobNumber,
	int present_time,
	int processors_available,
	scheduledResourceNode **processorsAllocatedList,
	scheduledResourceNode **jobScheduledQueueList)
{
	PROFILER_START(SRTG, optimize_compute_intensive)

	/* Only run for jobs that are still eligible and non-compute-intensive. */
	if (jobAttributesList[jobNumber].schedule_hardware == RTGS_HARDWARE_GPU)
	{
		PROFILER_STOP(SRTG, optimize_compute_intensive)
		return processors_available;
	}

	int delay_limit = GLOBAL_DELAY_SCHEDULE_PROCESSOR_LIMIT;
	if (jobAttributesList[jobNumber].processor_req >= delay_limit)
	{
		/* Compute-intensive jobs are handled by the normal ALAP path. */
		PROFILER_STOP(SRTG, optimize_compute_intensive)
		return processors_available;
	}

	SchedulerContext *ctx = SchedulerContext_current();
	if (ctx == NULL || GLOBAL_preScheduleList == NULL)
	{
		PROFILER_STOP(SRTG, optimize_compute_intensive)
		return processors_available;
	}

	int req = jobAttributesList[jobNumber].processor_req;
	int exec = jobAttributesList[jobNumber].execution_time;
	int deadline = jobAttributesList[jobNumber].deadline;

	/* Make the timeline reflect all ALAP reservations during the search. */
	optimize_ci_load_alap_to_timeline(jobAttributesList);

	genericBackupNode *ci_list = GLOBAL_preScheduleList;
	while (ci_list != NULL)
	{
		int ci_job = ci_list->jobNumber;
		ci_list = ci_list->next;

		if (ci_job < 0 || ci_job >= MAX_JOBS)
		{
			continue;
		}
		if (jobAttributesList[ci_job].processor_req < delay_limit)
		{
			/* Only move compute-intensive reservations. */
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

		/* Remove the CI reservation from the timeline and linked lists. */
		scheduledResourceNode *pa_removed = NULL;
		genericBackupNode *ps_removed = NULL;
		scheduledResourceNode *jq_removed = NULL;

		GLOBAL_preScheduleList = delete_job_from_pre_schedule_list(GLOBAL_preScheduleList, ci_job, &ps_removed);
		*jobScheduledQueueList = delete_job_from_scheduled_list(*jobScheduledQueueList, ci_job, &jq_removed);

		if (ctx != NULL)
		{
			timeline_remove_reservation(ctx, ci_old_start, ci_old_end - ci_old_start, ci_processors, ci_job);
		}

		/* Find the earliest feasible start for the CI job now that it is out. */
		int ci_new_start = timeline_earliest_fit(ctx, present_time,
			jobAttributesList[ci_job].deadline, ci_exec, ci_processors);

		if (ci_new_start < 0 || ci_new_start >= ci_old_start)
		{
			/* Cannot move earlier. Restore and continue. */
			optimize_ci_update_reservation(jobAttributesList, ci_job, ci_old_start,
				processorsAllocatedList, jobScheduledQueueList,
				&pa_removed, &ps_removed, &jq_removed);
			continue;
		}

		/* Tentatively place the CI job at the earlier start. */
		optimize_ci_update_reservation(jobAttributesList, ci_job, ci_new_start,
			processorsAllocatedList, jobScheduledQueueList,
			&pa_removed, &ps_removed, &jq_removed);

		/* Check if the new non-CI job fits immediately before the moved CI job. */
		int can_start = present_time;
		int can_end = can_start + exec;
		int fits_before = (req <= processors_available) &&
		                  (can_end <= deadline) &&
		                  (can_end <= ci_new_start);

		/* Verify that the moved CI reservation can actually dispatch at its new
		 * start time given the aggregate processors_available counter and the
		 * currently queued/dispatched jobs. Because the scheduler is online, also
		 * require that no new jobs arrive before the CI dispatch. */
		int next_release = optimize_ci_next_release_time(jobAttributesList, present_time);
		int expected_free_at_dispatch = optimize_ci_processors_available_at(present_time, ci_new_start,
			processors_available, *processorsAllocatedList, *jobScheduledQueueList);
		int dispatch_safe = (ci_new_start <= next_release) && (expected_free_at_dispatch >= 0);

		if (fits_before && dispatch_safe)
		{
			/* Commit: schedule the new job immediately. */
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
				printf("Optimize CI: New Job-%d scheduled immediately at [%d,%d]\n",
					jobNumber, can_start, can_end);
			}

			processors_available = processors_available - req;
			break;
		}

		/* Does not help. Restore the CI reservation to its original position. */
		optimize_ci_update_reservation(jobAttributesList, ci_job, ci_old_start,
			processorsAllocatedList, jobScheduledQueueList,
			&pa_removed, &ps_removed, &jq_removed);
	}

	/* Unload ALAP reservations from the timeline before returning.
	 * The new non-CI job, if scheduled, is an immediate job and stays in the
	 * timeline via queue_job_execution. */
	optimize_ci_unload_alap_from_timeline(jobAttributesList);

	PROFILER_STOP(SRTG, optimize_compute_intensive)
	return processors_available;
}
