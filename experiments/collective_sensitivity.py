#!/usr/bin/env python3
"""Sensitivity of the experimental collective phase across sizes, substeps and seeds.

Compares the default dispersed rules with the same worlds under --collective.
All runs validate mass/energy balance with --check. No criterion is interpreted
as adaptive selection; it is a numerical sensitivity and conservation check.
"""
import argparse
import collections
import csv
import pathlib
import statistics
import subprocess
import tempfile

from run import read_frame


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=pathlib.Path, default=pathlib.Path("build-linux/life-sim"))
    parser.add_argument("--output", type=pathlib.Path, required=True)
    parser.add_argument("--summary", type=pathlib.Path)
    parser.add_argument("--duration", type=int, default=120)
    parser.add_argument("--seeds", type=int, nargs="+", default=list(range(1, 11)))
    parser.add_argument("--sizes", type=int, nargs="+", default=[24, 48, 96])
    parser.add_argument("--substeps", type=int, nargs="+", default=[1, 2, 4])
    parser.add_argument("--boundaries", choices=["periodic", "closed"], nargs="+",
                        default=["periodic"])
    args = parser.parse_args()
    if (args.duration < 1 or any(s < 0 or s >= 2**64 for s in args.seeds)
            or len(set(args.seeds)) != len(args.seeds) or any(s < 3 for s in args.sizes)
            or any(s not in (1, 2, 4) for s in args.substeps)
            or len(set(args.boundaries)) != len(args.boundaries)):
        parser.error("Invalid duration, seeds, sizes, substeps or boundaries")
    conditions = (("dispersed", []), ("collective", ["--collective"]))
    rows = []
    with tempfile.TemporaryDirectory(prefix="life-collective-") as temp:
        root = pathlib.Path(temp)
        for condition, extra in conditions:
            for boundary in args.boundaries:
                for size in args.sizes:
                    for substeps in args.substeps:
                        for seed in args.seeds:
                            state, metrics = root / "state.life", root / "metrics.csv"
                            steps = args.duration * substeps
                            cmd = [str(args.binary.resolve()), "--headless", "--width", str(size),
                                   "--height", str(size), "--substeps", str(substeps),
                                   "--boundary", boundary, "--seed", str(seed),
                                   "--steps", str(steps), "--every", str(steps), "--check",
                                   "--save", str(state), "--csv", str(metrics), *extra]
                            completed = subprocess.run(cmd, check=True, capture_output=True, text=True)
                            if "balanced=yes" not in completed.stdout:
                                raise RuntimeError(completed.stdout + completed.stderr)
                            with metrics.open(newline="") as f:
                                last = list(csv.DictReader(f))[-1]
                            _, _, _, _, types, bonds, _ = read_frame(state)
                            horizontal = sum(bool(b & 2) for b in bonds)
                            vertical = sum(bool(b & 4) for b in bonds)
                            rows.append({
                                "condition": condition, "boundary": boundary,
                                "size": size, "substeps": substeps,
                                "duration": args.duration, "seed": seed,
                                "groups": int(last["groups"]), "largest": int(last["largest"]),
                                "bonds": int(last["bonds"]),
                                "bonded_sites": int(last["bonded_sites"]),
                                "mass": int(last["mass"]), "energy": int(last["energy"]),
                                "horizontal_bonds": horizontal, "vertical_bonds": vertical,
                                "orientation_imbalance": (horizontal - vertical) / (horizontal + vertical)
                                if horizontal + vertical else 0,
                                "hash": last["hash"],
                            })
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("w", newline="") as f:
        writer = csv.DictWriter(f, list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)

    grouped = collections.defaultdict(list)
    for row in rows:
        grouped[row["condition"], row["boundary"], row["size"], row["substeps"]].append(row)
    summary_rows = []
    for (condition, boundary, size, substeps), subset in sorted(grouped.items()):
        summary_rows.append({
            "condition": condition, "boundary": boundary, "size": size,
            "substeps": substeps, "n": len(subset),
            "groups_median": statistics.median(r["groups"] for r in subset),
            "largest_median": statistics.median(r["largest"] for r in subset),
            "bonds_median": statistics.median(r["bonds"] for r in subset),
            "bonded_sites_median": statistics.median(r["bonded_sites"] for r in subset),
            "orientation_imbalance_median": statistics.median(
                r["orientation_imbalance"] for r in subset),
            "orientation_imbalance_mean": statistics.mean(
                r["orientation_imbalance"] for r in subset),
        })
    summary_path = args.summary or args.output.with_name(args.output.stem + "_summary.csv")
    with summary_path.open("w", newline="") as f:
        writer = csv.DictWriter(f, list(summary_rows[0]))
        writer.writeheader()
        writer.writerows(summary_rows)
    for row in summary_rows:
        print(row["condition"], "boundary=", row["boundary"], "size=", row["size"],
              "substeps=", row["substeps"], "groups=", row["groups_median"],
              "largest=", row["largest_median"], "bonds=", row["bonds_median"],
              "imb=", round(row["orientation_imbalance_median"], 4))


if __name__ == "__main__":
    main()
