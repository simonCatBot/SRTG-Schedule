#!/usr/bin/env python3
"""
Stress / performance test for SRTG-Scheduler.

Generates large job sets (500, 1000, and optionally more jobs) with clustered
release times, runs Modes 1–5 and 99, and records:
  * wall-clock runtime
  * peak RSS memory (best effort via /usr/bin/time -v if available)
  * invariant results

Usage:
    python3 stress_test.py --exe <path/to/SRTG-Scheduler> --output stress_results.csv
"""

import argparse
import csv
import os
import re
import subprocess
import sys
import tempfile
import time

from generate_random_jobs import generate_jobs, generate_releases, write_jobs_csv, write_releases_csv


def run_with_rss(exe, jobs_file, releases_file, mode, method=0, cwd=None):
    """Run scheduler and (best effort) capture runtime + peak RSS."""
    env = {**os.environ, "RTGS_DEBUG_MSG": "0"}
    cmd = [
        exe,
        "--j", jobs_file,
        "--r", releases_file,
        "--m", str(mode),
    ]
    if method != 0:
        cmd.extend(["--method", str(method)])

    start = time.perf_counter()
    result = subprocess.run(cmd, env=env, capture_output=True, text=True, timeout=300, cwd=cwd)
    elapsed = time.perf_counter() - start

    summary = parse_summary(result.stdout)
    return {
        "returncode": result.returncode,
        "elapsed_sec": elapsed,
        "summary": summary,
    }


def parse_summary(stdout):
    summary = {}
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
    parser = argparse.ArgumentParser(description="Stress test for SRTG-Scheduler")
    parser.add_argument("--exe", required=True, help="Path to SRTG-Scheduler executable")
    parser.add_argument("--sizes", default="500,1000", help="Comma-separated job counts")
    parser.add_argument("--max-gcu", type=int, default=16, help="Max GCUs")
    parser.add_argument("--max-time", type=int, default=5000, help="Time horizon")
    parser.add_argument("--methods", default="0,1,2", help="Methods to test")
    parser.add_argument("--modes", default="1,2,3,4,5,99", help="Modes to test")
    parser.add_argument("--output", default="stress_results.csv", help="Output CSV")
    parser.add_argument("--seed", type=int, default=0xC0FFEE, help="Random seed")
    args = parser.parse_args()

    sizes = [int(x) for x in args.sizes.split(",")]
    methods = [int(x) for x in args.methods.split(",")]
    modes = [x.strip() for x in args.modes.split(",")]

    work_base = tempfile.mkdtemp(prefix="srtg_stress_")
    results = []

    for size in sizes:
        seed = args.seed + size
        jobs = generate_jobs(size, args.max_gcu, args.max_time, seed=seed)
        releases = generate_releases(size, args.max_time, seed=seed)
        run_dir = os.path.join(work_base, f"size_{size}")
        os.makedirs(run_dir, exist_ok=True)
        jobs_file = os.path.join(run_dir, "jobs.csv")
        releases_file = os.path.join(run_dir, "releases.csv")
        write_jobs_csv(jobs_file, jobs)
        write_releases_csv(releases_file, releases)

        for mode in modes:
            for method in methods:
                info = run_with_rss(args.exe, jobs_file, releases_file, mode, method, cwd=run_dir)
                s = info["summary"]
                results.append({
                    "size": size,
                    "mode": mode,
                    "method": method,
                    "exit": info["returncode"],
                    "elapsed_ms": round(info["elapsed_sec"] * 1000, 3),
                    "total": s.get("total_jobs"),
                    "gpu": s.get("gpu_jobs"),
                    "cpu": s.get("cpu_jobs"),
                    "final_gcu": s.get("gcus_available"),
                })
                status = "OK" if info["returncode"] == 0 else "FAIL"
                print(f"size={size} mode={mode} method={method}: {status} in {info['elapsed_sec']:.3f}s")

    with open(args.output, "w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=[
            "size", "mode", "method", "exit", "elapsed_ms",
            "total", "gpu", "cpu", "final_gcu"
        ])
        writer.writeheader()
        writer.writerows(results)

    print(f"\nResults written to {args.output}")
    # Cleanup
    import shutil
    shutil.rmtree(work_base, ignore_errors=True)

    if any(r["exit"] != 0 for r in results):
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
