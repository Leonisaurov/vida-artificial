#!/usr/bin/env python3
"""Open usable-energy reservoirs and thermal compartments experiments.

Energy runs compare a closed extended world (control) against:
- finite: a finite external reservoir (200 units, no inflow) that depletes;
- constant: constant inflow of 2 units/tick into a small reservoir;
- variable: 4 units/tick on alternating 25-tick on/off blocks.

Every run checks, on every sample, mass conservation, global conservation
including the reservoir and the usable-charge identity. Open worlds must keep
(usable chemical energy + reservoir - cumulative inflow) non-increasing:
supply only moves usable energy from the reservoir to charge, and dispersed
heat is never converted back into usable energy.

Boundary runs compare the same extended closed worlds without and with
--compartments (bonded groups are thermal walls). The controlled prototype in
experiments/prototype_compartments.py justifies the local rule; these runs
measure its effect in the full engine (accepted diffusion events, heat peak,
structure and active changes). Performance runs record wall time and phase
profile for closed/open/compartments on a larger 128x128 world.

Results are descriptive and do not imply life, evolution or adaptation.
"""
import argparse
import collections
import csv
import pathlib
import statistics
import subprocess
import tempfile

ENERGY_CONDITIONS = (
    ("closed_extended", ["--extended"]),
    ("finite", ["--open-energy", "--reservoir", "200", "--supply-xfer", "4"]),
    ("constant", ["--extended", "--supply-mode", "constant", "--reservoir", "20",
                  "--supply-rate", "2", "--supply-xfer", "4"]),
    ("variable", ["--extended", "--supply-mode", "variable", "--reservoir", "20",
                  "--supply-rate", "4", "--supply-period", "25", "--supply-xfer", "4"]),
)
BOUNDARY_CONDITIONS = (
    ("no_compartments", []),
    ("compartments", ["--compartments"]),
)
ENERGY_METRICS = (
    "reservoir", "reservoir_initial", "reservoir_inflow", "reservoir_supplied",
    "external_inflow_units", "external_supply_units", "supply_events",
    "charge", "usable_chemical", "heat", "d_sites", "groups", "largest",
    "bonded_sites", "bonds", "cycles", "branched", "diverse_signatures",
    "charge_events", "discharge_events", "charge_bonds", "paid_move_sites",
    "charge_reverse", "charge_structural", "type_changes", "bond_changes",
    "engine_events_total",
)
BOUNDARY_METRICS = (
    "boundary_edges", "diffusion_events", "heat_max", "heat", "groups",
    "largest", "bonded_sites", "bonds", "cycles", "branched",
    "diverse_signatures", "type_changes", "bond_changes", "usable_chemical",
)


def median(subset, key):
    return statistics.median(int(r[key]) for r in subset)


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
        raise RuntimeError(f"expected at least initial and final samples: {cmd}")
    return samples, completed.stdout


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=pathlib.Path,
                        default=pathlib.Path("build-linux/life-sim"))
    parser.add_argument("--output", type=pathlib.Path, required=True)
    parser.add_argument("--summary", type=pathlib.Path)
    parser.add_argument("--perf-output", type=pathlib.Path)
    parser.add_argument("--seeds", type=int, nargs="+", default=list(range(1, 11)))
    parser.add_argument("--boundary-seeds", type=int, nargs="+", default=[1, 2, 3, 4, 5])
    parser.add_argument("--steps", type=int, default=200)
    parser.add_argument("--size", type=int, default=48)
    parser.add_argument("--density", type=int, default=450)
    parser.add_argument("--heat", type=int, default=12)
    parser.add_argument("--mutation", type=int, default=25)
    parser.add_argument("--boundary-heat", type=int, default=30)
    parser.add_argument("--boundary-steps", type=int, default=150)
    parser.add_argument("--no-perf", action="store_true")
    args = parser.parse_args()
    if (args.steps < 1 or args.size < 3 or not (0 <= args.density <= 1000)
            or not (0 <= args.heat <= 1000000)
            or not (0 <= args.mutation <= 1000)
            or len(set(args.seeds)) != len(args.seeds)
            or len(set(args.boundary_seeds)) != len(args.boundary_seeds)):
        parser.error("invalid steps, size, density, heat, mutation or seeds")
    binary = args.binary.resolve()
    rows = []
    with tempfile.TemporaryDirectory(prefix="life-reservoirs-") as temp:
        root = pathlib.Path(temp)
        for condition, extra in ENERGY_CONDITIONS:
            for seed in args.seeds:
                samples, _ = run_cli(binary, root, extra, [
                    "--width", args.size, "--height", args.size,
                    "--density", args.density, "--heat", args.heat,
                    "--mutation", args.mutation, "--boundary", "closed",
                    "--seed", seed, "--steps", args.steps,
                    "--every", max(1, args.steps // 4),
                ])
                first = samples[0]
                conservation_ok = True
                charge_identity_ok = True
                usable_ok = True
                previous_adjusted = None
                for sample in samples:
                    total = int(sample["energy"]) + int(sample["reservoir"])
                    expected = (int(first["energy"]) + int(first["reservoir"])
                                + int(sample["energy_in"])
                                + int(sample["reservoir_inflow"])
                                - int(sample["energy_out"]))
                    if int(sample["mass"]) != int(first["mass"]) or total != expected:
                        conservation_ok = False
                    charge = int(sample["charge"])
                    rhs = (int(sample["charge_events"]) + int(sample["supply_events"])
                           - int(sample["discharge_events"])
                           - int(sample["charge_bonds"])
                           - int(sample["paid_move_sites"])
                           - int(sample["charge_reverse"])
                           - int(sample["charge_structural"]))
                    if charge != rhs:
                        charge_identity_ok = False
                    adjusted = (int(sample["usable_chemical"])
                                + int(sample["reservoir"])
                                - int(sample["reservoir_inflow"]))
                    if previous_adjusted is not None and adjusted > previous_adjusted:
                        usable_ok = False
                    previous_adjusted = adjusted
                if not conservation_ok:
                    raise RuntimeError(f"global energy conservation failed: {condition} seed={seed}")
                if not charge_identity_ok:
                    raise RuntimeError(f"charge identity failed: {condition} seed={seed}")
                if not usable_ok:
                    raise RuntimeError(f"usable energy increased: {condition} seed={seed}")
                last = samples[-1]
                row = {
                    "experiment": "energy", "condition": condition,
                    "seed": seed, "steps": args.steps, "size": args.size,
                    "density": args.density, "heat": args.heat,
                    "boundary": "closed", "reservoir_mode": condition,
                    "conservation_ok": int(conservation_ok),
                    "charge_identity_ok": int(charge_identity_ok),
                    "usable_adjusted_non_increasing": int(usable_ok),
                    "initial_reservoir": int(first["reservoir"]),
                    "min_reservoir": min(int(s["reservoir"]) for s in samples),
                    "supplied_fraction": round(
                        int(last["reservoir_supplied"]) / int(first["reservoir"]), 4)
                        if int(first["reservoir"]) > 0 else 0.0,
                    "hash": last["hash"],
                }
                for key in ENERGY_METRICS:
                    row[key] = int(last[key])
                rows.append(row)

        for condition, extra in BOUNDARY_CONDITIONS:
            for seed in args.boundary_seeds:
                samples, _ = run_cli(binary, root, ["--extended", *extra], [
                    "--width", args.size, "--height", args.size,
                    "--density", args.density, "--heat", args.boundary_heat,
                    "--mutation", args.mutation, "--boundary", "closed",
                    "--seed", seed, "--steps", args.boundary_steps,
                    "--every", max(1, args.boundary_steps // 3),
                ])
                first = samples[0]
                conservation_ok = True
                for sample in samples:
                    total = int(sample["energy"]) + int(sample["reservoir"])
                    expected = (int(first["energy"]) + int(first["reservoir"])
                                + int(sample["energy_in"]) + int(sample["reservoir_inflow"])
                                - int(sample["energy_out"]))
                    if int(sample["mass"]) != int(first["mass"]) or total != expected:
                        conservation_ok = False
                if not conservation_ok:
                    raise RuntimeError(f"boundary conservation failed: {condition} seed={seed}")
                last = samples[-1]
                row = {
                    "experiment": "boundary", "condition": condition,
                    "seed": seed, "steps": args.boundary_steps, "size": args.size,
                    "density": args.density, "heat": args.boundary_heat,
                    "boundary": "closed", "reservoir_mode": "none",
                    "conservation_ok": int(conservation_ok),
                    "charge_identity_ok": 1,
                    "usable_adjusted_non_increasing": 1,
                    "initial_reservoir": 0, "min_reservoir": 0,
                    "supplied_fraction": 0.0, "hash": last["hash"],
                }
                for key in ENERGY_METRICS:
                    row[key] = int(last[key]) if key in last else 0
                for key in BOUNDARY_METRICS:
                    row[key] = int(last[key])
                rows.append(row)

        perf_rows = []
        if not args.no_perf:
            perf_specs = (
                ("closed_extended", ["--extended"]),
                ("finite", ["--open-energy", "--reservoir", "500", "--supply-xfer", "8"]),
                ("constant", ["--extended", "--supply-mode", "constant",
                              "--reservoir", "50", "--supply-rate", "4",
                              "--supply-xfer", "8"]),
                ("compartments", ["--extended", "--compartments"]),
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
                for part in stdout.split():
                    if part.startswith("cpu_seconds"):
                        continue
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
                    "external": cpu.get("external", 0.0),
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
        writer = csv.DictWriter(f, fieldnames=fields)
        writer.writeheader()
        writer.writerows(rows)

    if args.summary:
        grouped = collections.defaultdict(list)
        for row in rows:
            grouped[row["experiment"], row["condition"]].append(row)
        summaries = []
        for (exp, cond), subset in grouped.items():
            summary = {"experiment": exp, "condition": cond, "runs": len(subset)}
            metrics = ENERGY_METRICS + BOUNDARY_METRICS
            for key in metrics:
                vals = [int(r[key]) for r in subset if key in r and r[key] != ""]
                if vals:
                    summary[key + "_median"] = statistics.median(vals)
            summary["conservation_ok_all"] = int(all(int(r["conservation_ok"]) for r in subset))
            summary["charge_identity_ok_all"] = int(all(int(r["charge_identity_ok"]) for r in subset))
            summary["usable_adjusted_non_increasing_all"] = int(
                all(int(r["usable_adjusted_non_increasing"]) for r in subset))
            summary["min_reservoir_min"] = min(int(r["min_reservoir"]) for r in subset)
            summary["supplied_fraction_median"] = statistics.median(
                float(r["supplied_fraction"]) for r in subset)
            for key in ("diffusion_events", "heat_max", "reservoir",
                        "reservoir_supplied", "reservoir_inflow", "supply_events",
                        "usable_chemical", "charge", "boundary_edges", "groups",
                        "largest", "diverse_signatures", "type_changes", "bond_changes"):
                if key in summary:
                    summary[key] = summary[key + "_median"]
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


if __name__ == "__main__":
    main()
