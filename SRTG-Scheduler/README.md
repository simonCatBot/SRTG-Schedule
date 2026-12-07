[![Build Status](https://github.com/simonCatBot/SRTG-Schedule/actions/workflows/build-and-test.yml/badge.svg?branch=version-2.0)](https://github.com/simonCatBot/SRTG-Schedule/actions/workflows/build-and-test.yml)
[![codecov](https://codecov.io/gh/kiritigowda/SRTG-Schedule/branch/master/graph/badge.svg)](https://codecov.io/gh/kiritigowda/SRTG-Schedule)

# Dynamic Schedule Management Framework For GPUs

## Soft-Real-Time GPU Scheduler

SRTG-Scheduler is a dynamic scheduler for aperiodic soft-real-time jobs on GPU based architectures, with a simple, easy-to-use command-line interface (CLI). The project is provided under the [MIT license](https://opensource.org/licenses/MIT). It is currently supported on Windows, Linux, and macOS platforms.

The SRTG-Scheduler itself resides on the CPU. When a GPU compatible job is released, it is sent to the SRTG-scheduler, which checks if this job can be executed on the GPU before its deadline. If yes, the scheduler *plans* the offload. In the intended deployment the job is then executed on the GPU; in this repository the scheduler runs as a simulator and the actual GPU launch bridge is a separate runtime component.

The scheduler is **non-preemptive** and jobs are treated as **rigid** (fixed GCU count and fixed duration). It attempts to keep every accepted GPU job within its deadline, but it does not provide a formal schedulability guarantee; it is a heuristic soft-real-time scheduler.

<p align="center"><img width="100%" src="../documents/images/RTG_Scheduler_block_diagram.png" /></p>

The scheduler supports multiple policies for scheduling aperiodic soft-real-time jobs on the GPU, captured via five different modes.

* **Mode 1** - Greedy Schedule
* **Mode 2** - Event Aware Schedule
* **Mode 3** - Event Aware Schedule with Bias
* **Mode 4** - Event Aware Schedule with Bias and Bias Prediction
* **Mode 5** - Event Aware Schedule with Bias and Improved Bias Prediction

The scheduler also supports multiple methods to enhance the modes.

* **Method 0** - Base Scheduler Method
* **Method 1** - Enhanced Scheduler Method
* **Method 2** - Enhanced with varying quality of services Scheduler Method

**Input:** **Aperiodic Soft-Real-Time** jobs compatible with GPU execution

## Build and Test

### Requirements

* CMake 3.10 or newer
* C99-compatible compiler (GCC, Clang, MSVC)
* Python 3 (for regression and randomized tests)

### Linux / macOS

```bash
cd SRTG-Scheduler
mkdir build
cd build
cmake ..
cmake --build . -- -j$(nproc)
ctest --output-on-failure
```

### Windows

```cmd
cd SRTG-Scheduler
mkdir build
cd build
cmake ..
cmake --build . --config Release
ctest -C Release --output-on-failure
```

### Test coverage (local)

```bash
cd SRTG-Scheduler
mkdir build-coverage
cd build-coverage
cmake -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_FLAGS="--coverage -O0" -DCMAKE_CXX_FLAGS="--coverage -O0" ..
cmake --build . -- -j$(nproc)
ctest
bash ../testScripts/runCodeCoverage.sh
bash ../testScripts/runMethodCoverage.sh
lcov --directory . --capture --output-file coverage.info
lcov --remove coverage.info '/usr/*' --output-file coverage.info
lcov --remove coverage.info '*/tests/*' --output-file coverage.info
lcov --summary coverage.info
```

The CI target is **100% function coverage** and **>90% line coverage** on scheduler source files (system headers and test sources excluded).

## Architecture and Data Structures

### Main loop

The scheduler runs a discrete-time main loop from `present_time = 0` to `MAX_RUN_TIME`. At each tick it:

1. Frees GCUs from jobs that have completed (`Retrieve_processors`).
2. Dispatches any jobs queued for the current time (`Dispatch_queued_kernels`).
3. Schedules newly released jobs through the active mode's book-keeper.

A job is either scheduled on the GPU or sent to the CPU (`schedule_hardware = 2`).

### Core data structures

| Structure | Purpose |
|-----------|---------|
| `jobAttributes` | Static per-job data (GCU requests high/medium/low, execution times, deadline, result fields). |
| `jobReleaseInfo` | Maps release times to the number of jobs released. |
| `scheduledResourceNode` | Tracks GPU allocations and future dispatch queue entries. |
| `genericBackupNode` | Temporary undo/backup list and the global ALAP reservation list (`GLOBAL_preScheduleList`). |
| `SchedulerContext` | Consolidated scheduler state: max processors, delay limit, GCU counters, debug level, method, pre-schedule list, timeline. |
| `runningJobNode` | Jobs currently executing on the GPU, keyed by completion time. |
| `dispatchQueueNode` | Jobs queued for future dispatch, keyed by scheduled release time. |
| `RTGS_ModeDispatch` | Function-pointer table used by all modes to share the core `RTGS_book_keeper` admission-control flow while plugging in mode-specific ALAP/AEAP/advanced helpers. |

## Scheduler Modes

### Mode 1 - Greedy Schedule

Schedules a job immediately if enough GCUs are currently available and it will finish before its deadline. Otherwise the job is rejected to the CPU.

<p align="center"><img width="60%" src="../documents/images/algo/mode_1.png"/></p>

### Mode 2 - Event Aware Schedule

If a job cannot run immediately, Mode 2 looks into the future to find the earliest time when enough GCUs will be available and reserves that slot. Jobs are then dispatched at their reserved time.

<p align="center"><img width="60%" src="../documents/images/algo/mode_2.png" /></p>

### Mode 3 - Event Aware Schedule With Bias

Adds a bias based on the **delay schedule GCU limit**. Jobs requesting fewer GCUs than the limit are treated as non-compute-intensive and scheduled as early as possible. Jobs requesting at least the limit are treated as compute-intensive and scheduled as late as possible (ALAP) to preserve GCUs for bursty arrivals.

<p align="center"><img width="60%" src="../documents/images/algo/mode_3.png" /></p>

### Mode 4 - Event Aware Schedule with Bias and Bias Prediction

Like Mode 3, but attempts to fill gaps left by compute-intensive ALAP reservations with non-compute-intensive jobs using `AEAP_advanced`. This is a basic bin-packing/filler optimization.

<p align="center"><img width="60%" src="../documents/images/algo/mode_4.png" /></p>

### Mode 5 - Event Aware Schedule with Bias and Improved Bias Prediction

Like Mode 4, but also invokes the `AEAP_ALAP_improve` gap-filler when the base book-keeper rejects a non-compute-intensive job to the CPU. The improver tries to back-fill the rejected job into the gap before the first ALAP reservation. Mode 5 also uses the enhanced method (Methods 1 and 2) to retry rejected jobs with medium/low GCU-time configurations.

<p align="center"><img width="60%" src="../documents/images/algo/mode_5.png" /></p>

## Scheduler Methods

* **Method 0** - Base: use the requested high GCU count and high execution time.
* **Method 1** - Enhanced: if a job fails with its high configuration, retry with the medium configuration; if that fails, retry with the low configuration.
* **Method 2** - Enhanced with varying quality of services: similar to Method 1, but the scheduler can trade deadline flexibility (`deadline_flexibility`) against the lower-processor retry configurations.

## SRTG-Scheduler Usage

### Linux / macOS
```
./SRTG-Scheduler [options] --j <jobs_file.csv>
                           --r <Release_Time_file.csv>
                           --m <mode>
                           --p <max_processors>
                           --d <delay_limit_percentage>
                           --simulation <1/0>
                           --gpu <AMD/NVIDIA>
                           --method <0/1/2>
```

### Windows
```
SRTG-Scheduler.exe [options] --j <jobs_file.csv>
                             --r <Release_Time_file.csv>
                             --m <mode>
                             --p <max_processors>
                             --d <delay_limit_percentage>
                             --simulation <1/0>
                             --gpu <AMD/NVIDIA>
                             --method <0/1/2>
```

### Scheduler Options Supported
```
        --h/--help      -- Show full help
        --v/--verbose   -- Show detailed messages
```

### Scheduler Parameters
```
        --j/--jobs                 -- Jobs to be scheduled [required]
        --r/--releaseTimes         -- Release times for the jobs [required]
        --m/--mode                 -- Scheduler Mode [optional - default:5]
        --p/--maxProcessors        -- Max processors available on the GPU [optional - default:16]
        --d/--delayLimitPercentage -- Delay Schedule processor limit in percentage [optional - default:60]
        --s/--simulation           -- Simulation mode turn ON/OFF [optional - default:ON]
        --g/--gpu                  -- Jobs scheduled on hardware <AMD/NVIDIA> [optional - default:OFF]
        --method                   -- Scheduler method [optional - default:0]
```

### Scheduler Policies -- The Modes Supported: <mode option>
```
        1 - Greedy Schedule
        2 - Event Aware Scheduler
        3 - Event Aware Scheduler with Bias
        4 - Event Aware Scheduler with Bias and Bias Prediction
        5 - Event Aware Scheduler with Bias and Improved Bias Prediction
```

### Scheduler Methods -- The Methods Supported: <method option>
```
        0 - Base Scheduler Method
        1 - Enhanced Scheduler Method
        2 - Enhanced with varying quality of services Scheduler Method
```

### A-periodic Jobs -- The Jobs File is the list of Jobs to be scheduled: <jobs_file.csv>
```
        Jid     - Job ID
        Pn      - Processors Needed (high / default)
        Texe    - Execution Time (high / default)
        Td      - Deadline
        Tlts    - Latest Time Schedulable on the GPU
        Ph      - Processors Needed High
        Pm      - Processors Needed Medium
        Pl      - Processors Needed Low
        Th      - Execution Time High
        Tm      - Execution Time Medium
        Tl      - Execution Time Low
        DF      - Deadline Flexibility

        "Jid, Pn, Texe, Td, Tlts, Ph, Pm, Pl, Th, Tm, Tl, DF"
```

### A-periodic Job Release Times -- The Release Time File has the list of release times of the kernels: <Release_Time_file.csv>
```
        Tr      - Release Time
        Jr      - Number of jobs released

        "Tr, Jr"
```

## Current Limitations

* **Simulation only.** The scheduler decides *when* and *how many* GCUs each job receives. It does not contain the runtime code that translates those decisions into actual AMD CU masks or NVIDIA persistent thread-block launches on a live GPU.
* **Release batch size.** At most two jobs can be released at the same time tick; larger batches are not supported.
* **No formal schedulability guarantee.** Admission decisions are heuristic; accepted GPU jobs are verified against their deadlines, but the scheduler does not prove that all deadlines are met before dispatch.
* **Mode-specific helpers.** Modes 3 and 4 still use their own ALAP/AEAP helper implementations alongside the shared `RTGS_book_keeper` core.

## SRTG-JobCreator

We have developed a comprehensive job set creator tool, SRTG-JobCreator, that generates aperiodic soft-real-time job sets and associated data based on parameters such as job arrival rates, number of GCUs available, even/odd GCU requests and delay schedule GCU limit.

## SRTG-ResultAnalysis

Once the jobs are scheduled and the schedule data is obtained from SRTG-Scheduler, we use a result analysis tool, [SRTG-ResultAnalysis](SRTG-ResultAnalysis) to generate relevant data plots and provide insights into the results.

<p align="center"><img width="80%" src="SRTG-ResultAnalysis/srtg-results-images/srtg-result-1.png" /></p>

<p align="center"><img width="80%" src="SRTG-ResultAnalysis/srtg-results-images/srtg-result-3.png" /></p>

<p align="center"><img width="80%" src="SRTG-ResultAnalysis/srtg-results-images/srtg-result-4.png" /></p>

## Testing and Coverage

The test suite includes:

* Unit tests for individual helper functions and edge cases (`tests/test_*.c`).
* Mode regression tests over aperiodic CSV datasets (`tests/run_mode_tests.py`).
* Randomized invariant tests (`tests/test_invariants.py`) that verify:
  * GPU + CPU jobs equal the total number of jobs,
  * GPU jobs never exceed available GCUs,
  * every GPU job completes by its deadline,
  * final free GCUs equal the configured maximum.
* Stress tests for 100 and 200 job sets (`tests/stress_test.py`).
* CLI argument tests covering `--help`, error paths, and hardware-readiness stub (`tests/test_cli_args.py`).

See `tests/coverage-summary.md` for the latest measured coverage numbers and instructions on how to regenerate them.
