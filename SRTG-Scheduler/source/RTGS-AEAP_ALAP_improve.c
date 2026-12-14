/*
* RTGS-AEAP_ALAP_improve.c
*      Author: Kiriti Nagesh Gowda
*
* AEAP/ALAP improved bias prediction:
*   When the regular book-keeper cannot schedule a job immediately, try to
*   back-fill it into the gap before the first future reservation.  The gap
*   uses the currently available GCUs (accounting for running jobs).  If no
*   such gap exists, reject the job to the CPU.
*/

#include "RTGS.h"
#include <limits.h>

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

	// Try to back-fill into the gap before the first future reservation.
	// The limiting event is the earliest of:
	//   - the first ALAP reservation (GLOBAL_preScheduleList->data)
	//   - the first AEAP-queued dispatch (jobScheduledQueueList->job_release_time)
	int gap_start = present_time;
	int gap_end = INT_MAX;
	if (GLOBAL_preScheduleList != NULL)
	{
		gap_end = GLOBAL_preScheduleList->data;
	}
	if (jobScheduledQueueList != NULL && *jobScheduledQueueList != NULL)
	{
		scheduledResourceNode *queue = *jobScheduledQueueList;
		if (queue->job_release_time < gap_end)
		{
			gap_end = queue->job_release_time;
		}
	}

	if (gap_start + exec <= gap_end && gap_start + exec <= deadline && req <= processors_available)
	{
		int processor_release_time = gap_start + exec;
		int processorsInUse = req;
		int schedule_method = RTGS_SCHEDULE_METHOD_AEAP;

		int wasCpu = (jobAttributesList[jobNumber].schedule_hardware == RTGS_HARDWARE_CPU);
		jobAttributesList[jobNumber].schedule_hardware = RTGS_HARDWARE_GPU;
		jobAttributesList[jobNumber].rescheduled_execution = -1;
		jobAttributesList[jobNumber].scheduled_execution = gap_start;
		jobAttributesList[jobNumber].completion_time = processor_release_time;
		if (wasCpu) {
			GLOBAL_CPU_JOBS--;
		}
		GLOBAL_GPU_JOBS++;
		if (GLOBAL_RTGS_DEBUG_MSG > 1) {
			printf("AEAP_ALAP_improve: The Job:%d scheduled at time:%d, completes at:%d\n",
				jobNumber, gap_start, processor_release_time);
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
