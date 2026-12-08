# Dynamic schedule management framework

## A-periodic soft-real-time jobs on GPU based architectures

### Graphics Processing Units in Real-Time

Graphics Processing Units (GPUs) are computational powerhouses that were originally designed for accelerating graphics applications. However, in recent years, there has been a tremendous increase in support for general-purpose computing on GPUs (GPGPU). GPU based architectures provide unprecedented magnitudes of computation at a fraction of the power used by traditional CPU based architectures. As real-time systems integrate more and more functionality, GPU based architectures are very attractive for their deployment.

Based on where they are located and how they are used in a computing system, GPUs may be broadly classified into discrete GPUs (dGPUs), integrated GPUs (iGPUs), virtual GPUs (vGPU), and external GPUs (eGPUs). Personal computers generally use either discrete, also known as dedicated, GPUs (dGPUs) or integrated, also known as shared or unified memory architecture, GPUs (iGPUs).<a href="#note1" id="note1ref"><sup>[1]</sup></a>

### Real-Time Systems

In a real-time system, predictability and meeting temporal requirements are much more important than raw performance. While some real-time jobs may benefit from the performance that all cores of the GPU can provide, most jobs may require only a subset of cores to successfully meet their temporal requirements. In this work, we implement concurrent scheduling of a-periodic soft-real-time jobs on a GPU based platform. We target dGPUs as they are widely used.

<p align="center"><img width="60%" src="documents/images/RTGS-ConcurrentJobExecution.PNG" /></p>

### Real-Time Jobs

In real-time jobs, the concept of a deadline is fundamental, i.e., a real-time compute workload must finish its execution and generate the results to be consumed by another real-time compute workload. These jobs are generally termed as hard or soft real-time jobs based on their deadline fulfillment requirement. This concept of the deadline is achievable because these jobs have a very reliable execution time. To achieve reliable execution time one needs to get accurate estimates of the worst-case execution time (WCET) of the job for specific hardware architectures. Another major differentiating characteristic of the hard or soft real-time job is the priority of jobs, which means that a job with a higher priority has the right to execute before the job with a lower priority. These characteristics of the real-time jobs must be met to deploy them safely on a GPU based architecture.

### GPU Compatible Jobs

Jobs, also known as **kernels**, that are dispatched to the GPU for execution are usually jobs that involve performing the same set of operations on large volumes of data, i.e., jobs that map to a Single Instruction stream, Multiple Data stream (SIMD) model of parallelism. The GPU executes such jobs by launching many typically independent threads that perform a sequence of operations on a single data element. This feature allows GPUs to get unprecedented speed-ups when compared to other types of processors.

Not all jobs can be off-loaded onto the GPU. The jobs marked for GPU off-load need to have very low or no divergence in the execution flow. This classification of a job as GPU compatible or GPU non-compatible needs to be done before we start the application. GPU non-compatible jobs are scheduled exclusively on the CPU. GPU compatible jobs are sent to the SRTG-Scheduler for evaluation; if the scheduler cannot admit a job to the GPU, the job is returned to the CPU scheduler for CPU execution.

### GPU Challenges

#### Worst-Case Execution Time

To the best of our knowledge, no technique produces safe estimates of the worst-case execution time or WCET of jobs for GPU based architectures.

#### Job Preemption

Features that allow GPUs to get unprecedented speed-ups also make it challenging to safely preempt a job. When a job is preempted, its context needs to be stored so that the job can resume execution from the point at which it was preempted. However, on GPUs, there is no known method to safely store the context of each executing thread. This makes preemption of a GPU job infeasible --- the job would essentially have to be restarted and intermediate results discarded. In early versions of GPU platforms, only one instruction stream or function represented by a kernel could execute on a GPU at any given time, regardless of GPU utilization.

#### CPU-GPU Data Transfers

The data transfers between the CPU and GPU happen over the PCI-e bus.

### Role in the System

Most real-time systems already employ a strong CPU scheduler (single-core or multi-core). The SRTG-Scheduler is designed as a **companion GPU admission scheduler**, not as a replacement for that CPU scheduler. It is invoked only when a released job is marked GPU-compatible. The SRTG-Scheduler then decides whether the job can be safely off-loaded to the GPU while preserving its deadline. Jobs that are not GPU-compatible, or that the GPU scheduler cannot admit, are returned to the existing CPU scheduler. By moving suitable work to the GPU, the SRTG-Scheduler frees CPU capacity so the primary CPU scheduler can accept more CPU-bound and non-GPU real-time jobs.

### Motivation

Our motivation is to use the SRTG-Scheduler in a system that has both CPU and GPU. This system could handle the large compute workload generated by a plethora of sensors used in today's real-time applications. By effectively off-loading as many jobs as possible onto the GPU, the scheduler can keep the CPU open for additional compute, while optimizing the GPU usage.

### What is Novel

Traditional GPU runtime systems allocate the entire GPU to a single kernel or rely on time slicing at kernel granularity. In contrast, the SRTG scheduler treats the GPU as a set of **GPU Compute Units (GCUs)** and schedules multiple independent kernels **concurrently** on disjoint GCU subsets. The scheduler is **online** and **non-preemptive**: jobs arrive aperiodically and must be admitted or rejected immediately, without knowledge of future arrivals, and once a job begins GPU execution it runs to completion.

The key novelties are:

1. **GCU-level spatial multitasking for aperiodic soft-real-time jobs.** Each job requests a fixed number of GCUs and an execution time; the scheduler decides whether the job can be placed on the GPU while preserving its deadline, possibly alongside other already-admitted jobs.
2. **Event-aware scheduling (EAS).** Rather than greedily executing jobs as early as possible, the scheduler uses *As Late As Possible* (ALAP) reservations for compute-intensive jobs. ALAP reservations hold GCUs until a job's latest possible start time, leaving early gaps that can be back-filled with smaller, less-critical jobs.
3. **Bias scheduling (BS).** Compute-intensive jobs are biased toward later execution (ALAP), while non-compute-intensive jobs are biased toward early execution (immediate or AEAP). This bias reduces fragmentation and increases the number of jobs that can be admitted.
4. **Improved bias prediction (Modes 4 and 5).** When a non-compute-intensive job is rejected by the base admission test, the scheduler tries to back-fill it into gaps before ALAP reservations (paper functions *Optimize Non Compute Intensive*). The current implementation fills the gap before the **first** ALAP reservation; filling multiple successive gaps is future work.
5. **Compute-intensive reservation compaction (Mode 5).** The paper also defines an *Optimize Compute Intensive* step that moves ALAP reservations earlier to close gaps and create more scheduling opportunities. This step is **not yet implemented** in the current repository and is tracked in issue #37.
6. **Varying quality of service (VQS).** Each job can be provided with high, medium, and low GCU-time configurations. Method 2 allows the scheduler to relax a job's deadline within a configurable per-job flexibility percentage (read from the job file) and try a configuration that still meets the relaxed deadline, trading quality of service for schedulability.
7. **Statistical execution-time model.** Because safe WCET is unavailable for GPUs, the framework uses a-priori profiling to produce a mean + 2σ execution-time estimate per job per GCU count. The estimate includes kernel execution and PCIe data-transfer time.

### Solution

#### Worst-Case Execution Time

The generation of accurate WCET for aperiodic soft real-time jobs on GPU using conventional methods is not feasible. Hence, we use a statistical analysis method to estimate execution time for jobs on the GPU. The jobs are forced to execute on a fixed number of GCUs and the execution time is measured over many runs for each job. The standard deviation is used to quantify the amount of dispersion of run-time data across all runs for each job; we observed low standard deviation when jobs are running on a fixed number of GCUs, indicating that the observed run times tend to be close to the mean.

To obtain a tighter statistical execution-time estimate we do not use the mean. Instead we use a value two standard deviations above the mean. Because the jobs have a normal distribution with low standard deviation, choosing a value two standard deviations above the mean covers a very high percentage of outliers, giving a more accurate bound on execution time. With this premise, we can safely estimate execution time for a job with any fixed number of GCUs allocated to it, and ensure that a job meets its deadline by allocating the job its appropriate share of GCUs.

**Hardware-specific profiling is required.** Execution time on a fixed GCU count depends on the target GPU architecture, memory bandwidth, cache hierarchy, and whether the device is an APU or a discrete GPU. The scheduler itself is hardware-agnostic and takes profiled execution times as inputs; the a-priori profiling harness that produces the mean+2σ tables is a separate, device-specific component.

#### Job Preemption

Once the GPU scheduler accepts a job, the job will not be preempted or sent back to the CPU scheduler, thus eliminating the concern about non-preemptivity.

#### CPU-GPU Data Transfers

The statistical analysis method to estimate execution time for jobs on the GPU includes the PCI-e data transfer times, hence addressing the data transfers.

### Scheduler Core

The scheduler maintains three main timelines:

* **`processorsAllocatedList`** — GCUs currently in use and their release times.
* **`jobScheduledQueueList`** — AEAP jobs that have been admitted but whose release time is in the future.
* **`GLOBAL_preScheduleList`** — ALAP reservations (future GCU reservations for compute-intensive jobs).

At each time tick the scheduler releases newly arrived jobs, dispatches queued jobs whose release time has come, frees GCUs of completed jobs, and then tries to admit the new jobs using the selected mode and method.

Admission checks use the rigid job model: a job needs `processor_req` GCUs continuously for `execution_time` time units, must start no earlier than its release time, and must finish no later than its deadline (or deadline plus delay limit for Method 2).

When two jobs are released at the same time tick, the scheduler processes them in **earliest-deadline-first (EDF)** order: the job with the earlier deadline is considered first. This tie-breaking reduces the chance that a tight-deadline job is blocked by a looser-deadline job.

### Scheduler Modes

The SRTG-Scheduler exposes five scheduling modes and three methods. The modes define the admission and reservation strategy; the methods define the GCU-time configuration space available to the scheduler.

**Compute-intensity classification (Delay Schedule GCU Limit).**

A job is classified as **compute-intensive** when its GCU requirement is greater than or equal to the *Delay Schedule GCU Limit* (`GLOBAL_DELAY_SCHEDULE_PROCESSOR_LIMIT`). The default limit is 60% of the total GPU GCUs and is configurable via the `--delayLimitPercentage` / `--d` CLI option. Compute-intensive jobs are biased toward late execution via ALAP reservations; non-compute-intensive jobs are scheduled via AEAP or immediate dispatch.

**Modes:**

* **Mode 1 — Greedy.** Jobs are scheduled as early as possible subject only to available GCUs and deadlines.
* **Mode 2 — Event-aware schedule (EAS).** Uses ALAP reservations for compute-intensive jobs and AEAP dispatch for non-compute-intensive jobs, reducing fragmentation.
* **Mode 3 — Event-aware schedule with bias (BS).** Extends Mode 2 with the explicit Delay Schedule GCU Limit bias: compute-intensive jobs are scheduled as late as possible, while non-compute-intensive jobs are scheduled as early as possible.
* **Mode 4 — Event-aware schedule with bias and bias prediction.** Adds *Optimize Non Compute Intensive*: back-filling of non-compute-intensive jobs into gaps before ALAP reservations.
* **Mode 5 — Event-aware schedule with bias and improved bias prediction.** Adds the `AEAP_ALAP_improve` gap-filler and enhanced-method retries (Methods 1 and 2) for jobs initially rejected to the CPU. The paper's *Optimize Compute Intensive* step, which moves ALAP reservations earlier to close gaps, is not yet implemented.

**Methods:**

* **Method 0 — Base.** Jobs are scheduled at their requested high GCU-time configuration only.
* **Method 1 — Enhanced.** The scheduler may also attempt medium/low GCU-time configurations.
* **Method 2 — Enhanced with varying quality of service (VQS).** The scheduler may use medium/low GCU-time configurations and may relax each job's deadline by the percentage stored in the job file's `deadline_flexibility` field, trading QoS for schedulability.

### Our Approach

More and more GPUs are being integrated into traditional CPU based architectural systems. As real-time systems integrate more and more functionality, GPU based architectures are very attractive for their deployment. But if the software support for the GPU off-load is limited or non-existent, a lot of computing is under-utilized. The GPU compute is also power-efficient, which makes it more attractive to offload as many jobs as possible onto the GPU and minimize the power utilization.

<p align="center"><img width="70%" src="documents/images/RTG-Scheduler.PNG" /></p>

Our scheduling framework resides on a CPU core and dispatches kernels to the GPU.

<p align="center"><img width="100%" src="documents/images/RTG_Scheduler_block_diagram.png" /></p>

### Implementation Status

The current repository contains the **scheduler/simulator** core. The scheduler takes job attributes (arrival time, deadline, GCU requirement, **profiled execution time**) as inputs and produces a schedule. The following components are defined by the paper but are intended to be supplied by separate runtime or tooling layers in future releases:

* **A-priori profiling harness** — automated collection of mean + 2σ execution-time estimates for each job at each candidate GCU count **on the target device**. This is device-specific; execution time depends on GPU architecture, memory bandwidth, cache hierarchy, and APU vs dGPU memory model, so it cannot be generalized across devices.
* **Live GPU dispatch bridge** — translation of scheduler GCU decisions into actual kernel launches and data transfers on a physical GPU.
* **CPU scheduler integration** — the scheduler returns rejected jobs to the CPU; a full CPU scheduler is outside the current scope.

Issue #37 tracks the longer-term algorithmic and runtime gaps, including:

* multi-gap *Optimize Non Compute Intensive* backfilling,
* *Optimize Compute Intensive* ALAP-reservation compaction (Mode 5),
* ALAP look-ahead across known future releases,
* a-priori profiling harness,
* hardware-specific enforcement (AMD CU masking / NVIDIA persistent thread blocks).

**note:**

* <a id="note1" href="#note1ref"><sup>[1]</sup></a> The disparity in the nomenclature of these GPUs is due to the fact that naming conventions of GPUs are dependent on their manufacturers.
