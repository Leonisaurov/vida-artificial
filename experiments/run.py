#!/usr/bin/env python3
"""Run repeatable experiments and track sampled, spatially overlapping bond groups."""
import argparse
import collections
import csv
import json
import pathlib
import struct
import subprocess
import tempfile

HEADER = 232
DIRS = ((1, 0, -1), (2, 1, 0), (4, 0, 1), (8, -1, 0))


def read_frame(path):
    data = path.read_bytes()
    if data[:8] != b"LIFE17\r\n" or len(data) < HEADER + 8:
        raise ValueError(f"Invalid snapshot {path}")
    version, rules = struct.unpack_from("<II", data, 8)
    if (version, rules) != (1, 1):
        raise ValueError("Unsupported snapshot version")
    width, height, _, _, _, _, _, _, mode, boundary = struct.unpack_from("<10I", data, 16)
    tick = struct.unpack_from("<Q", data, 72)[0]
    stride = 31 if mode == 1 else 7
    if len(data) != HEADER + width * height * stride + 8:
        raise ValueError("Invalid snapshot length")
    types, bonds, genes = bytearray(), bytearray(), collections.Counter()
    for i in range(width * height):
        typ, bond, gene, _ = struct.unpack_from("<BBBI", data, HEADER + i * stride)
        types.append(typ)
        bonds.append(bond)
        if typ == 4:
            genes[gene] += 1
    return tick, width, height, boundary, types, bonds, genes


def groups(width, height, boundary, types, bonds):
    labels = [-1] * len(types)
    sizes = []
    for i, bond in enumerate(bonds):
        if not bond or labels[i] >= 0:
            continue
        label = len(sizes)
        labels[i] = label
        queue = [i]
        for a in queue:
            x, y = a % width, a // width
            for bit, dx, dy in DIRS:
                if not bonds[a] & bit:
                    continue
                nx, ny = x + dx, y + dy
                if boundary == 0:
                    nx, ny = nx % width, ny % height
                elif not (0 <= nx < width and 0 <= ny < height):
                    raise ValueError("Invalid edge")
                b = ny * width + nx
                if labels[b] < 0:
                    labels[b] = label
                    queue.append(b)
        sizes.append(len(queue))
    return labels, sizes


def signatures(width, height, boundary, types, bonds, labels, sizes):
    """Coarse, translation-invariant signatures of type/degree and edge types."""
    counts = [collections.Counter() for _ in sizes]
    for i, label in enumerate(labels):
        if label < 0:
            continue
        counts[label][("site", types[i], bonds[i].bit_count())] += 1
        x, y = i % width, i // width
        for bit, nx, ny in ((2, x + 1, y), (4, x, y + 1)):
            if bonds[i] & bit:
                if boundary == 0:
                    nx, ny = nx % width, ny % height
                j = ny * width + nx
                a, b = sorted((types[i], types[j]))
                counts[label][("edge", a, b)] += 1
    return collections.Counter(tuple(sorted(c.items())) for c in counts)


def track(paths, output):
    prev_labels, prev_types, prev_sizes, prev_ids, ages = [], [], [], [], []
    next_id = 0
    fields = ["tick", "groups", "largest", "matched", "previous_groups",
              "split_candidates", "merge_candidates", "max_age_samples",
              "mean_matched_jaccard", "signature_count", "same_signature_pair_fraction", "gene_0", "gene_1", "gene_2", "gene_3"]
    with output.open("w", newline="") as f:
        writer = csv.DictWriter(f, fields)
        writer.writeheader()
        for path in sorted(paths):
            tick, width, height, boundary, types, bonds, genes = read_frame(path)
            labels, sizes = groups(width, height, boundary, types, bonds)
            overlaps = collections.Counter()
            for i, label in enumerate(labels):
                if (label >= 0 and prev_labels and prev_labels[i] >= 0
                        and types[i] == prev_types[i]):
                    overlaps[prev_labels[i], label] += 1
            outdegree, indegree = collections.Counter(), collections.Counter()
            candidates = []
            for (a, b), overlap in overlaps.items():
                outdegree[a] += 1
                indegree[b] += 1
                score = overlap / (prev_sizes[a] + sizes[b] - overlap)
                if score >= 0.5:
                    candidates.append((score, overlap, a, b))
            used_a, used_b, scores = set(), set(), []
            ids, new_ages = [-1] * len(sizes), [1] * len(sizes)
            # Greedy one-to-one matching, stable tie breaking by label.
            for score, overlap, a, b in sorted(candidates, key=lambda t: (-t[0], -t[1], t[2], t[3])):
                if a not in used_a and b not in used_b:
                    used_a.add(a)
                    used_b.add(b)
                    ids[b], new_ages[b] = prev_ids[a], ages[a] + 1
                    scores.append(score)
            for i in range(len(ids)):
                if ids[i] < 0:
                    ids[i] = next_id
                    next_id += 1
            sigs = signatures(width, height, boundary, types, bonds, labels, sizes)
            pairs = len(sizes) * (len(sizes) - 1) // 2
            equal_pairs = sum(n * (n - 1) // 2 for n in sigs.values())
            writer.writerow(dict(tick=tick, groups=len(sizes), largest=max(sizes, default=0),
                                 matched=len(scores), previous_groups=len(prev_sizes),
                                 split_candidates=sum(v > 1 for v in outdegree.values()),
                                 merge_candidates=sum(v > 1 for v in indegree.values()),
                                 max_age_samples=max(new_ages, default=0),
                                 mean_matched_jaccard=sum(scores) / len(scores) if scores else 0,
                                 signature_count=len(sigs),
                                 same_signature_pair_fraction=equal_pairs / pairs if pairs else 0,
                                 **{f"gene_{g}": genes[g] for g in range(4)}))
            prev_labels, prev_types, prev_sizes, prev_ids, ages = labels, types, sizes, ids, new_ages


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--binary", type=pathlib.Path, default=pathlib.Path("build-linux/life-sim"))
    parser.add_argument("--output", type=pathlib.Path, required=True)
    parser.add_argument("--seeds", type=int, nargs="+", default=[1, 2, 3])
    parser.add_argument("--size", type=int, default=32)
    parser.add_argument("--steps", type=int, default=200)
    parser.add_argument("--every", type=int, default=20)
    parser.add_argument("--keep-snapshots", action="store_true")
    args = parser.parse_args()
    if args.steps < 1 or args.every < 1 or len(set(args.seeds)) != len(args.seeds):
        parser.error("steps and every must be positive; seeds must be distinct")
    if any(s < 0 or s >= 2**64 for s in args.seeds):
        parser.error("seeds must be unsigned 64-bit integers")
    binary = args.binary.resolve()
    args.output.mkdir(parents=True, exist_ok=False)
    conditions = {
        "dispersed": [],
        "no_bonds": ["--no-bonds"],
        "no_reactions": ["--no-reactions"],
        "open": ["--flux", "4"],
        "disturbed": ["--disturb", "10", "--disturb-at", str(args.steps // 2)],
        "control": ["--mode", "control"],
        "control_no_mutation": ["--mode", "control", "--mutation", "0"],
        "control_driven": ["--mode", "control", "--mutation", "500", "--flux", "16"],
        "control_driven_no_mutation": ["--mode", "control", "--mutation", "0", "--flux", "16"],
    }
    manifest = {"format": 1, "seeds": args.seeds, "size": args.size, "steps": args.steps,
                "every": args.every, "conditions": conditions,
                "matching": "same type and position, Jaccard >= 0.5, greedy one-to-one",
                "runs": []}
    try:
        for name, extra in conditions.items():
            for seed in args.seeds:
                run = args.output / f"{name}-{seed}"
                run.mkdir()
                with tempfile.TemporaryDirectory(prefix="life-frames-") as temp:
                    frames = run / "frames" if args.keep_snapshots else pathlib.Path(temp)
                    if args.keep_snapshots:
                        frames.mkdir()
                    cmd = [str(binary), "--headless", "--width", str(args.size),
                           "--height", str(args.size), "--seed", str(seed),
                           "--steps", str(args.steps), "--every", str(args.every),
                           "--check", "--csv", str((run / "metrics.csv").resolve()),
                           "--snapshots", str(frames.resolve()), *extra]
                    completed = subprocess.run(cmd, text=True, capture_output=True)
                    (run / "stdout.txt").write_text(completed.stdout)
                    (run / "stderr.txt").write_text(completed.stderr)
                    manifest["runs"].append({"condition": name, "seed": seed,
                                             "command": cmd, "returncode": completed.returncode})
                    completed.check_returncode()
                    track(frames.glob("*.life"), run / "tracking.csv")
    finally:
        (args.output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")


if __name__ == "__main__":
    main()
