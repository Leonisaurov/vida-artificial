#!/usr/bin/env python3
"""Phase 24 scientific audit of PCWorld using read-only --audit-out instrumentation.

Compares:
  1. Tangential conduction along bonded X/Y vs transversal flow across walls.
  2. Ordinary Q-Q bonding (pc_try_bond) vs template-assisted Q-Q (pc_try_copy)
     under equivalent conditions, including absence of P without disabling
     template_bonds.
  3. Geometric cycle_membranes vs physically enclosing_membranes.
"""
import csv
import pathlib
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
SIM = pathlib.Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else ROOT / "build-linux" / "pc-sim"
OUT_CSV = ROOT / "experiments" / "results" / "pc_phase24_audit.csv"


def run_case(tmp, label, args):
    csv_path = pathlib.Path(tmp) / f"{label}.csv"
    aud_path = pathlib.Path(tmp) / f"{label}.audit.csv"
    cmd = [str(SIM), *map(str, args), "--csv", str(csv_path), "--audit-out", str(aud_path), "--check"]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        raise RuntimeError(f"{label} failed: {r.stderr}")
    main_row = list(csv.DictReader(csv_path.open(newline="")))[0]
    aud_row = list(csv.DictReader(aud_path.open(newline="")))[0]
    assert aud_row["audit_ok"] == "1"
    return {
        "case": label,
        "seed": main_row["seed"],
        "closed_membranes": main_row["closed_membranes"],
        "cycle_membranes": aud_row["cycle_membranes"],
        "enclosing_membranes": aud_row["enclosing_membranes"],
        "interior_sites": aud_row["interior_sites"],
        "along_membrane_edges": aud_row["along_membrane_edges"],
        "interior_boundary_edges": aud_row["interior_boundary_edges"],
        "heat_along_membrane": aud_row["heat_along_membrane"],
        "heat_blocked_along": aud_row["heat_blocked_along"],
        "heat_across_wall_in": aud_row["heat_across_wall_in"],
        "heat_across_wall_out": aud_row["heat_across_wall_out"],
        "heat_blocked_across": aud_row["heat_blocked_across"],
        "charge_along_membrane": aud_row["charge_along_membrane"],
        "charge_blocked_along": aud_row["charge_blocked_along"],
        "charge_across_wall": aud_row["charge_across_wall"],
        "qq_bond_ordinary": aud_row["qq_bond_ordinary"],
        "qq_bond_template_copy": aud_row["qq_bond_template_copy"],
        "pq_bond_ordinary": aud_row["pq_bond_ordinary"],
        "copy_attempts": main_row["copy_attempts"],
        "copy_success": main_row["copy_success"],
        "template_bond_form": main_row["template_bond_form"],
        "audit_ok": aud_row["audit_ok"],
        "hash": aud_row["hash"],
    }


def main():
    rows = []
    with tempfile.TemporaryDirectory(prefix="pc24-") as tmp:
        # 1. Tangential vs transversal flux in ring fixture (with surrounding hot matter)
        for seed in (1, 2, 3, 4, 5):
            base_ring = [
                "--size", "16", "--steps", "120", "--seed", seed,
                "--fixture", "ring", "--density", "120", "--composition", "XYZ",
                "--heat", "8", "--charge", "3", "--break", "0",
                "--diffuse", "50", "--share", "50", "--move", "10", "--rotate", "0",
            ]
            rows.append(run_case(tmp, f"ring_selective_s{seed}", base_ring))
            rows.append(run_case(tmp, f"ring_no_flux_s{seed}", [*base_ring, "--no-flux"]))

        # 2. Ordinary Q-Q vs template-assisted Q-Q under equivalent conditions
        for seed in (1, 2, 3, 4, 5):
            # (a) Pure Q dispersed, NO P template present, template_bonds ON
            rows.append(run_case(tmp, f"qq_only_no_p_s{seed}", [
                "--size", "16", "--steps", "120", "--seed", seed,
                "--density", "250", "--composition", "Q", "--charge", "4",
                "--form", "15", "--break", "4", "--copy", "15",
                "--move", "15", "--rotate", "15",
            ]))
            # (b) Pure Q dispersed, template_bonds OFF (shows it kills ordinary Q-Q too)
            rows.append(run_case(tmp, f"qq_only_notpl_flag_s{seed}", [
                "--size", "16", "--steps", "120", "--seed", seed,
                "--density", "250", "--composition", "Q", "--charge", "4",
                "--form", "15", "--break", "4", "--copy", "15", "--no-template",
                "--move", "15", "--rotate", "15",
            ]))
            # (c) P+Q dispersed, template_copy OFF (ordinary bonding only)
            rows.append(run_case(tmp, f"pq_dispersed_nocopy_s{seed}", [
                "--size", "16", "--steps", "120", "--seed", seed,
                "--density", "250", "--composition", "PQ", "--charge", "4",
                "--form", "15", "--break", "4", "--no-copy",
                "--move", "15", "--rotate", "15",
            ]))
            # (d) P+Q dispersed, template_copy ON
            rows.append(run_case(tmp, f"pq_dispersed_copy_s{seed}", [
                "--size", "16", "--steps", "120", "--seed", seed,
                "--density", "250", "--composition", "PQ", "--charge", "4",
                "--form", "15", "--break", "4", "--copy", "15",
                "--move", "15", "--rotate", "15",
            ]))
            # (e) Designed template fixture, copy ON vs OFF
            tpl_base = [
                "--size", "12", "--steps", "100", "--seed", seed,
                "--fixture", "template", "--density", "0",
                "--budget", "40", "--supply-rate", "2", "--supply-period", "1",
                "--form", "10", "--break", "0", "--move", "0", "--rotate", "0",
            ]
            rows.append(run_case(tmp, f"fixture_tpl_copy_on_s{seed}", [*tpl_base, "--copy", "60"]))
            rows.append(run_case(tmp, f"fixture_tpl_copy_off_s{seed}", [*tpl_base, "--no-copy"]))

        # 3. Cycle vs enclosing membrane in high-density X/Y dispersed worlds
        for seed in (1, 2, 3, 4, 5):
            rows.append(run_case(tmp, f"xy_high_density_s{seed}", [
                "--size", "20", "--steps", "160", "--seed", seed,
                "--density", "500", "--composition", "XY",
                "--form", "20", "--break", "4", "--move", "10", "--rotate", "20",
            ]))

    OUT_CSV.parent.mkdir(parents=True, exist_ok=True)
    with OUT_CSV.open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
        w.writeheader()
        w.writerows(rows)

    print(f"Wrote {len(rows)} rows to {OUT_CSV}")
    # Print compact summary by condition prefix
    groups = {}
    for r in rows:
        g = r["case"].rsplit("_s", 1)[0]
        groups.setdefault(g, []).append(r)
    for g, rs in groups.items():
        def med(k):
            vals = sorted(int(x[k]) for x in rs)
            return vals[len(vals) // 2]
        print(
            f"{g:24s} | cyc={med('cycle_membranes')} enc={med('enclosing_membranes')} "
            f"int={med('interior_sites'):2d} | h_along={med('heat_along_membrane'):3d} "
            f"h_blk_al={med('heat_blocked_along'):3d} h_acr={med('heat_across_wall_in'):3d}/{med('heat_across_wall_out'):3d} "
            f"h_blk_ac={med('heat_blocked_across')} | qq_ord={med('qq_bond_ordinary'):2d} "
            f"qq_copy={med('qq_bond_template_copy')} pq_ord={med('pq_bond_ordinary'):2d}"
        )


if __name__ == "__main__":
    main()
