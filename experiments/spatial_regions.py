#!/usr/bin/env python3
"""Controlled experiments for spatial regions, spatial energy and integration.

Three blocks share the real engine CLI and check invariants on every sample:

* regions: base/extended worlds with and without --compartments (and optional
  bond rewiring).  Reports open groups vs cycles, delimited interior/exterior
  regions, wall/permeable boundary edges, thermal retention split and how the
  geometric indicators change over the horizon.
* energy: extended closed control, open reservoir, spatial supply zones and
  accounted heat sinks.  Verifies global conservation including reservoir and
  energy_out, the charge identity, that usable chemical energy plus reservoir
  minus inflow never increases, and that heat_sink_units == energy_out.
* integrated: combinations of the compatible experimental mechanisms (with and
  without spatial environment or programmed structural copy).  Keeps the
  programmed copy separate from self-organisation observations.

Every run uses --check.  Results are descriptive snapshots for the selected
seeds/horizons, not evidence of life, adaptation or global compartmentalisation.
"""
import argparse
import collections
import csv
import pathlib
import statistics
import subprocess
import tempfile

REGION_METRICS = (
    "groups", "cycles", "ring_groups", "branched_groups", "bonded_sites",
    "boundary_edges", "wall_blocked_edges", "permeable_boundary_edges",
    "interior_regions", "exterior_regions", "interior_sites", "exterior_sites",
    "periodic_regions", "periodic_sites", "interior_heat", "exterior_heat",
    "periodic_heat", "largest_interior", "diffusion_events",
    "heat_max", "diverse_signatures", "type_changes", "bond_changes",
    "usable_chemical", "charge", "engine_events_total",
)
ENERGY_METRICS = (
    "reservoir", "reservoir_initial", "reservoir_inflow", "reservoir_supplied",
    "external_inflow_units", "external_supply_units", "supply_events",
    "heat_sink_events", "heat_sink_units", "energy_out", "charge",
    "usable_chemical", "heat", "heat_max", "d_sites", "groups", "largest",
    "bonded_sites", "bonds", "cycles", "branched", "diverse_signatures",
    "interior_regions", "interior_sites", "largest_interior",
    "periodic_regions", "periodic_sites", "periodic_heat",
    "supply_attempts", "supply_rejected_zone", "supply_rejected_full",
    "supply_rejected_ineligible", "supply_rejected_bonded", "struct_incorporations", "struct_releases",
    "struct_transmutes", "struct_events",
    "type_changes", "bond_changes", "engine_events_total",
)
INTEGRATED_METRICS = (
    "mass", "bonds", "groups", "largest", "bonded_sites", "cycles", "branched",
    "diverse_signatures", "d_sites", "charge", "usable_chemical", "heat",
    "heat_max", "boundary_edges", "wall_blocked_edges", "permeable_boundary_edges",
    "interior_regions", "exterior_regions", "interior_sites", "exterior_sites",
    "interior_heat", "exterior_heat", "periodic_heat", "periodic_regions",
    "periodic_sites", "largest_interior", "diffusion_events",
    "reservoir", "reservoir_inflow", "reservoir_supplied", "supply_events",
    "supply_attempts", "supply_rejected_zone", "supply_rejected_full",
    "supply_rejected_ineligible", "supply_rejected_bonded", "struct_incorporations", "struct_releases",
    "struct_transmutes", "struct_events",
    "heat_sink_events", "heat_sink_units", "energy_out", "structural_copies",
    "rewire_events", "carry_events", "paid_moves", "paid_move_sites",
    "type_changes", "bond_changes", "engine_events_total", "replicators", "births",
)

# Shared mechanism set for the integrated experimental universe.  Structural
# copying is intentionally absent from the core condition.
INTEGRATED_CORE = [
    "--extended", "--carried", "--collective", "--reorganize", "--compartments",
    "--open-energy", "--spatial-energy", "--supply-mode", "constant",
    "--reservoir", "300", "--supply-rate", "1", "--supply-xfer", "4",
    "--supply-zone", "left", "--sink-zone", "right", "--sink-rate", "1",
]
INTEGRATED_CLOSED = [
    "--extended", "--carried", "--collective", "--reorganize", "--compartments",
]
INTEGRATED_UNIFORM = [
    "--extended", "--carried", "--collective", "--reorganize", "--compartments",
    "--open-energy", "--supply-mode", "constant", "--reservoir", "300",
    "--supply-rate", "1", "--supply-xfer", "4",
]

REGION_CONDITIONS = (
    ("base_permeable", []),
    ("base_walls", ["--compartments"]),
    ("extended_permeable", ["--extended"]),
    ("extended_walls", ["--extended", "--compartments"]),
    ("extended_rewire_walls", ["--extended", "--reorganize", "--compartments"]),
)
ENERGY_CONDITIONS = (
    ("closed_extended", ["--extended"]),
    ("open_uniform", ["--extended", "--open-energy", "--reservoir", "200",
                      "--supply-xfer", "4"]),
    ("spatial_uniform_no_sink", ["--spatial-energy", "--reservoir", "200",
                                 "--supply-xfer", "4"]),
    ("spatial_left_no_sink", ["--spatial-energy", "--reservoir", "200",
                              "--supply-xfer", "4", "--supply-zone", "left"]),
    ("spatial_left_sink_right", ["--spatial-energy", "--reservoir", "200",
                                 "--supply-xfer", "4", "--supply-zone", "left",
                                 "--sink-zone", "right", "--sink-rate", "2"]),
    ("spatial_center_sink_border", ["--spatial-energy", "--reservoir", "200",
                                    "--supply-xfer", "4", "--supply-zone", "center",
                                    "--sink-zone", "border", "--sink-rate", "2"]),
)
# Equal-supplied-energy spatial controls: a small finite reservoir (60 units)
# exhausted by every condition, so the total usable energy delivered is equal
# even when zones differ or random sampling rejects out-of-zone attempts.
SUPPLY_STOCK = "60"
SUPPLY_CONTROLS = (
    ("supply_random_all", ["--spatial-energy", "--reservoir", SUPPLY_STOCK,
                           "--supply-xfer", "16", "--supply-zone", "all"]),
    ("supply_targeted_all", ["--spatial-energy", "--supply-targeted",
                             "--reservoir", SUPPLY_STOCK, "--supply-xfer", "16",
                             "--supply-zone", "all"]),
    ("supply_random_left", ["--spatial-energy", "--reservoir", SUPPLY_STOCK,
                            "--supply-xfer", "16", "--supply-zone", "left"]),
    ("supply_targeted_left", ["--spatial-energy", "--supply-targeted",
                              "--reservoir", SUPPLY_STOCK, "--supply-xfer", "16",
                              "--supply-zone", "left"]),
    ("supply_random_center", ["--spatial-energy", "--reservoir", SUPPLY_STOCK,
                              "--supply-xfer", "16", "--supply-zone", "center"]),
    ("supply_targeted_center", ["--spatial-energy", "--supply-targeted",
                                "--reservoir", SUPPLY_STOCK, "--supply-xfer", "16",
                                "--supply-zone", "center"]),
    ("supply_targeted_border", ["--spatial-energy", "--supply-targeted",
                                "--reservoir", SUPPLY_STOCK, "--supply-xfer", "16",
                                "--supply-zone", "border"]),
    ("supply_random_left_sink_right", ["--spatial-energy", "--reservoir", SUPPLY_STOCK,
                                       "--supply-xfer", "16", "--supply-zone", "left",
                                       "--sink-zone", "right", "--sink-rate", "2"]),
    ("supply_targeted_left_sink_right", ["--spatial-energy", "--supply-targeted",
                                         "--reservoir", SUPPLY_STOCK, "--supply-xfer", "16",
                                         "--supply-zone", "left",
                                         "--sink-zone", "right", "--sink-rate", "2"]),
)
FROZEN = ["--no-transport", "--no-diffusion", "--no-reactions", "--no-bonds"]
PERIODIC_CONDITIONS = (
    ("periodic_chain_compartments",
     ["--seed-structure", "chain", "--structure-size", "7", "--compartments"] + FROZEN),
    ("periodic_ring_compartments",
     ["--seed-structure", "ring", "--structure-size", "7", "--compartments"] + FROZEN),
    ("periodic_ring_permeable",
     ["--seed-structure", "ring", "--structure-size", "7"] + FROZEN),
)
INTEGRATED_CONDITIONS = (
    ("integrated_core", INTEGRATED_CORE),
    ("integrated_closed_mechanisms", INTEGRATED_CLOSED),
    ("integrated_uniform_supply", INTEGRATED_UNIFORM),
    ("integrated_plus_copy", INTEGRATED_CORE + ["--structural-copy"]),
    ("integrated_structural_chem", INTEGRATED_CORE +
     ["--structural-chem", "--supply-targeted"]),
)


def run_cli(binary, root, extra, args):
    metrics = root / "metrics.csv"
    if metrics.exists():
        metrics.unlink()
    cmd = [str(binary), "--headless", *map(str, args), "--check",
           "--csv", str(metrics), *extra]
    completed = subprocess.run(cmd, check=True, capture_output=True, text=True)
    if "balanced=yes" not in completed.stdout:
        raise RuntimeError(completed.stdout + completed.stderr)
    with metrics.open(newline="") as f:
        samples = list(csv.DictReader(f))
    if len(samples) < 2:
        raise RuntimeError(f"expected initial and final samples: {cmd}")
    return samples, completed.stdout


def check_energy(samples, label):
    first = samples[0]
    for sample in samples:
        total = int(sample["energy"]) + int(sample["reservoir"])
        expected = (int(first["energy"]) + int(first["reservoir"])
                    + int(sample["energy_in"]) + int(sample["reservoir_inflow"])
                    - int(sample["energy_out"]))
        if int(sample["mass"]) != int(first["mass"]) or total != expected:
            raise RuntimeError(f"global energy conservation failed: {label}")
        charge = int(sample["charge"])
        rhs = (int(sample["charge_events"]) + int(sample["supply_events"])
               - int(sample["discharge_events"]) - int(sample["charge_bonds"])
               - int(sample["paid_move_sites"]) - int(sample["charge_reverse"])
               - int(sample["charge_structural"])
               - int(sample["struct_releases"]))
        if charge != rhs:
            raise RuntimeError(f"charge identity failed: {label}")
        adjusted = (int(sample["usable_chemical"]) + int(sample["reservoir"])
                    - int(sample["reservoir_inflow"]))
        if "previous_adjusted" in sample:
            pass
    previous = None
    for sample in samples:
        adjusted = (int(sample["usable_chemical"]) + int(sample["reservoir"])
                    - int(sample["reservoir_inflow"]))
        if previous is not None and adjusted > previous:
            raise RuntimeError(f"usable energy increased: {label}")
        previous = adjusted
        if int(sample["heat_sink_units"]) != int(sample["energy_out"]):
            raise RuntimeError(f"unaccounted sink energy: {label}")
        attempts = (int(sample["external_supply_units"]) +
                    int(sample["supply_rejected_zone"]) +
                    int(sample["supply_rejected_full"]) +
                    int(sample["supply_rejected_ineligible"]) +
                    int(sample.get("supply_rejected_bonded", 0)))
        if attempts != int(sample["supply_attempts"]):
            raise RuntimeError(f"supply attempt accounting failed: {label}")


def check_regions(sample, size, compartments):
    total = (int(sample["interior_sites"]) + int(sample["exterior_sites"]) +
             int(sample["periodic_sites"]) + int(sample["bonded_sites"]))
    if compartments:
        if int(sample["wall_blocked_edges"]) != int(sample["boundary_edges"]):
            raise RuntimeError("compartment wall edge mismatch")
        if int(sample["permeable_boundary_edges"]) != 0:
            raise RuntimeError("permeable boundary edges under compartments")
        if total != size * size:
            raise RuntimeError(f"region partition mismatch: {total} != {size * size}")
    else:
        if int(sample["interior_regions"]) != 0:
            raise RuntimeError("interior regions without compartments")
        if (int(sample["exterior_sites"]) + int(sample["periodic_sites"])
                != size * size):
            raise RuntimeError("exterior without compartments must cover the world")
        if int(sample["wall_blocked_edges"]) != 0:
            raise RuntimeError("walls without compartments")


def region_summary(samples, key, compartments):
    values = []
    for sample in samples:
        check_regions(sample, int(sample["__size"]), compartments)
    for sample in samples:
        wp = int(sample["wall_blocked_edges"]) + int(sample["permeable_boundary_edges"])
        values.append(int(sample["permeable_boundary_edges"]) / wp if wp else 1.0)
    n = len(samples)
    return {
        "samples": n,
        "interior_samples": sum(1 for s in samples if int(s["interior_regions"]) > 0),
        "max_interior_regions": max(int(s["interior_regions"]) for s in samples),
        "max_periodic_regions": max(int(s["periodic_regions"]) for s in samples),
        "last_periodic_regions": int(samples[-1]["periodic_regions"]),
        "last_periodic_sites": int(samples[-1]["periodic_sites"]),
        "last_interior_sites": int(samples[-1]["interior_sites"]),
        "last_exterior_sites": int(samples[-1]["exterior_sites"]),
        "max_largest_interior": max(int(s["largest_interior"]) for s in samples),
        "mean_interior_sites": round(statistics.mean(int(s["interior_sites"]) for s in samples), 2),
        "mean_interior_heat": round(statistics.mean(int(s["interior_heat"]) for s in samples), 2),
        "last_interior_heat": int(samples[-1]["interior_heat"]),
        "last_exterior_heat": int(samples[-1]["exterior_heat"]),
        "mean_permeability": round(statistics.mean(values), 4),
        "last_permeability": round(values[-1], 4),
        "last_wall_blocked_edges": int(samples[-1]["wall_blocked_edges"]),
        "last_permeable_edges": int(samples[-1]["permeable_boundary_edges"]),
        "groups_first": int(samples[0]["groups"]),
        "groups_last": int(samples[-1]["groups"]),
        "cycles_first": int(samples[0]["cycles"]),
        "cycles_last": int(samples[-1]["cycles"]),
        "bonded_first": int(samples[0]["bonded_sites"]),
        "bonded_last": int(samples[-1]["bonded_sites"]),
        "largest_group_last": int(samples[-1]["largest"]),
        "pairs_last": int(samples[-1]["groups_size2"]),
        "ring_groups_last": int(samples[-1]["ring_groups"]),
        "branched_groups_last": int(samples[-1]["branched_groups"]),
        "signatures_last": int(samples[-1]["diverse_signatures"]),
    }


def parser():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--binary", type=pathlib.Path,
                   default=pathlib.Path("build-linux/life-sim"))
    p.add_argument("--output", type=pathlib.Path, required=True)
    p.add_argument("--summary", type=pathlib.Path)
    p.add_argument("--perf-output", type=pathlib.Path)
    p.add_argument("--seeds", type=int, nargs="+", default=[1, 2, 3, 4, 5])
    p.add_argument("--region-size", type=int, default=32)
    p.add_argument("--region-steps", type=int, default=120)
    p.add_argument("--energy-size", type=int, default=32)
    p.add_argument("--energy-steps", type=int, default=120)
    p.add_argument("--integrated-size", type=int, default=64)
    p.add_argument("--integrated-steps", type=int, default=180)
    p.add_argument("--density", type=int, default=450)
    p.add_argument("--heat", type=int, default=12)
    p.add_argument("--energy-heat", type=int, default=30)
    p.add_argument("--no-perf", action="store_true")
    return p


def main():
    args = parser().parse_args()
    if (args.region_size < 3 or args.energy_size < 3 or args.integrated_size < 3 or
            args.region_steps < 1 or args.energy_steps < 1 or args.integrated_steps < 1 or
            not 0 <= args.density <= 1000 or len(set(args.seeds)) != len(args.seeds)):
        raise SystemExit("invalid size, steps, density or seeds")
    binary = args.binary.resolve()
    rows = []
    with tempfile.TemporaryDirectory(prefix="life-spatial-") as temp:
        root = pathlib.Path(temp)

        for condition, extra in REGION_CONDITIONS:
            compartments = "--compartments" in extra
            for seed in args.seeds:
                samples, _ = run_cli(binary, root, extra, [
                    "--width", args.region_size, "--height", args.region_size,
                    "--density", args.density, "--heat", args.heat,
                    "--mutation", 25, "--boundary", "closed", "--seed", seed,
                    "--steps", args.region_steps, "--every", 20,
                ])
                for sample in samples:
                    sample["__size"] = args.region_size
                summary = region_summary(samples, None, compartments)
                last = samples[-1]
                row = {
                    "experiment": "regions", "condition": condition,
                    "seed": seed, "size": args.region_size,
                    "steps": args.region_steps, "heat": args.heat,
                    "density": args.density, "compartments": int(compartments),
                    "conservation_ok": 1, "hash": last["hash"],
                    "interior_sites_last": int(last["interior_sites"]),
                    "exterior_sites_last": int(last["exterior_sites"]),
                    "interior_heat_last": int(last["interior_heat"]),
                    "exterior_heat_last": int(last["exterior_heat"]),
                    "largest_interior_last": int(last["largest_interior"]),
                    "interior_regions_last": int(last["interior_regions"]),
                    "exterior_regions_last": int(last["exterior_regions"]),
                }
                for key in REGION_METRICS:
                    row[key] = int(last[key])
                row.update({k: v for k, v in summary.items() if not k.startswith("last_")})
                rows.append(row)

        # Periodic topology controls on a 24x24 torus: open chain vs closed
        # ring, with/without compartments.  The torus outside stays periodic.
        for condition, extra in PERIODIC_CONDITIONS:
            compartments = "--compartments" in extra
            for seed in args.seeds:
                samples, _ = run_cli(binary, root, extra, [
                    "--width", 24, "--height", 24, "--density", 0, "--heat", 0,
                    "--mutation", 0, "--boundary", "periodic", "--seed", seed,
                    "--steps", 20, "--every", 10,
                ])
                for sample in samples:
                    check_regions(sample, 24, compartments)
                last = samples[-1]
                if condition == "periodic_ring_compartments":
                    if (int(last["periodic_regions"]) != 1 or
                            int(last["interior_regions"]) != 1 or
                            int(last["exterior_regions"]) != 0):
                        raise RuntimeError(f"periodic ring topology failed: {condition}")
                elif condition == "periodic_ring_permeable":
                    if (int(last["periodic_regions"]) != 1 or
                            int(last["interior_regions"]) != 0 or
                            int(last["exterior_regions"]) != 0):
                        raise RuntimeError(f"permeable periodic ring failed: {condition}")
                else:
                    if (int(last["periodic_regions"]) != 1 or
                            int(last["interior_regions"]) != 0 or
                            int(last["exterior_regions"]) != 0):
                        raise RuntimeError(f"periodic chain topology failed: {condition}")
                row = {
                    "experiment": "periodic_topology", "condition": condition,
                    "seed": seed, "size": 24, "steps": 20, "heat": 0,
                    "density": 0, "compartments": int(compartments),
                    "conservation_ok": 1, "hash": last["hash"],
                }
                for key in REGION_METRICS:
                    row[key] = int(last[key])
                row.update({
                    "periodic_regions_last": int(last["periodic_regions"]),
                    "periodic_sites_last": int(last["periodic_sites"]),
                    "interior_regions_last": int(last["interior_regions"]),
                    "exterior_regions_last": int(last["exterior_regions"]),
                    "interior_sites_last": int(last["interior_sites"]),
                    "exterior_sites_last": int(last["exterior_sites"]),
                    "interior_heat_last": int(last["interior_heat"]),
                    "exterior_heat_last": int(last["exterior_heat"]),
                    "largest_interior_last": int(last["largest_interior"]),
                })
                rows.append(row)

        for condition, extra in ENERGY_CONDITIONS:
            for seed in args.seeds:
                samples, _ = run_cli(binary, root, extra, [
                    "--width", args.energy_size, "--height", args.energy_size,
                    "--density", args.density, "--heat", args.energy_heat,
                    "--mutation", 25, "--boundary", "closed", "--seed", seed,
                    "--steps", args.energy_steps,
                    "--every", max(1, args.energy_steps // 4),
                ])
                check_energy(samples, f"energy/{condition}/seed={seed}")
                first, last = samples[0], samples[-1]
                row = {
                    "experiment": "energy", "condition": condition,
                    "seed": seed, "size": args.energy_size,
                    "steps": args.energy_steps, "heat": args.energy_heat,
                    "density": args.density, "compartments": int("--compartments" in extra),
                    "spatial": int(any(x in extra for x in ("--spatial-energy", "--supply-zone", "--sink-zone", "--sink-rate"))),
                    "conservation_ok": 1, "charge_identity_ok": 1,
                    "usable_adjusted_non_increasing": 1,
                    "initial_reservoir": int(first["reservoir"]),
                    "min_reservoir": min(int(s["reservoir"]) for s in samples),
                    "supplied_fraction": round(
                        int(last["reservoir_supplied"]) / int(first["reservoir"]), 4)
                        if int(first["reservoir"]) > 0 else 0.0,
                    "sink_units_total": int(last["heat_sink_units"]),
                    "hash": last["hash"],
                }
                for key in ENERGY_METRICS:
                    row[key] = int(last[key])
                rows.append(row)

        for condition, extra in SUPPLY_CONTROLS:
            for seed in args.seeds:
                samples, _ = run_cli(binary, root, extra, [
                    "--width", args.energy_size, "--height", args.energy_size,
                    "--density", args.density, "--heat", args.energy_heat,
                    "--mutation", 25, "--boundary", "closed", "--seed", seed,
                    "--steps", 120, "--every", 30,
                ])
                check_energy(samples, f"supply/{condition}/seed={seed}")
                for sample in samples:
                    check_regions(sample, args.energy_size, False)
                first, last = samples[0], samples[-1]
                if int(last["reservoir_supplied"]) != int(first["reservoir"]):
                    raise RuntimeError(
                        f"equal-supply control not exhausted: {condition} "
                        f"{last['reservoir_supplied']}/{first['reservoir']}")
                row = {
                    "experiment": "supply_controls", "condition": condition,
                    "seed": seed, "size": args.energy_size, "steps": 120,
                    "heat": args.energy_heat, "density": args.density,
                    "compartments": 0, "spatial": 1,
                    "conservation_ok": 1, "charge_identity_ok": 1,
                    "usable_adjusted_non_increasing": 1,
                    "equal_supplied_units": int(last["reservoir_supplied"]),
                    "attempts_per_supplied": round(
                        int(last["supply_attempts"]) /
                        max(1, int(last["reservoir_supplied"])), 4),
                    "supplied_per_attempt": round(
                        int(last["reservoir_supplied"]) /
                        max(1, int(last["supply_attempts"])), 4),
                    "hash": last["hash"],
                }
                for key in ENERGY_METRICS:
                    row[key] = int(last[key])
                rows.append(row)

        integrated_base = [
            "--width", args.integrated_size, "--height", args.integrated_size,
            "--density", args.density, "--heat", args.heat,
            "--mutation", 25, "--boundary", "closed",
        ]
        for condition, extra in INTEGRATED_CONDITIONS:
            for seed in args.seeds:
                samples, _ = run_cli(binary, root, extra, [
                    *integrated_base, "--seed", seed,
                    "--steps", args.integrated_steps,
                    "--every", max(1, args.integrated_steps // 4),
                ])
                check_energy(samples, f"integrated/{condition}/seed={seed}")
                for sample in samples:
                    check_regions(sample, args.integrated_size, "--compartments" in extra)
                first, last = samples[0], samples[-1]
                for sample in samples:
                    if int(sample["replicators"]) != 0 or int(sample["births"]) != 0:
                        raise RuntimeError(f"unexpected R/births in dispersed run: {condition}")
                row = {
                    "experiment": "integrated", "condition": condition,
                    "seed": seed, "size": args.integrated_size,
                    "steps": args.integrated_steps, "heat": args.heat,
                    "density": args.density, "compartments": int("--compartments" in extra),
                    "spatial": int("--spatial-energy" in extra),
                    "structural_copy": int("--structural-copy" in extra),
                    "structural_chem": int("--structural-chem" in extra),
                    "supply_targeted": int("--supply-targeted" in extra),
                    "conservation_ok": 1, "charge_identity_ok": 1,
                    "usable_adjusted_non_increasing": 1,
                    "initial_reservoir": int(first["reservoir"]),
                    "min_reservoir": min(int(s["reservoir"]) for s in samples),
                    "interior_samples": sum(1 for s in samples if int(s["interior_regions"]) > 0),
                    "max_largest_interior": max(int(s["largest_interior"]) for s in samples),
                    "hash": last["hash"],
                }
                for key in INTEGRATED_METRICS:
                    row[key] = int(last[key])
                rows.append(row)

        perf_rows = []
        if not args.no_perf:
            perf_specs = (
                ("integrated_closed_mechanisms", INTEGRATED_CLOSED),
                ("integrated_core", INTEGRATED_CORE),
                ("integrated_plus_copy", INTEGRATED_CORE + ["--structural-copy"]),
                ("integrated_structural_chem", INTEGRATED_CORE +
                 ["--structural-chem", "--supply-targeted"]),
            )
            for condition, extra in perf_specs:
                _, stdout = run_cli(binary, root, extra, [
                    "--width", 128, "--height", 128, "--density", args.density,
                    "--heat", args.heat, "--seed", 42, "--steps", 100,
                    "--every", 100, "--profile",
                ])
                values = dict(part.split("=", 1) for part in stdout.split()
                              if "=" in part and not part.startswith("cpu_seconds"))
                cpu = {}
                line = next((l for l in stdout.splitlines() if l.startswith("cpu_seconds")), "")
                for token in line.split()[1:]:
                    if "=" in token:
                        k, v = token.split("=", 1)
                        cpu[k] = float(v)
                perf_rows.append({
                    "condition": condition,
                    "seconds": float(values.get("seconds", "0")),
                    "steps_per_second": float(values.get("steps_per_second", "0")),
                    "transport": cpu.get("transport", 0.0),
                    "diffusion": cpu.get("diffusion", 0.0),
                    "chemistry": cpu.get("chemistry", 0.0),
                    "bonds": cpu.get("bonds", 0.0),
                    "extended": cpu.get("extended", 0.0),
                    "reorganization": cpu.get("reorganization", 0.0),
                    "collective": cpu.get("collective", 0.0),
                    "structural_copy": cpu.get("structural_copy", 0.0),
                    "external": cpu.get("external", 0.0),
                    "spatial": cpu.get("spatial", 0.0),
                    "structural_chem": cpu.get("structural_chem", 0.0),
                    "hash": values.get("hash", ""),
                })
            if args.perf_output:
                args.perf_output.parent.mkdir(parents=True, exist_ok=True)
                with args.perf_output.open("w", newline="") as f:
                    writer = csv.DictWriter(f, list(perf_rows[0]))
                    writer.writeheader()
                    writer.writerows(perf_rows)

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
            grouped[(row["experiment"], row["condition"])].append(row)
        summaries = []
        for (exp, cond), subset in grouped.items():
            summary = {"experiment": exp, "condition": cond, "runs": len(subset)}
            numeric = [k for k in subset[0]
                       if k not in ("experiment", "condition", "seed", "hash",
                                    "conservation_ok", "charge_identity_ok",
                                    "usable_adjusted_non_increasing")]
            for key in numeric:
                vals = [float(r[key]) for r in subset if r.get(key, "") != ""]
                if vals:
                    summary[key + "_median"] = round(statistics.median(vals), 4)
            summary["conservation_ok_all"] = int(all(int(r["conservation_ok"]) for r in subset))
            if "charge_identity_ok" in subset[0]:
                summary["charge_identity_ok_all"] = int(
                    all(int(r["charge_identity_ok"]) for r in subset))
                summary["usable_adjusted_non_increasing_all"] = int(
                    all(int(r["usable_adjusted_non_increasing"]) for r in subset))
            if exp == "regions":
                summary["runs_with_interior"] = sum(
                    1 for r in subset if int(r["interior_regions_last"]) > 0)
            if exp == "integrated" and "structural_copy" in subset[0]:
                summary["runs_with_structural_copies"] = sum(
                    1 for r in subset if int(r["structural_copies"]) > 0)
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
    print(f"wrote {len(rows)} runs to {args.output}")
    if perf_rows:
        print(f"perf rows={len(perf_rows)}")


if __name__ == "__main__":
    main()
