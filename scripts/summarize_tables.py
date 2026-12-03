#!/usr/bin/env python3
"""Print Markdown summary tables from results/bench.csv.

Usage:
    python3 scripts/summarize_tables.py [--csv results/bench.csv]
"""

import argparse
import csv
from pathlib import Path


def load_rows(csv_path: Path):
    with csv_path.open(newline="", encoding="utf-8") as f:
        return list(csv.DictReader(f))


def print_seq_table(rows):
    print("### Sequential Baseline\n")
    print("| Image | Operation | Output | Median (ms) | Min (ms) | Max (ms) | Range (ms) |")
    print("|---|---|---|---:|---:|---:|---:|")
    for r in rows:
        if r["mechanism"] != "sequential":
            continue
        out_dim = f"{r['out_w']}x{r['out_h']}"
        print(
            f"| `{r['image']}` | `{r['operation']}` | {out_dim} | "
            f"{float(r['median_ms']):.3f} | {float(r['min_ms']):.3f} | "
            f"{float(r['max_ms']):.3f} | {float(r['range_ms']):.3f} |"
        )
    print()


def print_mechanism_table(rows, mech, title, include_sched=False):
    print(f"### {title}\n")
    if include_sched:
        print("| Image | Operation | Schedule | p | Median (ms) | Range (ms) | Speedup | Efficiency |")
        print("|---|---|---|---:|---:|---:|---:|---:|")
    else:
        print("| Image | Operation | p | Median (ms) | Range (ms) | Speedup | Efficiency |")
        print("|---|---|---:|---:|---:|---:|---:|")

    for r in rows:
        if r["mechanism"] != mech:
            continue
        eff_pct = float(r["efficiency"]) * 100.0
        if include_sched:
            print(
                f"| `{r['image']}` | `{r['operation']}` | `{r['schedule']}` | {r['threads']} | "
                f"{float(r['median_ms']):.3f} | {float(r['range_ms']):.3f} | "
                f"{float(r['speedup']):.2f}x | {eff_pct:.1f}% |"
            )
        else:
            print(
                f"| `{r['image']}` | `{r['operation']}` | {r['threads']} | "
                f"{float(r['median_ms']):.3f} | {float(r['range_ms']):.3f} | "
                f"{float(r['speedup']):.2f}x | {eff_pct:.1f}% |"
            )
    print()


def print_best_comparison(rows):
    print("### Best Speedup Comparison per Image & Operation\n")
    print("| Image | Operation | Seq (ms) | OMP static best | OMP dynamic best | Pthreads best |")
    print("|---|---|---:|---|---|---|")

    groups = {}
    order = []
    for r in rows:
        key = (r["image"], r["operation"])
        if key not in groups:
            groups[key] = []
            order.append(key)
        groups[key].append(r)

    def best_str(items, mech, sched=None):
        cand = [x for x in items if x["mechanism"] == mech and (sched is None or x["schedule"] == sched)]
        best = min(cand, key=lambda x: float(x["median_ms"]))
        return f"{float(best['median_ms']):.3f} ms ({float(best['speedup']):.2f}x @ p={best['threads']})"

    for key in order:
        items = groups[key]
        seq = next(x for x in items if x["mechanism"] == "sequential")
        print(
            f"| `{key[0]}` | `{key[1]}` | {float(seq['median_ms']):.3f} | "
            f"{best_str(items, 'openmp', 'static')} | "
            f"{best_str(items, 'openmp', 'dynamic')} | "
            f"{best_str(items, 'pthreads')} |"
        )
    print()


def main():
    parser = argparse.ArgumentParser(description="Print Markdown tables from bench.csv.")
    parser.add_argument("--csv", type=Path, default=Path("results/bench.csv"))
    args = parser.parse_args()

    rows = load_rows(args.csv)
    print_seq_table(rows)
    print_mechanism_table(rows, "openmp", "OpenMP (Static vs. Dynamic)", include_sched=True)
    print_mechanism_table(rows, "pthreads", "Pthreads", include_sched=False)
    print_best_comparison(rows)


if __name__ == "__main__":
    main()
