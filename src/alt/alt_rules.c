#include "alt.h"
#include <stdlib.h>
#include <string.h>

static const int8_t DX[4] = {0, 1, 0, -1};
static const int8_t DY[4] = {-1, 0, 1, 0};
static int degree8(uint8_t b) {
    int n = 0;
    for (int d = 0; d < 4; ++d) if (b & (1u << d)) ++n;
    return n;
}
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
    a->bonds |= (uint8_t)(1u << d);
    b->bonds |= (uint8_t)(1u << ((d + 2) & 3));
    ++w->counters.bond_form;
    ++w->counters.events_total;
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
    return true;
}
bool alt_try_rotate(AltWorld *w, int x, int y) {
    if (!inside(w, x, y) || !w->config.arms) return false;
    AltSite *s = &w->sites[idx(w, x, y)];
    if (!s->type || s->bonds) return false;
    s->orient = (uint8_t)((s->orient + 1u) & 3u);
    ++w->rotations;
    ++w->counters.rotations;
    return true;
}
bool alt_try_exchange(AltWorld *w, int x, int y, int d) {
    (void)w; (void)x; (void)y; (void)d;
    return false; /* exchanges are performed by the local chemistry phase */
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
        if (!s->bonds && alt_chance(w, c->rotate_rate)) alt_try_rotate(w, x, y);
        if (alt_chance(w, c->form_rate)) {
            int d = (int)alt_rand(w, 4);
            if (alt_chance(w, 50)) {
                int nx = x + DX[d], ny = y + DY[d];
                if (inside(w, nx, ny)) alt_try_bond(w, nx, ny, (d + 2) & 3);
            } else alt_try_bond(w, x, y, d);
        }
        if (s->bonds && alt_chance(w, c->break_rate)) {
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
static bool site_bonds_valid(const AltWorld *w, size_t pos, const AltSite *s) {
    if (!s->type) return !s->bonds && !s->charge && !s->heat && !s->orient;
    if (s->type >= ALT_TYPE_COUNT || s->orient > 3 || s->charge > ALT_CHARGE_MAX)
        return false;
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
        int d = (int)alt_rand(w, 4);
        int nx = x + DX[d], ny = y + DY[d];
        if (!inside(w, nx, ny)) continue;
        size_t q = idx(w, nx, ny);
        AltSite *f = &w->sites[q];
        /* 1. Incorporation: bonded A + free B -> bonded C, bonded B + free A -> C. */
        if (s->bonds && f->type && !f->bonds &&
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
            ns.type = 3; /* C: composition A+B */
            if (!site_bonds_valid(w, p, &ns)) {
                ++w->counters.chem_rej; continue;
            }
            int64_t old_heat = ns.heat; (void)old_heat;
            memset(&nf, 0, sizeof nf);
            *s = ns; *f = nf;
            if (!commit_local(w, cells, 2, p, bak, old_rest)) {
                restore_cells(w, bak, 2);
                ++w->counters.chem_rej; ++w->counters.chem_heat_rejected; continue;
            }
            ++w->counters.chem_incorporate; ++w->counters.events_total;
            continue;
        }
        /* 2. Release: bonded C -> bonded A + free B in adjacent empty cell. */
        if (s->bonds && s->type == 3 && !f->type) {
            size_t cells[2] = {p, q};
            CellBackup bak[2] = {{p, *s}, {q, *f}};
            int64_t old_rest = rest_contrib(w, cells, 2);
            AltSite ns = *s, nf;
            memset(&nf, 0, sizeof nf);
            ns.type = 1; /* A stays bonded, B is released free */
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
            continue;
        }
        /* 3. Isomerisation C <-> D between a bonded site and a free C
           neighbour; same elemental composition, different internal energy and
           valence/arm compatibility. */
        if (s->bonds && f->type == 3 && !f->bonds &&
            (s->type == 3 || s->type == 4)) {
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
        }
    }
}
