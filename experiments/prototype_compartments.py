#!/usr/bin/env python3
"""Small prototypes for abstract boundaries/compartments (Priority 2).

We simulate a tiny diffusion-only universe (no matter, no reactions) with a
square wall of bonded sites enclosing a hot interior, and compare three local
rules before changing the C engine:

  none          - baseline: heat diffuses across every edge.
  bond_pair     - only edges between two directly bonded sites are blocked.
  group_boundary- an edge is blocked when it is not a bond and at least one
                  endpoint is bonded (bonded groups act as walls isolating
                  their interior from non-bonded surroundings).
  boundary_half - crossing a group boundary is allowed but transfers half as
                  much heat per visit (partial insulation).

The metric is the heat remaining inside the enclosed interior after N steps
and the number of blocked edges. This is a toy comparison, not an engine
experiment: it only justifies choosing one local rule to implement and test.
"""
import argparse
import csv
import pathlib

W = H = 15
WALL = [(x, y) for x in range(4, 11) for y in range(4, 11)
        if x in (4, 10) or y in (4, 10)]
INTERIOR = [(x, y) for x in range(5, 10) for y in range(5, 10)]
BONDED = set(WALL)


def nb(x, y):
    return [((x + dx) % W, (y + dy) % H) for dx, dy in ((0, -1), (1, 0), (0, 1), (-1, 0))]


def bonded_edge(a, b):
    return a in BONDED and b in BONDED


def blocked(mode, a, b):
    if mode == "none":
        return False
    if mode == "bond_pair":
        return bonded_edge(a, b)
    if mode in ("group_boundary", "boundary_half"):
        return (not bonded_edge(a, b)) and (a in BONDED or b in BONDED)
    raise ValueError(mode)


def run(mode, steps=120, initial_interior=30):
    heat = [[0] * W for _ in range(H)]
    for x, y in INTERIOR:
        heat[y][x] = initial_interior
    for x, y in WALL:
        heat[y][x] = 5
    start_interior = sum(heat[y][x] for x, y in INTERIOR)
    blocked_edges = 0
    for x in range(W):
        for y in range(H):
            if blocked(mode, (x, y), ((x + 1) % W, y)):
                blocked_edges += 1
            if blocked(mode, (x, y), (x, (y + 1) % H)):
                blocked_edges += 1
    visits = steps * W * H
    for _ in range(steps):
        for y in range(H):
            for x in range(W):
                for nx, ny in nb(x, y):
                    if (nx, ny) < (x, y):
                        continue
                    a, b = heat[y][x], heat[ny][nx]
                    if a == b:
                        continue
                    hot, cold = ((x, y), (nx, ny)) if a > b else ((nx, ny), (x, y))
                    q = abs(a - b) // 4
                    if blocked(mode, (x, y), (nx, ny)):
                        if mode != "boundary_half":
                            continue
                        q //= 2
                    if q == 0:
                        continue
                    heat[hot[1]][hot[0]] -= q
                    heat[cold[1]][cold[0]] += q
    end_interior = sum(heat[y][x] for x, y in INTERIOR)
    total = sum(sum(row) for row in heat)
    return {
        "mode": mode,
        "steps": steps,
        "blocked_edges": blocked_edges,
        "interior_start": start_interior,
        "interior_end": end_interior,
        "retained_fraction": round(end_interior / start_interior, 4),
        "total_heat": total,
        "grid_visits": visits,
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--steps", type=int, default=120)
    ap.add_argument("--output", required=True)
    args = ap.parse_args()
    rows = [run(mode, args.steps) for mode in
            ("none", "bond_pair", "group_boundary", "boundary_half")]
    out = pathlib.Path(args.output)
    out.parent.mkdir(parents=True, exist_ok=True)
    with out.open("w", newline="") as f:
        writer = csv.DictWriter(f, list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)
    for row in rows:
        print(row["mode"], "blocked=", row["blocked_edges"],
              "retained=", row["retained_fraction"],
              "interior=", row["interior_end"], "total=", row["total_heat"])


if __name__ == "__main__":
    main()
