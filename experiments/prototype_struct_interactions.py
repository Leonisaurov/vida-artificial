#!/usr/bin/env python3
"""Abstract comparison of structural interactions and directional symmetry.

Builds on the existing small Python prototype (prototype_struct_chem.py is
imported and preserved as reference) without touching the C engine.  It
compares combinations of local structural chemistry, engine-like bond
formation and bond rewiring over controlled fixtures, and audits the release
rule in rotated/reflected configurations.

Modes:
  structural_chem_only          incorporation/release/transmute only.
  structural_chem_bond_form     plus bond formation between adjacent chemical
                                sites when valence allows and heat or charge
                                is available (charge first, like extended).
  structural_chem_bond_form_rewire
                                plus bond migration (LIFE_REORGANIZE).
  bond_form_only                reference for topology growth without
                                composition exchange.

Every accepted operation checks mass, A/B atoms, total energy (internal +
heat + charge + bonds), charge capacity [0, 15] per site, supported valence,
empty-with-bonds and bond-mask symmetry.  Bond rewiring intentionally changes
the graph; structural chemistry and bond formation may grow or rearrange the
graph as declared by their mechanism, which is reported separately from
invariant violations.

Symmetry audit: release is applied in four directions on equivalent fixtures
and must always produce bonded A + free B (the corrected engine convention).
The prior horizontal/vertical bias is documented in docs/modelo.md.
"""
import argparse
import collections
import copy
import csv
import pathlib
import sys
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import prototype_struct_chem as base  # noqa: E402

EMPTY, A, B, C, D = base.EMPTY, base.A, base.B, base.C, base.D
INFO = base.INFO
N, E, S, W = base.N, base.E, base.S, base.W
DIRS = base.DIRS
H = W = base.W
CHARGE_MAX = 15

EXTRA_FIXTURES = (
    "growth_chain_C4_energy",
    "interaction_dimer_C_freeD_energy",
    "interaction_chain_CCC_free_AB_energy",
)
FIXTURES = tuple(base.FIXTURES) + EXTRA_FIXTURES


def fresh_fixture(name):
    if name not in EXTRA_FIXTURES:
        return base.fresh_fixture(name)
    g = base.blank()
    if name == "growth_chain_C4_energy":
        for x in (1, 2, 3, 4):
            base.put(g, x, 3, C, heat=1 if x == 4 else 0,
                     charge=1 if x == 4 else 0)
        for x in (1, 2, 3):
            base.link(g, x, 3, x + 1, 3)
        base.put(g, 5, 3, C)          # free C can bond to the end
        base.put(g, 4, 2, B, heat=1)  # free matter for exchange/incorporation
    elif name == "interaction_dimer_C_freeD_energy":
        base.put(g, 2, 4, C, heat=1)
        base.put(g, 3, 4, C, charge=1)
        base.link(g, 2, 4, 3, 4)
        base.put(g, 2, 3, D, heat=1)  # free D can transmute or bond
        base.put(g, 4, 4, A)
    elif name == "interaction_chain_CCC_free_AB_energy":
        for x in (2, 3, 4):
            base.put(g, x, 4, C, heat=1, charge=1)
        base.link(g, 2, 4, 3, 4)
        base.link(g, 3, 4, 4, 4)
        base.put(g, 1, 4, B, heat=1)  # next to charged end C
        base.put(g, 5, 4, A, heat=1)
        base.put(g, 2, 3, D, heat=1)
    return g


def charge_capacity_violations(g):
    bad = 0
    for y in range(H):
        for x in range(W):
            q = g["charge"][y][x]
            if q < 0 or q > CHARGE_MAX:
                bad += 1
    return bad


def reconcile(state, before, kind, labels):
    conserved = all(base.totals(state)[k] == before[k]
                    for k in ("mass", "a", "b", "energy"))
    after = base.totals(state)
    val, empty_b, sym = base.structural_violations(state)
    cap = charge_capacity_violations(state)
    labels["accepted_ops"] += 1
    labels["ops_by_kind_" + kind] = labels.get("ops_by_kind_" + kind, 0) + 1
    if not conserved:
        labels["conservation_failures"] += 1
    if after["charge"] != before["charge"] and kind != "bond_form" and kind != "release":
        labels["charge_conservation_failures"] = labels.get(
            "charge_conservation_failures", 0) + 1
    labels["valence_violations"] += val
    labels["empty_with_bonds"] += empty_b
    labels["symmetry_errors"] += sym
    labels["capacity_violations"] += cap
    if val or empty_b or sym or cap or not conserved:
        labels["violating_ops"] += 1


def try_bond_form(g, x, y, bit, labels):
    if g["bonds"][y][x] & bit:
        return False
    n = base.neighbor(x, y, bit, *base.dir_delta(bit))
    if n is None:
        return False
    nx, ny = n
    t1, t2 = g["type"][y][x], g["type"][ny][nx]
    if t1 == EMPTY or t2 == EMPTY or t1 not in INFO or t2 not in INFO:
        return False
    if g["bonds"][ny][nx] & base.OPP[bit]:
        return False
    if base.degree(g["bonds"][y][x]) >= INFO[t1][4]:
        return False
    if base.degree(g["bonds"][ny][nx]) >= INFO[t2][4]:
        return False
    use_charge = g["charge"][y][x] > 0
    if use_charge:
        if g["charge"][y][x] > CHARGE_MAX:
            return False
    elif g["heat"][y][x] <= 0:
        return False
    before = base.totals(g)
    if use_charge:
        g["charge"][y][x] -= 1
    else:
        g["heat"][y][x] -= 1
    g["bonds"][y][x] |= bit
    g["bonds"][ny][nx] |= base.OPP[bit]
    reconcile(g, before, "bond_form", labels)
    return True


def pass_mode(mode, g, sweeps):
    labels = {
        "accepted_ops": 0, "conservation_failures": 0,
        "charge_conservation_failures": 0, "valence_violations": 0,
        "empty_with_bonds": 0, "symmetry_errors": 0,
        "capacity_violations": 0, "violating_ops": 0, "rejected_valence": 0,
    }
    before_sites = base.bond_sites(g)
    before_edges = base.bond_edges(g)
    before_totals = base.totals(g)
    before_types = copy.deepcopy(g["type"])
    for _sweep in range(sweeps):
        if mode in ("structural_chem_only", "structural_chem_bond_form",
                    "structural_chem_bond_form_rewire"):
            for y in range(H):
                for x in range(W):
                    for _nm, bit, dx, dy in DIRS:
                        if base.try_current(g, x, y, bit, labels):
                            break
        if mode in ("structural_chem_bond_form",
                    "structural_chem_bond_form_rewire", "bond_form_only"):
            for y in range(H):
                for x in range(W):
                    for _nm, bit, dx, dy in DIRS:
                        if try_bond_form(g, x, y, bit, labels):
                            break
        if mode == "structural_chem_bond_form_rewire":
            for y in range(H):
                for x in range(W):
                    for _nm, bit, dx, dy in DIRS:
                        if base.try_rewire(g, x, y, bit, labels):
                            break
    after_totals = base.totals(g)
    type_changes = sum(1 for y in range(H) for x in range(W)
                       if g["type"][y][x] != before_types[y][x])
    labels.update({
        "type_changes": type_changes,
        "heat_delta": after_totals["heat"] - before_totals["heat"],
        "charge_delta": after_totals["charge"] - before_totals["charge"],
        "bond_count_delta": after_totals["bonds"] - before_totals["bonds"],
        "bond_sites_changed": int(base.bond_sites(g) != before_sites),
        "bond_edges_changed": int(base.bond_edges(g) != before_edges),
        "sweeps": sweeps,
    })
    return labels


MODES = (
    "structural_chem_only",
    "structural_chem_bond_form",
    "structural_chem_bond_form_rewire",
    "bond_form_only",
)


def run_mode(mode, repeats, sweeps):
    fixture_rows = []
    agg = {
        "mode": mode, "fixtures": len(FIXTURES), "sweeps": sweeps,
        "accepted_ops": 0, "incorporations": 0, "releases": 0,
        "transmutes": 0, "rewires": 0, "bond_formations": 0,
        "conservation_failures": 0, "charge_conservation_failures": 0,
        "valence_violations": 0, "empty_with_bonds": 0,
        "symmetry_errors": 0, "capacity_violations": 0, "violating_ops": 0,
        "rejected_valence": 0, "type_changes": 0, "heat_delta": 0,
        "charge_delta": 0, "bond_count_delta": 0,
        "bond_sites_changed_fixtures": 0, "bond_edges_changed_fixtures": 0,
    }
    for name in FIXTURES:
        g = fresh_fixture(name)
        labels = pass_mode(mode, g, sweeps)
        fixture_rows.append({"mode": mode, "fixture": name, **labels})
        agg["accepted_ops"] += labels["accepted_ops"]
        agg["incorporations"] += labels.get("ops_by_kind_incorporate", 0)
        agg["releases"] += labels.get("ops_by_kind_release", 0)
        agg["transmutes"] += labels.get("ops_by_kind_transmute", 0)
        agg["rewires"] += labels.get("ops_by_kind_rewire", 0)
        agg["bond_formations"] += labels.get("ops_by_kind_bond_form", 0)
        for key in ("conservation_failures", "charge_conservation_failures",
                    "valence_violations", "empty_with_bonds", "symmetry_errors",
                    "capacity_violations", "violating_ops", "rejected_valence",
                    "type_changes", "heat_delta", "charge_delta",
                    "bond_count_delta"):
            agg[key] += labels[key]
        agg["bond_sites_changed_fixtures"] += labels["bond_sites_changed"]
        agg["bond_edges_changed_fixtures"] += labels["bond_edges_changed"]
    start = time.perf_counter()
    total_ops = 0
    for _ in range(repeats):
        for name in FIXTURES:
            g = fresh_fixture(name)
            total_ops += pass_mode(mode, g, sweeps)["accepted_ops"]
    elapsed = time.perf_counter() - start
    agg.update({
        "valid_conservation": int(agg["conservation_failures"] == 0 and
                                  agg["charge_conservation_failures"] == 0),
        "valid_valence": int(agg["valence_violations"] == 0 and
                             agg["empty_with_bonds"] == 0),
        "valid_symmetry": int(agg["symmetry_errors"] == 0),
        "valid_capacity": int(agg["capacity_violations"] == 0),
        "valid_all": int(agg["violating_ops"] == 0),
        "changes_bond_graph": int(agg["bond_sites_changed_fixtures"] > 0 or
                                  agg["bond_edges_changed_fixtures"] > 0),
        "repeats": repeats,
        "seconds": round(elapsed, 6),
        "us_per_fixture": round(elapsed / (repeats * len(FIXTURES)) * 1e6, 3),
        "ops_per_second": round(total_ops / elapsed, 1) if elapsed > 0 else 0.0,
    })
    return agg, fixture_rows


def symmetry_audit():
    rows = []
    ok_all = True
    for idx, (name, bit, dx, dy) in enumerate(DIRS):
        g = base.blank()
        base.put(g, 3, 3, C, charge=1)
        base.put(g, 3 + dx, 3 + dy, EMPTY)
        # Give the releasing C an existing bond in a different direction so
        # the fixture is a bonded site (degree 1, valid for A after release).
        pname, pbit, pdx, pdy = DIRS[(idx + 1) % 4]
        base.put(g, 3 + pdx, 3 + pdy, C)
        base.link(g, 3, 3, 3 + pdx, 3 + pdy)
        labels = {
            "accepted_ops": 0, "conservation_failures": 0,
            "valence_violations": 0, "empty_with_bonds": 0,
            "symmetry_errors": 0, "violating_ops": 0, "rejected_valence": 0,
        }
        before = base.totals(g)
        accepted = base.try_current(g, 3, 3, bit, labels)
        bonded = g["type"][3][3]
        free = g["type"][3 + dy][3 + dx]
        ok = accepted and bonded == A and free == B and base.totals(g)["energy"] == before["energy"]
        ok_all = ok_all and ok
        rows.append({
            "direction": name, "accepted": int(bool(accepted)),
            "bonded_type": bonded, "free_type": free,
            "expected_bonded": A, "expected_free": B,
            "charge_after": g["charge"][3][3],
            "energy_conserved": int(base.totals(g)["energy"] == before["energy"]),
            "symmetric": int(bool(ok)),
        })
    return rows, ok_all


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--output", type=pathlib.Path, required=True)
    p.add_argument("--fixtures-output", type=pathlib.Path)
    p.add_argument("--symmetry-output", type=pathlib.Path)
    p.add_argument("--repeats", type=int, default=100)
    p.add_argument("--sweeps", type=int, default=3)
    args = p.parse_args()
    if args.repeats < 1 or args.sweeps < 1:
        raise SystemExit("repeats and sweeps must be >= 1")
    summary, details = [], []
    for mode in MODES:
        agg, rows = run_mode(mode, args.repeats, args.sweeps)
        summary.append(agg)
        details.extend(rows)
    sym_rows, sym_ok = symmetry_audit()
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("w", newline="") as f:
        writer = csv.DictWriter(f, list(summary[0]))
        writer.writeheader()
        writer.writerows(summary)
    if args.fixtures_output:
        args.fixtures_output.parent.mkdir(parents=True, exist_ok=True)
        fields = []
        for row in details:
            for key in row:
                if key not in fields:
                    fields.append(key)
        with args.fixtures_output.open("w", newline="") as f:
            writer = csv.DictWriter(f, fieldnames=fields)
            writer.writeheader()
            writer.writerows(details)
    if args.symmetry_output:
        args.symmetry_output.parent.mkdir(parents=True, exist_ok=True)
        with args.symmetry_output.open("w", newline="") as f:
            writer = csv.DictWriter(f, list(sym_rows[0]))
            writer.writeheader()
            writer.writerows(sym_rows)
    for row in summary:
        print(row["mode"], "ops=", row["accepted_ops"],
              "bond_form=", row["bond_formations"],
              "valid_all=", row["valid_all"],
              "changes_graph=", row["changes_bond_graph"],
              "us/fixture=", row["us_per_fixture"])
    print("release_symmetry_ok=", sym_ok)
    if not sym_ok:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
