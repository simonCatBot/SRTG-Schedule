/*
 * RTGS.h
 *      Author: Kiriti Nagesh Gowda
 */

#ifndef RTGS_H
#define RTGS_H

#if _WIN32
#include <Windows.h>
#define strcasecmp strcmp
#else
#include <x86intrin.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <sys/time.h>
#include <strings.h>
#endif

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#define MAX_GPU_PROCESSOR 16 // Total streaming multi-processors available on the GPU -- default:16
#define MAX_JOBS 1200		 // Max jobs to be scheduled
#define PROCESSOR_LIMIT 60	 // ALAP Processor Limit -- default:60%
#define MAX_RUN_TIME 500000	 // Max run time

#define MULTIPLE_JOBS_SCHEDULED -99 // multiple jobs scheduled at a given time

// PROFILER_MODE:
//   0 - no profiling
//   1 - default profiling
#define PROFILER_MODE 0
#if PROFILER_MODE
#ifndef _WIN32
#include <inttypes.h>
#define __stdcall
#define __int64 int64_t
#endif
extern void __stdcall PROFILER_INITIALIZE();
extern void __stdcall PROFILER_SHUTDOWN();
extern void __stdcall PROFILER_FILE_INITIALIZE(int Mode, char *File);
#define PROFILER_DEFINE_EVENT(g, e) ePROFILER_EVENT_ENUM_##g##e,
enum ProfilerEventEnum
{
#include "profilerEvents.h"
	PROFILER_NUM_EVENTS
};
#define PROFILER_START(g, e) _PROFILER_START(ePROFILER_EVENT_ENUM_##g##e);
#define PROFILER_STOP(g, e) _PROFILER_STOP(ePROFILER_EVENT_ENUM_##g##e);
#else
#define PROFILER_FILE_INITIALIZE(g, e)
#define PROFILER_INITIALIZE()
#define PROFILER_SHUTDOWN()
#define PROFILER_START(g, e)
#define PROFILER_STOP(g, e)
#endif

/*! \brief A formal status type with known fixed size.
 * \see RTGS_status_e
 */
typedef int RTGS_Status;

/*! \brief The enumeration of all status codes.
 * \see rtgs_status.
 */
enum RTGS_status_e
{
	RTGS_ERROR_RECOMPILE = -10,			/*!< \brief Indicates that the compiler need to be recompiled with GPU Support Enabled. */
	RTGS_ERROR_INVALID_PARAMETERS = -9, /*!< \brief Indicates that the supplied parameter information does not match the jobAttibutesList. */
	RTGS_ERROR_NO_MEMORY = -8,			/*!< \brief Indicates that an internal or implicit allocation failed. Typically catastrophic. */
	RTGS_ERROR_NO_RESOURCES = -7,		/*!< \brief Indicates that an internal or implicit resource can not be acquired (not memory). */
	RTGS_ERROR_NOT_COMPATIBLE = -6,		/*!< \brief Indicates that the attempt to link two parameters together failed due to type incompatibilty. */
	RTGS_ERROR_NOT_ALLOCATED = -5,		/*!< \brief Indicates to the system that the parameter must be allocated by the system.  */
	RTGS_ERROR_NOT_SUFFICIENT = -4,		/*!< \brief Indicates that the given an insufficient number of required parameters. */
	RTGS_ERROR_NOT_SUPPORTED = -3,		/*!< \brief Indicates that the requested set of parameters produce a configuration that cannot be supported */
	RTGS_ERROR_NOT_IMPLEMENTED = -2,	/*!< \brief Indicates that the requested function is missing. */
	RTGS_FAILURE = -1,					/*!< \brief Indicates a generic error code, used when no other describes the error. */
	RTGS_SUCCESS = 0,					/*!< \brief No error. */
};

/*! \brief The enumeration of all scheduler methods.
 */
enum RTGS_schedule_method_e
{
	RTGS_SCHEDULE_METHOD_IMMEDIATE = 0,
	RTGS_SCHEDULE_METHOD_AEAP = 1,
	RTGS_SCHEDULE_METHOD_ALAP = 2,
	RTGS_SCHEDULE_METHOD_AEAP_ADVANCED = 3,
	RTGS_SCHEDULE_METHOD_ALAP_ADVANCED = 4,
	RTGS_SCHEDULE_METHOD_NOT_DEFINED = 99,
};

/*! \brief The enumeration of all Top Level Methods.
 */
enum RTGS_METHOD_E
{
	RTGS_METHOD_BASE = 0,
	RTGS_METHOD_ENHANCED = 1,
	RTGS_METHOD_ENHANCED_VQS = 2,
};

/*! \brief The enumeration of all Method GCU Level.
 */
enum RTGS_LEVEL_E
{
	RTGS_LEVEL_HIGH = 0,
	RTGS_LEVEL_MEDIUM = 1,
	RTGS_LEVEL_LOW = 2,
};

/*! \brief The enumeration of all Schedulable Hardware.
 */
enum RTGS_HARDWARE_E
{
	RTGS_HARDWARE_UNKNOWN = 0,
	RTGS_HARDWARE_GPU = 1,
	RTGS_HARDWARE_CPU = 2,
};

/* Job Information Structure */
struct jobInformation
{
	int processor_req;			 // processors needed
	int processor_req_h;		 // processors needed high
	int processor_req_m;		 // processors needed medium
	int processor_req_l;		 // processors needed low
	int execution_time;			 // execution time
	int execution_time_h;		 // execution time high
	int execution_time_m;		 // execution time medium
	int execution_time_l;		 // execution time medium
	int deadline;				 // deadline
	int latest_schedulable_time; // latest schedule time
	int release_time;			 // latest schedule time
	int data_send_time;			 // data for the job sent
	int scheduled_execution;	 // scheduled for GPU exec
	int completion_time;		 // job completion time
	int rescheduled_execution;	 // job rescheduled for gpu exe
	int schedule_hardware;		 // job scheduled on -- 0: ERROR, 1: GPU, 2: CPU
	int rtgs_method;			 // rtgs method -- 0: Base, 1: Enhanced, 2: Enhanced with varying quality of services
	int rtgs_level;				 // rtgs GCU level -- 0: high, 1: medium, 2: low
	int deadline_flexibility;	 // deadline flexibilty percentage
	float schedule_overhead;	 // scheduler Overhead
};
//! \brief jobInformation structure
typedef struct jobInformation jobAttributes;

/* Job Release Info Structure */
struct jobReleaseTime
{
	int release_time;	  // job release time
	int num_job_released; // num jobs released
};
//! \brief jobReleaseInfo structure
typedef struct jobReleaseTime jobReleaseInfo;

/* scheduled Job Info jobBackupList*/
struct jobScheduleList
{
	int jobNumber;
	int job_release_time;
	int processor_release_time;
	int processors_allocated;
	int schedule_method;
	int data;
	struct jobScheduleList *next;
	struct jobScheduleList *job_next;
};
//! \brief Job scheduled info
typedef struct jobScheduleList scheduledResourceNode;

// Backup jobBackupList to revert the processor actions
struct jobBackupList
{
	int jobNumber;
	int data;
	int processor_release_time;
	int processors_allocated;
	int processors_requested;
	struct jobBackupList *next;
};
//! \brief backup job scheduled info
typedef struct jobBackupList genericBackupNode;

/*******************************************************
 * Phase 2 data structures (context, timeline, split nodes)
 *******************************************************/

/*! \brief Scheduler context: replaces the scattered process globals. */
typedef struct SchedulerContext
{
	int max_processors;
	int delay_limit;
	int gpu_jobs_count;
	int cpu_jobs_count;
	int debug_level;
	int rtgs_method;
	genericBackupNode *pre_schedule_list;
	int timeline_size;
	int *timeline_used;
} SchedulerContext;

/*! \brief Jobs currently running on the GPU, keyed by completion time. */
typedef struct runningJobNode
{
	int job_number;
	int completion_time;
	int processors_allocated;
	int schedule_method;
	struct runningJobNode *next;
} runningJobNode;

/*! \brief Jobs queued for future dispatch, keyed by scheduled release time. */
typedef struct dispatchQueueNode
{
	int job_number;
	int scheduled_release_time;
	int processor_release_time;
	int processors_allocated;
	int schedule_method;
	struct dispatchQueueNode *next;
} dispatchQueueNode;

// global variables (declarations only; definitions are in RTGS-globals.c)
extern int GLOBAL_RTGS_METHOD;
extern int GLOBAL_GPU_JOBS;
extern int GLOBAL_CPU_JOBS;
extern int GLOBAL_RELEASE_TIME[MAX_RUN_TIME];
extern int GLOBAL_MAX_PROCESSORS;
extern int GLOBAL_DELAY_SCHEDULE_PROCESSOR_LIMIT;
extern int GLOBAL_LAST_RELEASE_TIME;    // last job release time (Mode 5 optimizer horizon)
extern genericBackupNode *GLOBAL_preScheduleList;

// debug message setup variable
extern int GLOBAL_RTGS_DEBUG_MSG; // debug mode information: 0 - TurnOff, 1 - Basic Debug Info, 2 - Detailed Debug Info, 3 - extended Debug Information

//! \brief RTG-scheduler main function
int scheduler_main(char *jobsListFileName, char *releaseTimeFilename, int schedulerMode);

//! \brief RTG-scheduler Mode-1 function
int RTGS_mode_1(char *jobsListFileName, char *releaseTimeFilename);
//! \brief RTG-scheduler Mode-2 function
int RTGS_mode_2(char *jobsListFileName, char *releaseTimeFilename);
//! \brief RTG-scheduler Mode-3 function
int RTGS_mode_3(char *jobsListFileName, char *releaseTimeFilename);
//! \brief RTG-scheduler Mode-4 function
int RTGS_mode_4(char *jobsListFileName, char *releaseTimeFilename);
//! \brief RTG-scheduler Mode-4 function
int RTGS_mode_5(char *jobsListFileName, char *releaseTimeFilename);

//! \brief function to get job info from the input file
int get_job_information(jobAttributes *jobAttributesList, const char *jobsListFileName);

//! \brief function to get job release time info from the input file
int get_job_release_times(jobReleaseInfo *releaseTimeInfo, const char *releaseTimeFilename);

//! \brief function to retrieve processors from kernels which complete thier execution
int Retrieve_processors(int present_time, int processors_available, scheduledResourceNode **processorsAllocatedList);

//! \brief function to release kernels for exection at the scheduled time
int Dispatch_queued_kernels(int present_time, int processors_available,
							scheduledResourceNode **jobScheduledQueueList, scheduledResourceNode **processorsAllocatedList);

//! \brief Function to add future jobAttibutesList releases and arrange jobAttibutesList execution times in ascending order
void queue_job_execution(int processorReleased, int processorReleaseTime, int presentTime,
						 int scheduleMethod, int kernelNumber, scheduledResourceNode **processorAllocList);

//! \brief Function to
int Kernel_book_keeper(jobAttributes *jobAttibutesList, int jobNumber, int processors_available, int present_time,
					   scheduledResourceNode **processorsAllocatedList, scheduledResourceNode **jobScheduledQueueList);

/*! \brief Dispatch table used to parameterize the core book-keeper so each mode
 *         can plug in its own ALAP/AEAP/advanced helper implementations.
 */
typedef int (*RTGS_BookKeeperHelperFn)(jobAttributes *jobAttributesList, int jobNumber, int present_time,
									   int processors_available, scheduledResourceNode **processorsAllocatedList,
									   scheduledResourceNode **jobScheduledQueueList);

/*! \brief Fallback behavior when a non-compute-intensive job cannot be scheduled
 *         immediately while an ALAP reservation is set.
 */
enum RTGS_bookkeeper_fallback_e
{
	RTGS_FALLBACK_DEFAULT = 0,		/*!< ALAP_improve, then AEAP or AEAP_advanced. */
	RTGS_FALLBACK_AEAP_ADVANCED_ONLY = 1, /*!< AEAP_advanced only (Mode 4 style). */
	RTGS_FALLBACK_REJECT_CPU = 2,		/*!< Reject to CPU (Mode 3 style). */
};

/*! \brief Mode-specific dispatch table for RTGS_book_keeper. */
typedef struct
{
	RTGS_BookKeeperHelperFn alap;
	RTGS_BookKeeperHelperFn alap_advanced;
	RTGS_BookKeeperHelperFn aeap;
	RTGS_BookKeeperHelperFn aeap_advanced;
	RTGS_BookKeeperHelperFn processors_unavailable;
	RTGS_BookKeeperHelperFn improver;
	enum RTGS_bookkeeper_fallback_e fallback_policy;
	const char *label;
} RTGS_ModeDispatch;

//! \brief Parameterized core book-keeper used by all scheduler modes.
int RTGS_book_keeper(jobAttributes *jobAttibutesList, int jobNumber, int processors_available, int present_time,
					 scheduledResourceNode **processorsAllocatedList, scheduledResourceNode **jobScheduledQueueList,
					 const RTGS_ModeDispatch *dispatch);

//! \brief Function to
int Processors_unavailable(jobAttributes *jobAttibutesList, int jobNumber, int present_time, int processors_available,
						   scheduledResourceNode **processorsAllocatedList, scheduledResourceNode **jobScheduledQueueList);

//! \brief Function to
void job_queue_handler(int processorReleased, int job_release_time, int processor_release_time,
					   int schedule_method, int jobNumber, scheduledResourceNode **jobScheduledQueueList);

//! \brief Function to
int AEAP(jobAttributes *jobAttibutesList, int jobNumber, int present_time, int processors_available,
		 scheduledResourceNode **processorsAllocatedList, scheduledResourceNode **jobScheduledQueueList);

//! \brief Function to
int AEAP_ALAP_improve(jobAttributes *jobAttributesList, int jobNumber, int present_time, int processors_available,
					  scheduledResourceNode **processorsAllocatedList, scheduledResourceNode **jobScheduledQueueList);

//! \brief Function to
int AEAP_advanced(jobAttributes *jobAttributesList, int jobNumber, int present_time, int processors_available,
				  scheduledResourceNode **processorsAllocatedList, scheduledResourceNode **jobScheduledQueueList);

//! \brief Function to
int ALAP(jobAttributes *jobAttibutesList, int jobNumber, int present_time, int processors_available,
		 scheduledResourceNode **processorsAllocatedList, scheduledResourceNode **jobScheduledQueueList);

//! \brief Function to
int ALAP_advanced(jobAttributes *jobAttibutesList, int jobNumber, int present_time, int processors_available,
				  scheduledResourceNode **processorsAllocatedList, scheduledResourceNode **jobScheduledQueueList);

//! \brief Function to
int ALAP_improve(jobAttributes *jobAttibutesList, int jobNumber, int present_time, int processors_available,
				 scheduledResourceNode **processorsAllocatedList, scheduledResourceNode **jobScheduledQueueList);

//! \brief Function to compact compute-intensive ALAP reservations and re-try a rejected non-CI job.
int Optimize_Compute_Intensive(jobAttributes *jobAttributesList, int jobNumber, int present_time, int processors_available,
							   scheduledResourceNode **processorsAllocatedList, scheduledResourceNode **jobScheduledQueueList);

/***************************************************************
					helper functions
****************************************************************/
//! \brief clock counter function
int64_t RTGS_GetClockCounter();

//! \brief clock frequency function
int64_t RTGS_GetClockFrequency();

//! \brief Get ENV Variable
bool RTGS_GetEnvironmentVariable(const char *name, char *value, size_t valueSize);

//! \brief print_processorsAllocated_list summary
int RTGS_PrintScheduleSummary(int mode, int maxKernels, jobAttributes *jobAttributesList);

//! \brief Check GPU Offload readiness
int RTGS_checkGPUReadiness();

// jobBackupList functions
scheduledResourceNode *insert(scheduledResourceNode *head, scheduledResourceNode *data);
scheduledResourceNode *ascending_insert(scheduledResourceNode *head, int data, int processor_release_time,
										int processorReleased, int jobNumber, int schedule_method);
scheduledResourceNode *position_insert(scheduledResourceNode *head, scheduledResourceNode *data, int position);
scheduledResourceNode *position_delete(scheduledResourceNode *head, int position);
scheduledResourceNode *remove_recurring_node(scheduledResourceNode *head);
genericBackupNode *insert_node(genericBackupNode *head, int data);
genericBackupNode *clean_list(genericBackupNode *head);

// Phase 1 helpers exposed for unit testing
int preScheduleList_count(genericBackupNode *head);
void preScheduleList_backup(genericBackupNode *head, int *backup, int max);
void preScheduleList_restore(genericBackupNode *head, const int *backup, int max);
int alap_advanced_reject_job(int jobNumber, jobAttributes *jobAttributesList, int processors_available);

// Free remaining scheduler state at shutdown (best-effort leak cleanup)
void RTGS_Cleanup(void);

//! \brief Safely decrement GLOBAL_CPU_JOBS if the job is currently marked CPU.
void RTGS_DecrementCpuJobCount(jobAttributes *jobAttributesList, int jobNumber);
//! \brief Mark an unscheduled job as CPU and increment GLOBAL_CPU_JOBS if needed.
//!        Used as a safety net after AEAP/ALAP paths that may leave the job
//!        in RTGS_HARDWARE_UNKNOWN when no reservations are available.
void RTGS_FinalizeCpuJob(jobAttributes *jobAttributesList, int jobNumber, const char *label);

//! \brief Get the current scheduler context.
SchedulerContext *SchedulerContext_current(void);
//! \brief Set the current scheduler context.
void SchedulerContext_set_current(SchedulerContext *ctx);

//! \brief Create a scheduler context.
SchedulerContext *SchedulerContext_create(int max_processors, int delay_limit, int debug_level);
//! \brief Destroy a scheduler context and all owned lists/timeline arrays.
void SchedulerContext_destroy(SchedulerContext *ctx);
//! \brief Reset per-schedule GPU/CPU counts and timeline reservations.
void SchedulerContext_reset(SchedulerContext *ctx);
//! \brief Add a reservation to the timeline.
void timeline_add_reservation(SchedulerContext *ctx, int start, int duration, int processors, int job_number);
//! \brief Remove a reservation from the timeline.
void timeline_remove_reservation(SchedulerContext *ctx, int start, int duration, int processors, int job_number);
//! \brief Return free GCUs at a given time tick.
int timeline_free_at(SchedulerContext *ctx, int time);
//! \brief Return the earliest time >= earliest where a reservation fits before deadline.
int timeline_earliest_fit(SchedulerContext *ctx, int earliest, int deadline, int duration, int processors);

/*******************************************************
 * Phase 2 virtual-token / reservation structure (foundation for Mode 4)
 *******************************************************/

/*! \brief A reservation token representing a future GCU allocation. */
typedef struct ReservationToken
{
	int job_number;
	int start_time;
	int duration;
	int processors;
	struct ReservationToken *next;
} ReservationToken;

/*! \brief Assign a token to a job using the timeline. Returns start time or -1. */
int ReservationToken_assign(SchedulerContext *ctx, int job_number, int earliest, int deadline, int duration, int processors);

/*! \brief Revoke a previously assigned token from the timeline. */
void ReservationToken_revoke(SchedulerContext *ctx, int job_number, int start_time, int duration, int processors);

/*! \brief Query whether a token exists for the given job at the given time. */
int ReservationToken_exists(SchedulerContext *ctx, int job_number, int time);

//! \brief Insert a node into the running-job list (sorted by completion time).
runningJobNode *runningJobList_insert(runningJobNode *head, runningJobNode *node);
//! \brief Remove and free the head of the running-job list if its completion time <= present_time.
runningJobNode *runningJobList_retrieve(runningJobNode *head, int present_time);
//! \brief Insert a node into the dispatch queue (sorted by scheduled release time).
dispatchQueueNode *dispatchQueue_insert(dispatchQueueNode *head, dispatchQueueNode *node);
//! \brief Remove and return the head of the dispatch queue if its release time <= present_time.
dispatchQueueNode *dispatchQueue_dispatch(dispatchQueueNode *head, int present_time);
//! \brief Free an entire running-job list.
void runningJobList_free(runningJobNode *head);
//! \brief Free an entire dispatch queue.
void dispatchQueue_free(dispatchQueueNode *head);

//! \brief Common book-keeper helper: schedule a job immediately on the GPU if its deadline allows.
int book_keeper_immediate_accept(jobAttributes *jobAttributesList, int jobNumber, int processors_available, int present_time, scheduledResourceNode **processorsAllocatedList, scheduledResourceNode **jobScheduledQueueList, const char *label);
//! \brief Common book-keeper helper: reject a job to the CPU and print a debug label.
void book_keeper_reject_cpu(jobAttributes *jobAttributesList, int jobNumber, const char *label, const char *reason);

genericBackupNode *insert_preScheduledJob_list(genericBackupNode *head, int job_release_time,
											   int processor_release_time, int processors_allocated, int jobNumber);
genericBackupNode *position_insert_preScheduledJobs(genericBackupNode *head, genericBackupNode *positionInsertVariable, int position);
genericBackupNode *insert_preScheduledJobs(genericBackupNode *head, genericBackupNode *insertVariable);
genericBackupNode *ascending_insert_preScheduledJobs(genericBackupNode *head, int job_release_time, int processor_release_time,
													 int processors_allocated, int jobNumber);
genericBackupNode *position_delete_preScheduledJob(genericBackupNode *head, int position);
void print_processorsAllocated_list(scheduledResourceNode *head);
void print_preScheduledJob_list(scheduledResourceNode *head);
void print_preQueuedJob_list(genericBackupNode *head);

#endif /* RTGS_H */