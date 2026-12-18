#!/usr/bin/env python3
"""Growth and stability of seeded structures with component-dependent bonds.

Controlled experiment using the real engine CLI and the read-only tracker.
Each run seeds (or not) a bonded chain of C sites in a world with settings
that isolate local structure dynamics (transport, diffusion and free
reactions disabled).  Conditions form a paired matrix over the same seeds:

* ``props_supply_chain``: positive condition (bond properties + structural
  chemistry + designed seed + finite targeted supply, density 250);
* ``props_nosupply_chain`` / ``legacy_supply_chain`` /
  ``legacy_nosupply_chain``: negative controls removing supply and/or bond
  properties with identical seed, density and energy budget;
* isolated seeded controls (density 0) with the same supply budget: remove
  free matter around the designed structure;
* unseeded dispersed controls (density 250): remove the designed initial
  structure (spontaneous/unseeded observation, no tracked identity).

Every supply condition uses the same configured budget (reservoir 240,
16 transfer attempts per step, center zone, no sink) so comparisons are
budget-comparable.  Runs are grouped by paired seed and reported at several
progressive horizons computed from the same deterministic trajectory.

Metric discipline:
* the observational tracker exists only for designed seeds.  When a run has
  no tracked identity, all ``track_*`` and ``outside_*`` fields are ``N/A``
  (never zero, never attributed to a structure);
* global engine counters (``global_*``) are world-global and are reported
  separately; they are never attributed to the seeded structure;
* bonds (edges) and bonded sites (sites) are reported separately;
* selected component energy, whole-family energy, world-global energy and the
  external reservoir ledger are separate fields;
* transient growth (maximum above initial) is separated from sustained growth
  (family/selection above initial at the horizon);
* designed initial structures are labelled ``designed_seed`` and unseeded
  worlds ``dispersed_no_seed``.

Tracking must leave the world hash identical; all runs use ``--check``.
Results are descriptive observations, never evidence of autonomous life.
"""
import argparse
import csv
import pathlib
import statistics
import tempfile

from structure_tracking import run_tracked, track_invariants
from spatial_regions import check_energy, run_cli

BASE = ["--width", "24", "--height", "24", "--heat", "4",
        "--mutation", "0", "--boundary", "periodic",
        "--every", "1", "--structural-chem", "--no-transport",
        "--no-diffusion", "--no-reactions"]
SUPPLY_BUDGET = 240
SUPPLY_XFER = 16
SUPPLY = ["--supply-targeted", "--supply-mode", "finite",
          "--reservoir", str(SUPPLY_BUDGET),
          "--supply-xfer", str(SUPPLY_XFER),
          "--supply-zone", "center", "--sink-zone", "none"]
CHAIN = ["--seed-structure", "chain", "--structure-size", "7"]

# name, props, supply, seeded, density, control_role
CONDITIONS = (
    ("props_supply_chain", True, True, True, 250, "positive"),
    ("props_nosupply_chain", True, False, True, 250, "negative_no_supply"),
    ("legacy_supply_chain", False, True, True, 250, "negative_legacy"),
    ("legacy_nosupply_chain", False, False, True, 250, "negative_both"),
    ("props_supply_chain_isolated", True, True, True, 0,
     "negative_no_free_matter"),
    ("props_nosupply_chain_isolated", True, False, True, 0,
     "negative_no_free_matter_no_supply"),
    ("legacy_supply_chain_isolated", False, True, True, 0,
     "negative_legacy_no_free_matter"),
    ("props_supply_dispersed", True, True, False, 250,
     "negative_unseeded"),
    ("props_nosupply_dispersed", True, False, False, 250,
     "negative_unseeded_no_supply"),
    ("legacy_supply_dispersed", False, True, False, 250,
     "negative_unseeded_legacy"),
)

TRACK_NA_FIELDS = (
    "track_initial_size", "track_initial_bonds", "track_final_tick",
    "track_final_active", "track_final_size", "track_final_bonded_sites",
    "track_final_bonds", "track_final_cycles", "track_final_charge",
    "track_final_heat", "track_final_internal", "track_final_energy",
    "track_final_bond_energy", "track_root_active", "track_family_active",
    "track_family_size", "track_family_bonds", "track_family_a",
    "track_family_b", "track_family_c", "track_family_d",
    "track_family_charge", "track_family_heat", "track_family_internal",
    "track_family_energy", "track_family_bond_energy",
    "track_original_survived", "track_family_persisted",
    "track_fragment_survived", "track_extinct", "track_root_lost_tick",
    "track_family_lost_tick", "track_last_active_tick",
    "track_last_active_size", "track_last_active_bonds",
    "track_last_active_family_size", "track_last_active_family_energy",
    "track_max_size", "track_max_bonds", "track_max_family_size",
    "track_size_change", "track_family_size_change",
    "track_selected_composition_changes", "track_family_composition_changes",
    "track_size_change_steps", "track_bond_changes",
    "track_geometry_changes", "track_energy_changes",
    "track_splits", "track_merges", "track_moves",
    "track_selected_transient_growth", "track_selected_sustained_growth",
    "track_family_transient_growth", "track_family_sustained_growth",
    "track_family_growth_ticks", "outside_world_energy",
    "track_invariants_ok",
)


def build_cli(name, props, supply, seeded, density, seed, steps):
    cli = [*BASE, "--density", str(density), "--seed", str(seed),
           "--steps", str(steps)]
    if props:
        cli += ["--bond-props"]
    if supply:
        cli += SUPPLY
    if seeded:
        cli += CHAIN
    return cli


def row_at_tick(rows, tick, label):
    matches = [r for r in rows if int(r["tick"]) == tick]
    if not matches:
        raise RuntimeError(f"missing tick {tick} in {label}")
    return matches[0]


def summarize_global(name, seed, props, supply, seeded, density, steps,
                     run_steps, horizon, first, last):
    struct_events = (int(last["struct_incorporations"]) +
                     int(last["struct_releases"]) +
                     int(last["struct_transmutes"]))
    row = {
        "condition": name, "seed": seed, "steps": horizon,
        "run_steps": run_steps, "horizon": horizon, "density": density,
        "props": int(props), "supply": int(supply), "seeded": int(seeded),
        "control_role": "",
        "initial_condition": "designed_seed" if seeded else "dispersed_no_seed",
        "configured_reservoir": SUPPLY_BUDGET if supply else 0,
        "configured_supply_xfer": SUPPLY_XFER if supply else 0,
        "conservation_ok": 1,
        "track_invariants_ok": "N/A",
        "tracking_preserves_hash": "N/A",
        "plain_hash": last["hash"], "tracked_hash": "N/A",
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
        "global_world_energy": int(last["energy"]),
        "global_mass": int(last["mass"]),
        "global_reservoir_initial": int(last["reservoir_initial"]),
        "global_reservoir_final": int(last["reservoir"]),
        "global_reservoir_inflow": int(last["reservoir_inflow"]),
        "global_reservoir_supplied": int(last["reservoir_supplied"]),
        "global_external_supply_units": int(last["external_supply_units"]),
        "global_energy_in": int(last["energy_in"]),
        "global_energy_out": int(last["energy_out"]),
        "global_hash": last["hash"],
    }
    for key in TRACK_NA_FIELDS:
        row.setdefault(key, "N/A")
    return row


def summarize_tracked(name, seed, props, supply, seeded, density, steps,
                      run_steps, horizon, first, last, tracked_at_h,
                      tracked_up_to, plain_hash, tracked_hash):
    t0 = tracked_up_to[0]
    final_real = tracked_at_h
    active = [r for r in tracked_up_to if int(r["active"])]
    last_active = active[-1] if active else t0
    initial_size = int(t0["size"])
    initial_bonds = int(t0["bonds"])
    sizes = [int(r["size"]) for r in active] or [0]
    bonds = [int(r["bonds"]) for r in active] or [0]
    family_sizes = [int(r["family_size"]) for r in tracked_up_to]
    family_energies = [int(r["family_energy"]) for r in tracked_up_to]
    comp_changes = 0
    family_comp_changes = 0
    size_changes = 0
    bond_changes = 0
    geometry_changes = 0
    energy_changes = 0
    prev = None
    prev_family = None
    for r in tracked_up_to:
        if int(r["family_size"]) > 0:
            fam = tuple(int(r[k]) for k in
                        ("family_a", "family_b", "family_c", "family_d"))
            fam_size = int(r["family_size"])
            if prev_family is not None and fam_size == prev_family[1] and fam != prev_family[0]:
                family_comp_changes += 1
            prev_family = (fam, fam_size)
        else:
            prev_family = None
        if not int(r["active"]):
            continue
        comp = tuple(int(r[k]) for k in ("a", "b", "c", "d"))
        size = int(r["size"])
        if prev is not None:
            if size == prev[5] and comp != prev[0]:
                comp_changes += 1
            if size != prev[5]:
                size_changes += 1
            if int(r["bonds"]) != prev[1]:
                bond_changes += 1
            if int(r["energy"]) != prev[2]:
                energy_changes += 1
            if (int(r["cycles"]) != prev[3] or
                    int(r["bonds"]) - int(r["size"]) != prev[4]):
                geometry_changes += 1
        prev = (comp, int(r["bonds"]), int(r["energy"]), int(r["cycles"]),
                int(r["bonds"]) - int(r["size"]), size)
    final_root = int(final_real["root_active"])
    final_family = int(final_real["family_active"])
    family_size = int(final_real["family_size"])
    family_energy = int(final_real["family_energy"])
    world_energy = int(last["energy"])
    global_bonded = int(last["bonded_sites"])
    global_groups = int(last["groups"])
    struct_events = (int(last["struct_incorporations"]) +
                     int(last["struct_releases"]) +
                     int(last["struct_transmutes"]))
    max_family_size = max(family_sizes)
    final_size = int(final_real["size"])
    selected_sustained = int(final_size > initial_size) if int(final_real["active"]) else 0
    family_sustained = int(family_size > initial_size)
    row = {
        "condition": name, "seed": seed, "steps": horizon,
        "run_steps": run_steps, "horizon": horizon, "density": density,
        "props": int(props), "supply": int(supply), "seeded": int(seeded),
        "control_role": "",
        "initial_condition": "designed_seed" if seeded else "dispersed_no_seed",
        "configured_reservoir": SUPPLY_BUDGET if supply else 0,
        "configured_supply_xfer": SUPPLY_XFER if supply else 0,
        "conservation_ok": 1, "track_invariants_ok": 1,
        "tracking_preserves_hash": int(plain_hash == tracked_hash),
        "plain_hash": plain_hash, "tracked_hash": tracked_hash,
        "track_initial_size": initial_size,
        "track_initial_bonds": initial_bonds,
        "track_final_tick": int(final_real["tick"]),
        "track_final_active": int(final_real["active"]),
        "track_final_size": final_size,
        "track_final_bonded_sites": final_size,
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
        "track_family_bonds": int(final_real["family_bonds"]),
        "track_family_a": int(final_real["family_a"]),
        "track_family_b": int(final_real["family_b"]),
        "track_family_c": int(final_real["family_c"]),
        "track_family_d": int(final_real["family_d"]),
        "track_family_charge": int(final_real["family_charge"]),
        "track_family_heat": int(final_real["family_heat"]),
        "track_family_internal": int(final_real["family_internal"]),
        "track_family_energy": family_energy,
        "track_family_bond_energy": int(final_real["family_bond_energy"]),
        "track_original_survived": int(final_root == 1),
        "track_family_persisted": int(final_family > 0),
        "track_fragment_survived": int(final_family > 0 and final_root == 0),
        "track_extinct": int(final_family == 0),
        "track_root_lost_tick": next((int(r["tick"]) for r in tracked_up_to
                                      if int(r["root_active"]) == 0), 0),
        "track_family_lost_tick": next((int(r["tick"]) for r in tracked_up_to
                                        if int(r["family_active"]) == 0), 0),
        "track_last_active_tick": int(last_active["tick"]),
        "track_last_active_size": int(last_active["size"]),
        "track_last_active_bonds": int(last_active["bonds"]),
        "track_last_active_family_size": int(last_active["family_size"]),
        "track_last_active_family_energy": int(last_active["family_energy"]),
        "track_max_size": max(sizes),
        "track_max_bonds": max(bonds),
        "track_max_family_size": max_family_size,
        "track_size_change": final_size - initial_size,
        "track_family_size_change": family_size - initial_size,
        "track_selected_composition_changes": comp_changes,
        "track_family_composition_changes": family_comp_changes,
        "track_size_change_steps": size_changes,
        "track_bond_changes": bond_changes,
        "track_geometry_changes": geometry_changes,
        "track_energy_changes": energy_changes,
        "track_splits": max((int(r["splits"]) for r in tracked_up_to), default=0),
        "track_merges": max((int(r["merges"]) for r in tracked_up_to), default=0),
        "track_moves": max((int(r["moves"]) for r in tracked_up_to), default=0),
        "track_selected_transient_growth": int(max(sizes) > initial_size),
        "track_selected_sustained_growth": selected_sustained,
        "track_family_transient_growth": int(max_family_size > initial_size),
        "track_family_sustained_growth": family_sustained,
        "track_family_growth_ticks": sum(
            1 for fs in family_sizes if fs > initial_size),
        "outside_world_energy": world_energy - family_energy,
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
        "global_world_energy": world_energy,
        "global_mass": int(last["mass"]),
        "global_reservoir_initial": int(last["reservoir_initial"]),
        "global_reservoir_final": int(last["reservoir"]),
        "global_reservoir_inflow": int(last["reservoir_inflow"]),
        "global_reservoir_supplied": int(last["reservoir_supplied"]),
        "global_external_supply_units": int(last["external_supply_units"]),
        "global_energy_in": int(last["energy_in"]),
        "global_energy_out": int(last["energy_out"]),
        "global_hash": last["hash"],
    }
    return row


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--binary", type=pathlib.Path,
                   default=pathlib.Path("build-linux/life-sim"))
    p.add_argument("--output", type=pathlib.Path, required=True)
    p.add_argument("--summary", type=pathlib.Path)
    p.add_argument("--steps", type=int, default=160)
    p.add_argument("--horizons", type=int, nargs="+", default=[40, 80, 160])
    p.add_argument("--seeds", type=int, nargs="+", default=[1, 2, 3, 4, 5])
    args = p.parse_args()
    if len(set(args.seeds)) != len(args.seeds):
        raise SystemExit("duplicate seeds")
    if len(set(args.horizons)) != len(args.horizons):
        raise SystemExit("duplicate horizons")
    if any(h <= 0 or h > args.steps for h in args.horizons):
        raise SystemExit("horizons must be in 1..steps")
    binary = args.binary.resolve()
    rows = []
    with tempfile.TemporaryDirectory(prefix="life-growth-") as temp:
        root = pathlib.Path(temp)
        for name, props, supply, seeded, density, role in CONDITIONS:
            for seed in args.seeds:
                cli = build_cli(name, props, supply, seeded, density, seed,
                                args.steps)
                tag = f"{name}_{seed}"
                if seeded:
                    samples, tracked, plain_hash, tracked_hash = run_tracked(
                        binary, root, cli, tag)
                    check_energy(samples, f"growth/{tag}")
                    track_invariants(tracked, f"growth/{tag}")
                    if int(tracked[0]["size"]) < 7:
                        raise RuntimeError(f"seeded structure missing: {tag}")
                else:
                    samples, _ = run_cli(binary, root, [], cli)
                    check_energy(samples, f"growth/{tag}")
                    tracked = None
                    plain_hash = ""
                    tracked_hash = ""
                for horizon in sorted(args.horizons):
                    first = row_at_tick(samples, 0, f"{tag}/metrics")
                    last = row_at_tick(samples, horizon, f"{tag}/metrics")
                    if seeded:
                        tracked_at_h = row_at_tick(tracked, horizon,
                                                   f"{tag}/track")
                        tracked_up_to = [r for r in tracked
                                         if int(r["tick"]) <= horizon]
                        row = summarize_tracked(
                            name, seed, props, supply, seeded, density,
                            horizon, args.steps, horizon, first, last,
                            tracked_at_h, tracked_up_to, plain_hash,
                            tracked_hash)
                    else:
                        row = summarize_global(
                            name, seed, props, supply, seeded, density,
                            horizon, args.steps, horizon, first, last)
                    row["control_role"] = role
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
        skip = {"condition", "seed", "plain_hash", "tracked_hash",
                "global_hash", "control_role", "initial_condition"}
        grouped = {}
        for row in rows:
            grouped.setdefault((row["condition"], row["horizon"]), []).append(row)
        for (name, horizon), subset in grouped.items():
            srow = {"condition": name, "horizon": horizon,
                    "runs": len(subset)}
            for key in subset[0]:
                if key in skip:
                    continue
                vals = []
                for r in subset:
                    v = r[key]
                    if isinstance(v, (int, float)):
                        vals.append(float(v))
                    else:
                        try:
                            vals.append(float(v))
                        except (TypeError, ValueError):
                            pass
                srow[f"{key}_n"] = len(vals)
                srow[f"{key}_median"] = (
                    statistics.median(vals) if vals else "N/A")
            summary_rows.append(srow)
        sfields = []
        for srow in summary_rows:
            for key in srow:
                if key not in sfields:
                    sfields.append(key)
        args.summary.parent.mkdir(parents=True, exist_ok=True)
        with args.summary.open("w", newline="") as f:
            writer = csv.DictWriter(f, fieldnames=sfields)
            writer.writeheader()
            writer.writerows(summary_rows)
    print(f"wrote {len(rows)} rows to {args.output}")


if __name__ == "__main__":
    main()
