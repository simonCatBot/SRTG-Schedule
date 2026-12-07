#!/usr/bin/env python3
"""
CLI argument tests for SRTG-Scheduler.

These exercise the entry-point code paths in RTGS-entry.c that are not
reached by the internal unit tests, including --help, error exits, and
the hardware-readiness stub.
"""

import argparse
import os
import re
import subprocess
import sys
import tempfile

from generate_random_jobs import generate_jobs, generate_releases, write_jobs_csv, write_releases_csv


def run(exe, args, cwd=None):
    result = subprocess.run(
        [exe] + args,
        capture_output=True,
        text=True,
        timeout=30,
        cwd=cwd,
    )
    return result


def main():
    parser = argparse.ArgumentParser(description="CLI argument tests for SRTG-Scheduler")
    parser.add_argument("--exe", required=True, help="Path to SRTG-Scheduler executable")
    parser.add_argument("--data-dir", required=True, help="Directory containing test data CSVs")
    args = parser.parse_args()

    failures = []

    # --help should exit 0 and print usage
    r = run(args.exe, ["--help"])
    if r.returncode != 0:
        failures.append(f"--help expected exit 0, got {r.returncode}")
    if "SRTG-Scheduler" not in r.stdout and "Usage" not in r.stdout:
        failures.append("--help did not print expected usage banner")

    # --h short form (the scheduler accepts --h, not -h)
    r = run(args.exe, ["--h"])
    if r.returncode != 0:
        failures.append(f"--h expected exit 0, got {r.returncode}")

    # Missing required args should exit non-zero and print usage
    r = run(args.exe, [])
    if r.returncode == 0:
        failures.append("missing args expected non-zero exit, got 0")
    if "Missing" not in r.stdout and "ERROR" not in r.stdout and "Usage" not in r.stdout:
        failures.append("missing args did not print expected error/usage")

    # Missing release times
    r = run(args.exe, ["--jobs", os.path.join(args.data_dir, "aperiodic-set-0-syntheticJobs.csv")])
    if r.returncode == 0:
        failures.append("missing release times expected non-zero exit, got 0")

    # Missing jobs
    r = run(args.exe, ["--releaseTimes", os.path.join(args.data_dir, "aperiodic-set-0-syntheticJobReleaseTimes.csv")])
    if r.returncode == 0:
        failures.append("missing jobs expected non-zero exit, got 0")

    # Generate minimal valid inputs for hardware-readiness and option tests
    workdir = tempfile.mkdtemp(prefix="srtg_cli_")
    jobs_file = os.path.join(workdir, "jobs.csv")
    releases_file = os.path.join(workdir, "releases.csv")
    jobs = generate_jobs(10, 16, 200, seed=0xBEEF)
    releases = generate_releases(10, 200, seed=0xBEEF)
    write_jobs_csv(jobs_file, jobs)
    write_releases_csv(releases_file, releases)

    # Valid run with explicit options
    r = run(args.exe, [
        "--jobs", jobs_file,
        "--releaseTimes", releases_file,
        "--mode", "5",
        "--method", "1",
        "--maxProcessors", "16",
        "--delayLimitPercentage", "60",
    ], cwd=workdir)
    if r.returncode != 0:
        failures.append(f"valid run expected exit 0, got {r.returncode}: {r.stderr}")
    if "SRTG-Scheduler Sucessful" not in r.stdout:
        failures.append("valid run did not print success message")

    # Mode 99 comparison run
    r = run(args.exe, [
        "--jobs", jobs_file,
        "--releaseTimes", releases_file,
        "--mode", "99",
    ], cwd=workdir)
    if r.returncode != 0:
        failures.append(f"mode 99 expected exit 0, got {r.returncode}: {r.stderr}")

    # GPU hardware mode with simulation off should call RTGS_checkGPUReadiness and exit non-zero
    r = run(args.exe, [
        "--jobs", jobs_file,
        "--releaseTimes", releases_file,
        "--gpu", "AMD",
        "--simulation", "0",
    ], cwd=workdir)
    if r.returncode == 0:
        failures.append("hardware mode expected non-zero exit, got 0")
    if "GPU Offloading" not in r.stdout and "GPU Offloading" not in r.stderr:
        failures.append("hardware mode did not print GPU readiness message")

    # Simulation off without GPU should error
    r = run(args.exe, [
        "--jobs", jobs_file,
        "--releaseTimes", releases_file,
        "--simulation", "0",
    ], cwd=workdir)
    if r.returncode == 0:
        failures.append("simulation-off without GPU expected non-zero exit, got 0")
    if "GPU Support Options" not in r.stdout and "GPU Support Options" not in r.stderr:
        failures.append("simulation-off without GPU did not print expected error")

    # Invalid GPU vendor
    r = run(args.exe, [
        "--jobs", jobs_file,
        "--releaseTimes", releases_file,
        "--gpu", "Intel",
    ], cwd=workdir)
    if r.returncode == 0:
        failures.append("invalid GPU vendor expected non-zero exit, got 0")
    if "only extended" not in r.stdout and "only extended" not in r.stderr:
        failures.append("invalid GPU vendor did not print expected error")

    # Cleanup
    import shutil
    shutil.rmtree(workdir, ignore_errors=True)

    if failures:
        print(f"CLI test failures ({len(failures)}):")
        for f in failures:
            print(f"  - {f}")
        return 1

    print("All CLI argument tests passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
