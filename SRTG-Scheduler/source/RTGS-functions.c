/*
* RTGS-functions.c
*      Author: Kiriti Nagesh Gowda
*/

#include"RTGS.h"

/*******************************************************
 * Common book-keeper helpers (extracted to remove duplication across modes)
 *******************************************************/

int book_keeper_immediate_accept(jobAttributes *jobAttributesList, int jobNumber, int processors_available, int present_time, scheduledResourceNode **processorsAllocatedList, scheduledResourceNode **jobScheduledQueueList, const char *label)
{
	int processorsInUse = jobAttributesList[jobNumber].processor_req;
	int processor_release_time = jobAttributesList[jobNumber].execution_time + present_time;

	SchedulerContext *ctx = SchedulerContext_current();
	if (ctx != NULL) {
		timeline_add_reservation(ctx, present_time, jobAttributesList[jobNumber].execution_time, processorsInUse, jobNumber);
	}

	queue_job_execution(processorsInUse, processor_release_time, present_time,
		RTGS_SCHEDULE_METHOD_IMMEDIATE, jobNumber, processorsAllocatedList);

	jobAttributesList[jobNumber].schedule_hardware = 1;
	jobAttributesList[jobNumber].rescheduled_execution = -1;
	jobAttributesList[jobNumber].scheduled_execution = present_time;
	jobAttributesList[jobNumber].completion_time = jobAttributesList[jobNumber].execution_time + present_time;
	GLOBAL_GPU_JOBS++;
	if (GLOBAL_RTGS_DEBUG_MSG > 1) {
		printf("%s:: Jobs ACCEPTED count --> %d\n", label, GLOBAL_GPU_JOBS);
	}
	(void)jobScheduledQueueList;
	return processors_available - processorsInUse;
}

void book_keeper_reject_cpu(jobAttributes *jobAttributesList, int jobNumber, const char *label, const char *reason)
{
	jobAttributesList[jobNumber].schedule_hardware = 2;
	jobAttributesList[jobNumber].rescheduled_execution = -1;
	jobAttributesList[jobNumber].completion_time = -1;
	jobAttributesList[jobNumber].scheduled_execution = -1;
	GLOBAL_CPU_JOBS++;
	if (GLOBAL_RTGS_DEBUG_MSG > 1) {
		printf("%s:: Job-%d %s, Job REJECTED\n", label, jobNumber, reason);
		printf("%s:: Jobs REJECTED count --> %d\n", label, GLOBAL_CPU_JOBS);
	}
}

/* Book keeping Function, the core function of the scheduler in charge of assigning processors and allocating the future releases */
int RTGS_book_keeper
(
	jobAttributes* jobAttributesList,
	int jobNumber,
	int processors_available,
	int present_time,
	scheduledResourceNode **processorsAllocatedList,
	scheduledResourceNode **jobScheduledQueueList,
	const RTGS_ModeDispatch *dispatch
)
{
	PROFILER_START(SRTG, Kernel_book_keeper)
	int presentTime = present_time;
	const char *label = dispatch ? dispatch->label : "Book Keeper";

	if (GLOBAL_RTGS_DEBUG_MSG > 1) {
		printf("%s:: Job::%d --> processor_req:%d execution_time:%d, deadline:%d, latest_schedulable_time:%d\n",
			label, jobNumber, jobAttributesList[jobNumber].processor_req, jobAttributesList[jobNumber].execution_time,
			jobAttributesList[jobNumber].deadline, jobAttributesList[jobNumber].latest_schedulable_time);
	}

	// If processors available is greater than the required processors by the jobAttributesList
	if (jobAttributesList[jobNumber].processor_req <= processors_available)
	{
		if (GLOBAL_preScheduleList == NULL)
		{
			// Processors needed lesser than the ALAP limit
			if (jobAttributesList[jobNumber].processor_req < GLOBAL_DELAY_SCHEDULE_PROCESSOR_LIMIT)
			{
				if (jobAttributesList[jobNumber].execution_time + present_time <= jobAttributesList[jobNumber].deadline)
				{
					processors_available = book_keeper_immediate_accept(jobAttributesList, jobNumber, processors_available, present_time, processorsAllocatedList, jobScheduledQueueList, label);
				}
				else
				{
					book_keeper_reject_cpu(jobAttributesList, jobNumber, label, "will not complete before it's deadline");
				}
			}
			else
			{
				if (GLOBAL_RTGS_DEBUG_MSG > 1) {
					printf("%s:: Job:%d is compute intensive, sent for ALAP execution\n", label, jobNumber);
				}
				processors_available = dispatch->alap(jobAttributesList, jobNumber, present_time,
					processors_available, processorsAllocatedList, jobScheduledQueueList);
			}
		}
		else
		{
			int availAlapProcessors = processors_available - jobAttributesList[GLOBAL_preScheduleList->jobNumber].processor_req;
			int futureRelease = 0;
			if (GLOBAL_preScheduleList->next != NULL) {
				genericBackupNode *future_preScheduleList = GLOBAL_preScheduleList->next;
				futureRelease = future_preScheduleList->data;
			}
			// Processors needed lesser than the limit
			if (jobAttributesList[jobNumber].processor_req < GLOBAL_DELAY_SCHEDULE_PROCESSOR_LIMIT)
			{
				// Condition 1
				if (jobAttributesList[jobNumber].processor_req <= availAlapProcessors &&
					(futureRelease == 0 || (presentTime + jobAttributesList[jobNumber].execution_time) <= futureRelease))
				{
					if (GLOBAL_RTGS_DEBUG_MSG > 1) {
						printf("%s::  ALAP is set, Job:%d SATISFIED CONDITION 1\n", label, jobNumber);
					}
					if (jobAttributesList[jobNumber].execution_time + present_time <= jobAttributesList[jobNumber].deadline)
					{
						processors_available = book_keeper_immediate_accept(jobAttributesList, jobNumber, processors_available, present_time, processorsAllocatedList, jobScheduledQueueList, label);
					}
					else
					{
						book_keeper_reject_cpu(jobAttributesList, jobNumber, label, "will not complete before it's deadline");
					}
				}
				// Condition 2
				else if ((presentTime + jobAttributesList[jobNumber].execution_time) <= GLOBAL_preScheduleList->data)
				{
					if (GLOBAL_RTGS_DEBUG_MSG > 1) {
						printf("%s::  ALAP is set, Job:%d SATISFIED CONDITION 2\n", label, jobNumber);
					}
					if (jobAttributesList[jobNumber].execution_time + present_time <= jobAttributesList[jobNumber].deadline)
					{
						processors_available = book_keeper_immediate_accept(jobAttributesList, jobNumber, processors_available, present_time, processorsAllocatedList, jobScheduledQueueList, label);
					}
					else
					{
						book_keeper_reject_cpu(jobAttributesList, jobNumber, label, "will not complete before it's deadline");
					}
				}
				else {
					if (dispatch->fallback_policy == RTGS_FALLBACK_REJECT_CPU)
					{
						book_keeper_reject_cpu(jobAttributesList, jobNumber, label, "REJECTED ALAP job is set");
					}
					else if (dispatch->fallback_policy == RTGS_FALLBACK_AEAP_ADVANCED_ONLY)
					{
						processors_available = dispatch->aeap_advanced(jobAttributesList, jobNumber, present_time,
							processors_available, processorsAllocatedList, jobScheduledQueueList);
					}
					else
					{
						// ALAP Improve function
						processors_available = dispatch->improver(jobAttributesList, jobNumber, present_time,
							processors_available, processorsAllocatedList, jobScheduledQueueList);
						if (GLOBAL_preScheduleList == NULL) {
							processors_available = dispatch->aeap(jobAttributesList, jobNumber, present_time,
								processors_available, processorsAllocatedList, jobScheduledQueueList);
						}
						else {
							processors_available = dispatch->aeap_advanced(jobAttributesList, jobNumber, present_time,
								processors_available, processorsAllocatedList, jobScheduledQueueList);
						}
					}
				}
			}
			else
			{
				processors_available = dispatch->alap_advanced(jobAttributesList, jobNumber, present_time,
					processors_available, processorsAllocatedList, jobScheduledQueueList);
			}
		}
	}
	else {
		// Schedule the jobAttributesList to be released in a future time
		processors_available = dispatch->processors_unavailable(jobAttributesList, jobNumber, present_time,
			processors_available, processorsAllocatedList, jobScheduledQueueList);
		// Safety net: AEAP/ALAP paths may return without marking an unschedulable job as CPU
		// when no prior reservations exist (e.g. processor_req > maxProcessors).
		RTGS_FinalizeCpuJob(jobAttributesList, jobNumber, label);
	}
	PROFILER_STOP(SRTG, Kernel_book_keeper)
	return processors_available;
}

int Kernel_book_keeper
(
	jobAttributes* jobAttributesList,
	int jobNumber,
	int processors_available,
	int present_time,
	scheduledResourceNode **processorsAllocatedList,
	scheduledResourceNode **jobScheduledQueueList
)
{
	static const RTGS_ModeDispatch default_dispatch = {
		.alap = ALAP,
		.alap_advanced = ALAP_advanced,
		.aeap = AEAP,
		.aeap_advanced = AEAP_advanced,
		.processors_unavailable = Processors_unavailable,
		.improver = ALAP_improve,
		.fallback_policy = RTGS_FALLBACK_DEFAULT,
		.label = "Book Keeper"
	};
	return RTGS_book_keeper(jobAttributesList, jobNumber, processors_available, present_time,
		processorsAllocatedList, jobScheduledQueueList, &default_dispatch);
}

int Processors_unavailable
(
	jobAttributes *jobAttributesList,
	int jobNumber,
	int present_time,
	int processors_available,
	scheduledResourceNode ** processorsAllocatedList,
	scheduledResourceNode **jobScheduledQueueList
)
{
	PROFILER_START(SRTG, Processors_unavailable)
		if (jobAttributesList[jobNumber].processor_req < GLOBAL_DELAY_SCHEDULE_PROCESSOR_LIMIT)
		{
			if (GLOBAL_RTGS_DEBUG_MSG > 2) {
				printf("Processors unavailable:: Job:%d sent for AEAP execution\n", jobNumber);
			}
			processors_available = AEAP(jobAttributesList, jobNumber, present_time,
				processors_available, processorsAllocatedList, jobScheduledQueueList);
		}
		else if (jobAttributesList[jobNumber].processor_req >= GLOBAL_DELAY_SCHEDULE_PROCESSOR_LIMIT && GLOBAL_preScheduleList == NULL)
		{
			if (GLOBAL_RTGS_DEBUG_MSG > 2) {
				printf("Processors unavailable:: Job:%d sent for ALAP execution\n", jobNumber);
			}
			processors_available = ALAP(jobAttributesList, jobNumber, present_time,
				processors_available, processorsAllocatedList, jobScheduledQueueList);
		}
		else
		{
			if (GLOBAL_RTGS_DEBUG_MSG > 2) {
				printf("Processors unavailable:: Job:%d sent for ALAP Advanced execution\n", jobNumber);
			}
			processors_available = ALAP_advanced(jobAttributesList, jobNumber, present_time,
				processors_available, processorsAllocatedList, jobScheduledQueueList);
		}
	PROFILER_STOP(SRTG, Processors_unavailable)
		return processors_available;
}
