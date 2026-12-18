#!/usr/bin/env python3
"""Pre-registered controls for the optional structural-copy experimental phase.

The phase is disabled unless config.phases includes LIFE_STRUCT_COPY (32).
A bonded template copies its pattern onto adjacent free components of the same
types; each copied bond consumes one heat unit and a bond may be omitted with
probability mutation/1000. Positive fixtures and negative controls are
generated as valid .life files (format v1) and run headless with --check.
"""
import argparse
import collections
import csv
import json
import pathlib
import statistics
import struct
import subprocess
import tempfile

from run import groups as linked_groups, read_frame

MASK64 = (1 << 64) - 1
TYPES = {".": 0, "A": 1, "B": 2, "C": 3}
INTERNAL = (0, 3, 1, 3)
VALENCE = (0, 1, 1, 2)
E_BIT, S_BIT = 2, 4
W_BIT, N_BIT = 8, 1


def cmul(a, b):
    return (a * b) & MASK64


def rng_seed(seed, stream=54):
    inc = ((stream << 1) | 1) & MASK64
    state = 0

    def nxt(st):
        old = st
        st = (cmul(old, 6364136223846793005) + inc) & MASK64
        return st
    state = nxt(state)
    state = (state + seed) & MASK64
    state = nxt(state)
    return state, inc


def write_fixture(path, width, height, cells, seed, phases, mutation, boundary=1):
    """cells: dict (x, y) -> (type char in A/B/C, heat, bonds mask)."""
    sites = [("." , 0, 0) for _ in range(width * height)]
    for (x, y), (kind, heat, bond) in cells.items():
        sites[y * width + x] = (kind, heat, bond)
    mass = a_count = b_count = heat_total = bonds_total = 0
    for kind, heat, bond in sites:
        t = TYPES[kind]
        mass += (1 if t in (1, 2) else 2 if t in (3, 4) else 0)
        a_count += (1 if t in (1, 3) else 0)
        b_count += (1 if t in (2, 3) else 0)
        heat_total += heat
        bonds_total += bool(bond & E_BIT) + bool(bond & S_BIT)
    energy = sum(heat + INTERNAL[TYPES[kind]] for kind, heat, _ in sites) + bonds_total
    state, inc = rng_seed(seed)
    payload = bytearray()
    payload += b"LIFE17\r\n"
    payload += struct.pack("<II", 1, 1)
    payload += struct.pack("<10I", width, height, 0, 0, mutation, phases, 0, 1, 0, boundary)
    payload += struct.pack("<QQ", state, inc)
    payload += struct.pack("<11Q", 0, 0, 0, 0, 1, energy, mass, a_count, b_count, 0, 0)
    payload += struct.pack("<8Q", *([0] * 8))
    payload += struct.pack("<Q", seed)
    for kind, heat, bond in sites:
        payload += struct.pack("<BBBI", TYPES[kind], bond, 0, heat)
    h = 14695981039346656037
    for byte in payload:
        h = cmul(h ^ byte, 1099511628211)
    payload += struct.pack("<Q", h)
    path.write_bytes(bytes(payload))


def dimer_cells(target_heat=5, swapped=False, include_target=True, phases=32):
    cells = {
        (1, 2): ("A", 5, E_BIT), (2, 2): ("B", 5, W_BIT),
    }
    if include_target:
        first, second = ("B", "A") if swapped else ("A", "B")
        cells[(4, 2)] = (first, target_heat, 0)
        cells[(5, 2)] = (second, target_heat, 0)
    return cells


def chain_cells(target_heat=5):
    return {
        (1, 2): ("A", 5, E_BIT), (2, 2): ("C", 5, W_BIT | E_BIT),
        (3, 2): ("B", 5, W_BIT),
        (5, 2): ("A", target_heat, 0), (6, 2): ("C", target_heat, 0),
        (7, 2): ("B", target_heat, 0),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--binary", type=pathlib.Path, default=pathlib.Path("build-linux/life-sim"))
    parser.add_argument("--output", type=pathlib.Path, required=True)
    parser.add_argument("--seeds", type=int, nargs="+", default=list(range(1, 11)))
    parser.add_argument("--steps", type=int, default=300)
    args = parser.parse_args()
    if args.steps < 1 or len(set(args.seeds)) != len(args.seeds):
        parser.error("steps must be positive and seeds distinct")
    binary = args.binary.resolve()
    args.output.mkdir(parents=True, exist_ok=False)
    conditions = {
        "positive_dimer": {"cells": dimer_cells(), "phases": 32, "mutation": 0},
        "positive_chain": {"cells": chain_cells(), "phases": 32, "mutation": 0},
        "control_phase_off": {"cells": dimer_cells(), "phases": 0, "mutation": 0},
        "control_wrong_types": {"cells": dimer_cells(swapped=True), "phases": 32, "mutation": 0},
        "control_no_heat": {"cells": dimer_cells(target_heat=0), "phases": 32, "mutation": 0},
        "control_lethal_mutation": {"cells": dimer_cells(), "phases": 32, "mutation": 1000},
        "mutated_chain_500": {"cells": chain_cells(), "phases": 32, "mutation": 500},
    }
    manifest = {
        "format": 1, "seeds": args.seeds, "steps": args.steps,
        "phase_bit": 32, "conditions": {k: {"phases": v["phases"], "mutation": v["mutation"]}
                                        for k, v in conditions.items()},
        "criteria": {
            "positive": "exact copy: final_groups == 2, copy_size == template size, balance valid",
            "phase_off": "no copy: final_groups == 1",
            "wrong_types": "no copy: final_groups == 1",
            "no_heat": "no copy: final_groups == 1 (target initiator cannot pay the bond)",
            "lethal_mutation_1000": "no copy: final_groups == 1 (the only bond is always skipped)",
            "mutated_chain_500": "final copy of 3 sites (exact) or 2 sites (one bond omitted), never more than 2 groups",
        },
        "runs": [],
    }
    rows = []
    try:
        for name, spec in conditions.items():
            for seed in args.seeds:
                run_dir = args.output / f"{name}-{seed}"
                run_dir.mkdir()
                fixture = run_dir / "fixture.life"
                write_fixture(fixture, 16, 8, spec["cells"], seed, spec["phases"], spec["mutation"])
                frames = run_dir / "frames"
                frames.mkdir()
                metrics = run_dir / "metrics.csv"
                cmd = [str(binary), "--headless", "--load", str(fixture.resolve()),
                       "--steps", str(args.steps), "--every", str(args.steps), "--check",
                       "--csv", str(metrics.resolve()), "--snapshots", str(frames.resolve())]
                completed = subprocess.run(cmd, text=True, capture_output=True)
                (run_dir / "stdout.txt").write_text(completed.stdout)
                (run_dir / "stderr.txt").write_text(completed.stderr)
                manifest["runs"].append({"condition": name, "seed": seed, "command": cmd,
                                         "returncode": completed.returncode})
                completed.check_returncode()
                if "balanced=yes" not in completed.stdout:
                    raise RuntimeError(completed.stdout + completed.stderr)
                with metrics.open(newline="") as f:
                    last = list(csv.DictReader(f))[-1]
                last_frame = sorted(frames.glob("*.life"))[-1]
                _, width, height, boundary, types, bonds, _ = read_frame(last_frame)
                labels, sizes = linked_groups(width, height, boundary, types, bonds)
                group_sizes = sorted(sizes, reverse=True)
                rows.append({
                    "condition": name, "seed": seed, "steps": args.steps,
                    "groups": int(last["groups"]), "largest": int(last["largest"]),
                    "bonds": int(last["bonds"]), "heat": int(last["heat"]),
                    "mass": int(last["mass"]), "energy": int(last["energy"]),
                    "copy_size": group_sizes[1] if len(group_sizes) > 1 else 0,
                })
        with (args.output / "summary.csv").open("w", newline="") as f:
            writer = csv.DictWriter(f, list(rows[0]))
            writer.writeheader()
            writer.writerows(rows)
        aggregate = []
        for name in conditions:
            subset = [r for r in rows if r["condition"] == name]
            aggregate.append({
                "condition": name, "n": len(subset),
                "final_groups_values": sorted({r["groups"] for r in subset}),
                "copy_size_values": sorted({r["copy_size"] for r in subset}),
                "copy_formed": sum(r["copy_size"] > 0 for r in subset),
                "mutated_copies": sum(r["copy_size"] == 2 for r in subset) if name == "mutated_chain_500" else 0,
                "exact_copies": sum(r["copy_size"] == 3 for r in subset) if name == "mutated_chain_500" else 0,
                "mass_median": statistics.median(r["mass"] for r in subset),
                "energy_median": statistics.median(r["energy"] for r in subset),
            })
        (args.output / "aggregate.json").write_text(json.dumps(aggregate, indent=2) + "\n")
        for agg in aggregate:
            print(agg["condition"], "n=", agg["n"], "groups=", agg["final_groups_values"],
                  "copy_sizes=", agg["copy_size_values"], "copies=", agg["copy_formed"],
                  "mutated=", agg["mutated_copies"], "exact=", agg["exact_copies"])
    finally:
        (args.output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")


if __name__ == "__main__":
    main()
