#!/usr/bin/env python3
"""Evaluate the optional structural-copy phase in larger dispersed worlds.

Compares default dispersed worlds with the same worlds under
--structural-copy across sizes and seeds. Every run validates mass/energy
balance with --check. structural_copies comes from the metrics CSV column,
counted from the engine's STRUCT_COPY events (instrumentation only).
"""
import argparse
import collections
import csv
import pathlib
import statistics
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=pathlib.Path, default=pathlib.Path("build-linux/life-sim"))
    parser.add_argument("--output", type=pathlib.Path, required=True)
    parser.add_argument("--summary", type=pathlib.Path)
    parser.add_argument("--seeds", type=int, nargs="+", default=list(range(1, 11)))
    parser.add_argument("--sizes", type=int, nargs="+", default=[24, 48, 96])
    parser.add_argument("--steps", type=int, default=300)
    parser.add_argument("--density", type=int, default=450)
    args = parser.parse_args()
    if (args.steps < 1 or args.density > 1000 or len(set(args.seeds)) != len(args.seeds)
            or any(s < 3 for s in args.sizes)):
        parser.error("Invalid steps, density, seeds or sizes")
    conditions = (("default", []), ("structural_copy", ["--structural-copy"]))
    rows = []
    with tempfile.TemporaryDirectory(prefix="life-structural-dispersed-") as temp:
        root = pathlib.Path(temp)
        for condition, extra in conditions:
            for size in args.sizes:
                for seed in args.seeds:
                    metrics = root / "metrics.csv"
                    if metrics.exists():
                        metrics.unlink()
                    cmd = [str(args.binary.resolve()), "--headless", "--width", str(size),
                           "--height", str(size), "--density", str(args.density),
                           "--seed", str(seed), "--steps", str(args.steps),
                           "--every", str(args.steps), "--check",
                           "--csv", str(metrics), *extra]
                    completed = subprocess.run(cmd, check=True, capture_output=True, text=True)
                    if "balanced=yes" not in completed.stdout:
                        raise RuntimeError(completed.stdout + completed.stderr)
                    with metrics.open(newline="") as f:
                        last = list(csv.DictReader(f))[-1]
                    rows.append({
                        "condition": condition, "size": size, "seed": seed,
                        "steps": args.steps, "groups": int(last["groups"]),
                        "largest": int(last["largest"]), "bonds": int(last["bonds"]),
                        "bonded_sites": int(last["bonded_sites"]),
                        "structural_copies": int(last["structural_copies"]),
                        "mass": int(last["mass"]), "energy": int(last["energy"]),
                        "hash": last["hash"],
                    })
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("w", newline="") as f:
        writer = csv.DictWriter(f, list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)
    grouped = collections.defaultdict(list)
    for row in rows:
        grouped[row["condition"], row["size"]].append(row)
    summary_rows = []
    for (condition, size), subset in sorted(grouped.items()):
        copies = [r["structural_copies"] for r in subset]
        summary_rows.append({
            "condition": condition, "size": size, "n": len(subset),
            "groups_median": statistics.median(r["groups"] for r in subset),
            "largest_median": statistics.median(r["largest"] for r in subset),
            "bonds_median": statistics.median(r["bonds"] for r in subset),
            "bonded_sites_median": statistics.median(r["bonded_sites"] for r in subset),
            "structural_copies_median": statistics.median(copies),
            "structural_copies_mean": statistics.mean(copies),
            "structural_copies_max": max(copies),
            "runs_with_copies": sum(c > 0 for c in copies),
        })
    summary_path = args.summary or args.output.with_name(args.output.stem + "_summary.csv")
    with summary_path.open("w", newline="") as f:
        writer = csv.DictWriter(f, list(summary_rows[0]))
        writer.writeheader()
        writer.writerows(summary_rows)
    for row in summary_rows:
        print(row["condition"], "size=", row["size"], "groups=", row["groups_median"],
              "bonds=", row["bonds_median"], "copies_mean=",
              round(row["structural_copies_mean"], 2), "runs_with_copies=",
              row["runs_with_copies"], "/", row["n"])


if __name__ == "__main__":
    main()
