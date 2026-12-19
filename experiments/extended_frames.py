#!/usr/bin/env python3
"""Read-only helpers for saved worlds with optional extended/open phases.

The original ``experiments/run.py`` reader only understands version-1 worlds
without charge.  Phase 15 experiments use extended/structural/bond-accounting
worlds, whose snapshots add one charge byte per site and (for open universes)
extra ledger fields in the header.  This module parses those snapshots without
changing the world or depending on the tracker.  It is shared by the indirect
energy and spontaneous-structure experiments.
"""
import collections
import pathlib
import random
import struct

MAGIC = b"LIFE17\r\n"
BASE_HEADER = 232  # magic+version+rules+config+mode/boundary+rng+history
LIFE_EXTENDED = 1 << 6
LIFE_OPEN_ENERGY = 1 << 9
LIFE_SPATIAL_ENERGY = 1 << 11
LIFE_DISPERSED = 0
LIFE_CONTROL = 1
LIFE_PERIODIC = 0
DIRS = ((1, 0, -1), (2, 1, 0), (4, 0, 1), (8, -1, 0))
TYPE_NAMES = ("empty", "A", "B", "C", "R", "D")
INTERNAL = (0, 3, 1, 3, 0, 4)  # LIFE_EMPTY,A,B,C,R,D


def read_frame(path):
    """Parse a saved .life world and return a dictionary of read-only fields."""
    data = pathlib.Path(path).read_bytes()
    if data[:8] != MAGIC or len(data) < BASE_HEADER + 8:
        raise ValueError(f"invalid snapshot {path}")
    version, rules = struct.unpack_from("<II", data, 8)
    if version < 1 or version > 5 or rules != 1:
        raise ValueError(f"unsupported snapshot version/rules: {path}")
    cfg = struct.unpack_from("<8I", data, 16)
    width, height, density, heat, mutation, phases, flux, substeps = cfg
    mode, boundary = struct.unpack_from("<2I", data, 48)
    if mode > LIFE_CONTROL or boundary > 1:
        raise ValueError(f"invalid mode/boundary in {path}")
    offset = 56
    extended = bool(phases & LIFE_EXTENDED) or version >= 2
    external = {"initial_reservoir": 0, "reservoir": 0, "inflow": 0, "supplied": 0}
    open_fields = {}
    if phases & LIFE_OPEN_ENERGY:
        ext_mode, ext_stock, ext_rate, ext_period, ext_xfer = struct.unpack_from(
            "<5I", data, offset)
        offset += 20
        open_fields = {
            "ext_mode": ext_mode, "ext_stock": ext_stock,
            "ext_rate": ext_rate, "ext_period": ext_period,
            "ext_xfer": ext_xfer,
        }
        if phases & LIFE_SPATIAL_ENERGY:
            supply_zone, sink_zone, sink_rate = struct.unpack_from(
                "<3I", data, offset)
            offset += 12
            open_fields.update({
                "supply_zone": supply_zone, "sink_zone": sink_zone,
                "sink_rate": sink_rate,
            })
        (external["initial_reservoir"], external["reservoir"],
         external["inflow"], external["supplied"]) = struct.unpack_from(
            "<4Q", data, offset)
        offset += 32
    open_extension = 0
    if phases & LIFE_OPEN_ENERGY:
        open_extension = 20 + 32
        if phases & LIFE_SPATIAL_ENERGY:
            open_extension += 12
    if offset != 56 + open_extension:
        raise ValueError(f"unexpected header offset in {path}: {offset}")
    rng_state, rng_inc = struct.unpack_from("<2Q", data, offset)
    offset += 16
    history_values = struct.unpack_from("<20Q", data, offset)
    offset += 160
    expected_header = BASE_HEADER + open_extension
    if offset != expected_header:
        raise ValueError(f"unexpected header offset in {path}: {offset}")
    tick = history_values[0]
    stride = 7 + (1 if extended else 0) + (24 if mode == LIFE_CONTROL else 0)
    expected_len = offset + width * height * stride + 8
    if len(data) != expected_len:
        raise ValueError(
            f"invalid snapshot length in {path}: {len(data)} != {expected_len}")
    types = bytearray(width * height)
    bonds = bytearray(width * height)
    heat = [0] * (width * height)
    charge = bytearray(width * height)
    for i in range(width * height):
        pos = offset + i * stride
        typ, bond, _gene, site_heat = struct.unpack_from("<BBBI", data, pos)
        types[i] = typ
        bonds[i] = bond
        heat[i] = site_heat
        if extended:
            charge[i] = data[pos + 7]
    return {
        "path": str(path), "version": version, "phases": phases,
        "width": width, "height": height, "density": density,
        "config_heat": heat, "mutation": mutation, "flux": flux,
        "substeps": substeps, "mode": mode, "boundary": boundary,
        "extended": extended, "open_fields": open_fields,
        "external": external, "rng_state": rng_state, "rng_inc": rng_inc,
        "history": history_values, "tick": tick,
        "types": types, "bonds": bonds, "heat": heat, "charge": charge,
    }


def group_records(width, height, boundary, types, bonds, heat=None,
                  charge=None):
    """Return bonded components with members, topology, composition, energy.

    Groups contain only sites with a non-zero bond mask, matching the engine's
    definition of bonded groups.  Signatures are explicit about site
    type/degree and undirected edge type pairs.
    """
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
                if boundary == LIFE_PERIODIC:
                    nx, ny = nx % width, ny % height
                elif not (0 <= nx < width and 0 <= ny < height):
                    raise ValueError("bond crosses boundary of a closed world")
                b = ny * width + nx
                if labels[b] < 0:
                    labels[b] = label
                    queue.append(b)
        sizes.append(len(queue))
    members = [set() for _ in sizes]
    sigs = [collections.Counter() for _ in sizes]
    comp = [[0] * 7 for _ in sizes]
    charges = [0] * len(sizes)
    heats = [0] * len(sizes)
    internal = [0] * len(sizes)
    edges = [0] * len(sizes)
    bond_energy = [0] * len(sizes)
    degrees = collections.Counter()
    for i, label in enumerate(labels):
        if label < 0:
            continue
        members[label].add(i)
        typ = types[i]
        degree = bonds[i].bit_count()
        sigs[label][("site", typ, degree)] += 1
        if typ < 7:
            comp[label][typ] += 1
        if charge is not None:
            charges[label] += charge[i]
        if heat is not None:
            heats[label] += heat[i]
        internal[label] += INTERNAL[typ] if typ < len(INTERNAL) else 0
        degrees[label] = max(degrees[label], degree)
        x, y = i % width, i // width
        for bit, nx, ny in ((2, x + 1, y), (4, x, y + 1)):
            if not (bonds[i] & bit):
                continue
            if boundary == LIFE_PERIODIC:
                nx, ny = nx % width, ny % height
            elif not (0 <= nx < width and 0 <= ny < height):
                raise ValueError("edge crosses boundary")
            j = ny * width + nx
            edges[label] += 1
            ta, tb = types[i], types[j]
            bond_energy[label] += bond_weight(ta, tb)
            a, b = sorted((ta, tb))
            sigs[label][("edge", a, b)] += 1
    records = []
    for label, size in enumerate(sizes):
        records.append({
            "label": label, "size": size, "members": members[label],
            "signature": tuple(sorted(sigs[label].items())),
            "composition": tuple(comp[label]),
            "charge": charges[label], "heat": heats[label],
            "internal": internal[label], "edges": edges[label],
            "bond_energy": bond_energy[label],
            "energy": (internal[label] + heats[label] + charges[label] +
                       bond_energy[label]),
            "cycles": max(0, edges[label] - size + 1),
            "max_degree": degrees[label],
            "ring": edges[label] >= size,
            "tree": edges[label] == size - 1,
        })
    return labels, records


def bond_weight(ta, tb):
    """Engine bond-property weight table: 2 for A-B/C-D, 1 compatible, 0 no."""
    if not ta or not tb:
        return 0
    pair = (ta, tb)
    if pair in ((1, 2), (2, 1), (3, 5), (5, 3)):
        return 2
    if pair in ((1, 1), (2, 2), (5, 5)):
        return 0
    return 1


def jaccard(a, b):
    if not a or not b:
        return 0.0
    return len(a & b) / len(a | b)


def charge_in_groups(records):
    return sum(g["charge"] for g in records)


def random_grouping_control(types, charge, records, seed, repeats=32):
    """Charge captured by equal-count/equal-size random site groupings.

    For every repeat, all occupied sites are shuffled deterministically and
    disjoint sets with exactly the bonded group sizes are drawn.  This is the
    equivalent random grouping control: same number of sets, same sizes, same
    occupied pool, but no bond/topology information.  Returns median and mean
    charge, plus the observed bonded-group charge for convenience.
    """
    sizes = [g["size"] for g in records]
    occupied = [i for i, t in enumerate(types) if t]
    observed = charge_in_groups(records)
    if not sizes or not occupied:
        return {"observed": observed, "random_median": 0.0,
                "random_mean": 0.0, "repeats": repeats,
                "occupied_sites": len(occupied)}
    values = []
    rng = random.Random(seed)
    pool = list(occupied)
    for _ in range(repeats):
        rng.shuffle(pool)
        cursor = 0
        total = 0
        for size in sizes:
            if size > len(pool):
                break
            total += sum(charge[i] for i in pool[cursor:cursor + size])
            cursor += size
        values.append(total)
    values.sort()
    mid = len(values) // 2
    median = (values[mid] if len(values) % 2 else
              (values[mid - 1] + values[mid]) / 2.0)
    return {"observed": observed, "random_median": float(median),
            "random_mean": sum(values) / len(values), "repeats": repeats,
            "occupied_sites": len(occupied)}


def zone_charge(frame):
    width, height = frame["width"], frame["height"]
    left = right = 0
    left_sites = right_sites = 0
    for y in range(height):
        for x in range(width):
            i = y * width + x
            if x < width // 2:
                left += frame["charge"][i]
                left_sites += 1
            else:
                right += frame["charge"][i]
                right_sites += 1
    return {
        "left_charge": left, "right_charge": right,
        "left_charge_density": left / left_sites if left_sites else 0.0,
        "right_charge_density": right / right_sites if right_sites else 0.0,
    }


def atom_counts(types):
    """Element counts conserved by structural chemistry: A and B atoms."""
    a = b = site_a = site_b = site_c = site_d = 0
    for t in types:
        if t == 1:
            a += 1; site_a += 1
        elif t == 2:
            b += 1; site_b += 1
        elif t == 3:
            a += 1; b += 1; site_c += 1
        elif t == 5:
            a += 1; b += 1; site_d += 1
    return {"atoms_a": a, "atoms_b": b, "sites_a": site_a,
            "sites_b": site_b, "sites_c": site_c, "sites_d": site_d}


def total_bond_energy(frame):
    width, height = frame["width"], frame["height"]
    boundary = frame["boundary"]
    types, bonds = frame["types"], frame["bonds"]
    total = 0
    for i, mask in enumerate(bonds):
        if not mask:
            continue
        x, y = i % width, i // width
        for bit, nx, ny in ((2, x + 1, y), (4, x, y + 1)):
            if not (mask & bit):
                continue
            if boundary == LIFE_PERIODIC:
                nx, ny = nx % width, ny % height
            elif not (0 <= nx < width and 0 <= ny < height):
                raise ValueError("edge crosses boundary")
            total += bond_weight(types[i], types[ny * width + nx])
    return total


def frame_energy_summary(frame):
    types = frame["types"]
    charge = frame["charge"]
    heat = frame["heat"]
    internal = sum(INTERNAL[t] if t < len(INTERNAL) else 0 for t in types)
    bond = total_bond_energy(frame)
    return {
        "mass": sum(1 if t in (1, 2) else 2 if t in (3, 5) else 0
                    for t in types),
        "atoms": atom_counts(types),
        "charge_total": sum(charge),
        "heat_total": sum(heat),
        "internal_total": internal,
        "bond_energy_total": bond,
        "total_energy": internal + sum(heat) + sum(charge) + bond,
        "occupied_sites": sum(1 for t in types if t),
    }
