#!/usr/bin/env python3
"""Phase 23 bounded experiments for the third engine (pc-sim).

Pre-registered specification, criteria and budget are in docs/protocelulas.md.
All worlds use the same CLI binary and exact audit; designed fixtures are
marked explicitly.  Results are written to experiments/results/pc_phase23_*.csv.
"""
import csv
import pathlib
import statistics
import subprocess
import sys
import tempfile
import time

ROOT = pathlib.Path(__file__).resolve().parent.parent
SIM = ROOT / "build-linux" / "pc-sim"
OUT = ROOT / "experiments" / "results"
TMP = pathlib.Path("/tmp/opencode/pc_phase23")
TMP.mkdir(parents=True, exist_ok=True)

FIELDS = [
    "block", "condition", "seed", "size", "steps", "density", "audit_ok",
    "hash", "occupied", "groups", "largest", "bonded_sites", "edges",
    "cycles", "membranes", "closed_membranes", "templates", "distinct_sigs",
    "internal", "potential", "heat", "charge", "active_sites", "mass",
    "reservoir_initial", "reservoir_final", "supplied", "flow_in", "flow_out",
    "energy_total", "bond_form", "bond_break", "moves", "rotations",
    "cycle_zw", "cycle_wz", "cycle_rej", "cycle_spent_charge",
    "charge_spent_bonds", "charge_to_heat", "charge_shared", "heat_diffused",
    "heat_blocked", "charge_blocked", "supply_attempts", "supply_delivered",
    "supply_rejected_full", "supply_rejected_reservoir",
    "supply_rejected_ineligible", "supply_rejected_limit", "sink_units",
    "copy_attempts", "copy_success", "copy_rej_template", "copy_rej_energy",
    "copy_rej_site", "template_bond_form", "template_bond_break",
    "events_total", "memory_bytes",
]


def run(args, tag):
    out = TMP / f"{tag}.csv"
    cmd = [str(SIM), *map(str, args), "--check", "--csv", str(out)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        raise RuntimeError(f"{cmd}: {r.stderr}")
    with out.open(newline="") as f:
        return list(csv.DictReader(f))[0]


def row(block, cond, seed, args, extra=None):
    r = run(args, f"{block}_{cond}_{seed}")
    d = {"block": block, "condition": cond, "seed": seed}
    for k in FIELDS[3:]:
        d[k] = r.get(k, "")
    if extra:
        d.update(extra)
    return d


def write_csv(name, rows):
    path = OUT / name
    keys = list(rows[0].keys())
    for r in rows:
        for k in r:
            if k not in keys:
                keys.append(k)
    with path.open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=keys, extrasaction="ignore")
        w.writeheader()
        for r in rows:
            w.writerow({k: r.get(k, "") for k in keys})


def summarize(A, B, C, D):
    """Per-condition medians and pre-registered criterion counts (docs)."""
    from collections import defaultdict
    keys = ["occupied", "groups", "largest", "bonded_sites", "edges", "cycles",
            "membranes", "closed_membranes", "templates", "distinct_sigs",
            "heat", "charge", "active_sites", "supplied", "bond_form",
            "bond_break", "moves", "cycle_zw", "cycle_wz", "copy_attempts",
            "copy_success", "copy_rej_template", "copy_rej_energy",
            "heat_diffused", "heat_blocked", "charge_blocked", "sink_units"]
    out = []
    for block, rows in (("A", A), ("B", B), ("C", C)):
        by = defaultdict(list)
        for r in rows:
            by[r["condition"]].append(r)
        for cond, rs in by.items():
            d = {"block": block, "condition": cond, "n": len(rs),
                 "audit_all": int(all(r["audit_ok"] == "1" for r in rs))}
            for k in keys:
                vals = [float(r[k]) for r in rs]
                d[k + "_med"] = statistics.median(vals)
            n = len(rs)
            triple = 0.0
            c1 = c2 = c4 = c5 = 0
            for r in rs:
                ci = [float(r[k]) for k in keys]
                _ = ci
                if float(r["closed_membranes"]) >= 1:
                    c1 += 1
                if (float(r["supplied"]) > 0 and float(r["cycle_zw"]) > 0
                        and float(r["cycle_wz"]) > 0):
                    c2 += 1
                bs = float(r["bonded_sites"])
                if (bs > 0 and float(r["bond_break"]) > 0
                        and float(r["moves"]) > 0
                        and (float(r["bond_form"]) + float(r["bond_break"]))
                        / (bs + 1) >= 1):
                    c4 += 1
                if (float(r["copy_success"]) >= 2
                        and float(r["templates"]) >= 1):
                    c5 += 1
            maj = (n + 1) // 2
            d["C1_seeds"] = c1
            d["C2_seeds"] = c2
            d["C4_seeds"] = c4
            d["C5_seeds"] = c5
            d["C1_majority"] = int(c1 >= maj)
            d["C2_majority"] = int(c2 >= maj)
            d["C4_majority"] = int(c4 >= maj)
            d["C5_majority"] = int(c5 >= maj)
            out.append(d)
    # C3 paired maintenance: full_flow vs full_no_flow per seed.
    flow = {r["seed"]: r for r in C if r["condition"] == "full_flow"}
    nof = {r["seed"]: r for r in C if r["condition"] == "full_no_flow"}
    c3_adv = 0
    for s in flow:
        bf = float(flow[s]["bonded_sites"])
        bn = float(nof[s]["bonded_sites"])
        if bf >= 1.5 * max(bn, 1) and bf >= 8:
            c3_adv += 1
    mid = {r["seed"]: r for r in D if r["condition"] == "flow_then_cut_mid"}
    end = {r["seed"]: r for r in D if r["condition"] == "flow_then_cut_end"}
    c3_cut = 0
    for s in mid:
        bm = float(mid[s]["bonded_sites"])
        be = float(end[s]["bonded_sites"])
        if bm > 0 and be >= 0.5 * bm and be >= 6:
            c3_cut += 1
    out.append({"block": "C3", "condition": "flow_vs_no_flow_advantage",
                "n": len(flow), "C3_advantage_seeds": c3_adv,
                "C3_advantage_majority": int(c3_adv >= (len(flow) + 1) // 2)})
    out.append({"block": "C3", "condition": "supply_cut_persistence",
                "n": len(mid), "C3_cut_seeds": c3_cut,
                "C3_cut_majority": int(c3_cut >= (len(mid) + 1) // 2)})
    write_csv("pc_phase23_summary.csv", out)
    return out


def main():
    seeds = [1, 2, 3, 4, 5]
    # Block A: mechanism validation with designed positive-control fixtures.
    A = []
    for seed in seeds:
        ring = ["--size", "16", "--steps", "120", "--seed", seed,
                "--density", "100", "--composition", "XYZ", "--heat", "8",
                "--charge", "2", "--fixture", "ring", "--budget", "30",
                "--supply-rate", "2", "--supply-period", "2",
                "--sink-rate", "1", "--sink-period", "4", "--no-cycle"]
        A.append(row("A", "ring_flux_selective", seed, ring))
        A.append(row("A", "ring_no_flux", seed, [*ring, "--no-flux"]))
        A.append(row("A", "ring_dynamic_break", seed,
                     ["--size", "16", "--steps", "120", "--seed", seed,
                      "--density", "0", "--fixture", "ring", "--break", "12",
                      "--form", "20", "--move", "0", "--rotate", "0",
                      "--no-cycle"]))
        cyc = ["--size", "12", "--steps", "100", "--seed", seed,
               "--density", "0", "--fixture", "cycle", "--cycle-rate", "50",
               "--budget", "40", "--supply-rate", "1", "--supply-period", "2"]
        A.append(row("A", "cycle_on", seed, cyc))
        A.append(row("A", "cycle_off", seed, [*cyc, "--no-cycle"]))
        tpl = ["--size", "12", "--steps", "100", "--seed", seed,
               "--density", "0", "--fixture", "template", "--budget", "40",
               "--supply-rate", "2", "--supply-period", "1", "--form", "20",
               "--break", "0", "--copy", "50", "--move", "0", "--rotate", "0"]
        A.append(row("A", "template_copy_on", seed, tpl))
        A.append(row("A", "template_copy_off", seed, [*tpl, "--no-copy"]))
        A.append(row("A", "template_off", seed, [*tpl, "--no-template"]))
        A.append(row("A", "template_dispersed_no_charge", seed,
                     ["--size", "12", "--steps", "100", "--seed", seed,
                      "--density", "300", "--composition", "PQ", "--form",
                      "20", "--break", "0", "--copy", "50", "--move", "0",
                      "--rotate", "0"]))
        A.append(row("A", "cycle_dispersed_on", seed,
                     ["--size", "16", "--steps", "100", "--seed", seed,
                      "--density", "200", "--composition", "Z", "--budget",
                      "60", "--supply-rate", "3", "--supply-period", "2",
                      "--cycle-rate", "40", "--no-membrane", "--no-template",
                      "--no-copy"]))
    write_csv("pc_phase23_mechanisms.csv", A)

    # Block B: partial/full combinations in dispersed worlds (no fixture).
    toggles = {
        "none": ["--no-membrane", "--no-cycle", "--no-template", "--no-copy",
                 "--no-flux"],
        "boundary_only": ["--no-cycle", "--no-template", "--no-copy"],
        "cycle_only": ["--no-membrane", "--no-template", "--no-copy"],
        "info_only": ["--no-membrane", "--no-cycle"],
        "boundary_cycle": ["--no-template", "--no-copy"],
        "boundary_info": ["--no-cycle"],
        "cycle_info": ["--no-membrane"],
        "full": [],
    }
    base = ["--size", "24", "--steps", "160", "--density", "250",
            "--composition", "XYZPQW", "--heat", "1", "--charge", "1",
            "--budget", "80", "--supply-rate", "2", "--supply-period", "2",
            "--sink-rate", "1", "--sink-period", "4"]
    B = []
    for cond, off in toggles.items():
        for seed in seeds:
            B.append(row("B", cond, seed,
                         [*base, "--seed", seed, *off]))
    write_csv("pc_phase23_matrix.csv", B)

    # Block C: spontaneous dispersed worlds and rule-off controls.
    C = []
    conds = {
        "full_flow": [],
        "full_no_flow": ["--no-supply", "--no-sink"],
        "no_membrane": ["--no-membrane"],
        "no_cycle": ["--no-cycle"],
        "no_template": ["--no-template", "--no-copy"],
        "density_150": ["--density", "150"],
        "density_400": ["--density", "400"],
    }
    for cond, extra in conds.items():
        for seed in seeds:
            args = [*base, "--steps", "200", "--seed", seed, *extra]
            if cond == "full_no_flow":
                args = [*args, "--budget", "0"]
            C.append(row("C", cond, seed, args))
    write_csv("pc_phase23_spontaneous.csv", C)

    # Block D: maintenance and supply removal (saved mid state, reloaded).
    D = []
    for seed in seeds:
        mid_args = [*base, "--steps", "120", "--seed", seed]
        mid = row("D", "flow_then_cut_mid", seed, mid_args)
        D.append(mid)
        save = TMP / f"cut_{seed}.pcsave"
        run([*mid_args, "--save", str(save)], f"cut_save_{seed}")
        after = row("D", "flow_then_cut_end", seed,
                    ["--load", str(save), "--size", "24", "--steps", "120",
                     "--seed", seed, "--density", "250", "--no-supply",
                     "--no-sink"])
        D.append(after)
    write_csv("pc_phase23_maintenance.csv", D)

    # Block E: performance, determinism and save/load round trip.
    E = []
    for size in (32, 64, 128):
        args = ["--size", size, "--steps", "100", "--seed", "11",
                "--density", "250", "--composition", "XYZPQW", "--heat", "1",
                "--charge", "1", "--budget", "100", "--supply-rate", "2",
                "--supply-period", "2", "--sink-rate", "1", "--sink-period", "4"]
        hashes = []
        times = []
        for rep in (1, 2):
            t0 = time.perf_counter()
            r = row("E", f"size_{size}", f"{rep}", args)
            times.append(time.perf_counter() - t0)
            hashes.append(r["hash"])
        r["rep_seconds"] = f"{min(times):.4f}"
        r["deterministic"] = "1" if hashes[0] == hashes[1] else "0"
        E.append(r)
    # save/load round trip at size 24, 50 steps
    base_rt = [*base, "--steps", "50", "--seed", "9"]
    full_rt = row("E", "roundtrip_full", "9",
                  [*base_rt, "--steps", "100"])
    save_rt = TMP / "roundtrip.pcsave"
    run([*base_rt, "--save", str(save_rt)], "rt_save")
    resumed = row("E", "roundtrip_resumed", "9",
                  ["--load", str(save_rt), "--steps", "50"])
    resumed["deterministic"] = "1" if resumed["hash"] == full_rt["hash"] else "0"
    E.extend([full_rt, resumed])
    write_csv("pc_phase23_benchmark.csv", E)
    S = summarize(A, B, C, D)
    print("pc_phase23: mechanisms", len(A), "matrix", len(B),
          "spontaneous", len(C), "maintenance", len(D), "benchmark", len(E),
          "summary", len(S))


if __name__ == "__main__":
    main()
