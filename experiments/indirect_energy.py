#!/usr/bin/env python3
"""Indirect energy capture experiments with active transport/diffusion/reactions.

All worlds use phase 15 structural chemistry with exact bond-energy accounting
(``--bond-accounting``), active transport/diffusion/reactions and a closed
48x48 periodic-free (closed) world at density 250, heat 8, mutation 25.  The
external spatial reservoir has a finite budget of 200 usable units delivered
by targeted sampling at 16 transfer attempts per tick.  Conditions differ only
in where supply is allowed and whether usable charge travels with free matter:

* ``no_supply``: same mechanism set with a zero reservoir.
* ``direct_all``: supply anywhere in the world, with ``--carried``.
* ``direct_all_uncarried``: supply anywhere, charge does not travel with
  moving matter (control isolating the carried phase).
* ``distant_left``: supply only in the left half, charge does not travel with
  moving matter.
* ``mediated_left``: supply only in the left half, ``--carried`` lets free
  matter transport charge away from the supply zone.
* ``free_only_all`` and ``free_only_left``: phase-17 ``--supply-free-only``
  control that can deliver charge only to unbonded chemical sites, never
  directly into an existing bonded group.  Charge delivered to free matter is
  then observed inside bonded groups only after matter later bonds; supply
  rejections on bonded sites are counted and checked.

Every condition that has a non-zero budget must exhaust the same 200 units.
For each sampled saved frame we verify exact mass and element (A/B atoms)
conservation, charge identity, non-increasing adjusted usable energy (so
dispersed heat can never be turned into useful charge) and no legacy
heat->internal conversion.  We also compare charge inside bonded groups with
an equivalent random-grouping control: equal number of disjoint sets with
identical sizes drawn from the same occupied sites, deterministic per frame.
Results are descriptive and do not claim life, adaptation or efficient energy
capture by organisms.
"""
import argparse
import collections
import csv
import pathlib
import statistics
import tempfile

from extended_frames import (charge_in_groups, frame_energy_summary,
                             group_records, random_grouping_control,
                             read_frame, zone_charge)
from spatial_regions import check_energy, run_cli

BASE = ["--bond-accounting", "--spatial-energy", "--supply-targeted",
        "--supply-mode", "finite", "--supply-xfer", "16"]
BUDGET = 200
SIZE = 48
STEPS = 240
EVERY = 40
DENSITY = 250
HEAT = 8
MUTATION = 25

CONDITIONS = {
    "no_supply": BASE + ["--reservoir", "0", "--supply-zone", "left", "--carried"],
    "direct_all": BASE + ["--reservoir", str(BUDGET), "--supply-zone", "all",
                          "--carried"],
    "direct_all_uncarried": BASE + ["--reservoir", str(BUDGET),
                                    "--supply-zone", "all"],
    "distant_left": BASE + ["--reservoir", str(BUDGET), "--supply-zone", "left"],
    "mediated_left": BASE + ["--reservoir", str(BUDGET), "--supply-zone", "left",
                             "--carried"],
    "free_only_all": BASE + ["--reservoir", str(BUDGET), "--supply-zone", "all",
                             "--carried", "--supply-free-only"],
    "free_only_left": BASE + ["--reservoir", str(BUDGET), "--supply-zone", "left",
                              "--carried", "--supply-free-only"],
}

RUN_METRICS = (
    "size", "steps", "initial_reservoir", "reservoir_supplied",
    "reservoir_final", "transfer_fraction", "supply_attempts",
    "supplied_per_attempt", "energy_in", "energy_out", "reservoir_inflow",
    "heat_sink_units", "charge_total_final", "charge_in_bonded_groups_final",
    "random_group_charge_median_final", "random_excess_final",
    "mean_charge_in_groups", "mean_random_group_charge",
    "mean_group_charge_excess", "frames_with_bonded_charge",
    "max_charge_in_bonded_groups", "mean_charge_in_bonded_groups",
    "charge_left_final", "charge_right_final",
    "charge_right_initial", "charge_shift_right", "charge_right_density_final",
    "groups_final", "bonds_final", "bonded_sites_final", "largest_final",
    "diverse_signatures_final", "diffusion_events", "carry_events",
    "carried_charge_units", "energy_shares", "rewire_events",
    "struct_incorporations", "struct_releases", "struct_transmutes",
    "struct_events", "type_changes", "bond_changes", "engine_events_total",
    "supply_rejected_bonded", "charge_structural", "charge_to_internal",
    "bond_prop_formations", "bond_prop_breaks",
    "replicators", "births", "hash",
)


def parse_stdout(stdout):
    values = {}
    for token in stdout.split():
        if "=" in token:
            k, v = token.split("=", 1)
            values[k] = v
    return values


def summarize_frames(frame_paths, seed, repeats):
    ordered = sorted(frame_paths)
    if len(ordered) < 2:
        raise RuntimeError("indirect run produced fewer than two frames")
    frames = []
    baseline_mass = None
    baseline_atoms = None
    observed = []
    random_medians = []
    for path in ordered:
        frame = read_frame(path)
        summary = frame_energy_summary(frame)
        if baseline_mass is None:
            baseline_mass = summary["mass"]
            baseline_atoms = summary["atoms"]
        elif summary["mass"] != baseline_mass:
            raise RuntimeError(f"mass not conserved in snapshot {path}")
        for key in ("atoms_a", "atoms_b"):
            if summary["atoms"][key] != baseline_atoms[key]:
                raise RuntimeError(f"{key} not conserved in snapshot {path}")
        _labels, records = group_records(
            frame["width"], frame["height"], frame["boundary"],
            frame["types"], frame["bonds"], frame["heat"], frame["charge"])
        rng_control = random_grouping_control(
            frame["types"], frame["charge"], records,
            seed=(seed * 1000003 + frame["tick"] * 97) & 0xFFFFFFFF,
            repeats=repeats)
        observed.append(rng_control["observed"])
        random_medians.append(rng_control["random_median"])
        frame["__records"] = records
        frame["__observed_charge"] = rng_control["observed"]
        frame["__random_median"] = rng_control["random_median"]
        frames.append(frame)
    for frame in frames:
        if frame["external"]["supplied"] > BUDGET:
            raise RuntimeError("snapshot supplied beyond configured budget")
    final = frames[-1]
    zone = zone_charge(final)
    initial_zone = zone_charge(frames[0])
    return {
        "frames_checked": len(frames),
        "mass_conserved": 1,
        "atoms_conserved": 1,
        "charge_total_final": sum(final["charge"]),
        "charge_in_bonded_groups_final": final["__observed_charge"],
        "random_group_charge_median_final": final["__random_median"],
        "random_excess_final": round(
            final["__observed_charge"] - final["__random_median"], 4),
        "mean_charge_in_groups": round(statistics.mean(observed), 4),
        "mean_random_group_charge": round(statistics.mean(random_medians), 4),
        "mean_group_charge_excess": round(
            statistics.mean(observed) - statistics.mean(random_medians), 4),
        "frames_with_bonded_charge": sum(1 for v in observed if v > 0),
        "max_charge_in_bonded_groups": max(observed) if observed else 0,
        "mean_charge_in_bonded_groups": round(statistics.mean(observed), 4),
        "charge_left_final": zone["left_charge"],
        "charge_right_final": zone["right_charge"],
        "charge_right_initial": initial_zone["right_charge"],
        "charge_shift_right": zone["right_charge"] - initial_zone["right_charge"],
        "charge_right_density_final": round(zone["right_charge_density"], 6),
        "groups_final": len(final["__records"]),
        "frame_external_supplied_final": final["external"]["supplied"],
        "frame_external_reservoir_final": final["external"]["reservoir"],
    }


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--binary", type=pathlib.Path,
                   default=pathlib.Path("build-linux/life-sim"))
    p.add_argument("--output", type=pathlib.Path, required=True)
    p.add_argument("--summary", type=pathlib.Path)
    p.add_argument("--seeds", type=int, nargs="+", default=[1, 2, 3, 4, 5])
    p.add_argument("--size", type=int, default=SIZE)
    p.add_argument("--sizes", type=int, nargs="+")
    p.add_argument("--steps", type=int, default=STEPS)
    p.add_argument("--every", type=int, default=EVERY)
    p.add_argument("--random-repeats", type=int, default=16)
    args = p.parse_args()
    sizes = args.sizes or [args.size]
    if (len(set(args.seeds)) != len(args.seeds) or
            len(set(sizes)) != len(sizes) or any(s < 4 for s in sizes) or
            args.steps < 1 or args.every < 1 or args.random_repeats < 1):
        raise SystemExit("invalid seeds, size, steps, every or random repeats")
    binary = args.binary.resolve()
    rows = []
    with tempfile.TemporaryDirectory(prefix="life-indirect-") as temp:
        root = pathlib.Path(temp)
        for name, flags in CONDITIONS.items():
          for size in sizes:
            for seed in args.seeds:
                run_dir = root / f"{name}_{size}_{seed}"
                run_dir.mkdir()
                frames_dir = run_dir / "frames"
                frames_dir.mkdir()
                cli = [
                    "--width", size, "--height", size,
                    "--density", DENSITY, "--heat", HEAT,
                    "--mutation", MUTATION, "--boundary", "closed",
                    "--seed", seed, "--steps", args.steps,
                    "--every", args.every,
                ]
                samples, stdout = run_cli(
                    binary, run_dir,
                    flags + ["--snapshots", str(frames_dir)], cli)
                label = f"indirect/{name}/size={size}/seed={seed}"
                check_energy(samples, label)
                first, last = samples[0], samples[-1]
                for sample in samples:
                    if int(sample["replicators"]) != 0 or int(sample["births"]) != 0:
                        raise RuntimeError(f"unexpected R/births: {label}")
                    if int(sample["heat_to_internal"]) != 0:
                        raise RuntimeError(f"heat->internal conversion active: {label}")
                if "free_only" in name:
                    if int(last.get("supply_rejected_bonded", 0)) <= 0:
                        raise RuntimeError(
                            "free-only condition never rejected a bonded site: "
                            + label)
                if name != "no_supply":
                    if int(first["reservoir"]) != BUDGET:
                        raise RuntimeError(f"unequal initial budget: {label}")
                    if int(last["reservoir_supplied"]) != BUDGET:
                        raise RuntimeError(
                            f"budget not exhausted ({last['reservoir_supplied']}): {label}")
                    if int(last["reservoir"]) != 0:
                        raise RuntimeError(f"reservoir not exhausted: {label}")
                else:
                    if int(last["reservoir_supplied"]) != 0:
                        raise RuntimeError(f"no_supply delivered units: {label}")
                frame_summary = summarize_frames(
                    frames_dir.glob("*.life"), seed, args.random_repeats)
                if frame_summary["frame_external_supplied_final"] != int(
                        last["reservoir_supplied"]):
                    raise RuntimeError(f"snapshot/CSV supplied mismatch: {label}")
                if frame_summary["frame_external_reservoir_final"] != int(
                        last["reservoir"]):
                    raise RuntimeError(f"snapshot/CSV reservoir mismatch: {label}")
                if frame_summary["groups_final"] != int(last["groups"]):
                    raise RuntimeError(f"snapshot/CSV groups mismatch: {label}")
                io = parse_stdout(stdout)
                initial_reservoir = int(first["reservoir"])
                supplied = int(last["reservoir_supplied"])
                attempts = int(last["supply_attempts"])
                row = {
                    "condition": name, "seed": seed, "size": size,
                    "steps": args.steps, "budget": BUDGET,
                    "conservation_ok": 1, "charge_identity_ok": 1,
                    "usable_adjusted_non_increasing": 1,
                    "no_heat_to_charge": 1, "tracking_preserves_hash": "N/A",
                    "initial_reservoir": initial_reservoir,
                    "reservoir_supplied": supplied,
                    "reservoir_final": int(last["reservoir"]),
                    "transfer_fraction": round(
                        supplied / initial_reservoir, 6)
                        if initial_reservoir else 0.0,
                    "supply_attempts": attempts,
                    "supplied_per_attempt": round(
                        supplied / attempts, 6) if attempts else 0.0,
                    "energy_in": int(last["energy_in"]),
                    "energy_out": int(last["energy_out"]),
                    "reservoir_inflow": int(last["reservoir_inflow"]),
                    "heat_sink_units": int(last["heat_sink_units"]),
                    "groups_final": int(last["groups"]),
                    "bonds_final": int(last["bonds"]),
                    "bonded_sites_final": int(last["bonded_sites"]),
                    "largest_final": int(last["largest"]),
                    "diverse_signatures_final": int(last["diverse_signatures"]),
                    "diffusion_events": int(last["diffusion_events"]),
                    "carry_events": int(last["carry_events"]),
                    "carried_charge_units": int(last["carried_charge_units"]),
                    "energy_shares": int(last["energy_shares"]),
                    "rewire_events": int(last["rewire_events"]),
                    "struct_incorporations": int(last["struct_incorporations"]),
                    "struct_releases": int(last["struct_releases"]),
                    "struct_transmutes": int(last["struct_transmutes"]),
                    "struct_events": int(last["struct_events"]),
                    "type_changes": int(last["type_changes"]),
                    "bond_changes": int(last["bond_changes"]),
                    "supply_rejected_bonded": int(
                        last.get("supply_rejected_bonded", 0)),
                    "charge_structural": int(last["charge_structural"]),
                    "charge_to_internal": int(last["charge_to_internal"]),
                    "bond_prop_formations": int(last["bond_prop_formations"]),
                    "bond_prop_breaks": int(last["bond_prop_breaks"]),
                    "engine_events_total": int(last["engine_events_total"]),
                    "replicators": int(last["replicators"]),
                    "births": int(last["births"]),
                    "engine_seconds": float(io.get("seconds", 0.0)),
                    "steps_per_second": float(io.get("steps_per_second", 0.0)),
                    "hash": last["hash"],
                }
                row.update(frame_summary)
                rows.append(row)

    args.output.parent.mkdir(parents=True, exist_ok=True)
    fields = []
    for row in rows:
        for key in row:
            if key not in fields:
                fields.append(key)
    with args.output.open("w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=fields, extrasaction="ignore")
        writer.writeheader()
        writer.writerows(rows)

    if args.summary:
        grouped = collections.defaultdict(list)
        for row in rows:
            grouped[(row["condition"], row["size"])].append(row)
        summaries = []
        for (condition, size), subset in sorted(grouped.items()):
            summary = {"condition": condition, "size": size,
                       "runs": len(subset)}
            numeric = [k for k in subset[0]
                       if isinstance(subset[0][k], (int, float)) and
                       k not in ("seed", "size", "conservation_ok",
                                 "charge_identity_ok",
                                 "usable_adjusted_non_increasing",
                                 "no_heat_to_charge", "budget")]
            for key in numeric:
                vals = [float(r[key]) for r in subset]
                summary[key + "_median"] = round(statistics.median(vals), 4)
                summary[key + "_sum"] = round(sum(vals), 4)
            summary["conservation_ok_all"] = int(
                all(int(r["conservation_ok"]) for r in subset))
            summary["atoms_conserved_all"] = int(
                all(int(r["atoms_conserved"]) for r in subset))
            summary["charge_identity_ok_all"] = int(
                all(int(r["charge_identity_ok"]) for r in subset))
            summary["usable_adjusted_non_increasing_all"] = int(
                all(int(r["usable_adjusted_non_increasing"]) for r in subset))
            summary["no_heat_to_charge_all"] = int(
                all(int(r["no_heat_to_charge"]) for r in subset))
            summary["equal_budget_exhausted_runs"] = sum(
                1 for r in subset
                if condition == "no_supply" or int(r["reservoir_supplied"]) == BUDGET)
            summaries.append(summary)
        sfields = []
        for row in summaries:
            for key in row:
                if key not in sfields:
                    sfields.append(key)
        args.summary.parent.mkdir(parents=True, exist_ok=True)
        with args.summary.open("w", newline="") as f:
            writer = csv.DictWriter(f, fieldnames=sfields)
            writer.writeheader()
            writer.writerows(summaries)
    print(f"wrote {len(rows)} indirect-energy runs to {args.output}")


if __name__ == "__main__":
    main()
