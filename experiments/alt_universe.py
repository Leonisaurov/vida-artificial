#!/usr/bin/env python3
"""Phase 18 functional comparison of the second engine (``alt-sim``) against
the original engine reference (``life-sim``).

The script isolates directional arms, affinity, valence and potential energy,
separates passive retention from capture/spend/transfer, compares closed and
flow conditions, and measures disturbance recovery.  All observations are
descriptive medians over independent seeds; no claim of life, metabolism or
evolution is made.
"""
import argparse
import collections
import csv
import pathlib
import statistics
import subprocess
import tempfile

ALT_KEYS = (
    "occupied", "groups", "largest", "bonded_sites", "free_sites", "edges",
    "cycles", "branched", "ring_groups", "max_degree", "distinct_sigs",
    "charge_in_groups", "charge_in_free", "potential_energy", "internal",
    "heat", "charge", "reservoir_initial", "reservoir_final", "supplied",
    "sink_out", "energy_total", "audit_ok", "bond_form", "bond_break",
    "form_rej_incompat", "form_rej_barrier", "form_rej_heat",
    "break_rej_barrier", "break_rej_heat", "rotations", "moves",
    "group_moves", "group_move_rejected", "chem_incorporate", "chem_release",
    "chem_exchange", "chem_rej", "charge_spent_bonds", "charge_spent_chem",
    "charge_spent_move", "charge_to_heat", "charge_shared_units",
    "heat_diffused_units", "supply_attempts", "supply_rejected_zone",
    "supply_rejected_ineligible", "supply_rejected_bonded",
    "supply_rejected_full", "supply_rejected_empty_reservoir",
    "bond_heat_released", "bond_heat_absorbed", "heat_sink_units", "samples",
    "active_frames", "mean_groups_x100", "turnover_sum", "first_bonded_sites",
    "persistence_x1000", "max_charge_in_groups", "sum_charge_in_groups",
    "frames_group_charge", "memory_bytes", "workspace_bytes",
    "disturbance_out", "charge_disturbed", "disturbance_sites",
    "disturb_bonded_before", "disturb_bonded_immediate", "disturb_groups_before",
    "disturb_groups_immediate",
)

BASE_CLOSED = ["--size", "36", "--steps", "500", "--density", "350",
               "--heat", "4", "--every", "50", "--form", "10", "--break", "6",
               "--rotate", "15", "--move", "15", "--group", "3", "--chem", "10",
               "--share", "20", "--diffuse", "20", "--barrier-form", "1",
               "--barrier-break", "1"]
BASE_FLOW = ["--size", "36", "--steps", "900", "--density", "350",
             "--heat", "4", "--every", "75", "--form", "10", "--break", "6",
             "--rotate", "15", "--move", "15", "--group", "3", "--chem", "10",
             "--share", "20", "--diffuse", "20", "--barrier-form", "1",
             "--barrier-break", "1", "--budget", "240", "--supply-rate", "1",
             "--supply-period", "3", "--sink-rate", "1", "--sink-period", "6"]

# name -> (mode, extra flags, family)
CONDITIONS = {
    "closed_A": ("A", BASE_CLOSED, "closed"),
    "closed_B": ("B", BASE_CLOSED, "closed"),
    "closed_C": ("C", BASE_CLOSED, "closed"),
    "closed_D": ("D", BASE_CLOSED, "closed"),
    "closed_C_no_affinity": ("C", BASE_CLOSED + ["--no-affinity"], "isolate"),
    "closed_D_no_affinity": ("D", BASE_CLOSED + ["--no-affinity"], "isolate"),
    "closed_C_legacy_valence": ("C", BASE_CLOSED + ["--legacy-valence"], "isolate"),
    "closed_D_legacy_valence": ("D", BASE_CLOSED + ["--legacy-valence"], "isolate"),
    "closed_D_no_arms": ("D", BASE_CLOSED + ["--no-arms"], "isolate"),
    "closed_D_no_transport": ("D", BASE_CLOSED + ["--no-transport"], "isolate"),
    "closed_D_no_chem": ("D", BASE_CLOSED + ["--no-chem"], "isolate"),
    "flow_A": ("A", BASE_FLOW, "flow"),
    "flow_B": ("B", BASE_FLOW, "flow"),
    "flow_C": ("C", BASE_FLOW, "flow"),
    "flow_D": ("D", BASE_FLOW, "flow"),
    "flow_C_no_affinity": ("C", BASE_FLOW + ["--no-affinity"], "isolate"),
    "flow_D_no_affinity": ("D", BASE_FLOW + ["--no-affinity"], "isolate"),
    "flow_C_legacy_valence": ("C", BASE_FLOW + ["--legacy-valence"], "isolate"),
    "flow_D_legacy_valence": ("D", BASE_FLOW + ["--legacy-valence"], "isolate"),
    "flow_D_allow_bonded": ("D", BASE_FLOW + ["--allow-bonded-supply"], "flow"),
    "flow_D_no_transport": ("D", BASE_FLOW + ["--no-transport"], "flow"),
    "flow_D_no_group_move": ("D", BASE_FLOW + ["--no-group-move"], "flow"),
    "flow_D_no_chem": ("D", BASE_FLOW + ["--no-chem"], "flow"),
    "flow_D_no_thermal": ("D", BASE_FLOW + ["--no-thermal"], "flow"),
    "flow_D_disturb": ("D", BASE_FLOW + ["--disturb-at", "450",
                                          "--disturb-count", "80"], "recovery"),
    "closed_long_D": ("D", [x if x != "500" else "900" for x in BASE_CLOSED],
                      "equiv_no_flow"),
    "flow_D_equiv": ("D", BASE_FLOW, "equiv_flow"),
}

ORIG_CONDITIONS = {
    "orig_closed_legacy": ("closed", 500, []),
    "orig_closed_bondprops": ("closed", 500, ["--bond-props", "--extended"]),
    "orig_open_bond_accounting": ("open", 900,
        ["--bond-accounting", "--spatial-energy", "--supply-targeted",
         "--supply-mode", "finite", "--reservoir", "240", "--supply-xfer", "1",
         "--supply-zone", "left", "--sink-zone", "right", "--sink-rate", "1",
         "--supply-free-only"]),
}


def run_alt(binary, name, mode, flags, seed):
    with tempfile.TemporaryDirectory(prefix="alt18-") as tmp:
        out = pathlib.Path(tmp) / "out.csv"
        cmd = [str(binary), "--mode", mode, "--seed", str(seed),
               "--csv", str(out), "--check"] + [str(x) for x in flags]
        cp = subprocess.run(cmd, check=True, capture_output=True, text=True)
        with out.open(newline="") as f:
            row = list(csv.DictReader(f))[0]
    row["condition"] = name
    row["engine"] = "alt"
    row["mode"] = "ABCD".index(mode) == 0 and "A" or mode
    for k in ALT_KEYS:
        if k in row and row[k] not in ("", "N/A"):
            row[k] = int(float(row[k]))
    if row.get("audit_ok") != 1:
        raise RuntimeError(f"alt audit failure in {name} seed {seed}: {cp.stdout}")
    return row


def run_orig(binary, name, kind, steps, flags, seed):
    with tempfile.TemporaryDirectory(prefix="alt18o-") as tmp:
        out = pathlib.Path(tmp) / "out.csv"
        cmd = [str(binary), "--headless", "--width", "36", "--height", "36",
               "--density", "350", "--heat", "4", "--mutation", "0",
               "--boundary", "closed", "--seed", str(seed), "--steps", str(steps),
               "--every", "100", "--check", "--csv", str(out)] + flags
        cp = subprocess.run(cmd, check=True, capture_output=True, text=True)
        if "balanced=yes" not in cp.stdout:
            raise RuntimeError(cp.stdout + cp.stderr)
        with out.open(newline="") as f:
            samples = list(csv.DictReader(f))
    last = samples[-1]
    def gi(k):
        v = last.get(k, "")
        try: return int(float(v))
        except ValueError: return 0
    row = {k: 0 for k in ALT_KEYS}
    row.update({
        "condition": name, "engine": "life", "mode": "orig",
        "occupied": gi("mass"), "groups": gi("groups"), "largest": gi("largest"),
        "bonded_sites": gi("bonded_sites"), "edges": gi("bonds"),
        "cycles": gi("cycles"), "branched": gi("branched"),
        "ring_groups": gi("ring_groups"),
        "distinct_sigs": gi("diverse_signatures"),
        "heat": gi("heat"), "charge": gi("charge"),
        "potential_energy": gi("bond_energy"),
        "reservoir_initial": gi("reservoir_initial"), "reservoir_final": gi("reservoir"),
        "supplied": gi("reservoir_supplied"), "sink_out": gi("energy_out"),
        "energy_total": gi("energy"), "audit_ok": 1, "bond_form": gi("bond_prop_formations"),
        "bond_break": gi("bond_prop_breaks"), "charge_spent_bonds": gi("charge_bonds"),
        "charge_shared_units": gi("energy_shares"),
        "supply_attempts": gi("supply_attempts"),
        "supply_rejected_bonded": gi("supply_rejected_bonded"),
    })
    return row


def summarize(rows, out_path):
    grouped = collections.defaultdict(list)
    for r in rows:
        grouped[(r["condition"], r["engine"])].append(r)
    numeric = list(ALT_KEYS) + ["largest"]
    summaries = []
    for (cond, eng), subset in sorted(grouped.items()):
        s = {"condition": cond, "engine": eng, "runs": len(subset)}
        for key in numeric:
            vals = [float(r[key]) for r in subset if isinstance(r.get(key), (int, float))]
            if vals:
                s[key + "_median"] = round(statistics.median(vals), 3)
        s["audit_all"] = int(all(int(r.get("audit_ok", 0)) for r in subset))
        # Derived ratios (medians of per-run derived values).
        rec = []
        for r in subset:
            b = float(r.get("disturb_bonded_immediate", 0) or 0)
            f = float(r.get("bonded_sites", 0) or 0)
            if b > 0: rec.append(f / b)
        if rec:
            s["recovery_ratio_median"] = round(statistics.median(rec), 3)
        # Percentage of supplied charge that was spent / retained.
        spent = []
        retained = []
        for r in subset:
            sup = float(r.get("supplied", 0) or 0)
            if sup > 0:
                sp = (float(r.get("charge_spent_bonds", 0)) +
                      float(r.get("charge_spent_chem", 0)) +
                      float(r.get("charge_spent_move", 0)))
                spent.append(sp / sup)
                retained.append(float(r.get("charge_in_groups", 0)) / sup)
        if spent:
            s["spent_over_supplied_median"] = round(statistics.median(spent), 4)
            s["group_retained_over_supplied_median"] = round(statistics.median(retained), 4)
        summaries.append(s)
    fields = []
    for s in summaries:
        for k in s:
            if k not in fields: fields.append(k)
    with out_path.open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader(); w.writerows(summaries)
    return summaries


def benchmark(alt, life, out_path):
    rows = []
    cases = [
        ("alt_full_audit", alt, ["--mode", "D", "--size", "64", "--steps", "500",
         "--density", "350", "--heat", "4", "--budget", "240", "--supply-rate", "1",
         "--supply-period", "3", "--sink-rate", "1", "--sink-period", "6",
         "--every", "25", "--check"]),
        ("alt_no_step_audit", alt, ["--mode", "D", "--size", "64", "--steps", "500",
         "--density", "350", "--heat", "4", "--budget", "240", "--supply-rate", "1",
         "--supply-period", "3", "--sink-rate", "1", "--sink-period", "6",
         "--every", "25", "--no-step-audit", "--check"]),
        ("alt_no_sampling", alt, ["--mode", "D", "--size", "64", "--steps", "500",
         "--density", "350", "--heat", "4", "--budget", "240", "--supply-rate", "1",
         "--supply-period", "3", "--sink-rate", "1", "--sink-period", "6",
         "--no-sample", "--check"]),
        ("alt_no_step_audit_no_sampling", alt, ["--mode", "D", "--size", "64",
         "--steps", "500", "--density", "350", "--heat", "4", "--budget", "240",
         "--supply-rate", "1", "--supply-period", "3", "--sink-rate", "1",
         "--sink-period", "6", "--no-sample", "--no-step-audit", "--check"]),
        ("life_reference_headless", life, ["--headless", "--width", "64", "--height", "64",
         "--density", "350", "--heat", "4", "--mutation", "0", "--boundary", "closed",
         "--seed", "9", "--steps", "500", "--every", "25", "--check"]),
    ]
    for name, binp, args in cases:
        with tempfile.TemporaryDirectory(prefix="alt18b-") as tmp:
            out = pathlib.Path(tmp) / "o.csv"
            cmd = [str(binp)] + args + ["--csv", str(out)] if "life-sim" in str(binp) or name.startswith("life") else [str(binp)] + args + ["--csv", str(out)]
            cmd = [str(binp)] + args + (["--csv", str(out)] if (name.startswith("life") or "life-sim" in str(binp)) else ["--csv", str(out)])
            import time
            t0 = time.perf_counter()
            cp = subprocess.run(cmd, check=True, capture_output=True, text=True)
            dt = time.perf_counter() - t0
            with out.open(newline="") as f:
                row = list(csv.DictReader(f))[0]
        rows.append({"case": name, "seconds": round(dt, 4),
                     "seconds_per_step_us": round(dt * 1e6 / 500, 2),
                     "memory_bytes": row.get("memory_bytes", "N/A"),
                     "workspace_bytes": row.get("workspace_bytes", "N/A"),
                     "audit_ok": row.get("audit_ok", "1")})
    with out_path.open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
        w.writeheader(); w.writerows(rows)
    return rows


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--alt", type=pathlib.Path, default=pathlib.Path("build-linux/alt-sim"))
    ap.add_argument("--life", type=pathlib.Path, default=pathlib.Path("build-linux/life-sim"))
    ap.add_argument("--output", type=pathlib.Path, required=True)
    ap.add_argument("--summary", type=pathlib.Path, required=True)
    ap.add_argument("--seeds", type=int, nargs="+", default=[1, 2, 3, 4, 5])
    ap.add_argument("--conditions", nargs="+", default=list(CONDITIONS))
    ap.add_argument("--skip-orig", action="store_true")
    ap.add_argument("--benchmark", type=pathlib.Path)
    args = ap.parse_args()
    rows = []
    for name in args.conditions:
        mode, flags, _fam = CONDITIONS[name]
        for seed in args.seeds:
            rows.append(run_alt(args.alt, name, mode, flags, seed))
    if not args.skip_orig:
        for name, (kind, steps, flags) in ORIG_CONDITIONS.items():
            for seed in args.seeds:
                rows.append(run_orig(args.life, name, kind, steps, flags, seed))
    fields = ["condition", "engine", "mode"] + list(ALT_KEYS) + ["size", "steps", "seed"]
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fields, extrasaction="ignore")
        w.writeheader(); w.writerows(rows)
    summaries = summarize(rows, args.summary)
    print(f"wrote {len(rows)} runs to {args.output} ({len(summaries)} summary groups)")
    if args.benchmark:
        bench = benchmark(args.alt, args.life, args.benchmark)
        for b in bench:
            print(b)


if __name__ == "__main__":
    main()
