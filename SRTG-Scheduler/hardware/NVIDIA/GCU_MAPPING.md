# SRTG GCU Mapping to NVIDIA/CUDA Streaming Multiprocessors

## Overview

The SRTG-Scheduler uses an abstract **GPU Compute Unit (GCU)** as the smallest
schedulable unit of GPU capacity. This document maps that abstraction to the
concrete NVIDIA/CUDA mechanisms that enforce spatial partitioning of
Streaming Multiprocessors (SMs).

This is a **theoretical mapping**. We do not currently have access to an NVIDIA
GPU for validation; the conclusions are based on the CUDA 13.x Programming Guide,
the CUDA Runtime/Driver API reference, and third-party research on NVIDIA SM
partitioning. A future PR should add measured validation once hardware is
available.

## What is a GCU in SRTG?

In the scheduler:

- A job declares `processor_req`: the number of GCUs it needs.
- A job declares `execution_time`: how long it will occupy those GCUs.
- The GPU has a configurable `max_gcu` capacity.
- Multiple jobs can run concurrently if their GCU allocations are disjoint and
each job finishes by its deadline.

## Mapping to NVIDIA

### Hardware unit

NVIDIA GPUs expose a set of Streaming Multiprocessors (SMs). CUDA reports the
count via:

```cpp
cudaDeviceProp prop;
cudaGetDeviceProperties(&prop, deviceId);
int totalSMs = prop.multiProcessorCount;  // e.g., 132 on GH200, 148 on Blackwell
```

For the SRTG-Scheduler:

```
max_gcu = prop.multiProcessorCount
1 GCU = 1 NVIDIA SM = 1 unit in the green-context SM resource split
```

### SM partitioning mechanisms

Three mechanisms can enforce GCU isolation on NVIDIA:

| Mechanism | Era / GPUs | Granularity | Notes |
|-----------|------------|-------------|-------|
| Persistent thread blocks | Original SRTG paper (Fermi era) | 1 SM via controlled block count | Requires kernel modification / no-op threads; outdated |
| `libsmctrl` TPC masks | CC 3.5 – 8.9, CUDA 6.5 – 12.x | 1 TPC ≈ 2 SMs | Third-party, undocumented API; pre-Green Context |
| CUDA **Green Contexts** | CUDA 13.1+, CC 7.x+ | 1 SM requested, but aligned to architecture rules | Official, no kernel modifications, recommended for new work |

### Why the paper required even GCU counts

Section VI-E of the SRTG paper states that all experiments used even GCU
requests. The cleanest interpretation, given the hardware dispatch targets, is
that this rule is **primarily a NVIDIA packaging/alignment constraint**, not a
universal algorithmic requirement:

1. **NVIDIA hardware alignment** — NVIDIA GPUs expose an even number of SMs
   (typically powers of two). Green-context partitions must round up to
   architecture-specific SM multiples (2 SMs on CC 7.x/8.x; 8 SMs on CC 9.0+ by
   default, or 2 SMs with the `IGNORE_SM_COSCHEDULING` flag). The paper's
   persistent-thread-block implementation also used block sizes tuned to fill
   exactly one GCU, so an odd GCU request would leave a partially occupied GCU.
2. **TPC/group packing** — On many NVIDIA architectures SMs are grouped
   (e.g., 2 SMs per TPC). Odd GCU counts can straddle group boundaries and
   complicate mask construction.

On **AMD**, odd GCU counts are technically valid. The current AMD validation
confirmed that single CU-mask bits work uniformly and that non-contiguous
masks with the same bit count perform like contiguous masks. Therefore the
scheduler should remain hardware-agnostic and accept any integer `processor_req`;
the NVIDIA dispatch bridge is the place to enforce even-GCU alignment if the
target device requires it.

The SRTG paper's even-GCU claim should be treated as a **valid observation for
NVIDIA-class hardware partitioning**, not as a simulator-level truth that must
hold on every GPU architecture.

## CUDA Green Contexts (recommended path)

Starting with CUDA 13.1, NVIDIA provides green contexts to partition SMs and
workqueues. A kernel launched on a stream created from a green context can
only use the SMs assigned to that context.

### Typical flow

```cpp
// 1. Query the full SM resource on the device
cudaDevResource allSMs {};
cudaDeviceGetDevResource(deviceId, &allSMs, cudaDevResourceTypeSm);

// 2. Split off the desired number of SMs for this job
cudaDevSmResourceGroupParams params {};
params.smCount = job_gcu_count;  // must satisfy alignment rules

cudaDevResource jobRes {}, remainderRes {};
cudaDevSmResourceSplit(&jobRes, 1, &allSMs, &remainderRes, 0, &params);

// 3. Create a green context and a stream
cudaDevResourceDesc desc {};
cudaDevResourceGenerateDesc(&desc, 1, &jobRes);

cudaGreenCtx_t greenCtx;
cudaGreenCtxCreate(&greenCtx, desc, deviceId, 0);

cudaStream_t stream;
cudaGreenCtxStreamCreate(&stream, greenCtx, cudaStreamNonBlocking);

// 4. Launch the kernel on the partitioned stream
myKernel<<<grid, block, 0, stream>>>(...);
cudaStreamSynchronize(stream);
```

### SM alignment constraints

`cudaDevSmResourceSplit` requires the requested `smCount` to satisfy
architecture-specific alignment. From the CUDA documentation:

| Compute capability | Default alignment | Minimum partition |
|--------------------|-------------------|-------------------|
| 7.x, 8.x, Tegra | multiple of **2** SMs | 2 SMs |
| 9.0+ (Hopper, Blackwell, ...) | multiple of **8** SMs | 8 SMs |

With the `CU_DEV_SM_RESOURCE_SPLIT_IGNORE_SM_COSCHEDULING` flag, CC 9.0+ can
lower alignment to a multiple of **2** SMs, but thread-block cluster features
are lost.

### Consequence for GCU mapping

- On **CC 7.x / 8.x**, a job requesting `N` GCUs must be rounded up to the
  nearest multiple of 2 SMs.
- On **CC 9.0+ default**, a job requesting `N` GCUs must be rounded up to the
  nearest multiple of 8 SMs.
- With `IGNORE_SM_COSCHEDULING`, a CC 9.0+ job can be rounded up to the nearest
  multiple of 2 SMs.

Examples for CC 9.0+ default:

| Requested GCUs | Allocated SMs | Effective GCUs | Waste |
|---------------:|--------------:|---------------:|------:|
| 1 | 8 | 8 | 7 |
| 4 | 8 | 8 | 4 |
| 8 | 8 | 8 | 0 |
| 9 | 16 | 16 | 7 |
| 16 | 16 | 16 | 0 |

### Workqueue partitioning

Green contexts can also partition **workqueues**. This matters because two
streams in the same context may share a workqueue and serialize even if their
SM sets are disjoint. The scheduler's bridge should create each job's stream
from its own green context (or from contexts with non-overlapping workqueues)
if true concurrency is required.

## `libsmctrl` fallback (older NVIDIA GPUs)

For GPUs or driver/toolkit combinations that do not support green contexts,
`libsmctrl` provides a well-known alternative. It sets a TPC disable mask at
application, stream, or per-kernel granularity.

- On most modern GPUs, **1 TPC = 2 SMs**.
- The smallest practical partition is therefore 2 SMs (1 TPC).
- Odd GCU requests again require rounding up to an even TPC count.

## GCU allocation example

If the scheduler admits:

- Job A: 4 GCUs, start at t=10, execution time 2.5 ms
- Job B: 8 GCUs, start at t=12, execution time 1.0 ms

On an NVIDIA CC 9.0+ GPU:

- Job A: allocate 8 SMs (4 requested → round up to alignment).
- Job B: allocate 8 SMs.

On an NVIDIA CC 7.x/8.x GPU or with `IGNORE_SM_COSCHEDULING`:

- Job A: allocate 4 SMs.
- Job B: allocate 8 SMs.

The dispatch bridge must build disjoint green-context SM resources for the two
jobs and create one stream per resource.

## Determining `max_gcu` at runtime

For hardware-accurate scheduling, the runtime should query the device:

```cpp
cudaDeviceProp prop;
cudaGetDeviceProperties(&prop, deviceId);
int runtimeMaxGcu = prop.multiProcessorCount;
```

If the scheduler is configured with a `max_gcu` larger than the device supports,
the dispatch bridge must clamp or reject the job.

## From GCU allocation to kernel dispatch

The dispatch bridge uses the scheduler output:

```
(job_id, start_time, gcu_count, execution_time)
```

and performs:

1. Query `sm.smCoscheduledAlignment` and `minSmPartitionSize` for the device.
2. Compute `allocated_sm_count = round_up(gcu_count, alignment)`.
3. Wait until `start_time`.
4. Create or reuse a green context with `allocated_sm_count` SMs.
5. Create a stream from that green context.
6. Launch the kernel on the stream.
7. Synchronize by `start_time + execution_time`.
8. Release the SM resource for future jobs.

The execution time stored in the scheduler job file should come from the
a-priori profiler and must be indexed by the **allocated** GCU count, not just
the requested count.

## Important caveats

### Alignment-induced over-provisioning

On CC 9.0+, a job requesting 1 GCU receives 8 SMs by default. The scheduler
and profiler must treat the job as occupying 8 GCUs; otherwise capacity is
wasted and deadlines may be missed.

### Single-context requirement

Both green contexts and `libsmctrl` operate within a single CUDA context. The
dispatch bridge must run all GPU jobs in one process/context. This matches the
SRTG single-dispatcher model.

### Kernel must expose enough parallelism

A job must launch enough thread blocks to keep all of its allocated SMs busy.
If the kernel has too few blocks, some SMs will be idle and the measured
execution time will not match the scheduler's prediction.

### Persistent thread blocks are outdated

The paper's original NVIDIA method (persistent thread blocks with no-op
threads) should be replaced by green contexts or `libsmctrl` in any new
implementation.

### PCIe transfer on dGPU

The current AMD validation was performed on an APU with unified memory. On a
discrete NVIDIA GPU, the profiler must measure `cudaMemcpy` upload/download time
and include it in the execution-time estimate.

## Relation to AMD

| Aspect | AMD | NVIDIA |
|--------|-----|--------|
| GCU unit | 1 CU-mask bit | 1 SM |
| `max_gcu` | `multiProcessorCount` | `multiProcessorCount` |
| Granularity | 1 bit = 1 compute unit | 1 SM, but aligned to 2 or 8 SMs |
| Odd GCU counts | Supported directly | Require rounding up |
| Mechanism | `hipExtStreamCreateWithCUMask` | CUDA Green Contexts / `libsmctrl` |
| Kernel modification | None | None (green contexts) |
| Validation status | Measured on gfx1151 | Theoretical only |

## Summary

The GCU abstraction is theoretically accurate for NVIDIA, but the mapping is
coarser and alignment-constrained compared to AMD. The paper's even-GCU design
choice is well matched to this constraint, but it is not strictly required by
the scheduling algorithm itself.

The scheduler can remain hardware-agnostic; the NVIDIA dispatch bridge must:

1. Round requested GCU counts up to the device's SM alignment.
2. Create per-job green contexts with the rounded SM count.
3. Index execution-time tables by the **allocated** GCU count.

Until validated on real NVIDIA hardware, this mapping should be treated as
**theoretically sound but experimentally unverified**.
