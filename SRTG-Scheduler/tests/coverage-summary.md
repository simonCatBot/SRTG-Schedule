# Code Coverage Summary

Generated locally with `lcov` after running the full `testScripts/runCodeCoverage.sh`
extensive test suite on a coverage-enabled build.

## Overall

| Metric   | Coverage |
|----------|----------|
| Lines    | 94.0 %   |
| Functions| 98.4 %   |

## Per-file line coverage

| File                       | Coverage |
|----------------------------|----------|
| RTG-scheduler.c            | 100.0 %  |
| RTGS-AEAP.c                | 100.0 %  |
| RTGS-AEAP_ALAP_improve.c   | 0.0 %    |
| RTGS-AEAP_ALT.c            | 82.2 %   |
| RTGS-ALAP.c                | 100.0 %  |
| RTGS-ALAP_ALT.c            | 98.3 %   |
| RTGS-ALAP_improve.c        | 95.7 %   |
| RTGS-dispatch.c            | 84.2 %   |
| RTGS-entry.c               | 100.0 %  |
| RTGS-file_handler.c        | 100.0 %  |
| RTGS-functions.c           | 98.2 %   |
| RTGS-helper_functions.c    | 89.5 %   |
| RTGS-mode_1.c              | 94.1 %   |
| RTGS-mode_2.c              | 93.2 %   |
| RTGS-mode_3.c              | 97.5 %   |
| RTGS-mode_4.c              | 97.2 %   |
| RTGS-mode_5.c              | 92.1 %   |
| RTGS-queue_handler.c       | 94.4 %   |

## Notes

- `RTGS-AEAP_ALAP_improve.c` is currently unused (it implements the
  `AEAP_ALAP_improve` method referenced by Mode 5 but is not wired into
  the main scheduler path). This is tracked as a separate issue.
- The GitHub Actions workflow uploads the full HTML coverage report as an
  artifact after every run.
