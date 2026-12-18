#!/usr/bin/env python3
"""Compare grid sizes and virtual step durations at equal elapsed virtual time."""
import argparse
import csv
import pathlib
import subprocess
import tempfile

from run import read_frame

p = argparse.ArgumentParser()
p.add_argument("--binary", type=pathlib.Path, default=pathlib.Path("build-linux/life-sim"))
p.add_argument("--output", type=pathlib.Path, required=True)
p.add_argument("--duration", type=int, default=120)
p.add_argument("--seeds", type=int, nargs="+", default=[1, 2, 3, 4, 5])
args = p.parse_args()
if args.duration < 1 or any(s < 0 or s >= 2**64 for s in args.seeds):
    p.error("Invalid duration or seeds")
rows = []
with tempfile.TemporaryDirectory(prefix="life-sensitivity-") as temp:
    root = pathlib.Path(temp)
    for size in (24, 48, 96):
        for substeps in (1, 2, 4):
            for seed in args.seeds:
                state, metrics = root / "state.life", root / "metrics.csv"
                cmd = [str(args.binary.resolve()), "--headless", "--width", str(size),
                       "--height", str(size), "--substeps", str(substeps), "--seed", str(seed),
                       "--steps", str(args.duration * substeps), "--every", str(args.duration * substeps),
                       "--check", "--save", str(state), "--csv", str(metrics)]
                subprocess.run(cmd, check=True, capture_output=True, text=True)
                with metrics.open(newline="") as f:
                    last = list(csv.DictReader(f))[-1]
                _, _, _, _, _, bonds, _ = read_frame(state)
                horizontal = sum(bool(b & 2) for b in bonds)
                vertical = sum(bool(b & 4) for b in bonds)
                rows.append({"size": size, "substeps": substeps, "duration": args.duration,
                             "seed": seed, "groups": last["groups"], "largest": last["largest"],
                             "horizontal_bonds": horizontal, "vertical_bonds": vertical,
                             "orientation_imbalance": (horizontal - vertical) / (horizontal + vertical)
                             if horizontal + vertical else 0, "hash": last["hash"]})
with args.output.open("w", newline="") as f:
    writer = csv.DictWriter(f, list(rows[0]))
    writer.writeheader()
    writer.writerows(rows)
