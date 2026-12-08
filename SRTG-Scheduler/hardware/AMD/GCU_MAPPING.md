# SRTG GCU Mapping to AMD/HIP Compute Units

## Overview

The SRTG-Scheduler uses an abstract **GPU Compute Unit (GCU)** as the smallest
schedulable unit of GPU capacity. When the scheduler admits a job, it assigns
a fixed number of GCUs to that job for a fixed execution interval. This document
maps that abstraction to the concrete AMD/HIP mechanisms available in ROCm.

## What is a GCU in SRTG?

In the scheduler:

- A job declares `processor_req`: the number of GCUs it needs.
- A job declares `execution_time`: how long it will occupy those GCUs.
- The GPU has a configurable `max_gcu` capacity.
- Multiple jobs can run concurrently on the GPU if their GCU allocations are
disjoint and each job finishes by its deadline.

The GCU is a logical abstraction. On AMD hardware it maps to a single unit
reported by `hipDeviceProp_t::multiProcessorCount` and controlled by the
`hipExtStreamCreateWithCUMask` API.

## Mapping to AMD/HIP

### Hardware unit

AMD devices expose a set of multiprocessors. HIP reports the count via:

```cpp
hipDeviceProp_t prop;
hipGetDeviceProperties(&prop, deviceId);
int totalCUs = prop.multiProcessorCount;  // e.g., 20 on AMD Radeon 8060S
```

For the SRTG-Scheduler:

```
max_gcu = prop.multiProcessorCount
1 GCU = 1 HIP multiprocessor unit = 1 bit in the CU mask
```

There is **no inherent even-GCU requirement on AMD**. Single-bit masks,
odd-bit-count masks, and non-contiguous masks all behaved uniformly in
validation. NVIDIA-style SM-group alignment constraints do not apply here.
The scheduler core and the AMD bridge should therefore accept any integer
`processor_req` from 1 to `max_gcu` and map it directly to CU-mask bits. Even
GCU counts are only a portability convenience for users who also target
NVIDIA hardware.

### CU mask

ROCm provides `hipExtStreamCreateWithCUMask` to restrict a HIP stream to a
subset of multiprocessors. The mask is an array of `uint32_t` words; each
active bit enables one multiprocessor.

Example: allocate 4 GCUs to a stream on a 20-unit GPU.

```cpp
int totalCUs = 20;
int gcuCount = 4;
uint32_t words = (totalCUs + 31) / 32;   // 1 word for 20 CUs
std::vector<uint32_t> mask(words, 0);
for (int i = 0; i < gcuCount; ++i) {
    mask[i / 32] |= (1u << (i % 32));
}

hipStream_t stream;
hipExtStreamCreateWithCUMask(&stream, words, mask.data());
```

Bits may be chosen contiguously or scattered; performance is governed by the
number of set bits, not their position.

### GCU allocation example

If the scheduler admits:

- Job A: 4 GCUs, start at t=10, execution time 2.5 ms
- Job B: 8 GCUs, start at t=12, execution time 1.0 ms

The runtime bridge maps these to disjoint CU masks:

- Job A: bits `{0,1,2,3}`
- Job B: bits `{4,5,6,7,8,9,10,11}`

Both jobs can be in flight concurrently because their masks do not overlap.

## Validated behavior

Measurements on the AMD Radeon 8060S (gfx1151, 20 multiprocessors, ROCm 10.2)
confirm:

- Mask retrieval via `hipExtStreamGetCUMask` returns the same bits that were
  requested.
- A single-bit mask produces the same execution time regardless of which bit
  is set, confirming that every bit represents an equivalent schedulable unit.
- Execution time decreases monotonically as more bits are enabled, until the
  workload becomes memory-bandwidth limited.
- Non-contiguous masks with the same bit count perform the same as contiguous
  masks, so GCUs can be treated as a homogeneous pool.

See `validation_report.md` for the measured numbers.

## Determining `max_gcu` at runtime

The scheduler currently takes `max_gcu` from job-file metadata or CLI options.
For hardware-accurate scheduling, the runtime should override this with the
value from `hipGetDeviceProperties`:

```cpp
hipDeviceProp_t prop;
hipGetDeviceProperties(&prop, deviceId);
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

1. Wait until `start_time`.
2. Select `gcu_count` currently unused CU bits.
3. Create or reuse a HIP stream with that CU mask.
4. Launch the job kernel on the masked stream.
5. Synchronize by `start_time + execution_time`.
6. Release the CU bits for future jobs.

The execution time stored in the scheduler job file should come from the
a-priori profiler (`hardware/AMD/validation/job_profiler.cpp`), which measures
each job at each candidate GCU count and records `mean + 2σ`.

## Why profiling is mandatory

GPU performance is not architecture-independent. The same kernel on the same
GCU count can have very different execution times depending on:

- GPU architecture (RDNA vs CDNA vs older GCN)
- Number of available multiprocessors
- Memory bandwidth and cache hierarchy
- Whether the device is an APU with unified memory or a dGPU with discrete VRAM
- Kernel memory-access pattern and arithmetic intensity

Therefore, **the SRTG-Scheduler cannot assume a generic GCU-to-time formula**.
Every job intended for GPU offload must be profiled on the target device at
every candidate GCU count. The scheduler then uses those profiled `mean + 2σ`
execution times as inputs.

The scheduler itself remains hardware-agnostic; only the profiler and the
dispatch bridge are hardware-specific.

## Important caveats

### Memory-bandwidth saturation

Adding GCUs does not always reduce execution time proportionally. Once a job
becomes memory-bandwidth bound, additional compute units provide diminishing
returns. The profiler must measure real execution times rather than assuming
linear scaling.

### APU vs. dGPU

On an APU (such as the Radeon 8060S used for validation) device memory is shared
with the host, so there is no separate PCIe transfer. On a discrete GPU, the
profiler must also measure `hipMemcpy` time for input upload and result
download and include it in the execution-time estimate.

### Kernel must expose enough parallelism

A job must launch enough thread blocks to keep all of its assigned GCUs busy.
If the kernel has too few blocks, some masked GCUs will be idle and the measured
execution time will not match the scheduler's prediction.

### Thread-block placement

HIP places thread blocks onto the enabled multiprocessors automatically. The
dispatch bridge does not need to pin individual blocks; it only restricts the
stream to the allocated CU mask.

## Summary

| SRTG concept | AMD/HIP equivalent |
|--------------|--------------------|
| GCU          | One bit in CU mask; one `multiProcessorCount` unit |
| `max_gcu`    | `hipDeviceProp_t::multiProcessorCount` |
| GCU allocation | `hipExtStreamCreateWithCUMask` |
| Concurrent jobs | Multiple streams with disjoint CU masks |
| Execution-time estimate | Per-job, per-GCU-count `mean + 2σ` from profiler |

This mapping is the foundation for implementing the AMD live dispatch bridge
and for extending the scheduler with real hardware-aware admission.
