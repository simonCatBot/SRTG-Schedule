/*
* RTGS-ALAP_ALT.c
*      Author: Kiriti Nagesh Gowda
*/

#include"RTGS.h"

/* Phase 1 helpers for rollback of preScheduleList mutations (#13) */
int preScheduleList_count(genericBackupNode *head)
{
	int count = 0;
	while (head != NULL) {
		count++;
		head = head->next;
	}
	return count;
}

void preScheduleList_backup(genericBackupNode *head, int *backup, int max)
{
	int i = 0;
	while (head != NULL && i < max) {
		backup[i++] = head->processors_allocated;
		head = head->next;
	}
}

void preScheduleList_restore(genericBackupNode *head, const int *backup, int max)
{
	int i = 0;
	while (head != NULL && i < max) {
		head->processors_allocated = backup[i++];
		head = head->next;
	}
}

int alap_advanced_reject_job(
	int jobNumber,
	jobAttributes *jobAttributesList,
	int processors_available)
{
	jobAttributesList[jobNumber].schedule_hardware = RTGS_HARDWARE_CPU;
	jobAttributesList[jobNumber].rescheduled_execution = -1;
	jobAttributesList[jobNumber].completion_time = -1;
	jobAttributesList[jobNumber].scheduled_execution = -1;
	GLOBAL_CPU_JOBS++;
	if (GLOBAL_RTGS_DEBUG_MSG > 1) {
		printf("ALAP advanced: The Job:%d Cannot be scheduled\n", jobNumber);
		printf("ALAP advanced: Jobs REJECTED count --> %d\n", GLOBAL_CPU_JOBS);
	}
	return processors_available;
}

//! Mark existing preScheduleList reservations as split at split_time so that
//! gap-filling algorithms can account for the reduced allocation after the
//! split while still seeing the original GCU demand before it.
static void mark_split_reservations(int split_time)
{
	genericBackupNode *walk = GLOBAL_preScheduleList;
	while (walk != NULL) {
		if (walk->split_time == -1 && walk->processor_release_time > split_time) {
			walk->split_time = split_time;
		}
		walk = walk->next;
	}
}

int ALAP_advanced
(
	jobAttributes *jobAttributesList,
	int jobNumber,
	int present_time,
	int processors_available,
	scheduledResourceNode **processorsAllocatedList,
	scheduledResourceNode **jobScheduledQueueList
)
{
	PROFILER_START(SRTG, ALAP_advanced)
		if (GLOBAL_RTGS_DEBUG_MSG > 1) {
			printf("ALAP advanced: Job:%d is verified for ALAP advanced scheduling\n", jobNumber);
		}

	int localProcessors = 0, job_release_time = 0, processor_release_time = 0, processorsInUse = 0;
	processorsInUse = jobAttributesList[jobNumber].processor_req;
	processor_release_time = jobAttributesList[jobNumber].deadline;
	job_release_time = jobAttributesList[jobNumber].deadline - jobAttributesList[jobNumber].execution_time;
	int schedule_method = RTGS_SCHEDULE_METHOD_ALAP;

	scheduledResourceNode *localProcessorsAllocatedList = *processorsAllocatedList;
	genericBackupNode *lastALAPJobScheduled = GLOBAL_preScheduleList;
	int preScheduleList_originalCount = preScheduleList_count(GLOBAL_preScheduleList);
	int preScheduleList_allocBackup[MAX_JOBS];
	preScheduleList_backup(GLOBAL_preScheduleList, preScheduleList_allocBackup, MAX_JOBS);

	// fail case return
	if (present_time >= job_release_time) {
		jobAttributesList[jobNumber].schedule_hardware = RTGS_HARDWARE_CPU;
		jobAttributesList[jobNumber].rescheduled_execution = -1;
		jobAttributesList[jobNumber].completion_time = -1;
		jobAttributesList[jobNumber].scheduled_execution = -1;
		GLOBAL_CPU_JOBS++;
		if (GLOBAL_RTGS_DEBUG_MSG > 1) {
			printf("ALAP: The Job:%d Cannot be scheduled\n", jobNumber);
			printf("ALAP: Jobs REJECTED count --> %d\n", GLOBAL_CPU_JOBS);
		}
		return processors_available;
	}

	int processorsQueued = 0;
	int processorsQueuedRelease = 0;
	while (lastALAPJobScheduled != NULL) {
		processorsQueued += lastALAPJobScheduled->processors_allocated;
		if (processorsQueuedRelease < lastALAPJobScheduled->processor_release_time)
			processorsQueuedRelease = lastALAPJobScheduled->processor_release_time;
		if (processorsQueued >= jobAttributesList[jobNumber].processor_req)
			break;
		lastALAPJobScheduled = lastALAPJobScheduled->next;
	}
	lastALAPJobScheduled = GLOBAL_preScheduleList;

	int processorsRetrived = 0;
	int processorsReleaseTime = 0;
	while (localProcessorsAllocatedList != NULL) {
		processorsRetrived += localProcessorsAllocatedList->processors_allocated;
		if (processorsReleaseTime <localProcessorsAllocatedList->processor_release_time)
			processorsReleaseTime = localProcessorsAllocatedList->processor_release_time;
		if (processorsRetrived >= jobAttributesList[jobNumber].processor_req)
			break;
		localProcessorsAllocatedList = localProcessorsAllocatedList->next;
	}
	localProcessorsAllocatedList = *processorsAllocatedList;

	if ((processorsQueuedRelease + jobAttributesList[jobNumber].execution_time) <= jobAttributesList[jobNumber].deadline &&
		(processorsReleaseTime + jobAttributesList[jobNumber].execution_time) <= jobAttributesList[jobNumber].deadline)
	{
		// condition 3
		if (processors_available >= jobAttributesList[jobNumber].processor_req)
		{
			processorsQueued = 0;
			while (lastALAPJobScheduled != NULL) {
				processorsQueued += lastALAPJobScheduled->processors_allocated;
				if (processorsQueued >= jobAttributesList[jobNumber].processor_req) {
					lastALAPJobScheduled->processors_allocated = processorsQueued - jobAttributesList[jobNumber].processor_req;
					break;
				}
				else {
					lastALAPJobScheduled->processors_allocated = 0;
				}
				lastALAPJobScheduled = lastALAPJobScheduled->next;
			}
			lastALAPJobScheduled = GLOBAL_preScheduleList;
			mark_split_reservations(job_release_time);

			jobAttributesList[jobNumber].schedule_hardware = RTGS_HARDWARE_GPU;
			jobAttributesList[jobNumber].rescheduled_execution = -1;
			jobAttributesList[jobNumber].scheduled_execution = job_release_time;
			jobAttributesList[jobNumber].completion_time = jobAttributesList[jobNumber].execution_time + job_release_time;
			GLOBAL_GPU_JOBS++;
			if (GLOBAL_RTGS_DEBUG_MSG > 1) {
				printf("ALAP advanced: Condition 3 pass, The Job:%d scheduled\n", jobNumber);
				printf("ALAP advanced: Condition 3 pass, Jobs ACCEPTED count --> %d\n", GLOBAL_GPU_JOBS);
			}
			GLOBAL_preScheduleList = insert_preScheduledJob_list(GLOBAL_preScheduleList, job_release_time, processor_release_time,
				processorsInUse, jobNumber);
			if (preScheduleList_count(GLOBAL_preScheduleList) == preScheduleList_originalCount) {
				preScheduleList_restore(GLOBAL_preScheduleList, preScheduleList_allocBackup, MAX_JOBS);
				return alap_advanced_reject_job(jobNumber, jobAttributesList, processors_available);
			}
			job_queue_handler(processorsInUse, job_release_time, processor_release_time,
				schedule_method, jobNumber, jobScheduledQueueList);
			return processors_available;
		}
		// condition 4
		else if (processorsQueued >= jobAttributesList[jobNumber].processor_req)
		{
			processorsQueued = 0;
			while (lastALAPJobScheduled != NULL) {
				processorsQueued += lastALAPJobScheduled->processors_allocated;
				if (processorsQueued >= jobAttributesList[jobNumber].processor_req) {
					lastALAPJobScheduled->processors_allocated = processorsQueued - jobAttributesList[jobNumber].processor_req;
					break;
				}
				else {
					lastALAPJobScheduled->processors_allocated = 0;
				}
				lastALAPJobScheduled = lastALAPJobScheduled->next;
			}
			lastALAPJobScheduled = GLOBAL_preScheduleList;
			mark_split_reservations(job_release_time);

			jobAttributesList[jobNumber].schedule_hardware = RTGS_HARDWARE_GPU;
			jobAttributesList[jobNumber].rescheduled_execution = -1;
			jobAttributesList[jobNumber].scheduled_execution = job_release_time;
			jobAttributesList[jobNumber].completion_time = jobAttributesList[jobNumber].execution_time + job_release_time;
			GLOBAL_GPU_JOBS++;
			if (GLOBAL_RTGS_DEBUG_MSG > 1) {
				printf("ALAP advanced: Condition 4 pass, The Job:%d scheduled\n", jobNumber);
				printf("ALAP advanced: Condition 4 pass, Jobs ACCEPTED count --> %d\n", GLOBAL_GPU_JOBS);
			}
			GLOBAL_preScheduleList = insert_preScheduledJob_list(GLOBAL_preScheduleList, job_release_time, processor_release_time,
				processorsInUse, jobNumber);
			if (preScheduleList_count(GLOBAL_preScheduleList) == preScheduleList_originalCount) {
				preScheduleList_restore(GLOBAL_preScheduleList, preScheduleList_allocBackup, MAX_JOBS);
				return alap_advanced_reject_job(jobNumber, jobAttributesList, processors_available);
			}
			job_queue_handler(processorsInUse, job_release_time, processor_release_time,
				schedule_method, jobNumber, jobScheduledQueueList);
			return processors_available;
		}
		else
		{
			localProcessors = GLOBAL_MAX_PROCESSORS;
			if (jobAttributesList[jobNumber].processor_req <= localProcessors)
			{
				processorsQueued = 0;
				while (lastALAPJobScheduled != NULL) {
					processorsQueued += lastALAPJobScheduled->processors_allocated;
					if (processorsQueued >= jobAttributesList[jobNumber].processor_req) {
						lastALAPJobScheduled->processors_allocated = processorsQueued - jobAttributesList[jobNumber].processor_req;
						break;
					}
					else {
						lastALAPJobScheduled->processors_allocated = 0;
					}
					lastALAPJobScheduled = lastALAPJobScheduled->next;
				}
				lastALAPJobScheduled = GLOBAL_preScheduleList;
				mark_split_reservations(job_release_time);

				jobAttributesList[jobNumber].schedule_hardware = RTGS_HARDWARE_GPU;
				jobAttributesList[jobNumber].rescheduled_execution = -1;
				jobAttributesList[jobNumber].scheduled_execution = job_release_time;
				jobAttributesList[jobNumber].completion_time = jobAttributesList[jobNumber].execution_time + job_release_time;
				GLOBAL_GPU_JOBS++;
				if (GLOBAL_RTGS_DEBUG_MSG > 1) {
					printf("ALAP advanced: Condition 4 b pass, The Job:%d scheduled\n", jobNumber);
					printf("ALAP advanced: Condition 4 b pass, Jobs ACCEPTED count --> %d\n", GLOBAL_GPU_JOBS);
				}
				GLOBAL_preScheduleList = insert_preScheduledJob_list(GLOBAL_preScheduleList, job_release_time, processor_release_time,
					processorsInUse, jobNumber);
				if (preScheduleList_count(GLOBAL_preScheduleList) == preScheduleList_originalCount) {
					preScheduleList_restore(GLOBAL_preScheduleList, preScheduleList_allocBackup, MAX_JOBS);
					return alap_advanced_reject_job(jobNumber, jobAttributesList, processors_available);
				}
				job_queue_handler(processorsInUse, job_release_time, processor_release_time,
					schedule_method, jobNumber, jobScheduledQueueList);
				return processors_available;
			}
		}
	}
	else
	{
		jobAttributesList[jobNumber].schedule_hardware = RTGS_HARDWARE_CPU;
		jobAttributesList[jobNumber].rescheduled_execution = -1;
		jobAttributesList[jobNumber].completion_time = -1;
		jobAttributesList[jobNumber].scheduled_execution = -1;
		GLOBAL_CPU_JOBS++;
		if (GLOBAL_RTGS_DEBUG_MSG > 1) {
			printf("ALAP advanced: The Job:%d Cannot be scheduled\n", jobNumber);
			printf("ALAP advanced: Jobs REJECTED count --> %d\n", GLOBAL_CPU_JOBS);
		}
	}
	PROFILER_STOP(SRTG, ALAP_advanced)
	return processors_available;

}
