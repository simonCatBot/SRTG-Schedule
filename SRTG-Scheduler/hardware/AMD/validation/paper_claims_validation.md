# Mapping Paper Claims to AMD/ROCm Validation Evidence

This document maps the GPU-execution claims in Gowda & Ramaprasad,
"Dynamic schedule management framework for aperiodic soft-real-time jobs on
GPU based architectures" (2020), to the measurements collected in the
ROCm 10.2 validation campaign on the AMD Radeon 8060S (gfx1151, APU).

## Paper claims vs. measured evidence

| # | Paper claim | Evidence from AMD validation | Correlation |
|---|-------------|--------------------------------|-------------|
| 1 | A job can be mapped to a subset of GCUs. | `hipExtStreamCreateWithCUMask` successfully creates streams restricted to 1, 2, 4, 8, 10, 16, or 20 CUs. | **Positive** ✅ |
| 2 | Multiple kernels can execute concurrently on a single GPU if they use disjoint GCU subsets. | `concurrent_test.cpp`: two jobs on 10+10 CUs run concurrently in ~0.90 ms, faster than sequential execution (~0.94 ms). | **Positive** ✅ |
| 3 | GCUs are equivalent schedulable units; placement does not matter. | `cu_mask_investigation.cpp`: single-bit execution time is uniform across all 20 bits; non-contiguous 4-bit masks perform the same as contiguous 4-bit masks. | **Positive** ✅ |
| 4 | Execution time for a fixed job on a fixed GCU count is stable and can be profiled a-priori. | `wcet_validation.cpp` and `job_profiler.cpp`: standard deviation is very low (≤0.047 ms, typically 0.003–0.005 ms); `mean + 2σ` captures almost all observed values. | **Positive** ✅ |
| 5 | Different jobs have different GCU-time profiles. | `job_profiler.cpp`: vector_add vs. saxpy produce different execution times at the same GCU count. | **Positive** ✅ |
| 6 | Execution time scales with GCU count (more GCUs → faster). | `cu_mask_simple.cpp`: throughput scales roughly linearly up to ~8 CUs, then flattens near the APU memory-bandwidth ceiling. | **Positive, with saturation caveat** ⚠️ |
| 7 | Concurrent kernels do not interfere with each other. | Concurrent execution is faster than sequential, but the benefit is smaller than the sum of isolated runtimes because two memory-bound jobs still contend for shared memory bandwidth. | **Partial / bandwidth caveat** ⚠️ |
| 8 | Jobs that do not fit on the GPU are sent back to the CPU. | Not validated by this hardware campaign. The scheduler makes this decision; the runtime bridge would implement the fallback. | **Not tested** |
| 9 | NVIDIA persistent thread blocks enforce GCU isolation. | No NVIDIA hardware was available. This remains theoretical (see `hardware/NVIDIA/GCU_MAPPING.md`). | **Not tested** |
| 10 | PCIe transfer time should be included in execution-time profiles for dGPU systems. | APU unified memory means native PCIe transfers could not be measured. `job_profiler.cpp` includes a synthetic transfer-time knob as an approximation. | **Partial / needs dGPU** ⚠️ |

## Summary

The AMD validation provides **positive empirical support** for the core GCU
abstraction and concurrent-execution claims in the paper:

- The GCU abstraction maps cleanly to AMD CU-mask bits.
- Disjoint CU-mask execution is faster than sequential execution.
- Execution times are stable and profile-able with a `mean+2σ` model.
- Different jobs need different profiles.

The main caveats are:

1. **Memory-bandwidth saturation**: concurrent execution of two memory-bound jobs
   does not give a 2× speedup because they share memory bandwidth. The current
   scheduler assumes interference-free concurrency, which is only accurate for
   compute-bound workloads.

2. **APU vs. dGPU**: unified memory means we did not measure real PCIe transfer
   costs. A discrete GPU validation is needed for a complete dispatch-bridge
   design.

3. **NVIDIA-specific claims**: not validated because no NVIDIA GPU was
   available. The mapping is theoretical only.

## Implications for SRTG-Scheduler

- The scheduler's GCU model is **empirically reasonable on AMD**.
- A live AMD dispatch bridge can be built on `hipExtStreamCreateWithCUMask`.
- For memory-bound jobs, the scheduler should either:
  - use profiled execution times that already account for memory bandwidth, or
  - avoid scheduling multiple memory-bound jobs concurrently if their combined
    bandwidth exceeds the device limit.
- The `mean+2σ` statistical model is supported for soft real-time use, but it
  is not a hard WCET guarantee.
