#!/usr/bin/env python3
"""
Recreate the paper's Figure 4 and add GPU utilization analysis.

Paper: Gowda & Ramaprasad, "Dynamic schedule management framework for
aperiodic soft-real-time jobs on GPU based architectures" (2020).

Uses SRTG-JobCreator/simulation/scripts/synthetic-aperiodic-jobCreator.py to
generate 100-job aperiodic sets at lambdas 0.1..1.0 (step 0.1), then runs each
set through SRTG modes 1-5 and methods 0/1/2, recording:
  - percentage of jobs scheduled on GPU
  - GPU time used vs requested (proxy for how well the GPU is kept busy)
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
SCHEDULER = Path("build/bin/SRTG-Scheduler")


def generate_jobset(output_dir, jobset_name, num_jobs, max_gcu, lam, schedule_bias, seed, method=2):
    """Generate a single job set + release file."""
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
        "--job_bias", "even",
        "--release_bias", "single",
        "--method", str(method),
        "--seed", str(seed),
    ]
    subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    jobs = output_dir / f"{jobset_name}-0-syntheticJobs.csv"
    releases = output_dir / f"{jobset_name}-0-syntheticJobReleaseTimes.csv"
    return jobs, releases


def run_scheduler(jobs, releases, mode, method, output_dir, need_job_summary=False):
    """Run SRTG-Scheduler for a given mode/method in a clean output directory."""
    output_dir = Path(output_dir)
    output_dir.mkdir(parents=True, exist_ok=True)
    cmd = [
        str(SCHEDULER),
        "--j", str(jobs),
        "--r", str(releases),
        "--m", str(mode),
        "--method", str(method),
    ]
    env = os.environ.copy()
    env["RTGS_DEBUG_MSG"] = "2" if need_job_summary else "0"
    result = subprocess.run(cmd, cwd=output_dir, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, text=True)
    if result.returncode != 0:
        raise RuntimeError(f"Scheduler failed mode={mode} method={method}")
    return output_dir / "RTGS-Summary"


def parse_job_summary(summary_dir, mode, method):
    """Parse the per-job summary to find the actual makespan (max completion time)."""
    prefix = f"RTGS-Method-{method}-Mode-{mode}-Job-Summary"
    candidates = list(summary_dir.glob(f"{prefix}.csv"))
    if not candidates:
        return None
    path = candidates[0]
    with open(path, newline="") as f:
        reader = csv.DictReader(f)
        rows = [{k.strip(): v for k, v in row.items()} for row in reader]
    makespan = 0
    for row in rows:
        ct = row.get("Completion Time", "-1").strip()
        if ct and ct != "-1":
            makespan = max(makespan, int(ct))
    return makespan


def parse_summary(summary_dir, mode, method):
    """Read the mode/method summary CSV and return metrics dict."""
    prefix = f"RTGS-Method-{method}-Mode-{mode}-Summary"
    candidates = list(summary_dir.glob(f"{prefix}.csv"))
    if not candidates:
        raise FileNotFoundError(f"No summary file matching {prefix}* in {summary_dir}")
    path = candidates[0]
    with open(path, newline="") as f:
        reader = csv.DictReader(f)
        rows = [{k.strip(): v for k, v in row.items()} for row in reader]
    if not rows:
        raise ValueError(f"Empty summary {path}")
    row = rows[-1]
    return {
        "total_jobs": int(row["Total Jobs"]),
        "gpu_jobs": int(row["Jobs Scheduled on GPUs"]),
        "gpu_pct": float(row["Job Scheduled Percentage"]),
        "gpu_usage_time": float(row["GPU Usage Time - Accepted Jobs"]),
        "gpu_time_requested": float(row["GPU Time Requested - All Jobs"]),
        "avg_gcu_accepted": float(row["Avg GCUs Requested - Accepted Jobs"]),
        "avg_exec_accepted": float(row["Avg Exec Time - Accepted Jobs"]),
    }


def plot_mode_method_grid(df, lambdas, modes, methods, y_key, y_label, title, output_path):
    """Create a 2x3 grid of subplots, one per mode, comparing methods."""
    fig, axes = plt.subplots(2, 3, figsize=(14, 8), sharex=True, sharey=True)
    axes = axes.flatten()
    for idx, mode in enumerate(modes):
        ax = axes[idx]
        for method in methods:
            xs = []
            ys = []
            yerrs = []
            for lam in lambdas:
                vals = [r[y_key] for r in df.get((lam, mode, method), [])]
                if vals:
                    xs.append(lam)
                    ys.append(mean(vals))
                    yerrs.append(stdev(vals) if len(vals) > 1 else 0.0)
            ax.errorbar(xs, ys, yerr=yerrs, marker="o", label=f"Method {method}", capsize=3)
        ax.set_title(f"Mode {mode}")
        ax.set_xlabel("Lambda")
        ax.set_ylabel(y_label)
        ax.legend()
        ax.grid(True, alpha=0.3)
    # hide unused subplot
    for idx in range(len(modes), len(axes)):
        axes[idx].axis("off")
    fig.suptitle(title)
    fig.tight_layout()
    fig.savefig(output_path, dpi=150)
    print(f"Wrote plot to {output_path}")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build-dir", default="SRTG-Scheduler/build", help="Path to SRTG-Scheduler build dir")
    parser.add_argument("--num-jobs", type=int, default=100, help="Jobs per set")
    parser.add_argument("--max-gcu", type=int, default=16, help="Max GCUs")
    parser.add_argument("--schedule-bias", type=int, default=60, help="Delay schedule GCU limit %%")
    parser.add_argument("--sets-per-lambda", type=int, default=10, help="Number of seeds/job sets per lambda")
    parser.add_argument("--seed-base", type=int, default=1000, help="Base random seed")
    parser.add_argument("--methods", default="0,1,2", help="Comma-separated scheduler methods to test")
    parser.add_argument("--output-jobs", default="experiments/paper_fig4_methods_results.csv", help="Output CSV for job %%")
    parser.add_argument("--output-gpu", default="experiments/paper_fig4_gpu_util_results.csv", help="Output CSV for GPU utilization")
    parser.add_argument("--plot-jobs", default="experiments/paper_fig4_methods.png", help="Output plot for job %%")
    parser.add_argument("--plot-gpu-util", default="experiments/paper_fig4_gpu_util.png", help="Output plot for GPU time util ratio")
    parser.add_argument("--plot-gpu-usage", default="experiments/paper_fig4_gpu_usage.png", help="Output plot for GPU time used vs requested")
    parser.add_argument("--plot-capacity", default="experiments/paper_fig4_capacity.png", help="Output plot for GPU capacity utilization")
    parser.add_argument("--work-dir", default="/tmp/srtg-paper-experiment", help="Working directory")
    args = parser.parse_args()

    global SCHEDULER
    SCHEDULER = (Path(args.build_dir) / "bin" / "SRTG-Scheduler").resolve()
    if not SCHEDULER.exists():
        print(f"ERROR: scheduler not found at {SCHEDULER}", file=sys.stderr)
        sys.exit(1)

    lambdas = [round(x, 1) for x in [i * 0.1 for i in range(1, 11)]]
    modes = [1, 2, 3, 4, 5]
    methods = [int(m.strip()) for m in args.methods.split(",")]

    need_capacity = bool(args.plot_capacity)

    df = {}  # (lambda, mode, method) -> list of metric dicts

    for lam in lambdas:
        print(f"\nLambda = {lam}")
        for seed_offset in range(args.sets_per_lambda):
            seed = args.seed_base + int(lam * 1000) + seed_offset
            jobset_name = f"lambda{lam:.1f}_seed{seed}"
            job_dir = Path(args.work_dir) / "jobs" / jobset_name
            jobs, releases = generate_jobset(
                job_dir, jobset_name, args.num_jobs, args.max_gcu, lam, args.schedule_bias, seed, method=2
            )
            for mode in modes:
                for method in methods:
                    run_dir = Path(args.work_dir) / "runs" / jobset_name / f"mode{mode}_method{method}"
                    try:
                        summary_dir = run_scheduler(jobs, releases, mode, method, run_dir, need_job_summary=need_capacity)
                        metrics = parse_summary(summary_dir, mode, method)
                        metrics["makespan"] = parse_job_summary(summary_dir, mode, method)
                        key = (lam, mode, method)
                        df.setdefault(key, []).append(metrics)
                        cap = metrics["gpu_usage_time"] / (args.max_gcu * metrics["makespan"]) if metrics["makespan"] else 0.0
                        print(f"  mode={mode} method={method} seed={seed} GPU={metrics['gpu_jobs']}/{metrics['total_jobs']} ({metrics['gpu_pct']:.1f}%) usage={metrics['gpu_usage_time']:.1f} capacity={cap:.2f}")
                    except Exception as e:
                        print(f"  ERROR mode={mode} method={method} seed={seed}: {e}", file=sys.stderr)

    # Aggregate and write CSVs
    out_jobs = Path(args.output_jobs)
    out_jobs.parent.mkdir(parents=True, exist_ok=True)
    with open(out_jobs, "w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(["lambda", "mode", "method", "mean_gpu_pct", "stdev_gpu_pct", "n"])
        for (lam, mode, method), runs in sorted(df.items()):
            pcts = [r["gpu_pct"] for r in runs]
            writer.writerow([lam, mode, method, mean(pcts), stdev(pcts) if len(pcts) > 1 else 0.0, len(pcts)])
    print(f"\nWrote job %% results to {out_jobs}")

    out_gpu = Path(args.output_gpu)
    out_gpu.parent.mkdir(parents=True, exist_ok=True)
    with open(out_gpu, "w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(["lambda", "mode", "method", "mean_gpu_usage_time", "stdev_gpu_usage_time",
                         "mean_gpu_time_requested", "stdev_gpu_time_requested",
                         "mean_util_ratio", "stdev_util_ratio",
                         "mean_capacity_ratio", "stdev_capacity_ratio", "n"])
        for (lam, mode, method), runs in sorted(df.items()):
            usage = [r["gpu_usage_time"] for r in runs]
            requested = [r["gpu_time_requested"] for r in runs]
            ratios = [u / r if r > 0 else 0.0 for u, r in zip(usage, requested)]
            capacity = [u / (args.max_gcu * r["makespan"]) if r["makespan"] else 0.0 for u, r in zip(usage, runs)]
            writer.writerow([
                lam, mode, method,
                mean(usage), stdev(usage) if len(usage) > 1 else 0.0,
                mean(requested), stdev(requested) if len(requested) > 1 else 0.0,
                mean(ratios), stdev(ratios) if len(ratios) > 1 else 0.0,
                mean(capacity), stdev(capacity) if len(capacity) > 1 else 0.0,
                len(runs)
            ])
    print(f"Wrote GPU utilization results to {out_gpu}")

    # Plot 1: % jobs scheduled on GPU
    plot_mode_method_grid(
        df, lambdas, modes, methods, "gpu_pct",
        "Avg % Jobs Scheduled on GPU",
        "SRTG-Scheduler: Method Comparison Across Modes vs. Job Arrival Rate",
        args.plot_jobs
    )

    # Plot 2: GPU time utilization ratio (usage / requested)
    # Re-organize df by util ratio
    df_ratio = {}
    for key, runs in df.items():
        ratios = [r["gpu_usage_time"] / r["gpu_time_requested"] if r["gpu_time_requested"] > 0 else 0.0 for r in runs]
        df_ratio[key] = ratios
    fig, axes = plt.subplots(2, 3, figsize=(14, 8), sharex=True, sharey=True)
    axes = axes.flatten()
    for idx, mode in enumerate(modes):
        ax = axes[idx]
        for method in methods:
            xs = []
            ys = []
            yerrs = []
            for lam in lambdas:
                vals = df_ratio.get((lam, mode, method), [])
                if vals:
                    xs.append(lam)
                    ys.append(mean(vals))
                    yerrs.append(stdev(vals) if len(vals) > 1 else 0.0)
            ax.errorbar(xs, ys, yerr=yerrs, marker="o", label=f"Method {method}", capsize=3)
        ax.set_title(f"Mode {mode}")
        ax.set_xlabel("Lambda")
        ax.set_ylabel("GPU Time Used / Requested")
        ax.legend()
        ax.grid(True, alpha=0.3)
        ax.set_ylim(0, 1.05)
    for idx in range(len(modes), len(axes)):
        axes[idx].axis("off")
    fig.suptitle("SRTG-Scheduler: GPU Time Utilization (Used / Requested) vs. Lambda")
    fig.tight_layout()
    fig.savefig(args.plot_gpu_util, dpi=150)
    print(f"Wrote GPU util plot to {args.plot_gpu_util}")

    # Plot 4: capacity utilization (used / (max_gcu * makespan))
    fig, axes = plt.subplots(2, 3, figsize=(14, 8), sharex=True, sharey=True)
    axes = axes.flatten()
    for idx, mode in enumerate(modes):
        ax = axes[idx]
        for method in methods:
            xs = []
            ys = []
            yerrs = []
            for lam in lambdas:
                vals = [r["gpu_usage_time"] / (args.max_gcu * r["makespan"]) if r["makespan"] else 0.0
                        for r in df.get((lam, mode, method), [])]
                if vals:
                    xs.append(lam)
                    ys.append(mean(vals))
                    yerrs.append(stdev(vals) if len(vals) > 1 else 0.0)
            ax.errorbar(xs, ys, yerr=yerrs, marker="o", label=f"Method {method}", capsize=3)
        ax.set_title(f"Mode {mode}")
        ax.set_xlabel("Lambda")
        ax.set_ylabel("GPU Capacity Used (Usage / Max GCU-Time)")
        ax.legend()
        ax.grid(True, alpha=0.3)
        ax.set_ylim(0, 1.05)
    for idx in range(len(modes), len(axes)):
        axes[idx].axis("off")
    fig.suptitle("SRTG-Scheduler: GPU Capacity Utilization vs. Lambda")
    fig.tight_layout()
    fig.savefig(args.plot_capacity, dpi=150)
    print(f"Wrote capacity plot to {args.plot_capacity}")


if __name__ == "__main__":
    sys.exit(main())
