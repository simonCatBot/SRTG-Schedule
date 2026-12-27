/*
* RTGS-globals.c
*      Single-definition file for global variables declared in RTGS.h.
*      This resolves multiple-definition linker errors on modern toolchains.
*/

#include "RTGS.h"

// scheduler state
int GLOBAL_RTGS_METHOD;
int GLOBAL_GPU_JOBS;
int GLOBAL_CPU_JOBS;
int GLOBAL_RELEASE_TIME[MAX_RUN_TIME];
int GLOBAL_MAX_PROCESSORS;
int GLOBAL_DELAY_SCHEDULE_PROCESSOR_LIMIT;
int GLOBAL_LAST_RELEASE_TIME;
genericBackupNode *GLOBAL_preScheduleList;

// debug message setup variable
int GLOBAL_RTGS_DEBUG_MSG; // debug mode information: 0 - TurnOff, 1 - Basic Debug Info, 2 - Detailed Debug Info, 3 - extended Debug Information

// Phase 2 global context pointer (used for incremental migration away from raw globals)
static SchedulerContext *RTGS_current_context = NULL;

SchedulerContext *SchedulerContext_current(void)
{
	return RTGS_current_context;
}

void SchedulerContext_set_current(SchedulerContext *ctx)
{
	RTGS_current_context = ctx;
}
