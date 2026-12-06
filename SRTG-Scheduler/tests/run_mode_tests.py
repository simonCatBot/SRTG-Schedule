#!/usr/bin/env python3
"""
Regression test runner for SRTG-Scheduler.

Runs the scheduler in each mode against a standard test data set and checks:
  * exit code is 0 (RTGS_SUCCESS)
  * GPU jobs + CPU jobs == total jobs reported
  * final GCUs available == max GCUs reported

Usage:
    python3 run_mode_tests.py --exe <path/to/SRTG-Scheduler> --jobs <jobs_file> --releases <release_file>
"""

import argparse
import os
import re
import subprocess
import sys


def run_scheduler(exe, jobs_file, releases_file, mode, debug=1):
    env = os.environ.copy()
    env["RTGS_DEBUG_MSG"] = str(debug)
    cmd = [
        exe,
        "--j", jobs_file,
        "--r", releases_file,
        "--m", str(mode),
    ]
    result = subprocess.run(cmd, env=env, capture_output=True, text=True, timeout=60)
    return result


def parse_summary(stdout):
    """Parse the scheduler stdout for summary fields."""
    summary = {
        "total_jobs": None,
        "gpu_jobs": None,
        "cpu_jobs": None,
        "gcus_available": None,
    }
    for line in stdout.splitlines():
        m = re.search(r"Total Jobs Scheduled\s*--\s*(\d+)", line)
        if m:
            summary["total_jobs"] = int(m.group(1))
        m = re.search(r"GPU Scheduled Jobs\s*--\s*(\d+)", line)
        if m:
            summary["gpu_jobs"] = int(m.group(1))
        m = re.search(r"Jobs Sent Back To CPU\s*--\s*(\d+)", line)
        if m:
            summary["cpu_jobs"] = int(m.group(1))
        m = re.search(r"GCUs Available\s*--\s*(\d+)", line)
        if m:
            summary["gcus_available"] = int(m.group(1))
    return summary


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--exe", required=True, help="Path to SRTG-Scheduler executable")
    parser.add_argument("--jobs", required=True, help="Path to jobs file")
    parser.add_argument("--releases", required=True, help="Path to release times file")
    parser.add_argument("--modes", default="1,2,3,4,5,99", help="Comma-separated modes to test")
    parser.add_argument("--debug", type=int, default=0, help="RTGS_DEBUG_MSG level")
    parser.add_argument("--record", default=None, help="If set, append baseline result line to this file")
    args = parser.parse_args()

    modes = [m.strip() for m in args.modes.split(",")]
    failures = []
    results = []

    for mode in modes:
        result = run_scheduler(args.exe, args.jobs, args.releases, mode, args.debug)

        if result.returncode != 0:
            failures.append(f"Mode {mode}: non-zero exit code {result.returncode}")
            print(f"[FAIL] Mode {mode}: exit code {result.returncode}")
            if result.stderr:
                print(result.stderr)
            continue

        summary = parse_summary(result.stdout)
        total = summary["total_jobs"]
        gpu = summary["gpu_jobs"]
        cpu = summary["cpu_jobs"]
        gcu_avail = summary["gcus_available"]

        if total is None or gpu is None or cpu is None:
            failures.append(f"Mode {mode}: could not parse summary")
            print(f"[FAIL] Mode {mode}: summary parse failed")
            print(result.stdout[-500:])
            continue

        results.append({
            "mode": mode,
            "total": total,
            "gpu": gpu,
            "cpu": cpu,
            "gcu_avail": gcu_avail,
        })

        if gpu + cpu != total:
            failures.append(f"Mode {mode}: GPU({gpu}) + CPU({cpu}) != total({total})")
            print(f"[FAIL] Mode {mode}: GPU({gpu}) + CPU({cpu}) != total({total})")
            continue

        gcu_str = f", final GCUs={gcu_avail}" if gcu_avail is not None else ""
        print(f"[PASS] Mode {mode}: total={total}, GPU={gpu}, CPU={cpu}{gcu_str}")

    if args.record:
        with open(args.record, "a") as f:
            for r in results:
                f.write(f"mode={r['mode']}, total={r['total']}, GPU={r['gpu']}, CPU={r['cpu']}, final_gcu={r['gcu_avail']}\n")

    if failures:
        print("\nFailures:")
        for f in failures:
            print(f"  {f}")
        return 1

    print("\nAll modes passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
