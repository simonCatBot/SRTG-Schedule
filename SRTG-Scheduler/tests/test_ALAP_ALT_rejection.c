/*
 * test_ALAP_ALT_rejection.c
 *
 * Exercise the ALAP_advanced rejection message at lines 48-49 by calling
 * alap_advanced_reject_job directly.
 */

#include "RTGS.h"
#include <stdio.h>
#include <stdlib.h>

extern int alap_advanced_reject_job(
	int jobNumber,
	jobAttributes *jobAttributesList,
	int processors_available);

extern int ALAP_advanced(
	jobAttributes *jobAttributesList,
	int jobNumber,
	int present_time,
	int processors_available,
	scheduledResourceNode **processorsAllocatedList,
	scheduledResourceNode **jobScheduledQueueList);

static genericBackupNode *make_pre_schedule_node(int data, int processor_release_time, int processors_allocated, int jobNumber)
{
	genericBackupNode *n = (genericBackupNode *)malloc(sizeof(genericBackupNode));
	n->data = data;
	n->processor_release_time = processor_release_time;
	n->processors_allocated = processors_allocated;
	n->processors_requested = processors_allocated;
	n->jobNumber = jobNumber;
	n->next = NULL;
	return n;
}

int main(void)
{
	jobAttributes jobs[1];
	scheduledResourceNode *procList = NULL;
	scheduledResourceNode *queueList = NULL;

	// Direct call to cover the rejection message
	jobs[0].processor_req = 4;
	jobs[0].execution_time = 10;
	jobs[0].deadline = 5;
	jobs[0].latest_schedulable_time = 0;
	jobs[0].release_time = 0;
	jobs[0].schedule_hardware = RTGS_HARDWARE_UNKNOWN;

	GLOBAL_RTGS_DEBUG_MSG = 3;
	GLOBAL_CPU_JOBS = 0;

	int ret = alap_advanced_reject_job(0, jobs, 16);
	if (jobs[0].schedule_hardware != 2 || GLOBAL_CPU_JOBS != 1) {
		printf("FAIL: alap_advanced_reject_job did not reject job\n");
		return 1;
	}
	(void)ret;

	// Also exercise the early ALAP_advanced fail case
	GLOBAL_preScheduleList = NULL;
	GLOBAL_MAX_PROCESSORS = 16;
	jobs[0].schedule_hardware = RTGS_HARDWARE_UNKNOWN;
	jobs[0].deadline = 10;
	jobs[0].execution_time = 10;
	GLOBAL_CPU_JOBS = 0;
	ret = ALAP_advanced(jobs, 0, 5, 16, &procList, &queueList);
	(void)ret;
	if (jobs[0].schedule_hardware != 2 || GLOBAL_CPU_JOBS != 1) {
		printf("FAIL: ALAP_advanced early fail did not reject job\n");
		return 1;
	}

	// Exercise condition-3 scheduling path (covers lines 203-204)
	GLOBAL_preScheduleList = make_pre_schedule_node(5, 15, 8, 0);
	GLOBAL_CPU_JOBS = 0;
	GLOBAL_GPU_JOBS = 0;
	jobs[0].processor_req = 4;
	jobs[0].execution_time = 5;
	jobs[0].deadline = 20;
	jobs[0].latest_schedulable_time = 15;
	jobs[0].release_time = 0;
	jobs[0].schedule_hardware = RTGS_HARDWARE_UNKNOWN;
	ret = ALAP_advanced(jobs, 0, 0, 16, &procList, &queueList);
	(void)ret;
	if (jobs[0].schedule_hardware != 1 || GLOBAL_GPU_JOBS != 1) {
		printf("FAIL: ALAP_advanced condition-3 did not schedule job\n");
		return 1;
	}

	printf("PASS: ALAP_advanced rejection and condition-3 paths\n");
	return 0;
}
