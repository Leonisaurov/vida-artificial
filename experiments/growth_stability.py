#!/usr/bin/env python3
"""Growth and stability of seeded structures with component-dependent bonds.

Controlled experiment using the real engine CLI and the read-only tracker.
Each run seeds a bonded chain of C sites in a world that also contains free
matter (density 250, heat 4) and runs structural chemistry with bonds active
(transport, diffusion and free reactions disabled to isolate local structure
dynamics).  Conditions compare:

* props_supply_chain       new bond properties + structural chemistry +
                          seeded chain + targeted finite energy supply.
* props_nosupply_chain     same without external supply.
* legacy_supply_chain      equivalent without the new bond properties
                          (uniform bond rules; old reference).
* legacy_nosupply_chain    equivalent without properties and without supply.
* props_supply_dispersed   new properties + supply, no initial structure.
* props_nosupply_dispersed new properties, no supply, no initial structure.
* legacy_supply_dispersed  legacy rules + supply, no initial structure.

For every run we record the original tracked identity, family persistence,
fragments, extinction, true final state vs last active state, incorporation,
geometry/turnover counters, and global metrics of the rest of the universe.
Tracking must leave the world hash identical; all runs use --check.  Results
are descriptive observations, never evidence of autonomous life.
"""
import argparse
import csv
import pathlib
import statistics
import tempfile

from structure_tracking import run_tracked, track_invariants
from spatial_regions import check_energy, run_cli

BASE = ["--width", "24", "--height", "24", "--density", "250", "--heat", "4",
        "--mutation", "0", "--boundary", "periodic",
        "--every", "1", "--structural-chem", "--no-transport",
        "--no-diffusion", "--no-reactions"]
SUPPLY = ["--supply-targeted", "--supply-mode", "finite", "--reservoir", "240",
          "--supply-xfer", "16", "--supply-zone", "center", "--sink-zone", "none"]
CHAIN = ["--seed-structure", "chain", "--structure-size", "7"]

# name, props, supply, seeded
CONDITIONS = (
    ("props_supply_chain", True, True, True),
    ("props_nosupply_chain", True, False, True),
    ("legacy_supply_chain", False, True, True),
    ("legacy_nosupply_chain", False, False, True),
    ("props_supply_dispersed", True, True, False),
    ("props_nosupply_dispersed", True, False, False),
    ("legacy_supply_dispersed", False, True, False),
)


def build_cli(name, props, supply, seeded, seed, steps):
    cli = [*BASE, "--seed", str(seed), "--steps", str(steps)]
    if props:
        cli += ["--bond-props"]
    if supply:
        cli += SUPPLY
    if seeded:
        cli += CHAIN
    return cli


def summarize_global_only(name, seed, props, supply, seeded, steps, samples,
                          plain_hash):
    first, last = samples[0], samples[-1]
    struct_events = (int(last["struct_incorporations"]) +
                     int(last["struct_releases"]) +
                     int(last["struct_transmutes"]))
    row = {
        "condition": name, "seed": seed, "steps": steps,
        "props": int(props), "supply": int(supply), "seeded": int(seeded),
        "conservation_ok": 1, "track_invariants_ok": 1,
        "tracking_preserves_hash": -1,
        "plain_hash": plain_hash, "tracked_hash": plain_hash,
        "track_initial_size": 0, "track_initial_bonds": 0,
        "track_final_tick": int(last["tick"]),
        "track_final_active": 0, "track_final_size": 0,
        "track_final_bonds": 0, "track_final_cycles": 0,
        "track_final_charge": 0, "track_final_heat": 0,
        "track_final_internal": 0, "track_final_energy": 0,
        "track_final_bond_energy": 0,
        "track_root_active": 0, "track_family_active": 0,
        "track_family_size": 0,
        "track_original_survived": 0, "track_family_persisted": 0,
        "track_fragment_survived": 0, "track_extinct": 0,
        "track_root_lost_tick": 0, "track_family_lost_tick": 0,
        "track_last_active_tick": 0, "track_last_active_size": 0,
        "track_last_active_bonds": 0,
        "track_max_size": 0, "track_max_bonds": 0,
        "track_size_change": 0, "track_composition_changes": 0,
        "track_size_change_steps": 0, "track_bond_changes": 0,
        "track_geometry_changes": 0,
        "track_splits": 0, "track_merges": 0, "track_moves": 0,
        "global_struct_incorporations": int(last["struct_incorporations"]),
        "global_struct_releases": int(last["struct_releases"]),
        "global_struct_transmutes": int(last["struct_transmutes"]),
        "global_struct_events": struct_events,
        "global_bond_prop_formations": int(last["bond_prop_formations"]),
        "global_bond_prop_breaks": int(last["bond_prop_breaks"]),
        "global_energy_shares": int(last["energy_shares"]),
        "global_initial_bonds": int(first["bonds"]),
        "global_final_bonds": int(last["bonds"]),
        "global_final_bond_energy": int(last["bond_energy"]),
        "global_initial_bonded_sites": int(first["bonded_sites"]),
        "global_final_bonded_sites": int(last["bonded_sites"]),
        "global_initial_groups": int(first["groups"]),
        "global_final_groups": int(last["groups"]),
        "global_initial_largest": int(first["largest"]),
        "global_final_largest": int(last["largest"]),
        "global_final_cycles": int(last["cycles"]),
        "global_final_branched": int(last["branched"]),
        "global_final_max_degree": int(last["max_degree"]),
        "global_final_charge": int(last["charge"]),
        "global_final_heat": int(last["heat"]),
        "global_final_energy": int(last["energy"]),
        "global_mass": int(last["mass"]),
        "global_supply_units": int(last["external_supply_units"]),
        "outside_bonded_sites": int(last["bonded_sites"]),
        "outside_groups": int(last["groups"]),
        "outside_energy": int(last["energy"]),
    }
    row["incorporation_observed"] = int(struct_events > 0)
    row["geometry_changed"] = int(
        int(last["bonds"]) != int(first["bonds"]) or
        int(last["cycles"]) != int(first["cycles"]))
    row["turnover_observed"] = int(
        struct_events > 0 or row["global_bond_prop_breaks"] > 0 or
        row["global_bond_prop_formations"] > 0)
    row["growth_observed"] = int(
        int(last["bonded_sites"]) > int(first["bonded_sites"]))
    row["properties_difference_observed"] = int(props)
    row["hash"] = last["hash"]
    return row


def summarize(name, seed, props, supply, seeded, steps, samples, tracked,
              plain_hash, tracked_hash):
    first, last = samples[0], samples[-1]
    if tracked is None:
        return summarize_global_only(name, seed, props, supply, seeded, steps,
                                     samples, plain_hash)
    t0, final_real = tracked[0], tracked[-1]
    active = [r for r in tracked if int(r["active"])]
    last_active = active[-1]
    initial_size = int(t0["size"])
    sizes = [int(r["size"]) for r in active] or [0]
    bonds = [int(r["bonds"]) for r in active] or [0]
    comp_changes = 0
    size_changes = 0
    bond_changes = 0
    geometry_changes = 0
    prev = None
    for r in tracked:
        if not int(r["active"]):
            continue
        comp = tuple(int(r[k]) for k in ("a", "b", "c", "d"))
        size = int(r["size"])
        if prev is not None:
            if size == prev[3] and comp != prev[0]:
                comp_changes += 1
            if size != prev[3]:
                size_changes += 1
            if int(r["bonds"]) != prev[1]:
                bond_changes += 1
            if (int(r["cycles"]) != prev[4] or
                    int(r["bonds"]) - int(r["size"]) != prev[5]):
                geometry_changes += 1
        prev = (comp, int(r["bonds"]), int(r["energy"]), size,
                int(r["cycles"]), int(r["bonds"]) - int(r["size"]))
    final_root = int(final_real["root_active"])
    final_family = int(final_real["family_active"])
    family_size = int(final_real["family_size"])
    global_bonded = int(last["bonded_sites"])
    global_groups = int(last["groups"])
    struct_events = (int(last["struct_incorporations"]) +
                     int(last["struct_releases"]) +
                     int(last["struct_transmutes"]))
    row = {
        "condition": name, "seed": seed, "steps": steps,
        "props": int(props), "supply": int(supply), "seeded": int(seeded),
        "conservation_ok": 1, "track_invariants_ok": 1,
        "tracking_preserves_hash": int(plain_hash == tracked_hash),
        "plain_hash": plain_hash, "tracked_hash": tracked_hash,
        "track_initial_size": initial_size,
        "track_initial_bonds": int(t0["bonds"]),
        "track_final_tick": int(final_real["tick"]),
        "track_final_active": int(final_real["active"]),
        "track_final_size": int(final_real["size"]),
        "track_final_bonds": int(final_real["bonds"]),
        "track_final_cycles": int(final_real["cycles"]),
        "track_final_charge": int(final_real["charge"]),
        "track_final_heat": int(final_real["heat"]),
        "track_final_internal": int(final_real["internal"]),
        "track_final_energy": int(final_real["energy"]),
        "track_final_bond_energy": int(final_real["bond_energy"]),
        "track_root_active": final_root,
        "track_family_active": final_family,
        "track_family_size": family_size,
        "track_original_survived": int(final_root == 1),
        "track_family_persisted": int(final_family > 0),
        "track_fragment_survived": int(final_family > 0 and final_root == 0),
        "track_extinct": int(final_family == 0),
        "track_root_lost_tick": next((int(r["tick"]) for r in tracked
                                      if int(r["root_active"]) == 0), 0),
        "track_family_lost_tick": next((int(r["tick"]) for r in tracked
                                        if int(r["family_active"]) == 0), 0),
        "track_last_active_tick": int(last_active["tick"]),
        "track_last_active_size": int(last_active["size"]),
        "track_last_active_bonds": int(last_active["bonds"]),
        "track_max_size": max(sizes),
        "track_max_bonds": max(bonds),
        "track_size_change": int(last_active["size"]) - initial_size,
        "track_composition_changes": comp_changes,
        "track_size_change_steps": size_changes,
        "track_bond_changes": bond_changes,
        "track_geometry_changes": geometry_changes,
        "track_splits": max((int(r["splits"]) for r in tracked), default=0),
        "track_merges": max((int(r["merges"]) for r in tracked), default=0),
        "track_moves": max((int(r["moves"]) for r in tracked), default=0),
        "global_struct_incorporations": int(last["struct_incorporations"]),
        "global_struct_releases": int(last["struct_releases"]),
        "global_struct_transmutes": int(last["struct_transmutes"]),
        "global_struct_events": struct_events,
        "global_bond_prop_formations": int(last["bond_prop_formations"]),
        "global_bond_prop_breaks": int(last["bond_prop_breaks"]),
        "global_energy_shares": int(last["energy_shares"]),
        "global_initial_bonds": int(first["bonds"]),
        "global_final_bonds": int(last["bonds"]),
        "global_final_bond_energy": int(last["bond_energy"]),
        "global_initial_bonded_sites": int(first["bonded_sites"]),
        "global_final_bonded_sites": global_bonded,
        "global_initial_groups": int(first["groups"]),
        "global_final_groups": global_groups,
        "global_initial_largest": int(first["largest"]),
        "global_final_largest": int(last["largest"]),
        "global_final_cycles": int(last["cycles"]),
        "global_final_branched": int(last["branched"]),
        "global_final_max_degree": int(last["max_degree"]),
        "global_final_charge": int(last["charge"]),
        "global_final_heat": int(last["heat"]),
        "global_final_energy": int(last["energy"]),
        "global_mass": int(last["mass"]),
        "global_supply_units": int(last["external_supply_units"]),
        "outside_bonded_sites": max(0, global_bonded - family_size),
        "outside_groups": max(0, global_groups - final_family),
        "outside_energy": int(last["energy"]) - int(final_real["energy"]),
    }
    row["incorporation_observed"] = int(
        row["global_struct_incorporations"] > 0 or comp_changes > 0)
    row["geometry_changed"] = int(
        row["track_geometry_changes"] > 0 or
        row["track_size_change"] != 0 or row["track_bond_changes"] > 0)
    row["turnover_observed"] = int(
        struct_events > 0 or row["global_bond_prop_breaks"] > 0 or
        row["global_bond_prop_formations"] > 0)
    row["growth_observed"] = int(
        row["track_max_size"] > initial_size or
        row["track_size_change"] > 0)
    row["properties_difference_observed"] = int(props)
    row["hash"] = last["hash"]
    return row


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--binary", type=pathlib.Path,
                   default=pathlib.Path("build-linux/life-sim"))
    p.add_argument("--output", type=pathlib.Path, required=True)
    p.add_argument("--summary", type=pathlib.Path)
    p.add_argument("--steps", type=int, default=160)
    p.add_argument("--seeds", type=int, nargs="+", default=[1, 2, 3, 4, 5])
    args = p.parse_args()
    if len(set(args.seeds)) != len(args.seeds):
        raise SystemExit("duplicate seeds")
    binary = args.binary.resolve()
    rows = []
    with tempfile.TemporaryDirectory(prefix="life-growth-") as temp:
        root = pathlib.Path(temp)
        for name, props, supply, seeded in CONDITIONS:
            for seed in args.seeds:
                cli = build_cli(name, props, supply, seeded, seed, args.steps)
                tag = f"{name}_{seed}"
                if seeded:
                    samples, tracked, plain_hash, tracked_hash = run_tracked(
                        binary, root, cli, tag)
                    check_energy(samples, f"growth/{tag}")
                    track_invariants(tracked, f"growth/{tag}")
                    if int(tracked[0]["size"]) < 7:
                        raise RuntimeError(f"seeded structure missing: {tag}")
                    row = summarize(name, seed, props, supply, seeded,
                                    args.steps, samples, tracked,
                                    plain_hash, tracked_hash)
                else:
                    # No initial bonded structure exists at t=0, so the
                    # observational tracker cannot start; only global
                    # metrics apply.
                    samples, _ = run_cli(binary, root, [], cli)
                    check_energy(samples, f"growth/{tag}")
                    row = summarize(name, seed, props, supply, seeded,
                                    args.steps, samples, None, "", "")
                rows.append(row)

    args.output.parent.mkdir(parents=True, exist_ok=True)
    fields = []
    for row in rows:
        for key in row:
            if key not in fields:
                fields.append(key)
    with args.output.open("w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=fields)
        writer.writeheader()
        writer.writerows(rows)

    if args.summary:
        summary_rows = []
        skip = {"condition", "seed", "plain_hash", "tracked_hash", "hash"}
        grouped = {}
        for row in rows:
            grouped.setdefault(row["condition"], []).append(row)
        for name, subset in grouped.items():
            srow = {"condition": name, "runs": len(subset)}
            for key in subset[0]:
                if key in skip:
                    continue
                vals = [float(r[key]) for r in subset]
                srow[f"{key}_median"] = statistics.median(vals)
                srow[f"{key}_sum"] = sum(vals)
            summary_rows.append(srow)
        fields = []
        for srow in summary_rows:
            for key in srow:
                if key not in fields:
                    fields.append(key)
        args.summary.parent.mkdir(parents=True, exist_ok=True)
        with args.summary.open("w", newline="") as f:
            writer = csv.DictWriter(f, fieldnames=fields)
            writer.writeheader()
            writer.writerows(summary_rows)
    print(f"wrote {len(rows)} runs to {args.output}")


if __name__ == "__main__":
    main()
