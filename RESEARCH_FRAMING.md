# Research Framing for SRTG-Schedule

This document provides a concise, defensible framing of the SRTG-Schedule
project: the problem it solves, how it solves it, the assumptions it makes,
its limitations, and the claims of novelty that can be supported by the current
implementation and validation.

Use this document as a starting point for paper revisions, presentations,
thesis chapters, or reviewer responses.

---

## 1. Problem statement

Modern embedded and real-time systems must process increasingly large
compute workloads from sensors, vision pipelines, and machine-learning models.
Graphics Processing Units (GPUs) offer high throughput per watt, but three
fundamental mismatches make them hard to use in real-time systems:

1. **No safe WCET.** GPU kernels launch thousands of threads on hundreds of
   compute units. Existing worst-case execution-time (WCET) analysis does not
   reliably bound GPU kernel execution.
2. **No fine-grained preemption.** Once a kernel starts, it generally runs to
   completion, so a CPU-style priority scheduler cannot interrupt it.
3. **CPU-GPU data transfers.** Discrete GPUs require PCIe transfers whose time
   depends on bus contention and payload size.

Furthermore, most GPU runtimes allocate the *entire* GPU to one kernel at a
time. Many real-time jobs do not need the full GPU; they need only a subset of
compute units and could run concurrently with other jobs if the GPU were
spatially partitioned. Existing GPU multitasking mechanisms (NVIDIA MPS,
CUDA streams, AMD ROCm queues) enable some concurrency, but they do not
provide deadline-aware admission control or aperiodic soft-real-time
scheduling semantics.

Furthermore, most GPU runtimes allocate the *entire* GPU to one kernel at a
time. Many real-time jobs do not need the full GPU; they need only a subset of
compute units and could run concurrently with other jobs if the GPU were
partitioned.

**The concrete problem.** Schedule a stream of aperiodic, soft-real-time,
GPU-compatible jobs so that each job either (a) runs on a fixed subset of GPU
compute units for a fixed duration and finishes by its deadline, or (b) is
returned to the CPU scheduler if the GPU cannot accommodate it. The schedule
decision must be made online, without knowledge of future arrivals.

**What makes the problem distinct.** Unlike classical real-time scheduling,
the resource being allocated is *not* a single CPU but a set of identical
parallel units (GCUs). Jobs are *rigid* (fixed-size, fixed-duration) and
*non-preemptive*, so the problem is closer to online strip packing or
multiprocessor interval scheduling than to uniprocessor EDF. Unlike general
GPU multitasking, the scheduler must make admission/rejection decisions based
on deadlines and provide a predictable CPU-fallback path.

---

## 2. What SRTG does

SRTG-Schedule is a **companion GPU admission scheduler**. It sits alongside an
existing CPU real-time scheduler and decides, for each GPU-compatible job,
whether it can be safely off-loaded to the GPU.

### Core idea

Treat the GPU as a pool of indivisible **GPU Compute Units (GCUs)**. Each job
requests a fixed number of GCUs and a fixed execution time. The scheduler
admits jobs only when enough disjoint GCUs are available for the full
duration, allowing multiple jobs to execute **concurrently** on the same GPU.

The scheduler is **hardware-agnostic policy**. Vendor-specific mechanisms
(AMD CU masking, NVIDIA green contexts / persistent thread blocks, PCIe
transfers) are handled by separate profiling and dispatch-bridge layers. This
separation is intentional: the same admission logic can target different GPU
architectures once the device-specific bridge is provided.

### Key mechanisms

| Mechanism | Purpose |
|-----------|---------|
| **GCU abstraction** | Hides vendor-specific compute units (NVIDIA SMs, AMD CUs) behind a single integer `processor_req`. |
| **Event-aware scheduling (EAS)** | Compute-intensive jobs are reserved as late as possible (ALAP), leaving early gaps for smaller jobs. |
| **Bias scheduling (BS)** | The *delay schedule GCU limit* classifies jobs as compute- or non-compute-intensive and biases them toward late or early execution. |
| **Optimize Non Compute Intensive** | Back-fills non-compute-intensive jobs into gaps before ALAP reservations. |
| **Optimize Compute Intensive** *(paper only)* | Moves ALAP reservations earlier to close gaps and create more scheduling opportunities. *(Not yet implemented.)* |
| **Varying quality of service (VQS)** | Method 2 allows the scheduler to relax a job's deadline within a configurable percentage and try lower-GCU configurations. |
| **Statistical execution-time model** | Uses a-priori measured `mean + 2σ` per job per GCU count instead of an analytic WCET. |

### What the modes accomplish

The five modes form a progression from simple to sophisticated admission
heuristics:

- **Mode 1** establishes the greedy baseline: schedule as early as possible.
- **Mode 2** shows that event-aware ALAP reservations reduce fragmentation.
- **Mode 3** adds the compute-intensity bias, demonstrating that late
  execution of large jobs helps small jobs.
- **Mode 4** adds gap-filling, showing that early gaps can be exploited.
- **Mode 5** adds reservation compaction and QoS relaxation, targeting the
  highest admission rate at high arrival rates.

The modes are not arbitrary; each isolates one design choice and lets a user
or integrator choose the complexity/quality trade-off appropriate for their
workload.

### Inputs and outputs

**Inputs:** a set of jobs with arrival time, deadline, GCU requirement, and a
profiled execution-time table (possibly high/medium/low configurations).

**Output:** for each job, a decision — GPU schedule (start time, GCU count) or
CPU rejection — together with schedule statistics.

**Current status.** The repository released on `version-2.0` is a
**scheduler/simulator core**. It produces schedules from synthetic or
hand-provided job files. The live GPU dispatch bridge and the automated
a-priori profiler are future layers defined by the paper.

---

## 3. Assumptions

The following assumptions are explicit in the current model. Stating them
clearly helps reviewers and users understand the scope.

### Job model

1. **Rigid jobs.** Each job needs a fixed number of GCUs for a fixed duration.
   No preemption, migration, or dynamic GCU scaling during execution.
2. **Aperiodic arrivals.** Job release times are not known in advance; the
   scheduler is online.
3. **Soft deadlines.** Missing a deadline is undesirable but not catastrophic.
   The scheduler minimizes deadline misses but does not provide hard-real-time
   guarantees.
4. **GPU compatibility is decided externally.** A job is either GPU-compatible
   or not; the CPU scheduler handles non-compatible jobs.

### Execution-time model

5. **Profiled execution times.** The scheduler takes execution times as inputs
   from an a-priori profiling harness. The profile must be collected on the
   target device and include CPU-GPU transfer time.
6. **Stable distribution.** The profiling harness assumes execution times are
   sufficiently stable that `mean + 2σ` is a useful estimate. This is a
   statistical bound, not a safe WCET.

### Hardware model

7. **GCUs are homogeneous.** Any subset of `processor_req` GCUs is equivalent
   for scheduling purposes. Vendor-specific alignment constraints (e.g.,
   NVIDIA SM groups) are handled by the dispatch bridge, not the core
   scheduler.
8. **Interference-free concurrency.** The scheduler assumes two jobs on
   disjoint GCU sets do not slow each other down. This is accurate for
   compute-bound jobs but not for memory-bound jobs sharing memory bandwidth.
9. **No GPU preemption.** Once admitted, a job runs to completion.

### Justification of assumptions

- **Rigid jobs** matches the non-preemptive GPU kernel model. Once launched, a
  kernel's grid dimensions cannot change.
- **Aperiodic online arrivals** matches sensor/vision workloads where job
  release times depend on external events.
- **Soft deadlines** is the right scope when no safe WCET exists; a hard
  guarantee would require analytic bounds that are not currently available.
- **External GPU compatibility** reflects that not all code is SIMD-friendly
  or divergence-free.
- **Homogeneous GCUs** is supported by the AMD validation on gfx1151 but is an
  assumption that should be revisited on architectures with heterogeneous
  compute units or caches.
- **Interference-free concurrency** is reasonable for compute-bound kernels
  but must be relaxed for memory-bound kernels (see issue #59).

---

## 4. Theoretical soundness

### What is provable today

#### Admission correctness (soundness of a single admission)

Consider a job *j* with release time *r*, deadline *d*, GCU requirement *p*,
and profiled execution time *e*. If the scheduler admits *j* to start at time
*s* on a set of *p* GCUs, the admission test guarantees:

1. *s* ≥ *r* (the job does not start before release),
2. *p* GCUs are available at every time *t* in [*s*, *s + e*) (spatial
   isolation), and
3. *s + e* ≤ *d* (or *s + e* ≤ *d + δ* under Method 2 deadline flexibility
   *δ*).

Because the job is non-preemptive and has exclusive use of its GCUs for the
full interval, it finishes by the deadline. Therefore, **admission is
sound** with respect to the scheduler's internal model: every admitted job
meets its deadline *provided the profiled execution time e is accurate and no
external interference violates the spatial-isolation assumption*.

This is a *necessary-condition* check, not a *global optimality* guarantee. It
does not prove that admitting *j* leaves enough capacity for future jobs, nor
that rejecting *j* was unavoidable.

#### Spatial isolation on disjoint GCUs

The hardware mapping (AMD CU masking, NVIDIA green contexts / persistent
thread blocks) enforces that admitted jobs occupy disjoint compute units,
preventing one job from preempting or stealing compute resources from another.
The AMD validation confirmed that single-bit, odd-bit-count, and
non-contiguous CU-mask allocations behave uniformly, so the scheduler's
homogeneous-GCU assumption is empirically reasonable on that architecture.

#### EDF tie-breaking optimality

For the special case of a single GCU and jobs released at the same time,
earliest-deadline-first ordering is optimal for maximizing the number of
on-time jobs. SRTG extends this as a tie-breaker for simultaneous releases.

### What remains heuristic

- **No global feasibility or optimality guarantee.** The scheduler admits jobs
  greedily; it does not prove that the accepted set is globally optimal or
  even feasible given future arrivals.

- **No utilization bound or competitive ratio.** There is no proven bound on
  how many jobs SRTG schedules compared to an optimal offline scheduler.
  Deriving such a bound is future theoretical work.

- **No memory-bandwidth model.** Concurrent memory-bound jobs can miss
  deadlines due to shared bandwidth, but the scheduler does not account for
  this.

- **No priority handling.** All jobs are equally important; weighted or
  prioritized admission is not implemented.

- **`mean + 2σ` is not a WCET.** It covers ~97.7% of a normal distribution but
  provides no hard guarantee. It is a soft-real-time estimate, not a safe
  upper bound.

- **Modes 4 and 5 are heuristic extensions.** `AEAP_ALAP_improve` (Mode 4/5)
  fills only the first gap; Mode 5's `Optimize Compute Intensive`
  reservation compaction is not yet implemented. These modes are therefore
  not fully equivalent to the paper's specification.

---

## 5. Novelty

The SRTG framework is novel in five complementary ways.

### 5.1. GCU-level spatial multitasking for aperiodic soft-real-time jobs

Most GPU runtimes either serialize kernels or rely on hardware work queues
without deadline awareness. SRTG explicitly partitions the GPU into GCUs at
the **scheduler** level and admits multiple independent aperiodic jobs
concurrently, subject to deadlines and CPU-fallback semantics. The scheduler is
the decision layer; the runtime bridge enforces the partition.

### 5.2. Event-aware and bias scheduling on GPUs

SRTG introduces ALAP reservations and compute-intensity bias specifically to
reduce fragmentation when multiple rigid jobs share a spatially partitioned
GPU. The combination of EAS, BS, and gap-filling is designed for the
non-preemptive, multi-GCU admission problem, not for traditional CPU
scheduling.

### 5.3. Measurement-based statistical execution-time model

Because safe GPU WCET is unavailable, SRTG uses a-priori profiling to produce
`mean + 2σ` execution-time estimates per job per GCU count. The framework
separates the hardware-specific profiler from the hardware-agnostic scheduler,
allowing the same scheduler to target different GPU architectures.

### 5.4. Open-source companion scheduler architecture

SRTG is designed as a drop-in companion to an existing CPU scheduler, not a
replacement. It returns rejected jobs to the CPU scheduler and focuses
exclusively on GPU admission. This separation of concerns, combined with the
GCU abstraction, distinguishes it from monolithic CPU-GPU runtime systems.

### 5.5. Vendor-agnostic GCU abstraction grounded in real hardware mappings

Recent work in this repository mapped the abstract GCU to AMD CU-mask bits
(verified on ROCm 10.2) and to NVIDIA green-context SM partitions (theoretical
mapping). The even-GCU rule from the paper is now understood as a NVIDIA
SM-alignment/packaging requirement, while AMD remains flexible. This refines
the original paper's claim and makes the framework more precise.

---

## 6. Caveats and limitations

| Limitation | Impact | Mitigation / future work |
|------------|--------|--------------------------|
| 1 | **Mode 5 missing `Optimize Compute Intensive`** (#44) | Mode 5 does not fully implement the paper's algorithm. | Implement reservation compaction; evaluate the admission-rate improvement. |
| 2 | **`AEAP_ALAP_improve` only fills first gap** (#45) | Jobs that could fit in later gaps are rejected. | Extend to multiple gaps; benchmark improvement. |
| 3 | **Aggregate `processors_available` hides fragmentation** (#55) | Scheduler may reject schedulable jobs or assume a contiguous block. | Track per-GCU availability; evaluate fragmentation impact. |
| 4 | **Batch release limit of 2 jobs/tick** (#46) | Bursty arrivals beyond 2 jobs are not handled. | Generalize batch handling. |
| 5 | **No job priority** (#47) | Cannot preferentially admit high-value jobs. | Add weighted admission. |
| 6 | **No live GPU dispatch bridge** (#48) | The current tool is a simulator only. | Build AMD/NVIDIA dispatch bridges. |
| 7 | **No hardware-specific GCU enforcement** (#51) | `--gpu AMD/NVIDIA` is a stub. | Implement CU masking / green contexts. |
| 8 | **A-priori profiling harness missing** (#49) | Execution times are synthetic or hand-provided. | Build automated profiler. |
| 9 | **Memory-bandwidth contention unmodeled** (#59) | Concurrent memory-bound jobs may miss deadlines. | Add bandwidth-aware admission. |
| 10 | **APU-only validation** (#60) | Real PCIe transfer costs unmeasured. | Validate on discrete GPU. |
| 11 | **`mean + 2σ` is not a WCET** | No hard deadline guarantee. | Document as statistical bound; explore conservative bounds. |

---

## 7. Versatility and effectiveness

### Versatility for users and integrators

- **Vendor-agnostic core.** The scheduler uses only abstract GCU counts.
  Vendor-specific details are confined to dispatch-bridge and profiling layers.
- **Configurable modes and methods.** Five modes and three methods let a user
  trade simplicity for sophistication and QoS for schedulability. The modes
  form a clear progression, so an integrator can start with Mode 1 and move
  to Mode 5 only if the workload justifies the extra complexity.
- **Reproducible synthetic workloads.** `SRTG-JobCreator` generates job sets
  with controllable arrival rate (lambda), GCU count, job count, and GCU
  parity, enabling sensitivity studies that are reproducible across runs and
  machines.
- **Command-line interface.** The scheduler is packaged as a stand-alone binary
  with a simple CLI, so it can be integrated into larger build/test pipelines.
- **Hardware mapping docs.** AMD validation and NVIDIA theoretical mapping
  show how the abstract GCU model maps to real GPU mechanisms, making the
  framework actionable for both vendors.

### Effectiveness evidence

- **Simulation reproduction.** The current simulator reproduces the paper's
  qualitative trends: Mode 2 is best at low arrival rates; Mode 5 is most
  robust at high arrival rates. This confirms that the implemented heuristics
  behave as intended.
- **Hardware mechanism validation.** On AMD, CU masks enforce disjoint GCU
  allocation and concurrent execution is faster than sequential execution.
- **Statistical model support.** Measured execution times show low variance,
  supporting the `mean + 2σ` estimate.
- **Even-GCU reinterpretation.** Recent analysis showed that the paper's
  even-GCU rule is best understood as a NVIDIA SM-alignment/packaging
  constraint, not a universal simulator truth. AMD remains flexible. This
  refines the original framework and removes an overly restrictive assumption.

### Where effectiveness is not yet demonstrated

- End-to-end scheduling on a live GPU with real workloads.
- Deadline-miss rates on real-world traces.
- Comparison against alternative GPU scheduling policies.
- Power/energy measurements showing the expected efficiency gains.

---

## 8. Suggested framing for publications

When writing about SRTG, we recommend the following narrative:

> GPUs are attractive for real-time systems, but their lack of safe WCET,
> coarse-grained preemption, and CPU-GPU transfer costs make them difficult to
> schedule. We present SRTG, an open-source companion GPU admission scheduler
> that treats the GPU as a set of indivisible GCUs and admits multiple
> aperiodic soft-real-time jobs for concurrent execution. SRTG uses
> measurement-based `mean + 2σ` execution-time estimates, event-aware ALAP
> reservations, and bias scheduling to reduce fragmentation. We validate the
> GCU abstraction and concurrent-execution mechanism on AMD ROCm hardware,
> provide a theoretical mapping to NVIDIA mechanisms, and show that the
> paper's even-GCU rule is a NVIDIA alignment constraint rather than a
> universal requirement. The current release is a simulator core; live dispatch
> bridges and a full a-priori profiling harness are future work.

---

## 9. Future theoretical work

To strengthen the paper's theoretical foundation, the following are natural
next steps:

1. **Formalize the admission test** as a necessary and sufficient condition
   for a rigid job on a homogeneous GCU pool, ignoring future arrivals.
2. **Derive utilization bounds** for specific job classes (e.g., unit execution
   time, harmonic GCU requirements) under each SRTG mode.
3. **Derive a competitive ratio** or empirical approximation ratio against an
   offline optimal scheduler on synthetic workloads.
4. **Add a memory-bandwidth-aware admission model** so concurrency assumptions
   hold for memory-bound jobs.
5. **Extend the model to priorities** and prove weighted admission properties.
6. **Implement the missing Mode 5 components** (`Optimize Compute Intensive`,
   multi-gap backfill) so that the implemented scheduler matches the paper's
   specification and can be evaluated against it.

---

*Last updated: 2026-12-07*
