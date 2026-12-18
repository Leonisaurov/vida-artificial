#!/usr/bin/env python3
"""Profile the read-only structure tracker on small and large groupings.

Compares world time with and without --track-csv and records the tracker's
own time (reported by --profile) across world sizes and seeded structure
sizes.  This exercises linear overlap accounting and the signature-hash
bucket search when a grouping splits or moves.  All runs are headless and
use --check.  Results are timing observations from one machine, not a
physical performance guarantee.
"""
import argparse
import csv
import pathlib
import re
import subprocess
import tempfile
import time


def run(binary, args, out_dir, tag):
    metrics = out_dir / f"{tag}.csv"
    track = out_dir / f"{tag}_track.csv"
    cmd = [str(binary), "--headless", *map(str, args), "--check", "--profile",
           "--csv", str(metrics)]
    start = time.perf_counter()
    p_track = None
    if tag.endswith("_tracked"):
        p_track = subprocess.run(cmd + ["--track-csv", str(track)],
                                 capture_output=True, text=True)
        if p_track.returncode:
            raise RuntimeError(p_track.stderr + p_track.stdout)
    else:
        p_track = subprocess.run(cmd, capture_output=True, text=True)
        if p_track.returncode:
            raise RuntimeError(p_track.stderr + p_track.stdout)
    wall = time.perf_counter() - start
    text = p_track.stdout
    fields = dict(re.findall(r"(\w+)=([^\s]+)", text.splitlines()[0]))
    tracker_seconds = 0.0
    m = re.search(r"tracker_seconds=([0-9.]+)", text)
    if m:
        tracker_seconds = float(m.group(1))
    if "balanced=yes" not in text:
        raise RuntimeError(text)
    return wall, float(fields.get("seconds", 0.0)), tracker_seconds, fields["hash"]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--binary", type=pathlib.Path,
                   default=pathlib.Path("build-linux/life-sim"))
    p.add_argument("--output", type=pathlib.Path, required=True)
    p.add_argument("--repeats", type=int, default=3)
    args = p.parse_args()
    binary = args.binary.resolve()
    # name, size, density, steps, seed structure size, phases flags
    cases = (
        ("ring15_64_frozen", 64, 0, 200, 15, ["--no-transport", "--no-diffusion", "--no-reactions", "--no-bonds"]),
        ("ring15_64_bonds", 64, 0, 200, 15, ["--no-transport", "--no-diffusion", "--no-reactions"]),
        ("ring31_256_frozen", 256, 0, 100, 31, ["--no-transport", "--no-diffusion", "--no-reactions", "--no-bonds"]),
        ("ring31_256_bonds", 256, 0, 100, 31, ["--no-transport", "--no-diffusion", "--no-reactions"]),
        ("dense_256", 256, 450, 100, 15, []),
        ("dense_512", 512, 450, 50, 15, []),
    )
    rows = []
    with tempfile.TemporaryDirectory(prefix="life-trackprof-") as temp:
        root = pathlib.Path(temp)
        for name, size, density, steps, ring, extra in cases:
            base = ["--width", str(size), "--height", str(size),
                    "--density", str(density), "--heat", "0" if density == 0 else "12",
                    "--mutation", "0" if density == 0 else "25",
                    "--boundary", "periodic", "--seed", "3",
                    "--steps", str(steps), "--every", str(steps),
                    "--seed-structure", "ring", "--structure-size", str(ring),
                    *extra]
            plain_wall, plain_world, _, plain_hash = run(
                binary, base, root, f"{name}_plain")
            tracked_wall, tracked_world, tracker_seconds, tracked_hash = run(
                binary, base, root, f"{name}_tracked")
            if plain_hash != tracked_hash:
                raise RuntimeError(f"tracker changed hash for {name}")
            # Repeat tracked run for a median tracker time.
            times = [tracker_seconds]
            for _ in range(max(1, args.repeats - 1)):
                _, _, ts, h = run(binary, base, root, f"{name}_tracked")
                if h != plain_hash:
                    raise RuntimeError(f"tracker changed hash for {name}")
                times.append(ts)
            times.sort()
            rows.append({
                "case": name, "size": size, "density": density,
                "steps": steps, "ring_size": ring,
                "plain_world_seconds": round(plain_world, 6),
                "tracked_world_seconds": round(tracked_world, 6),
                "plain_wall_seconds": round(plain_wall, 6),
                "tracked_wall_seconds": round(tracked_wall, 6),
                "tracker_seconds_median": round(times[len(times) // 2], 6),
                "tracker_us_per_step": round(1e6 * times[len(times) // 2] / steps, 3),
                "hash_equal": 1, "hash": plain_hash,
            })
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0]))
        w.writeheader()
        w.writerows(rows)
    for r in rows:
        print(f"{r['case']:20} world {r['plain_world_seconds']:.4f} -> "
              f"{r['tracked_world_seconds']:.4f} s, tracker "
              f"{r['tracker_seconds_median']:.4f} s "
              f"({r['tracker_us_per_step']:.1f} us/step)")
    print(f"wrote {len(rows)} rows to {args.output}")


if __name__ == "__main__":
    main()
