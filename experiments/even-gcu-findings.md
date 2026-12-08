# Even vs Random GCU Verification — Initial Findings

## Paper claim (Section VI-E)

> "This experiment demonstrates that jobs requesting for an even number of
> GCUs can be more tightly packed on the GPU when compared to jobs that
> request any random number of GCUs. So, assigning an even number of GCUs at
> all times may be more efficient."

The comparison in Figures 11 and 12 is between:
- **even**: jobs must request an even number of GCUs
- **random/mixed**: jobs may request any random number of GCUs (may be odd)

The setup follows Section VI-B: x-axis = number of jobs in set (100, 200,
..., 1000), fixed lambda 0.5 and 1.0, 16 GCUs, 60% delay schedule GCU limit.

## Experiment

Script: `experiments/even_vs_odd_gcu.py`

Ran with 3 seeds per (lambda, num_jobs, bias) point, comparing even vs mixed.

## Result

No systematic even-GCU advantage was observed. The even vs random differences
are small (a few percentage points), mode-dependent, and within seed-to-seed
noise:

- **Mode 2** is the only mode where even is consistently slightly better than
  random (matches paper's simpler modes observation).
- **Modes 3, 4, 5** often show random/mixed **equal or slightly better** than
  even.
- **Mode 1** shows no difference.
- The dominant effects are lambda and mode choice, not GCU parity. **This does
not invalidate the paper's even-GCU rule for NVIDIA hardware.** NVIDIA SMs are
aligned in pairs/groups (2 or 8 SMs), so odd GCU requests are impractical on
NVIDIA. The abstract simulator, however, has no alignment constraint and the
paper's bin-packing claim does not generalize to the current AMD-flexible
simulator model.

## Likely reasons the current simulator does not reproduce the paper

1. **Execution time is coupled to GCU count in the synthetic job creator.**
   ```python
   numGCUsInverseVar = float(1)/numGCUs
   executionTime = random.randint(numGCUs, max(numGCUs, int(random.expovariate(numGCUsInverseVar))))
   ```
   Changing GCU bias also changes the distribution of execution times, which
   confounds any pure bin-packing comparison.

2. **Even bias excludes max_gcu.** The current job creator generates even GCUs
   as `randrange(2, maxGCUs, 2)`, so with `max_gcu=16` even jobs are capped at
   14 GCUs, while mixed jobs can request up to 15 GCUs. This is not a matched
   comparison.

3. **Sample variance dominates.** With only 3 seeds per point, job-set variance
   is larger than the even/random effect.

4. **The paper measured execution times on real hardware.** The synthetic job
   creator is a later simulation convenience and may not preserve the paper's
   actual workload characteristics.

## Conclusion

- The even-GCU rule is a **valid NVIDIA hardware requirement**, not a
  simulator-level universal truth.
- On **AMD**, odd GCU counts are valid and should remain supported.
- The current abstract simulator has no alignment model, so the paper's
  even-vs-random bin-packing claim does not reproduce cleanly.
- Issue #57 should be narrowed to NVIDIA-specific GCU alignment enforcement in
  the dispatch bridge, not a generic simulator option.

## Next step

Narrow issue #57 to "NVIDIA dispatch bridge: enforce even-GCU / SM-alignment
constraints", and keep AMD open.
