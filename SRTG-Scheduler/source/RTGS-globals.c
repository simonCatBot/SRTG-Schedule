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
genericBackupNode *GLOBAL_preScheduleList;

// debug message setup variable
int GLOBAL_RTGS_DEBUG_MSG; // debug mode information: 0 - TurnOff, 1 - Basic Debug Info, 2 - Detailed Debug Info, 3 - extended Debug Information
