#!/usr/bin/env python3
"""Focused prototype: probabilistic context-dependent structural kinetics.

This standalone prototype extends (without modifying) the reference
``prototype_context_chem.py``.  It compares the existing structural-chemistry
variants with one new variant, ``prob_context_accounted``:

* every operation keeps the exact energy accounting and bond-weight table of
  phase 15 (incorporation, release, transmutation, lossless charge sharing);
* acceptance uses a compact probability table keyed by operation, bonded
  neighbour composition (A/B, C/D, mixed, none), local charge availability
  (charged/zero) and coordination class (low/mid/high) through a small
  penalty table; probabilities are always >= 5%, so basal activity remains;
* charge sharing is also probabilistic, keyed by bond-weight class and charge
  gradient (threshold preserved), never exchanging heat with charge;
* no genetic system, behaviour interpreter or organism-specific code exists.

Each accepted operation is audited every step for exact total energy
(internal+heat+charge+bond energy), valence, compatibility and bond symmetry.
The output compares expressiveness (accepted operations), structural
diversity (groups, cycles, signatures), functional activity (sharing,
turnover), conservation, numerical stability and runtime.
"""
import argparse
import collections
import csv
import pathlib
import statistics
import time

import prototype_context_chem as base
from extended_frames import charge_in_groups, group_records, random_grouping_control

EMPTY, A, B, C, D = base.EMPTY, base.A, base.B, base.C, base.D
VALENCE = base.VALENCE
MAX_HEAT = base.MAX_HEAT
DIRS = base.DIRS

# Compact rule table: (operation, bonded-neighbour class, charge state) -> %.
RATE_TABLE = {
    ("incorporate", "none", "charged"): 80,
    ("incorporate", "none", "zero"): 55,
    ("incorporate", "ab", "charged"): 85,
    ("incorporate", "ab", "zero"): 65,
    ("incorporate", "cd", "charged"): 92,
    ("incorporate", "cd", "zero"): 72,
    ("incorporate", "mix", "charged"): 88,
    ("incorporate", "mix", "zero"): 68,
    ("release", "none", "charged"): 75,
    ("release", "none", "zero"): 10,
    ("release", "ab", "charged"): 78,
    ("release", "ab", "zero"): 12,
    ("release", "cd", "charged"): 92,
    ("release", "cd", "zero"): 20,
    ("release", "mix", "charged"): 85,
    ("release", "mix", "zero"): 16,
    ("transmute", "none", "charged"): 75,
    ("transmute", "none", "zero"): 55,
    ("transmute", "ab", "charged"): 78,
    ("transmute", "ab", "zero"): 60,
    ("transmute", "cd", "charged"): 88,
    ("transmute", "cd", "zero"): 68,
    ("transmute", "mix", "charged"): 83,
    ("transmute", "mix", "zero"): 64,
}
DEFAULT_RATE = 55
COORD_PENALTY = {"low": 0, "mid": -8, "high": -16}
MIN_RATE = 5
# (bond weight, capped charge gradient) -> sharing probability %.
SHARE_TABLE = {(1, 1): 60, (1, 2): 80, (2, 2): 55, (2, 3): 75}
SHARE_DEFAULT = 50
# Dynamic bond formation/breakage rates (percent).  Formation consumes heat
# (or charge when heat is insufficient) equal to the bond weight; breakage
# returns the same weight to local heat, so total energy is exact.
BOND_FORM_TABLE = {
    (1, "low"): 45, (1, "mid"): 35, (1, "high"): 22,
    (2, "low"): 60, (2, "mid"): 48, (2, "high"): 32,
}
BOND_FORM_DEFAULT = 28
BOND_BREAK_RATE = {1: 8, 2: 4}


class ProbabilisticGrid(base.Grid):
    def __init__(self, width, height, variant, seed, density=400, steps=200,
                 chain_len=7):
        super().__init__(width, height, variant, seed, density, steps,
                         chain_len)
        self.counts.update({
            "rejected_context_prob": 0,
            "share_opportunities": 0,
            "share_context_rejected": 0,
            "bond_form": 0,
            "bond_break": 0,
            "bond_form_heat": 0,
            "bond_form_charge": 0,
            "bond_form_context_rejected": 0,
            "bond_form_rejected_heat": 0,
            "bond_form_rejected_incompatible": 0,
            "bond_break_rejected": 0,
        })

    def accept_probability(self, op, x, y, free_xy):
        degree = self.degree(x, y)
        coord = "low" if degree <= 1 else "mid" if degree == 2 else "high"
        has_ab = has_cd = False
        for dx, dy, outbit, _ in DIRS:
            if not (self.bonds[y][x] & outbit):
                continue
            nx, ny = self.neighbor(x, y, (dx, dy))
            t = self.types[ny][nx]
            if t in (A, B):
                has_ab = True
            elif t in (C, D):
                has_cd = True
        if not has_ab and not has_cd:
            nbr = "none"
        elif has_ab and has_cd:
            nbr = "mix"
        elif has_cd:
            nbr = "cd"
        else:
            nbr = "ab"
        fx, fy = free_xy
        charged = (self.charge[y][x] > 0 or self.charge[fy][fx] > 0)
        charge_state = "charged" if charged else "zero"
        rate = RATE_TABLE.get((op, nbr, charge_state), DEFAULT_RATE)
        rate += COORD_PENALTY[coord]
        return max(MIN_RATE, min(100, rate))

    def accept_context(self, op, x, y, free_xy):
        prob = self.accept_probability(op, x, y, free_xy)
        if self.rng.randrange(100) < prob:
            return True
        self.counts["rejected_context_prob"] += 1
        return False

    def share(self, weighted=False):
        for y in range(self.h):
            for x in range(self.w):
                for outbit, dxy in ((2, (1, 0)), (4, (0, 1))):
                    if not (self.bonds[y][x] & outbit):
                        continue
                    nx, ny = self.neighbor(x, y, dxy)
                    ta, tb = self.types[y][x], self.types[ny][nx]
                    if not ta or not tb:
                        continue
                    w = base.bond_weight(ta, tb, self.variant)
                    if not w:
                        continue
                    threshold = w
                    qa, qb = self.charge[y][x], self.charge[ny][nx]
                    diff = abs(qa - qb)
                    if diff < threshold:
                        continue
                    self.counts["share_opportunities"] += 1
                    bucket = min(diff, threshold + 1)
                    prob = SHARE_TABLE.get((w, bucket), SHARE_DEFAULT)
                    if self.rng.randrange(100) >= prob:
                        self.counts["share_context_rejected"] += 1
                        continue
                    if qa > qb:
                        self.charge[y][x] -= 1
                        self.charge[ny][nx] += 1
                    else:
                        self.charge[ny][nx] -= 1
                        self.charge[y][x] += 1
                    self.counts["shares"] += 1

    def attempt_at(self, x, y):
        self.counts["attempts"] += 1
        dx, dy, outbit, _ = self.rng.choice(DIRS)
        nx, ny = self.neighbor(x, y, (dx, dy))
        ta, tb = self.types[y][x], self.types[ny][nx]
        if self.bonds[ny][nx]:
            return
        # Incorporation: bonded A/B + complementary free A/B -> bonded C + heat.
        if ta in (A, B) and tb in (A, B) and ta != tb:
            new = C
            if not self.compatible(x, y, new):
                self.counts["rejected_incompatible"] += 1
                return
            old_inc = self.incident_energy(x, y, ta)
            new_inc = self.incident_energy(x, y, new)
            heat_new = self.heat[y][x] + 1 - (new_inc - old_inc)
            if heat_new < 0 or heat_new > MAX_HEAT:
                self.counts["rejected_heat"] += 1
                return
            if not self.accept_context("incorporate", x, y, (nx, ny)):
                return
            self.types[y][x] = new
            self.types[ny][nx] = EMPTY
            self.heat[y][x] = heat_new
            self.counts["incorporate"] += 1
            return
        # Release: bonded C, degree <= 1, charge > 0, empty neighbour.
        if ta == C and tb == EMPTY:
            if self.degree(x, y) > VALENCE[A] or self.charge[y][x] <= 0:
                return
            if not self.compatible(x, y, A):
                self.counts["rejected_incompatible"] += 1
                return
            old_inc = self.incident_energy(x, y, C)
            new_inc = self.incident_energy(x, y, A)
            heat_new = self.heat[y][x] - (new_inc - old_inc)
            if heat_new < 0 or heat_new > MAX_HEAT:
                self.counts["rejected_heat"] += 1
                return
            if not self.accept_context("release", x, y, (nx, ny)):
                return
            self.types[y][x] = A
            self.types[ny][nx] = B
            self.charge[y][x] -= 1
            self.heat[y][x] = heat_new
            self.counts["release"] += 1
            return
        # Transmutation: exchange bonded type with a different free chemical.
        if tb in (A, B, C, D) and tb != ta:
            if not self.compatible(x, y, tb):
                self.counts["rejected_incompatible"] += 1
                return
            old_inc = self.incident_energy(x, y, ta)
            new_inc = self.incident_energy(x, y, tb)
            heat_new = self.heat[y][x] - (new_inc - old_inc)
            if heat_new < 0 or heat_new > MAX_HEAT:
                self.counts["rejected_heat"] += 1
                return
            if not self.accept_context("transmute", x, y, (nx, ny)):
                return
            self.types[y][x], self.types[ny][nx] = tb, ta
            self.heat[y][x] = heat_new
            self.counts["transmute"] += 1
            return

    def coord_class(self, x, y):
        degree = self.degree(x, y)
        return "low" if degree <= 1 else "mid" if degree == 2 else "high"

    def attempt_bond_form(self, x, y):
        """Form a bond between two adjacent free compatible particles.

        The bond weight is paid exactly from the first endpoint's heat, or
        from its usable charge if heat is insufficient.  Compatibility,
        valence and context probability are checked locally.
        """
        dx, dy, outbit, inbit = self.rng.choice(DIRS)
        nx, ny = self.neighbor(x, y, (dx, dy))
        ta, tb = self.types[y][x], self.types[ny][nx]
        if not ta or not tb or ta > D or tb > D:
            return
        if self.bonds[y][x] or self.bonds[ny][nx]:
            return
        if self.degree(x, y) >= VALENCE[ta] or self.degree(nx, ny) >= VALENCE[tb]:
            self.counts["bond_form_rejected_incompatible"] += 1
            return
        w = base.bond_weight(ta, tb, self.variant)
        if not w:
            self.counts["bond_form_rejected_incompatible"] += 1
            return
        # Local degree context: higher coordination lowers formation chance.
        class_xy = self.coord_class(x, y)
        class_n = self.coord_class(nx, ny)
        worst = max((class_xy, class_n),
                    key=lambda c: {"low": 0, "mid": 1, "high": 2}[c])
        rate = BOND_FORM_TABLE.get((w, worst), BOND_FORM_DEFAULT)
        if self.rng.randrange(100) >= rate:
            self.counts["bond_form_context_rejected"] += 1
            return
        pay_heat = self.heat[y][x] >= w
        pay_charge = not pay_heat and self.charge[y][x] >= w
        if not pay_heat and not pay_charge:
            self.counts["bond_form_rejected_heat"] += 1
            return
        if pay_heat:
            self.heat[y][x] -= w
            self.counts["bond_form_heat"] += 1
        else:
            self.charge[y][x] -= w
            self.counts["bond_form_charge"] += 1
        self.bonds[y][x] |= outbit
        self.bonds[ny][nx] |= inbit
        self.counts["bond_form"] += 1

    def attempt_bond_break(self, x, y):
        """Break one existing bond of a particle, returning its weight to heat."""
        bonded_dirs = [d for d in DIRS if self.bonds[y][x] & d[2]]
        if not bonded_dirs:
            return
        dx, dy, outbit, inbit = self.rng.choice(bonded_dirs)
        nx, ny = self.neighbor(x, y, (dx, dy))
        ta, tb = self.types[y][x], self.types[ny][nx]
        w = base.bond_weight(ta, tb, self.variant)
        if not w:
            self.counts["bond_break_rejected"] += 1
            return
        if self.rng.randrange(100) >= BOND_BREAK_RATE.get(w, 4):
            return
        # Canonical receiver: lexicographically smaller (y, x).
        rx, ry = ((x, y) if (y, x) <= (ny, nx) else (nx, ny))
        if self.heat[ry][rx] + w > MAX_HEAT:
            self.counts["bond_break_rejected"] += 1
            return
        self.bonds[y][x] &= ~outbit
        self.bonds[ny][nx] &= ~inbit
        self.heat[ry][rx] += w
        self.counts["bond_break"] += 1

    def run(self, steps):
        cells = [(x, y) for y in range(self.h) for x in range(self.w)]
        for _ in range(steps):
            self.rng.shuffle(cells)
            for x, y in cells:
                t = self.types[y][x]
                if not t or t > D:
                    continue
                if self.bonds[y][x]:
                    if self.rng.randrange(16) == 0:
                        self.attempt_bond_break(x, y)
                    if self.rng.randrange(8) == 0:
                        self.attempt_at(x, y)
                else:
                    if self.rng.randrange(4) == 0:
                        self.attempt_bond_form(x, y)
            self.share()
            self.max_bonded_mass = max(self.max_bonded_mass,
                                       self.bonded_mass())
            if not self.audit():
                break
        return self.counts


def prototype_metrics(grid):
    width, height = grid.w, grid.h
    types = bytearray(t for row in grid.types for t in row)
    bonds = bytearray(b for row in grid.bonds for b in row)
    heat = [h for row in grid.heat for h in row]
    charge = [q for row in grid.charge for q in row]
    _labels, records = group_records(width, height, 0, types, bonds, heat,
                                     charge)
    control = random_grouping_control(types, charge, records, seed=12345,
                                      repeats=8)
    final_charge = [q for q in charge if q]
    return {
        "final_groups": len(records),
        "final_largest_group": max((g["size"] for g in records), default=0),
        "final_bonded_sites": sum(g["size"] for g in records),
        "final_edges": sum(g["edges"] for g in records),
        "final_cycles": sum(g["cycles"] for g in records),
        "final_ring_groups": sum(1 for g in records if g["ring"]),
        "final_tree_groups": sum(1 for g in records if g["tree"]),
        "final_branched_groups": sum(1 for g in records if g["max_degree"] >= 3),
        "final_distinct_signatures": len({g["signature"] for g in records}),
        "final_charge_in_groups": charge_in_groups(records),
        "final_random_group_charge": control["random_median"],
        "final_charge_excess": round(charge_in_groups(records) -
                                     control["random_median"], 4),
        "final_charge_variance": (
            statistics.pvariance(final_charge) if len(final_charge) > 1 else 0.0),
    }


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--output", type=pathlib.Path, required=True)
    p.add_argument("--summary", type=pathlib.Path)
    p.add_argument("--seeds", type=int, nargs="+", default=list(range(1, 11)))
    p.add_argument("--steps", type=int, default=600)
    p.add_argument("--density", type=int, default=400)
    args = p.parse_args()
    if len(set(args.seeds)) != len(args.seeds):
        raise SystemExit("duplicate seeds")
    variants = tuple(base.VARIANTS) + ("prob_context_accounted",)
    rows = []
    for variant in variants:
        for seed in args.seeds:
            start = time.perf_counter()
            if variant == "prob_context_accounted":
                grid = ProbabilisticGrid(10, 10, variant, seed,
                                         density=args.density,
                                         steps=args.steps)
            else:
                grid = base.Grid(10, 10, variant, seed, density=args.density,
                                 steps=args.steps)
            counts = grid.run(args.steps)
            elapsed = time.perf_counter() - start
            row = {
                "variant": variant, "seed": seed, "steps": args.steps,
                "density": args.density,
                "initial_bonded_mass": grid.initial_bonded_mass,
                "final_bonded_mass": grid.bonded_mass(),
                "max_bonded_mass": grid.max_bonded_mass,
                "final_total_charge": sum(
                    grid.charge[y][x] for y in range(grid.h)
                    for x in range(grid.w) if grid.types[y][x]),
                "runtime_seconds": round(elapsed, 6),
                "conservation_ok": int(
                    counts["conservation_violations"] == 0 and
                    counts["valence_violations"] == 0 and
                    counts["incompatible_violations"] == 0),
            }
            row.update(counts)
            row.update(prototype_metrics(grid))
            row["accepted_non_share"] = (
                int(counts.get("incorporate", 0)) +
                int(counts.get("release", 0)) +
                int(counts.get("transmute", 0)))
            row["accepted_total"] = row["accepted_non_share"] + int(
                counts.get("shares", 0))
            rows.append(row)

    args.output.parent.mkdir(parents=True, exist_ok=True)
    fields = []
    for row in rows:
        for key in row:
            if key not in fields:
                fields.append(key)
    with args.output.open("w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=fields)
        writer.writeheader()
        writer.writerows(rows)

    grouped = collections.defaultdict(list)
    for row in rows:
        grouped[row["variant"]].append(row)
    all_keys = []
    for row in rows:
        for key in row:
            if key not in all_keys:
                all_keys.append(key)
    summaries = []
    for variant in variants:
        subset = grouped[variant]
        summary = {"variant": variant, "runs": len(subset)}
        for key in all_keys:
            if key in ("variant", "seed"):
                continue
            vals = [float(r[key]) for r in subset if key in r]
            if not vals:
                continue
            summary[key + "_median"] = round(statistics.median(vals), 4)
            if key.endswith("violations") or key.endswith("_rejected") or \
                    key in ("rejected_context_prob", "share_context_rejected"):
                summary[key + "_sum"] = int(sum(vals))
        summary["basal_activity_ok"] = int(
            all(int(r["accepted_non_share"]) > 0 for r in subset))
        summary["conservation_total_violations"] = int(sum(
            int(r["conservation_violations"]) +
            int(r["valence_violations"]) +
            int(r["incompatible_violations"]) for r in subset))
        summaries.append(summary)
    if args.summary:
        args.summary.parent.mkdir(parents=True, exist_ok=True)
        sfields = []
        for row in summaries:
            for key in row:
                if key not in sfields:
                    sfields.append(key)
        with args.summary.open("w", newline="") as f:
            writer = csv.DictWriter(f, fieldnames=sfields)
            writer.writeheader()
            writer.writerows(summaries)
    for s in summaries:
        print(f"{s['variant']:28s} acc={s['accepted_non_share_median']:6.1f} "
              f"inc={s['incorporate_median']:5.1f} "
              f"rel={s['release_median']:5.1f} tr={s['transmute_median']:6.1f} "
              f"shares={s['shares_median']:6.1f} "
              f"bform={s.get('bond_form_median', 0):5.1f} "
              f"bbreak={s.get('bond_break_median', 0):4.1f} "
              f"ctx_rej={s.get('rejected_context_prob_sum', 0)} "
              f"groups={s['final_groups_median']:5.1f} "
              f"cycles={s['final_cycles_median']:4.1f} "
              f"sig={s['final_distinct_signatures_median']:5.1f} "
              f"charge_excess={s['final_charge_excess_median']:6.1f} "
              f"basal={s['basal_activity_ok']} "
              f"viol={s['conservation_total_violations']}")
    print(f"wrote {len(rows)} runs to {args.output}")


if __name__ == "__main__":
    main()
