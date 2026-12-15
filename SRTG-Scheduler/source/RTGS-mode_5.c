/*
 * RTG-mode_5.c
 *      Author: Kiriti Nagesh Gowda
 */
#include "RTGS.h"

/***********************************************************************************************************
MODE 5 Helper FUNCTIONS
**********************************************************************************************************/
static void mode_5_decrement_cpu_job_count(jobAttributes *jobAttributesList, int jobNumber)
{
	if (jobAttributesList[jobNumber].schedule_hardware == RTGS_HARDWARE_CPU)
	{
		GLOBAL_CPU_JOBS--;
	}
}

static const RTGS_ModeDispatch mode_5_dispatch = {
	.alap = ALAP,
	.alap_advanced = ALAP_advanced,
	.aeap = AEAP,
	.aeap_advanced = AEAP_advanced,
	.processors_unavailable = Processors_unavailable,
	.improver = ALAP_improve,
	.fallback_policy = RTGS_FALLBACK_DEFAULT,
	.label = "Mode-5 Book Keeper"
};

static int Mode_5_book_keeper(
	jobAttributes *jobAttributesList,
	int jobNumber,
	int processorsAvailable,
	int presentTime,
	scheduledResourceNode **processorsAllocatedList,
	scheduledResourceNode **jobScheduledQueueList)
{
	return RTGS_book_keeper(jobAttributesList, jobNumber, processorsAvailable, presentTime,
							processorsAllocatedList, jobScheduledQueueList, &mode_5_dispatch);
}

/***********************************************************************************************************
MODE 5 Enhanced Method FUNCTIONS
**********************************************************************************************************/
static int mode_5_enhanced_method(
	jobAttributes *jobAttributesList,
	int jobNumber,
	int processorsAvailable,
	int presentTime,
	scheduledResourceNode **processorsAllocatedList,
	scheduledResourceNode **jobScheduledQueueList)
{
	if (GLOBAL_RTGS_DEBUG_MSG > 2)
	{
		printf("Mode-5 Enhanced Method\n");
	}

	if (GLOBAL_RTGS_METHOD >= RTGS_METHOD_ENHANCED && jobAttributesList[jobNumber].processor_req_m > 0)
	{
		// schedule with medium processor option
		mode_5_decrement_cpu_job_count(jobAttributesList, jobNumber);
		jobAttributesList[jobNumber].processor_req = jobAttributesList[jobNumber].processor_req_m;
		jobAttributesList[jobNumber].execution_time = jobAttributesList[jobNumber].execution_time_m;
		jobAttributesList[jobNumber].latest_schedulable_time = jobAttributesList[jobNumber].deadline - jobAttributesList[jobNumber].execution_time;
		processorsAvailable = Mode_5_book_keeper(jobAttributesList, jobNumber, processorsAvailable, presentTime,
												 processorsAllocatedList, jobScheduledQueueList);
		if (jobAttributesList[jobNumber].schedule_hardware == RTGS_HARDWARE_GPU)
		{
			jobAttributesList[jobNumber].rtgs_method = RTGS_METHOD_ENHANCED;
			jobAttributesList[jobNumber].rtgs_level = RTGS_LEVEL_MEDIUM;
		}
		else if (jobAttributesList[jobNumber].processor_req_l > 0)
		{
			// schedule with low processor option
			mode_5_decrement_cpu_job_count(jobAttributesList, jobNumber);
			jobAttributesList[jobNumber].processor_req = jobAttributesList[jobNumber].processor_req_l;
			jobAttributesList[jobNumber].execution_time = jobAttributesList[jobNumber].execution_time_l;
			jobAttributesList[jobNumber].latest_schedulable_time = jobAttributesList[jobNumber].deadline - jobAttributesList[jobNumber].execution_time;
			processorsAvailable = Mode_5_book_keeper(jobAttributesList, jobNumber, processorsAvailable, presentTime,
													 processorsAllocatedList, jobScheduledQueueList);
			if (jobAttributesList[jobNumber].schedule_hardware == RTGS_HARDWARE_GPU)
			{
				jobAttributesList[jobNumber].rtgs_method = RTGS_METHOD_ENHANCED;
				jobAttributesList[jobNumber].rtgs_level = RTGS_LEVEL_LOW;
			}
		}
	}
	if (GLOBAL_RTGS_METHOD == RTGS_METHOD_ENHANCED_VQS && jobAttributesList[jobNumber].schedule_hardware == RTGS_HARDWARE_CPU)
	{
		if (jobAttributesList[jobNumber].deadline_flexibility != 0)
		{
			float deadlineFlexibility = (float)(jobAttributesList[jobNumber].deadline_flexibility);
			deadlineFlexibility = deadlineFlexibility / 100; // percentage value
			int deadlineExtended = ceil((float)((jobAttributesList[jobNumber].deadline - presentTime) * deadlineFlexibility));
			jobAttributesList[jobNumber].deadline = jobAttributesList[jobNumber].deadline + deadlineExtended;
			// schedule with high processor option with deadline flexibility
			mode_5_decrement_cpu_job_count(jobAttributesList, jobNumber);
			jobAttributesList[jobNumber].processor_req = jobAttributesList[jobNumber].processor_req_h;
			jobAttributesList[jobNumber].execution_time = jobAttributesList[jobNumber].execution_time_h;
			jobAttributesList[jobNumber].latest_schedulable_time = jobAttributesList[jobNumber].deadline - jobAttributesList[jobNumber].execution_time;
			processorsAvailable = Mode_5_book_keeper(jobAttributesList, jobNumber, processorsAvailable, presentTime,
													 processorsAllocatedList, jobScheduledQueueList);
			if (jobAttributesList[jobNumber].schedule_hardware == RTGS_HARDWARE_GPU)
			{
				jobAttributesList[jobNumber].rtgs_method = RTGS_METHOD_ENHANCED_VQS;
				jobAttributesList[jobNumber].rtgs_level = RTGS_LEVEL_HIGH;
			}
			else if (jobAttributesList[jobNumber].processor_req_m > 0)
			{
				// schedule with medium processor option with deadline flexibility
				mode_5_decrement_cpu_job_count(jobAttributesList, jobNumber);
				jobAttributesList[jobNumber].processor_req = jobAttributesList[jobNumber].processor_req_m;
				jobAttributesList[jobNumber].execution_time = jobAttributesList[jobNumber].execution_time_m;
				jobAttributesList[jobNumber].latest_schedulable_time = jobAttributesList[jobNumber].deadline - jobAttributesList[jobNumber].execution_time;
				processorsAvailable = Mode_5_book_keeper(jobAttributesList, jobNumber, processorsAvailable, presentTime,
														 processorsAllocatedList, jobScheduledQueueList);
				if (jobAttributesList[jobNumber].schedule_hardware == RTGS_HARDWARE_GPU)
				{
					jobAttributesList[jobNumber].rtgs_method = RTGS_METHOD_ENHANCED_VQS;
					jobAttributesList[jobNumber].rtgs_level = RTGS_LEVEL_MEDIUM;
				}
				else if (jobAttributesList[jobNumber].processor_req_l > 0)
				{
					// schedule with low processor option with deadline flexibility
					mode_5_decrement_cpu_job_count(jobAttributesList, jobNumber);
					jobAttributesList[jobNumber].processor_req = jobAttributesList[jobNumber].processor_req_l;
					jobAttributesList[jobNumber].execution_time = jobAttributesList[jobNumber].execution_time_l;
					jobAttributesList[jobNumber].latest_schedulable_time = jobAttributesList[jobNumber].deadline - jobAttributesList[jobNumber].execution_time;
					processorsAvailable = Mode_5_book_keeper(jobAttributesList, jobNumber, processorsAvailable, presentTime,
															 processorsAllocatedList, jobScheduledQueueList);
					if (jobAttributesList[jobNumber].schedule_hardware == RTGS_HARDWARE_GPU)
					{
						jobAttributesList[jobNumber].rtgs_method = RTGS_METHOD_ENHANCED_VQS;
						jobAttributesList[jobNumber].rtgs_level = RTGS_LEVEL_LOW;
					}
				}
			}
		}
		else
		{
			if (GLOBAL_RTGS_DEBUG_MSG > 1)
			{
				printf("Job:%d -- Schedule Method:5 Can not be used as deadline is not flexible\n", jobNumber);
			}
		}
	}
	return processorsAvailable;
}

static int mode_5_try_improver(
	jobAttributes *jobAttributesList,
	int jobNumber,
	int processorsAvailable,
	int presentTime,
	scheduledResourceNode **processorsAllocatedList,
	scheduledResourceNode **jobScheduledQueueList)
{
	if (jobAttributesList[jobNumber].schedule_hardware == RTGS_HARDWARE_CPU)
	{
		if (GLOBAL_RTGS_DEBUG_MSG > 1) {
			printf("Mode-5 AEAP/ALAP improve: trying to back-fill Job-%d\n", jobNumber);
		}
		processorsAvailable = AEAP_ALAP_improve(jobAttributesList, jobNumber, presentTime, processorsAvailable,
												processorsAllocatedList, jobScheduledQueueList);
	}
	return processorsAvailable;
}

/**********************************************************************************************************
RTGS Mode 5 - - AEAP/ALAP BP with APLAP improver mode->AEAP/ALAP BP Improve
***********************************************************************************************************/
int RTGS_mode_5(char *jobsListFileName, char *releaseTimeFilename)
{
	PROFILER_START(SRTG, RTGS_mode_5)
	jobAttributes jobAttributesList[MAX_JOBS] = {{0}};
	jobReleaseInfo releaseTimeInfo[MAX_JOBS] = {{0}};
	scheduledResourceNode *processorsAllocatedList = NULL;
	scheduledResourceNode *jobScheduledQueueList = NULL; // Job queued for future executions

	// global variable initialize
	GLOBAL_GPU_JOBS = 0;
	GLOBAL_CPU_JOBS = 0;
	GLOBAL_preScheduleList = NULL;

	int processorsAvailable = GLOBAL_MAX_PROCESSORS;
	int jobNumber = 0;

	int kernelMax = get_job_information(jobAttributesList, jobsListFileName);
	if (kernelMax <= RTGS_FAILURE)
	{
		return RTGS_FAILURE;
	}
	int maxReleases = get_job_release_times(releaseTimeInfo, releaseTimeFilename);
	if (maxReleases <= RTGS_FAILURE)
	{
		return RTGS_FAILURE;
	}

	if (GLOBAL_RTGS_DEBUG_MSG > 1)
	{
		printf("\n**************** The GPU Scheduler will Schedule %d Jobs ****************\n", kernelMax);
	}

	int numReleases = 0;
	for (int presentTime = 0; presentTime < MAX_RUN_TIME; presentTime++)
	{
		// Freeing-up processors
		processorsAvailable = Retrieve_processors(presentTime, processorsAvailable, &processorsAllocatedList);
		if (processorsAvailable < 0)
		{
			printf("Retrieve_processors ERROR- GCUs Available:%d\n", processorsAvailable);
			return RTGS_ERROR_NOT_IMPLEMENTED;
		}
		processorsAvailable = Dispatch_queued_kernels(presentTime, processorsAvailable, &jobScheduledQueueList, &processorsAllocatedList);
		if (processorsAvailable < 0)
		{
			printf("Dispatch_queued_kernels ERROR - GCUs Available:%d\n", processorsAvailable);
			return RTGS_ERROR_NOT_IMPLEMENTED;
		}

		if (releaseTimeInfo[numReleases].release_time == presentTime)
		{
			int batchCount = releaseTimeInfo[numReleases].num_job_released;
			if (batchCount < 0 || batchCount > 32)
			{
				printf("RTGS Mode 5 ERROR -- Invalid batch release count %d\n", batchCount);
				return RTGS_ERROR_INVALID_PARAMETERS;
			}

			if (batchCount > 0 && GLOBAL_RTGS_DEBUG_MSG > 1)
			{
				printf("\nRTGS Mode 5 -- Total GCUs Available at time %d = %d\n", presentTime, processorsAvailable);
			}

			int batchIndices[32];
			for (int b = 0; b < batchCount; b++)
			{
				int idx = jobNumber + b;
				jobAttributesList[idx].release_time = presentTime;
				batchIndices[b] = idx;
			}
			for (int i = 0; i < batchCount; i++)
			{
				for (int j = i + 1; j < batchCount; j++)
				{
					if (jobAttributesList[batchIndices[j]].deadline < jobAttributesList[batchIndices[i]].deadline)
					{
						int tmp = batchIndices[i];
						batchIndices[i] = batchIndices[j];
						batchIndices[j] = tmp;
					}
				}
			}

			for (int b = 0; b < batchCount; b++)
			{
				int currentJob = batchIndices[b];
				if (GLOBAL_RTGS_DEBUG_MSG > 1)
				{
					printf("RTGS Mode 5 -- Job-%d Released\n", currentJob);
				}
				int64_t start_t = RTGS_GetClockCounter();
				processorsAvailable = Mode_5_book_keeper(jobAttributesList, currentJob, processorsAvailable, presentTime,
															 &processorsAllocatedList, &jobScheduledQueueList);
				int64_t end_t = RTGS_GetClockCounter();
				int64_t freq = RTGS_GetClockFrequency();
				float factor = 1000.0f / (float)freq;
				float SchedulerOverhead = (float)((end_t - start_t) * factor);
				jobAttributesList[currentJob].schedule_overhead = SchedulerOverhead;
				if (GLOBAL_RTGS_METHOD > RTGS_METHOD_BASE && jobAttributesList[currentJob].schedule_hardware == RTGS_HARDWARE_CPU)
				{
					int64_t start_t_e = RTGS_GetClockCounter();
					processorsAvailable = mode_5_enhanced_method(jobAttributesList, currentJob, processorsAvailable, presentTime,
																 &processorsAllocatedList, &jobScheduledQueueList);
					int64_t end_t_e = RTGS_GetClockCounter();
					float SchedulerOverhead_e = (float)((end_t_e - start_t_e) * factor);
					jobAttributesList[currentJob].schedule_overhead = jobAttributesList[currentJob].schedule_overhead + SchedulerOverhead_e;
				}
				processorsAvailable = mode_5_try_improver(jobAttributesList, currentJob, processorsAvailable, presentTime,
																&processorsAllocatedList, &jobScheduledQueueList);
				if (GLOBAL_RTGS_DEBUG_MSG > 1)
				{
					printf("Job:%d -- Scheduled Method:%d Scheduled Level:%d\n", currentJob, jobAttributesList[currentJob].rtgs_method, jobAttributesList[currentJob].rtgs_level);
				}
			}
			jobNumber += batchCount;

			numReleases++;
			if (numReleases > maxReleases)
			{
				printf("RTGS Mode 5 ERROR --  Job Release Time exceeded Max Releases\n");
				return RTGS_ERROR_INVALID_PARAMETERS;
			}
		}
	}

	if (maxReleases != 0)
	{

		printf("******* Scheduler Results *******\n");
		printf("RTGS Method:%d RTGS Mode:5\n", GLOBAL_RTGS_METHOD);
		printf("GCUs Available -- %d\n", processorsAvailable);
		printf("Total Jobs Scheduled -- %d\n", kernelMax);
		printf("	GPU Scheduled Jobs    -- %d\n", GLOBAL_GPU_JOBS);
		printf("	Jobs Sent Back To CPU -- %d\n", GLOBAL_CPU_JOBS);

		if (RTGS_PrintScheduleSummary(5, kernelMax, jobAttributesList))
		{
			printf("\nSummary Failed\n");
		}

		if ((kernelMax != (GLOBAL_GPU_JOBS + GLOBAL_CPU_JOBS)) || processorsAvailable != GLOBAL_MAX_PROCESSORS)
		{
			return RTGS_FAILURE;
		}

		for (int j = 0; j <= kernelMax; j++)
		{
			jobAttributesList[j].processor_req = jobAttributesList[j].deadline = jobAttributesList[j].execution_time = jobAttributesList[j].latest_schedulable_time = 0;
		}
		kernelMax = 0;
		maxReleases = 0;
		jobNumber = 0;
		GLOBAL_GPU_JOBS = 0;
		GLOBAL_CPU_JOBS = 0;
	}

	if (processorsAllocatedList || GLOBAL_preScheduleList)
	{
		printf("\nERROR -- processorsAllocatedList/GLOBAL_preScheduleList Failed %d/%d\n", processorsAllocatedList == NULL ? 0 : 1, GLOBAL_preScheduleList == NULL ? 0 : 1);
		return RTGS_FAILURE;
	}
	PROFILER_STOP(SRTG, RTGS_mode_5)
	return RTGS_SUCCESS;
}
