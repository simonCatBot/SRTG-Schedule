# Changelog

All notable changes since the [v1.1.0](https://github.com/simonCatBot/SRTG-Schedule/releases/tag/1.1.0) release.

## Unreleased

### Scheduler correctness
- Fix critical and medium-severity correctness bugs in scheduling core.
- Refactor core data structures: scheduler context, timeline, split resource nodes.
- Wire `AEAP_ALAP_improve` into Mode 5 and fix delay-limit default.
- Make `GLOBAL_CPU_JOBS--` idempotent in Mode 5 enhanced method.
- Extend idempotent CPU accounting to Modes 1-4 enhanced methods.
- Fix `AEAP_ALAP_improve` gap-end computation to also respect AEAP-queued dispatches.

### Scheduler architecture
- Parameterize book-keeper core via `RTGS_ModeDispatch` function-pointer table.
- Refactor Modes 3 and 4 book-keepers as thin wrappers around shared core.

### Testing
- Add randomized invariant tests (`test_invariants.py`, `generate_random_jobs.py`).
- Add stress tests (`stress_test.py`).
- Add CLI argument tests (`test_cli_args.py`).
- Add CTest registration for new Python-based tests.
- Achieve 100% function coverage and ~95% filtered line coverage on scheduler source.

### Build / tooling
- Fix build with modern CMake; bump minimum CMake version.
- Replace Travis CI with GitHub Actions workflow.
- Add `.gitignore` for build dirs, coverage artifacts, editor files, and experiment outputs.
- Rewrite `pythonScripts/runRTGScheduler.py` with `subprocess.run` and `os.path.join`.
- Fix profiler `delete[]` mismatch and shell-script typo.
- Add `--seed` option to all synthetic job creators for reproducible experiments.
- Add `experiments/recreate_paper_fig4.py` to recreate paper Figure 4 and analyze GPU utilization.

### Documentation / hygiene
- Rewrite `SRTG-Scheduler/README.md` with accurate build/test instructions and mode descriptions.
- Correct README simulator-scope and Mode 5 behavior descriptions.
- Remove temporary PR-body files, obsolete `.travis.yml`, and generated `coverage-summary.md`.
- Remove committed `.DS_Store` files.

### Issues closed
- #1, #2, #3, #16, #17, #18, #19, #20, #22, #23, #24, #28, #29, #30
