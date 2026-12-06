# Code Coverage Summary

Generated locally with `lcov` after running the full `testScripts/runCodeCoverage.sh`
extensive test suite plus the `testScripts/runMethodCoverage.sh` method supplement
and the new CTest unit tests on a coverage-enabled build.

## Overall

| Metric   | Coverage |
|----------|----------|
| Lines    | 94.4 %   |
| Functions| 100 %    |

## Per-file line coverage

| File                       | Coverage |
|----------------------------|----------|
| RTG-scheduler.c            | 100.0 %  |
| RTGS-AEAP.c                | 100.0 %  |
| RTGS-ALAP.c                | 100.0 %  |
| RTGS-entry.c               | 100.0 %  |
| RTGS-file_handler.c        | 100.0 %  |
| RTGS-ALAP_ALT.c            | 98.3 %   |
| RTGS-functions.c           | 98.2 %   |
| RTGS-mode_3.c              | 97.5 %   |
| RTGS-mode_4.c              | 97.2 %   |
| RTGS-ALAP_improve.c        | 95.7 %   |
| RTGS-mode_1.c              | 94.1 %   |
| RTGS-queue_handler.c       | 94.4 %   |
| RTGS-mode_2.c              | 93.2 %   |
| RTGS-mode_5.c              | 93.1 %   |
| RTGS-helper_functions.c    | 90.5 %   |
| RTGS-dispatch.c            | 84.2 %   |
| RTGS-AEAP_ALT.c            | 82.7 %   |
| RTGS-AEAP_ALAP_improve.c   | 100.0 %  |

## Notes

- `RTGS-AEAP_ALAP_improve.c` is now covered by a direct unit test; the function
  is still not wired into the main scheduler path (issue #1).
- The GitHub Actions workflow uploads the full HTML coverage report as an
  artifact after every run.
- Remaining uncovered lines are mostly defensive error branches in
  `RTGS-AEAP_ALT.c`, `RTGS-dispatch.c`, and `RTGS-helper_functions.c` that
  require either read-only filesystems or very specific scheduler state to
  trigger.
