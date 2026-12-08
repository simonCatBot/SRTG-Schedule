#!/usr/bin/env python3
"""
Reproduce the paper's Section VI-E even/odd GCU experiment.

Paper: Gowda & Ramaprasad, "Dynamic schedule management framework for
aperiodic soft-real-time jobs on GPU based architectures" (2020),
Section VI-E "Odd GCU Requests".

The paper compares two job GCU biases at fixed lambda values:
  - even: jobs must request an even number of GCUs
  - random/mixed: jobs may request any random number of GCUs (may be odd)

The experimental setup follows Section VI-B: x-axis is the number of jobs in
a set (100, 200, ..., 1000), y-axis is the average percentage of jobs scheduled
on the GPU. Fixed parameters: max_gcu=16, delay_schedule=60%, method=2.

The paper's claim (Figures 11 and 12): at lambda 0.5 and 1.0, jobs with even
GCU requests can be packed more tightly, so a higher percentage of jobs are
scheduled compared to the random-GCU case.
"""

import argparse
import csv
import os
import subprocess
import sys
from pathlib import Path
from statistics import mean, stdev

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

JOB_CREATOR = Path(__file__).resolve().parents[1] / "SRTG-Scheduler" / "SRTG-JobCreator" / "simulation" / "scripts" / "synthetic-aperiodic-jobCreator.py"


def generate_jobset(output_dir, jobset_name, num_jobs, max_gcu, lam, schedule_bias, seed, bias, method=2):
    output_dir = Path(output_dir)
    output_dir.mkdir(parents=True, exist_ok=True)
    cmd = [
        sys.executable, str(JOB_CREATOR),
        "--directory", str(output_dir),
        "--jobset_name", jobset_name,
        "--num_jobset", "1",
        "--num_jobs", str(num_jobs),
        "--max_gcu", str(max_gcu),
        "--job_lambda", str(lam),
        "--schedule_bias", str(schedule_bias),
        "--job_bias", bias,
        "--release_bias", "single",
        "--method", str(method),
        "--seed", str(seed),
    ]
    subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    jobs = output_dir / f"{jobset_name}-0-syntheticJobs.csv"
    releases = output_dir / f"{jobset_name}-0-syntheticJobReleaseTimes.csv"
    return jobs, releases


def run_scheduler(scheduler, jobs, releases, mode, method, output_dir):
    output_dir = Path(output_dir)
    output_dir.mkdir(parents=True, exist_ok=True)
    cmd = [
        str(scheduler),
        "--j", str(jobs),
        "--r", str(releases),
        "--m", str(mode),
        "--method", str(method),
    ]
    env = os.environ.copy()
    env["RTGS_DEBUG_MSG"] = "0"
    result = subprocess.run(cmd, cwd=output_dir, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    if result.returncode != 0:
        raise RuntimeError(f"Scheduler failed mode={mode} method={method}")
    return output_dir / "RTGS-Summary"


def parse_summary(summary_dir, mode, method):
    prefix = f"RTGS-Method-{method}-Mode-{mode}-Summary"
    candidates = list(summary_dir.glob(f"{prefix}*.csv"))
    if not candidates:
        raise FileNotFoundError(f"No summary matching {prefix}* in {summary_dir}")
    with open(candidates[0], newline="") as f:
        reader = csv.DictReader(f)
        rows = [{k.strip(): v for k, v in row.items()} for row in reader]
    if not rows:
        raise ValueError(f"Empty summary {candidates[0]}")
    row = rows[-1]
    return {
        "total_jobs": int(row["Total Jobs"]),
        "gpu_jobs": int(row["Jobs Scheduled on GPUs"]),
        "gpu_pct": float(row["Job Scheduled Percentage"]),
        "avg_gcu_accepted": float(row["Avg GCUs Requested - Accepted Jobs"]),
        "avg_exec_accepted": float(row["Avg Exec Time - Accepted Jobs"]),
    }


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build-dir", default="SRTG-Scheduler/build", help="Path to scheduler build dir")
    parser.add_argument("--max-gcu", type=int, default=16)
    parser.add_argument("--schedule-bias", type=int, default=60)
    parser.add_argument("--sets-per-point", type=int, default=10,
                        help="Number of job sets per (lambda, num_jobs, bias) point")
    parser.add_argument("--seed-base", type=int, default=3000)
    parser.add_argument("--method", type=int, default=2)
    parser.add_argument("--lambdas", default="0.5,1.0", help="Comma-separated lambdas to test")
    parser.add_argument("--num-jobs-range", default="100,1000,100",
                        help="start,stop,step for number of jobs (e.g. 100,1000,100)")
    parser.add_argument("--output-csv", default="experiments/even_vs_odd_gcu_results.csv")
    parser.add_argument("--output-plot", default="experiments/even_vs_odd_gcu.png")
    parser.add_argument("--work-dir", default="/tmp/srtg-even-odd-experiment")
    args = parser.parse_args()

    scheduler = (Path(args.build_dir) / "bin" / "SRTG-Scheduler").resolve()
    if not scheduler.exists():
        print(f"ERROR: scheduler not found at {scheduler}", file=sys.stderr)
        sys.exit(1)

    lambdas = [round(float(x), 1) for x in args.lambdas.split(",")]
    start, stop, step = [int(x) for x in args.num_jobs_range.split(",")]
    num_jobs_list = list(range(start, stop + 1, step))
    biases = ["even", "mixed"]  # paper compares even vs random (may be odd)
    modes = [1, 2, 3, 4, 5]

    results = {}  # (lam, num_jobs, bias, mode) -> list of gpu_pct

    for lam in lambdas:
        print(f"\n=== Lambda = {lam} ===")
        for num_jobs in num_jobs_list:
            print(f"  num_jobs = {num_jobs}")
            for bias in biases:
                for seed_offset in range(args.sets_per_point):
                    seed = args.seed_base + 100 * hash((lam, num_jobs, bias, seed_offset)) % 100000
                    jobset_name = f"lam{lam:.1f}_n{num_jobs}_{bias}_seed{seed}"
                    job_dir = Path(args.work_dir) / "jobs" / jobset_name
                    jobs, releases = generate_jobset(
                        job_dir, jobset_name, num_jobs, args.max_gcu,
                        lam, args.schedule_bias, seed, bias, args.method
                    )
                    for mode in modes:
                        run_dir = Path(args.work_dir) / "runs" / jobset_name / f"mode{mode}"
                        try:
                            summary_dir = run_scheduler(scheduler, jobs, releases, mode, args.method, run_dir)
                            metrics = parse_summary(summary_dir, mode, args.method)
                            key = (lam, num_jobs, bias, mode)
                            results.setdefault(key, []).append(metrics["gpu_pct"])
                            print(f"    {bias:5s} mode={mode} seed={seed} GPU={metrics['gpu_jobs']}/{metrics['total_jobs']} ({metrics['gpu_pct']:.1f}%)")
                        except Exception as e:
                            print(f"    ERROR {bias} mode={mode} seed={seed}: {e}", file=sys.stderr)

    # Write CSV
    out_csv = Path(args.output_csv)
    out_csv.parent.mkdir(parents=True, exist_ok=True)
    with open(out_csv, "w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(["lambda", "num_jobs", "bias", "mode", "mean_gpu_pct", "stdev_gpu_pct", "n"])
        for (lam, num_jobs, bias, mode), pcts in sorted(results.items()):
            writer.writerow([
                lam, num_jobs, bias, mode,
                mean(pcts),
                stdev(pcts) if len(pcts) > 1 else 0.0,
                len(pcts)
            ])
    print(f"\nWrote results to {out_csv}")

    # Plot: one subplot per lambda, each mode as a separate line, even vs mixed on same plot
    fig, axes = plt.subplots(1, len(lambdas), figsize=(7 * len(lambdas), 6), sharey=True)
    if len(lambdas) == 1:
        axes = [axes]
    linestyles = {"even": "-", "mixed": "--"}
    markers = {"even": "o", "mixed": "s"}
    colors = plt.cm.tab10.colors

    for idx, lam in enumerate(lambdas):
        ax = axes[idx]
        for mode in modes:
            for bias in biases:
                xs = []
                ys = []
                yerrs = []
                for num_jobs in num_jobs_list:
                    pcts = results.get((lam, num_jobs, bias, mode), [])
                    if pcts:
                        xs.append(num_jobs)
                        ys.append(mean(pcts))
                        yerrs.append(stdev(pcts) if len(pcts) > 1 else 0.0)
                label = f"Mode {mode} ({bias})"
                ax.errorbar(xs, ys, yerr=yerrs, label=label, marker=markers[bias],
                            linestyle=linestyles[bias], color=colors[mode - 1], capsize=3)
        ax.set_title(f"lambda = {lam}")
        ax.set_xlabel("Number of Jobs in Set")
        ax.set_ylabel("% Jobs Scheduled on GPU")
        ax.set_xticks(num_jobs_list)
        ax.set_ylim(0, 105)
        ax.legend(fontsize="small", ncol=2)
        ax.grid(True, alpha=0.3)

    fig.suptitle(
        f"Even vs Random GCU Requests (max_gcu={args.max_gcu}, method={args.method}, "
        f"n={args.sets_per_point} seeds per point)"
    )
    fig.tight_layout()
    fig.savefig(args.output_plot, dpi=150)
    print(f"Wrote plot to {args.output_plot}")

    # Summary text
    print("\n=== Summary: even vs random (mixed) ===")
    for lam in lambdas:
        print(f"\nLambda = {lam}")
        for mode in modes:
            print(f"  Mode {mode}")
            for num_jobs in num_jobs_list:
                even_pcts = results.get((lam, num_jobs, "even", mode), [])
                mixed_pcts = results.get((lam, num_jobs, "mixed", mode), [])
                if even_pcts and mixed_pcts:
                    ev = mean(even_pcts)
                    mx = mean(mixed_pcts)
                    diff = ev - mx
                    print(f"    n={num_jobs:4d}: even={ev:.1f}%  random={mx:.1f}%  diff={diff:+.1f}%")

    return 0


if __name__ == "__main__":
    sys.exit(main())
