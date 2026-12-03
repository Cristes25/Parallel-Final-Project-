#!/usr/bin/env python3
"""Generate performance plots from results/bench.csv.

Usage:
    python3 scripts/plot_results.py [--csv results/bench.csv] [--out results/plots]
"""

import argparse
import csv
from collections import defaultdict
from pathlib import Path
import statistics

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt


OPS = ["blur", "down_0.5x", "up_2.0x"]
OP_LABELS = {
    "blur": "3x3 Box Blur",
    "down_0.5x": "Bilinear Downscale (0.5x)",
    "up_2.0x": "Bilinear Upscale (2.0x)",
}
SIZES = [512, 1024]
THREADS = [1, 2, 4, 8]

SERIES = [
    ("openmp", "static", "OpenMP (static)", "#1f77b4", "o", "-"),
    ("openmp", "dynamic", "OpenMP (dynamic)", "#ff7f0e", "s", "--"),
    ("pthreads", "-", "Pthreads", "#2ca02c", "^", "-"),
]


def load_rows(csv_path: Path):
    rows = []
    with csv_path.open(newline="", encoding="utf-8") as f:
        for row in csv.DictReader(f):
            row["size"] = int(row["size"])
            row["threads"] = int(row["threads"])
            row["median_ms"] = float(row["median_ms"])
            row["min_ms"] = float(row["min_ms"])
            row["max_ms"] = float(row["max_ms"])
            row["range_ms"] = float(row["range_ms"])
            row["speedup"] = float(row["speedup"])
            row["efficiency"] = float(row["efficiency"])
            rows.append(row)
    return rows


def aggregate(rows):
    """Average metrics across classes (portrait & landscape) per configuration."""
    grouped = defaultdict(list)
    for r in rows:
        key = (r["size"], r["operation"], r["mechanism"], r["schedule"], r["threads"])
        grouped[key].append(r)

    agg = {}
    for key, items in grouped.items():
        agg[key] = {
            "median_ms": statistics.mean(x["median_ms"] for x in items),
            "min_ms": min(x["min_ms"] for x in items),
            "max_ms": max(x["max_ms"] for x in items),
            "speedup": statistics.mean(x["speedup"] for x in items),
            "efficiency": statistics.mean(x["efficiency"] for x in items),
        }
    return agg


def plot_speedup_grid(agg, out_dir: Path):
    fig, axes = plt.subplots(2, 3, figsize=(14, 8), sharex=True)
    for row_idx, size in enumerate(SIZES):
        for col_idx, op in enumerate(OPS):
            ax = axes[row_idx][col_idx]
            ax.plot(THREADS, THREADS, color="#888888", linestyle=":", linewidth=1.2,
                    label="Ideal (linear)")

            for mech, sched, label, color, marker, ls in SERIES:
                ys = [agg[(size, op, mech, sched, p)]["speedup"] for p in THREADS]
                ax.plot(THREADS, ys, color=color, marker=marker, linestyle=ls,
                        linewidth=2, markersize=6, label=label)

            ax.axhline(1.0, color="#bbbbbb", linestyle="-.", linewidth=0.9)
            ax.set_title(f"{OP_LABELS[op]} — {size}x{size}", fontsize=11, fontweight="bold")
            ax.set_xticks(THREADS)
            ax.set_ylim(bottom=0)
            ax.grid(True, linestyle="--", alpha=0.35)
            if row_idx == 1:
                ax.set_xlabel("Threads (p)")
            if col_idx == 0:
                ax.set_ylabel("Speedup (T_seq / T_par)")

    handles, labels = axes[0][0].get_legend_handles_labels()
    fig.legend(handles, labels, loc="lower center", ncol=4, frameon=False, fontsize=10)
    fig.suptitle("Speedup vs. Thread Count (Mean of Portrait & Landscape)",
                 fontsize=13, fontweight="bold", y=0.98)
    fig.tight_layout(rect=[0, 0.06, 1, 0.94])
    fig.savefig(out_dir / "speedup_comparison.png", dpi=150)
    plt.close(fig)


def plot_runtime_grid(agg, out_dir: Path):
    fig, axes = plt.subplots(2, 3, figsize=(14, 8), sharex=True)
    for row_idx, size in enumerate(SIZES):
        for col_idx, op in enumerate(OPS):
            ax = axes[row_idx][col_idx]
            seq_ms = agg[(size, op, "sequential", "-", 1)]["median_ms"]
            ax.axhline(seq_ms, color="#444444", linestyle=":", linewidth=1.4,
                       label=f"Sequential ({seq_ms:.2f} ms)")

            for mech, sched, label, color, marker, ls in SERIES:
                ys = [agg[(size, op, mech, sched, p)]["median_ms"] for p in THREADS]
                ax.plot(THREADS, ys, color=color, marker=marker, linestyle=ls,
                        linewidth=2, markersize=6, label=label)

            ax.set_title(f"{OP_LABELS[op]} — {size}x{size}", fontsize=11, fontweight="bold")
            ax.set_xticks(THREADS)
            ax.set_ylim(bottom=0)
            ax.grid(True, linestyle="--", alpha=0.35)
            if row_idx == 1:
                ax.set_xlabel("Threads (p)")
            if col_idx == 0:
                ax.set_ylabel("Median Time (ms)")

    handles, labels = axes[0][0].get_legend_handles_labels()
    # Keep only generic mechanism names in shared legend
    fig.legend(handles[1:], labels[1:], loc="lower center", ncol=3, frameon=False, fontsize=10)
    fig.suptitle("Median Execution Time vs. Thread Count (Dotted Line = Sequential)",
                 fontsize=13, fontweight="bold", y=0.98)
    fig.tight_layout(rect=[0, 0.06, 1, 0.94])
    fig.savefig(out_dir / "runtime_comparison.png", dpi=150)
    plt.close(fig)


def plot_efficiency_1024(agg, out_dir: Path):
    fig, axes = plt.subplots(1, 3, figsize=(14, 4.5), sharey=True)
    for col_idx, op in enumerate(OPS):
        ax = axes[col_idx]
        for mech, sched, label, color, marker, ls in SERIES:
            ys = [agg[(1024, op, mech, sched, p)]["efficiency"] * 100.0 for p in THREADS]
            ax.plot(THREADS, ys, color=color, marker=marker, linestyle=ls,
                    linewidth=2, markersize=6, label=label)

        ax.axhline(100.0, color="#888888", linestyle=":", linewidth=1.1, label="100% Ideal")
        ax.set_title(f"{OP_LABELS[op]} (1024x1024)", fontsize=11, fontweight="bold")
        ax.set_xticks(THREADS)
        ax.set_xlabel("Threads (p)")
        ax.set_ylim(0, 130)
        ax.grid(True, linestyle="--", alpha=0.35)
        if col_idx == 0:
            ax.set_ylabel("Parallel Efficiency (%)")

    handles, labels = axes[0].get_legend_handles_labels()
    fig.legend(handles, labels, loc="lower center", ncol=4, frameon=False, fontsize=10)
    fig.suptitle("Parallel Efficiency at 1024x1024 (Speedup / p)",
                 fontsize=13, fontweight="bold", y=0.98)
    fig.tight_layout(rect=[0, 0.1, 1, 0.92])
    fig.savefig(out_dir / "efficiency_1024.png", dpi=150)
    plt.close(fig)


def plot_pthreads_focus(rows, out_dir: Path):
    """Plot Pthreads speedup across portrait/landscape for 512 and 1024."""
    fig, axes = plt.subplots(1, 3, figsize=(14, 4.5), sharey=False)
    styles = [
        ("portrait", 512, "#1f77b4", "o", "--", "Portrait 512"),
        ("landscape", 512, "#aec7e8", "s", "--", "Landscape 512"),
        ("portrait", 1024, "#2ca02c", "o", "-", "Portrait 1024"),
        ("landscape", 1024, "#98df8a", "s", "-", "Landscape 1024"),
    ]
    lookup = {
        (r["class"], r["size"], r["operation"], r["threads"]): r["speedup"]
        for r in rows if r["mechanism"] == "pthreads"
    }

    for col_idx, op in enumerate(OPS):
        ax = axes[col_idx]
        ax.plot(THREADS, THREADS, color="#888888", linestyle=":", linewidth=1.1, label="Ideal")
        for cls, size, color, marker, ls, label in styles:
            ys = [lookup[(cls, size, op, p)] for p in THREADS]
            ax.plot(THREADS, ys, color=color, marker=marker, linestyle=ls,
                    linewidth=2, markersize=5, label=label)
        ax.axhline(1.0, color="#bbbbbb", linestyle="-.", linewidth=0.9)
        ax.set_title(OP_LABELS[op], fontsize=11, fontweight="bold")
        ax.set_xticks(THREADS)
        ax.set_xlabel("Threads (p)")
        ax.set_ylim(bottom=0)
        ax.grid(True, linestyle="--", alpha=0.35)
        if col_idx == 0:
            ax.set_ylabel("Pthreads Speedup")

    handles, labels = axes[0].get_legend_handles_labels()
    fig.legend(handles, labels, loc="lower center", ncol=5, frameon=False, fontsize=9.5)
    fig.suptitle("Pthreads Scaling by Image Class and Resolution",
                 fontsize=13, fontweight="bold", y=0.98)
    fig.tight_layout(rect=[0, 0.1, 1, 0.92])
    fig.savefig(out_dir / "pthreads_scaling.png", dpi=150)
    plt.close(fig)


def main():
    parser = argparse.ArgumentParser(description="Generate benchmark plots from CSV.")
    parser.add_argument("--csv", type=Path, default=Path("results/bench.csv"))
    parser.add_argument("--out", type=Path, default=Path("results/plots"))
    args = parser.parse_args()

    if not args.csv.exists():
        raise SystemExit(f"CSV not found: {args.csv}")

    args.out.mkdir(parents=True, exist_ok=True)
    rows = load_rows(args.csv)
    agg = aggregate(rows)

    plot_speedup_grid(agg, args.out)
    plot_runtime_grid(agg, args.out)
    plot_efficiency_1024(agg, args.out)
    plot_pthreads_focus(rows, args.out)

    print(f"Generated 4 plots in {args.out}/")


if __name__ == "__main__":
    main()
