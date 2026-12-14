/*
* RTGS-AEAP.c
*      Author: Kiriti Nagesh Gowda
*/

#include"RTGS.h"
#include<stdlib.h>

static void scheduled_list_free(scheduledResourceNode *head)
{
	while (head != NULL) {
		scheduledResourceNode *next = head->next;
		free(head);
		head = next;
	}
}
static scheduledResourceNode *scheduled_list_copy(scheduledResourceNode *head)
{
	scheduledResourceNode *newHead = NULL, *tail = NULL;
	while (head != NULL) {
		scheduledResourceNode *n = (scheduledResourceNode *)malloc(sizeof(scheduledResourceNode));
		if (n == NULL) {
			scheduled_list_free(newHead);
			return NULL;
		}
		*n = *head;
		n->next = NULL;
		// deep copy co-released job_next chain
		if (head->job_next != NULL) {
			scheduledResourceNode *jnHead = NULL, *jnTail = NULL;
			scheduledResourceNode *jn = head->job_next;
			while (jn != NULL) {
				scheduledResourceNode *jnCopy = (scheduledResourceNode *)malloc(sizeof(scheduledResourceNode));
				if (jnCopy == NULL) {
					scheduledResourceNode *cur = jnHead;
					while (cur != NULL) {
						scheduledResourceNode *next = cur->job_next;
						free(cur);
						cur = next;
					}
					scheduled_list_free(newHead);
					return NULL;
				}
				*jnCopy = *jn;
				jnCopy->next = NULL;
				jnCopy->job_next = NULL;
				if (jnHead == NULL) {
					jnHead = jnTail = jnCopy;
				} else {
					jnTail->job_next = jnCopy;
					jnTail = jnCopy;
				}
				jn = jn->job_next;
			}
			n->job_next = jnHead;
		} else {
			n->job_next = NULL;
		}
		if (newHead == NULL) {
			newHead = tail = n;
		} else {
			tail->next = n;
			tail = n;
		}
		head = head->next;
	}
	return newHead;
}


int AEAP
(
	jobAttributes *jobAttributesList,
	int jobNumber,
	int present_time,
	int processors_available,
	scheduledResourceNode **processorsAllocatedList,
	scheduledResourceNode **jobScheduledQueueList
)
{
	PROFILER_START(SRTG, AEAP)
	int localProcessors = processors_available;
	int job_release_time = -1;
	int scheduled = 0;
	scheduledResourceNode *simList = scheduled_list_copy(*processorsAllocatedList);
	if (simList == NULL && *processorsAllocatedList != NULL) {
		PROFILER_STOP(SRTG, AEAP)
		return processors_available;
	}
	scheduledResourceNode *localProcessorsAllocatedList = simList;
	genericBackupNode *processorsDistList = NULL;

	if (GLOBAL_preScheduleList == NULL)
	{
		while (localProcessorsAllocatedList != NULL)
		{
			if ((localProcessorsAllocatedList->processor_release_time + jobAttributesList[jobNumber].execution_time) > jobAttributesList[jobNumber].deadline)
			{
				jobAttributesList[jobNumber].schedule_hardware = RTGS_HARDWARE_CPU;
				jobAttributesList[jobNumber].rescheduled_execution = -1;
				jobAttributesList[jobNumber].completion_time = -1;
				jobAttributesList[jobNumber].scheduled_execution = -1;
				GLOBAL_CPU_JOBS++;
				if (GLOBAL_RTGS_DEBUG_MSG > 1) {
					printf("AEAP: The Job:%d Cannot be scheduled\n", jobNumber);
					printf("MODE 4 AEAP: Jobs REJECTED count --> %d\n", GLOBAL_CPU_JOBS);
				}
				break;
			}
			else
			{
				localProcessors = localProcessors + localProcessorsAllocatedList->processors_allocated;
				if (localProcessors >= jobAttributesList[jobNumber].processor_req)
				{
					localProcessorsAllocatedList->processors_allocated = localProcessors - jobAttributesList[jobNumber].processor_req;
					job_release_time = localProcessorsAllocatedList->processor_release_time;
					scheduled = 1;
					break;
				}
				else
				{
					localProcessorsAllocatedList->processors_allocated = 0;
				}
			}
			localProcessorsAllocatedList = localProcessorsAllocatedList->next;
		}
	}
	else
	{
		while (localProcessorsAllocatedList != NULL)
		{
			if ((localProcessorsAllocatedList->processor_release_time + jobAttributesList[jobNumber].execution_time) > jobAttributesList[jobNumber].deadline)
			{
				jobAttributesList[jobNumber].schedule_hardware = RTGS_HARDWARE_CPU;
				jobAttributesList[jobNumber].rescheduled_execution = -1;
				jobAttributesList[jobNumber].completion_time = -1;
				jobAttributesList[jobNumber].scheduled_execution = -1;
				GLOBAL_CPU_JOBS++;
				if (GLOBAL_RTGS_DEBUG_MSG > 1) {
					printf("AEAP: The Job:%d Cannot be scheduled\n", jobNumber);
					printf("MODE 4 AEAP: Jobs REJECTED count --> %d\n", GLOBAL_CPU_JOBS);
				}
				break;
			}
			else
			{
				localProcessors = localProcessors + localProcessorsAllocatedList->processors_allocated;
				if (localProcessors >= jobAttributesList[jobNumber].processor_req)
				{
					int availAlapProcessors = localProcessors - jobAttributesList[GLOBAL_preScheduleList->jobNumber].processor_req;
					int futureRelease = 0;
					if (GLOBAL_preScheduleList->next != NULL) {
						genericBackupNode *future_preScheduleList = GLOBAL_preScheduleList->next;
						futureRelease = future_preScheduleList->data;
					}
					// condition 1
					if (jobAttributesList[jobNumber].processor_req <= availAlapProcessors &&
						localProcessorsAllocatedList->processor_release_time <= GLOBAL_preScheduleList->data &&
						(futureRelease == 0 || (localProcessorsAllocatedList->processor_release_time + jobAttributesList[jobNumber].execution_time) <= futureRelease))
					{
						localProcessorsAllocatedList->processors_allocated = localProcessors - jobAttributesList[jobNumber].processor_req;
						job_release_time = localProcessorsAllocatedList->processor_release_time;
						scheduled = 1;
						break;
					}
					// condition 2
					else if (localProcessorsAllocatedList->processor_release_time + jobAttributesList[jobNumber].execution_time <= GLOBAL_preScheduleList->data)
					{
						localProcessorsAllocatedList->processors_allocated = localProcessors - jobAttributesList[jobNumber].processor_req;
						job_release_time = localProcessorsAllocatedList->processor_release_time;
						scheduled = 1;
						break;
					}
					else
					{
						if (GLOBAL_RTGS_DEBUG_MSG > 1) {
							printf("AEAP: AEAP with ALAP, Backup processors reloaded\n");
						}
						//TBD:: Schedule after AEAP Advanced NEEDED && AEAP_ALAP_IMPROVE_HERE
						scheduled_list_free(simList);
						processorsDistList = clean_list(processorsDistList);
						PROFILER_STOP(SRTG, AEAP)
						return AEAP_advanced(jobAttributesList, jobNumber, present_time,
							processors_available, processorsAllocatedList, jobScheduledQueueList);
					}
				}
				else
				{
					localProcessorsAllocatedList->processors_allocated = 0;
				}
			}
			localProcessorsAllocatedList = localProcessorsAllocatedList->next;
		}
	}

	if (scheduled && job_release_time >= 0)
	{
		int processorsInUse = jobAttributesList[jobNumber].processor_req;
		int processor_release_time = job_release_time + jobAttributesList[jobNumber].execution_time;
		int schedule_method = RTGS_SCHEDULE_METHOD_AEAP;

		jobAttributesList[jobNumber].schedule_hardware = RTGS_HARDWARE_GPU;
		jobAttributesList[jobNumber].rescheduled_execution = -1;
		jobAttributesList[jobNumber].scheduled_execution = job_release_time;
		jobAttributesList[jobNumber].completion_time = jobAttributesList[jobNumber].execution_time + job_release_time;
		GLOBAL_GPU_JOBS++;
		if (GLOBAL_RTGS_DEBUG_MSG > 1) {
			printf("AEAP: The Job:%d scheduled\n", jobNumber);
			printf("AEAP: Jobs ACCEPTED count --> %d\n", GLOBAL_GPU_JOBS);
		}
		scheduledResourceNode *oldList = *processorsAllocatedList;
		*processorsAllocatedList = simList;
		scheduled_list_free(oldList);
		queue_job_execution(processorsInUse, processor_release_time, present_time,
			schedule_method, jobNumber, processorsAllocatedList);
		job_queue_handler(processorsInUse, job_release_time, present_time,
			schedule_method, jobNumber, jobScheduledQueueList);
		processors_available = 0;
	}
	else
	{
		scheduled_list_free(simList);
	}

	processorsDistList = clean_list(processorsDistList);
	PROFILER_STOP(SRTG, AEAP)
	return processors_available;
}
