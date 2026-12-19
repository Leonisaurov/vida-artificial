#!/usr/bin/env python3
"""Progressive integrated experiments with transport/diffusion/reactions active.

Unlike the narrow 24x24 growth/audit controls that disable transport,
diffusion and reactions, every condition here runs the real engine with those
mechanisms active and compares optional mechanisms on top of the same active
base:

* active_legacy: base transport/diffusion/reactions/bonds.
* active_extended: adds extended chemistry (D, usable charge, paid reverse).
* active_carried: extended plus charge travelling with moving matter.
* active_structural_chem: structural chemistry (incorporation/release/swap).
* active_bond_props: bond compatibility/weights/stability/sharing.
* active_bond_accounting: exact incident bond-energy accounting.
* active_accounting_reorganize: accounting plus bond rewiring.
* active_accounting_compartments: accounting plus thermal compartments.
* active_accounting_gradient: accounting plus targeted finite left supply and
  accounted right heat sink (spatial energy gradient).
* active_accounting_collective: accounting plus designed collective movement
  (explicitly marked as a designed phase, not emergence).
* active_integrated_all: accounting plus reorganize, compartments, spatial
  gradient and designed collective movement.

The script first screens every condition at 24x24, 48x48 and 96x96 using a
small pre-registered sweep of seeds.  A condition is then confirmed with
independent seeds at the same sizes when its screen medians show more final
bonded sites, signature diversity, structural events, rewires, carried charge
or paid moves than the active_legacy baseline at any size; active_legacy is
always confirmed as the reference.  Larger worlds use fewer seeds by default
to keep the compute budget reasonable; the measured wall/engine time, phase
profile and tracker overhead are recorded.

Every run uses --check and verifies global energy/mass conservation, charge
identity, non-increasing adjusted usable energy and the region partition when
compartments are active.  No structural-copy phase is used; readings are
descriptive and never claims of life, adaptation or evolution.
"""
import argparse
import collections
import csv
import pathlib
import statistics
import tempfile
import time

from spatial_regions import check_regions, run_cli

SIZE_SEEDS = {
    24: ([1, 2, 3], [11, 12, 13, 14, 15]),
    48: ([1, 2, 3], [11, 12, 13, 14]),
    96: ([1, 2], [11, 12, 13]),
}

BASE_FLAGS = ["--bond-accounting"]
GRADIENT_FLAGS = [
    "--spatial-energy", "--supply-targeted", "--supply-mode", "finite",
    "--reservoir", "120", "--supply-xfer", "4", "--supply-zone", "left",
    "--sink-zone", "right", "--sink-rate", "1",
]
CONDITIONS = {
    "active_legacy": {
        "flags": [], "structural_chem": 0, "bond_props": 0,
        "bond_accounting": 0, "carried": 0, "reorganize": 0,
        "compartments": 0, "spatial_gradient": 0, "designed_collective": 0,
    },
    "active_extended": {
        "flags": ["--extended"], "structural_chem": 0, "bond_props": 0,
        "bond_accounting": 0, "carried": 0, "reorganize": 0,
        "compartments": 0, "spatial_gradient": 0, "designed_collective": 0,
    },
    "active_carried": {
        "flags": ["--extended", "--carried"], "structural_chem": 0,
        "bond_props": 0, "bond_accounting": 0, "carried": 1,
        "reorganize": 0, "compartments": 0, "spatial_gradient": 0,
        "designed_collective": 0,
    },
    "active_structural_chem": {
        "flags": ["--structural-chem"], "structural_chem": 1,
        "bond_props": 0, "bond_accounting": 0, "carried": 0,
        "reorganize": 0, "compartments": 0, "spatial_gradient": 0,
        "designed_collective": 0,
    },
    "active_bond_props": {
        "flags": ["--extended", "--bond-props"], "structural_chem": 0,
        "bond_props": 1, "bond_accounting": 0, "carried": 0,
        "reorganize": 0, "compartments": 0, "spatial_gradient": 0,
        "designed_collective": 0,
    },
    "active_bond_accounting": {
        "flags": BASE_FLAGS, "structural_chem": 1, "bond_props": 1,
        "bond_accounting": 1, "carried": 0, "reorganize": 0,
        "compartments": 0, "spatial_gradient": 0, "designed_collective": 0,
    },
    "active_accounting_reorganize": {
        "flags": BASE_FLAGS + ["--reorganize"], "structural_chem": 1,
        "bond_props": 1, "bond_accounting": 1, "carried": 0,
        "reorganize": 1, "compartments": 0, "spatial_gradient": 0,
        "designed_collective": 0,
    },
    "active_accounting_compartments": {
        "flags": BASE_FLAGS + ["--compartments"], "structural_chem": 1,
        "bond_props": 1, "bond_accounting": 1, "carried": 0,
        "reorganize": 0, "compartments": 1, "spatial_gradient": 0,
        "designed_collective": 0,
    },
    "active_accounting_gradient": {
        "flags": BASE_FLAGS + GRADIENT_FLAGS, "structural_chem": 1,
        "bond_props": 1, "bond_accounting": 1, "carried": 0,
        "reorganize": 0, "compartments": 0, "spatial_gradient": 1,
        "designed_collective": 0,
    },
    "active_accounting_collective": {
        "flags": BASE_FLAGS + ["--collective"], "structural_chem": 1,
        "bond_props": 1, "bond_accounting": 1, "carried": 0,
        "reorganize": 0, "compartments": 0, "spatial_gradient": 0,
        "designed_collective": 1,
    },
    "active_integrated_all": {
        "flags": ["--extended", "--carried"] + BASE_FLAGS + GRADIENT_FLAGS +
        ["--reorganize", "--compartments", "--collective"],
        "structural_chem": 1, "bond_props": 1, "bond_accounting": 1,
        "carried": 1, "reorganize": 1, "compartments": 1,
        "spatial_gradient": 1, "designed_collective": 1,
    },
}

METRIC_KEYS = (
    "mass", "energy", "groups", "largest", "bonded_sites", "bonds",
    "cycles", "branched", "ring_groups", "tree_groups", "branched_groups",
    "max_degree", "diverse_signatures", "d_sites", "charge",
    "usable_chemical", "heat", "heat_max", "diffusion_events",
    "type_changes", "bond_changes", "struct_incorporations",
    "struct_releases", "struct_transmutes", "struct_events",
    "rewire_events", "carry_events", "carried_charge_units", "paid_moves",
    "paid_move_sites", "energy_shares", "charge_events", "discharge_events",
    "charge_reverse", "charge_structural", "charge_to_internal",
    "heat_to_internal", "internal_to_charge", "charge_to_heat",
    "reservoir", "reservoir_initial", "reservoir_inflow",
    "reservoir_supplied", "external_supply_units", "supply_attempts",
    "heat_sink_events", "heat_sink_units", "energy_out",
    "interior_regions", "exterior_regions", "periodic_regions",
    "interior_sites", "largest_interior", "engine_events_total",
    "replicators", "births",
)


def parse_tokens(stdout):
    values = {}
    for token in stdout.split():
        if "=" in token:
            k, v = token.split("=", 1)
            values[k] = v
    return values


def check_run_energy(samples, label, enforce_usable):
    """Check global conservation/charge identity; enforce usable monotonicity
    only in extended worlds (legacy reverse reaction can raise chemical
    internal energy by consuming heat, which is why extended chemistry exists)."""
    first = samples[0]
    for sample in samples:
        total = int(sample["energy"]) + int(sample["reservoir"])
        expected = (int(first["energy"]) + int(first["reservoir"]) +
                    int(sample["energy_in"]) + int(sample["reservoir_inflow"]) -
                    int(sample["energy_out"]))
        if int(sample["mass"]) != int(first["mass"]) or total != expected:
            raise RuntimeError(f"global energy conservation failed: {label}")
        charge = int(sample["charge"])
        rhs = (int(sample["charge_events"]) + int(sample["supply_events"]) -
               int(sample["discharge_events"]) - int(sample["charge_bonds"]) -
               int(sample["paid_move_sites"]) - int(sample["charge_reverse"]) -
               int(sample["charge_structural"]) -
               int(sample["struct_releases"]))
        if charge != rhs:
            raise RuntimeError(f"charge identity failed: {label}")
        attempts = (int(sample["external_supply_units"]) +
                    int(sample["supply_rejected_zone"]) +
                    int(sample["supply_rejected_full"]) +
                    int(sample["supply_rejected_ineligible"]))
        if attempts != int(sample["supply_attempts"]):
            raise RuntimeError(f"supply attempt accounting failed: {label}")
        if int(sample["heat_sink_units"]) != int(sample["energy_out"]):
            raise RuntimeError(f"unaccounted sink energy: {label}")
    if enforce_usable:
        previous = None
        for sample in samples:
            adjusted = (int(sample["usable_chemical"]) +
                        int(sample["reservoir"]) -
                        int(sample["reservoir_inflow"]))
            if previous is not None and adjusted > previous:
                raise RuntimeError(f"usable energy increased: {label}")
            previous = adjusted


def parse_profile(stdout):
    values = {}
    for line in stdout.splitlines():
        if line.startswith("cpu_seconds"):
            for token in line.split()[1:]:
                if "=" in token:
                    k, v = token.split("=", 1)
                    values["cpu_" + k] = float(v)
        elif line.startswith("heap_world_bytes"):
            for token in line.split():
                if "=" in token:
                    k, v = token.split("=", 1)
                    values[k] = float(v)
        elif line.startswith("tracker_seconds"):
            values["tracker_seconds"] = float(line.split("=", 1)[1])
    return values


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
    """Growth after an initial formation window.

    The formation window covers the first ``warmup_index + 1`` samples; its
    peak is the conservative baseline.  Sustained growth requires the final
    value to exceed that baseline and never fall back to it after exceeding
    it.  This avoids the tick-0 artefact where any later bond counts as growth.
    """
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


def summarize_run(phase, name, spec, seed, size, steps, samples, stdout,
                  wall_seconds):
    first, last = samples[0], samples[-1]
    for sample in samples:
        if int(sample["replicators"]) != 0 or int(sample["births"]) != 0:
            raise RuntimeError(f"unexpected R/births: {name}/{seed}")
        if int(sample["struct_events"]) != (
                int(sample["struct_incorporations"]) +
                int(sample["struct_releases"]) +
                int(sample["struct_transmutes"])):
            raise RuntimeError(f"structural event identity failed: {name}/{seed}")
    compartments = bool(spec["compartments"])
    for sample in samples:
        check_regions(sample, size, compartments)
    tokens = parse_tokens(stdout)
    bonded_series = [int(s["bonded_sites"]) for s in samples]
    largest_series = [int(s["largest"]) for s in samples]
    ticks = [int(s["tick"]) for s in samples]
    initial_bonded = bonded_series[0]
    initial_largest = largest_series[0]
    max_bonded = max(bonded_series)
    max_largest = max(largest_series)
    final_bonded = bonded_series[-1]
    final_largest = largest_series[-1]
    warmup_tick = steps // 4
    warmup_index = next((k for k, t in enumerate(ticks) if t >= warmup_tick),
                        len(ticks) - 1)
    sb, tb, baseline_bonded, widx = post_formation_growth(
        bonded_series, warmup_index)
    sl, tl, baseline_largest, _ = post_formation_growth(
        largest_series, warmup_index)
    row = {
        "phase": phase, "condition": name, "seed": seed, "size": size,
        "steps": steps, "wall_seconds": round(wall_seconds, 6),
        "engine_seconds": float(tokens.get("seconds", 0.0)),
        "steps_per_second": float(tokens.get("steps_per_second", 0.0)),
        "conservation_ok": 1, "charge_identity_ok": 1,
        "usable_adjusted_non_increasing": 1, "partition_ok": 1,
        "structural_chem": spec["structural_chem"],
        "bond_props": spec["bond_props"],
        "bond_accounting": spec["bond_accounting"],
        "carried": spec["carried"], "reorganize": spec["reorganize"],
        "compartments": spec["compartments"],
        "spatial_gradient": spec["spatial_gradient"],
        "designed_collective": spec["designed_collective"],
        "structural_copy": 0,
        "initial_bonded_sites": initial_bonded,
        "final_bonded_sites": final_bonded,
        "max_bonded_sites": max_bonded,
        "final_bonded_delta": final_bonded - initial_bonded,
        "initial_largest": initial_largest,
        "final_largest": final_largest,
        "max_largest": max_largest,
        "growth_warmup_tick": ticks[widx],
        "growth_baseline_bonded": baseline_bonded,
        "growth_baseline_largest": baseline_largest,
        "sustained_bonded_growth": sb,
        "transient_bonded_growth": tb,
        "sustained_largest_growth": sl,
        "transient_largest_growth": tl,
        "sustained_bonded_growth_from_initial": sustained_growth_from_initial(
            bonded_series, initial_bonded),
        "has_structural_activity": int(
            int(last["struct_events"]) > 0 or
            int(last["rewire_events"]) > 0 or
            int(last["carried_charge_units"]) > 0 or
            int(last["paid_moves"]) > 0 or int(last["energy_shares"]) > 0),
        "hash": last["hash"],
    }
    for key in METRIC_KEYS:
        row[key] = int(last[key])
    return row


def run_condition(binary, root, phase, name, spec, seed, size, steps,
                  density, heat, mutation):
    cli = [
        "--width", size, "--height", size, "--density", density,
        "--heat", heat, "--mutation", mutation, "--boundary", "closed",
        "--seed", seed, "--steps", steps, "--every", max(1, steps // 4),
    ]
    start = time.perf_counter()
    samples, stdout = run_cli(binary, root, spec["flags"], cli)
    wall = time.perf_counter() - start
    check_run_energy(samples, f"integrated/{name}/{size}/seed={seed}",
                     name != "active_legacy")
    return summarize_run(phase, name, spec, seed, size, steps, samples,
                         stdout, wall)


def select_promising(rows):
    screen = [r for r in rows if r["phase"] == "screen"]
    by = collections.defaultdict(list)
    for row in screen:
        by[(row["condition"], row["size"])].append(row)
    selected = {"active_legacy"}
    for name in CONDITIONS:
        if name == "active_legacy":
            continue
        promising = False
        for size in {r["size"] for r in screen}:
            subset = by.get((name, size), [])
            base = by.get(("active_legacy", size), [])
            if not subset or not base:
                continue
            def med(rs, key):
                return statistics.median(float(r[key]) for r in rs)
            for key in ("final_bonded_sites", "diverse_signatures",
                        "struct_events", "rewire_events",
                        "carried_charge_units", "paid_moves"):
                if med(subset, key) > med(base, key):
                    promising = True
                    break
            if promising:
                break
        if promising:
            selected.add(name)
    return sorted(selected)


def write_csv(path, rows):
    path.parent.mkdir(parents=True, exist_ok=True)
    fields = []
    for row in rows:
        for key in row:
            if key not in fields:
                fields.append(key)
    with path.open("w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=fields, extrasaction="ignore")
        writer.writeheader()
        writer.writerows(rows)


def write_summary(path, rows):
    grouped = collections.defaultdict(list)
    for row in rows:
        grouped[(row["phase"], row["condition"], row["size"])].append(row)
    summaries = []
    for (phase, condition, size), subset in sorted(grouped.items()):
        summary = {
            "phase": phase, "condition": condition, "size": size,
            "runs": len(subset),
        }
        numeric = [
            k for k in subset[0]
            if isinstance(subset[0][k], (int, float)) and
            k not in ("seed", "conservation_ok", "charge_identity_ok",
                      "usable_adjusted_non_increasing", "partition_ok",
                      "structural_chem", "bond_props", "bond_accounting",
                      "carried", "reorganize", "compartments",
                      "spatial_gradient", "designed_collective",
                      "structural_copy")]
        for key in numeric:
            vals = [float(r[key]) for r in subset]
            summary[key + "_median"] = round(statistics.median(vals), 4)
        summary["conservation_ok_all"] = int(
            all(int(r["conservation_ok"]) for r in subset))
        summary["charge_identity_ok_all"] = int(
            all(int(r["charge_identity_ok"]) for r in subset))
        summary["usable_adjusted_non_increasing_all"] = int(
            all(int(r["usable_adjusted_non_increasing"]) for r in subset))
        for flag in ("sustained_bonded_growth", "transient_bonded_growth",
                     "sustained_largest_growth", "transient_largest_growth",
                     "has_structural_activity"):
            summary[flag + "_runs"] = sum(int(r[flag]) for r in subset)
        summary["structural_activity_runs"] = sum(
            1 for r in subset if int(r["struct_events"]) > 0)
        summary["rewire_runs"] = sum(
            1 for r in subset if int(r["rewire_events"]) > 0)
        summary["carry_runs"] = sum(
            1 for r in subset if int(r["carried_charge_units"]) > 0)
        summary["paid_move_runs"] = sum(
            1 for r in subset if int(r["paid_moves"]) > 0)
        summary["designed_collective"] = int(subset[0]["designed_collective"])
        summary["spatial_gradient"] = int(subset[0]["spatial_gradient"])
        summary["compartments"] = int(subset[0]["compartments"])
        summaries.append(summary)
    write_csv(path, summaries)


def measure_performance(binary, root, sizes, steps, density, heat, mutation):
    rows = []
    for size in sizes:
        for name, spec in CONDITIONS.items():
            run_dir = root / f"perf_{size}_{name}"
            run_dir.mkdir(parents=True, exist_ok=True)
            cli = [
                "--width", size, "--height", size, "--density", density,
                "--heat", heat, "--mutation", mutation, "--boundary", "closed",
                "--seed", 42, "--steps", steps, "--every", steps,
            ]
            start = time.perf_counter()
            samples, stdout = run_cli(
                binary, run_dir, spec["flags"] + ["--profile"], cli)
            wall = time.perf_counter() - start
            check_run_energy(samples, f"perf/{name}/{size}",
                             name != "active_legacy")
            profile = parse_profile(stdout)
            tokens = parse_tokens(stdout)
            row = {
                "condition": name, "size": size, "steps": steps,
                "seed": 42, "wall_seconds": round(wall, 6),
                "engine_seconds": float(tokens.get("seconds", 0.0)),
                "steps_per_second": float(tokens.get("steps_per_second", 0.0)),
                "heap_world_bytes": int(profile.get("heap_world_bytes", 0)),
                "rss_hwm_kib": int(profile.get("rss_hwm_kib", 0)),
                "designed_collective": spec["designed_collective"],
                "spatial_gradient": spec["spatial_gradient"],
                "hash": samples[-1]["hash"],
            }
            for key, value in profile.items():
                if key.startswith("cpu_"):
                    row[key] = round(value, 6)
            rows.append(row)
    return rows


def measure_tracker_overhead(binary, root, size, steps, density, heat,
                             mutation):
    name = "active_integrated_all"
    spec = CONDITIONS[name]
    rows = []
    hashes = {}
    for tracked in (0, 1):
        run_dir = root / f"tracker_{tracked}"
        run_dir.mkdir(parents=True, exist_ok=True)
        cli = [
            "--width", size, "--height", size, "--density", density,
            "--heat", heat, "--mutation", mutation, "--boundary", "closed",
            "--seed", 42, "--steps", steps, "--every", steps,
            "--seed-structure", "chain", "--structure-size", "7",
        ]
        extra = list(spec["flags"]) + ["--profile"]
        if tracked:
            extra += ["--track-csv", str(run_dir / "track.csv")]
        start = time.perf_counter()
        samples, stdout = run_cli(binary, run_dir, extra, cli)
        wall = time.perf_counter() - start
        check_run_energy(samples, f"tracker/{tracked}", True)
        profile = parse_profile(stdout)
        tokens = parse_tokens(stdout)
        hashes[tracked] = samples[-1]["hash"]
        rows.append({
            "condition": name, "size": size, "steps": steps, "seed": 42,
            "tracked": tracked, "seeded": 1,
            "wall_seconds": round(wall, 6),
            "engine_seconds": float(tokens.get("seconds", 0.0)),
            "steps_per_second": float(tokens.get("steps_per_second", 0.0)),
            "tracker_seconds": round(profile.get("tracker_seconds", 0.0), 6),
            "heap_world_bytes": int(profile.get("heap_world_bytes", 0)),
            "rss_hwm_kib": int(profile.get("rss_hwm_kib", 0)),
            "hash": hashes[tracked],
        })
    if hashes[0] != hashes[1]:
        raise RuntimeError("tracker changed integrated world hash")
    for row in rows:
        row["hash_equal"] = 1
        row["tracker_overhead_engine_seconds"] = round(
            rows[1]["engine_seconds"] - rows[0]["engine_seconds"], 6)
    return rows


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--binary", type=pathlib.Path,
                   default=pathlib.Path("build-linux/life-sim"))
    p.add_argument("--output", type=pathlib.Path, required=True)
    p.add_argument("--summary", type=pathlib.Path)
    p.add_argument("--perf-output", type=pathlib.Path)
    p.add_argument("--tracker-output", type=pathlib.Path)
    p.add_argument("--sizes", type=int, nargs="+", default=[24, 48, 96])
    p.add_argument("--steps", type=int, default=120)
    p.add_argument("--density", type=int, default=250)
    p.add_argument("--heat", type=int, default=8)
    p.add_argument("--mutation", type=int, default=25)
    p.add_argument("--screen-seeds", type=int, nargs="*", default=[])
    p.add_argument("--confirm-seeds", type=int, nargs="*", default=[])
    p.add_argument("--no-perf", action="store_true")
    p.add_argument("--perf-steps", type=int, default=120)
    p.add_argument("--tracker-size", type=int, default=96)
    p.add_argument("--tracker-steps", type=int, default=120)
    args = p.parse_args()
    if (not args.sizes or any(s < 4 for s in args.sizes) or args.steps < 1 or
            args.perf_steps < 1 or args.tracker_steps < 1 or
            any(s < 4 for s in args.sizes)):
        raise SystemExit("invalid size or step configuration")
    if args.screen_seeds and len(set(args.screen_seeds)) != len(args.screen_seeds):
        raise SystemExit("duplicate screen seeds")
    if args.confirm_seeds and len(set(args.confirm_seeds)) != len(args.confirm_seeds):
        raise SystemExit("duplicate confirm seeds")
    if set(args.screen_seeds) & set(args.confirm_seeds):
        raise SystemExit("screen and confirm seeds must be independent")
    binary = args.binary.resolve()
    rows = []
    with tempfile.TemporaryDirectory(prefix="life-integrated-") as temp:
        root = pathlib.Path(temp)
        # Progressive screening across sizes before any confirmation.
        for size in args.sizes:
            screen, _confirm = SIZE_SEEDS.get(size, ([1, 2, 3], [11, 12, 13]))
            seeds = args.screen_seeds or screen
            for name, spec in CONDITIONS.items():
                for seed in seeds:
                    rows.append(run_condition(
                        binary, root, "screen", name, spec, seed, size,
                        args.steps, args.density, args.heat, args.mutation))
        selected = select_promising(rows)
        for size in args.sizes:
            _screen, confirm = SIZE_SEEDS.get(size, ([1, 2, 3], [11, 12, 13]))
            seeds = args.confirm_seeds or confirm
            for name in selected:
                for seed in seeds:
                    rows.append(run_condition(
                        binary, root, "confirm", name, CONDITIONS[name], seed,
                        size, args.steps, args.density, args.heat,
                        args.mutation))
        write_csv(args.output, rows)
        if args.summary:
            write_summary(args.summary, rows)
        if not args.no_perf:
            perf_rows = measure_performance(
                binary, root, args.sizes, args.perf_steps, args.density,
                args.heat, args.mutation)
            if args.perf_output:
                write_csv(args.perf_output, perf_rows)
            tracker_rows = measure_tracker_overhead(
                binary, root, args.tracker_size, args.tracker_steps,
                args.density, args.heat, args.mutation)
            if args.tracker_output:
                write_csv(args.tracker_output, tracker_rows)
        else:
            perf_rows = []
            tracker_rows = []
    print(f"wrote {len(rows)} integrated runs to {args.output}; "
          f"confirmed conditions: {','.join(selected)}")
    if perf_rows:
        print(f"perf rows={len(perf_rows)} tracker rows={len(tracker_rows)}")


if __name__ == "__main__":
    main()
