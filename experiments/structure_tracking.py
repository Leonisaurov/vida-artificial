#!/usr/bin/env python3
"""Per-structure tracking experiments using the real engine CLI.

The previous maintenance experiment measured world-global totals; global
growth can occur while the originally seeded grouping disappears.  This
script instruments the initial grouping itself through --track-csv (an
observational, non-physical module that consumes no RNG and changes no state)
and reports size, bonds, composition, energy/charge, turnover, recovery after
disturbance, and identity persistence.  It also verifies that enabling
tracking leaves the final world hash unchanged.

Blocks:
* passive / disturbed / bond-recovery ring controls;
* structural-chemistry chain with and without supply and disturbance;
* isolated seeded-structure controls (density 0: no free matter elsewhere in
  the universe) to separate growth of the seeded structure from world-global
  growth caused by dispersed matter;
* seeded dispersed world (same configuration as maintenance.py) tracking the
  original seeded chain while comparing against global growth.

All runs use --check and verify global conservation and tracked-row invariants.
Results are descriptive, never claims of autonomous maintenance or life.
"""
import argparse
import csv
import pathlib
import statistics
import subprocess
import tempfile

from spatial_regions import check_energy, run_cli

BASE = ["--width", "24", "--height", "24", "--density", "0", "--heat", "0",
        "--mutation", "0", "--boundary", "periodic"]
FROZEN = ["--no-transport", "--no-diffusion", "--no-reactions", "--no-bonds"]
BONDS_ONLY = ["--no-transport", "--no-diffusion", "--no-reactions"]
CHEM_ONLY = ["--structural-chem", "--no-transport", "--no-diffusion",
             "--no-reactions", "--no-bonds"]
CHEM_BONDS = ["--structural-chem", "--no-transport", "--no-diffusion",
              "--no-reactions"]
SUPPLY_CENTER = ["--supply-targeted", "--supply-mode", "finite",
                 "--reservoir", "60", "--supply-xfer", "16",
                 "--supply-zone", "center", "--sink-zone", "none"]

# name, extra flags, density, steps, disturb, seed structure
CONDITIONS = (
    ("tracked_passive_ring_frozen",
     FROZEN + ["--seed-structure", "ring", "--structure-size", "7"], 0, 60, 0),
    ("tracked_ring_perturbed_frozen",
     FROZEN + ["--seed-structure", "ring", "--structure-size", "7"], 0, 60, 4),
    ("tracked_ring_recovery_bonds",
     BONDS_ONLY + ["--seed-structure", "ring", "--structure-size", "7"], 0, 500, 4),
    ("tracked_chain_chem_nosupply",
     CHEM_ONLY + ["--seed-structure", "chain", "--structure-size", "7"], 0, 120, 0),
    ("tracked_chain_chem_supply_isolated",
     CHEM_ONLY + ["--seed-structure", "chain", "--structure-size", "7"] + SUPPLY_CENTER,
     0, 120, 0),
    ("tracked_chain_maintenance_supply_perturbed",
     CHEM_BONDS + ["--seed-structure", "chain", "--structure-size", "7"] + SUPPLY_CENTER,
     0, 160, 2),
    ("tracked_chain_maintenance_nosupply_perturbed",
     CHEM_BONDS + ["--seed-structure", "chain", "--structure-size", "7"], 0, 160, 2),
    ("tracked_seed_dispersed_supply",
     ["--seed-structure", "chain", "--structure-size", "7", "--structural-chem"] +
     SUPPLY_CENTER + ["--sink-zone", "right", "--sink-rate", "1"], 250, 120, 0),
)


def run_tracked(binary, root, args, tag):
    metrics = root / f"{tag}_metrics.csv"
    track = root / f"{tag}_track.csv"
    plain_metrics = root / f"{tag}_plain_metrics.csv"
    for f in (metrics, track, plain_metrics):
        if f.exists():
            f.unlink()
    base = [str(binary), "--headless", *map(str, args), "--check"]
    cmd = base + ["--csv", str(metrics), "--track-csv", str(track)]
    completed = subprocess.run(cmd, check=True, capture_output=True, text=True)
    if "balanced=yes" not in completed.stdout:
        raise RuntimeError(completed.stdout + completed.stderr)
    plain = subprocess.run(base + ["--csv", str(plain_metrics)], check=True,
                           capture_output=True, text=True)
    if "balanced=yes" not in plain.stdout:
        raise RuntimeError(plain.stdout + plain.stderr)
    with metrics.open(newline="") as f:
        samples = list(csv.DictReader(f))
    with plain_metrics.open(newline="") as f:
        plain_samples = list(csv.DictReader(f))
    with track.open(newline="") as f:
        tracked = list(csv.DictReader(f))
    if len(samples) < 2 or len(tracked) < 2:
        raise RuntimeError(f"short output for {tag}: {cmd}")
    check_energy(samples, tag)
    plain_hash = plain_samples[-1]["hash"]
    tracked_hash = samples[-1]["hash"]
    if plain_hash != tracked_hash:
        raise RuntimeError(
            f"tracker changed world hash for {tag}: {plain_hash} != {tracked_hash}")
    if len(plain_samples) != len(samples):
        raise RuntimeError(f"tracker changed sample count for {tag}")
    return samples, tracked, plain_hash, tracked_hash


def track_invariants(tracked, label):
    first = tracked[0]
    active_rows = 0
    root_seen_inactive = False
    family_seen_extinct = False
    prev_tick = -1
    for row in tracked:
        tick = int(row["tick"])
        if tick <= prev_tick:
            raise RuntimeError(f"tick order broken: {label}")
        prev_tick = tick
        root_active = int(row["root_active"])
        family_active = int(row["family_active"])
        root_size = int(row["root_size"])
        desc_active = int(row["descendant_active"])
        desc_size = int(row["descendant_size"])
        if root_active not in (0, 1) or int(row["root_active"]) != root_active:
            raise RuntimeError(f"invalid root_active flag: {label}")
        if not root_active and (root_size != 0 or int(row["root_energy"]) != 0):
            raise RuntimeError(f"inactive root has non-zero size/energy: {label}")
        if desc_active != family_active - root_active:
            raise RuntimeError(f"descendant_active mismatch: {label}")
        if desc_size != int(row["family_size"]) - root_size:
            raise RuntimeError(f"descendant_size mismatch: {label}")
        if int(row["family_energy"]) != (
                int(row["root_energy"]) + int(row["descendant_energy"])):
            raise RuntimeError(f"family/root/descendant energy mismatch: {label}")
        if int(row["active"]):
            active_rows += 1
            counts = sum(int(row[k]) for k in ("a", "b", "c", "d"))
            if counts > int(row["size"]):
                raise RuntimeError(f"track counts exceed size: {label}")
            if int(row["energy"]) != (int(row["internal"]) + int(row["heat"]) +
                                      int(row["charge"]) + int(row["bond_energy"])):
                raise RuntimeError(f"track energy identity failed: {label}")
            if int(row["charge"]) > 15 * int(row["size"]) or int(row["charge"]) < 0:
                raise RuntimeError(f"track charge capacity failed: {label}")
            if family_active < 1:
                raise RuntimeError(f"active row without family: {label}")
        else:
            if family_active != 0 or int(row["size"]) != 0:
                raise RuntimeError(f"inactive row with live family/size: {label}")
        # Once the origin identity is lost it can never become active again,
        # and once the whole family is extinct it cannot reappear.
        if root_active == 0:
            root_seen_inactive = True
        elif root_seen_inactive:
            raise RuntimeError(f"root identity resurrected: {label}")
        if family_active == 0:
            family_seen_extinct = True
        elif family_seen_extinct:
            raise RuntimeError(f"extinct family resurrected: {label}")
        if int(row["track_id"]) <= 0 and int(row["active"]):
            raise RuntimeError(f"invalid active track id: {label}")
    if int(first["active"]) != 1 or int(first["size"]) <= 0:
        raise RuntimeError(f"track did not start active: {label}")
    if int(first["root_active"]) != 1:
        raise RuntimeError(f"track did not start with root active: {label}")
    if active_rows < 1:
        raise RuntimeError(f"track never active: {label}")


def summarize_run(name, seed, samples, tracked, steps, disturb,
                  plain_hash, tracked_hash):
    first, last = samples[0], samples[-1]
    t0 = tracked[0]
    final_real = tracked[-1]
    active = [r for r in tracked if int(r["active"])]
    last_active = active[-1]
    initial_size = int(t0["size"])
    initial_bonds = int(t0["bonds"])
    sizes = [int(r["size"]) for r in active] or [0]
    bonds = [int(r["bonds"]) for r in active] or [0]
    after = [r for r in tracked if int(r["tick"]) >= 20] if disturb else tracked
    active_after = [r for r in after if int(r["active"])]
    sizes_after = [int(r["size"]) for r in active_after] or [0]
    bonds_after = [int(r["bonds"]) for r in active_after] or [0]
    min_size_after = min(sizes_after)
    min_bonds_after = min(bonds_after)
    comp_changes = 0
    size_changes = 0
    bond_changes = 0
    energy_changes = 0
    prev = None
    for r in tracked:
        if not int(r["active"]):
            continue
        comp = tuple(int(r[k]) for k in ("a", "b", "c", "d"))
        size = int(r["size"])
        if prev is not None:
            # Composition turnover counts type count changes at unchanged
            # bonded-site count; shrink/growth is tracked separately.
            if size == prev[3] and comp != prev[0]:
                comp_changes += 1
            if size != prev[3]:
                size_changes += 1
            if int(r["bonds"]) != prev[1]:
                bond_changes += 1
            if int(r["energy"]) != prev[2]:
                energy_changes += 1
        prev = (comp, int(r["bonds"]), int(r["energy"]), size)
    max_charge = max((int(r["charge"]) for r in active), default=0)
    max_energy = max((int(r["energy"]) for r in active), default=0)
    min_charge = min((int(r["charge"]) for r in active), default=0)
    splits = max((int(r["splits"]) for r in tracked), default=0)
    merges = max((int(r["merges"]) for r in tracked), default=0)
    moves = max((int(r["moves"]) for r in tracked), default=0)
    family_max = max((int(r["family_active"]) for r in tracked), default=0)
    final_family_active = int(final_real["family_active"])
    final_root_active = int(final_real["root_active"])
    original_survived = final_root_active == 1
    family_persisted = final_family_active > 0
    fragment_survived = family_persisted and not original_survived
    extinct = not family_persisted
    root_lost_tick = next((int(r["tick"]) for r in tracked
                           if int(r["root_active"]) == 0), 0)
    family_lost_tick = next((int(r["tick"]) for r in tracked
                             if int(r["family_active"]) == 0), 0)
    row = {
        "condition": name, "seed": seed, "steps": steps, "disturb": disturb,
        "conservation_ok": 1, "track_invariants_ok": 1,
        "tracking_preserves_hash": int(plain_hash == tracked_hash),
        "plain_hash": plain_hash, "tracked_hash": tracked_hash,
        "track_initial_id": int(t0["track_id"]),
        "track_initial_size": initial_size,
        "track_initial_bonds": initial_bonds,
        # Last active observed state (historical row when extinct).
        "track_last_active_tick": int(last_active["tick"]),
        "track_last_active_id": int(last_active["track_id"]),
        "track_last_active_size": int(last_active["size"]),
        "track_last_active_bonds": int(last_active["bonds"]),
        "track_last_active_family_active": int(last_active["family_active"]),
        # True final observed state at the final tick.
        "track_final_tick": int(final_real["tick"]),
        "track_final_active": int(final_real["active"]),
        "track_final_id": int(final_real["track_id"]),
        "track_final_size": int(final_real["size"]),
        "track_final_bonds": int(final_real["bonds"]),
        "track_final_cycles": int(final_real["cycles"]),
        "track_final_a": int(final_real["a"]),
        "track_final_b": int(final_real["b"]),
        "track_final_c": int(final_real["c"]),
        "track_final_d": int(final_real["d"]),
        "track_final_charge": int(final_real["charge"]),
        "track_final_heat": int(final_real["heat"]),
        "track_final_internal": int(final_real["internal"]),
        "track_final_energy": int(final_real["energy"]),
        "track_final_bond_energy": int(final_real["bond_energy"]),
        # The selected row above may be an active descendant when the original
        # root identity was lost. Root, descendant and family aggregates are
        # reported explicitly so they are never conflated with selection.
        "track_final_root_active": final_root_active,
        "track_final_root_size": int(final_real["root_size"]),
        "track_final_root_energy": int(final_real["root_energy"]),
        "track_final_descendant_active": int(final_real["descendant_active"]),
        "track_final_descendant_size": int(final_real["descendant_size"]),
        "track_final_descendant_energy": int(final_real["descendant_energy"]),
        "track_final_family_active": final_family_active,
        "track_final_family_size": int(final_real["family_size"]),
        "track_final_family_energy": int(final_real["family_energy"]),
        "track_final_selection_is_descendant": int(
            int(final_real["active"]) and
            int(final_real["track_id"]) != int(t0["track_id"])),
        "track_original_survived": int(original_survived),
        "track_family_persisted": int(family_persisted),
        "track_fragment_survived": int(fragment_survived),
        "track_extinct": int(extinct),
        "track_root_lost_tick": root_lost_tick,
        "track_family_lost_tick": family_lost_tick,
        "track_max_size": max(sizes),
        "track_min_size_after_disturb": min_size_after,
        "track_max_bonds": max(bonds),
        "track_min_bonds_after_disturb": min_bonds_after,
        "track_size_change": int(last_active["size"]) - initial_size,
        "track_bond_change": int(last_active["bonds"]) - initial_bonds,
        "track_composition_changes": comp_changes,
        "track_size_change_steps": size_changes,
        "track_bond_changes": bond_changes,
        "track_energy_changes": energy_changes,
        "track_max_charge": max_charge,
        "track_min_charge_active": min_charge,
        "track_max_energy": max_energy,
        "track_splits": splits,
        "track_merges": merges,
        "track_moves": moves,
        "track_family_active_max": family_max,
        "global_initial_bonded_sites": int(first["bonded_sites"]),
        "global_final_bonded_sites": int(last["bonded_sites"]),
        "global_initial_largest": int(first["largest"]),
        "global_final_largest": int(last["largest"]),
        "global_initial_groups": int(first["groups"]),
        "global_final_groups": int(last["groups"]),
        "global_struct_incorporations": int(last["struct_incorporations"]),
        "global_struct_releases": int(last["struct_releases"]),
        "global_struct_transmutes": int(last["struct_transmutes"]),
        "global_supply_units": int(last["external_supply_units"]),
        "global_charge": int(last["charge"]),
        "global_heat": int(last["heat"]),
        "global_energy": int(last["energy"]),
        "global_mass": int(last["mass"]),
        "replicators": int(last["replicators"]),
        "births": int(last["births"]),
        "hash": last["hash"],
    }
    row["track_size_recovered_after_disturb"] = int(
        disturb > 0 and int(last_active["size"]) > min_size_after)
    row["track_bond_recovered_after_disturb"] = int(
        disturb > 0 and int(last_active["bonds"]) > min_bonds_after)
    row["track_growth_observed"] = int(
        max(sizes) > initial_size or int(last_active["size"]) > initial_size)
    row["track_composition_turnover_observed"] = int(comp_changes > 0)
    row["global_growth_without_original"] = int(
        int(last["bonded_sites"]) > int(first["bonded_sites"]) and
        not original_survived)
    return row


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--binary", type=pathlib.Path,
                   default=pathlib.Path("build-linux/life-sim"))
    p.add_argument("--output", type=pathlib.Path, required=True)
    p.add_argument("--summary", type=pathlib.Path)
    p.add_argument("--dispersed-size", type=int, default=32)
    p.add_argument("--seeds", type=int, nargs="+", default=[1, 2, 3, 4, 5])
    args = p.parse_args()
    if len(set(args.seeds)) != len(args.seeds):
        raise SystemExit("duplicate seeds")
    binary = args.binary.resolve()
    rows = []
    with tempfile.TemporaryDirectory(prefix="life-track-") as temp:
        root = pathlib.Path(temp)
        for name, extra, density, steps, disturb in CONDITIONS:
            for seed in args.seeds:
                if density == 0:
                    size = 24
                    cli = ["--width", str(size), "--height", str(size),
                           "--density", "0", "--heat", "0", "--mutation", "0",
                           "--boundary", "periodic", "--seed", str(seed),
                           "--steps", str(steps), "--every", "1", "--check"]
                else:
                    size = args.dispersed_size
                    cli = ["--width", str(size), "--height", str(size),
                           "--density", str(density), "--heat", "8",
                           "--mutation", "25", "--boundary", "periodic",
                           "--seed", str(seed), "--steps", str(steps),
                           "--every", "1", "--check"]
                if disturb:
                    cli += ["--disturb", str(disturb), "--disturb-at", "20"]
                cli += list(extra)
                samples, tracked, plain_hash, tracked_hash = run_tracked(
                    binary, root, cli, f"{name}_{seed}")
                track_invariants(tracked, f"{name}/seed={seed}")
                row = summarize_run(name, seed, samples, tracked, steps, disturb,
                                    plain_hash, tracked_hash)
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
        grouped = {}
        for row in rows:
            grouped.setdefault(row["condition"], []).append(row)
        summaries = []
        for name, subset in grouped.items():
            summary = {"condition": name, "runs": len(subset),
                       "tracking_preserves_hash_runs":
                           sum(int(r["tracking_preserves_hash"]) for r in subset)}
            skip = {"condition", "seed", "hash", "plain_hash", "tracked_hash"}
            for key in subset[0]:
                if key in skip:
                    continue
                vals = [float(r[key]) for r in subset]
                if vals:
                    summary[key + "_median"] = round(statistics.median(vals), 4)
            for flag in ("track_growth_observed",
                         "track_composition_turnover_observed",
                         "track_size_recovered_after_disturb",
                         "track_bond_recovered_after_disturb",
                         "track_original_survived",
                         "track_family_persisted",
                         "track_fragment_survived",
                         "track_extinct",
                         "global_growth_without_original"):
                summary[flag + "_runs"] = sum(int(r[flag]) for r in subset)
            summaries.append(summary)
        args.summary.parent.mkdir(parents=True, exist_ok=True)
        sfields = []
        for row in summaries:
            for key in row:
                if key not in sfields:
                    sfields.append(key)
        with args.summary.open("w", newline="") as f:
            writer = csv.DictWriter(f, fieldnames=sfields)
            writer.writeheader()
            writer.writerows(summaries)
    all_hashes_ok = all(int(r["tracking_preserves_hash"]) for r in rows)
    print(f"wrote {len(rows)} tracked-structure runs to {args.output}; "
          f"tracking_preserves_hash={all_hashes_ok}")


if __name__ == "__main__":
    main()
