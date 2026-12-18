#!/usr/bin/env python3
"""Compare base chemistry with the optional extended chemistry and phases.

Conditions (all with --check, mass/energy checked on every sample):
- base: default A, B, C reactions, bonds and transport.
- extended: adds trivalent D (A + B next to an existing bond forms D without
  heat release), usable charge stored by D -> C relaxation, charge dissipation
  to heat, and charge-paid reverse reaction C -> A + B.
- extended_collective: extended chemistry plus optional rigid group movement,
  which pays one charge per moved site and dissipates it as heat.
- extended_carried: extended chemistry plus reserves travelling with matter
  when free components or bonded groups move (--carried).
- extended_reorganize: extended chemistry plus local bond migration preserving
  bond count and energy (--reorganize).

Every extended world must satisfy the total charge identity
  final charge = charge_events - discharge_events - charge_bonds
                 - paid_move_sites - reverse_charge - charge_structural
(initial charge is zero in these random worlds). Carrying a reserve preserves
the total, so it does not appear in the identity. The usable chemical energy
(internal + charge) must be non-increasing in extended worlds: dispersed heat
can never be converted back into usable work. Results are descriptive: more
bonds are not evidence of evolution, adaptive advantage or functional
complexity, and nothing here implies life or spontaneous replication.
"""
import argparse
import collections
import csv
import pathlib
import statistics
import subprocess
import tempfile

CONDITIONS = (
    ("base", []),
    ("extended", ["--extended"]),
    ("extended_collective", ["--extended", "--collective"]),
    ("extended_carried", ["--extended", "--carried"]),
    ("extended_reorganize", ["--extended", "--reorganize"]),
)
EXTENDED_CONDITIONS = {name for name, _ in CONDITIONS if name != "base"}
METRICS = (
    "groups", "largest", "bonds", "bonded_sites", "cycles", "branched",
    "ring_groups", "tree_groups", "branched_groups", "max_degree",
    "diverse_signatures", "groups_size2", "groups_size3", "groups_size4",
    "groups_size5", "groups_size6_10", "d_sites", "charge",
    "branch_events", "charge_events", "discharge_events", "relax_events",
    "charge_bonds", "paid_moves", "paid_move_sites", "charge_reverse",
    "charge_structural", "rewire_events", "carry_events",
    "carried_charge_units", "type_changes", "bond_changes",
)


def median(subset, key):
    return statistics.median(int(r[key]) for r in subset)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=pathlib.Path, default=pathlib.Path("build-linux/life-sim"))
    parser.add_argument("--output", type=pathlib.Path, required=True)
    parser.add_argument("--summary", type=pathlib.Path)
    parser.add_argument("--seeds", type=int, nargs="+", default=list(range(1, 11)))
    parser.add_argument("--sizes", type=int, nargs="+", default=[48, 96])
    parser.add_argument("--boundaries", choices=["periodic", "closed"], nargs="+",
                        default=["periodic", "closed"])
    parser.add_argument("--steps", type=int, default=300)
    parser.add_argument("--density", type=int, default=450)
    parser.add_argument("--heat", type=int, default=12)
    parser.add_argument("--mutation", type=int, default=25)
    args = parser.parse_args()
    if (args.steps < 1 or not (0 <= args.density <= 1000) or not (0 <= args.heat <= 1000000)
            or not (0 <= args.mutation <= 1000) or len(set(args.seeds)) != len(args.seeds)
            or any(s < 3 for s in args.sizes) or len(set(args.boundaries)) != len(args.boundaries)):
        parser.error("invalid steps, density, heat, mutation, seeds, sizes or boundaries")
    binary = args.binary.resolve()
    rows = []
    with tempfile.TemporaryDirectory(prefix="life-extended-chem-") as temp:
        root = pathlib.Path(temp)
        for condition, extra in CONDITIONS:
            for boundary in args.boundaries:
                for size in args.sizes:
                    for seed in args.seeds:
                        metrics = root / "metrics.csv"
                        if metrics.exists():
                            metrics.unlink()
                        cmd = [str(binary), "--headless", "--width", str(size),
                               "--height", str(size), "--density", str(args.density),
                               "--heat", str(args.heat), "--mutation", str(args.mutation),
                               "--boundary", boundary, "--seed", str(seed),
                               "--steps", str(args.steps), "--every", str(args.steps),
                               "--check", "--csv", str(metrics), *extra]
                        completed = subprocess.run(cmd, check=True, capture_output=True, text=True)
                        if "balanced=yes" not in completed.stdout:
                            raise RuntimeError(completed.stdout + completed.stderr)
                        with metrics.open(newline="") as f:
                            samples = list(csv.DictReader(f))
                        if len(samples) != 2:
                            raise RuntimeError(f"expected initial and final samples: {metrics}")
                        first, last = samples[0], samples[-1]
                        for row in samples:
                            if int(row["energy"]) != (int(first["energy"]) + int(row["energy_in"])
                                                      - int(row["energy_out"])):
                                raise RuntimeError(f"energy mismatch in {cmd}")
                            if int(row["mass"]) != int(first["mass"]):
                                raise RuntimeError(f"mass mismatch in {cmd}")
                        row = {
                            "condition": condition, "boundary": boundary,
                            "size": size, "seed": seed, "steps": args.steps,
                            "density": args.density, "heat": args.heat,
                            "mutation": args.mutation,
                            "mass": first["mass"], "energy": last["energy"],
                            "hash": last["hash"],
                        }
                        for key in METRICS:
                            row[key] = int(last[key])
                        # Structural copies are not enabled in these conditions.
                        # The charge identity and the usable-energy restriction
                        # must hold for every sampled row.
                        identity_ok = True
                        usable_ok = True
                        previous_usable = None
                        for sample in samples:
                            lhs = int(sample["charge"])
                            rhs = (int(sample["charge_events"]) - int(sample["discharge_events"])
                                   - int(sample["charge_bonds"]) - int(sample["paid_move_sites"])
                                   - int(sample["charge_reverse"])
                                   - int(sample["charge_structural"]))
                            usable = int(sample["usable_chemical"])
                            if previous_usable is not None and usable > previous_usable:
                                usable_ok = False
                            previous_usable = usable
                            if condition == "base":
                                identity_ok = identity_ok and lhs == 0 and rhs == 0
                            else:
                                identity_ok = identity_ok and lhs == rhs
                        if not identity_ok:
                            raise RuntimeError(f"charge bookkeeping mismatch in {cmd}")
                        # Allow at most one usable-energy gain on the very first
                        # sample transition in base worlds only; extended worlds
                        # must never increase internal + charge.
                        if condition != "base" and not usable_ok:
                            raise RuntimeError(f"usable energy increased in {cmd}")
                        if int(last["rewire_events"]) > 0 and condition != "extended_reorganize":
                            raise RuntimeError(f"unexpected rewiring in {cmd}")
                        if int(last["carry_events"]) > 0 and condition not in (
                                "extended_carried", "extended_collective"):
                            raise RuntimeError(f"unexpected carried charge in {cmd}")
                        row["charge_identity_ok"] = int(identity_ok)
                        row["usable_non_increasing"] = int(usable_ok)
                        rows.append(row)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("w", newline="") as f:
        writer = csv.DictWriter(f, list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)
    grouped = collections.defaultdict(list)
    for row in rows:
        grouped[row["condition"], row["boundary"], row["size"]].append(row)
    summary_rows = []
    for (condition, boundary, size), subset in sorted(grouped.items()):
        summary = {
            "condition": condition, "boundary": boundary, "size": size,
            "n": len(subset), "steps": args.steps,
        }
        for key in METRICS:
            values = [int(r[key]) for r in subset]
            summary[f"{key}_median"] = statistics.median(values)
            summary[f"{key}_mean"] = round(statistics.mean(values), 3)
            summary[f"{key}_max"] = max(values)
        summary["runs_with_cycles"] = sum(int(r["cycles"]) > 0 for r in subset)
        summary["runs_with_d"] = sum(int(r["d_sites"]) > 0 for r in subset)
        summary["runs_with_charge"] = sum(int(r["charge"]) > 0 for r in subset)
        summary["runs_with_paid_moves"] = sum(int(r["paid_moves"]) > 0 for r in subset)
        summary["runs_with_charge_bonds"] = sum(int(r["charge_bonds"]) > 0 for r in subset)
        summary["runs_with_charge_reverse"] = sum(int(r["charge_reverse"]) > 0 for r in subset)
        summary["runs_with_rewires"] = sum(int(r["rewire_events"]) > 0 for r in subset)
        summary["runs_with_carries"] = sum(int(r["carry_events"]) > 0 for r in subset)
        summary["charge_identity_ok"] = sum(int(r["charge_identity_ok"]) for r in subset)
        summary["usable_non_increasing"] = sum(int(r["usable_non_increasing"]) for r in subset)
        summary_rows.append(summary)
    summary_path = args.summary or args.output.with_name(args.output.stem + "_summary.csv")
    with summary_path.open("w", newline="") as f:
        writer = csv.DictWriter(f, list(summary_rows[0]))
        writer.writeheader()
        writer.writerows(summary_rows)
    for row in summary_rows:
        print(row["condition"], "boundary=", row["boundary"], "size=", row["size"],
              "groups=", row["groups_median"], "bonds=", row["bonds_median"],
              "cycles_runs=", row["runs_with_cycles"], "/", row["n"],
              "d_runs=", row["runs_with_d"], "/", row["n"],
              "branch_med=", row["branch_events_median"],
              "charge_med=", row["charge_median"],
              "paid_moves_med=", row["paid_moves_median"],
              "charge_bonds_med=", row["charge_bonds_median"],
              "rewires_med=", row["rewire_events_median"],
              "carries_med=", row["carry_events_median"],
              "diverse_med=", row["diverse_signatures_median"])


if __name__ == "__main__":
    main()
