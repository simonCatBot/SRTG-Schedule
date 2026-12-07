# Code Coverage Summary

Generated locally with `lcov` after running the full `testScripts/runCodeCoverage.sh`
extensive test suite plus the `testScripts/runMethodCoverage.sh` method supplement
and the CTest unit tests on a coverage-enabled build.

## Overall

| Metric   | Coverage |
|----------|----------|
| Lines    | 94.2 %   |
| Functions| 100 %    |

## Per-file line coverage

| File                       | Coverage |
|----------------------------|----------|
| RTGS-functions.c           | 100.0 %  |
| RTGS-AEAP_ALAP_improve.c   | 100.0 %  |
| RTG-scheduler.c            | 100.0 %  |
| RTGS-ALAP.c                | 100.0 %  |
| RTGS-queue_handler.c       | 100.0 %  |
| RTGS-globals.c             | 100.0 %  |
| RTGS-AEAP.c                | 93.8 %   |
| RTGS-file_handler.c        | 95.6 %   |
| RTGS-ALAP_improve.c        | 96.2 %   |
| RTGS-mode_4.c              | 97.2 %   |
| RTGS-mode_3.c              | 97.3 %   |
| RTGS-entry.c               | 99.1 %   |
| RTGS-mode_2.c              | 92.7 %   |
| RTGS-mode_1.c              | 93.5 %   |
| RTGS-mode_5.c              | 93.1 %   |
| RTGS-dispatch.c            | 87.4 %   |
| RTGS-ALAP_ALT.c            | 94.8 %   |
| RTGS-AEAP_ALT.c            | 89.7 %   |
| RTGS-helper_functions.c    | 90.9 %   |
| RTGS-context.c             | 82.4 %   |

## Notes

- `RTGS-AEAP_ALAP_improve.c` is covered by a direct unit test; the function
  is still not wired into the main scheduler path (issue #1).
- The GitHub Actions workflow uploads the full HTML coverage report as an
  artifact after every run.
- Remaining uncovered lines are mostly defensive error branches and debug
  paths that require specific scheduler state or filesystem failures to trigger.
