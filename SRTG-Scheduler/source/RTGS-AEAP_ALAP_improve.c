/*
* RTGS-AEAP_ALAP_improve.c
*      Author: Kiriti Nagesh Gowda
*
* AEAP/ALAP improved bias prediction:
*   When the regular book-keeper cannot schedule a job immediately, try to
*   back-fill it into a gap between the present time and future reservations.
*   The gap must have enough free GCUs for the entire execution time once all
*   overlapping reservations are accounted for.  If no such gap exists,
*   reject the job to the CPU.
*/

#include "RTGS.h"
#include <limits.h>

//! Return the start time of an AEAP-queued job if it releases inside [start,end).
static int queued_aeap_blocks(const scheduledResourceNode *queue, int start, int end)
{
	while (queue != NULL)
	{
		if (queue->schedule_method == RTGS_SCHEDULE_METHOD_AEAP &&
			queue->data >= start && queue->data < end)
		{
			return queue->data;
		}
		queue = queue->next;
	}
	return -1;
}

//! Compute the number of GCUs occupied by overlapping queued/running jobs and
//! ALAP reservations during [gap_start, gap_start+exec).  ALAP reservations
//! that have been split by ALAP_advanced are treated as occupying their full
//! requested GCUs before the split point and their reduced allocated GCUs
//! after it, so multi-gap back-fill never double-commits capacity.
static int gcus_used_in_interval(
	int gap_start,
	int exec,
	const scheduledResourceNode *queue,
	const scheduledResourceNode *running,
	const genericBackupNode *preschedule)
{
	int used = 0;
	while (queue != NULL)
	{
		int qs = queue->job_release_time;
		int qe = queue->processor_release_time;
		if (qs < gap_start + exec && qe > gap_start)
		{
			used += queue->processors_allocated;
		}
		queue = queue->next;
	}
	while (running != NULL)
	{
		int rs = running->data;
		int re = running->processor_release_time;
		if (rs < gap_start + exec && re > gap_start)
		{
			used += running->processors_allocated;
		}
		running = running->next;
	}
	while (preschedule != NULL)
	{
		if (preschedule->data < gap_start + exec && preschedule->processor_release_time > gap_start)
		{
			int reserved = preschedule->processors_requested > 0
				? preschedule->processors_requested
				: preschedule->processors_allocated;
			if (preschedule->split_time >= 0 && preschedule->split_time <= gap_start)
			{
				// Split occurs at or before the gap start; only the reduced
				// allocation is in effect for this interval.
				reserved = preschedule->processors_allocated;
			}
			else if (preschedule->split_time >= 0 && preschedule->split_time >= gap_start + exec)
			{
				// Split occurs after the gap; the full requested allocation holds
				// across the whole interval.
				reserved = preschedule->processors_requested > 0
					? preschedule->processors_requested
					: preschedule->processors_allocated;
			}
			else if (preschedule->split_time >= 0)
			{
				// Split occurs inside the candidate gap; the worst-case footprint
				// across the interval is the larger of the full and reduced counts.
				int reduced = preschedule->processors_allocated;
				reserved = (reserved > reduced) ? reserved : reduced;
			}
			used += reserved;
		}
		preschedule = preschedule->next;
	}
	return used;
}

int AEAP_ALAP_improve
(
	jobAttributes *jobAttributesList,
	int jobNumber,
	int present_time,
	int processors_available,
	scheduledResourceNode **processorsAllocatedList,
	scheduledResourceNode **jobScheduledQueueList
)
{
	PROFILER_START(SRTG, AEAP_ALAP_improve)

	if (GLOBAL_preScheduleList == NULL && (jobScheduledQueueList == NULL || *jobScheduledQueueList == NULL))
	{
		if (jobAttributesList[jobNumber].schedule_hardware != RTGS_HARDWARE_CPU) {
			jobAttributesList[jobNumber].schedule_hardware = RTGS_HARDWARE_CPU;
			jobAttributesList[jobNumber].rescheduled_execution = -1;
			jobAttributesList[jobNumber].completion_time = -1;
			jobAttributesList[jobNumber].scheduled_execution = -1;
			GLOBAL_CPU_JOBS++;
		}
		if (GLOBAL_RTGS_DEBUG_MSG > 1) {
			printf("AEAP_ALAP_improve: No future reservations to back-fill, Job-%d REJECTED\n", jobNumber);
			printf("AEAP_ALAP_improve: Jobs REJECTED count --> %d\n", GLOBAL_CPU_JOBS);
		}
		PROFILER_STOP(SRTG, AEAP_ALAP_improve)
		return processors_available;
	}

	int req = jobAttributesList[jobNumber].processor_req;
	int exec = jobAttributesList[jobNumber].execution_time;
	int deadline = jobAttributesList[jobNumber].deadline;
	int latest = jobAttributesList[jobNumber].latest_schedulable_time;

	// Enumerate candidate gaps.  The limiting events are the starts of future
	// ALAP reservations (GLOBAL_preScheduleList->data) and AEAP-queued dispatches
	// (jobScheduledQueueList->job_release_time).
	int events[64];
	int event_count = 0;
	if (event_count < 64) events[event_count++] = present_time;

	genericBackupNode *preschedule = GLOBAL_preScheduleList;
	while (preschedule != NULL && event_count < 64)
	{
		int times[2] = { preschedule->data, preschedule->split_time };
		for (int k = 0; k < 2; k++)
		{
			int t = times[k];
			if (t > present_time && t <= deadline)
			{
				int found = 0;
				for (int i = 0; i < event_count; i++)
				{
					if (events[i] == t) { found = 1; break; }
				}
				if (!found) events[event_count++] = t;
			}
		}
		preschedule = preschedule->next;
	}
	scheduledResourceNode *queue = (jobScheduledQueueList != NULL) ? *jobScheduledQueueList : NULL;
	while (queue != NULL && event_count < 64)
	{
		int t = queue->job_release_time;
		if (t > present_time && t <= deadline)
		{
			int found = 0;
			for (int i = 0; i < event_count; i++)
			{
				if (events[i] == t) { found = 1; break; }
			}
			if (!found) events[event_count++] = t;
		}
		queue = queue->next;
	}

	// Simple insertion sort of event times.
	for (int i = 1; i < event_count; i++)
	{
		int key = events[i];
		int j = i - 1;
		while (j >= 0 && events[j] > key)
		{
			events[j + 1] = events[j];
			j--;
		}
		events[j + 1] = key;
	}

	const scheduledResourceNode *queue_head = (jobScheduledQueueList != NULL) ? *jobScheduledQueueList : NULL;
	const scheduledResourceNode *run_head = (processorsAllocatedList != NULL) ? *processorsAllocatedList : NULL;

	int best_start = -1;
	int best_end = -1;
	for (int i = 0; i < event_count; i++)
	{
		int gap_start = events[i];
		int gap_end = (i + 1 < event_count) ? events[i + 1] : INT_MAX;
		if (gap_start < present_time) continue;
		// At the present time we must respect the accurate available-GCU count
		// maintained by Retrieve_processors. Future gaps are projected from the
		// queued/running reservations.
		if (gap_start == present_time && req > processors_available) continue;
		if (gap_start + exec > deadline) continue;
		if (gap_end != INT_MAX && gap_start + exec > gap_end) continue;
		if (latest > 0 && gap_start > latest) continue;

		int used = gcus_used_in_interval(gap_start, exec, queue_head, run_head, GLOBAL_preScheduleList);
		int free_gcus = GLOBAL_MAX_PROCESSORS - used;

		if (req <= free_gcus)
		{
			int blocked = queued_aeap_blocks(queue_head, gap_start, gap_start + exec);
			if (blocked < 0)
			{
				best_start = gap_start;
				best_end = (gap_end == INT_MAX) ? gap_start + exec : gap_end;
				break;
			}
		}
	}

	if (best_start >= 0)
	{
		int processor_release_time = best_start + exec;
		int processorsInUse = req;
		int schedule_method = RTGS_SCHEDULE_METHOD_AEAP;

		int wasCpu = (jobAttributesList[jobNumber].schedule_hardware == RTGS_HARDWARE_CPU);
		jobAttributesList[jobNumber].schedule_hardware = RTGS_HARDWARE_GPU;
		jobAttributesList[jobNumber].rescheduled_execution = -1;
		jobAttributesList[jobNumber].scheduled_execution = best_start;
		jobAttributesList[jobNumber].completion_time = processor_release_time;
		if (wasCpu) {
			GLOBAL_CPU_JOBS--;
		}
		GLOBAL_GPU_JOBS++;
		if (GLOBAL_RTGS_DEBUG_MSG > 1) {
			printf("AEAP_ALAP_improve: The Job:%d scheduled at time:%d, completes at:%d\n",
				jobNumber, best_start, processor_release_time);
			printf("AEAP_ALAP_improve: Jobs ACCEPTED count --> %d\n", GLOBAL_GPU_JOBS);
		}

		queue_job_execution(processorsInUse, processor_release_time, present_time,
			schedule_method, jobNumber, processorsAllocatedList);

		PROFILER_STOP(SRTG, AEAP_ALAP_improve)
		return processors_available - processorsInUse;
	}

	// No safe gap fits; reject to CPU.
	if (jobAttributesList[jobNumber].schedule_hardware != RTGS_HARDWARE_CPU) {
		jobAttributesList[jobNumber].schedule_hardware = RTGS_HARDWARE_CPU;
		jobAttributesList[jobNumber].rescheduled_execution = -1;
		jobAttributesList[jobNumber].completion_time = -1;
		jobAttributesList[jobNumber].scheduled_execution = -1;
		GLOBAL_CPU_JOBS++;
	}
	if (GLOBAL_RTGS_DEBUG_MSG > 1) {
		printf("AEAP_ALAP_improve: Job-%d will not fit in any gap, Job REJECTED\n", jobNumber);
		printf("AEAP_ALAP_improve: Jobs REJECTED count --> %d\n", GLOBAL_CPU_JOBS);
	}

	PROFILER_STOP(SRTG, AEAP_ALAP_improve)
	return processors_available;
}
