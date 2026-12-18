#!/usr/bin/env python3
"""Controlled structural-maintenance experiments using the real engine CLI.

Criteria are descriptive and operational, never claims of life or autonomy:

* passive stability: a seeded bonded structure is frozen (no active phases)
  and its bonds/types/heat stay exactly constant (with or without an
  accounted bond-breaking perturbation when bonds cannot reform).
* bond recovery: after an accounted disturbance (bond breaks return heat to
  the canonical endpoint), the bond phase can re-form a subset of the broken
  bonds; recovery is reported only if final bonds exceed the post-disturb
  minimum.
* component turnover: structural chemistry (release/incorporation/transmute)
  accepted by the engine; requires usable charge supplied by the reservoir
  for C -> A+B release.  No turnover is expected without energy supply.
* dynamic maintenance observation: a seeded chain under a finite spatial
  supply and a disturbance keeps or increases bonded sites while showing
  turnover events; this is a model mechanism driven by designed rules and
  external energy, not autonomous maintenance.
* dispersed comparison: dispersed worlds (with and without a seeded
  structure) under equal supplied energy, never producing R or births.

Every run uses --check and verifies global conservation, the charge identity
and the supply-attempt accounting on every sample.
"""
import argparse
import collections
import csv
import pathlib
import statistics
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
# Targeted spatial supply aimed at the centered chain (small zone, high attempt
# budget) so a small finite stock is actually delivered to the structure.
SUPPLY_CENTER = ["--supply-targeted", "--supply-mode", "finite",
                 "--reservoir", "60", "--supply-xfer", "16",
                 "--supply-zone", "center", "--sink-zone", "none"]

# name, extra CLI flags, structure kind or None, density, steps, disturb, seeds
CONDITIONS = (
    ("passive_ring", FROZEN + ["--seed-structure", "ring", "--structure-size", "7"], 0, 60, 0, (1, 2, 3)),
    ("passive_ring_perturbed",
     FROZEN + ["--seed-structure", "ring", "--structure-size", "7"], 0, 60, 4, (1, 2, 3)),
    ("recovery_bonds_ring",
     BONDS_ONLY + ["--seed-structure", "ring", "--structure-size", "7"], 0, 500, 4, (1, 2, 3)),
    ("turnover_chain_nosupply",
     CHEM_ONLY + ["--seed-structure", "chain", "--structure-size", "7"], 0, 120, 0, (1, 2, 3)),
    ("turnover_chain_supply",
     CHEM_ONLY + ["--seed-structure", "chain", "--structure-size", "7"] + SUPPLY_CENTER,
     0, 120, 0, (1, 2, 3)),
    ("maintenance_chain_supply_perturbed",
     CHEM_BONDS + ["--seed-structure", "chain", "--structure-size", "7"] + SUPPLY_CENTER,
     0, 160, 2, (1, 2, 3)),
    ("maintenance_chain_nosupply_perturbed",
     CHEM_BONDS + ["--seed-structure", "chain", "--structure-size", "7"],
     0, 160, 2, (1, 2, 3)),
    ("seeded_dispersed_supply",
     ["--seed-structure", "chain", "--structure-size", "7", "--structural-chem"] +
     SUPPLY_CENTER + ["--sink-zone", "right", "--sink-rate", "1"],
     250, 120, 0, (1, 2, 3)),
    ("dispersed_baseline_supply",
     ["--structural-chem"] + SUPPLY_CENTER + ["--sink-zone", "right", "--sink-rate", "1"],
     250, 120, 0, (1, 2, 3)),
)

# Metrics retained per run for summaries.
RUN_METRICS = (
    "initial_bonds", "final_bonds", "min_bonds_after_disturb", "already_broken",
    "bond_changes", "initial_bonded_sites", "final_bonded_sites",
    "initial_largest", "final_largest", "initial_groups", "final_groups",
    "initial_ring_groups", "final_ring_groups", "struct_incorporations",
    "struct_releases", "struct_transmutes", "struct_events",
    "supply_attempts", "external_supply_units", "supply_rejected_zone",
    "supply_rejected_full", "heat", "charge", "energy", "mass",
    "replicators", "births", "heat_sink_units", "energy_out",
)


def world_args(size, density, heat, boundary, extra, steps, disturb, seed):
    args = ["--width", str(size), "--height", str(size),
            "--density", str(density), "--heat", str(heat),
            "--mutation", "0" if density == 0 else "25",
            "--boundary", boundary, "--seed", str(seed),
            "--steps", str(steps), "--every", "1", "--check"]
    if disturb:
        args += ["--disturb", str(disturb), "--disturb-at", "20"]
    return args + list(extra)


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
    with tempfile.TemporaryDirectory(prefix="life-maint-") as temp:
        root = pathlib.Path(temp)
        for name, extra, density, steps, disturb, _default_seeds in CONDITIONS:
            for seed in args.seeds:
                if density == 0:
                    size = 24
                    cli = world_args(size, 0, 0, "periodic", extra, steps, disturb, seed)
                else:
                    size = args.dispersed_size
                    cli = world_args(size, density, 8, "periodic", extra,
                                     steps, disturb, seed)
                samples, stdout = run_cli(binary, root, extra, cli)
                check_energy(samples, f"maintenance/{name}/seed={seed}")
                first, last = samples[0], samples[-1]
                for sample in samples:
                    if int(sample["replicators"]) != 0 or int(sample["births"]) != 0:
                        raise RuntimeError(f"unexpected R/births: {name}")
                after = [s for s in samples
                         if disturb and int(s["tick"]) >= 20] or samples
                min_bonds_after = min(int(s["bonds"]) for s in after)
                initial_bonds = int(first["bonds"])
                final_bonds = int(last["bonds"])
                struct_events = (int(last["struct_incorporations"]) +
                                 int(last["struct_releases"]) +
                                 int(last["struct_transmutes"]))
                row = {
                    "condition": name, "seed": seed, "size": size,
                    "density": density, "steps": steps, "disturb": disturb,
                    "conservation_ok": 1, "charge_identity_ok": 1,
                    "usable_adjusted_non_increasing": 1,
                    "initial_bonds": initial_bonds,
                    "final_bonds": final_bonds,
                    "min_bonds_after_disturb": min_bonds_after,
                    "already_broken": int(first["bond_changes"]),
                    "initial_bonded_sites": int(first["bonded_sites"]),
                    "final_bonded_sites": int(last["bonded_sites"]),
                    "initial_largest": int(first["largest"]),
                    "final_largest": int(last["largest"]),
                    "initial_groups": int(first["groups"]),
                    "final_groups": int(last["groups"]),
                    "initial_ring_groups": int(first["ring_groups"]),
                    "final_ring_groups": int(last["ring_groups"]),
                    "struct_incorporations": int(last["struct_incorporations"]),
                    "struct_releases": int(last["struct_releases"]),
                    "struct_transmutes": int(last["struct_transmutes"]),
                    "struct_events": struct_events,
                    "supply_attempts": int(last["supply_attempts"]),
                    "external_supply_units": int(last["external_supply_units"]),
                    "supply_rejected_zone": int(last["supply_rejected_zone"]),
                    "supply_rejected_full": int(last["supply_rejected_full"]),
                    "heat": int(last["heat"]),
                    "charge": int(last["charge"]),
                    "energy": int(last["energy"]),
                    "mass": int(last["mass"]),
                    "replicators": int(last["replicators"]),
                    "births": int(last["births"]),
                    "heat_sink_units": int(last["heat_sink_units"]),
                    "energy_out": int(last["energy_out"]),
                    "hash": last["hash"],
                }
                # Descriptive operational flags (never evidence of autonomy).
                row["passive_stable_observed"] = int(
                    disturb == 0 and initial_bonds == final_bonds and
                    row["struct_events"] == 0 and row["external_supply_units"] == 0)
                row["degraded_observed"] = int(
                    disturb > 0 and final_bonds < initial_bonds)
                row["bond_recovery_observed"] = int(
                    disturb > 0 and final_bonds > min_bonds_after)
                row["turnover_observed"] = int(row["struct_events"] > 0)
                row["component_exchange_observed"] = int(
                    row["struct_incorporations"] > 0 and row["struct_releases"] > 0)
                row["structure_growth_observed"] = int(
                    row["final_bonded_sites"] > row["initial_bonded_sites"] or
                    row["final_largest"] > row["initial_largest"])
                row["dynamic_maintenance_observed"] = int(
                    disturb > 0 and row["struct_events"] > 0 and
                    row["final_bonded_sites"] >= row["initial_bonded_sites"])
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
        grouped = collections.defaultdict(list)
        for row in rows:
            grouped[row["condition"]].append(row)
        summaries = []
        for name, subset in grouped.items():
            summary = {"condition": name, "runs": len(subset)}
            numeric = [k for k in subset[0]
                       if k not in ("condition", "seed", "hash",
                                    "conservation_ok", "charge_identity_ok",
                                    "usable_adjusted_non_increasing")]
            for key in numeric:
                vals = [float(r[key]) for r in subset]
                if vals:
                    summary[key + "_median"] = round(statistics.median(vals), 4)
            for flag in ("passive_stable_observed", "degraded_observed",
                         "bond_recovery_observed", "turnover_observed",
                         "component_exchange_observed",
                         "structure_growth_observed",
                         "dynamic_maintenance_observed"):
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
    print(f"wrote {len(rows)} maintenance runs to {args.output}")


if __name__ == "__main__":
    main()
