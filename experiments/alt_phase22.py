#!/usr/bin/env python3
"""Phase 22: methodology change, configuration space, exact trace and
external functional search for AltWorld.

This script is a bounded, reproducible external instrument around ``alt-sim``
and ``alt-search``.  It does NOT add fitness or rewards to the universe.

Sections and explicit budget:
1. Corrected abstract graph census (n=2..5, exhaustive over labelled graphs)
   separating total connected graphs from graphs satisfying each valence cap.
2. Physically realizable configuration census via ``alt-search census``
   (2D grid, orthogonal adjacency, exclusion, discrete orientations,
   valence, affinity and potential; quotient by translation and rotation).
3. Bounded functional evaluation: candidate fixtures of equal composition,
   size and total energy in identical free-matter rings, with flow/no-flow,
   different densities, perturbations and independent seeds.
4. Bounded dispersed-matter assembly probes with and without a local seed.
5. Closed-loop observer cost at different sampling frequencies.
6. Exact trace non-interference checks (hash identical with/without trace).

Budget (fixed, ~30 s on a laptop): at most 8 candidate fixtures per
condition, 5 condition blocks, 3 seeds, 120 steps, 24x24 worlds; 5 assembly
blocks with 2-3 seeds and 120 steps; 256x256 observer block only 40 steps.
"""
import argparse
import csv
import itertools
import pathlib
import statistics
import subprocess
import tempfile
import time

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent
RESULTS = HERE / "results"
OUT = RESULTS


def run_sim(sim, args, tempdir, name="sim.csv"):
    out = pathlib.Path(tempdir) / name
    subprocess.run([str(sim), *map(str, args), "--csv", str(out)],
                   check=True, capture_output=True, text=True)
    with out.open(newline="") as f:
        rows = list(csv.DictReader(f))
    if not rows:
        raise RuntimeError(f"sin filas: {sim} {args}")
    for r in rows:
        if r.get("audit_ok") != "1":
            raise RuntimeError(f"auditoria fallida: {sim} {args}")
    return rows[0]


def run_search(search, args, tempdir, name="search.csv"):
    out = pathlib.Path(tempdir) / name
    subprocess.run([str(search), *map(str, args), "--out", str(out)],
                   check=True, capture_output=True, text=True)
    with out.open(newline="") as f:
        return list(csv.DictReader(f))


def write_csv(path, rows):
    if not rows:
        return
    fields = []
    for r in rows:
        for k in r:
            if k not in fields:
                fields.append(k)
    with path.open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fields, extrasaction="ignore")
        w.writeheader()
        w.writerows(rows)


def graph_block():
    """Exhaustive labelled-graph counts separating total connected from
    connected satisfying a maximum valence cap."""
    rows = []
    for n in range(2, 6):
        edges = [(i, j) for i in range(n) for j in range(i + 1, n)]
        total_labelled = 1 << len(edges)
        conn_total = 0
        degree_hist = {}
        caps = {2: 0, 3: 0, 4: 0}
        ge3 = {2: 0, 3: 0, 4: 0}
        for mask in range(total_labelled):
            deg = [0] * n
            adj = [[] for _ in range(n)]
            for k, (a, b) in enumerate(edges):
                if mask & (1 << k):
                    deg[a] += 1
                    deg[b] += 1
                    adj[a].append(b)
                    adj[b].append(a)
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
            conn_total += 1
            md = max(deg)
            degree_hist[md] = degree_hist.get(md, 0) + 1
            for cap in caps:
                if md <= cap:
                    caps[cap] += 1
                    if md >= 3:
                        ge3[cap] += 1
        for cap in (2, 3, 4):
            rows.append({
                "n": n,
                "total_labelled_graphs": total_labelled,
                "connected_total": conn_total,
                "max_valence_cap": cap,
                "connected_satisfying_cap": caps[cap],
                "connected_degree_ge3_satisfying_cap": ge3[cap],
                "rejected_by_cap": conn_total - caps[cap],
                "connected_max_degree_exact": ";".join(
                    f"{d}:{c}" for d, c in sorted(degree_hist.items())),
            })
    return rows


def census_block(search, tempdir):
    rows = []
    for config in ("selective", "branched"):
        args = ["census", "--max-n", "5", f"--{config}"]
        data = run_search(search, args, tempdir, f"census_{config}.csv")
        for r in data:
            r["table"] = config
            rows.append(r)
    return rows


def evaluate_block(search, tempdir):
    conditions = [
        ("D_flow_density500", ["--composition", "D", "--density", "500",
                               "--excite"]),
        ("D_noflow_density500", ["--composition", "D", "--density", "500",
                                 "--no-flow"]),
        ("D_flow_density250", ["--composition", "D", "--density", "250",
                               "--excite"]),
        ("D_flow_density500_perturb", ["--composition", "D", "--density", "500",
                                       "--excite", "--disturb-at", "60",
                                       "--disturb-count", "3"]),
        ("CDDDD_flow_density500", ["--composition", "CDDDD", "--density", "500",
                                   "--excite"]),
    ]
    raw = []
    for name, cond in conditions:
        seeds = 2 if name in ("CDDDD_flow_density500",) else 3
        if name == "D_noflow_density500":
            seeds = 2
        args = ["evaluate", "--size", "5", "--budget", "8", "--steps", "120",
                "--seeds", str(seeds), "--selective"] if False else [
                "evaluate", "--size", "5", "--budget", "8", "--steps", "120",
                "--seeds", str(seeds), *cond]
        data = run_search(search, args, tempdir, f"eval_{name}.csv")
        for r in data:
            r["condition"] = name
            raw.append(r)
    summary = []
    groups = {}
    for r in raw:
        groups.setdefault((r["condition"], r["candidate"]), []).append(r)
    for (cond, cand), rs in sorted(groups.items()):
        def med(k):
            return statistics.median(int(x[k]) for x in rs)
        summary.append({
            "condition": cond,
            "candidate": cand,
            "size": rs[0]["size"],
            "edges": rs[0]["edges"],
            "cycles": rs[0]["cycles"],
            "max_degree": rs[0]["max_degree"],
            "potential": rs[0]["potential"],
            "runs": len(rs),
            "groups_med": med("groups"),
            "largest_med": med("largest"),
            "bonded_sites_med": med("bonded_sites"),
            "charge_in_groups_med": med("charge_in_groups"),
            "chem_incorporate_med": med("chem_incorporate"),
            "chem_release_med": med("chem_release"),
            "chem_transfer_from_free_med": med("chem_transfer_from_free"),
            "charge_free_to_group_med": med("charge_free_to_group"),
            "chem_catalyzed_med": med("chem_catalyzed"),
            "obs_track_created_med": med("obs_track_created"),
            "obs_track_ended_med": med("obs_track_ended"),
            "obs_track_preserved_med": med("obs_track_preserved"),
            "obs_track_new_related_later_med": med(
                "obs_track_new_related_later"),
            "candidate_present_runs": sum(int(x["candidate_present"])
                                          for x in rs),
            "audit_all_ok": all(x["audit_ok"] == "1" for x in rs),
        })
    return raw, summary


def assemble_block(search, tempdir):
    blocks = [
        ("mixed_d350_unseeded", ["--density", "350", "--types", "mixed"]),
        ("mixed_d350_seeded", ["--density", "350", "--types", "mixed",
                               "--seed"]),
        ("mixed_d350_seeded_noprebond", ["--density", "350", "--types", "mixed",
                                         "--seed", "--no-prebond"]),
        ("AB_d350_unseeded", ["--density", "350", "--types", "AB"]),
        ("mixed_d500_seeded", ["--density", "500", "--types", "mixed",
                               "--seed"]),
    ]
    raw = []
    for name, cond in blocks:
        seeds = 2 if "AB" in name else 3
        args = ["assemble", "--size", "5", "--composition", "D",
                "--steps", "120", "--seeds", str(seeds), *cond]
        data = run_search(search, args, tempdir, f"asm_{name}.csv")
        for r in data:
            r["condition"] = name
            raw.append(r)
    summary = []
    groups = {}
    for r in raw:
        groups.setdefault(r["condition"], []).append(r)
    for cond, rs in sorted(groups.items()):
        def med(k):
            return statistics.median(int(x[k]) for x in rs)
        summary.append({
            "condition": cond,
            "runs": len(rs),
            "groups_med": med("groups"),
            "largest_med": med("largest"),
            "bonded_sites_med": med("bonded_sites"),
            "branched_sites_med": med("branched_sites"),
            "distinct_sigs_med": med("distinct_sigs"),
            "candidate_present_runs": sum(int(x["candidate_present"])
                                          for x in rs),
            "obs_initial_med": med("obs_initial"),
            "obs_final_med": med("obs_final"),
            "obs_track_created_med": med("obs_track_created"),
            "obs_track_ended_med": med("obs_track_ended"),
            "obs_track_new_related_later_med": med(
                "obs_track_new_related_later"),
            "chem_incorporate_med": med("chem_incorporate"),
            "chem_transfer_from_free_med": med("chem_transfer_from_free"),
            "charge_free_to_group_med": med("charge_free_to_group"),
            "audit_all_ok": all(x["audit_ok"] == "1" for x in rs),
        })
    return raw, summary


def observer_block(sim, tempdir):
    rows = []
    for n in (64, 128, 256):
        base = ["--mode", "D", "--branched", "--alignment", "--catalysis",
                "--size", n, "--steps", "40", "--seed", "9",
                "--density", "350", "--check"]
        phys_hash = None
        for label, extra in (
            ("physics_only", []),
            ("observe_every1", ["--observe"]),
            ("observe_every5", ["--observe", "--observe-every", "5"]),
            ("observe_ids", ["--observe", "--observe-ids"]),
        ):
            t0 = time.perf_counter()
            r = run_sim(sim, base + extra, tempdir, f"obs_{n}_{label}.csv")
            elapsed = time.perf_counter() - t0
            if label == "physics_only":
                phys_hash = r["hash"]
            rows.append({
                "size": n,
                "label": label,
                "elapsed_s": f"{elapsed:.4f}",
                "hash": r["hash"],
                "obs_updates": r["obs_updates"],
                "obs_skipped_updates": r["obs_skipped_updates"],
                "obs_mem_bytes": r["obs_mem_bytes"],
                "obs_sig_comparisons": r["obs_sig_comparisons"],
                "obs_geom_comparisons": r["obs_geom_comparisons"],
                "noninterference":
                    "1" if r["hash"] == phys_hash else "0",
            })
    return rows


def trace_block(sim, tempdir):
    rows = []
    cases = [
        ("branched_random", ["--mode", "D", "--branched", "--size", "24",
                             "--steps", "60", "--seed", "4", "--density", "400",
                             "--heat", "5", "--budget", "120",
                             "--supply-rate", "2", "--supply-period", "3",
                             "--sink-rate", "1", "--sink-period", "4"]),
        ("recommended_random", ["--recommended", "--size", "24", "--steps",
                                "60", "--seed", "7", "--density", "400",
                                "--heat", "5", "--budget", "150"]),
        ("selective_random", ["--mode", "D", "--selective", "--alignment",
                              "--size", "24", "--steps", "60", "--seed", "3",
                              "--density", "400", "--heat", "5",
                              "--budget", "120", "--supply-rate", "2",
                              "--supply-period", "3", "--sink-rate", "1",
                              "--sink-period", "4"]),
        ("scenario13_disturb", ["--scenario", "13", "--steps", "80",
                                "--seed", "2", "--disturb-at", "40",
                                "--disturb-count", "4"]),
        ("scenario15", ["--scenario", "15", "--steps", "80", "--seed", "5"]),
    ]
    for name, args in cases:
        a = run_sim(sim, args + ["--check"], tempdir, f"tr_a_{name}.csv")
        b = run_sim(sim, args + ["--check", "--trace"], tempdir,
                    f"tr_b_{name}.csv")
        rows.append({
            "case": name,
            "hash_equal": "1" if a["hash"] == b["hash"] else "0",
            "trace_audit_ok": b["trace_audit_ok"],
            "trace_events": b["trace_events"],
            "trace_moves": b["trace_moves"],
            "trace_bond_formed": b["trace_bond_formed"],
            "trace_bond_broken": b["trace_bond_broken"],
            "trace_fusions": b["trace_fusions"],
            "trace_cycles_formed": b["trace_cycles_formed"],
            "trace_fragmentations": b["trace_fragmentations"],
            "trace_attachments": b["trace_attachments"],
            "trace_incorporate": b["trace_incorporate"],
            "trace_release": b["trace_release"],
            "trace_free_reaction": b["trace_free_reaction"],
            "trace_catalyzed": b["trace_catalyzed"],
            "trace_pivots": b["trace_pivots"],
            "trace_removed_sites": b["trace_removed_sites"],
            "trace_atom_a_total": b["trace_atom_a_total"],
            "trace_atom_b_total": b["trace_atom_b_total"],
            "trace_live_atom_a": b["trace_live_atom_a"],
            "trace_live_atom_b": b["trace_live_atom_b"],
        })
    return rows


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--sim", default=str(ROOT / "build-linux" / "alt-sim"))
    ap.add_argument("--search", default=str(ROOT / "build-linux" / "alt-search"))
    args = ap.parse_args()
    sim = pathlib.Path(args.sim)
    search = pathlib.Path(args.search)
    RESULTS.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="alt22-") as tmp:
        tempdir = pathlib.Path(tmp)
        graphs = graph_block()
        write_csv(RESULTS / "alt_phase22_graphs.csv", graphs)
        census = census_block(search, tempdir)
        write_csv(RESULTS / "alt_phase22_census.csv", census)
        ev_raw, ev_sum = evaluate_block(search, tempdir)
        write_csv(RESULTS / "alt_phase22_evaluate.csv", ev_raw)
        write_csv(RESULTS / "alt_phase22_evaluate_summary.csv", ev_sum)
        asm_raw, asm_sum = assemble_block(search, tempdir)
        write_csv(RESULTS / "alt_phase22_assemble.csv", asm_raw)
        write_csv(RESULTS / "alt_phase22_assemble_summary.csv", asm_sum)
        obs = observer_block(sim, tempdir)
        write_csv(RESULTS / "alt_phase22_observer.csv", obs)
        tr = trace_block(sim, tempdir)
        write_csv(RESULTS / "alt_phase22_trace.csv", tr)
    print("alt_phase22: resultados escritos en", RESULTS)


if __name__ == "__main__":
    main()
