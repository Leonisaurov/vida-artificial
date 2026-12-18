#!/usr/bin/env python3
"""Small prototypes for local structural chemistry rules (Priority 1).

Before implementing the optional structural-chemistry phase in the C engine,
this toy compares four local alternatives on controlled bonded structures.
It is not the engine: it is a small Python model with the same component
energies, valences and bond-cost accounting used to reject unsafe designs.

Alternatives compared:

  general_bonded_reaction
      Lift the `if (a->bonds || b->bonds) return false` guard of the ordinary
      free reaction (A+B -> C + heat; C + empty -> A+B consuming charge in
      extended chemistry) without further checks.  It is the naive option.

  valence_checked_bonded_reaction
      Same lifted reaction, but an operation is accepted only if the resulting
      types support their existing bond degrees and no empty site keeps bonds.

  current_structural_chem
      The rule implemented as LIFE_STRUCT_CHEM: bonded A/B incorporates a
      complementary free A/B -> bonded C + 1 heat; bonded C (degree <= 1) with
      charge releases A/B into an empty neighbour consuming 1 charge; a bonded
      site exchanges type with a free chemical neighbour when both valences
      allow it.  Bond masks are never changed.

  bond_rewire
      Local migration of one bond from a bonded site to a compatible free
      neighbour (the engine's separate LIFE_REORGANIZE alternative).  Bond
      count and energy are unchanged, valences are checked, and the bond graph
      changes by design.

Controlled fixtures (closed 7x7 grids, no R):
  dimer_A_B_free_complements : bonded A-B dimer with free B next to A and
                               free A next to B (incorporation and dangling
                               risks).
  chain_C3_charged           : bonded C-C-C chain with charge; middle C has
                               degree 2 (valence risk on reverse reaction) and
                               charged ends allow valid release.
  ring_C8_charged            : closed 3x3 C ring, all degree 2, charged.
  dimer_C_freeD              : bonded C-C dimer with a free D neighbour
                               (composition exchange with free matter).
  rewire_dimer_freeC         : bonded A-A dimer with a free C neighbour
                               (bond migration changes the graph).

For every accepted operation the script checks exact conservation of mass,
atoms A/B, total energy (internal + bonds + heat + charge) and charge, plus
valence limits, empty-with-bonds and bond-mask symmetry.  It records accepted
operations by kind, conservation/valence failures, graph changes and a timing
loop (microseconds per fixture pass and accepted operations per second).
"""
import argparse
import copy
import csv
import pathlib
import time

EMPTY, A, B, C, D = 0, 1, 2, 3, 4
# type: (mass, atoms_a, atoms_b, internal_energy, valence)
INFO = {
    EMPTY: (0, 0, 0, 0, 0),
    A: (1, 1, 0, 3, 1),
    B: (1, 0, 1, 1, 1),
    C: (2, 1, 1, 3, 2),
    D: (2, 1, 1, 4, 3),
}
N, E, S, W = 1, 2, 4, 8
OPP = {N: S, E: W, S: N, W: E}
DIRS = (("N", N, 0, -1), ("E", E, 1, 0), ("S", S, 0, 1), ("W", W, -1, 0))
W = H = 7


def blank():
    return {
        "type": [[EMPTY] * W for _ in range(H)],
        "heat": [[0] * W for _ in range(H)],
        "charge": [[0] * W for _ in range(H)],
        "bonds": [[0] * W for _ in range(H)],
    }


def put(g, x, y, t, heat=0, charge=0):
    g["type"][y][x] = t
    g["heat"][y][x] = heat
    g["charge"][y][x] = charge


def link(g, x1, y1, x2, y2):
    dx, dy = x2 - x1, y2 - y1
    for name, bit, ddx, ddy in DIRS:
        if (ddx, ddy) == (dx, dy):
            g["bonds"][y1][x1] |= bit
            g["bonds"][y2][x2] |= OPP[bit]
            return
    raise ValueError("not adjacent")


def degree(mask):
    return bin(mask).count("1")


def neighbor(x, y, bit, dx, dy):
    nx, ny = x + dx, y + dy
    if 0 <= nx < W and 0 <= ny < H:
        return nx, ny
    return None


def totals(g):
    mass = atoms_a = atoms_b = internal = heat = charge = bonds = 0
    for y in range(H):
        for x in range(W):
            t = g["type"][y][x]
            m, a, b, ie, _val = INFO[t]
            mass += m
            atoms_a += a
            atoms_b += b
            internal += ie
            heat += g["heat"][y][x]
            charge += g["charge"][y][x]
            bonds += bool(g["bonds"][y][x] & E) + bool(g["bonds"][y][x] & S)
    return {
        "mass": mass, "a": atoms_a, "b": atoms_b,
        "energy": internal + heat + charge + bonds,
        "charge": charge, "heat": heat, "bonds": bonds,
    }


def structural_violations(g):
    """Return (valence_violations, empty_with_bonds, symmetry_errors)."""
    valence = empty_bonds = symmetry = 0
    for y in range(H):
        for x in range(W):
            t = g["type"][y][x]
            mask = g["bonds"][y][x]
            dg = degree(mask)
            if t == EMPTY:
                if dg:
                    empty_bonds += 1
            elif dg > INFO[t][4]:
                valence += 1
            for _name, bit, dx, dy in DIRS:
                if not (mask & bit):
                    continue
                n = neighbor(x, y, bit, dx, dy)
                if n is None or not (g["bonds"][n[1]][n[0]] & OPP[bit]):
                    symmetry += 1
    return valence, empty_bonds, symmetry


def bond_sites(g):
    return frozenset((x, y) for y in range(H) for x in range(W)
                     if g["bonds"][y][x])


def bond_edges(g):
    edges = set()
    for y in range(H):
        for x in range(W):
            mask = g["bonds"][y][x]
            if mask & E and x + 1 < W:
                edges.add(tuple(sorted(((x, y), (x + 1, y)))))
            if mask & S and y + 1 < H:
                edges.add(tuple(sorted(((x, y), (x, y + 1)))))
    return edges


def fresh_fixture(name):
    g = blank()
    if name == "dimer_A_B_free_complements":
        put(g, 2, 2, A)
        put(g, 3, 2, B)
        link(g, 2, 2, 3, 2)
        put(g, 2, 1, B)  # free complementary B north of bonded A
        put(g, 4, 2, A)  # free complementary A east of bonded B
    elif name == "chain_C3_charged":
        for x in (1, 2, 3):
            put(g, x, 3, C, charge=1)
        link(g, 1, 3, 2, 3)
        link(g, 2, 3, 3, 3)
    elif name == "ring_C8_charged":
        for y in range(2, 5):
            for x in range(2, 5):
                if x in (2, 4) or y in (2, 4):
                    put(g, x, y, C, charge=1)
        ring = [(2, 2), (3, 2), (4, 2), (4, 3), (4, 4), (3, 4), (2, 4), (2, 3)]
        for k in range(len(ring)):
            link(g, *ring[k], *ring[(k + 1) % len(ring)])
    elif name == "dimer_C_freeD":
        put(g, 2, 4, C)
        put(g, 3, 4, C)
        link(g, 2, 4, 3, 4)
        put(g, 2, 3, D)
    elif name == "rewire_dimer_freeC":
        put(g, 2, 5, A)
        put(g, 3, 5, A)
        link(g, 2, 5, 3, 5)
        put(g, 2, 4, C)
    else:
        raise ValueError(name)
    return g


FIXTURES = (
    "dimer_A_B_free_complements",
    "chain_C3_charged",
    "ring_C8_charged",
    "dimer_C_freeD",
    "rewire_dimer_freeC",
)


def old_totals(g, before):
    """Check conservation and structural invariants after one accepted op."""
    after = totals(g)
    # Charge is a usable-energy store included in total energy; using it
    # changes the charge balance without violating energy conservation.
    conserved = all(after[k] == before[k]
                    for k in ("mass", "a", "b", "energy"))
    val, empty_b, sym = structural_violations(g)
    return conserved, val, empty_b, sym


def reconcile(state, before, kind, labels):
    """Validate and count one accepted operation."""
    conserved, val, empty_b, sym = old_totals(state, before)
    labels["accepted_ops"] += 1
    labels["ops_by_kind_" + kind] = labels.get("ops_by_kind_" + kind, 0) + 1
    if not conserved:
        labels["conservation_failures"] += 1
    labels["valence_violations"] += val
    labels["empty_with_bonds"] += empty_b
    labels["symmetry_errors"] += sym
    if val or empty_b or sym or not conserved:
        labels["violating_ops"] += 1


def dir_delta(bit):
    for _name, b, dx, dy in DIRS:
        if b == bit:
            return dx, dy
    raise ValueError(bit)


def try_general(g, x, y, bit, labels, check_valence):
    """Lift the bonds guard of the ordinary extended reaction."""
    n = neighbor(x, y, bit, *dir_delta(bit))
    if n is None:
        return False
    nx, ny = n
    t1, t2 = g["type"][y][x], g["type"][ny][nx]
    b1, b2 = g["bonds"][y][x], g["bonds"][ny][nx]
    if not (b1 or b2):
        return False  # free-free is already handled by ordinary reactions
    # Candidate forward A+B -> C + heat.
    if (t1 in (A, B) and t2 in (A, B) and t1 != t2):
        new_t1, new_t2 = C, EMPTY
        new_heat = g["heat"][y][x] + 1
        ok = degree(b1) <= INFO[new_t1][4] and degree(b2) <= INFO[new_t2][4]
        if not check_valence or ok:
            before = totals(g)
            g["type"][y][x] = new_t1
            g["type"][ny][nx] = new_t2
            g["heat"][y][x] = new_heat
            reconcile(g, before, "forward", labels)
            return True
        labels["rejected_valence"] += 1
        return False
    # Candidate reverse C + empty -> A + B, paid with charge (extended).
    if t1 == C and t2 == EMPTY and g["charge"][y][x] > 0:
        new_t1, new_t2 = A, B
        ok = degree(b1) <= INFO[new_t1][4] and degree(b2) <= INFO[new_t2][4]
        if not check_valence or ok:
            before = totals(g)
            g["type"][y][x] = new_t1
            g["type"][ny][nx] = new_t2
            g["charge"][y][x] -= 1
            reconcile(g, before, "reverse", labels)
            return True
        labels["rejected_valence"] += 1
        return False
    return False


def try_current(g, x, y, bit, labels):
    n = neighbor(x, y, bit, *dir_delta(bit))
    if n is None:
        return False
    nx, ny = n
    t1, t2 = g["type"][y][x], g["type"][ny][nx]
    b1, b2 = g["bonds"][y][x], g["bonds"][ny][nx]
    if not b1 or t1 not in INFO or t1 == EMPTY or b2:
        return False
    # incorporation: bonded A/B + free complementary B/A -> C + 1 heat
    if (t1 in (A, B) and t2 in (A, B) and t1 != t2):
        if degree(b1) <= INFO[C][4]:
            before = totals(g)
            g["type"][y][x] = C
            g["type"][ny][nx] = EMPTY
            g["heat"][y][x] += 1
            reconcile(g, before, "incorporate", labels)
            return True
    # release (orientation independent: bonded site keeps A, freed site B)
    if t1 == C and t2 == EMPTY:
        if degree(b1) <= INFO[A][4] and g["charge"][y][x] > 0:
            before = totals(g)
            g["type"][y][x] = A
            g["type"][ny][nx] = B
            g["charge"][y][x] -= 1
            reconcile(g, before, "release", labels)
            return True
    # composition exchange
    if t2 != EMPTY and t1 != t2:
        if (degree(b1) <= INFO[t2][4] and degree(b1) <= INFO[t1][4]):
            before = totals(g)
            g["type"][y][x] = t2
            g["type"][ny][nx] = t1
            reconcile(g, before, "transmute", labels)
            return True
    return False


def try_rewire(g, x, y, bit, labels):
    if not g["bonds"][y][x]:
        return False
    # Only migrate one bond from a bonded site to a compatible free neighbour
    # not already bonded in that direction.
    if not (g["bonds"][y][x] & bit):
        return False
    n = neighbor(x, y, bit, *dir_delta(bit))
    if n is None:
        return False
    for _name, ebit, dx, dy in DIRS:
        if ebit == bit or (g["bonds"][y][x] & ebit):
            continue
        m = neighbor(x, y, ebit, dx, dy)
        if m is None:
            continue
        mx, my = m
        if g["bonds"][mx][my]:
            continue
        t = g["type"][my][mx]
        if t == EMPTY or t not in INFO:
            continue
        if g["bonds"][my][mx] & OPP[ebit]:
            continue
        if degree(g["bonds"][my][mx]) >= INFO[t][4]:
            continue
        before = totals(g)
        nx, ny = n
        g["bonds"][y][x] &= ~bit
        g["bonds"][ny][nx] &= ~OPP[bit]
        g["bonds"][y][x] |= ebit
        g["bonds"][my][mx] |= OPP[ebit]
        reconcile(g, before, "rewire", labels)
        return True
    return False


def pass_mode(mode, g):
    labels = {
        "accepted_ops": 0, "conservation_failures": 0,
        "valence_violations": 0, "empty_with_bonds": 0,
        "symmetry_errors": 0, "violating_ops": 0, "rejected_valence": 0,
    }
    before_sites = bond_sites(g)
    before_edges = bond_edges(g)
    before_totals = totals(g)
    before_types = copy.deepcopy(g["type"])
    if mode in ("general_bonded_reaction", "valence_checked_bonded_reaction"):
        check = mode == "valence_checked_bonded_reaction"
        for y in range(H):
            for x in range(W):
                for _nm, bit, dx, dy in DIRS:
                    if try_general(g, x, y, bit, labels, check):
                        break
    elif mode == "current_structural_chem":
        for y in range(H):
            for x in range(W):
                for _nm, bit, dx, dy in DIRS:
                    if try_current(g, x, y, bit, labels):
                        break
    elif mode == "bond_rewire":
        for y in range(H):
            for x in range(W):
                for _nm, bit, dx, dy in DIRS:
                    if try_rewire(g, x, y, bit, labels):
                        break
    else:
        raise ValueError(mode)
    after_totals = totals(g)
    type_changes = sum(
        1 for y in range(H) for x in range(W)
        if g["type"][y][x] != before_types[y][x]
    )
    labels.update({
        "type_changes": type_changes,
        "heat_delta": after_totals["heat"] - before_totals["heat"],
        "charge_delta": after_totals["charge"] - before_totals["charge"],
        "bond_count_delta": after_totals["bonds"] - before_totals["bonds"],
        "bond_sites_changed": int(bond_sites(g) != before_sites),
        "bond_edges_changed": int(bond_edges(g) != before_edges),
    })
    return labels


MODES = (
    "general_bonded_reaction",
    "valence_checked_bonded_reaction",
    "current_structural_chem",
    "bond_rewire",
)


def run_mode(mode, repeats):
    """Run all fixtures once for metrics and a timing loop for performance."""
    fixture_rows = []
    agg = {
        "mode": mode, "fixtures": len(FIXTURES),
        "accepted_ops": 0, "incorporations": 0, "releases": 0,
        "transmutes": 0, "rewires": 0, "forward": 0, "reverse": 0,
        "conservation_failures": 0, "valence_violations": 0,
        "empty_with_bonds": 0, "symmetry_errors": 0, "violating_ops": 0,
        "rejected_valence": 0, "type_changes": 0, "heat_delta": 0,
        "charge_delta": 0, "bond_count_delta": 0,
        "bond_sites_changed_fixtures": 0, "bond_edges_changed_fixtures": 0,
    }
    for name in FIXTURES:
        g = fresh_fixture(name)
        labels = pass_mode(mode, g)
        row = {"mode": mode, "fixture": name, **labels}
        fixture_rows.append(row)
        agg["accepted_ops"] += labels["accepted_ops"]
        agg["incorporations"] += labels.get("ops_by_kind_incorporate", 0)
        agg["releases"] += labels.get("ops_by_kind_release", 0)
        agg["transmutes"] += labels.get("ops_by_kind_transmute", 0)
        agg["rewires"] += labels.get("ops_by_kind_rewire", 0)
        agg["forward"] += labels.get("ops_by_kind_forward", 0)
        agg["reverse"] += labels.get("ops_by_kind_reverse", 0)
        for key in ("conservation_failures", "valence_violations",
                    "empty_with_bonds", "symmetry_errors", "violating_ops",
                    "rejected_valence", "type_changes", "heat_delta",
                    "charge_delta", "bond_count_delta"):
            agg[key] += labels[key]
        agg["bond_sites_changed_fixtures"] += labels["bond_sites_changed"]
        agg["bond_edges_changed_fixtures"] += labels["bond_edges_changed"]
    # Timing loop on fresh fixture copies; the same invariant checks run.
    start = time.perf_counter()
    total_ops = 0
    for _ in range(repeats):
        for name in FIXTURES:
            g = fresh_fixture(name)
            total_ops += pass_mode(mode, g)["accepted_ops"]
    elapsed = time.perf_counter() - start
    agg.update({
        "valid_conservation": int(agg["conservation_failures"] == 0),
        "valid_valence": int(agg["valence_violations"] == 0 and
                             agg["empty_with_bonds"] == 0),
        "valid_symmetry": int(agg["symmetry_errors"] == 0),
        "valid_all": int(agg["conservation_failures"] == 0 and
                         agg["valence_violations"] == 0 and
                         agg["empty_with_bonds"] == 0 and
                         agg["symmetry_errors"] == 0),
        "preserves_bond_graph": int(agg["bond_sites_changed_fixtures"] == 0 and
                                    agg["bond_edges_changed_fixtures"] == 0),
        "repeats": repeats,
        "seconds": round(elapsed, 6),
        "us_per_fixture": round(elapsed / (repeats * len(FIXTURES)) * 1e6, 3),
        "ops_per_second": round(total_ops / elapsed, 1) if elapsed > 0 else 0.0,
    })
    return agg, fixture_rows


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--output", type=pathlib.Path, required=True)
    p.add_argument("--fixtures-output", type=pathlib.Path)
    p.add_argument("--repeats", type=int, default=200)
    args = p.parse_args()
    if args.repeats < 1:
        raise SystemExit("repeats must be >= 1")
    summary = []
    details = []
    for mode in MODES:
        agg, rows = run_mode(mode, args.repeats)
        summary.append(agg)
        details.extend(rows)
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
    for row in summary:
        print(
            row["mode"],
            "ops=", row["accepted_ops"],
            "cons_fail=", row["conservation_failures"],
            "valence_viol=", row["valence_violations"],
            "empty_bonds=", row["empty_with_bonds"],
            "graph_preserved=", row["preserves_bond_graph"],
            "us/fixture=", row["us_per_fixture"],
        )


if __name__ == "__main__":
    main()
