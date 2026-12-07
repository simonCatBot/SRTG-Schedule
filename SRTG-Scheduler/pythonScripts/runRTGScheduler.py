# Copyright (c) 2017 - 2022 Kiriti Nagesh Gowda, Inc. All rights reserved.
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in
# all copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
# THE SOFTWARE.

import argparse
import os
import shutil
import subprocess
import sys

__author__ = "Kiriti Nagesh Gowda"
__copyright__ = "Copyright 2018 - 2022, Kiriti Nagesh Gowda - SRTG-Scheduler"
__license__ = "MIT"
__version__ = "1.2.2"
__maintainer__ = "Kiriti Nagesh Gowda"
__email__ = "Kiritigowda@gmail.com"
__status__ = "Shipping"

# import arguments
parser = argparse.ArgumentParser()
parser.add_argument('--jobs_directory', type=str, default='',
                    help='Jobs Directory - jobs file directory')
parser.add_argument('--jobset_name', type=str, default='',
                    help='Job set prefix name')
parser.add_argument('--num_jobset', type=int, default=100,
                    help='Number of job [type:INT range:1 to N] - optional (default:100)')
parser.add_argument('--method', type=int, default='2',
                    help='Scheduler Method [type:INT options:0/1/2] - optional (default:2)')
parser.add_argument('--scheduler_directory', type=str, default='',
                    help='Scheduler Directory - directory with SRTG-Scheduler')
parser.add_argument('--output_directory', type=str, default='',
                    help='Output Directory - directory to save scheduler summary & logs')
parser.add_argument('--max_gcus', type=int, default=16,
                    help='Max GCUs available [type:INT range:2 to N] - optional (default:16)')
parser.add_argument('--delay_schedule_limit', type=int, default=60,
                    help='Scheduler bias value in percentage [type:INT range:1 to 100] - optional (default:60)')
args = parser.parse_args()

JobSetDirectory = args.jobs_directory
jobSetName = args.jobset_name
numJobSet = args.num_jobset
Method = args.method
RTGSDirectory = args.scheduler_directory
OutputDirectory = args.output_directory
maxGUCs = args.max_gcus
delayScheduleLimit = args.delay_schedule_limit

if JobSetDirectory == '' or jobSetName == '' or numJobSet == -1 or RTGSDirectory == '' or OutputDirectory == '':
    print("ERROR - NO Arguments Passed, use --h option")
    sys.exit(1)

jobs_dir = os.path.abspath(os.path.expanduser(JobSetDirectory))
exe_dir = os.path.abspath(os.path.expanduser(RTGSDirectory))
output_dir = os.path.abspath(os.path.expanduser(OutputDirectory))

if not os.path.exists(jobs_dir):
    print("ERROR - No Job Directory")
    sys.exit(1)
if not os.path.exists(exe_dir):
    print("ERROR - No SRTG Scheduler Directory")
    sys.exit(1)
if not os.path.exists(output_dir):
    os.makedirs(output_dir)

# logs folder
logs_dir = os.path.join(output_dir, 'logs')
if not os.path.exists(logs_dir):
    os.makedirs(logs_dir)

# summary folder
summary_dir = os.path.join(output_dir, 'summary')
if not os.path.exists(summary_dir):
    os.makedirs(summary_dir)

# save log files
logFileFolder = os.path.join(logs_dir, jobSetName)
if not os.path.exists(logFileFolder):
    os.makedirs(logFileFolder)

scheduler_exe = os.path.join(exe_dir, 'SRTG-Scheduler')
if not os.path.exists(scheduler_exe):
    print("ERROR - SRTG-Scheduler executable not found at " + scheduler_exe)
    sys.exit(1)

# num job sets required to be created
for s in range(numJobSet):
    jobs_file = os.path.join(jobs_dir, '{}-{}-syntheticJobs.csv'.format(jobSetName, s))
    releases_file = os.path.join(jobs_dir, '{}-{}-syntheticJobReleaseTimes.csv'.format(jobSetName, s))
    log_file = os.path.join(logFileFolder, 'outputSummary-{}.txt'.format(s))

    if not os.path.exists(jobs_file) or not os.path.exists(releases_file):
        print("ERROR - Missing job files for set {}".format(s))
        sys.exit(1)

    with open(log_file, 'w') as log_fp:
        result = subprocess.run(
            [scheduler_exe,
             '--j', jobs_file,
             '--r', releases_file,
             '--m', '99',
             '--method', str(Method),
             '--maxProcessors', str(maxGUCs),
             '--delayLimitPercentage', str(delayScheduleLimit)],
            stdout=log_fp,
            stderr=subprocess.STDOUT,
        )
        if result.returncode != 0:
            print("WARNING - scheduler returned {} for job set {}".format(result.returncode, s))

summaryFolder = os.path.join(os.getcwd(), 'RTGS-Summary')
if os.path.exists(summaryFolder):
    shutil.move(summaryFolder, os.path.join(summary_dir, 'RTGS-Summary-' + jobSetName))
else:
    print("ERROR - No RTGS-Summary Directory")
    sys.exit(-1)

print("\nrunRTGScheduler.py ran jobs successfully with Version-" + __version__ + "\n")
