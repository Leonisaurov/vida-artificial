#!/usr/bin/env python3
"""Linux benchmark. wait4 reports the peak RSS for each individual process."""
import argparse
import csv
import os
import pathlib
import re
import statistics
import subprocess
import tempfile
import time


def measure(command):
    with tempfile.TemporaryFile(mode="w+") as output:
        start = time.perf_counter()
        p = subprocess.Popen(command, stdout=output, stderr=subprocess.STDOUT)
        _, status, usage = os.wait4(p.pid, 0)
        p.returncode = os.waitstatus_to_exitcode(status)
        wall = time.perf_counter() - start
        output.seek(0)
        text = output.read()
        if p.returncode:
            raise RuntimeError(text)
    fields = dict(re.findall(r"(\w+)=([^\s]+)", text))
    return wall, usage.ru_maxrss, fields


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--binary", type=pathlib.Path, default=pathlib.Path("build-linux/life-sim"))
    p.add_argument("--output", type=pathlib.Path, required=True)
    p.add_argument("--steps", type=int, default=100)
    p.add_argument("--repeats", type=int, default=3)
    args = p.parse_args()
    if args.steps < 1 or args.repeats < 1:
        p.error("steps and repeats must be positive")
    rows = []
    for size in (64, 256, 512):
        for density in (100, 450, 900):
            results = []
            for _ in range(args.repeats):
                cmd = [str(args.binary.resolve()), "--headless", "--width", str(size),
                       "--height", str(size), "--density", str(density), "--seed", "42",
                       "--steps", str(args.steps), "--profile"]
                results.append(measure(cmd))
            hashes = {r[2]["hash"] for r in results}
            if len(hashes) != 1:
                raise RuntimeError("Nondeterministic benchmark")
            row = {"size": size, "density_permille": density, "steps": args.steps,
                   "repeats": args.repeats, "hash": hashes.pop(),
                   "peak_rss_kib": max(int(r[2]["rss_hwm_kib"]) for r in results),
                   "wait4_rss_kib": max(r[1] for r in results),
                   "heap_world_bytes": int(results[0][2]["heap_world_bytes"]),
                   "wall_seconds_median": statistics.median(r[0] for r in results)}
            for field in ("seconds", "steps_per_second", "transport", "diffusion", "chemistry", "bonds", "control"):
                row[field] = statistics.median(float(r[2][field]) for r in results)
            rows.append(row)
    with args.output.open("w", newline="") as f:
        writer = csv.DictWriter(f, list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


if __name__ == "__main__":
    main()
