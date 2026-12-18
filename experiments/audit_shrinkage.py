#!/usr/bin/env python3
"""Audit why seeded structures shrink in phase 14/15 worlds.

Controlled conditions use the real engine CLI and the read-only tracker to
separate mechanisms that can look like "shrinkage" when only one number is
observed:

* frozen seed (no bonds/chemistry): the tracked structure cannot change;
* composition-only chemistry (no bonds): the site graph is preserved by
  construction, so size remains 7 while mass per bonded site can change;
* bond dynamics only (no structural chemistry): fragmentation/reformation with
  and without free matter, with legacy uniform bonds and with bond properties;
* full chemistry + bonds: legacy, bond-property hard gate and exact
  incident-bond-energy accounting (``--bond-accounting``), with and without
  free matter, and with/without finite targeted supply.

For every run we report the original root identity (id 1), the currently
selected component (which may be a descendant), active descendants, the whole
active family, mass, composition, global bonds/bonded sites, global event
counters and the charge reservoir ledger.  Global structural events are kept
separate from tracked observations: the engine counters are world-global and
are never attributed to the seeded structure.  Results are descriptive.
"""
import argparse
import csv
import pathlib
import statistics
import tempfile

from structure_tracking import run_tracked, track_invariants
from spatial_regions import check_energy

BASE = ["--width", "24", "--height", "24", "--mutation", "0",
        "--boundary", "periodic", "--every", "1", "--no-transport",
        "--no-diffusion", "--no-reactions"]
SEED = ["--seed-structure", "chain", "--structure-size", "7"]
SUPPLY = ["--supply-targeted", "--supply-mode", "finite", "--reservoir", "240",
          "--supply-xfer", "16", "--supply-zone", "center", "--sink-zone", "none"]
PROPS = ["--extended", "--bond-props"]
CHEM = ["--structural-chem"]
CHEM_PROPS = ["--extended", "--bond-props", "--structural-chem"]
ACCOUNTED = CHEM_PROPS + ["--bond-accounting"]
BONDS_OFF = ["--no-bonds"]

# name, flags, density, supply
CONDITIONS = (
    ("frozen_seed", BONDS_OFF, 0, False),
    ("frozen_seed_with_matter", BONDS_OFF, 250, False),
    ("chem_only_no_matter", CHEM + BONDS_OFF, 0, False),
    ("chem_only_matter_nosupply", CHEM + BONDS_OFF, 250, False),
    ("chem_only_matter_finite_supply", CHEM + BONDS_OFF, 250, True),
    ("chem_props_only_no_matter", CHEM_PROPS + BONDS_OFF, 0, False),
    ("chem_props_only_matter_finite_supply", CHEM_PROPS + BONDS_OFF, 250, True),
    ("bonds_props_only_no_matter", PROPS, 0, False),
    ("bonds_props_only_matter", PROPS, 250, False),
    ("bonds_legacy_only_matter", [], 250, False),
    ("full_props_no_matter_supply", CHEM_PROPS, 0, True),
    ("full_props_no_matter_nosupply", CHEM_PROPS, 0, False),
    ("full_props_matter_nosupply", CHEM_PROPS, 250, False),
    ("full_props_matter_finite_supply", CHEM_PROPS, 250, True),
    ("full_accounted_no_matter_supply", ACCOUNTED, 0, True),
    ("full_accounted_no_matter_nosupply", ACCOUNTED, 0, False),
    ("full_accounted_matter_nosupply", ACCOUNTED, 250, False),
    ("full_accounted_matter_finite_supply", ACCOUNTED, 250, True),
    ("full_legacy_matter_nosupply", CHEM, 250, False),
    ("full_legacy_matter_finite_supply", CHEM, 250, True),
)


def selected_mass(row):
    if not int(row["active"]):
        return 0
    return (int(row["a"]) + int(row["b"]) + 2 * int(row["c"]) +
            2 * int(row["d"]))


def root_mass(row):
    if not int(row["root_active"]):
        return 0
    return (int(row["root_a"]) + int(row["root_b"]) +
            2 * int(row["root_c"]) + 2 * int(row["root_d"]))


def descendant_mass(row):
    return (int(row["descendant_a"]) + int(row["descendant_b"]) +
            2 * int(row["descendant_c"]) + 2 * int(row["descendant_d"]))


def family_mass(row):
    return (int(row["family_a"]) + int(row["family_b"]) +
            2 * int(row["family_c"]) + 2 * int(row["family_d"]))


def summarize(name, seed, samples, tracked, steps, supply):
    first, last = samples[0], samples[-1]
    t0, tf = tracked[0], tracked[-1]
    active = [r for r in tracked if int(r["active"])]
    sizes = [int(r["size"]) for r in active] or [0]
    root_sizes = [int(r["root_size"]) for r in tracked]
    desc_sizes = [int(r["descendant_size"]) for r in tracked]
    fam_sizes = [int(r["family_size"]) for r in tracked]
    fam_masses = [family_mass(r) for r in tracked]
    desc_masses = [descendant_mass(r) for r in tracked]
    comp_changes = 0
    mass_changes = 0
    prev = None
    for r in tracked:
        if int(r["family_size"]) <= 0:
            prev = None
            continue
        comp = tuple(int(r[k]) for k in
                     ("family_a", "family_b", "family_c", "family_d"))
        mass = family_mass(r)
        if prev is not None:
            if comp != prev[0]:
                comp_changes += 1
            if mass != prev[1]:
                mass_changes += 1
        prev = (comp, mass)
    bond_changes_global = sum(int(r.get("bond_changes", 0)) for r in samples[1:])
    struct_events = (int(last["struct_incorporations"]) +
                     int(last["struct_releases"]) +
                     int(last["struct_transmutes"]))
    initial_root_mass = root_mass(t0)
    final_root_mass = root_mass(tf)
    initial_family_mass = family_mass(t0)
    final_family_mass = family_mass(tf)
    selected_active = int(tf["active"])
    root_active = int(tf["root_active"])
    return {
        "condition": name, "seed": seed, "steps": steps,
        "supply": int(supply),
        # Selected component (the tracker's current primary row). When the
        # original identity is lost this can be an active descendant; never
        # label it as the original root.
        "final_selected_track_id": int(tf["track_id"]),
        "final_selected_active": selected_active,
        "final_selected_size": int(tf["size"]) if selected_active else 0,
        "final_selected_mass": selected_mass(tf),
        "max_selected_size": max(sizes), "min_selected_size": min(sizes),
        # Original root identity (id 1). Inactive => size/mass 0.
        "initial_root_size": int(t0["root_size"]),
        "final_root_size": int(tf["root_size"]),
        "max_root_size": max(root_sizes), "min_root_size": min(root_sizes),
        "final_root_active": root_active,
        "root_lost_tick": next((int(r["tick"]) for r in tracked
                                if int(r["root_active"]) == 0), 0),
        "initial_root_mass": initial_root_mass,
        "final_root_mass": final_root_mass,
        # Descendants = active family members other than the original root.
        "final_descendants_active": int(tf["descendant_active"]),
        "final_descendants_size": int(tf["descendant_size"]),
        "final_descendants_mass": descendant_mass(tf),
        "max_descendants_size": max(desc_sizes),
        "max_descendants_mass": max(desc_masses),
        # Whole family = active root + active descendants.
        "final_family_size": int(tf["family_size"]),
        "max_family_size": max(fam_sizes),
        "final_family_active": int(tf["family_active"]),
        "final_family_mass": final_family_mass,
        "family_mass_change": final_family_mass - initial_family_mass,
        "max_family_mass": max(fam_masses),
        "selection_is_descendant": int(
            selected_active and int(tf["track_id"]) != int(t0["track_id"])),
        "family_accounting_ok": int(
            int(tf["family_size"]) ==
            int(tf["root_size"]) + int(tf["descendant_size"]) and
            int(tf["family_active"]) ==
            root_active + int(tf["descendant_active"])),
        "family_composition_change_ticks": comp_changes,
        "family_mass_change_ticks": mass_changes,
        "final_family_a": int(tf["family_a"]),
        "final_family_b": int(tf["family_b"]),
        "final_family_c": int(tf["family_c"]),
        "final_family_d": int(tf["family_d"]),
        "final_family_energy": int(tf["family_energy"]),
        "initial_global_bonds": int(first["bonds"]),
        "final_global_bonds": int(last["bonds"]),
        "initial_global_bonded_sites": int(first["bonded_sites"]),
        "final_global_bonded_sites": int(last["bonded_sites"]),
        "initial_groups": int(first["groups"]),
        "final_groups": int(last["groups"]),
        "initial_largest": int(first["largest"]),
        "final_largest": int(last["largest"]),
        "global_bond_change_ticks_sum": bond_changes_global,
        "global_incorporations": int(last["struct_incorporations"]),
        "global_releases": int(last["struct_releases"]),
        "global_transmutes": int(last["struct_transmutes"]),
        "global_struct_events": struct_events,
        "global_bond_prop_formations": int(last["bond_prop_formations"]),
        "global_bond_prop_breaks": int(last["bond_prop_breaks"]),
        "global_energy_shares": int(last["energy_shares"]),
        "global_charge_final": int(last["charge"]),
        "global_reservoir_supplied": int(last["reservoir_supplied"]),
        "global_final_bonds_delta": int(last["bonds"]) - int(first["bonds"]),
        "global_final_bonded_delta": (int(last["bonded_sites"]) -
                                      int(first["bonded_sites"])),
        "global_final_energy": int(last["energy"]),
        "hash": last["hash"],
    }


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
    with tempfile.TemporaryDirectory(prefix="life-audit-") as temp:
        root = pathlib.Path(temp)
        for name, flags, density, supply in CONDITIONS:
            for seed in args.seeds:
                cli = [*BASE, "--density", str(density), "--heat", "4",
                       "--seed", str(seed), "--steps", str(args.steps),
                       *SEED, *flags]
                if supply:
                    cli += SUPPLY
                samples, tracked, plain_hash, tracked_hash = run_tracked(
                    binary, root, cli, f"{name}_{seed}")
                check_energy(samples, f"audit/{name}_{seed}")
                track_invariants(tracked, f"audit/{name}_{seed}")
                if plain_hash != tracked_hash:
                    raise RuntimeError(f"tracker changed hash: {name}_{seed}")
                if int(tracked[0]["size"]) != 7:
                    raise RuntimeError(f"seed missing: {name}_{seed}")
                row = summarize(name, seed, samples, tracked, args.steps, supply)
                row["tracking_preserves_hash"] = 1
                rows.append(row)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    fields = []
    for row in rows:
        for key in row:
            if key not in fields:
                fields.append(key)
    with args.output.open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader()
        w.writerows(rows)
    if args.summary:
        skip = {"condition", "seed", "hash"}
        grouped = {}
        for row in rows:
            grouped.setdefault(row["condition"], []).append(row)
        out = []
        for name, subset in grouped.items():
            srow = {"condition": name, "runs": len(subset)}
            for key in subset[0]:
                if key in skip:
                    continue
                vals = [float(r[key]) for r in subset]
                srow[f"{key}_median"] = statistics.median(vals)
                if key in ("final_root_active", "root_lost_tick",
                           "family_composition_change_ticks",
                           "global_struct_events", "supply"):
                    srow[f"{key}_sum"] = sum(vals)
            out.append(srow)
        sfields = []
        for srow in out:
            for key in srow:
                if key not in sfields:
                    sfields.append(key)
        args.summary.parent.mkdir(parents=True, exist_ok=True)
        with args.summary.open("w", newline="") as f:
            w = csv.DictWriter(f, fieldnames=sfields)
            w.writeheader()
            w.writerows(out)
    print(f"wrote {len(rows)} runs to {args.output}")


if __name__ == "__main__":
    main()
