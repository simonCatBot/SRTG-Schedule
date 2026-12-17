# Research Enhancements for SRTG-Schedule

This document maps the methodological weaknesses identified in the SRTG-Schedule
framework to concrete actions. Each weakness is classified into one or more of:

- **Improvement** — a change to the implementation, experiments, or documentation
  that can be done within the existing architecture.
- **Framing update** — a change to how the work is described, narrowing or
  clarifying claims without changing the code.
- **Research extension** — a longer-term research direction that requires
  non-trivial new design or theory.

The goal is to make the methodology both stronger and more honestly scoped.

---

## 1. Theoretical characterization is thin

### Current state

The methodology provides heuristic scheduling modes but no formal utilization
bound, competitive ratio, or global optimality statement. The only soundness
argument is an informal per-job admission check.

### Improvement

- Move the per-job admission soundness lemma from `RESEARCH_FRAMING.md` into a
  formal theorem in the paper:

  > **Lemma (Admission soundness).** If a job *j* with release *r*, deadline
  > *d*, GCU requirement *p*, and profiled execution time *e* is admitted to
  > start at time *s* on *p* disjoint GCUs, then *s ≥ r*, the *p* GCUs are free
  > on *[s, s+e)*, and *s+e ≤ d* (or *s+e ≤ d+δ* under Method 2 flexibility *δ*).
  > Hence the job completes by its deadline provided *e* is accurate and no
  > external interference violates spatial isolation.

- Add a corollary for single-GCU earliest-deadline-first tie-breaking when all
  jobs are released simultaneously.

- Add an empirical approximation-ratio experiment: for small job sets, compare
  SRTG admission counts against an offline greedy-optimal or ILP baseline.

### Framing update

> “SRTG is an online heuristic scheduler. We prove per-job admission soundness
> and provide empirical approximation ratios on small instances. Global
> utilization bounds, competitive ratios, and NP-hardness proofs are left as
> future theory because the general problem is online interval scheduling with
> release times, deadlines, and rigid resource demands.”

### Research extension

- Derive a competitive ratio or lower bound for the rigid-job online admission
  problem under specific SRTG-like policies.
- Derive utilization bounds for restricted job classes (unit execution time,
  harmonic GCU requirements, slack-bounded arrivals).

---

## 2. GCU abstraction ignores contention

### Current state

The methodology assumes two jobs on disjoint GCU sets do not interfere. This
is only true for compute-bound kernels; memory-bound kernels contend for GPU
memory bandwidth, L2 cache, and PCIe.

### Improvement

- Add a validation subsection to the paper reporting AMD CU-mask experiments
  on gfx1151: two compute-bound synthetic kernels on disjoint CU sets should
  show execution times close to isolated runs. Include raw numbers and a
  tolerance threshold.
- Add a synthetic experiment where two memory-bound kernels are co-scheduled,
  demonstrating slowdown. This establishes the boundary of the assumption.

### Framing update

> “The homogeneous-GCU, no-contention assumption is validated for compute-bound
> kernels on AMD ROCm hardware. Memory-bandwidth contention is a known
> limitation; the methodology does not currently guarantee deadlines for
> memory-bound workloads.”

### Research extension

- Add a bandwidth-aware admission model (issue #59). A job profile would
  include a memory-bandwidth demand in addition to GCU demand, and admission
  would enforce both GCU and bandwidth budgets over time.
- Validate the bandwidth model on discrete GPUs with PCIe and on-chip memory
  controllers.

---

## 3. Execution-time model lacks transfer modeling

### Current state

CPU-GPU data-transfer time is folded into a single measured number. Transfer
and compute are not modeled as separate phases with distinct resource needs.

### Improvement

- Extend the job model to three phases: HtoD transfer, compute, DtoH transfer.
  The admission test reserves GCUs only during the compute phase but enforces
  the full transfer-compute-transfer span against the deadline.
- Add a small wrapper in `SRTG-JobCreator` that lets users specify transfer
  and compute times independently, or derive them from a profile.
- Add an experiment showing how separating transfer from compute changes
  admission decisions, especially when transfers can overlap.

### Framing update

> “The execution-time model is extended to transfer-compute-transfer phases.
> This is a minor refinement of the same admission logic and better reflects
> discrete-GPU behavior.”

### Research extension

- Model PCIe bandwidth and pinned-memory contention as a separate admission
  resource, allowing overlap-aware scheduling.
- Profile real workloads to validate that transfer and compute times are stable
  enough to separate in this way.

---

## 4. No comparison with alternative admission policies

### Current state

The paper compares only SRTG Mode 1 through Mode 5. There is no comparison
against standard scheduling baselines, so it is hard to judge whether ALAP +
bias scheduling actually helps.

### Improvement

Implement the following baselines using the existing simulator infrastructure:

- **Greedy first-fit** — for each arriving job, find the earliest slot on any
  available GCU subset; reject if none.
- **EDF-on-GCUs** — among ready jobs, pick the one with earliest deadline and
  schedule it as early as possible on a feasible GCU subset.
- **Serialized GPU** — run one job at a time on all GCUs, dispatching in FIFO
  or EDF order; this measures the value of spatial multitasking.
- **Offline oracle** — for small job sets, solve the admission problem with an
  ILP or exhaustive search to bound optimality.

Run all baselines on the same synthetic job sets generated by
`SRTG-JobCreator`.

### Framing update

> “SRTG is compared against first-fit, EDF-on-GCUs, serialized-GPU, and an
> offline oracle on identical synthetic workloads. This isolates the
> contribution of event-aware ALAP reservations and bias scheduling.”

### Research extension

- Compare against NVIDIA MPS / CUDA stream scheduling and AMD ROCm queue
  scheduling on real hardware.
- Compare against recent GPU scheduling policies from the literature
  (TimeGraph, RGEM, GPUSync) in simulation by modeling their constraints.

---

## 5. Compute-intensity classification is coarse

### Current state

Mode 3–5 classify jobs as compute-intensive using a single percentage threshold
of total GCUs. This ignores deadline slack and job duration.

### Improvement

- Replace the single threshold with a density-based or multi-factor classifier:
  - **Density** = (GCU count × execution time) / deadline window.
  - **Slack ratio** = (deadline − arrival − execution time) / execution time.
- Mark a job as compute-intensive only if it is both relatively large *and*
  has enough slack to be delayed to an ALAP slot.
- Run the existing GCU-limit sweep again with the new classifier and compare.

### Framing update

> “The compute-intensity bias is refined from a single GCU-percentage
> threshold to a job-density or size-plus-slack criterion. This better
> captures which jobs are likely to fragment the schedule.”

### Research extension

- Learn the classifier from workload traces using a small tuning dataset.
- Explore adaptive classification: update the threshold online based on recent
  arrival mix and GPU utilization.

---

## 6. CPU-fallback path is a black box

### Current state

Rejected jobs are returned to the CPU scheduler, but the methodology does not
model CPU capacity, CPU execution time, or the system-level deadline miss rate.

### Improvement

- Add a simple CPU scheduler model to the evaluation harness: a single EDF
  queue with capacity *C* and per-job CPU execution times.
- Report **system-level schedulability**: fraction of jobs that meet deadlines
  on either GPU or CPU.
- Show how GPU admission rate and system-level schedulability differ under
  different CPU capacities.

### Framing update

> “SRTG is an admission filter for the GPU. The evaluation models the CPU
> fallback as an EDF queue with known capacity and reports end-to-end
> schedulability, not just GPU acceptance.”

### Research extension

- Co-design the CPU scheduler interface so rejected jobs carry GPU-fallback
  metadata (e.g., earliest time the GPU could have taken them) to inform CPU
  priority.
- Study whether keeping a job on the CPU versus sending it back to the GPU
  later is better under deadline pressure.

---

## 7. No priority or value model

### Current state

All jobs are treated equally. There is no mechanism to preferentially admit
high-value jobs or drop low-value jobs during overload.

### Improvement

- Add a `job_priority` or `job_value` field to the job description.
- Modify admission ordering to use value density:
  `value / (GCU_count × execution_time)` or `value / deadline_window`.
- Add an overload rule: if a high-value job arrives and cannot be admitted,
  consider revoking the lowest-value admitted job whose deadline still permits
  re-execution elsewhere.

### Framing update

> “A weighted admission variant orders jobs by value density and can revoke
> low-value admissions under overload. This extends SRTG to mixed-criticality
> workloads.”

### Research extension

- Prove properties of value-maximizing admission under rigid jobs.
- Add support for job chains where later jobs inherit priority from earlier
  stages of a pipeline.

---

## 8. Workloads lack correlation, burstiness, and dependencies

### Current state

The job generator produces independent random arrivals, which does not match
the bursty, correlated workloads the paper motivates (vision pipelines, sensor
fusion, checkout queues).

### Improvement

- Extend `SRTG-JobCreator` to generate **burst-mode arrivals**: alternating
  high-lambda and low-lambda phases.
- Add **frame-based workloads**: each frame releases a short sequence of jobs
  with tight deadlines, modeling a vision pipeline.
- Add a workload driven by a real or realistic trace (even a small one) to
  complement synthetic sweeps.

### Framing update

> “Validation includes independent synthetic arrivals, burst-phase workloads,
> and frame-based job sequences. DAG-structured jobs with precedence
> constraints are out of scope in the current methodology.”

### Research extension

- Extend SRTG to DAGs: a job is released only after its predecessors finish;
  admission decisions must account for predecessor completion time.
- Add phase-aware admission that predicts upcoming bursts and reserves GCU
  capacity proactively.

---

## 9. Statistical execution-time model lacks detail

### Current state

The paper says execution time is “two standard deviations from the mean” but
provides no sample size, distribution shape, or justification for 2σ.

### Improvement

- Document the profiling protocol: number of runs, warmup, outlier removal,
  and whether transfer time is included.
- Report the coefficient of variation and the largest observed deviation for
  representative kernels.
- Compare the admission rate under `mean + 1σ`, `mean + 2σ`, and `mean + 3σ`
  to show sensitivity.

### Framing update

> “Execution times are obtained from an a-priori profiling harness and stored
> as `mean + 2σ`. This is a statistical estimate, not a safe WCET. We report
> sensitivity to the sigma multiplier and the coefficient of variation of the
> measured kernels.”

### Research extension

- Explore conservative bounds such as `mean + kσ` with online adaptation,
  or empirical maximum with outliers trimmed.
- Study how execution-time prediction errors affect deadline miss rates in a
  closed-loop simulation.

---

## 10. Mode 5 does not match the paper specification

### Current state

`Optimize Compute Intensive` reservation compaction and multi-gap backfill
were described in the paper but not implemented in the simulator at the time
of the framing document.

### Improvement

- Implement multi-gap backfill for Mode 4/5 (issue #45).
- Implement reservation compaction / `Optimize Compute Intensive` (issue
  #44).
- Add regression tests that compare Mode 5 against Mode 4 to quantify the
  improvement from compaction.

### Framing update

> “The current implementation of Mode 5 includes event-aware scheduling, bias,
> and non-compute-intensive gap-filling. Reservation compaction is now
> implemented and evaluated; the paper’s full Mode 5 specification is
> reproduced.”

### Research extension

- Design compaction policies that are provably safe (they never make an
  existing schedule infeasible).
- Evaluate compaction cost versus benefit across lambda and GCU-count ranges.

---

## 11. Even/odd GCU rule is overstated as universal

### Current state

The paper treats even GCU requests as inherently more efficient, but the
framing document shows this is a NVIDIA SM-alignment/packaging constraint,
while AMD CU masking is flexible.

### Improvement

- Add a note in the paper distinguishing vendor behavior:
  - NVIDIA: persistent thread blocks and SM grouping make even requests
    pack better.
  - AMD: CU masks support odd and non-contiguous allocations uniformly.
- Update `SRTG-JobCreator` to allow an `--architecture AMD|NVIDIA` flag that
  enforces or relaxes the even-request rule.

### Framing update

> “The even-GCU preference is a NVIDIA SM-alignment constraint, not a
> universal GPU property. On AMD, odd and non-contiguous CU-mask allocations
> are valid and perform uniformly on the tested architecture.”

### Research extension

- Derive formal packing-efficiency bounds for NVIDIA SM groups versus AMD
  CU-mask flexibility.
- Explore if non-power-of-two GPU configurations (e.g., harvested chips)
  require a more general packing model.

---

## 12. Evaluation metric is one-dimensional

### Current state

The primary metric is “average percentage of jobs scheduled on the GPU.”
Deadline misses, response time, CPU fallback, and energy are not reported.

### Improvement

Add the following metrics to the result-analysis tool:

- **GPU deadline miss rate** among admitted jobs.
- **System-level deadline miss rate** including CPU fallback.
- **Average response time** (completion − release) and **tardiness**
  (max(0, completion − deadline)).
- **GPU utilization** over time.
- **CPU fallback rate** and **CPU queue overflow rate** under the CPU model.

### Framing update

> “Evaluation reports GPU admission rate, deadline miss rate, response time,
> tardiness, GPU utilization, and CPU fallback behavior. This gives a
> multi-dimensional view of scheduler quality.”

### Research extension

- Add energy/perf metrics: measure whether higher GPU concurrency reduces
  total system energy for a given workload.
- Study fairness across job classes.

---

## Priority order of improvements

If effort is limited, the highest-impact changes are:

1. **Add baseline comparisons** (issue #4 in this document). This is pure
   experimentation and immediately puts SRTG in context.
2. **Refine the evaluation metrics** (issue #12). Adds rigor without touching
   the core scheduler.
3. **Separate transfer-compute-transfer phases** (issue #3). A small model
   change that improves realism.
4. **Refine the compute-intensity classifier** (issue #5). A local policy
   change with potentially broad impact.
5. **Formalize the admission soundness lemma** (issue #1). Low-effort theory
   that clarifies correctness.

The longer-term research extensions are:

- Bandwidth-aware admission (contention model).
- DAG and dependency support.
- Theoretical competitive-ratio / utilization-bound analysis.
- Live GPU dispatch bridge and real-trace validation.

---

## Suggested addition to RESEARCH_FRAMING.md

Add a new section, **“Methodology improvements available without redesign,”
that references this document and summarizes which weaknesses are:

- fixable with small tweaks (baseline comparison, metrics, transfer phases,
  classifier),
- fixable with framing updates (scope honesty, even/odd GCU rule,
  CPU-fallback model),
- requiring research extensions (bandwidth model, DAGs, theory).

This makes the project’s status explicit and helps readers distinguish
between presentable advances and future work.

---

*Created: 2026-12-16*
*Purpose: methodology strengthening and honest scope framing for SRTG-Schedule*
