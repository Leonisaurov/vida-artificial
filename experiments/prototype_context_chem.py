#!/usr/bin/env python3
"""Comparative prototype of context-dependent structural chemistry tables.

This is a standalone abstract prototype (not the engine) used to choose which
mechanisms deserve an optional engine phase.  It keeps the same component
types, internal energies, valences and bond-weight table as the engine:
A (internal 3, valence 1), B (1, 1), C (3, 2), D (4, 3); weights 2 for A-B
and C-D, 1 for other compatible pairs, 0 for A-A, B-B, D-D and R.

Variants:
* ``uniform``: legacy structural chemistry, uniform bond weight 1, no charge
  sharing.
* ``props_hard_share``: current bond-property rules: a type change is only
  accepted when the incident bond energy is identical before/after, plus
  current lossless charge sharing (difference >= 2).
* ``accounted_share``: same bond table and sharing, but the incident bond
  energy difference is accounted exactly in local heat (heat changes by
  -delta; incorporation already releases 1 heat from A+B -> C, so it changes
  by 1-delta).  Transformations that would require negative heat are rejected.
* ``catalyzed_accounted_share``: accounted rules plus a small neighbour
  composition table (incorporation/release catalysed by a bonded C or D
  neighbour, transmutation by A or B) to test the expressive cost of a
  context gate.
* ``accounted_weighted_share``: accounted rules where charge sharing threshold
  equals the bond weight (weak bonds equalise from difference 1; strong bonds
  keep difference 2).
Each accepted operation is audited every step for exact total energy
(internal + heat + charge + weighted bond energy), valence, compatibility and
orientation-independent bonds.  No RNG is shared with the engine.
"""
import argparse
import csv
import pathlib
import random
import statistics

EMPTY, A, B, C, D = 0, 1, 2, 3, 4
VALENCE = {EMPTY: 0, A: 1, B: 1, C: 2, D: 3}
INTERNAL = {EMPTY: 0, A: 3, B: 1, C: 3, D: 4}
MASS = {EMPTY: 0, A: 1, B: 1, C: 2, D: 2}
DIRS = ((0, -1, 1, 4), (1, 0, 2, 8), (0, 1, 4, 1), (-1, 0, 8, 2))
MAX_HEAT = 1000000
MAX_CHARGE = 15


def bond_weight(ta, tb, variant):
    if variant == "uniform":
        return 1 if ta and tb else 0
    if not ta or not tb:
        return 0
    if (ta, tb) in ((A, B), (B, A), (C, D), (D, C)):
        return 2
    if (ta, tb) in ((A, A), (B, B), (D, D)):
        return 0
    return 1


class Grid:
    def __init__(self, width, height, variant, seed, density=400,
                 steps=200, chain_len=7):
        self.w = width
        self.h = height
        self.variant = variant
        self.rng = random.Random(seed)
        self.types = [[EMPTY] * width for _ in range(height)]
        self.bonds = [[0] * width for _ in range(height)]
        self.heat = [[0] * width for _ in range(height)]
        self.charge = [[0] * width for _ in range(height)]
        for y in range(height):
            for x in range(width):
                if self.rng.randrange(1000) < density:
                    self.types[y][x] = self.rng.choice((A, B, C, D))
                    self.heat[y][x] = self.rng.randrange(5)
                    self.charge[y][x] = self.rng.randrange(5)
        # Seeded mixed chain: A-C-D-C-D-C-A (valid degrees and compatible).
        pat = [A, C, D, C, D, C, A][:chain_len]
        x0 = (width - len(pat)) // 2
        y0 = height // 2
        for dx, t in enumerate(pat):
            x = x0 + dx
            self.types[y0][x] = t
            self.heat[y0][x] = self.rng.randrange(5)
            self.charge[y0][x] = self.rng.randrange(6)
            if dx > 0:
                self.bonds[y0][x] |= 8
                self.bonds[y0][x - 1] |= 2
        self.initial_bonded_mass = self.bonded_mass()
        self.initial_energy = self.total_energy()
        self.counts = {
            "attempts": 0, "incorporate": 0, "release": 0, "transmute": 0,
            "rejected_incompatible": 0, "rejected_energy_gate": 0,
            "rejected_heat": 0, "rejected_catalyst": 0,
            "rejected_capacity": 0, "shares": 0,
            "conservation_violations": 0, "valence_violations": 0,
            "incompatible_violations": 0, "energy_gate_rejections": 0,
        }
        self.max_bonded_mass = self.initial_bonded_mass

    def neighbor(self, x, y, d):
        dx, dy = d
        return (x + dx) % self.w, (y + dy) % self.h

    def degree(self, x, y):
        m = self.bonds[y][x]
        return sum(1 for bit in (1, 2, 4, 8) if m & bit)

    def incident_energy(self, x, y, t):
        total = 0
        for d in DIRS:
            dx, dy, outbit, _ = d
            if not (self.bonds[y][x] & outbit):
                continue
            nx, ny = self.neighbor(x, y, (dx, dy))
            total += bond_weight(t, self.types[ny][nx], self.variant)
        return total

    def compatible(self, x, y, t):
        if self.degree(x, y) > VALENCE[t]:
            return False
        for d in DIRS:
            dx, dy, outbit, _ = d
            if not (self.bonds[y][x] & outbit):
                continue
            nx, ny = self.neighbor(x, y, (dx, dy))
            if bond_weight(t, self.types[ny][nx], self.variant) == 0:
                return False
        return True

    def bonded_mass(self):
        total = 0
        for y in range(self.h):
            for x in range(self.w):
                if self.bonds[y][x]:
                    total += MASS[self.types[y][x]]
        return total

    def total_energy(self):
        total = 0
        for y in range(self.h):
            for x in range(self.w):
                t = self.types[y][x]
                total += INTERNAL[t] + self.heat[y][x] + self.charge[y][x]
                # count east and south bonds once
                if self.bonds[y][x] & 2:
                    nx, ny = self.neighbor(x, y, (1, 0))
                    total += bond_weight(t, self.types[ny][nx], self.variant)
                if self.bonds[y][x] & 4:
                    nx, ny = self.neighbor(x, y, (0, 1))
                    total += bond_weight(t, self.types[ny][nx], self.variant)
        return total

    def catalyst_ok(self, x, y, op):
        # Small context table for the prototype only.
        wanted = (C, D) if op in ("incorporate", "release") else (A, B)
        for d in DIRS:
            dx, dy, outbit, _ = d
            if not (self.bonds[y][x] & outbit):
                continue
            nx, ny = self.neighbor(x, y, (dx, dy))
            if self.types[ny][nx] in wanted:
                return True
        return False

    def audit(self):
        ok = True
        if self.total_energy() != self.initial_energy:
            self.counts["conservation_violations"] += 1
            ok = False
        for y in range(self.h):
            for x in range(self.w):
                t = self.types[y][x]
                if self.degree(x, y) > VALENCE[t]:
                    self.counts["valence_violations"] += 1
                    ok = False
                for dx, dy, outbit, inbit in DIRS:
                    if self.bonds[y][x] & outbit:
                        nx, ny = self.neighbor(x, y, (dx, dy))
                        if not (self.bonds[ny][nx] & inbit):
                            self.counts["incompatible_violations"] += 1
                            ok = False
                        if bond_weight(t, self.types[ny][nx], self.variant) == 0:
                            self.counts["incompatible_violations"] += 1
                            ok = False
        return ok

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
                    w = bond_weight(ta, tb, self.variant)
                    threshold = w if weighted else 2
                    qa, qb = self.charge[y][x], self.charge[ny][nx]
                    if abs(qa - qb) >= threshold:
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
        hard = self.variant in ("props_hard_share",)
        accounted = self.variant in (
            "accounted_share", "catalyzed_accounted_share",
            "accounted_weighted_share")
        catalyzed = self.variant == "catalyzed_accounted_share"
        # Incorporation: bonded A/B + complementary free A/B -> bonded C + heat.
        if ta in (A, B) and tb in (A, B) and ta != tb:
            if catalyzed and not self.catalyst_ok(x, y, "incorporate"):
                self.counts["rejected_catalyst"] += 1
                return
            new = C
            if not self.compatible(x, y, new):
                self.counts["rejected_incompatible"] += 1
                return
            old_inc = self.incident_energy(x, y, ta)
            new_inc = self.incident_energy(x, y, new)
            delta = new_inc - old_inc
            if hard and delta != 0:
                self.counts["rejected_energy_gate"] += 1
                self.counts["energy_gate_rejections"] += 1
                return
            heat_new = self.heat[y][x] + 1 - delta
            if heat_new < 0 or heat_new > MAX_HEAT:
                self.counts["rejected_heat"] += 1
                return
            self.types[y][x] = new
            self.types[ny][nx] = EMPTY
            self.heat[y][x] = heat_new
            self.counts["incorporate"] += 1
            return
        # Release: bonded C, degree <= 1, charge > 0, empty neighbor.
        if ta == C and tb == EMPTY:
            if self.degree(x, y) > VALENCE[A] or self.charge[y][x] <= 0:
                return
            if catalyzed and not self.catalyst_ok(x, y, "release"):
                self.counts["rejected_catalyst"] += 1
                return
            if not self.compatible(x, y, A):
                self.counts["rejected_incompatible"] += 1
                return
            old_inc = self.incident_energy(x, y, C)
            new_inc = self.incident_energy(x, y, A)
            delta = new_inc - old_inc
            if hard and delta != 0:
                self.counts["rejected_energy_gate"] += 1
                self.counts["energy_gate_rejections"] += 1
                return
            heat_new = self.heat[y][x] - delta
            if heat_new < 0 or heat_new > MAX_HEAT:
                self.counts["rejected_heat"] += 1
                return
            self.types[y][x] = A
            self.types[ny][nx] = B
            self.charge[y][x] -= 1
            self.heat[y][x] = heat_new
            self.counts["release"] += 1
            return
        # Transmutation: exchange bonded type with a different free chemical.
        if tb in (A, B, C, D) and tb != ta:
            if catalyzed and not self.catalyst_ok(x, y, "transmute"):
                self.counts["rejected_catalyst"] += 1
                return
            if not self.compatible(x, y, tb):
                self.counts["rejected_incompatible"] += 1
                return
            old_inc = self.incident_energy(x, y, ta)
            new_inc = self.incident_energy(x, y, tb)
            delta = new_inc - old_inc
            if hard and delta != 0:
                self.counts["rejected_energy_gate"] += 1
                self.counts["energy_gate_rejections"] += 1
                return
            heat_new = self.heat[y][x] - delta
            if heat_new < 0 or heat_new > MAX_HEAT:
                self.counts["rejected_heat"] += 1
                return
            self.types[y][x], self.types[ny][nx] = tb, ta
            self.heat[y][x] = heat_new
            self.counts["transmute"] += 1
            return

    def run(self, steps):
        weighted = self.variant == "accounted_weighted_share"
        sharing = self.variant in (
            "props_hard_share", "accounted_share",
            "catalyzed_accounted_share", "accounted_weighted_share")
        cells = [(x, y) for y in range(self.h) for x in range(self.w)]
        for _ in range(steps):
            self.rng.shuffle(cells)
            for x, y in cells:
                if not self.bonds[y][x] or self.types[y][x] not in (A, B, C, D):
                    continue
                if self.rng.randrange(8) == 0:
                    self.attempt_at(x, y)
            if sharing:
                self.share(weighted=weighted)
            self.max_bonded_mass = max(self.max_bonded_mass,
                                       self.bonded_mass())
            if not self.audit():
                break
        return self.counts


VARIANTS = ("uniform", "props_hard_share", "accounted_share",
            "catalyzed_accounted_share", "accounted_weighted_share")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--output", type=pathlib.Path, required=True)
    p.add_argument("--seeds", type=int, nargs="+", default=list(range(1, 11)))
    p.add_argument("--steps", type=int, default=600)
    p.add_argument("--density", type=int, default=400)
    args = p.parse_args()
    rows = []
    for variant in VARIANTS:
        for seed in args.seeds:
            g = Grid(10, 10, variant, seed, density=args.density,
                     steps=args.steps)
            counts = g.run(args.steps)
            final_charge = [g.charge[y][x] for y in range(g.h)
                            for x in range(g.w) if g.types[y][x]]
            row = {"variant": variant, "seed": seed, "steps": args.steps,
                   "initial_bonded_mass": g.initial_bonded_mass,
                   "final_bonded_mass": g.bonded_mass(),
                   "max_bonded_mass": g.max_bonded_mass,
                   "final_total_charge": sum(final_charge),
                   "final_charge_variance": (
                       statistics.pvariance(final_charge)
                       if len(final_charge) > 1 else 0.0)}
            row.update(counts)
            rows.append(row)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    fields = []
    for row in rows:
        for key in row:
            if key not in fields:
                fields.append(key)
    with args.output.open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader()
        w.writerows(rows)
    grouped = {}
    for row in rows:
        grouped.setdefault(row["variant"], []).append(row)
    for variant, subset in grouped.items():
        def med(k):
            return statistics.median(float(r[k]) for r in subset)
        print(f"{variant:28s} inc={med('incorporate'):5.1f} "
              f"rel={med('release'):4.1f} tr={med('transmute'):6.1f} "
              f"gate={med('rejected_energy_gate'):5.1f} "
              f"heat_rej={med('rejected_heat'):4.1f} "
              f"cat_rej={med('rejected_catalyst'):5.1f} "
              f"shares={med('shares'):5.1f} "
              f"bonded_mass={med('final_bonded_mass'):5.1f} "
              f"viol={sum(int(r['conservation_violations']) + int(r['valence_violations']) + int(r['incompatible_violations']) for r in subset)}")
    print(f"wrote {len(rows)} runs to {args.output}")


if __name__ == "__main__":
    main()
