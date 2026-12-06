#!/bin/bash
# Supplementary coverage script: exercise methods 1 and 2 across modes
# and data sets to cover enhanced scheduling paths.

set -e

SCHEDULER=./bin/SRTG-Scheduler
DATA=bin/testData

export RTGS_DEBUG_MSG=3

# Method 1 (enhanced) across modes 1-5 and 99
for mode in 1 2 3 4 5 99; do
    $SCHEDULER --j $DATA/set1-jobs.txt --r $DATA/set1-jobReleaseTimes.txt --m $mode --method 1
    $SCHEDULER --j $DATA/aperiodic-set-0-syntheticJobs.csv --r $DATA/aperiodic-set-0-syntheticJobReleaseTimes.csv --m $mode --method 1
done

# Method 2 (enhanced with varying QoS) across modes 1-5 and 99
for mode in 1 2 3 4 5 99; do
    $SCHEDULER --j $DATA/set2-jobs.txt --r $DATA/set2-jobReleaseTimes.txt --m $mode --method 2
    $SCHEDULER --j $DATA/aperiodic-set-0-syntheticJobs.csv --r $DATA/aperiodic-set-0-syntheticJobReleaseTimes.csv --m $mode --method 2
done

echo "Method coverage script completed"
