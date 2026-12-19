#!/usr/bin/env python3
"""Phase 20 experiments for the second engine (``alt-sim``).

Three blocks, all descriptive and with exact energy ledgers (``audit_ok``):

* Capture A/B/C with equal initial budgets and an equal cap on energy
  effectively supplied from the external reservoir.  ``active-cost 3`` makes
  every excitation cost exactly 3 so ``supply-limit`` is reached exactly by
  all modes.  External, stored, generated, transferred, used and dissipated
  energy are reported separately; chemical relaxation is not attributed to
  structural capture alone.
* Mechanism controls 6-12: designed fixtures, explicitly labelled as
  mechanism controls and not as spontaneous emergence.
* Initially dispersed universes (no seed, no structural copy, no programmed
  replication) with the phase-20 local rules on/off, including negative or
  weak results.

Nothing here claims replication, heredity, evolution, metabolism or life.
"""
import argparse
import collections
import csv
import pathlib
import statistics
import subprocess
import tempfile

BASE_METRICS = [
    "occupied", "groups", "largest", "bonded_sites", "free_sites", "edges",
    "cycles", "branched", "distinct_sigs", "active_sites", "chem_energy",
    "internal", "heat", "charge", "charge_in_groups", "charge_in_free",
    "potential_energy", "reservoir_initial", "reservoir_final", "supplied",
    "sink_out", "energy_total", "audit_ok", "bond_form", "bond_break",
    "form_rej_incompat", "chem_incorporate", "chem_release", "chem_exchange",
    "chem_relax", "chem_relax_free", "chem_relax_bonded", "chem_transfer",
    "chem_transfer_from_free", "chem_transfer_to_bonded",
    "chem_free_reaction", "chem_catalyzed", "chem_orient", "chem_reorient",
    "chem_pivot", "chem_excite_charge", "chem_rej", "chem_rej_incompat",
    "chem_rej_energy", "chem_rej_bonds", "chem_align",
    "charge_spent_bonds", "charge_spent_chem", "charge_spent_move",
    "charge_from_chem", "charge_to_chem", "charge_to_heat",
    "charge_free_to_group", "excitation_supplied", "excitation_energy",
    "supply_attempts", "supply_rejected_limit", "supply_rejected_bonded",
    "supply_rejected_active", "supply_rejected_full",
    "supply_rejected_empty_reservoir", "bond_heat_released",
    "bond_heat_absorbed", "heat_sink_units", "moves", "group_moves",
    "rotations",
    "obs_updates", "obs_initial", "obs_final", "obs_sig_classes",
    "obs_composition_classes", "obs_equiv_pairs", "obs_related_pairs",
    "obs_new_related", "obs_fragments", "obs_modified",
    "obs_original_survivors", "obs_turnover", "obs_max_partial_x100",
    "obs_new_structures", "obs_new_independent",
]

DERIVED = [
    "external_supplied", "external_via_reservoir",
    "stored_matter_chemical", "stored_active_chemical",
    "stored_structural", "stored_heat", "stored_charge",
    "sink_dissipated", "charge_generated", "charge_transferred_to_groups",
    "charge_used", "charge_to_heat",
    "energy_delta_reservoir", "external_equals_requested",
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


def add_derived(row, requested_external=None):
    g = lambda k: as_int(row, k) or 0
    external = g("supplied") + g("excitation_energy")
    row["external_supplied"] = external
    row["external_via_reservoir"] = g("reservoir_initial") - g("reservoir_final")
    row["stored_matter_chemical"] = g("internal")
    row["stored_active_chemical"] = g("chem_energy")
    row["stored_structural"] = g("potential_energy")
    row["stored_heat"] = g("heat")
    row["stored_charge"] = g("charge")
    row["sink_dissipated"] = g("sink_out")
    row["charge_generated"] = g("charge_from_chem")
    row["charge_transferred_to_groups"] = g("charge_free_to_group")
    row["charge_used"] = (g("charge_spent_bonds") + g("charge_spent_chem") +
                          g("charge_spent_move") + g("charge_to_chem"))
    row["charge_to_heat"] = g("charge_to_heat")
    row["energy_delta_reservoir"] = row["external_via_reservoir"]
    if requested_external is not None:
        row["external_equals_requested"] = int(
            external == requested_external and
            row["external_via_reservoir"] == requested_external)
    return row


def numeric_metrics(rows):
    keys = []
    seen = set()
    for row in rows:
        for key in row:
            if key in seen:
                continue
            if key in ("condition", "dimension", "kind", "mode", "seed",
                       "scenario", "scenario_name", "hash"):
                continue
            if as_int(row, key) is not None:
                seen.add(key)
                keys.append(key)
    return keys


def median_metrics(rows):
    out = {}
    for key in numeric_metrics(rows):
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
    # Controlled fixture (scenario 5): equal initial budget 120, equal cap on
    # external energy effectively delivered (120), excitation cost fixed at 3.
    controlled = [
        ("controlado_A", ["--supply-mode", "charge", "--allow-bonded-supply"]),
        ("controlado_B", ["--supply-mode", "charge"]),
        ("controlado_C", ["--supply-mode", "excite"]),
    ]
    for name, extra in controlled:
        for seed in seeds:
            args = [
                "--scenario", "5", "--size", "20", "--steps", "400",
                "--seed", seed, "--budget", "120", "--supply-limit", "120",
                "--supply-rate", "4", "--supply-period", "1",
                "--supply-tries", "4", "--active-cost", "3",
                "--check", "--observe",
            ] + extra
            with tempfile.TemporaryDirectory(prefix="alt20cap-") as tmp:
                r = run(binary, args, tmp)
            add_derived(r, requested_external=120)
            r.update({"dimension": "controlado", "condition": name,
                      "seed": seed})
            rows.append(r)
    # Dispersed universes: equal budget 240 and equal external energy 240.
    dispersed = [
        ("disperso_A", ["--supply-mode", "charge",
                        "--allow-bonded-supply"]),
        ("disperso_B", ["--supply-mode", "charge"]),
        ("disperso_C", ["--supply-mode", "excite"]),
    ]
    for name, extra in dispersed:
        for seed in seeds:
            args = [
                "--mode", "D", "--size", "36", "--steps", "900",
                "--seed", seed, "--density", "350", "--heat", "4",
                "--budget", "240", "--supply-limit", "240",
                "--supply-rate", "1", "--supply-period", "1",
                "--supply-tries", "2", "--sink-rate", "1",
                "--sink-period", "6", "--active-cost", "3",
                "--check", "--observe",
            ] + extra
            with tempfile.TemporaryDirectory(prefix="alt20dis-") as tmp:
                r = run(binary, args, tmp)
            add_derived(r, requested_external=240)
            r.update({"dimension": "disperso", "condition": name,
                      "seed": seed})
            rows.append(r)
    return rows


def scenario_experiments(binary, seeds):
    rows = []
    for scenario in range(6, 13):
        kind = ("control de mecanismo (disenado, no espontaneo)"
                if scenario != 12 else
                "formacion independiente sin semilla "
                "(control de mecanismo, no aparicion espontanea)")
        for seed in seeds:
            args = ["--scenario", scenario, "--steps", "400",
                    "--seed", seed, "--check", "--observe"]
            with tempfile.TemporaryDirectory(prefix="alt20sc-") as tmp:
                r = run(binary, args, tmp)
            add_derived(r)
            r.update({"scenario": scenario, "seed": seed,
                      "scenario_name": r.get("mode", ""), "kind": kind})
            rows.append(r)
    return rows


def dispersed_experiments(binary, seeds):
    rows = []
    conditions = [
        ("disperso_phase20", ["--selective", "--alignment", "--catalysis"]),
        ("disperso_base_sin_selectividad",
         ["--no-selective", "--no-alignment", "--catalysis"]),
        ("disperso_sin_afinidad",
         ["--selective", "--no-affinity", "--alignment", "--catalysis"]),
        ("disperso_sin_catalisis",
         ["--selective", "--alignment", "--no-catalysis"]),
        ("disperso_sin_flujo",
         ["--selective", "--alignment", "--catalysis",
          "--budget", "0", "--no-supply", "--no-sink"]),
    ]
    for name, extra in conditions:
        for seed in seeds:
            args = [
                "--mode", "D", "--size", "36", "--steps", "900",
                "--seed", seed, "--density", "350", "--heat", "4",
                "--budget", "240", "--supply-limit", "240",
                "--supply-rate", "1", "--supply-period", "1",
                "--supply-tries", "2", "--sink-rate", "1",
                "--sink-period", "6", "--active-cost", "3",
                "--check", "--observe",
            ] + extra
            with tempfile.TemporaryDirectory(prefix="alt20disp-") as tmp:
                r = run(binary, args, tmp)
            add_derived(r)
            r.update({"condition": name, "seed": seed,
                      "kind": "universo inicialmente disperso sin semilla "
                              "ni copia estructural programada"})
            rows.append(r)
    return rows


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--binary", type=pathlib.Path,
                    default=pathlib.Path("build-linux/alt-sim"))
    ap.add_argument("--results", type=pathlib.Path,
                    default=pathlib.Path("experiments/results"))
    ap.add_argument("--seeds", nargs="+", type=int, default=[1, 2, 3, 4, 5])
    args = ap.parse_args()
    binary = args.binary.resolve()
    results = args.results
    results.mkdir(parents=True, exist_ok=True)

    capture = capture_experiments(binary, args.seeds)
    write_csv(results / "alt_phase20_capture.csv", capture)
    cap_sum = summarize(capture, ["dimension", "condition"])
    write_csv(results / "alt_phase20_capture_summary.csv", cap_sum)

    scenarios = scenario_experiments(binary, args.seeds)
    write_csv(results / "alt_phase20_controls.csv", scenarios)
    sc_sum = summarize(scenarios, ["scenario", "kind"])
    write_csv(results / "alt_phase20_controls_summary.csv", sc_sum)

    dispersed = dispersed_experiments(binary, args.seeds)
    write_csv(results / "alt_phase20_dispersed.csv", dispersed)
    dis_sum = summarize(dispersed, ["condition", "kind"])
    write_csv(results / "alt_phase20_dispersed_summary.csv", dis_sum)

    for name, rows, labels in (
        ("captura", cap_sum, ["dimension", "condition"]),
        ("controles", sc_sum, ["scenario"]),
        ("dispersos", dis_sum, ["condition"]),
    ):
        print(f"== {name} ==")
        for row in rows:
            label = "/".join(str(row[k]) for k in labels)
            keys = ["external_supplied", "occupied", "groups", "largest",
                    "bonded_sites", "charge", "sink_out", "chem_relax",
                    "chem_transfer", "charge_from_chem",
                    "charge_free_to_group", "bond_form", "bond_break",
                    "obs_initial", "obs_final", "obs_new_structures",
                    "obs_new_related", "obs_new_independent",
                    "obs_fragments", "obs_modified",
                    "obs_original_survivors", "obs_turnover",
                    "obs_max_partial_x100", "audit_ok"]
            vals = " ".join(f"{k}={row.get(k, '')}" for k in keys)
            print(f"{label}: {vals}")


if __name__ == "__main__":
    main()
