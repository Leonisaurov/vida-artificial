#!/usr/bin/env python3
"""Summarize recorded runs without interpreting persistence as replication."""
import argparse
import csv
import pathlib
import statistics


def read(path):
    with path.open(newline="") as f:
        return list(csv.DictReader(f))


def write(path, rows):
    if not rows:
        return
    with path.open("w", newline="") as f:
        writer = csv.DictWriter(f, list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


def main():
    p = argparse.ArgumentParser()
    p.add_argument("directory", type=pathlib.Path)
    root = p.parse_args().directory
    import json
    manifest = json.loads((root / "manifest.json").read_text())
    summary, selection, recovery, runs = [], [], [], {}
    for run in manifest["runs"]:
        name, seed = run["condition"], run["seed"]
        directory = root / f"{name}-{seed}"
        metrics, tracks = read(directory / "metrics.csv"), read(directory / "tracking.csv")
        last, track = metrics[-1], tracks[-1]
        runs[name, seed] = metrics
        if name.startswith("control"):
            for gene in range(4):
                exposure, children = int(last[f"exposure_{gene}"]), int(last[f"offspring_{gene}"])
                selection.append({"condition": name, "seed": seed, "parent_gene": gene,
                                  "parent_ticks": exposure, "offspring": children,
                                  "offspring_per_parent_tick": children / exposure if exposure else ""})
        summary.append({"condition": name, "seed": seed, "births": last["births"],
                        "replicators": last["replicators"], "mutations": last["mutations"],
                        "deaths": last["deaths"], "groups": last["groups"],
                        "largest": last["largest"], "max_age_samples": track["max_age_samples"],
                        "first_sampled_extinction": next((r["tick"] for r in metrics
                           if name.startswith("control") and int(r["replicators"]) == 0), "")})
    for seed in manifest["seeds"]:
        baseline = {r["tick"]: r for r in runs["dispersed", seed]}
        for row in runs["disturbed", seed]:
            tick = row["tick"]
            if tick not in baseline:
                continue
            ref = baseline[tick]
            recovery.append({"seed": seed, "tick": tick, "baseline_groups": ref["groups"],
                             "disturbed_groups": row["groups"], "baseline_bonds": ref["bonds"],
                             "disturbed_bonds": row["bonds"]})
    aggregate = []
    for name in manifest["conditions"]:
        subset = [r for r in summary if r["condition"] == name]
        for metric in ("births", "replicators", "mutations", "deaths", "groups", "largest", "max_age_samples"):
            values = [int(r[metric]) for r in subset]
            aggregate.append({"condition": name, "metric": metric, "n": len(values),
                              "min": min(values), "median": statistics.median(values), "max": max(values)})
    write(root / "runs.csv", summary)
    write(root / "selection.csv", selection)
    write(root / "recovery.csv", recovery)
    write(root / "aggregate.csv", aggregate)


if __name__ == "__main__":
    main()
