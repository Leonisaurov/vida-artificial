#!/usr/bin/env python3
"""Observational follow-up of integrated worlds with active transport,
diffusion, reactions and phase-15 exact bond-energy accounting.

Unlike the narrow growth/audit controls that freeze transport, diffusion and
reactions, all conditions here run the real engine with those mechanisms
active.  The script reads saved snapshots without modifying them and reports:

* formation, disappearance, persistence, fragmentation and merging of bonded
  groups, matched by site overlap between consecutive frames;
* topology (rings/trees/cycles/degree) and composition changes of persistent
  groups;
* chemical activity and energy flows from the engine counters (structural
  events, diffusion, paid/carried charge, supply, accounted sink);
* material turnover (type/bond-mask changes between frames);
* transient vs sustained growth, fragmentation, turnover and recovery after
  an accounted disturbance;
* seeded versus spontaneous structures: only the seeded condition starts with
  a marked lineage (the initial seeded chain); groups that form later without
  site overlap are counted as spontaneous formations, never as descendants;
* tracker read-only check: every seeded run is executed with and without
  ``--track-csv`` and the final world hashes must match exactly.

The tracker only observes the seeded lineage; it is never used to influence
state, RNG or selection.  The observational frame lineage is independent of
the tracker and purely derived from saved states.  Results are descriptive
and never claims of life, adaptation or autonomous maintenance.
"""
import argparse
import collections
import csv
import pathlib
import statistics
import tempfile

from extended_frames import (frame_energy_summary, group_records,
                             read_frame)
from spatial_regions import run_cli
from structure_tracking import check_energy, track_invariants

SIZE = 48
STEPS = 240
EVERY = 20
DENSITY = 250
HEAT = 8
MUTATION = 25
SEEDS = [1, 2, 3, 4, 5]

BASE_FLAGS = [
    "--bond-accounting", "--reorganize", "--spatial-energy",
    "--supply-targeted", "--supply-mode", "finite", "--supply-xfer", "4",
    "--supply-zone", "left", "--sink-zone", "right", "--sink-rate", "1",
]
NO_SUPPLY_FLAGS = [
    "--bond-accounting", "--reorganize", "--spatial-energy",
    "--supply-targeted", "--supply-mode", "finite", "--reservoir", "0",
    "--supply-xfer", "4", "--supply-zone", "left", "--sink-zone", "right",
    "--sink-rate", "1",
]
SUPPLY_FLAGS = BASE_FLAGS + ["--reservoir", "120"]
SEED_FLAGS = ["--seed-structure", "chain", "--structure-size", "7"]

# name: flags, seeded, disturb, supply_budget, label_kind
CONDITIONS = {
    "dispersed_integrated": {
        "flags": SUPPLY_FLAGS, "seeded": 0, "disturb": 0, "budget": 120,
    },
    "dispersed_no_supply": {
        "flags": NO_SUPPLY_FLAGS, "seeded": 0, "disturb": 0, "budget": 0,
    },
    "seeded_integrated": {
        "flags": SUPPLY_FLAGS + SEED_FLAGS, "seeded": 1, "disturb": 0,
        "budget": 120,
    },
    "seeded_no_supply": {
        "flags": NO_SUPPLY_FLAGS + SEED_FLAGS, "seeded": 1, "disturb": 0,
        "budget": 0,
    },
    "seeded_integrated_disturbed": {
        "flags": SUPPLY_FLAGS + SEED_FLAGS, "seeded": 1, "disturb": 6,
        "budget": 120,
    },
    "seeded_no_supply_disturbed": {
        "flags": NO_SUPPLY_FLAGS + SEED_FLAGS, "seeded": 1, "disturb": 6,
        "budget": 0,
    },
}


def sustained_growth_from_initial(series, initial):
    if series[-1] <= initial:
        return 0
    exceeded = False
    for value in series:
        if value > initial:
            exceeded = True
        elif exceeded and value <= initial:
            return 0
    return int(exceeded)


def post_formation_growth(series, warmup_index):
    """Post-formation sustained/transient growth using the formation peak."""
    if not series:
        return 0, 0, 0, 0
    w = max(1, min(warmup_index, len(series) - 1))
    baseline = max(series[:w + 1])
    post = series[w:]
    exceeded = False
    sustained = True
    for value in post:
        if value > baseline:
            exceeded = True
        elif exceeded:
            sustained = False
            break
    sustained_ok = int(exceeded and sustained and post[-1] > baseline)
    transient_ok = int(max(post) > baseline and post[-1] <= baseline)
    return sustained_ok, transient_ok, baseline, w


def analyze_frames(paths, seeded, label):
    ordered = []
    for path in paths:
        frame = read_frame(path)
        ordered.append((frame["tick"], frame))
    ordered.sort(key=lambda item: item[0])
    if len(ordered) < 2:
        raise RuntimeError(f"fewer than two snapshots for {label}")
    baseline = None
    first_tick = ordered[0][0]
    prev = None
    totals = collections.Counter()
    for key in (
            "site_type_changes", "site_bond_changes", "site_turnover",
            "persistent", "formed", "disappeared", "fragmentation_events",
            "merge_events", "composition_changes", "topology_changes",
            "groups_sum", "max_groups", "largest_max", "seeded_groups_sum",
            "spontaneous_groups_sum"):
        totals[key] = 0
    initial_seeded_groups = 0
    prev_types = prev_bonds = None
    seeded_active_samples = 0
    spontaneous_active_samples = 0
    seeded_present_final = 0
    spontaneous_present_final = 0
    final_frame = None
    final_records = []
    for index, (tick, frame) in enumerate(ordered):
        summary = frame_energy_summary(frame)
        if baseline is None:
            baseline = summary
        else:
            if summary["mass"] != baseline["mass"]:
                raise RuntimeError(f"frame mass changed in {label} at tick {tick}")
            for key in ("atoms_a", "atoms_b"):
                if summary["atoms"][key] != baseline["atoms"][key]:
                    raise RuntimeError(
                        f"frame {key} changed in {label} at tick {tick}")
        labels, records = group_records(
            frame["width"], frame["height"], frame["boundary"],
            frame["types"], frame["bonds"], frame["heat"], frame["charge"])

        if prev_types is not None:
            for a, b in zip(prev_types, frame["types"]):
                if a != b:
                    totals["site_type_changes"] += 1
            for a, b in zip(prev_bonds, frame["bonds"]):
                if a != b:
                    totals["site_bond_changes"] += 1
            totals["site_turnover"] += sum(
                1 for ta, tb, ba, bb in zip(
                    prev_types, frame["types"], prev_bonds, frame["bonds"])
                if ta != tb or ba != bb)
        prev_types, prev_bonds = frame["types"], frame["bonds"]

        group_flags = [False] * len(records)
        if index == 0 and seeded:
            if records:
                best = max(
                    range(len(records)),
                    key=lambda k: (records[k]["size"], -k))
                if records[best]["size"] >= 2:
                    group_flags[best] = True
        if prev is not None:
            prev_labels, prev_records = prev["labels"], prev["records"]
            prev_seeded = prev["seeded_flags"]
            overlap_count = collections.Counter()
            for k, record in enumerate(records):
                counts = collections.Counter()
                for site in record["members"]:
                    pl = prev_labels[site]
                    if pl >= 0:
                        counts[pl] += 1
                if counts:
                    best_pl, best_n = max(
                        counts.items(), key=lambda kv: (kv[1], -kv[0]))
                    overlap_count[best_pl] += 1
                    totals["persistent"] += 1
                    if any(prev_seeded[pl] for pl in counts):
                        group_flags[k] = True
                    prev_rec = prev_records[best_pl]
                    if record["composition"] != prev_rec["composition"]:
                        totals["composition_changes"] += 1
                    if record["signature"] != prev_rec["signature"]:
                        totals["topology_changes"] += 1
                    if len(counts) >= 2:
                        totals["merge_events"] += 1
                else:
                    totals["formed"] += 1
            totals["disappeared"] += sum(
                1 for k in range(len(prev_records))
                if overlap_count[k] == 0)
            totals["fragmentation_events"] += sum(
                1 for k in range(len(prev_records))
                if overlap_count[k] >= 2)
            if index == 0:
                pass
        else:
            if seeded:
                # Seed lineage at frame zero is flagged above; other initial
                # groups (if any) count as spontaneous from the start.
                pass
        if index == 0 and seeded:
            initial_seeded_groups = sum(group_flags)
        seeded_here = sum(group_flags)
        spontaneous_here = len(records) - seeded_here
        if seeded_here:
            seeded_active_samples += 1
        if spontaneous_here:
            spontaneous_active_samples += 1
        totals["groups_sum"] += len(records)
        totals["max_groups"] = max(totals["max_groups"], len(records))
        totals["largest_max"] = max(
            totals["largest_max"],
            max((r["size"] for r in records), default=0))
        totals["charge_in_groups_last"] = sum(r["charge"] for r in records)
        totals["energy_in_groups_last"] = sum(r["energy"] for r in records)
        totals["seeded_groups_sum"] += seeded_here
        totals["spontaneous_groups_sum"] += spontaneous_here
        seeded_present_final = seeded_here
        spontaneous_present_final = spontaneous_here
        final_frame = frame
        final_records = records
        prev = {"labels": labels, "records": records,
                "seeded_flags": group_flags}

    totals["frames"] = len(ordered)
    totals["initial_seeded_groups"] = initial_seeded_groups
    totals["seeded_active_samples"] = seeded_active_samples
    totals["spontaneous_active_samples"] = spontaneous_active_samples
    totals["seeded_groups_final"] = seeded_present_final
    totals["spontaneous_groups_final"] = spontaneous_present_final
    totals["mean_groups"] = round(
        totals["groups_sum"] / totals["frames"], 4)
    totals["mean_charge_in_groups"] = totals["charge_in_groups_last"]
    totals["first_frame_tick"] = first_tick
    totals["final_frame_tick"] = final_frame["tick"]
    totals["final_groups_frame"] = len(final_records)
    totals["final_edges_frame"] = sum(r["edges"] for r in final_records)
    totals["final_bond_energy_frame"] = sum(
        r["bond_energy"] for r in final_records)
    totals["final_group_energy"] = sum(r["energy"] for r in final_records)
    totals["final_charge_in_groups"] = sum(r["charge"] for r in final_records)
    totals["final_ring_groups"] = sum(1 for r in final_records if r["ring"])
    totals["final_tree_groups"] = sum(1 for r in final_records if r["tree"])
    totals["final_branched_groups"] = sum(
        1 for r in final_records if r["max_degree"] >= 3)
    totals["final_diverse_signatures"] = len(
        {r["signature"] for r in final_records})
    totals["final_largest_frame"] = max(
        (r["size"] for r in final_records), default=0)
    totals["final_spontaneous_active"] = int(
        spontaneous_present_final > 0 and not seeded)
    return totals


def parse_tracker(tracked, label):
    track_invariants(tracked, label)
    last = tracked[-1]
    active = [r for r in tracked if int(r["active"])]
    return {
        "track_initial_size": int(tracked[0]["size"]),
        "track_initial_bonds": int(tracked[0]["bonds"]),
        "track_final_active": int(last["active"]),
        "track_final_root_active": int(last["root_active"]),
        "track_final_family_active": int(last["family_active"]),
        "track_final_size": int(last["size"]),
        "track_final_family_size": int(last["family_size"]),
        "track_last_active_tick": int(
            active[-1]["tick"] if active else last["tick"]),
        "track_splits": max(int(r["splits"]) for r in tracked),
        "track_merges": max(int(r["merges"]) for r in tracked),
        "track_moves": max(int(r["moves"]) for r in tracked),
        "track_composition_states": len({
            tuple(r[k] for k in ("a", "b", "c", "d"))
            for r in active}),
    }


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--binary", type=pathlib.Path,
                   default=pathlib.Path("build-linux/life-sim"))
    p.add_argument("--output", type=pathlib.Path, required=True)
    p.add_argument("--summary", type=pathlib.Path)
    p.add_argument("--seeds", type=int, nargs="+", default=SEEDS)
    p.add_argument("--size", type=int, default=SIZE)
    p.add_argument("--steps", type=int, default=STEPS)
    p.add_argument("--every", type=int, default=EVERY)
    args = p.parse_args()
    if (len(set(args.seeds)) != len(args.seeds) or args.size < 8 or
            args.steps < 2 or args.every < 1):
        raise SystemExit("invalid seeds/size/steps/every")
    binary = args.binary.resolve()
    rows = []
    with tempfile.TemporaryDirectory(prefix="life-obs-") as temp:
        root = pathlib.Path(temp)
        for name, spec in CONDITIONS.items():
            for seed in args.seeds:
                run_dir = root / f"{name}_{seed}"
                run_dir.mkdir(parents=True, exist_ok=True)
                flags = list(spec["flags"])
                cli = [
                    "--width", args.size, "--height", args.size,
                    "--density", DENSITY, "--heat", HEAT,
                    "--mutation", MUTATION, "--boundary", "closed",
                    "--seed", seed, "--steps", args.steps,
                    "--every", args.every,
                ]
                if spec["disturb"]:
                    cli += ["--disturb", str(spec["disturb"]),
                            "--disturb-at", str(args.steps // 2)]
                frames_dir = run_dir / "frames"
                frames_dir.mkdir(exist_ok=True)
                samples, stdout = run_cli(
                    binary, run_dir, flags + ["--snapshots", str(frames_dir)],
                    cli)
                label = f"observational/{name}/seed={seed}"
                check_energy(samples, label)
                for sample in samples:
                    if (int(sample["replicators"]) != 0 or
                            int(sample["births"]) != 0):
                        raise RuntimeError(f"unexpected R/births: {label}")
                    if int(sample["struct_events"]) != (
                            int(sample["struct_incorporations"]) +
                            int(sample["struct_releases"]) +
                            int(sample["struct_transmutes"])):
                        raise RuntimeError(
                            f"structural event identity failed: {label}")
                frames = sorted(frames_dir.glob("*.life"))
                frame_summary = analyze_frames(
                    frames, bool(spec["seeded"]), label)

                tracker_fields = {}
                hash_equal = "N/A"
                plain_hash = tracked_hash = ""
                if spec["seeded"]:
                    tracked_dir = run_dir / "tracked"
                    tracked_dir.mkdir()
                    track_path = run_dir / "track.csv"
                    tracked_samples, tracked_stdout = run_cli(
                        binary, tracked_dir,
                        flags + ["--track-csv", str(track_path)], cli)
                    check_energy(tracked_samples, label + "/tracked")
                    with track_path.open(newline="") as f:
                        tracked_rows = list(csv.DictReader(f))
                    tracker_fields = parse_tracker(tracked_rows, label)
                    plain_hash = samples[-1]["hash"]
                    tracked_hash = tracked_samples[-1]["hash"]
                    if len(tracked_samples) != len(samples):
                        raise RuntimeError(
                            f"tracker changed sample count: {label}")
                    if plain_hash != tracked_hash:
                        raise RuntimeError(
                            f"tracker changed world hash: {label}: "
                            f"{plain_hash} != {tracked_hash}")
                    hash_equal = 1

                first, last = samples[0], samples[-1]
                bonded_series = [int(s["bonded_sites"]) for s in samples]
                largest_series = [int(s["largest"]) for s in samples]
                ticks = [int(s["tick"]) for s in samples]
                initial_bonded = bonded_series[0]
                initial_largest = largest_series[0]
                max_bonded = max(bonded_series)
                final_bonded = bonded_series[-1]
                final_largest = largest_series[-1]
                warmup_tick = args.steps // 4
                warmup_index = next(
                    (k for k, t in enumerate(ticks) if t >= warmup_tick),
                    len(ticks) - 1)
                sb, tb, baseline_bonded, widx = post_formation_growth(
                    bonded_series, warmup_index)
                sl, tl, baseline_largest, _ = post_formation_growth(
                    largest_series, warmup_index)
                if frame_summary["final_groups_frame"] != int(last["groups"]):
                    raise RuntimeError(
                        f"snapshot/CSV groups mismatch: {label}: "
                        f"{frame_summary['final_groups_frame']} != {last['groups']}")
                if frame_summary["final_edges_frame"] != int(last["bonds"]):
                    raise RuntimeError(
                        f"snapshot/CSV bonds mismatch: {label}: "
                        f"{frame_summary['final_edges_frame']} != {last['bonds']}")
                if int(last["bond_energy"]) and (
                        frame_summary["final_bond_energy_frame"] !=
                        int(last["bond_energy"])):
                    raise RuntimeError(
                        f"snapshot/CSV bond energy mismatch: {label}: "
                        f"{frame_summary['final_bond_energy_frame']} != "
                        f"{last['bond_energy']}")
                disturbed = bool(spec["disturb"])
                after = ([s for s in samples
                          if int(s["tick"]) >= args.steps // 2]
                         if disturbed else samples)
                min_bonded_after = min(int(s["bonded_sites"]) for s in after)
                row = {
                    "condition": name, "seed": seed, "size": args.size,
                    "steps": args.steps, "every": args.every,
                    "seeded": spec["seeded"], "disturb": spec["disturb"],
                    "budget": spec["budget"],
                    "conservation_ok": 1, "charge_identity_ok": 1,
                    "usable_adjusted_non_increasing": 1,
                    "frame_mass_atoms_conserved": 1,
                    "tracking_preserves_hash": hash_equal,
                    "plain_hash": plain_hash, "tracked_hash": tracked_hash,
                    "initial_bonded_sites": initial_bonded,
                    "final_bonded_sites": final_bonded,
                    "max_bonded_sites": max_bonded,
                    "final_bonded_delta": final_bonded - initial_bonded,
                    "initial_largest": initial_largest,
                    "final_largest": final_largest,
                    "max_largest": max(largest_series),
                    "growth_warmup_tick": ticks[widx],
                    "growth_baseline_bonded": baseline_bonded,
                    "growth_baseline_largest": baseline_largest,
                    "sustained_bonded_growth": sb,
                    "transient_bonded_growth": tb,
                    "sustained_largest_growth": sl,
                    "transient_largest_growth": tl,
                    "sustained_bonded_growth_from_initial":
                        sustained_growth_from_initial(
                            bonded_series, initial_bonded),
                    "min_bonded_after_disturb": (
                        min_bonded_after if disturbed else initial_bonded),
                    "recovery_after_disturb": int(
                        disturbed and final_bonded > min_bonded_after),
                    "passive_stable_observed": int(
                        not disturbed and initial_bonded == final_bonded and
                        int(last["struct_events"]) == 0 and
                        int(last["type_changes"]) == 0 and
                        int(last["bond_changes"]) == 0 and
                        int(last["reservoir_supplied"]) == 0 and
                        int(last["rewire_events"]) == 0),
                    "degraded_observed": int(
                        disturbed and final_bonded < initial_bonded),
                    "fragmentation_observed": int(
                        frame_summary["fragmentation_events"] > 0 or
                        final_largest < initial_largest),
                    "material_turnover_observed": int(
                        int(last["struct_events"]) > 0 or
                        frame_summary["site_type_changes"] > 0 or
                        frame_summary["site_bond_changes"] > 0),
                    "initial_reservoir": int(first["reservoir"]),
                    "reservoir_supplied": int(last["reservoir_supplied"]),
                    "reservoir_final": int(last["reservoir"]),
                    "energy_in": int(last["energy_in"]),
                    "energy_out": int(last["energy_out"]),
                    "reservoir_inflow": int(last["reservoir_inflow"]),
                    "heat_sink_units": int(last["heat_sink_units"]),
                    "diffusion_events": int(last["diffusion_events"]),
                    "carry_events": int(last["carry_events"]),
                    "carried_charge_units": int(last["carried_charge_units"]),
                    "rewire_events": int(last["rewire_events"]),
                    "struct_incorporations": int(last["struct_incorporations"]),
                    "struct_releases": int(last["struct_releases"]),
                    "struct_transmutes": int(last["struct_transmutes"]),
                    "struct_events": int(last["struct_events"]),
                    "energy_shares": int(last["energy_shares"]),
                    "type_changes": int(last["type_changes"]),
                    "bond_changes": int(last["bond_changes"]),
                    "charge": int(last["charge"]),
                    "usable_chemical": int(last["usable_chemical"]),
                    "heat": int(last["heat"]),
                    "groups_final": int(last["groups"]),
                    "bonds_final": int(last["bonds"]),
                    "bonded_sites_final": int(last["bonded_sites"]),
                    "largest_final": int(last["largest"]),
                    "diverse_signatures_final": int(last["diverse_signatures"]),
                    "engine_events_total": int(last["engine_events_total"]),
                    "engine_seconds": float(next(
                        (t.split("=", 1)[1] for t in stdout.split()
                         if t.startswith("seconds=")), 0.0)),
                    "hash": last["hash"],
                }
                for key, value in frame_summary.items():
                    if key not in row:
                        row[key] = value
                row.update(tracker_fields)
                rows.append(row)

    # Paired energy-flow-dependent maintenance: compare disturbed seeded runs
    # with supply against the same seed without supply.
    by_condition_seed = {(r["condition"], r["seed"]): r for r in rows}
    for row in rows:
        if row["condition"] in (
                "seeded_integrated_disturbed",
                "seeded_no_supply_disturbed"):
            other_name = ("seeded_no_supply_disturbed"
                          if row["condition"] == "seeded_integrated_disturbed"
                          else "seeded_integrated_disturbed")
            other = by_condition_seed.get((other_name, row["seed"]))
            if other:
                row["paired_final_bonded_delta_vs_nosupply"] = (
                    row["final_bonded_sites"] - other["final_bonded_sites"])
                row["paired_family_size_delta_vs_nosupply"] = (
                    row.get("track_final_family_size", 0) -
                    other.get("track_final_family_size", 0))
                row["energy_flow_dependent_maintenance_observed"] = int(
                    row["condition"] == "seeded_integrated_disturbed" and
                    (row["paired_final_bonded_delta_vs_nosupply"] > 0 or
                     row["paired_family_size_delta_vs_nosupply"] > 0))
            else:
                row["paired_final_bonded_delta_vs_nosupply"] = "N/A"
                row["paired_family_size_delta_vs_nosupply"] = "N/A"
                row["energy_flow_dependent_maintenance_observed"] = "N/A"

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
            grouped[row["condition"]].append(row)
        summaries = []
        skip_numeric = {
            "condition", "seed", "conservation_ok", "charge_identity_ok",
            "usable_adjusted_non_increasing", "frame_mass_atoms_conserved",
            "seeded", "disturb", "budget", "hash", "plain_hash",
            "tracked_hash", "tracking_preserves_hash",
            "energy_flow_dependent_maintenance_observed",
        }
        flags = (
            "sustained_bonded_growth", "transient_bonded_growth",
            "sustained_largest_growth", "transient_largest_growth",
            "sustained_bonded_growth_from_initial",
            "passive_stable_observed", "degraded_observed",
            "fragmentation_observed", "material_turnover_observed",
            "recovery_after_disturb",
            "energy_flow_dependent_maintenance_observed",
        )
        for condition, subset in grouped.items():
            summary = {"condition": condition, "runs": len(subset)}
            numeric = []
            for key in subset[0]:
                if key in skip_numeric or key in flags:
                    continue
                if isinstance(subset[0][key], (int, float)):
                    numeric.append(key)
            for key in numeric:
                vals = [float(r[key]) for r in subset]
                summary[key + "_median"] = round(statistics.median(vals), 4)
            for flag in flags:
                summary[flag + "_runs"] = sum(
                    1 for r in subset
                    if str(r.get(flag, "N/A")) not in ("N/A", "")
                    and int(r.get(flag, 0)))
            summary["tracking_preserves_hash_runs"] = sum(
                1 for r in subset if r["tracking_preserves_hash"] == 1)
            summary["seeded_runs"] = int(subset[0]["seeded"])
            summary["conservation_ok_all"] = int(
                all(int(r["conservation_ok"]) for r in subset))
            summary["frame_mass_atoms_conserved_all"] = int(
                all(int(r["frame_mass_atoms_conserved"]) for r in subset))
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
    print(f"wrote {len(rows)} observational runs to {args.output}")


if __name__ == "__main__":
    main()
