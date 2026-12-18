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
    for f in (metrics, track):
        if f.exists():
            f.unlink()
    cmd = [str(binary), "--headless", *map(str, args), "--check",
           "--csv", str(metrics), "--track-csv", str(track)]
    completed = subprocess.run(cmd, check=True, capture_output=True, text=True)
    if "balanced=yes" not in completed.stdout:
        raise RuntimeError(completed.stdout + completed.stderr)
    with metrics.open(newline="") as f:
        samples = list(csv.DictReader(f))
    with track.open(newline="") as f:
        tracked = list(csv.DictReader(f))
    if len(samples) < 2 or len(tracked) < 2:
        raise RuntimeError(f"short output for {tag}: {cmd}")
    check_energy(samples, tag)
    return samples, tracked


def track_invariants(tracked, label):
    first = tracked[0]
    active_rows = 0
    for row in tracked:
        if int(row["active"]):
            active_rows += 1
            counts = sum(int(row[k]) for k in ("a", "b", "c", "d"))
            if counts > int(row["size"]):
                raise RuntimeError(f"track counts exceed size: {label}")
            if int(row["energy"]) != (int(row["internal"]) + int(row["heat"]) +
                                      int(row["charge"]) + int(row["bonds"])):
                raise RuntimeError(f"track energy identity failed: {label}")
            if int(row["charge"]) > 15 * int(row["size"]) or int(row["charge"]) < 0:
                raise RuntimeError(f"track charge capacity failed: {label}")
        if row["track_id"] not in ("0", first["track_id"]):
            # Child identities are expected after splits; they must have a
            # positive id and (when active) consistent stats above.
            if int(row["track_id"]) <= 0:
                raise RuntimeError(f"invalid track id: {label}")
    if int(first["active"]) != 1 or int(first["size"]) <= 0:
        raise RuntimeError(f"track did not start active: {label}")
    if active_rows < 1:
        raise RuntimeError(f"track never active: {label}")


def summarize_run(name, seed, samples, tracked, steps, disturb):
    first, last = samples[0], samples[-1]
    t0 = tracked[0]
    active = [r for r in tracked if int(r["active"])]
    final_t = active[-1] if active else tracked[-1]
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
    persisted = int(all(int(r["primary_active"]) for r in tracked if int(r["tick"]) > 0))
    row = {
        "condition": name, "seed": seed, "steps": steps, "disturb": disturb,
        "conservation_ok": 1, "track_invariants_ok": 1,
        "track_initial_id": int(t0["track_id"]),
        "track_initial_size": initial_size,
        "track_initial_bonds": initial_bonds,
        "track_final_id": int(final_t["track_id"]),
        "track_final_active": int(final_t["active"]),
        "track_final_size": int(final_t["size"]),
        "track_final_bonds": int(final_t["bonds"]),
        "track_final_cycles": int(final_t["cycles"]),
        "track_final_a": int(final_t["a"]),
        "track_final_b": int(final_t["b"]),
        "track_final_c": int(final_t["c"]),
        "track_final_d": int(final_t["d"]),
        "track_final_charge": int(final_t["charge"]),
        "track_final_heat": int(final_t["heat"]),
        "track_final_internal": int(final_t["internal"]),
        "track_final_energy": int(final_t["energy"]),
        "track_max_size": max(sizes),
        "track_min_size_after_disturb": min_size_after,
        "track_max_bonds": max(bonds),
        "track_min_bonds_after_disturb": min_bonds_after,
        "track_size_change": int(final_t["size"]) - initial_size,
        "track_bond_change": int(final_t["bonds"]) - initial_bonds,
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
        "track_primary_persisted": persisted,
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
        disturb > 0 and int(final_t["size"]) > min_size_after)
    row["track_bond_recovered_after_disturb"] = int(
        disturb > 0 and int(final_t["bonds"]) > min_bonds_after)
    row["track_growth_observed"] = int(
        max(sizes) > initial_size or int(final_t["size"]) > initial_size)
    row["track_composition_turnover_observed"] = int(comp_changes > 0)
    row["track_original_survived"] = int(persisted and int(final_t["active"]) == 1)
    row["global_growth_without_original"] = int(
        int(last["bonded_sites"]) > int(first["bonded_sites"]) and
        not row["track_original_survived"])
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
                samples, tracked = run_tracked(binary, root, cli, f"{name}_{seed}")
                track_invariants(tracked, f"{name}/seed={seed}")
                row = summarize_run(name, seed, samples, tracked, steps, disturb)
                rows.append(row)
        # Instrumentation-only check: identical world hash with/without tracker.
        probe = [str(binary), "--headless", "--width", "24", "--height", "24",
                 "--density", "0", "--heat", "0", "--mutation", "0",
                 "--boundary", "periodic", "--seed", "7", "--steps", "60",
                 "--every", "60", "--structural-chem", "--no-transport",
                 "--no-diffusion", "--no-reactions", "--no-bonds",
                 "--seed-structure", "chain", "--structure-size", "7",
                 "--supply-targeted", "--supply-mode", "finite", "--reservoir", "60",
                 "--supply-xfer", "16", "--supply-zone", "center",
                 "--sink-zone", "none", "--check"]
        plain_csv = root / "probe_plain.csv"
        track_csv = root / "probe_track.csv"
        plain_metrics = root / "probe_metrics.csv"
        subprocess.run(probe + ["--csv", str(plain_csv)], check=True,
                       capture_output=True, text=True)
        subprocess.run(probe + ["--csv", str(plain_metrics), "--track-csv",
                                str(track_csv)], check=True,
                       capture_output=True, text=True)
        with plain_csv.open(newline="") as f:
            plain_h = list(csv.DictReader(f))[-1]["hash"]
        with plain_metrics.open(newline="") as f:
            tracked_h = list(csv.DictReader(f))[-1]["hash"]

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
                       "tracking_preserves_hash": int(plain_h == tracked_h),
                       "plain_hash": plain_h, "tracked_hash": tracked_h}
            skip = {"condition", "seed", "hash"}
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
    print(f"wrote {len(rows)} tracked-structure runs to {args.output}; "
          f"tracking_preserves_hash={plain_h == tracked_h}")


if __name__ == "__main__":
    main()
