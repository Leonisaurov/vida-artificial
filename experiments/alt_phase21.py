#!/usr/bin/env python3
"""Phase 21 experiments for the second engine (``alt-sim``).

* Graph-level possibility analysis: what connected topologies are possible
  under a maximum valence of 2 (phase-20 selective model) versus the compact
  branched table (valences 3, 3, 2 and 4).  Enumerates all connected simple
  graphs on 4 and 5 labelled vertices; no simulation needed for impossibilities.
* Dynamic assembly: branched scenarios 13 (preformed star seed) and 14
  (identical matter without seed bonds), 5 seeds.
* Functional comparison: branched star (15) versus linear chain (16) with the
  same composition, size, bond count/weight and total energy, 5 seeds.  The
  comparison is descriptive: size/diversity alone is not functional advantage.
* Observer cost and non-interference in 64x64, 128x128 and 256x256, with the
  physics identical with and without observer/particle IDs.

Nothing here claims life, replication, heredity or evolution.
"""
import argparse
import collections
import csv
import itertools
import pathlib
import statistics
import subprocess
import tempfile
import time

HERE = pathlib.Path(__file__).resolve().parent


def run(binary, args, tempdir, name="out.csv"):
    out = pathlib.Path(tempdir) / name
    cmd = [str(binary)] + [str(x) for x in args] + ["--csv", str(out)]
    cp = subprocess.run(cmd, check=True, capture_output=True, text=True)
    with out.open(newline="") as f:
        rows = list(csv.DictReader(f))
    if not rows:
        raise RuntimeError(f"sin filas: {cmd} {cp.stdout} {cp.stderr}")
    row = rows[0]
    if row.get("audit_ok") != "1":
        raise RuntimeError(f"auditoria fallida: {cmd}")
    return row


def as_int(row, key):
    v = row.get(key, "")
    if v in ("", "N/A"):
        return None
    return int(float(v))


def write_csv(path, rows, fields=None):
    if not rows:
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    fields = fields or list(rows[0].keys())
    with path.open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fields, extrasaction="ignore")
        w.writeheader()
        w.writerows(rows)


def graph_analysis(filtered_edges, max_n):
    """Enumerate connected simple graphs on n labelled vertices.

    Returns counts by (n, edges, max_degree, cycles, branched) and totals for
    each degree cap.  For n=5 there are 1024 labelled graphs per cap.
    """
    rows = []
    for n in range(2, max_n + 1):
        edges = [(i, j) for i in range(n) for j in range(i + 1, n)]
        total = conn = 0
        by = collections.Counter()
        for mask in range(1 << len(edges)):
            total += 1
            deg = [0] * n
            adj = [[] for _ in range(n)]
            m = 0
            for k, (a, b) in enumerate(edges):
                if mask & (1 << k):
                    m += 1
                    deg[a] += 1
                    deg[b] += 1
                    adj[a].append(b)
                    adj[b].append(a)
            # connectivity
            seen = {0}
            stack = [0]
            while stack:
                u = stack.pop()
                for v in adj[u]:
                    if v not in seen:
                        seen.add(v)
                        stack.append(v)
            if len(seen) != n:
                continue
            conn += 1
            md = max(deg)
            if md > filtered_edges:
                continue
            cycles = m - n + 1
            by[(m, md, cycles, int(md >= 3))] += 1
        for (m, md, cyc, br), count in sorted(by.items()):
            rows.append({
                "max_valence": filtered_edges, "n": n, "edges": m,
                "max_degree": md, "cycles": cyc, "branched": br,
                "labelled_connected": count,
            })
        rows.append({
            "max_valence": filtered_edges, "n": n, "edges": "TOTAL",
            "max_degree": "", "cycles": "", "branched": "",
            "labelled_connected": conn,
        })
    return rows


def chemistry_table():
    # arm directions N,E,S,W; values 1 donor, 3 acceptor, 2 weak.
    arms = {
        "A": (1, 1, 1, 0),
        "B": (3, 3, 2, 0),
        "C": (1, 3, 0, 0),
        "D": (1, 3, 2, 2),
    }
    rows = []
    for name, a in arms.items():
        rows.append({
            "type": name, "valence": sum(1 for x in a if x),
            "arms": "".join(str(x) for x in a),
            "donor_1": a.count(1), "weak_2": a.count(2),
            "acceptor_3": a.count(3),
            "weighted_bonds_total": sum(
                3 if x == 1 else 1 if x == 2 else 0 for x in a),
        })
    return rows


def dynamic_block(binary, tmp, seeds, steps):
    rows = []
    for sc, kind in ((13, "preformed_star_seed"),
                     (14, "dispersed_no_seed")):
        for seed in seeds:
            r = run(binary, ["--scenario", sc, "--steps", steps, "--seed", seed,
                             "--check", "--observe", "--observe-ids"], tmp,
                    f"d{sc}_{seed}.csv")
            rows.append({
                "scenario": sc, "kind": kind, "seed": seed,
                "groups": r["groups"], "largest": r["largest"],
                "bonded_sites": r["bonded_sites"], "edges": r["edges"],
                "max_degree": r["max_degree"], "branched": r["branched"],
                "cycles": r["cycles"], "energy_total": r["energy_total"],
                "obs_initial": r["obs_initial"], "obs_final": r["obs_final"],
                "track_created": r["obs_track_created"],
                "track_ended": r["obs_track_ended"],
                "track_active": r["obs_track_active"],
                "track_preserved": r["obs_track_preserved"],
                "track_grew": r["obs_track_grew"],
                "track_shrank": r["obs_track_shrank"],
                "track_fragmented": r["obs_track_fragmented"],
                "track_merged": r["obs_track_merged"],
                "track_new_related_later":
                    r["obs_track_new_related_later"],
                "track_new_independent": r["obs_track_new_independent"],
                "enclosed_regions": r["obs_enclosed_regions"],
                "pid_assigned": r["obs_pid_assigned"],
                "pid_carried": r["obs_pid_carried"],
                "pid_moved": r["obs_pid_moved"],
                "prov_inherited": r["obs_prov_inherited"],
                "prov_new": r["obs_prov_new"],
                "bond_form": r["bond_form"], "bond_break": r["bond_break"],
                "audit_ok": r["audit_ok"],
            })
    return rows


def functional_block(binary, tmp, seeds, steps):
    rows = []
    for sc, kind in ((15, "branched_star"),
                     (16, "linear_chain")):
        for seed in seeds:
            for horizon in (0, steps):
                r = run(binary, ["--scenario", sc, "--steps", horizon,
                                 "--seed", seed, "--check", "--observe",
                                 "--observe-ids"], tmp,
                        f"f{sc}_{seed}_{horizon}.csv")
                rows.append({
                    "scenario": sc, "kind": kind, "seed": seed,
                    "steps": horizon,
                    "occupied": r["occupied"], "groups": r["groups"],
                    "largest": r["largest"],
                    "bonded_sites": r["bonded_sites"],
                    "edges": r["edges"], "max_degree": r["max_degree"],
                    "branched": r["branched"],
                    "energy_total": r["energy_total"],
                    "internal": r["internal"], "heat": r["heat"],
                    "charge": r["charge"],
                    "charge_in_groups": r["charge_in_groups"],
                    "charge_in_free": r["charge_in_free"],
                    "potential_energy": r["potential_energy"],
                    "supplied": r["supplied"],
                    "excitation_energy": r["excitation_energy"],
                    "chem_incorporate": r["chem_incorporate"],
                    "chem_release": r["chem_release"],
                    "chem_exchange": r["chem_exchange"],
                    "chem_transfer": r["chem_transfer"],
                    "chem_relax": r["chem_relax"],
                    "chem_align": r["chem_align"],
                    "bond_form": r["bond_form"],
                    "bond_break": r["bond_break"],
                    "track_active": r["obs_track_active"],
                    "track_preserved": r["obs_track_preserved"],
                    "track_ended": r["obs_track_ended"],
                    "track_grew": r["obs_track_grew"],
                    "track_shrank": r["obs_track_shrank"],
                    "track_mean_life_x100":
                        r["obs_track_mean_life_x100"],
                    "track_max_age": r["obs_track_max_age"],
                    "enclosed_regions": r["obs_enclosed_regions"],
                    "pid_assigned": r["obs_pid_assigned"],
                    "pid_carried": r["obs_pid_carried"],
                    "audit_ok": r["audit_ok"],
                })
    return rows


def observer_block(binary, tmp, sizes, steps, seed=9):
    rows = []
    for size in sizes:
        base = ["--mode", "D", "--size", size, "--steps", steps,
                "--seed", seed, "--density", "350", "--branched"]
        hashes = {}
        for label, extra in (
                ("physics_only", []),
                ("observer", ["--observe"]),
                ("observer_ids", ["--observe", "--observe-ids"])):
            t0 = time.perf_counter()
            r = run(binary, base + extra, tmp, f"p{size}_{label}.csv")
            elapsed = time.perf_counter() - t0
            hashes[label] = r["hash"]
            rows.append({
                "size": size, "steps": steps, "label": label,
                "elapsed_s": round(elapsed, 4),
                "hash": r["hash"], "audit_ok": r["audit_ok"],
                "groups": r["groups"], "distinct_sigs": r["distinct_sigs"],
                "obs_updates": r["obs_updates"],
                "obs_mem_bytes": r["obs_mem_bytes"],
                "obs_sig_comparisons": r["obs_sig_comparisons"],
                "obs_geom_comparisons": r["obs_geom_comparisons"],
                "obs_history_classes": r["obs_history_classes"],
                "obs_track_active": r["obs_track_active"],
                "obs_track_created": r["obs_track_created"],
                "pid_assigned": r["obs_pid_assigned"],
            })
        same = int(hashes["physics_only"] == hashes["observer"] ==
                   hashes["observer_ids"])
        for row in rows[-3:]:
            row["noninterference"] = same
    return rows


def summarize(rows, keys, metrics):
    grouped = collections.defaultdict(list)
    for r in rows:
        grouped[tuple(r[k] for k in keys)].append(r)
    out = []
    for key, group in grouped.items():
        item = dict(zip(keys, key))
        for m in metrics:
            vals = [as_int(r, m) for r in group]
            vals = [v for v in vals if v is not None]
            item[m] = round(statistics.median(vals), 2) if vals else ""
        item["n"] = len(group)
        item["all_audit_ok"] = int(all(r["audit_ok"] == "1" for r in group))
        out.append(item)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--binary", default=str(HERE.parent / "build-linux/alt-sim"))
    ap.add_argument("--output", default=str(HERE / "results"))
    ap.add_argument("--seeds", default="1,2,3,4,5")
    ap.add_argument("--steps", type=int, default=120)
    ap.add_argument("--perf-steps", type=int, default=40)
    args = ap.parse_args()
    binary = pathlib.Path(args.binary).resolve()
    seeds = [int(s) for s in args.seeds.split(",")]
    out = pathlib.Path(args.output)

    # Graph possibility analysis (no simulation required).
    graph_rows = []
    graph_rows += graph_analysis(2, 5)
    graph_rows += graph_analysis(4, 5)
    write_csv(out / "alt_phase21_graphs.csv", graph_rows)
    write_csv(out / "alt_phase21_chemistry.csv", chemistry_table())

    with tempfile.TemporaryDirectory(prefix="altp21-") as tmp:
        dyn = dynamic_block(binary, tmp, seeds, args.steps)
        write_csv(out / "alt_phase21_dynamic.csv", dyn)
        dyn_metrics = ["groups", "largest", "bonded_sites", "edges",
                       "max_degree", "branched", "cycles", "obs_final",
                       "track_created", "track_ended", "track_active",
                       "track_preserved", "track_grew", "track_shrank",
                       "track_fragmented", "track_merged",
                       "track_new_related_later", "track_new_independent",
                       "enclosed_regions", "pid_assigned", "pid_carried",
                       "pid_moved", "prov_inherited", "prov_new",
                       "bond_form", "bond_break"]
        write_csv(out / "alt_phase21_dynamic_summary.csv",
                  summarize(dyn, ["scenario", "kind"], dyn_metrics))

        fun = functional_block(binary, tmp, seeds, args.steps)
        write_csv(out / "alt_phase21_functional.csv", fun)
        fun_metrics = ["occupied", "groups", "largest", "bonded_sites",
                       "edges", "max_degree", "energy_total", "internal",
                       "heat", "charge", "charge_in_groups", "charge_in_free",
                       "potential_energy", "supplied", "excitation_energy",
                       "chem_incorporate", "chem_release", "chem_exchange",
                       "chem_transfer", "chem_relax", "chem_align",
                       "bond_form", "bond_break", "track_active",
                       "track_preserved", "track_ended", "track_grew",
                       "track_shrank", "track_mean_life_x100",
                       "track_max_age", "enclosed_regions",
                       "pid_assigned", "pid_carried"]
        write_csv(out / "alt_phase21_functional_summary.csv",
                  summarize(fun, ["scenario", "kind", "steps"], fun_metrics))

        perf = observer_block(binary, tmp, (64, 128, 256), args.perf_steps)
        write_csv(out / "alt_phase21_observer.csv", perf)

    print("phase21 graphs:", len(graph_rows), "rows")
    print("phase21 dynamic:", len(dyn), "runs")
    print("phase21 functional:", len(fun), "runs")
    print("phase21 observer:", len(perf), "runs")
    print("resultados en", out)


if __name__ == "__main__":
    main()
