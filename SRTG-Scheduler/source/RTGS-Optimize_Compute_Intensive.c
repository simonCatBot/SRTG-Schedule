/*
 * RTGS-Optimize_Compute_Intensive.c
 *      Author: Kiriti Nagesh Gowda
 *
 * Mode 5 "Optimize Compute Intensive" implementation.
 *
 * Paper reference (Section V-E, Algorithm 6):
 *   "Mode 5 expands on mode 4 by looking for time gaps in between
 *    compute-intensive jobs. It evaluates if an incoming non-compute-intensive
 *    job can be reliably scheduled in between compute-intensive jobs. If not,
 *    it moves the compute-intensive jobs up in the smart queue to close the
 *    time gaps (function, Optimize Compute Intensive). This would allow jobs
 *    to complete execution sooner and allow the scheduler to schedule other
 *    jobs at the end of the smart queue."
 *
 * Design decision (this implementation):
 *   The optimizer is invoked in Mode 5 only after the normal book-keeper and
 *   the AEAP_ALAP_improve back-filler have failed to schedule a
 *   non-compute-intensive job.
 *
 *   It attempts to create room for the new job by moving one or more existing
 *   compute-intensive (ALAP) reservations earlier in time. A reservation can be
 *   moved earlier only if:
 *     1. it still meets its own deadline (new_start + exec_time <= deadline),
 *     2. it does not start before present_time,
 *     3. enough GCUs are continuously available for its full execution time,
 *        taking into account currently running jobs and reservations that are
 *        NOT being moved,
 *     4. the move actually helps the new job fit.
 *
 *   Because the current scheduler uses an aggregate GCU counter, this first
 *   implementation uses a conservative per-reservation check: it only moves
 *   a reservation to the earliest time at which the required number of GCUs
 *   is free for the whole duration, based on the current reservation list.
 *   This is intentionally simpler than a full integer-linear-programming
 *   compaction, but still captures the paper's intent.
 *
 *   After a successful move, the function re-runs the standard AEAP/ALAP
 *   back-filler for the new job.
 */

#include "RTGS.h"
#include <limits.h>

/*
 * Forward declarations for internal helpers.
 */

/* Update an existing ALAP reservation to a new start time.
 * This mutates the GLOBAL_preScheduleList entry, the matching
 * processorsAllocatedList entry, the matching jobScheduledQueueList entry,
 * and the SchedulerContext timeline if present. */
static void optimize_ci_update_reservation(
	jobAttributes *jobAttributesList,
	int jobNumber,
	int old_start,
	int new_start,
	scheduledResourceNode **processorsAllocatedList,
	scheduledResourceNode **jobScheduledQueueList);

/* Compute the earliest feasible start time for an existing ALAP reservation.
 * Returns -1 if no earlier feasible start exists. */
static int optimize_ci_earliest_start(
	jobAttributes *jobAttributesList,
	int jobNumber,
	int present_time,
	scheduledResourceNode *processorsAllocatedList);

/* Try to compact compute-intensive reservations so that the new
 * non-compute-intensive job can be scheduled. Returns processors_available
 * (unchanged in aggregate, but reservations may have moved). */
static int optimize_compute_intensive(
	jobAttributes *jobAttributesList,
	int jobNumber,
	int present_time,
	int processors_available,
	scheduledResourceNode **processorsAllocatedList,
	scheduledResourceNode **jobScheduledQueueList);

/*
 * Implementation notes:
 *   - GLOBAL_preScheduleList is a genericBackupNode list sorted by
 *     job_release_time (field `data`). Each node represents one ALAP
 *     reservation: start=`data`, end=`processor_release_time`,
 *     GCUs=`processors_allocated`, job=`jobNumber`.
 *   - processorsAllocatedList is a scheduledResourceNode list sorted by
 *     processor_release_time. It contains one node per scheduled job,
 *     including immediate/AEAP jobs and queued ALAP jobs.
 *   - jobScheduledQueueList is a scheduledResourceNode list sorted by
 *     job_release_time. It contains one node per queued future dispatch.
 *   - For each reservation we move, we must keep these three structures
 *     consistent. The SchedulerContext timeline must also be updated if it
 *     exists.
 *
 * TODO: implement the helpers above and integrate optimize_compute_intensive
 * into RTGS_mode_5 after AEAP_ALAP_improve fails.
 */
