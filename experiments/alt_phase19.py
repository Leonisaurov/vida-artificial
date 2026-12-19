#!/usr/bin/env python3
"""Phase 19 experiments for the second engine (``alt-sim``).

Controlled and dispersed capture modes A/B/C, guided scenarios, structure
history with and without a perturbation, and a performance profile.  All
observations are descriptive medians over five seeds; nothing here is claimed
as life, metabolism or emergence.
"""
import argparse
import collections
import csv
import pathlib
import statistics
import subprocess
import tempfile
import time

METRICS = [
    "occupied", "groups", "largest", "bonded_sites", "free_sites", "edges",
    "cycles", "branched", "distinct_sigs", "active_sites", "chem_energy",
    "internal", "heat", "charge", "charge_in_groups", "charge_in_free",
    "potential_energy", "reservoir_initial", "reservoir_final", "supplied",
    "sink_out", "energy_total", "audit_ok", "bond_form", "bond_break",
    "chem_incorporate", "chem_release", "chem_exchange", "chem_relax",
    "chem_transfer", "chem_free_reaction", "chem_catalyzed", "chem_orient",
    "chem_reorient", "chem_pivot", "chem_excite_charge",
    "chem_rej", "chem_rej_incompat", "chem_rej_energy", "chem_rej_bonds",
    "charge_spent_bonds", "charge_spent_chem", "charge_spent_move",
    "charge_from_chem", "charge_to_chem", "charge_to_heat",
    "excitation_supplied", "excitation_energy", "supply_attempts",
    "supply_rejected_bonded", "supply_rejected_active",
    "supply_rejected_full", "supply_rejected_empty_reservoir",
    "disturbance_out", "disturbance_sites", "charge_disturbed",
    "moves", "group_moves", "rotations",
]

def run(binary, args, tempdir):
    out = pathlib.Path(tempdir) / "out.csv"
    cmd = [str(binary)] + [str(x) for x in args] + ["--csv", str(out)]
    cp = subprocess.run(cmd, check=True, capture_output=True, text=True)
    with out.open(newline="") as f:
        rows = list(csv.DictReader(f))
    if not rows:
        raise RuntimeError(f"sin filas en {cmd}: {cp.stdout} {cp.stderr}")
    row = rows[0]
    if row.get("audit_ok") != "1":
        raise RuntimeError(f"auditoria fallida en {cmd}: {cp.stdout}")
    return row


def as_int(row, key):
    value = row.get(key, "")
    if value in ("", "N/A"):
        return None
    return int(float(value))


def median_metrics(rows):
    out = {}
    for key in METRICS:
        vals = [as_int(r, key) for r in rows]
        vals = [v for v in vals if v is not None]
        out[key] = round(statistics.median(vals), 2) if vals else ""
    return out


def write_csv(path, rows, fieldnames=None):
    path.parent.mkdir(parents=True, exist_ok=True)
    if not rows:
        return
    if fieldnames is None:
        fieldnames = list(rows[0].keys())
    with path.open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fieldnames)
        w.writeheader()
        for row in rows:
            w.writerow(row)


def summarize(rows, group_keys):
    grouped = collections.defaultdict(list)
    for row in rows:
        key = tuple(row[k] for k in group_keys)
        grouped[key].append(row)
    out = []
    for key, group in grouped.items():
        item = dict(zip(group_keys, key))
        item.update(median_metrics(group))
        item["n"] = len(group)
        item["all_audit_ok"] = int(all(r["audit_ok"] == "1" for r in group))
        out.append(item)
    return out


def capture_experiments(binary, seeds):
    rows = []
    controlled = [
        ("controlado_A", ["--supply-mode", "charge", "--allow-bonded-supply"]),
        ("controlado_B", ["--supply-mode", "charge"]),
        ("controlado_C", ["--supply-mode", "excite"]),
    ]
    for name, extra in controlled:
        for seed in seeds:
            args = [
                "--scenario", "5", "--size", "20", "--steps", "160",
                "--seed", seed, "--budget", "120", "--supply-rate", "4",
                "--supply-period", "1", "--supply-tries", "2", "--check",
            ] + extra
            with tempfile.TemporaryDirectory(prefix="alt19cap-") as tmp:
                r = run(binary, args, tmp)
            r.update({"dimension": "controlado", "condition": name,
                      "seed": seed})
            rows.append(r)
    dispersed = [
        ("disperso_A", ["--mode", "D", "--supply-mode", "charge",
                        "--allow-bonded-supply"]),
        ("disperso_B", ["--mode", "D", "--supply-mode", "charge"]),
        ("disperso_C", ["--mode", "D", "--supply-mode", "excite"]),
    ]
    for name, extra in dispersed:
        for seed in seeds:
            args = [
                "--size", "36", "--steps", "600", "--seed", seed,
                "--density", "350", "--heat", "4", "--budget", "240",
                "--supply-rate", "1", "--supply-period", "3", "--sink-rate", "1",
                "--sink-period", "6", "--check",
            ] + extra
            with tempfile.TemporaryDirectory(prefix="alt19dis-") as tmp:
                r = run(binary, args, tmp)
            r.update({"dimension": "disperso", "condition": name,
                      "seed": seed})
            rows.append(r)
    return rows


def scenario_experiments(binary, seeds):
    rows = []
    for scenario in range(6):
        for seed in seeds:
            args = ["--scenario", scenario, "--steps", "400", "--seed", seed,
                    "--check"]
            with tempfile.TemporaryDirectory(prefix="alt19sc-") as tmp:
                r = run(binary, args, tmp)
            r.update({"scenario": scenario, "seed": seed,
                      "scenario_name": r.get("mode", "")})
            rows.append(r)
    return rows


def history_experiments(binary, seeds):
    rows = []
    baseline_horizons = [0, 100, 200, 300, 400]
    disturb_horizons = [150, 160, 200, 300, 400]
    for scenario in (2, 4):
        for seed in seeds:
            for horizon in baseline_horizons:
                args = ["--scenario", scenario, "--steps", horizon,
                        "--seed", seed, "--check"]
                with tempfile.TemporaryDirectory(prefix="alt19h-") as tmp:
                    r = run(binary, args, tmp)
                r.update({"condition": f"escenario{scenario}_base",
                          "scenario": scenario, "horizon": horizon,
                          "seed": seed, "perturbed": 0})
                rows.append(r)
            for horizon in disturb_horizons:
                args = ["--scenario", scenario, "--steps", horizon,
                        "--seed", seed, "--disturb-at", "150",
                        "--disturb-count", "30", "--check"]
                with tempfile.TemporaryDirectory(prefix="alt19hd-") as tmp:
                    r = run(binary, args, tmp)
                r.update({"condition": f"escenario{scenario}_perturbado",
                          "scenario": scenario, "horizon": horizon,
                          "seed": seed, "perturbed": 1})
                rows.append(r)
    return rows


def profile_experiments(binary, repeats):
    base = ["--mode", "D", "--size", "64", "--steps", "500", "--seed", "3",
            "--density", "350", "--heat", "4", "--budget", "240",
            "--supply-rate", "1", "--supply-period", "3", "--sink-rate", "1",
            "--sink-period", "6", "--check"]
    cases = [
        ("full_audit", ["--every", "25"]),
        ("no_step_audit", ["--every", "25", "--no-step-audit"]),
        ("no_chem", ["--every", "25", "--no-step-audit", "--no-chem"]),
        ("no_struct", ["--every", "25", "--no-step-audit", "--no-struct"]),
        ("no_thermal", ["--every", "25", "--no-step-audit", "--no-thermal"]),
        ("no_transport", ["--every", "25", "--no-step-audit", "--no-transport"]),
        ("minimal", ["--every", "25", "--no-step-audit", "--no-chem",
                     "--no-struct", "--no-thermal", "--no-transport"]),
    ]
    rows = []
    for name, extra in cases:
        times = []
        last = None
        for _ in range(repeats):
            with tempfile.TemporaryDirectory(prefix="alt19prof-") as tmp:
                out = pathlib.Path(tmp) / "out.csv"
                cmd = [str(binary)] + base + extra + ["--csv", str(out)]
                t0 = time.perf_counter()
                subprocess.run(cmd, check=True, capture_output=True, text=True)
                times.append(time.perf_counter() - t0)
                with out.open(newline="") as f:
                    last = list(csv.DictReader(f))[0]
        med = statistics.median(times)
        rows.append({
            "case": name,
            "steps": 500,
            "size": 64,
            "density": 350,
            "median_s": round(med, 4),
            "us_per_step": round(med / 500 * 1e6, 1),
            "runs_s": ";".join(f"{t:.4f}" for t in times),
            "memory_bytes": last["memory_bytes"],
            "workspace_bytes": last["workspace_bytes"],
            "audit_ok": last["audit_ok"],
        })
    return rows


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--binary", type=pathlib.Path,
                    default=pathlib.Path("build-linux/alt-sim"))
    ap.add_argument("--results", type=pathlib.Path,
                    default=pathlib.Path("experiments/results"))
    ap.add_argument("--seeds", nargs="+", type=int, default=[1, 2, 3, 4, 5])
    ap.add_argument("--profile-repeats", type=int, default=2)
    args = ap.parse_args()
    binary = args.binary.resolve()
    results = args.results
    results.mkdir(parents=True, exist_ok=True)

    capture = capture_experiments(binary, args.seeds)
    write_csv(results / "alt_phase19_capture.csv", capture)
    cap_sum = summarize(capture, ["dimension", "condition"])
    write_csv(results / "alt_phase19_capture_summary.csv", cap_sum)

    scenarios = scenario_experiments(binary, args.seeds)
    write_csv(results / "alt_phase19_scenarios.csv", scenarios)
    sc_sum = summarize(scenarios, ["scenario"])
    write_csv(results / "alt_phase19_scenarios_summary.csv", sc_sum)

    history = history_experiments(binary, args.seeds)
    write_csv(results / "alt_phase19_history.csv", history)
    hist_sum = summarize(history, ["condition", "horizon"])
    write_csv(results / "alt_phase19_history_summary.csv", hist_sum)

    profile = profile_experiments(binary, args.profile_repeats)
    write_csv(results / "alt_phase19_profile.csv", profile)

    for name, rows in (("captura", cap_sum), ("escenarios", sc_sum),
                       ("historial", hist_sum)):
        print(f"== {name} ==")
        for row in rows:
            label = row.get("condition", row.get("scenario"))
            if "horizon" in row:
                label = f"{label}@{row['horizon']}"
            print(label,
                  "audit", row.get("all_audit_ok"),
                  "occ", row.get("occupied"),
                  "groups", row.get("groups"),
                  "bonded", row.get("bonded_sites"),
                  "active", row.get("active_sites"),
                  "Echem", row.get("chem_energy"),
                  "charge", row.get("charge"),
                  "res", row.get("reservoir_final"),
                  "sup", row.get("supplied"),
                  "excit", row.get("excitation_supplied"),
                  "fromChem", row.get("charge_from_chem"),
                  "toChem", row.get("charge_to_chem"),
                  "relax", row.get("chem_relax"),
                  "xf", row.get("chem_transfer"),
                  "reor", row.get("chem_reorient"),
                  "piv", row.get("chem_pivot"))
    print("== perfil ==")
    for row in profile:
        print(row["case"], row["us_per_step"], "us/paso",
              "audit", row["audit_ok"])


if __name__ == "__main__":
    main()
