#!/usr/bin/env python3
"""
Batch-release regression harness for SRTG-Scheduler.

Generates a random fixture using run_mode_tests.py's existing generator
but with up to N jobs released per tick, then runs the selected modes.
"""

import argparse
import os
import subprocess
import sys

from generate_random_jobs import generate_jobs, generate_releases, write_jobs_csv, write_releases_csv


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--exe", required=True, help="Path to SRTG-Scheduler executable")
    parser.add_argument("--jobs", required=True, help="Output jobs file")
    parser.add_argument("--releases", required=True, help="Output release times file")
    parser.add_argument("--modes", default="1,2,3,4,5,99", help="Comma-separated modes to test")
    parser.add_argument("--method", type=int, default=0, help="Scheduler method")
    parser.add_argument("--debug", type=int, default=1, help="RTGS_DEBUG_MSG level")
    parser.add_argument("--count", type=int, default=50, help="Number of jobs")
    parser.add_argument("--max-gcu", type=int, default=16, help="Max GCUs per job")
    parser.add_argument("--max-time", type=int, default=300, help="Time horizon")
    parser.add_argument("--max-per-release", type=int, default=4, help="Max jobs per tick")
    parser.add_argument("--min-per-release", type=int, default=1, help="Min jobs per tick")
    parser.add_argument("--seed", type=int, default=None, help="Random seed")
    args = parser.parse_args()

    if args.seed is None:
        args.seed = 42

    jobs = generate_jobs(args.count, args.max_gcu, args.max_time, seed=args.seed)
    releases = generate_releases(
        args.count, args.max_time, args.max_per_release,
        seed=args.seed, min_per_release=args.min_per_release
    )
    os.makedirs(os.path.dirname(args.jobs) or ".", exist_ok=True)
    write_jobs_csv(args.jobs, jobs)
    write_releases_csv(args.releases, releases)

    harness = os.path.join(os.path.dirname(__file__), "run_mode_tests.py")
    cmd = [
        sys.executable, harness,
        "--exe", args.exe,
        "--jobs", args.jobs,
        "--releases", args.releases,
        "--modes", args.modes,
        "--method", str(args.method),
        "--debug", str(args.debug),
    ]
    return subprocess.call(cmd)


if __name__ == "__main__":
    sys.exit(main())
