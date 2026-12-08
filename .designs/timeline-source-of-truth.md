# Design: Authoritative Per-Tick GCU Timeline (issue #55 enabler for #44)

## Goal
Make `SchedulerContext.timeline_used` the single source of truth for GCU occupancy over time, so that `Optimize Compute Intensive` can safely move ALAP reservations and validate moves using `timeline_earliest_fit` and `timeline_free_at`.

## Current state
- `SchedulerContext` exists and is initialized in `RTGS-entry.c`.
- `queue_job_execution` adds immediate/AEAP reservations to the timeline.
- `Retrieve_processors` removes completed reservations from the timeline.
- `Dispatch_queued_kernels` dispatches ALAP/AEAP_ADV jobs but only adds them to the timeline at dispatch time (via `queue_job_execution`).
- Future ALAP reservations are **not** in the timeline until they dispatch.
- `Optimize Compute Intensive` therefore has to load/unload ALAP reservations manually, and the aggregate `processors_available` counter can diverge from the implicit schedule.

## Target state
1. Every scheduled reservation (immediate, AEAP, ALAP, AEAP_ADV) is added to the timeline at the moment it is created.
2. A reservation is removed from the timeline only when:
   - the job completes (`Retrieve_processors`), or
   - the reservation is explicitly canceled/moved (e.g., by the optimizer).
3. `Dispatch_queued_kernels` does **not** add a queued reservation to the timeline again; it only updates the runtime lists (`processorsAllocatedList`).
4. The optimizer can query `timeline_free_at(t)` and `timeline_earliest_fit(...)` confidently because all reservations are represented.

## Plan

### Step 1: Audit and document all reservation creation points
**Dependencies:** None  
**Approach:**
- Find every call to `job_queue_handler` and `queue_job_execution`.
- Identify which paths create future ALAP/AEAP_ADV reservations.
- List the `start`, `end`, and `processors` values available at each point.
**Verification:** Produce a markdown table of all creation sites with start/end/processors semantics.  
**Files:** `.designs/timeline-source-of-truth.md` (this doc)

### Step 2: Add timeline insertion to ALAP/AEAP_ADV creation paths
**Dependencies:** Step 1  
**Approach:**
- In `RTGS-ALAP.c`, `RTGS-ALAP_ALT.c`, and `RTGS-AEAP_ALT.c`, call `timeline_add_reservation` when an ALAP or AEAP_ADV reservation is placed in `jobScheduledQueueList` / `GLOBAL_preScheduleList`.
- Guard with `SchedulerContext_current() != NULL` so non-coverage builds still work.
**Verification:** New unit test: create a small schedule with one ALAP job and verify the timeline contains it before dispatch.  
**Files:** `SRTG-Scheduler/source/RTGS-ALAP.c`, `RTGS-ALAP_ALT.c`, `RTGS-AEAP_ALT.c`

### Step 3: Prevent double-add in `Dispatch_queued_kernels`
**Dependencies:** Step 2  
**Approach:**
- Remove the timeline `add` from `queue_job_execution` OR add a flag so `Dispatch_queued_kernels` dispatching a queued job does not re-add.
- Simpler: keep `queue_job_execution` unchanged for direct immediate calls, and have `Dispatch_queued_kernels` dispatch without calling `queue_job_execution` when the reservation is already tracked.
- Alternative: make `timeline_add_reservation` idempotent (same job/interval replaces rather than stacks). `SchedulerContext` already uses a per-job bitmask? Need to check.
**Verification:** Run full CTest; Mode 5 regression should still pass and timeline should not overbook.  
**Files:** `SRTG-Scheduler/source/RTGS-dispatch.c`, `RTGS-queue_handler.c`

### Step 4: Add cross-check and optional `processors_available` sync
**Dependencies:** Step 3  
**Approach:**
- At the start of each tick, after `Retrieve_processors` and `Dispatch_queued_kernels`, assert `processors_available == timeline_free_at(present_time)` when `RTGS_DEBUG_MSG >= 2`.
- If the assert fires, it reveals remaining timeline-sync bugs.
**Verification:** All tests pass with `RTGS_DEBUG_MSG=2` without assertion failures.  
**Files:** `SRTG-Scheduler/source/RTGS-mode_*.c` or a shared helper

### Step 5: Simplify and harden `Optimize Compute Intensive`
**Dependencies:** Step 4  
**Approach:**
- Remove the load/unload ALAP dance from `RTGS-Optimize_Compute_Intensive.c`.
- When moving a CI reservation, update the timeline directly (`remove` old, `add` new).
- Validate the new non-CI job with `timeline_earliest_fit` against the updated timeline.
- Re-enable the Mode 5 integration.
**Verification:** Mode 5 regression tests pass; randomized invariants pass; coverage stays >90%.  
**Files:** `SRTG-Scheduler/source/RTGS-Optimize_Compute_Intensive.c`, `RTGS-mode_5.c`

### Step 6: Add targeted regression tests
**Dependencies:** Step 5  
**Approach:**
- Add a unit test that constructs a schedule with an ALAP reservation and verifies timeline state before/after dispatch.
- Add a Mode 5 regression test where the optimizer is the only way to schedule a non-CI job (small synthetic job set).
**Verification:** New tests pass; coverage targets met.  
**Files:** `SRTG-Scheduler/tests/`

## Risk analysis
- **Risk:** Adding timeline operations to every ALAP path may introduce performance overhead or bugs in modes that don't currently use the timeline.
  - **Mitigation:** Guard with `SchedulerContext_current() != NULL`; the timeline is only active when explicitly initialized (coverage/test builds). Existing production-like builds without a context are unaffected.
- **Risk:** `Dispatch_queued_kernels` double-adds reservations if Step 2 and Step 3 are not coordinated.
  - **Mitigation:** Add a unit test specifically for pre-dispatch timeline occupancy, then adjust dispatch.
- **Risk:** Changing the core scheduler paths breaks existing baselines.
  - **Mitigation:** Keep changes behind the scheduler context guard where possible; run full CTest after each step.

## Rollback
If the timeline refactor destabilizes the scheduler, revert the relevant commits and fall back to the current aggregate-counter model. The `issue44-optimize-compute-intensive` branch can be hard-reset to the last green commit (`bb6029a`).
