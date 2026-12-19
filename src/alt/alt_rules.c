#include "alt.h"
#include <stdlib.h>
#include <string.h>

static const int8_t DX[4] = {0, 1, 0, -1};
static const int8_t DY[4] = {-1, 0, 1, 0};
static int degree8(uint8_t b) { return (int)alt_site_degree(b); }
static bool inside(const AltWorld *w, int x, int y) {
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}
static size_t idx(const AltWorld *w, int x, int y) {
    return (size_t)y * (size_t)w->width + (size_t)x;
}
bool alt_try_bond(AltWorld *w, int x, int y, int d) {
    if (!inside(w, x, y) || d < 0 || d > 3) return false;
    int nx = x + DX[d], ny = y + DY[d];
    if (!inside(w, nx, ny)) return false;
    AltSite *a = &w->sites[idx(w, x, y)];
    AltSite *b = &w->sites[idx(w, nx, ny)];
    if (!a->type || !b->type || (a->bonds & (1u << d))) return false;
    if (degree8(a->bonds) >= (int)alt_valence(&w->config, a->type) ||
        degree8(b->bonds) >= (int)alt_valence(&w->config, b->type)) {
        ++w->counters.form_rej_incompat; return false;
    }
    unsigned bw = alt_bond_weight(&w->config, a->type, a->orient, d,
                                  b->type, b->orient);
    if (!bw) { ++w->counters.form_rej_incompat; return false; }
    if (w->config.potential) {
        /* Formation lowers potential and releases bw heat.  barrier_form is
           solely a local availability threshold and is not consumed. */
        if (a->heat < w->config.barrier_form) {
            ++w->counters.form_rej_barrier; return false;
        }
        if (a->heat + bw > ALT_MAX_HEAT) {
            ++w->counters.form_rej_heat; return false;
        }
        a->heat += bw;
        w->counters.bond_heat_released += bw;
    } else {
        if (a->charge >= bw) {
            a->charge = (uint8_t)(a->charge - bw);
            w->counters.charge_spent_bonds += bw;
        } else if (a->heat >= bw) {
            a->heat -= bw;
            w->counters.bond_heat_absorbed += bw;
        } else {
            ++w->counters.form_rej_heat; return false;
        }
    }
    bool was_bonded_a = (a->bonds & ALT_BONDS_MASK) != 0;
    bool was_bonded_b = (b->bonds & ALT_BONDS_MASK) != 0;
    if (was_bonded_a != was_bonded_b) {
        AltSite *free_end = was_bonded_a ? b : a;
        if (free_end->charge)
            w->counters.charge_free_to_group += free_end->charge;
    }
    a->bonds |= (uint8_t)(1u << d);
    b->bonds |= (uint8_t)(1u << ((d + 2) & 3));
    ++w->counters.bond_form;
    ++w->counters.events_total;
    if (w->trace) alt_trace_on_bond(w, idx(w, x, y), d, idx(w, nx, ny));
    return true;
}
bool alt_try_break(AltWorld *w, int x, int y, int d) {
    if (!inside(w, x, y) || d < 0 || d > 3) return false;
    int nx = x + DX[d], ny = y + DY[d];
    if (!inside(w, nx, ny)) return false;
    AltSite *a = &w->sites[idx(w, x, y)];
    AltSite *b = &w->sites[idx(w, nx, ny)];
    if (!(a->bonds & (1u << d))) return false;
    unsigned bw = alt_bond_weight(&w->config, a->type, a->orient, d,
                                  b->type, b->orient);
    if (!bw) return false;
    AltSite *recv = idx(w, x, y) <= idx(w, nx, ny) ? a : b;
    /* Unambiguous break semantics: the receiver must hold at least
       bw + barrier_break heat at once.  In potential mode exactly bw heat is
       consumed (potential rises by bw) and the barrier is only availability.
       In non-potential mode the barrier is availability and bw heat is
       returned to the receiver (the bond's positive stored energy). */
    if (w->config.potential) {
        if (recv->heat < bw) { ++w->counters.break_rej_heat; return false; }
        if (recv->heat < bw + w->config.barrier_break) {
            ++w->counters.break_rej_barrier; return false;
        }
        recv->heat -= bw;
        w->counters.bond_heat_absorbed += bw;
    } else {
        if (recv->heat < w->config.barrier_break) {
            ++w->counters.break_rej_barrier; return false;
        }
        if (recv->heat + bw > ALT_MAX_HEAT) {
            ++w->counters.break_rej_heat; return false;
        }
        recv->heat += bw;
        w->counters.bond_heat_released += bw;
    }
    a->bonds &= (uint8_t)~(1u << d);
    b->bonds &= (uint8_t)~(1u << ((d + 2) & 3));
    ++w->counters.bond_break;
    ++w->counters.events_total;
    if (w->trace) alt_trace_on_break(w, idx(w, x, y), d, idx(w, nx, ny));
    return true;
}
bool alt_try_rotate(AltWorld *w, int x, int y) {
    if (!inside(w, x, y) || (!w->config.arms && !w->config.selective && !w->config.branched))
        return false;
    AltSite *s = &w->sites[idx(w, x, y)];
    if (!s->type || (s->bonds & ALT_BONDS_MASK)) return false;
    s->orient = (uint8_t)((s->orient + 1u) & 3u);
    ++w->rotations;
    ++w->counters.rotations;
    if (w->trace) alt_trace_on_orient(w, idx(w, x, y));
    return true;
}
/* Compatible exchange along an existing bond: transfer one unit of usable
   charge from the richer endpoint to the poorer one (lossless, accounted).
   Used by the thermal phase; exposed for directed tests. */
bool alt_try_exchange(AltWorld *w, int x, int y, int d) {
    if (!inside(w, x, y) || d < 0 || d > 3) return false;
    int nx = x + DX[d], ny = y + DY[d];
    if (!inside(w, nx, ny)) return false;
    AltSite *a = &w->sites[idx(w, x, y)];
    AltSite *b = &w->sites[idx(w, nx, ny)];
    if (!a->type || !b->type || !(a->bonds & (1u << d))) return false;
    if (!(b->bonds & (1u << ((d + 2) & 3)))) return false;
    if (!alt_bond_weight(&w->config, a->type, a->orient, d, b->type, b->orient))
        return false;
    AltSite *from = a, *to = b;
    if (b->charge > a->charge) { from = b; to = a; }
    else if (a->charge == b->charge) return false;
    if (to->charge >= ALT_CHARGE_MAX || from->charge == 0) return false;
    from->charge--;
    to->charge++;
    ++w->counters.charge_shared_units;
    return true;
}
void alt_rules_phase(AltWorld *w) {
    const AltConfig *c = &w->config;
    int n = w->width * w->height;
    for (int k = 0; k < n; ++k) {
        uint32_t pos = alt_rand(w, (uint32_t)n);
        int x = (int)(pos % (uint32_t)w->width);
        int y = (int)(pos / (uint32_t)w->width);
        AltSite *s = &w->sites[pos];
        if (!s->type) continue;
        if (!(s->bonds & ALT_BONDS_MASK) && alt_chance(w, c->rotate_rate))
            alt_try_rotate(w, x, y);
        if (alt_chance(w, c->form_rate)) {
            int d = (int)alt_rand(w, 4);
            if (alt_chance(w, 50)) {
                int nx = x + DX[d], ny = y + DY[d];
                if (inside(w, nx, ny)) alt_try_bond(w, nx, ny, (d + 2) & 3);
            } else alt_try_bond(w, x, y, d);
        }
        if ((s->bonds & ALT_BONDS_MASK) && alt_chance(w, c->break_rate)) {
            int dirs[4], nd = 0;
            for (int d = 0; d < 4; ++d) if (s->bonds & (1u << d)) dirs[nd++] = d;
            if (nd) alt_try_break(w, x, y, dirs[alt_rand(w, (uint32_t)nd)]);
        }
    }
}

/* ---- local chemistry helper ---- */
static int64_t edge_contrib(const AltWorld *w, int x, int y, int d) {
    int nx = x + DX[d], ny = y + DY[d];
    if (!inside(w, nx, ny)) return 0;
    const AltSite *a = &w->sites[idx(w, x, y)];
    const AltSite *b = &w->sites[idx(w, nx, ny)];
    if (!a->type || !b->type || !(a->bonds & (1u << d))) return 0;
    unsigned bw = alt_bond_weight(&w->config, a->type, a->orient, d,
                                  b->type, b->orient);
    return w->config.potential ? -(int64_t)bw : (int64_t)bw;
}
static int64_t rest_contrib(const AltWorld *w, const size_t *cells, int cnt) {
    int64_t sum = 0;
    for (int k = 0; k < cnt; ++k) {
        const AltSite *s = &w->sites[cells[k]];
        sum += alt_internal[s->type] + s->charge;
    }
    for (int q = 0; q < cnt; ++q) {
        size_t u = cells[q];
        int x = (int)(u % (size_t)w->width), y = (int)(u / (size_t)w->width);
        for (int d = 0; d < 4; ++d) {
            int nx = x + DX[d], ny = y + DY[d];
            if (!inside(w, nx, ny)) continue;
            size_t v = idx(w, nx, ny);
            bool in_set = false;
            for (int r = 0; r < cnt; ++r) if (cells[r] == v) { in_set = true; break; }
            if (in_set && v < u) continue; /* counted from the other endpoint */
            if (in_set && v == u) continue;
            sum += edge_contrib(w, x, y, d);
        }
    }
    return sum;
}
/* Settle a local energy difference without scanning the whole world:
   old_rest/new_rest include internal + charge + incident bond contributions
   of the affected cells (not heat).  A deficit of rest is paid by local heat
   and then usable charge (accounted); a decrease of rest releases heat. */
static bool settle_energy(AltWorld *w, int64_t old_rest, int64_t new_rest,
                          const size_t *pool, int cnt) {
    int64_t need = -(new_rest - old_rest);
    if (need > 0) {
        uint64_t add = (uint64_t)need, room = 0;
        for (int k = 0; k < cnt; ++k) {
            const AltSite *t = &w->sites[pool[k]];
            if (!t->type) continue;
            room += ALT_MAX_HEAT - t->heat;
        }
        if (room < add) return false;
        for (int k = 0; k < cnt && add; ++k) {
            AltSite *t = &w->sites[pool[k]];
            if (!t->type) continue;
            uint64_t take = add < room ? add : (ALT_MAX_HEAT - t->heat);
            if (take > ALT_MAX_HEAT - t->heat) take = ALT_MAX_HEAT - t->heat;
            t->heat += (uint32_t)take;
            add -= take;
        }
        return add == 0;
    }
    if (need < 0) {
        uint64_t amt = (uint64_t)(-need), avail = 0;
        for (int k = 0; k < cnt; ++k) {
            const AltSite *t = &w->sites[pool[k]];
            if (!t->type) continue;
            avail += t->heat + t->charge;
        }
        if (avail < amt) return false;
        for (int k = 0; k < cnt && amt; ++k) {
            AltSite *t = &w->sites[pool[k]];
            if (!t->type) continue;
            uint64_t take = t->heat < amt ? t->heat : amt;
            t->heat -= (uint32_t)take;
            amt -= take;
        }
        for (int k = 0; k < cnt && amt; ++k) {
            AltSite *t = &w->sites[pool[k]];
            if (!t->type) continue;
            uint64_t take = t->charge < amt ? t->charge : amt;
            t->charge = (uint8_t)(t->charge - take);
            w->counters.charge_spent_chem += take;
            amt -= take;
        }
        return amt == 0;
    }
    return true;
}
static bool site_bonds_valid(const AltWorld *w, size_t pos, const AltSite *s) {
    if (!s->type)
        return !s->bonds && !s->charge && !s->heat && !s->orient;
    if (s->type >= ALT_TYPE_COUNT || s->orient > 3 || s->charge > ALT_CHARGE_MAX)
        return false;
    if (s->bonds & 0x70u) return false;
    if (degree8(s->bonds) > (int)alt_valence(&w->config, s->type)) return false;
    int x = (int)(pos % (size_t)w->width), y = (int)(pos / (size_t)w->width);
    for (int d = 0; d < 4; ++d) {
        if (!(s->bonds & (1u << d))) continue;
        int nx = x + DX[d], ny = y + DY[d];
        if (!inside(w, nx, ny)) return false;
        const AltSite *b = &w->sites[idx(w, nx, ny)];
        if (!b->type || !(b->bonds & (1u << ((d + 2) & 3)))) return false;
        if (!alt_bond_weight(&w->config, s->type, s->orient, d,
                             b->type, b->orient)) return false;
    }
    return true;
}
/* Commit a local transformation over cells[0..cnt-1] by comparing the
   non-heat contribution before and after, then adjusting target heat (and
   usable charge only to cover a deficit).  Returns false and restores the
   cells if the required heat cannot be held. */
typedef struct { size_t pos; AltSite old; } CellBackup;
static bool commit_local(AltWorld *w, const size_t *cells, int cnt, size_t target,
                         const CellBackup *bak, int64_t old_rest) {
    int64_t new_rest = rest_contrib(w, cells, cnt);
    int64_t need = -(new_rest - old_rest); /* positive: add heat; negative: consume */
    AltSite *t = &w->sites[target];
    if (need >= 0) {
        if (t->heat + (uint64_t)need > ALT_MAX_HEAT) return false;
        t->heat += (uint32_t)need;
    } else {
        uint64_t amt = (uint64_t)(-need);
        uint64_t from_heat = t->heat < amt ? t->heat : amt;
        uint64_t rem = amt - from_heat;
        if (t->charge < rem) return false;
        t->heat -= (uint32_t)from_heat;
        t->charge = (uint8_t)(t->charge - rem);
        w->counters.charge_spent_chem += rem;
    }
    (void)bak;
    return true;
}
static void restore_cells(AltWorld *w, const CellBackup *bak, int cnt) {
    for (int k = 0; k < cnt; ++k) w->sites[bak[k].pos] = bak[k].old;
}
static bool free_site(const AltSite *s) {
    return s->type && !(s->bonds & ALT_BONDS_MASK);
}
static bool ground_site(const AltSite *s) {
    return s->type && !(s->bonds & ALT_ACTIVE_BIT);
}
bool alt_try_relax(AltWorld *w, int x, int y) {
    if (!inside(w, x, y)) return false;
    AltSite *s = &w->sites[idx(w, x, y)];
    if (!s->type || !(s->bonds & ALT_ACTIVE_BIT)) return false;
    unsigned e = alt_active_energy[s->type];
    unsigned q = e / 2, h = e - q;
    if (s->charge + q > ALT_CHARGE_MAX || s->heat + h > ALT_MAX_HEAT) {
        ++w->counters.chem_rej_energy;
        return false;
    }
    bool bonded = (s->bonds & ALT_BONDS_MASK) != 0;
    s->bonds &= (uint8_t)~ALT_ACTIVE_BIT;
    s->charge = (uint8_t)(s->charge + q);
    s->heat += h;
    w->counters.charge_from_chem += q;
    if (bonded) ++w->counters.chem_relax_bonded;
    else ++w->counters.chem_relax_free;
    ++w->counters.chem_relax;
    ++w->counters.events_total;
    if (w->trace) alt_trace_on_transform(w, idx(w, x, y), ALT_TRACE_RELAX);
    return true;
}
bool alt_try_transfer(AltWorld *w, int x, int y, int d) {
    if (!inside(w, x, y) || d < 0 || d > 3) return false;
    int nx = x + DX[d], ny = y + DY[d];
    if (!inside(w, nx, ny)) return false;
    AltSite *s = &w->sites[idx(w, x, y)];
    AltSite *b = &w->sites[idx(w, nx, ny)];
    if (!s->type || !(s->bonds & ALT_ACTIVE_BIT)) return false;
    if (!b->type || (b->bonds & ALT_ACTIVE_BIT)) return false;
    unsigned e = alt_active_energy[s->type];
    unsigned q = e / 2, h = e - q;
    if (w->config.selective || w->config.branched) {
        /* Transfer depends on the facing chemical arm of both endpoints. */
        unsigned wgt = alt_bond_weight(&w->config, s->type, s->orient, d,
                                       b->type, b->orient);
        if (!wgt) {
            ++w->counters.chem_rej_incompat;
            return false;
        }
        q = (e * (wgt + 1u)) / 4u;
        if (q > e) q = e;
        h = e - q;
    }
    if (b->charge + q > ALT_CHARGE_MAX || b->heat + h > ALT_MAX_HEAT) {
        ++w->counters.chem_rej_energy;
        return false;
    }
    bool src_bonded = (s->bonds & ALT_BONDS_MASK) != 0;
    bool dst_bonded = (b->bonds & ALT_BONDS_MASK) != 0;
    s->bonds &= (uint8_t)~ALT_ACTIVE_BIT;
    b->charge = (uint8_t)(b->charge + q);
    b->heat += h;
    w->counters.charge_from_chem += q;
    if (!src_bonded) ++w->counters.chem_transfer_from_free;
    if (dst_bonded) ++w->counters.chem_transfer_to_bonded;
    if (!src_bonded && dst_bonded)
        w->counters.charge_free_to_group += q;
    ++w->counters.chem_transfer;
    ++w->counters.events_total;
    if (w->trace) alt_trace_on_transform(w, idx(w, x, y), ALT_TRACE_TRANSFER);
    return true;
}
bool alt_try_excite(AltWorld *w, int x, int y) {
    if (!inside(w, x, y)) return false;
    AltSite *s = &w->sites[idx(w, x, y)];
    if (!s->type || (s->bonds & ALT_ACTIVE_BIT)) return false;
    unsigned e = alt_active_energy[s->type];
    /* Cost can never be below the stored chemical energy (no creation); any
       extra paid above it is dissipated locally as heat. */
    unsigned cost = w->config.active_cost > e ? w->config.active_cost : e;
    unsigned extra = cost - e;
    if (s->heat + extra > ALT_MAX_HEAT || s->charge < cost) {
        ++w->counters.chem_rej_energy;
        return false;
    }
    s->charge = (uint8_t)(s->charge - cost);
    s->heat += extra;
    s->bonds |= ALT_ACTIVE_BIT;
    w->counters.charge_to_chem += e;
    w->counters.charge_to_heat += extra;
    ++w->counters.chem_excite_charge;
    ++w->counters.events_total;
    if (w->trace) alt_trace_on_transform(w, idx(w, x, y), ALT_TRACE_EXCITE);
    return true;
}
bool alt_try_align(AltWorld *w, int x, int y) {
    if (!inside(w, x, y) || !w->config.alignment) return false;
    AltSite *s = &w->sites[idx(w, x, y)];
    if (!s->type || (s->bonds & ALT_BONDS_MASK)) return false;
    /* Already facing a compatible occupied neighbour: no change needed. */
    for (int d = 0; d < 4; ++d) {
        int nx = x + DX[d], ny = y + DY[d];
        if (!inside(w, nx, ny)) continue;
        const AltSite *nb = &w->sites[idx(w, nx, ny)];
        if (nb->type && alt_bond_weight(&w->config, s->type, s->orient, d,
                                        nb->type, nb->orient))
            return false;
    }
    for (int o = 1; o < 4; ++o) {
        uint8_t no = (uint8_t)((s->orient + (unsigned)o) & 3u);
        for (int d = 0; d < 4; ++d) {
            int nx = x + DX[d], ny = y + DY[d];
            if (!inside(w, nx, ny)) continue;
            const AltSite *nb = &w->sites[idx(w, nx, ny)];
            if (nb->type && alt_bond_weight(&w->config, s->type, no, d,
                                            nb->type, nb->orient)) {
                s->orient = no;
                ++w->counters.chem_align;
                ++w->counters.events_total;
                if (w->trace) alt_trace_on_transform(w, idx(w, x, y),
                                                     ALT_TRACE_ALIGN);
                return true;
            }
        }
    }
    return false;
}
bool alt_try_reorient(AltWorld *w, int x, int y) {
    if (!inside(w, x, y)) return false;
    size_t pos = idx(w, x, y);
    AltSite *s = &w->sites[pos];
    if (!s->type || !(s->bonds & ALT_BONDS_MASK)) return false;
    size_t cells[1] = {pos};
    int64_t old_rest = rest_contrib(w, cells, 1);
    AltSite old = *s;
    bool found = false;
    for (int o = 1; o < 4 && !found; ++o) {
        s->orient = (uint8_t)((old.orient + (unsigned)o) & 3u);
        found = site_bonds_valid(w, pos, s);
    }
    if (!found) {
        *s = old;
        ++w->counters.chem_rej_bonds;
        return false;
    }
    int64_t new_rest = rest_contrib(w, cells, 1);
    if (!settle_energy(w, old_rest, new_rest, cells, 1)) {
        *s = old;
        ++w->counters.chem_rej_energy;
        return false;
    }
    ++w->counters.chem_reorient;
    ++w->counters.events_total;
    if (w->trace) alt_trace_on_orient(w, pos);
    return true;
}
bool alt_try_pivot(AltWorld *w, int x, int y, int d) {
    if (!inside(w, x, y) || d < 0 || d > 3) return false;
    size_t lp = idx(w, x, y);
    AltSite *leaf = &w->sites[lp];
    if (!leaf->type || alt_site_degree(leaf->bonds) != 1) return false;
    int pd = -1;
    for (int q = 0; q < 4; ++q)
        if (leaf->bonds & (1u << q)) { pd = q; break; }
    if (pd < 0) return false;
    int px = x + DX[pd], py = y + DY[pd];
    if (!inside(w, px, py)) return false;
    size_t pp = idx(w, px, py);
    AltSite *parent = &w->sites[pp];
    if (!parent->type || !(parent->bonds & (1u << ((pd + 2) & 3))))
        return false;
    int tx = px + DX[d], ty = py + DY[d];
    if (!inside(w, tx, ty)) return false;
    size_t tp = idx(w, tx, ty);
    if (w->sites[tp].type) return false;
    int back = (d + 2) & 3;
    int old_dir = (pd + 2) & 3;
    AltSite old_parent = *parent, old_leaf = *leaf;
    AltSite old_target = w->sites[tp];
    size_t cells[3] = {lp, pp, tp};
    int64_t old_rest = rest_contrib(w, cells, 3);
    AltSite new_leaf = old_leaf;
    new_leaf.bonds = (uint8_t)((new_leaf.bonds & ALT_ACTIVE_BIT) |
                               (1u << back));
    parent->bonds &= (uint8_t)~(1u << old_dir);
    parent->bonds |= (uint8_t)(1u << d);
    *leaf = (AltSite){0};
    bool valid = false;
    for (int o = 0; o < 4 && !valid; ++o) {
        new_leaf.orient = (uint8_t)((old_leaf.orient + o) & 3);
        w->sites[tp] = new_leaf;
        valid = site_bonds_valid(w, pp, parent) &&
                site_bonds_valid(w, tp, &w->sites[tp]) &&
                alt_bond_weight(&w->config, parent->type, parent->orient, d,
                                new_leaf.type, new_leaf.orient) != 0;
    }
    int64_t new_rest = valid ? rest_contrib(w, cells, 3) : old_rest;
    size_t pool[2] = {pp, tp};
    if (!valid || !settle_energy(w, old_rest, new_rest, pool, 2)) {
        *parent = old_parent; *leaf = old_leaf; w->sites[tp] = old_target;
        ++w->counters.chem_rej_bonds;
        return false;
    }
    ++w->counters.chem_pivot;
    ++w->counters.events_total;
    if (w->trace) alt_trace_on_pivot(w, lp, tp);
    return true;
}
void alt_chemistry_phase(AltWorld *w) {
    const AltConfig *c = &w->config;
    int n = w->width * w->height;
    for (int k = 0; k < n; ++k) {
        if (!alt_chance(w, c->chem_rate)) continue;
        uint32_t p = alt_rand(w, (uint32_t)n);
        int x = (int)(p % (uint32_t)w->width);
        int y = (int)(p / (uint32_t)w->width);
        AltSite *s = &w->sites[p];
        if (!s->type) continue;
        int action = (int)alt_rand(w, 10);
        /* 4-6. Energetic chemical state: relax locally, transfer to a
           compatible occupied neighbour, or excite by spending usable charge.
           External excitation happens only in the supply phase. */
        if (c->alignment && action == 5 && free_site(s)) {
            if (alt_try_align(w, x, y)) continue;
        }
        if (action <= 1 && (s->bonds & ALT_ACTIVE_BIT)) {
            int d = (int)alt_rand(w, 4);
            int nx = x + DX[d], ny = y + DY[d];
            if (inside(w, nx, ny) && w->sites[idx(w, nx, ny)].type &&
                !(w->sites[idx(w, nx, ny)].bonds & ALT_ACTIVE_BIT) &&
                alt_try_transfer(w, x, y, d)) continue;
            alt_try_relax(w, x, y);
            continue;
        }
        if (action == 2 && ground_site(s) && !(s->bonds & ALT_BONDS_MASK)) {
            if (alt_try_excite(w, x, y)) continue;
        }
        /* 7. Structural dynamics: graph-compatible reorientation and leaf pivot. */
        if (action == 3 && c->structural_dynamics && (s->bonds & ALT_BONDS_MASK)) {
            if (alt_try_reorient(w, x, y)) continue;
        }
        if (action == 4 && c->structural_dynamics &&
            alt_site_degree(s->bonds) == 1) {
            int d = (int)alt_rand(w, 4);
            if (alt_try_pivot(w, x, y, d)) continue;
        }
        int d = (int)alt_rand(w, 4);
        int nx = x + DX[d], ny = y + DY[d];
        if (!inside(w, nx, ny)) continue;
        size_t q = idx(w, nx, ny);
        AltSite *f = &w->sites[q];
        bool gs = ground_site(s), gf = ground_site(f);
        /* 1. Incorporation: bonded A + free B -> bonded C (and reverse). */
        if (gs && gf && (s->bonds & ALT_BONDS_MASK) && free_site(f) &&
            ((s->type == 1 && f->type == 2) || (s->type == 2 && f->type == 1))) {
            size_t cells[2] = {p, q};
            CellBackup bak[2] = {{p, *s}, {q, *f}};
            int64_t old_rest = rest_contrib(w, cells, 2);
            if (s->heat + f->heat > ALT_MAX_HEAT ||
                s->charge + f->charge > ALT_CHARGE_MAX) {
                ++w->counters.chem_rej; ++w->counters.chem_heat_rejected; continue;
            }
            AltSite ns = *s, nf = *f;
            ns.heat += nf.heat; ns.charge = (uint8_t)(ns.charge + nf.charge);
            ns.type = 3;
            if (!site_bonds_valid(w, p, &ns)) {
                ++w->counters.chem_rej; continue;
            }
            memset(&nf, 0, sizeof nf);
            *s = ns; *f = nf;
            if (!commit_local(w, cells, 2, p, bak, old_rest)) {
                restore_cells(w, bak, 2);
                ++w->counters.chem_rej; ++w->counters.chem_heat_rejected; continue;
            }
            ++w->counters.chem_incorporate; ++w->counters.events_total;
            if (w->trace) alt_trace_on_merge(w, p, q, ALT_TRACE_INCORPORATE);
            continue;
        }
        /* 2. Release: bonded C -> bonded A + free B in adjacent empty cell. */
        if (gs && (s->bonds & ALT_BONDS_MASK) && s->type == 3 && !f->type) {
            size_t cells[2] = {p, q};
            CellBackup bak[2] = {{p, *s}, {q, *f}};
            int64_t old_rest = rest_contrib(w, cells, 2);
            AltSite ns = *s, nf;
            memset(&nf, 0, sizeof nf);
            ns.type = 1;
            nf.type = 2; nf.orient = (uint8_t)alt_rand(w, 4);
            if (!site_bonds_valid(w, p, &ns)) {
                ++w->counters.chem_rej; continue;
            }
            *s = ns; *f = nf;
            if (!commit_local(w, cells, 2, p, bak, old_rest)) {
                restore_cells(w, bak, 2);
                ++w->counters.chem_rej; ++w->counters.chem_heat_rejected; continue;
            }
            ++w->counters.chem_release; ++w->counters.events_total;
            if (w->trace) alt_trace_on_split(w, p, q, ALT_TRACE_RELEASE);
            continue;
        }
        /* 3. Bonded isomerisation C <-> D with a free C neighbour. */
        if (gs && gf && (s->bonds & ALT_BONDS_MASK) && free_site(f) &&
            f->type == 3 && (s->type == 3 || s->type == 4)) {
            size_t cells[1] = {p};
            CellBackup bak[1] = {{p, *s}};
            int64_t old_rest = rest_contrib(w, cells, 1);
            AltSite ns = *s;
            ns.type = s->type == 3 ? 4 : 3;
            if (!site_bonds_valid(w, p, &ns)) {
                ++w->counters.chem_rej; continue;
            }
            *s = ns;
            if (!commit_local(w, cells, 1, p, bak, old_rest)) {
                restore_cells(w, bak, 1);
                ++w->counters.chem_rej; ++w->counters.chem_heat_rejected; continue;
            }
            ++w->counters.chem_exchange; ++w->counters.events_total;
            if (w->trace) alt_trace_on_transform(w, p, ALT_TRACE_ISOMERISE);
            continue;
        }
        /* 5. Free-free reaction A + B -> C, orientation-dependent when arms
           are enabled (facing compatible arms required). */
        if (gs && gf && free_site(s) && free_site(f) &&
            ((s->type == 1 && f->type == 2) || (s->type == 2 && f->type == 1))) {
            if ((c->arms || c->selective || c->branched) &&
                !alt_bond_weight(c, s->type, s->orient, d, f->type, f->orient))
                continue;
            if (s->heat + f->heat > ALT_MAX_HEAT ||
                s->charge + f->charge > ALT_CHARGE_MAX) {
                ++w->counters.chem_rej_energy; continue;
            }
            size_t cells[2] = {p, q};
            CellBackup bak[2] = {{p, *s}, {q, *f}};
            int64_t old_rest = rest_contrib(w, cells, 2);
            AltSite ns = *s, nf = *f;
            ns.type = 3;
            ns.heat += nf.heat;
            ns.charge = (uint8_t)(ns.charge + nf.charge);
            memset(&nf, 0, sizeof nf);
            *s = ns; *f = nf;
            if (!commit_local(w, cells, 2, p, bak, old_rest)) {
                restore_cells(w, bak, 2);
                ++w->counters.chem_rej; ++w->counters.chem_heat_rejected; continue;
            }
            ++w->counters.chem_free_reaction; ++w->counters.events_total;
            if (w->trace)
                alt_trace_on_merge(w, p, q, ALT_TRACE_FREE_REACTION);
            continue;
        }
        /* 6. Orientation-dependent free isomerisation C -> D (facing arms). */
        if (gs && gf && free_site(s) && free_site(f) &&
            s->type == 3 && f->type == 3) {
            if ((c->arms || c->selective || c->branched) &&
                !alt_bond_weight(c, s->type, s->orient, d, f->type, f->orient))
                continue;
            size_t cells[1] = {p};
            CellBackup bak[1] = {{p, *s}};
            int64_t old_rest = rest_contrib(w, cells, 1);
            s->type = 4;
            if (!commit_local(w, cells, 1, p, bak, old_rest)) {
                restore_cells(w, bak, 1);
                ++w->counters.chem_rej; ++w->counters.chem_heat_rejected; continue;
            }
            ++w->counters.chem_orient; ++w->counters.events_total;
            if (w->trace) alt_trace_on_transform(w, p, ALT_TRACE_ISOMERISE);
            continue;
        }
        /* 8. Abstract catalysis: a bonded ground C/D catalyst lets a free
           complementary pair on the neighbourhood react even without facing
           arms; catalyst heat may be drawn (accounted, never created). */
        if (c->catalysis && gs && (s->bonds & ALT_BONDS_MASK) &&
            (s->type == 3 || s->type == 4)) {
            bool done = false;
            for (int qd = 0; qd < 4 && !done; ++qd) {
                int ax = x + DX[qd], ay = y + DY[qd];
                if (!inside(w, ax, ay)) continue;
                size_t ap = idx(w, ax, ay);
                AltSite *a = &w->sites[ap];
                if (!free_site(a) || !ground_site(a) || a->type > 2) continue;
                if ((c->selective || c->branched) &&
                    !alt_bond_weight(c, s->type, s->orient, qd,
                                     a->type, a->orient)) continue;
                for (int rd = 0; rd < 4 && !done; ++rd) {
                    int bx = ax + DX[rd], by = ay + DY[rd];
                    if (!inside(w, bx, by)) continue;
                    size_t bp = idx(w, bx, by);
                    if (bp == p) continue;
                    AltSite *b = &w->sites[bp];
                    if (!free_site(b) || !ground_site(b)) continue;
                    if (!((a->type == 1 && b->type == 2) ||
                          (a->type == 2 && b->type == 1))) continue;
                    if (a->heat + b->heat > ALT_MAX_HEAT ||
                        a->charge + b->charge > ALT_CHARGE_MAX) continue;
                    CellBackup bak[2] = {{ap, *a}, {bp, *b}};
                    size_t cells[2] = {ap, bp};
                    int64_t old_rest = rest_contrib(w, cells, 2);
                    AltSite na = *a, nb = *b;
                    na.type = 3; na.heat += nb.heat;
                    na.charge = (uint8_t)(na.charge + nb.charge);
                    memset(&nb, 0, sizeof nb);
                    *a = na; *b = nb;
                    int64_t new_rest = rest_contrib(w, cells, 2);
                    size_t pool[2] = {ap, p};
                    if (!settle_energy(w, old_rest, new_rest, pool, 2)) {
                        restore_cells(w, bak, 2);
                        ++w->counters.chem_rej_energy;
                        continue;
                    }
                    ++w->counters.chem_catalyzed;
                    ++w->counters.events_total;
                    if (w->trace)
                        alt_trace_on_merge(w, ap, bp, ALT_TRACE_CATALYZED);
                    done = true;
                }
            }
        }
    }
}
