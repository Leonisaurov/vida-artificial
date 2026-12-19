#!/usr/bin/env python3
"""Phase 17 comparative headless suite: A/B/C/D bond-and-affinity models.

Modes are executed by ``experiments/proto17/proto17.c`` (compiled as
``prototype17``), an independent bounded prototype that never modifies the
engine:

* A legacy-like compatibility table, bond paid from heat, break returns heat.
* B potential model: formation lowers potential and releases heat, break
  requires the equivalent energy plus a separate activation threshold.
* C directional affinities: 4 discrete orientation states with arm values
  0/1/2, engine-like heat cost.
* D directional affinities plus the potential model of B.

The real engine reference (``life-sim``) can be added with ``--engine`` using
its legacy and asset-accounting phases, for external comparison only.

Scenarios (all closed worlds, local rules only):
* ``reference``: no reservoir, no sink.
* ``finite_slow``: finite reservoir budget 200, slow supply (1 unit / 4 ticks)
  and accounted sink (1 unit / 8 ticks) over 600 ticks.
* ``equal_budget_fast`` / ``equal_budget_slow``: same budget 120 with fast
  high-intensity short horizon (rate 4/1, sink 1/4, 240 ticks) versus slow
  low-intensity long horizon (rate 1/1, sink 1/16, 960 ticks); both have the
  same reservoir cap and the same sink quota (60).
* ``long_reservoir``: budget 400, rate 1/2, sink 1/10, 1200 ticks.
* ``bonded_supply``: like finite_slow but supply may be delivered directly to
  bonded sites (comparison for the free-only control).
* ``no_sink``: finite_slow without the thermal sink (isolates sink effects).

Every run checks exact energy and charge identity inside the prototype.  The
suite reports descriptive medians and explicitly does not claim life,
metabolism, adaptation or evolution.
"""
import argparse
import collections
import csv
import pathlib
import statistics
import subprocess
import tempfile

SIZES = (24, 48)
SEEDS = (1, 2, 3, 4, 5)
STEPS = 300
DENSITY = 300
HEAT = 4

SCENARIOS = {
    "reference": dict(steps=300, budget=0, supply_rate=0, supply_period=1,
                      sink_rate=0, sink_period=1, allow_bonded=0),
    "finite_slow": dict(steps=600, budget=200, supply_rate=1,
                        supply_period=4, sink_rate=1, sink_period=8,
                        allow_bonded=0),
    "no_sink": dict(steps=600, budget=200, supply_rate=1,
                    supply_period=4, sink_rate=0, sink_period=1,
                    allow_bonded=0),
    "equal_budget_fast": dict(steps=240, budget=120, supply_rate=4,
                              supply_period=1, sink_rate=1, sink_period=4,
                              allow_bonded=0),
    "equal_budget_slow": dict(steps=960, budget=120, supply_rate=1,
                              supply_period=1, sink_rate=1, sink_period=16,
                              allow_bonded=0),
    "long_reservoir": dict(steps=1200, budget=400, supply_rate=1,
                           supply_period=2, sink_rate=1, sink_period=10,
                           allow_bonded=0),
    "bonded_supply": dict(steps=600, budget=200, supply_rate=1,
                          supply_period=4, sink_rate=1, sink_period=8,
                          allow_bonded=1),
    "fixture_ring": dict(steps=1, budget=0, supply_rate=0, supply_period=1,
                         sink_rate=0, sink_period=1, allow_bonded=0,
                         fixture="ring"),
    "fixture_chain": dict(steps=1, budget=0, supply_rate=0, supply_period=1,
                          sink_rate=0, sink_period=1, allow_bonded=0,
                          fixture="chain"),
    "fixture_branch": dict(steps=1, budget=0, supply_rate=0, supply_period=1,
                           sink_rate=0, sink_period=1, allow_bonded=0,
                           fixture="branch"),
}

INT_KEYS = (
    "occupied", "groups", "largest", "bonded_sites", "edges", "cycles",
    "branched", "ring_groups", "distinct_sigs", "charge_in_groups",
    "frames_with_group_charge", "internal", "heat", "charge", "bond_energy",
    "reservoir_final", "initial_reservoir", "supplied", "sink_out",
    "energy_total", "energy_ok", "charge_ok", "bond_form", "bond_break",
    "form_rej_incompat", "form_rej_barrier", "form_rej_heat",
    "break_rej_heat", "break_rej_barrier", "rotations", "supply_attempts",
    "supply_rej_zone", "supply_rej_ineligible", "supply_rej_bonded",
    "supply_rej_full", "supply_rejected_zone_count",
    "supply_rejected_bonded_count", "charge_to_bond",
    "growth_baseline_bonded", "growth_post_max_bonded",
    "sustained_bonded_growth", "transient_bonded_growth", "samples",
    "active_frames", "mean_groups_x100", "max_groups", "max_distinct_sigs",
    "bond_turnover_between_samples", "first_bonded_sites",
    "first_sites_still_bonded_final", "persistence_x1000", "memory_bytes",
    "runtime_seconds",
)


def run_proto(binary, mode, scenario, spec, seed, size):
    with tempfile.TemporaryDirectory(prefix="p17-") as tmp:
        out = pathlib.Path(tmp) / "row.csv"
        cmd = [
            str(binary), "--mode", mode, "--size", str(size),
            "--seed", str(seed), "--steps", str(spec["steps"]),
            "--density", str(DENSITY), "--heat", str(HEAT),
            "--budget", str(spec["budget"]),
            "--supply-rate", str(spec["supply_rate"]),
            "--supply-period", str(spec["supply_period"]),
            "--sink-rate", str(spec["sink_rate"]),
            "--sink-period", str(spec["sink_period"]),
            "--every", str(max(1, spec["steps"] // 12)),
            "--output", str(out),
        ]
        if spec.get("fixture"):
            cmd += ["--fixture", spec["fixture"], "--form", "0", "--break", "0"]
        if spec.get("allow_bonded"):
            cmd.append("--allow-bonded-supply")
        subprocess.run(cmd, check=True, capture_output=True, text=True)
        with out.open(newline="") as f:
            row = list(csv.DictReader(f))[0]
    row.update({"mode": mode, "scenario": scenario, "seed": seed,
                "size": size, "steps": spec["steps"]})
    return row


def run_engine(engine, scenario, spec, seed, size):
    """Real engine reference with compatible phase settings (legacy-like)."""
    with tempfile.TemporaryDirectory(prefix="p17e-") as tmp:
        out = pathlib.Path(tmp) / "metrics.csv"
        flags = []
        if scenario == "reference":
            steps = 300
        elif scenario in ("finite_slow", "no_sink", "bonded_supply"):
            flags += ["--bond-accounting"]
            if spec["budget"]:
                flags += ["--spatial-energy", "--supply-targeted",
                          "--supply-mode", "finite", "--reservoir",
                          str(spec["budget"]), "--supply-xfer", "1",
                          "--supply-zone", "left"]
                if scenario != "no_sink":
                    flags += ["--sink-zone", "right", "--sink-rate", "1"]
            steps = 600
        elif scenario == "equal_budget_fast":
            flags += ["--bond-accounting", "--spatial-energy",
                      "--supply-targeted", "--supply-mode", "finite",
                      "--reservoir", "120", "--supply-xfer", "4",
                      "--supply-zone", "left"]
            steps = 240
        elif scenario == "equal_budget_slow":
            flags += ["--bond-accounting", "--spatial-energy",
                      "--supply-targeted", "--supply-mode", "finite",
                      "--reservoir", "120", "--supply-xfer", "1",
                      "--supply-zone", "left"]
            steps = 960
        elif scenario == "long_reservoir":
            flags += ["--bond-accounting", "--spatial-energy",
                      "--supply-targeted", "--supply-mode", "finite",
                      "--reservoir", "400", "--supply-xfer", "1",
                      "--supply-zone", "left", "--sink-zone", "right",
                      "--sink-rate", "1"]
            steps = 1200
        else:
            return None
        cmd = [str(engine), "--headless", "--width", str(size), "--height",
               str(size), "--density", "450", "--heat", "8", "--mutation",
               "25", "--boundary", "closed", "--seed", str(seed), "--steps",
               str(steps), "--every", str(max(1, steps // 12)), "--check",
               "--csv", str(out)] + flags
        cp = subprocess.run(cmd, check=True, capture_output=True, text=True)
        if "balanced=yes" not in cp.stdout:
            raise RuntimeError(cp.stdout + cp.stderr)
        with out.open(newline="") as f:
            samples = list(csv.DictReader(f))
        last = samples[-1]
        first = samples[0]
        return {
            "mode": "engine", "scenario": scenario, "seed": seed,
            "size": size, "steps": steps,
            "occupied": int(last["mass"]), "groups": int(last["groups"]),
            "largest": int(last["largest"]), "bonded_sites": int(last["bonded_sites"]),
            "edges": int(last["bonds"]), "cycles": int(last["cycles"]),
            "branched": int(last["branched"]),
            "ring_groups": int(last["ring_groups"]),
            "distinct_sigs": int(last["diverse_signatures"]),
            "charge_in_groups": "N/A",
            "frames_with_group_charge": "N/A",
            "internal": "N/A", "heat": int(last["heat"]),
            "charge": int(last["charge"]),
            "bond_energy": int(last["bond_energy"]),
            "reservoir_final": int(last["reservoir"]),
            "initial_reservoir": int(last["reservoir_initial"]),
            "supplied": int(last["reservoir_supplied"]),
            "sink_out": int(last["energy_out"]),
            "energy_total": int(last["energy"]),
            "energy_ok": 1, "charge_ok": 1,
            "bond_form": int(last["bond_prop_formations"]),
            "bond_break": int(last["bond_prop_breaks"]),
            "form_rej_incompat": "N/A", "form_rej_barrier": "N/A",
            "form_rej_heat": "N/A", "break_rej_heat": "N/A",
            "break_rej_barrier": "N/A", "rotations": "N/A",
            "supply_attempts": int(last["supply_attempts"]),
            "supply_rej_zone": int(last["supply_rejected_zone"]),
            "supply_rej_ineligible": int(last["supply_rejected_ineligible"]),
            "supply_rej_bonded": int(last.get("supply_rejected_bonded", 0)),
            "supply_rej_full": int(last["supply_rejected_full"]),
            "supply_rejected_zone_count": "N/A",
            "supply_rejected_bonded_count": "N/A",
            "charge_to_bond": int(last.get("charge_bonds", 0)),
            "growth_baseline_bonded": "N/A",
            "growth_post_max_bonded": "N/A",
            "sustained_bonded_growth": 0,
            "transient_bonded_growth": 0,
            "samples": "N/A", "active_frames": "N/A",
            "mean_groups_x100": "N/A", "max_groups": "N/A",
            "max_distinct_sigs": "N/A", "bond_turnover_between_samples": "N/A",
            "first_bonded_sites": "N/A",
            "first_sites_still_bonded_final": "N/A",
            "persistence_x1000": "N/A", "memory_bytes": "N/A",
            "runtime_seconds": "N/A",
        }


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--prototype", type=pathlib.Path,
                   default=pathlib.Path("build-linux/prototype17"))
    p.add_argument("--engine", type=pathlib.Path)
    p.add_argument("--output", type=pathlib.Path, required=True)
    p.add_argument("--summary", type=pathlib.Path)
    p.add_argument("--seeds", type=int, nargs="+", default=list(SEEDS))
    p.add_argument("--sizes", type=int, nargs="+", default=list(SIZES))
    p.add_argument("--modes", nargs="+", default=list("ABCD"))
    p.add_argument("--scenarios", nargs="+", default=list(SCENARIOS))
    args = p.parse_args()
    rows = []
    for scenario in args.scenarios:
        spec = SCENARIOS[scenario]
        for mode in args.modes:
            for size in args.sizes:
                for seed in args.seeds:
                    row = run_proto(args.prototype, mode, scenario, spec,
                                    seed, size)
                    for key in INT_KEYS:
                        if key in row and row[key] not in ("N/A", ""):
                            row[key] = int(float(row[key]))
                    if row.get("energy_ok") != 1:
                        raise RuntimeError(f"energy violation: {row}")
                    if row.get("charge_ok") != 1:
                        raise RuntimeError(f"charge violation: {row}")
                    rows.append(row)
        if args.engine:
            for size in args.sizes:
                for seed in args.seeds:
                    row = run_engine(args.engine, scenario, spec, seed, size)
                    if row is not None:
                        rows.append(row)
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
            grouped[(row["mode"], row["scenario"], row["size"])].append(row)
        summaries = []
        for (mode, scenario, size), subset in sorted(grouped.items()):
            summary = {"mode": mode, "scenario": scenario, "size": size,
                       "runs": len(subset)}
            for key in INT_KEYS:
                vals = [float(r[key]) for r in subset
                        if isinstance(r.get(key), (int, float))]
                if vals:
                    summary[key + "_median"] = round(statistics.median(vals), 4)
            summary["energy_ok_all"] = int(
                all(int(r.get("energy_ok", 0)) for r in subset))
            summary["charge_ok_all"] = int(
                all(int(r.get("charge_ok", 0)) for r in subset))
            summary["sustained_runs"] = sum(
                1 for r in subset if int(r.get("sustained_bonded_growth", 0)))
            summary["transient_runs"] = sum(
                1 for r in subset if int(r.get("transient_bonded_growth", 0)))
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
    print(f"wrote {len(rows)} runs to {args.output}")


if __name__ == "__main__":
    main()
