#!/usr/bin/env python3
"""Regression test for over-requested GCUs.

When a job requests more GCUs than the scheduler was configured with (--p),
all modes must reject the job to CPU and exit 0. This used to crash Modes 2-4
with exit 255 because the AEAP path left the job unscheduled and corrupted the
processorsAvailable accounting.
"""

import argparse
import csv
import os
import subprocess
import sys
import tempfile


def write_jobs(path):
    with open(path, "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(
            [
                "Job ID",
                "GCUs Required",
                "Execution Time",
                "DeadLine",
                "Lastest Time Schedulable",
                "GCUs Req High",
                "GCUs Req Medium",
                "GCUs Req Low",
                "ET High",
                "ET Medium",
                "ET Low",
                "Deadline Flexibility",
            ]
        )
        # Request 18 GCUs but scheduler only has 16.
        w.writerow([0, 18, 10, 100, 0, 18, 9, 4, 10, 20, 40, 20])


def write_releases(path):
    with open(path, "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["Job Release Time", "Num Jobs Released"])
        w.writerow([0, 1])


def parse_summary(stdout):
    summary = {"total": None, "gpu": None, "cpu": None, "gcus": None}
    for line in stdout.splitlines():
        m = __import__("re").search(r"Total Jobs Scheduled\s*--\s*(\d+)", line)
        if m:
            summary["total"] = int(m.group(1))
        m = __import__("re").search(r"GPU Scheduled Jobs\s*--\s*(\d+)", line)
        if m:
            summary["gpu"] = int(m.group(1))
        m = __import__("re").search(r"Jobs Sent Back To CPU\s*--\s*(\d+)", line)
        if m:
            summary["cpu"] = int(m.group(1))
        m = __import__("re").search(r"GCUs Available\s*--\s*(\d+)", line)
        if m:
            summary["gcus"] = int(m.group(1))
    return summary


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--exe", required=True, help="Path to SRTG-Scheduler executable")
    args = parser.parse_args()

    work = tempfile.mkdtemp()
    jobs_path = os.path.join(work, "jobs.csv")
    releases_path = os.path.join(work, "releases.csv")
    write_jobs(jobs_path)
    write_releases(releases_path)

    failures = []
    for mode in range(1, 6):
        cmd = [
            args.exe,
            "--j", jobs_path,
            "--r", releases_path,
            "--m", str(mode),
            "--p", "16",
            "--method", "0",
        ]
        result = subprocess.run(
            cmd,
            env={**os.environ, "RTGS_DEBUG_MSG": "0"},
            capture_output=True,
            text=True,
            timeout=60,
            cwd=work,
        )
        summary = parse_summary(result.stdout + result.stderr)
        if result.returncode != 0:
            failures.append(f"mode={mode}: exit {result.returncode}, expected 0")
            continue
        if summary.get("cpu") != 1:
            failures.append(
                f"mode={mode}: expected 1 CPU job, got total={summary.get('total')} gpu={summary.get('gpu')} cpu={summary.get('cpu')}"
            )

    if failures:
        print("FAIL:")
        for f in failures:
            print(f"  {f}")
        return 1

    print("PASS: all modes handle over-requested GCUs correctly")
    return 0


if __name__ == "__main__":
    sys.exit(main())
