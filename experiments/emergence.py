#!/usr/bin/env python3
"""Pre-registered experiment for structural persistence, maintenance and
structural replication in dispersed worlds.

The criteria below are fixed before interpreting the reference batch. A pilot
run showed that matching only the signature of dimers/trimers counts ordinary
independent bonding, so signature recurrence is reported separately from the
conservative structural replication criterion.

1. Persistence (position-independent): a group of linked sites at sample t is
   persistent if a group with the same structural signature (counts of site
   type/degree and edge type pairs, independent of position) exists at t-1.
2. Maintenance: a persistent group has size >= 2 and keeps its signature.
   Spatial overlap is reported separately but is not required for persistence.
3. Signature recurrence (descriptive, not replication): a new group of size >= 2
   appears with a signature already seen in previous samples, without spatial
   overlap. Simple dimers and trimers can satisfy this by independent bonding,
   so this is reported only as recurrence.
4. Candidate structural replication (conservative, spontaneous dispersed or
   collective worlds only): an unmatched new group of size >= 4 has the same
   signature as the only group with that signature in the previous sample; that
   parent signature was present for >= 3 consecutive previous samples and its
   parent group is still present at t; the new group has Jaccard < 0.2 with
   every previous group of that signature; the number of groups with that
   signature increases; and no R replicators or copy control are active.
5. Confirmed structural replication: a candidate that also persists (same
   signature exists) at the following sample. This is a conservative structural
   criterion, not a claim about living organisms.
6. Control with programmed copy is run separately and excluded from the
   spontaneous-replication count; its births are reported as control births.
7. Ex-post complexity diagnostic: the number of candidates with >= 6 sites is
   reported. Small trees (4-5 sites) are compatible with independent formation
   and are not interpreted as replication.
8. Component turnover: mean number of sites whose type or bond mask changed
   between consecutive samples (descriptive, not a fitness metric).
9. Exploratory functional recovery: paired final group/bond ratio of the
   disturbed collective condition relative to the undisturbed collective
   baseline at the same seed. It is not a full functional recovery test.
"""
import argparse
import collections
import csv
import json
import pathlib
import statistics
import subprocess
import tempfile

from run import groups as linked_groups, read_frame


def group_records(width, height, boundary, types, bonds):
    labels, sizes = linked_groups(width, height, boundary, types, bonds)
    members = [set() for _ in sizes]
    sigs = [collections.Counter() for _ in sizes]
    for i, label in enumerate(labels):
        if label < 0:
            continue
        members[label].add(i)
        sigs[label][("site", types[i], bonds[i].bit_count())] += 1
        x, y = i % width, i // width
        for bit, nx, ny in ((2, x + 1, y), (4, x, y + 1)):
            if not (bonds[i] & bit):
                continue
            if boundary == 0:
                nx, ny = nx % width, ny % height
            else:
                if not (0 <= nx < width and 0 <= ny < height):
                    raise ValueError("invalid edge")
            j = ny * width + nx
            a, b = sorted((types[i], types[j]))
            sigs[label][("edge", a, b)] += 1
    records = []
    for label, size in enumerate(sizes):
        records.append({"label": label, "size": size, "members": members[label],
                        "signature": tuple(sorted(sigs[label].items()))})
    return records


def jaccard(a, b):
    if not a or not b:
        return 0.0
    return len(a & b) / len(a | b)


def evaluate(frames, spontaneous=True):
    prev = []
    prev_types = None
    prev_bonds = None
    sig_streaks = collections.Counter()
    max_streak = 0
    persistent_total = 0
    maintained_total = 0
    samples = 0
    type_changes_total = 0
    bond_changes_total = 0
    recurrence_events = 0
    candidates = []
    pending_candidates = []
    confirmed = 0
    for path in sorted(frames):
        tick, width, height, boundary, types, bonds, _genes = read_frame(path)
        if prev_types is not None:
            type_changes_total += sum(a != b for a, b in zip(prev_types, types))
            bond_changes_total += sum(a != b for a, b in zip(prev_bonds, bonds))
        prev_types, prev_bonds = types, bonds
        current = group_records(width, height, boundary, types, bonds)
        samples += 1
        prev_by_sig = collections.defaultdict(list)
        for g in prev:
            prev_by_sig[g["signature"]].append(g)
        cur_by_sig = collections.defaultdict(list)
        for g in current:
            cur_by_sig[g["signature"]].append(g)

        # Confirmation of strict candidates from the previous transition.
        still = []
        for c in pending_candidates:
            if cur_by_sig.get(c["signature"]):
                confirmed += 1
            else:
                still.append(c)
        pending_candidates = still

        # One-to-one matching by identical signature, preferring spatial overlap.
        matched_prev = set()
        group_match = {}
        for idx, g in enumerate(current):
            sig = g["signature"]
            pool = [p for p in prev_by_sig.get(sig, []) if id(p) not in matched_prev]
            matched = None
            best = -1.0
            for p in pool:
                j = jaccard(g["members"], p["members"])
                if j > best:
                    best = j
                    matched = p
            if matched is not None:
                matched_prev.add(id(matched))
                group_match[idx] = matched
        persistent_here = 0
        maintained_here = 0
        for idx, g in enumerate(current):
            if idx in group_match:
                persistent_here += 1
                if g["size"] >= 2:
                    maintained_here += 1
                continue
            if not spontaneous:
                continue
            sig = g["signature"]
            if sig not in prev_by_sig:
                continue
            same_sig_overlap = max((jaccard(g["members"], p["members"])
                                    for p in prev_by_sig[sig]), default=0.0)
            count_increased = len(cur_by_sig[sig]) > len(prev_by_sig[sig])
            if not (g["size"] >= 2 and same_sig_overlap < 0.2 and count_increased
                    and sig_streaks[sig] >= 2):
                continue
            recurrence_events += 1
            parent_list = prev_by_sig[sig]
            parent_still_present = all(id(p) in matched_prev for p in parent_list)
            if (g["size"] >= 4 and len(parent_list) == 1 and parent_still_present
                    and sig_streaks[sig] >= 3):
                edges = sum(v for k, v in sig if k[0] == "edge")
                distinct_types = len({k[1] for k, v in sig if k[0] == "site" and v})
                cand = {"tick": tick, "size": g["size"], "edges": edges,
                        "distinct_site_types": distinct_types,
                        "signature": sig, "overlap": same_sig_overlap}
                candidates.append(cand)
                pending_candidates.append(cand)
        persistent_total += persistent_here
        maintained_total += maintained_here
        for sig in list(sig_streaks):
            if sig not in cur_by_sig:
                del sig_streaks[sig]
        for sig in cur_by_sig:
            if sig in prev_by_sig:
                sig_streaks[sig] += 1
            else:
                sig_streaks[sig] = 1
            if sig_streaks[sig] > max_streak:
                max_streak = sig_streaks[sig]
        prev = current
        last_count = len(current)
        last_largest = max((g["size"] for g in current), default=0)
    transitions = max(samples - 1, 1)
    return {
        "samples": samples,
        "final_groups": last_count,
        "final_largest": last_largest,
        "persistent_groups_total": persistent_total,
        "persistent_groups_mean": persistent_total / samples if samples else 0,
        "maintained_groups_total": maintained_total,
        "maintained_groups_mean": maintained_total / samples if samples else 0,
        "max_signature_streak_samples": max_streak,
        "type_changes_mean": type_changes_total / transitions,
        "bond_changes_mean": bond_changes_total / transitions,
        "signature_recurrence_events": recurrence_events,
        "replication_candidates": len(candidates),
        "replication_candidates_size_ge6": sum(1 for c in candidates if c["size"] >= 6),
        "replication_confirmed": confirmed,
        "candidate_details": [{k: v for k, v in c.items() if k != "signature"} for c in candidates[:20]],
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--binary", type=pathlib.Path, default=pathlib.Path("build-linux/life-sim"))
    parser.add_argument("--output", type=pathlib.Path, required=True)
    parser.add_argument("--seeds", type=int, nargs="+", default=[1, 2, 3, 4, 5])
    parser.add_argument("--size", type=int, default=48)
    parser.add_argument("--steps", type=int, default=300)
    parser.add_argument("--every", type=int, default=30)
    parser.add_argument("--keep-snapshots", action="store_true")
    args = parser.parse_args()
    if args.steps < 1 or args.every < 1 or len(set(args.seeds)) != len(args.seeds):
        parser.error("steps and every must be positive; seeds must be distinct")
    binary = args.binary.resolve()
    args.output.mkdir(parents=True, exist_ok=False)

    conditions = {
        "dispersed": {"args": [], "spontaneous": True},
        "dispersed_collective": {"args": ["--collective"], "spontaneous": True},
        "dispersed_collective_disturbed": {
            "args": ["--collective", "--disturb", "10", "--disturb-at", str(args.steps // 2)],
            "spontaneous": True,
        },
        "control_driven": {
            "args": ["--mode", "control", "--mutation", "500", "--flux", "16"],
            "spontaneous": False,
        },
    }
    manifest = {
        "format": 1, "seeds": args.seeds, "size": args.size, "steps": args.steps,
        "every": args.every, "conditions": {k: v["args"] for k, v in conditions.items()},
        "criteria": {
            "persistence": "same structural signature at consecutive samples (position independent)",
            "maintenance": "persistent group with size >= 2",
            "component_turnover": "mean sites with changed type or bond mask between consecutive samples",
            "functional_recovery": "paired final groups/bonds of disturbed vs undisturbed collective baseline at the same seed (exploratory)",
            "signature_recurrence": "new non-overlapping group size >= 2 with a previously seen signature (descriptive only; dimers/trimers can form independently)",
            "structural_replication_candidate": [
                "spontaneous dispersed/collective condition without R/control",
                "new group size >= 4 with signature of the unique parent group at t-1",
                "parent signature present >= 3 consecutive previous samples and parent still present",
                "Jaccard overlap < 0.2 with every previous group of that signature",
                "number of groups with that signature increases",
            ],
            "confirmed_structural_replication": "candidate whose signature persists at the next sample",
            "control": "programmed copy is reported separately and excluded from spontaneous counts",
        },
        "runs": [],
    }
    rows = []
    try:
        for name, spec in conditions.items():
            for seed in args.seeds:
                run_dir = args.output / f"{name}-{seed}"
                run_dir.mkdir()
                with tempfile.TemporaryDirectory(prefix="life-emergence-") as temp:
                    frames = run_dir / "frames" if args.keep_snapshots else pathlib.Path(temp)
                    if args.keep_snapshots:
                        frames.mkdir()
                    metrics = run_dir / "metrics.csv"
                    cmd = [str(binary), "--headless", "--width", str(args.size),
                           "--height", str(args.size), "--seed", str(seed),
                           "--steps", str(args.steps), "--every", str(args.every),
                           "--check", "--csv", str(metrics.resolve()),
                           "--snapshots", str(frames.resolve()), *spec["args"]]
                    completed = subprocess.run(cmd, text=True, capture_output=True)
                    (run_dir / "stdout.txt").write_text(completed.stdout)
                    (run_dir / "stderr.txt").write_text(completed.stderr)
                    manifest["runs"].append({"condition": name, "seed": seed,
                                             "command": cmd, "returncode": completed.returncode})
                    completed.check_returncode()
                    result = evaluate(frames.glob("*.life"), spontaneous=spec["spontaneous"])
                    with metrics.open(newline="") as f:
                        last = list(csv.DictReader(f))[-1]
                row = {"condition": name, "seed": seed, "mode": "control_programmed" if not spec["spontaneous"] else "dispersed_spontaneous",
                       "births": int(last["births"]), "mutations": int(last["mutations"]),
                       "replicators": int(last["replicators"]),
                       "final_bonds": int(last["bonds"]),
                       **{k: result[k] for k in ("samples", "final_groups", "final_largest",
                                                  "persistent_groups_total", "persistent_groups_mean",
                                                  "maintained_groups_total", "maintained_groups_mean",
                                                  "max_signature_streak_samples",
                                                  "type_changes_mean", "bond_changes_mean",
                                                  "signature_recurrence_events",
                                                  "replication_candidates",
                                                  "replication_candidates_size_ge6",
                                                  "replication_confirmed")},
                       "recovery_groups_ratio": "", "recovery_bonds_ratio": ""}
                rows.append(row)
                (run_dir / "summary.json").write_text(json.dumps(result, indent=2) + "\n")
    finally:
        (args.output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")

    # Paired functional recovery after the disturbance: final groups/bonds
    # relative to the undisturbed collective baseline with the same seed.
    by_key = {(r["condition"], r["seed"]): r for r in rows}
    for row in rows:
        if row["condition"] != "dispersed_collective_disturbed":
            continue
        base = by_key.get(("dispersed_collective", row["seed"]))
        if not base:
            continue
        row["recovery_groups_ratio"] = (row["final_groups"] / base["final_groups"]
                                        if base["final_groups"] else "")
        row["recovery_bonds_ratio"] = (row["final_bonds"] / base["final_bonds"]
                                       if base["final_bonds"] else "")
    fields = ["condition", "seed", "mode", "births", "mutations", "replicators",
              "samples", "final_groups", "final_largest", "final_bonds",
              "persistent_groups_total", "persistent_groups_mean",
              "maintained_groups_total", "maintained_groups_mean",
              "max_signature_streak_samples", "type_changes_mean", "bond_changes_mean",
              "signature_recurrence_events", "replication_candidates",
              "replication_candidates_size_ge6", "replication_confirmed",
              "recovery_groups_ratio", "recovery_bonds_ratio"]
    with (args.output / "summary.csv").open("w", newline="") as f:
        writer = csv.DictWriter(f, fields)
        writer.writeheader()
        writer.writerows(rows)
    aggregate = []
    for name in conditions:
        subset = [r for r in rows if r["condition"] == name]
        agg = {"condition": name, "n": len(subset)}
        for field in ("births", "replicators", "final_groups", "final_largest",
                      "final_bonds", "persistent_groups_mean", "maintained_groups_mean",
                      "max_signature_streak_samples", "type_changes_mean",
                      "bond_changes_mean", "signature_recurrence_events",
                      "replication_candidates", "replication_candidates_size_ge6",
                      "replication_confirmed"):
            vals = [float(r[field]) for r in subset]
            agg[field + "_median"] = statistics.median(vals) if vals else 0
            agg[field + "_sum"] = sum(vals)
            agg[field + "_max"] = max(vals) if vals else 0
        for field in ("recovery_groups_ratio", "recovery_bonds_ratio"):
            vals = [float(r[field]) for r in subset if r[field] != ""]
            agg[field + "_median"] = statistics.median(vals) if vals else None
            agg[field + "_n"] = len(vals)
        aggregate.append(agg)
    (args.output / "aggregate.json").write_text(json.dumps(aggregate, indent=2) + "\n")
    for agg in aggregate:
        print(agg["condition"], "n=", agg["n"],
              "groups_med=", agg["final_groups_median"],
              "persistent_med=", round(agg["persistent_groups_mean_median"], 2),
              "maintained_med=", round(agg["maintained_groups_mean_median"], 2),
              "max_streak=", agg["max_signature_streak_samples_max"],
              "type_changes=", round(agg["type_changes_mean_median"], 2),
              "bond_changes=", round(agg["bond_changes_mean_median"], 2),
              "recurrence=", int(agg["signature_recurrence_events_sum"]),
              "candidates=", int(agg["replication_candidates_sum"]),
              "size>=6=", int(agg["replication_candidates_size_ge6_sum"]),
              "confirmed=", int(agg["replication_confirmed_sum"]),
              "births=", int(agg["births_sum"]),
              "recovery_groups=",
              None if agg["recovery_groups_ratio_median"] is None
              else round(agg["recovery_groups_ratio_median"], 3),
              "recovery_bonds=",
              None if agg["recovery_bonds_ratio_median"] is None
              else round(agg["recovery_bonds_ratio_median"], 3))


if __name__ == "__main__":
    main()
