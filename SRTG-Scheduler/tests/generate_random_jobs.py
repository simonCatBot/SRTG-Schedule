#!/usr/bin/env python3
"""
Random job-set generator for SRTG-Scheduler invariant testing.

Produces valid aperiodic job sets and release-time files that the scheduler
will accept without parse errors. The jobs are synthetic (no-op-style) and
are generated so that a non-trivial fraction can usually be scheduled.

CSV columns (jobs):
    Job ID, GCUs Required, Execution Time, DeadLine, Latest Time Schedulable,
    GCUs Req High, GCUs Req Medium, GCUs Req Low,
    ET High, ET Medium, ET Low, Deadline Flexibility

CSV columns (releases):
    Job Release Time, Num Jobs Released
"""

import argparse
import csv
import random
import sys


def generate_jobs(
    count,
    max_gcu,
    max_time,
    even_bias=True,
    seed=None,
    medium_scale=0.75,
    medium_et_scale=1.25,
    low_scale=0.75,
    low_et_scale=1.25,
):
    """Generate a list of random valid job records."""
    rng = random.Random(seed)
    jobs = []
    for i in range(count):
        if even_bias:
            # pick an even number of GCUs, 2..max_gcu
            gcu_high = rng.randrange(2, max_gcu + 1, 2)
        else:
            gcu_high = rng.randint(1, max_gcu)

        # execution time at least GCUs, usually small relative to deadline
        et_high = rng.randint(max(1, gcu_high), max(gcu_high, int(max_time * 0.15)))

        # deadline: latest_schedulable + slack. slack is larger for later jobs to
        # keep the system schedulable enough that modes 1/2 do not trivially fail.
        latest = rng.randint(0, max(0, max_time - et_high - 5))
        slack = rng.randint(et_high, max(et_high, int(max_time * 0.25)))
        deadline = latest + et_high + slack

        # medium / low processor/ET variants
        if gcu_high <= 1:
            gcu_medium = 0
            et_medium = 0
            gcu_low = 0
            et_low = 0
        else:
            gcu_medium = max(1, int(gcu_high * medium_scale))
            if even_bias and gcu_medium % 2 != 0:
                gcu_medium -= 1
            et_medium = max(1, int(et_high * medium_et_scale))
            if gcu_medium <= 1:
                gcu_low = 0
                et_low = 0
            else:
                gcu_low = max(1, int(gcu_medium * low_scale))
                if even_bias and gcu_low % 2 != 0:
                    gcu_low -= 1
                et_low = max(1, int(et_medium * low_et_scale))

        deadline_flex = rng.choice([0, 0, 0, 5, 10, 15, 20])

        jobs.append({
            "job_id": i,
            "gcu": gcu_high,
            "execution_time": et_high,
            "deadline": deadline,
            "latest": latest,
            "gcu_h": gcu_high,
            "gcu_m": gcu_medium,
            "gcu_l": gcu_low,
            "et_h": et_high,
            "et_m": et_medium,
            "et_l": et_low,
            "deadline_flex": deadline_flex,
        })
    return jobs


def generate_releases(count, max_time, max_per_release=2, seed=None, min_per_release=1):
    """Generate release times with min..max_per_release jobs per time tick."""
    rng = random.Random(seed)
    releases = {}
    remaining = count
    t = 0
    min_per = max(1, min(min_per_release, max_per_release))
    while remaining > 0:
        n = min(rng.randint(min_per, max_per_release), remaining)
        releases[t] = releases.get(t, 0) + n
        remaining -= n
        t += rng.randint(1, max(1, int(max_time / count * 2)))
    return releases


def write_jobs_csv(path, jobs):
    header = [
        "Job ID", "GCUs Required", "Execution Time", "DeadLine",
        "Lastest Time Schedulable", "GCUs Req High", "GCUs Req Medium",
        "GCUs Req Low", "ET High", "ET Medium", "ET Low", "Deadline Flexibility"
    ]
    with open(path, "w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(header)
        for j in jobs:
            writer.writerow([
                j["job_id"], j["gcu"], j["execution_time"], j["deadline"],
                j["latest"], j["gcu_h"], j["gcu_m"], j["gcu_l"],
                j["et_h"], j["et_m"], j["et_l"], j["deadline_flex"]
            ])


def write_releases_csv(path, releases):
    header = ["Job Release Time", "Num Jobs Released"]
    with open(path, "w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(header)
        job_id = 0
        for t in sorted(releases.keys()):
            n = releases[t]
            # release the next n sequential job IDs
            writer.writerow([t, n])
            job_id += n


def main():
    parser = argparse.ArgumentParser(description="Generate random SRTG-Scheduler job sets")
    parser.add_argument("--jobs", required=True, help="Output jobs CSV path")
    parser.add_argument("--releases", required=True, help="Output release times CSV path")
    parser.add_argument("--count", type=int, default=100, help="Number of jobs")
    parser.add_argument("--max-gcu", type=int, default=16, help="Maximum GCUs per job")
    parser.add_argument("--max-time", type=int, default=500, help="Maximum deadline/time horizon")
    parser.add_argument("--max-per-release", type=int, default=2, help="Max jobs released per tick")
    parser.add_argument("--min-per-release", type=int, default=1, help="Min jobs released per tick")
    parser.add_argument("--even-bias", action="store_true", default=True, help="Request even GCU counts")
    parser.add_argument("--odd-bias", action="store_true", help="Request odd/random GCU counts")
    parser.add_argument("--seed", type=int, default=None, help="Random seed")
    args = parser.parse_args()

    even_bias = not args.odd_bias
    jobs = generate_jobs(
        args.count, args.max_gcu, args.max_time,
        even_bias=even_bias, seed=args.seed
    )
    releases = generate_releases(
        args.count, args.max_time, args.max_per_release, seed=args.seed,
        min_per_release=args.min_per_release
    )
    write_jobs_csv(args.jobs, jobs)
    write_releases_csv(args.releases, releases)
    print(f"Generated {args.count} jobs -> {args.jobs}")
    print(f"Generated releases -> {args.releases}")


if __name__ == "__main__":
    sys.exit(main())
