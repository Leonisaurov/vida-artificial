#!/usr/bin/env python3
"""Abstract prototype comparing uniform bonds with component-dependent bonds.

This script does not touch the C engine. It models a small periodic grid of
A/B/C/D sites with heat, usable charge and symmetric bonds, and compares:

  uniform              current engine rule: every allowed pair bonds with
                       weight 1, stability 1 and cost 1.
  compatibility        forbids A-A, B-B and D-D pairs.
  weighted             compatibility + A-B and C-D bonds have weight/cost 2.
  stable               weighted + stability depending on type and local
                       coordination (crowded endpoints lower stability).
  full                 stable + lossless charge sharing along bonds between
                       a rich site and a poor site (difference >= 2).

Each variant audits mass, A/B atoms, total energy (internal + heat + charge +
weighted bond energy), charge conservation across sharing and bond symmetry
after every accepted operation. Results are descriptive comparisons of
expressiveness, not claims about emergent behaviour.
"""
import argparse
import collections
import csv
import math
import pathlib
import random

EMPTY, A, B, C, D = range(5)
N, E, S, W = 1, 2, 4, 8
DIRS = (N, E, S, W)
DELTA = {N: (0, -1), E: (1, 0), S: (0, 1), W: (-1, 0)}
OPP = {N: S, E: W, S: N, W: E}
# mass, a_atoms, b_atoms, internal, valence (matches life_types)
INFO = {
    EMPTY: (0, 0, 0, 0, 0),
    A: (1, 1, 0, 3, 1),
    B: (1, 0, 1, 1, 1),
    C: (2, 1, 1, 3, 2),
    D: (2, 1, 1, 5, 3),
}
CHARGE_MAX = 15
WIDTH = HEIGHT = 10
VARIANTS = ("uniform", "compatibility", "weighted", "stable", "full")


def new_grid(rng, density):
    g = {
        "type": [[EMPTY] * WIDTH for _ in range(HEIGHT)],
        "heat": [[0] * WIDTH for _ in range(HEIGHT)],
        "charge": [[0] * WIDTH for _ in range(HEIGHT)],
        "bonds": [[0] * WIDTH for _ in range(HEIGHT)],
    }
    for y in range(HEIGHT):
        for x in range(WIDTH):
            if rng.random() < density:
                g["type"][y][x] = rng.choice((A, B, C, D))
                g["heat"][y][x] = rng.randint(1, 4)
                g["charge"][y][x] = rng.randint(0, 3)
    return g


def copy_grid(g):
    return {k: [row[:] for row in v] for k, v in g.items()}


def neighbor(x, y, d):
    dx, dy = DELTA[d]
    return (x + dx) % WIDTH, (y + dy) % HEIGHT


def degree(g, x, y):
    b = g["bonds"][y][x]
    return sum(1 for d in DIRS if b & d)


def weight(variant, ta, tb):
    if variant == "uniform":
        return 1 if ta and tb else 0
    if not ta or not tb:
        return 0
    if ta == tb and ta in (A, B, D):
        return 0
    if variant == "compatibility":
        return 1
    if (ta, tb) in ((A, B), (B, A), (C, D), (D, C)):
        return 2
    return 1


def preferred(type_):
    if type_ in (A, B):
        return 1
    if type_ in (C, D):
        return 2
    return 1


def stability(variant, g, x, y, d):
    if not (g["bonds"][y][x] & d):
        return 0
    nx, ny = neighbor(x, y, d)
    if variant in ("uniform", "compatibility", "weighted"):
        return 1
    ta, tb = g["type"][y][x], g["type"][ny][nx]
    w = weight(variant, ta, tb)
    if not w:
        return 0
    crowded = degree(g, x, y) > preferred(ta) or degree(g, nx, ny) > preferred(tb)
    if w >= 2:
        return 1 if crowded else 2
    return 0 if crowded else 1


def totals(variant, g):
    mass = a = b = internal = heat = charge = bond_e = 0
    for y in range(HEIGHT):
        for x in range(WIDTH):
            t = g["type"][y][x]
            m, aa, bb, it, _ = INFO[t]
            mass += m
            a += aa
            b += bb
            internal += it
            heat += g["heat"][y][x]
            charge += g["charge"][y][x]
            for d in (E, S):
                if g["bonds"][y][x] & d:
                    nx, ny = neighbor(x, y, d)
                    bond_e += weight(variant, t, g["type"][ny][nx])
    return {
        "mass": mass, "a": a, "b": b, "internal": internal,
        "heat": heat, "charge": charge, "bond_energy": bond_e,
        "energy": internal + heat + charge + bond_e,
    }


def symmetry_ok(g):
    for y in range(HEIGHT):
        for x in range(WIDTH):
            b = g["bonds"][y][x]
            if g["type"][y][x] == EMPTY and b:
                return False
            for d in DIRS:
                if b & d:
                    nx, ny = neighbor(x, y, d)
                    if not (g["bonds"][ny][nx] & OPP[d]):
                        return False
                    if g["type"][ny][nx] == EMPTY:
                        return False
    return True


def try_form(variant, g, x, y, d, labels):
    if g["bonds"][y][x] & d:
        return False
    nx, ny = neighbor(x, y, d)
    ta, tb = g["type"][y][x], g["type"][ny][nx]
    if not ta or not tb:
        return False
    if degree(g, x, y) >= INFO[ta][4] or degree(g, nx, ny) >= INFO[tb][4]:
        return False
    cost = weight(variant, ta, tb)
    if not cost:
        labels["rejected_incompatible"] += 1
        return False
    if g["heat"][y][x] < cost:
        labels["rejected_energy"] += 1
        return False
    g["heat"][y][x] -= cost
    g["bonds"][y][x] |= d
    g["bonds"][ny][nx] |= OPP[d]
    labels["accepted_forms"] += 1
    return True


def try_break(variant, g, x, y, d, labels):
    if not (g["bonds"][y][x] & d):
        return False
    nx, ny = neighbor(x, y, d)
    w = weight(variant, g["type"][y][x], g["type"][ny][nx])
    if not w:
        return False
    hx, hy = (x, y) if (y * WIDTH + x) <= (ny * WIDTH + nx) else (nx, ny)
    g["heat"][hy][hx] += w
    g["bonds"][y][x] &= ~d
    g["bonds"][ny][nx] &= ~OPP[d]
    labels["accepted_breaks"] += 1
    return True


def share_charge(g, labels):
    # One deterministic sweep per undirected edge, lossless transfer.
    for y in range(HEIGHT):
        for x in range(WIDTH):
            for d in (E, S):
                if not (g["bonds"][y][x] & d):
                    continue
                nx, ny = neighbor(x, y, d)
                if g["type"][y][x] == EMPTY or g["type"][ny][nx] == EMPTY:
                    continue
                a = g["charge"][y][x]
                b = g["charge"][ny][nx]
                if a > b + 1:
                    g["charge"][y][x] -= 1
                    g["charge"][ny][nx] += 1
                    labels["share_events"] += 1
                elif b > a + 1:
                    g["charge"][ny][nx] -= 1
                    g["charge"][y][x] += 1
                    labels["share_events"] += 1


def run_trial(variant, seed, density, steps):
    rng = random.Random(seed)
    g = new_grid(rng, density)
    labels = collections.Counter()
    violations = 0
    charge_failures = 0
    symmetry_failures = 0
    first = totals(variant, g)
    for _ in range(steps):
        for _ in range(max(1, WIDTH * HEIGHT // 6)):
            x = rng.randrange(WIDTH)
            y = rng.randrange(HEIGHT)
            d = rng.choice(DIRS)
            if rng.random() < 0.65:
                before = totals(variant, g)
                changed = try_form(variant, g, x, y, d, labels)
                if changed:
                    after = totals(variant, g)
                    if any(after[k] != before[k] for k in ("mass", "a", "b", "energy")):
                        violations += 1
            else:
                before = totals(variant, g)
                changed = try_break(variant, g, x, y, d, labels)
                if changed:
                    after = totals(variant, g)
                    if any(after[k] != before[k] for k in ("mass", "a", "b", "energy")):
                        violations += 1
        if variant == "full":
            before_charge = totals(variant, g)["charge"]
            before_energy = totals(variant, g)["energy"]
            share_charge(g, labels)
            after = totals(variant, g)
            if after["charge"] != before_charge:
                charge_failures += 1
            if after["energy"] != before_energy:
                violations += 1
        if not symmetry_ok(g):
            symmetry_failures += 1
    final = totals(variant, g)
    bond_weights = []
    stability_values = []
    bonds = 0
    for y in range(HEIGHT):
        for x in range(WIDTH):
            for d in (E, S):
                if g["bonds"][y][x] & d:
                    bonds += 1
                    nx, ny = neighbor(x, y, d)
                    bond_weights.append(weight(variant, g["type"][y][x], g["type"][ny][nx]))
                    stability_values.append(stability(variant, g, x, y, d))
    if final["mass"] != first["mass"] or final["a"] != first["a"] or \
            final["b"] != first["b"]:
        violations += 1
    charge_values = [g["charge"][y][x] for y in range(HEIGHT)
                     for x in range(WIDTH) if g["type"][y][x]]
    mean_q = sum(charge_values) / len(charge_values) if charge_values else 0.0
    q_var = (sum((q - mean_q) ** 2 for q in charge_values) /
             len(charge_values)) if charge_values else 0.0
    return {
        "variant": variant, "seed": seed, "density": density, "steps": steps,
        "conservation_failures": violations,
        "charge_conservation_failures": charge_failures,
        "symmetry_failures": symmetry_failures,
        "accepted_forms": labels["accepted_forms"],
        "accepted_breaks": labels["accepted_breaks"],
        "rejected_incompatible": labels["rejected_incompatible"],
        "rejected_energy": labels["rejected_energy"],
        "share_events": labels["share_events"],
        "final_bonds": bonds,
        "final_bond_energy": final["bond_energy"],
        "distinct_bond_weights": len(set(bond_weights)),
        "strong_bond_fraction": (sum(1 for w in bond_weights if w >= 2) / bonds)
        if bonds else 0.0,
        "stability_mean": (sum(stability_values) / len(stability_values))
        if stability_values else 0.0,
        "final_charge_variance": round(q_var, 4),
        "final_energy": final["energy"],
        "final_charge": final["charge"],
        "final_mass": final["mass"],
    }


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--output", type=pathlib.Path, required=True)
    p.add_argument("--seeds", type=int, nargs="+", default=list(range(1, 11)))
    p.add_argument("--density", type=float, default=0.55)
    p.add_argument("--steps", type=int, default=120)
    args = p.parse_args()
    rows = []
    for variant in VARIANTS:
        for seed in args.seeds:
            rows.append(run_trial(variant, seed, args.density, args.steps))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    fields = list(rows[0])
    with args.output.open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader()
        w.writerows(rows)
    print(f"wrote {len(rows)} prototype runs to {args.output}")
    for variant in VARIANTS:
        sub = [r for r in rows if r["variant"] == variant]
        bad = sum(r["conservation_failures"] + r["charge_conservation_failures"] +
                  r["symmetry_failures"] for r in sub)
        med = lambda k: sorted(r[k] for r in sub)[len(sub) // 2]
        print(f"{variant:14} violations={bad} forms={med('accepted_forms')} "
              f"rejected_incompat={med('rejected_incompatible')} "
              f"bonds={med('final_bonds')} stability={med('stability_mean'):.2f} "
              f"share={med('share_events')} qvar={med('final_charge_variance'):.2f}")


if __name__ == "__main__":
    main()
