#!/usr/bin/env python3
"""
Property-based / randomized invariant test for SRTG-Scheduler.

Generates many random job sets, runs every scheduler mode against each set,
and checks that the resulting schedule is internally consistent:
  * GPU jobs + CPU jobs == total jobs
  * Final GCUs available == max GCUs reported by the scheduler
  * Every GPU job completes at or before its deadline
  * At no point do scheduled GPU jobs exceed the available GCUs
  * CPU job count is non-negative

Usage:
    python3 test_invariants.py --exe <path/to/SRTG-Scheduler> --runs 100 --jobs-dir <tmp dir>
"""

import argparse
import csv
import os
import re
import subprocess
import sys
import tempfile

from generate_random_jobs import generate_jobs, generate_releases, write_jobs_csv, write_releases_csv


def run_scheduler(exe, jobs_file, releases_file, mode, method=0, debug=2, cwd=None):
    env = os.environ.copy()
    env["RTGS_DEBUG_MSG"] = str(debug)
    cmd = [
        exe,
        "--j", jobs_file,
        "--r", releases_file,
        "--m", str(mode),
    ]
    if method != 0:
        cmd.extend(["--method", str(method)])
    result = subprocess.run(cmd, env=env, capture_output=True, text=True, timeout=120, cwd=cwd)
    return result


def parse_summary(stdout):
    summary = {
        "total_jobs": None,
        "gpu_jobs": None,
        "cpu_jobs": None,
        "gcus_available": None,
        "max_gcus": None,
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
        m = re.search(r"Total Number of GCUs\s*--\s*(\d+)", line)
        if m:
            summary["max_gcus"] = int(m.group(1))
    return summary


def parse_job_summary_csv(path):
    """Parse RTGS-*-Job-Summary.csv into a list of dicts."""
    rows = []
    if not os.path.exists(path):
        return rows
    with open(path, newline="") as f:
        reader = csv.DictReader(f)
        for row in reader:
            rows.append(row)
    return rows


def find_summary_csv(workdir, mode, method):
    """Find the job summary CSV written by the scheduler."""
    # The scheduler writes into RTGS-Summary/ under the working directory
    summary_dir = os.path.join(workdir, "RTGS-Summary")
    if not os.path.isdir(summary_dir):
        return None
    name = f"RTGS-Method-{method}-Mode-{mode}-Job-Summary.csv"
    path = os.path.join(summary_dir, name)
    return path if os.path.exists(path) else None


def check_invariants(jobs, releases, summary, job_rows, max_gcu):
    """Return a list of invariant-violation strings (empty if all pass)."""
    errors = []
    total = summary["total_jobs"]
    gpu = summary["gpu_jobs"]
    cpu = summary["cpu_jobs"]

    if total is None:
        errors.append("could not parse total jobs")
        return errors
    if gpu is None:
        errors.append("could not parse GPU jobs")
    if cpu is None:
        errors.append("could not parse CPU jobs")
    if gpu is not None and cpu is not None and gpu + cpu != total:
        errors.append(f"GPU({gpu}) + CPU({cpu}) != total({total})")
    if cpu is not None and cpu < 0:
        errors.append(f"CPU jobs negative: {cpu}")
    if summary["gcus_available"] is not None and summary["gcus_available"] != max_gcu:
        errors.append(f"final GCUs {summary['gcus_available']} != max {max_gcu}")

    # Build a per-job lookup from the input jobs CSV
    job_info = {}
    for j in jobs:
        job_info[j["job_id"]] = j

    # Per-job completion-time check using the scheduler's summary CSV
    if job_rows:
        for row in job_rows:
            try:
                job_id = int(row["Job"])
                scheduled = int(row["Scheduled At"])
                completed = int(row["Completion Time"])
                deadline = int(row["Deadline"])
                gcu = int(row["Processors"])
            except (KeyError, ValueError) as e:
                errors.append(f"summary CSV parse error: {e}")
                continue

            if scheduled > 0 and completed > deadline:
                errors.append(f"job {job_id} completed at {completed} after deadline {deadline}")
            if scheduled > 0 and gcu <= 0:
                errors.append(f"job {job_id} scheduled with non-positive GCUs: {gcu}")

        # GCU overcommitment check: build a simple timeline of reservations
        # from the summary CSV (job id, start, end, gcu)
        timeline = []
        for row in job_rows:
            try:
                scheduled = int(row["Scheduled"])
                completed = int(row["Completed"])
                gcu = int(row["GCUs"])
            except (KeyError, ValueError):
                continue
            if scheduled > 0:
                timeline.append((scheduled, +gcu))
                timeline.append((completed, -gcu))

        timeline.sort(key=lambda x: (x[0], -x[1]))  # releases before acquisitions at same time
        current = 0
        for t, delta in timeline:
            current += delta
            if current > max_gcu:
                errors.append(f"GCU overcommitment at time {t}: {current} > {max_gcu}")
                break

    return errors


def main():
    parser = argparse.ArgumentParser(description="Randomized invariant tests for SRTG-Scheduler")
    parser.add_argument("--exe", required=True, help="Path to SRTG-Scheduler executable")
    parser.add_argument("--runs", type=int, default=50, help="Number of random job sets")
    parser.add_argument("--jobs-dir", default=None, help="Directory to keep generated job files")
    parser.add_argument("--count", type=int, default=100, help="Jobs per set")
    parser.add_argument("--max-gcu", type=int, default=16, help="Max GCUs per job")
    parser.add_argument("--max-time", type=int, default=500, help="Time horizon")
    parser.add_argument("--max-per-release", type=int, default=2, help="Max jobs released per tick")
    parser.add_argument("--min-per-release", type=int, default=1, help="Min jobs released per tick")
    parser.add_argument("--methods", default="0,1,2", help="Comma-separated methods to test")
    parser.add_argument("--modes", default="1,2,3,4,5,99", help="Comma-separated modes to test")
    parser.add_argument("--seed", type=int, default=None, help="Random seed")
    parser.add_argument("--keep-on-failure", action="store_true", help="Keep generated files for failing cases")
    args = parser.parse_args()

    methods = [int(x) for x in args.methods.split(",")]
    modes = [x.strip() for x in args.modes.split(",")]
    failures = []
    runs_completed = 0

    rng_seed = args.seed if args.seed is not None else 0xDEADBEEF

    work_base = args.jobs_dir if args.jobs_dir else tempfile.mkdtemp(prefix="srtg_invariants_")
    os.makedirs(work_base, exist_ok=True)

    for run in range(args.runs):
        seed = rng_seed + run
        jobs = generate_jobs(args.count, args.max_gcu, args.max_time, seed=seed)
        releases = generate_releases(
            args.count, args.max_time, args.max_per_release,
            seed=seed, min_per_release=args.min_per_release
        )

        run_dir = os.path.join(work_base, f"run_{run:04d}")
        os.makedirs(run_dir, exist_ok=True)
        jobs_file = os.path.join(run_dir, "jobs.csv")
        releases_file = os.path.join(run_dir, "releases.csv")
        write_jobs_csv(jobs_file, jobs)
        write_releases_csv(releases_file, releases)

        for mode in modes:
            for method in methods:
                # Run each mode/method in its own subdir so RTGS-Summary files don't collide
                mode_dir = os.path.join(run_dir, f"mode_{mode}_method_{method}")
                os.makedirs(mode_dir, exist_ok=True)
                result = subprocess.run(
                    [
                        args.exe,
                        "--j", jobs_file,
                        "--r", releases_file,
                        "--m", str(mode),
                    ] + (["--method", str(method)] if method else []),
                    env={**os.environ, "RTGS_DEBUG_MSG": "2"},
                    capture_output=True,
                    text=True,
                    timeout=120,
                    cwd=mode_dir,
                )

                if result.returncode != 0:
                    failures.append({
                        "run": run,
                        "mode": mode,
                        "method": method,
                        "error": f"non-zero exit code {result.returncode}",
                        "dir": mode_dir,
                    })
                    continue

                summary = parse_summary(result.stdout)
                summary_csv = find_summary_csv(mode_dir, mode, method)
                job_rows = parse_job_summary_csv(summary_csv) if summary_csv else []

                errors = check_invariants(jobs, releases, summary, job_rows, args.max_gcu)
                if errors:
                    failures.append({
                        "run": run,
                        "mode": mode,
                        "method": method,
                        "error": "; ".join(errors),
                        "dir": run_dir,
                    })

        runs_completed += 1
        if (run + 1) % 10 == 0:
            print(f"Completed {run + 1}/{args.runs} random sets...")

    if not args.keep_on_failure and not failures:
        # Clean up temp files only if everything passed
        if args.jobs_dir is None:
            import shutil
            shutil.rmtree(work_base, ignore_errors=True)

    print(f"\nRuns completed: {runs_completed}")
    print(f"Invariant failures: {len(failures)}")
    if failures:
        # Print first N failures
        for f in failures[:10]:
            print(f"  run={f['run']} mode={f['mode']} method={f['method']}: {f['error']} (dir={f['dir']})")
        if len(failures) > 10:
            print(f"  ... and {len(failures) - 10} more")
        return 1

    print("All randomized invariant checks passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
