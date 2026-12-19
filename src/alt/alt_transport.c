#include "alt.h"
#include <stdlib.h>
#include <string.h>

static const int8_t DX[4] = {0, 1, 0, -1};
static const int8_t DY[4] = {-1, 0, 1, 0};
static bool inside(const AltWorld *w, int x, int y) {
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}
static size_t idx(const AltWorld *w, int x, int y) {
    return (size_t)y * (size_t)w->width + (size_t)x;
}
static void clear_site(AltSite *s) { memset(s, 0, sizeof *s); }

bool alt_try_move(AltWorld *w, int x, int y, int d) {
    if (!inside(w, x, y) || d < 0 || d > 3) return false;
    int nx = x + DX[d], ny = y + DY[d];
    if (!inside(w, nx, ny)) return false;
    AltSite *a = &w->sites[idx(w, x, y)];
    AltSite *b = &w->sites[idx(w, nx, ny)];
    if (!a->type || (a->bonds & ALT_BONDS_MASK) || b->type) return false;
    /* Free particle moves as a whole: type, orientation and charge are
       preserved; its internal heat travels with it. */
    *b = *a;
    clear_site(a);
    ++w->moves;
    ++w->counters.moves;
    ++w->counters.events_total;
    if (w->trace) alt_trace_on_move(w, idx(w, x, y), idx(w, nx, ny));
    return true;
}

bool alt_try_group_move(AltWorld *w, int x, int y, int d) {
    if (!inside(w, x, y) || d < 0 || d > 3) return false;
    uint32_t start = (uint32_t)idx(w, x, y);
    AltSite *root = &w->sites[start];
    if (!root->type || !(root->bonds & ALT_BONDS_MASK)) return false;
    /* Bounded flood fill inside the local component using preallocated
       workspace.  A group is translated rigidly only when every destination
       is in bounds and is either empty or vacated by the group itself. */
    uint32_t head = 0, tail = 0;
    w->queue[tail++] = start;
    w->seen[start] = 1;
    w->group_id[start] = 0;
    uint64_t total_charge = 0;
    while (head < tail) {
        uint32_t u = w->queue[head++];
        w->group_id[u] = head - 1;
        const AltSite *s = &w->sites[u];
        total_charge += s->charge;
        int ux = (int)(u % (uint32_t)w->width), uy = (int)(u / (uint32_t)w->width);
        for (int q = 0; q < 4; ++q) {
            if (!(s->bonds & (1u << q))) continue;
            int vx = ux + DX[q], vy = uy + DY[q];
            if (!inside(w, vx, vy)) continue;
            uint32_t v = (uint32_t)idx(w, vx, vy);
            if (!w->seen[v]) { w->seen[v] = 1; w->queue[tail++] = v; }
        }
    }
    uint32_t size = tail;
    uint64_t cost = size;
    bool ok = total_charge >= cost;
    if (!ok) {
        ++w->counters.group_move_rejected;
        for (uint32_t k = 0; k < size; ++k) w->seen[w->queue[k]] = 0;
        return false;
    }
    for (uint32_t k = 0; k < size && ok; ++k) {
        uint32_t u = w->queue[k];
        int ux = (int)(u % (uint32_t)w->width), uy = (int)(u / (uint32_t)w->width);
        int vx = ux + DX[d], vy = uy + DY[d];
        if (!inside(w, vx, vy)) { ok = false; break; }
        uint32_t v = (uint32_t)idx(w, vx, vy);
        if (w->sites[v].type && !w->seen[v]) { ok = false; break; }
    }
    if (!ok) {
        ++w->counters.group_move_rejected;
        for (uint32_t k = 0; k < size; ++k) w->seen[w->queue[k]] = 0;
        return false;
    }
    uint32_t anchor = w->queue[0];
    int ax = (int)(anchor % (uint32_t)w->width);
    int ay = (int)(anchor / (uint32_t)w->width);
    if (w->sites[idx(w, ax + DX[d], ay + DY[d])].heat + cost > ALT_MAX_HEAT) {
        ++w->counters.group_move_rejected;
        for (uint32_t k = 0; k < size; ++k) w->seen[w->queue[k]] = 0;
        return false;
    }
    /* Snapshot the group compactly in the preallocated canonical buffer
       (5 words per site) and clear all origin cells. */
    if (w->canon_cap < (size_t)size * 5) {
        int32_t *nb = realloc(w->canon_buf, (size_t)size * 5 * sizeof(int32_t));
        if (!nb) {
            ++w->counters.group_move_rejected;
            for (uint32_t k = 0; k < size; ++k) w->seen[w->queue[k]] = 0;
            return false;
        }
        w->canon_buf = nb; w->canon_cap = (size_t)size * 5;
    }
    for (uint32_t k = 0; k < size; ++k) {
        uint32_t u = w->queue[k];
        const AltSite *s = &w->sites[u];
        int32_t *b = &w->canon_buf[(size_t)k * 5];
        b[0] = (int32_t)u; b[1] = s->heat; b[2] = s->type;
        b[3] = (int32_t)(s->bonds | (s->orient << 8) | (s->charge << 10));
    }
    for (uint32_t k = 0; k < size; ++k) clear_site(&w->sites[w->queue[k]]);
    /* Spend charge across sites to pay mechanical work; the spent units are
       converted to heat at the anchor (exact energy, charge ledger). */
    uint64_t remaining = cost;
    for (uint32_t k = 0; k < size && remaining; ++k) {
        /* site content currently saved; spend from snapshot charge word */
        int32_t *b = &w->canon_buf[(size_t)k * 5];
        uint32_t packed = (uint32_t)b[3];
        unsigned ch = (packed >> 10) & 0xFFu;
        unsigned take = ch < remaining ? ch : (unsigned)remaining;
        ch -= take; remaining -= take;
        b[3] = (int32_t)((packed & ~(0xFFu << 10)) | (ch << 10));
    }
    for (uint32_t k = 0; k < size; ++k) {
        int32_t *b = &w->canon_buf[(size_t)k * 5];
        uint32_t u = (uint32_t)b[0];
        int ux = (int)(u % (uint32_t)w->width), uy = (int)(u / (uint32_t)w->width);
        uint32_t v = (uint32_t)idx(w, ux + DX[d], uy + DY[d]);
        AltSite s;
        s.heat = (uint32_t)b[1]; s.type = (uint8_t)b[2];
        uint32_t packed = (uint32_t)b[3];
        s.bonds = (uint8_t)(packed & 0xFFu);
        s.orient = (uint8_t)((packed >> 8) & 0x03u);
        s.charge = (uint8_t)((packed >> 10) & 0xFFu);
        w->sites[v] = s;
    }
    w->sites[idx(w, (int)(anchor % (uint32_t)w->width) + DX[d],
                   (int)(anchor / (uint32_t)w->width) + DY[d])].heat += (uint32_t)cost;
    w->counters.charge_spent_move += cost;
    ++w->group_moves; ++w->counters.group_moves;
    ++w->counters.events_total;
    if (w->trace) alt_trace_on_group_move(w, w->queue, size, d);
    for (uint32_t k = 0; k < size; ++k) w->seen[w->queue[k]] = 0;
    return true;
}

void alt_transport_phase(AltWorld *w) {
    const AltConfig *c = &w->config;
    int n = w->width * w->height;
    for (int k = 0; k < n; ++k) {
        uint32_t p = alt_rand(w, (uint32_t)n);
        int x = (int)(p % (uint32_t)w->width), y = (int)(p / (uint32_t)w->width);
        AltSite *s = &w->sites[p];
        if (!s->type) continue;
        if (!(s->bonds & ALT_BONDS_MASK) && alt_chance(w, c->move_rate)) {
            int d = (int)alt_rand(w, 4);
            alt_try_move(w, x, y, d);
        } else if ((s->bonds & ALT_BONDS_MASK) && c->group_move &&
                   alt_chance(w, c->group_rate)) {
            int d = (int)alt_rand(w, 4);
            alt_try_group_move(w, x, y, d);
        }
    }
}

void alt_thermal_phase(AltWorld *w) {
    const AltConfig *c = &w->config;
    int n = w->width * w->height;
    /* Local heat diffusion between neighbouring occupied sites. */
    if (c->diffuse_rate) {
        for (int k = 0; k < n; ++k) {
            if (!alt_chance(w, c->diffuse_rate)) continue;
            uint32_t p = alt_rand(w, (uint32_t)n);
            int x = (int)(p % (uint32_t)w->width), y = (int)(p / (uint32_t)w->width);
            int d = (int)alt_rand(w, 4);
            int nx = x + DX[d], ny = y + DY[d];
            if (!inside(w, nx, ny)) continue;
            AltSite *a = &w->sites[p], *b = &w->sites[idx(w, nx, ny)];
            if (!a->type || !b->type) continue;
            if (a->heat > b->heat + 0 && a->heat > 0) {
                a->heat--; b->heat++;
                ++w->counters.heat_diffused_units;
            } else if (b->heat > a->heat + 0 && b->heat > 0) {
                b->heat--; a->heat++;
                ++w->counters.heat_diffused_units;
            }
        }
    }
    /* Charge sharing along existing bonds (lossless, one unit per event). */
    if (c->share_rate) {
        for (int k = 0; k < n; ++k) {
            if (!alt_chance(w, c->share_rate)) continue;
            uint32_t p = alt_rand(w, (uint32_t)n);
            AltSite *a = &w->sites[p];
            if (!a->type || !(a->bonds & ALT_BONDS_MASK)) continue;
            int x = (int)(p % (uint32_t)w->width), y = (int)(p / (uint32_t)w->width);
            int dirs[4], nd = 0;
            for (int d = 0; d < 4; ++d) if (a->bonds & (1u << d)) dirs[nd++] = d;
            if (!nd) continue;
            int d = dirs[alt_rand(w, (uint32_t)nd)];
            int nx = x + DX[d], ny = y + DY[d];
            if (!inside(w, nx, ny)) continue;
            AltSite *b = &w->sites[idx(w, nx, ny)];
            if (!b->type) continue;
            (void)alt_try_exchange(w, x, y, d);
        }
    }
}

static bool in_zone(const AltWorld *w, int zone, int x) {
    if (zone == 1) return x < w->width / 2;
    if (zone == 2) return x >= w->width / 2;
    return true;
}
void alt_supply_sink_phase(AltWorld *w) {
    const AltConfig *c = &w->config;
    if (c->supply) {
        uint64_t period = c->supply_period ? c->supply_period : 1;
        uint64_t due = (w->tick * (uint64_t)c->supply_rate) / period;
        while (w->supply_done < due) {
            ++w->supply_done;
            for (uint32_t t = 0; t < (c->supply_tries ? c->supply_tries : 1); ++t) {
                ++w->counters.supply_attempts;
                if (!w->reservoir) {
                    ++w->counters.supply_rejected_empty_reservoir;
                    continue;
                }
                if (c->supply_limit &&
                    w->supplied + w->counters.excitation_energy >=
                        c->supply_limit) {
                    ++w->counters.supply_rejected_limit;
                    continue;
                }
                int x = (int)alt_rand(w, (uint32_t)w->width);
                int y = (int)alt_rand(w, (uint32_t)w->height);
                if (!in_zone(w, (int)c->exchange_zone, x)) {
                    ++w->counters.supply_rejected_zone; continue;
                }
                AltSite *s = &w->sites[idx(w, x, y)];
                if (!s->type) { ++w->counters.supply_rejected_ineligible; continue; }
                if (c->supply_excite) {
                    /* Mode C: external supply only activates the chemical
                       state of free particles; reservoir energy becomes
                       chemical energy, never usable charge directly. */
                    if (s->bonds & ALT_BONDS_MASK) {
                        ++w->counters.supply_rejected_bonded; continue;
                    }
                    if (s->bonds & ALT_ACTIVE_BIT) {
                        ++w->counters.supply_rejected_active; continue;
                    }
                    unsigned act_e = alt_active_energy[s->type];
                    unsigned cost = c->active_cost > act_e ? c->active_cost
                                                           : act_e;
                    unsigned extra = cost - act_e;
                    if (w->reservoir < cost) {
                        ++w->counters.supply_rejected_empty_reservoir; continue;
                    }
                    if (s->heat + extra > ALT_MAX_HEAT) {
                        ++w->counters.supply_rejected_full; continue;
                    }
                    s->heat += extra;
                    s->bonds |= ALT_ACTIVE_BIT;
                    w->reservoir -= cost;
                    w->counters.excitation_energy += cost;
                    ++w->counters.excitation_supplied;
                    continue;
                }
                if (c->supply_free_only && (s->bonds & ALT_BONDS_MASK)) {
                    ++w->counters.supply_rejected_bonded; continue;
                }
                if (s->charge >= ALT_CHARGE_MAX) {
                    ++w->counters.supply_rejected_full; continue;
                }
                s->charge++;
                w->reservoir--;
                w->supplied++;
                w->counters.charge_supplied++;
            }
        }
    }
    if (c->sink) {
        uint64_t period = c->sink_period ? c->sink_period : 1;
        uint64_t due = (w->tick * (uint64_t)c->sink_rate) / period;
        while (w->sink_done < due) {
            ++w->sink_done;
            int x = (int)alt_rand(w, (uint32_t)w->width);
            int y = (int)alt_rand(w, (uint32_t)w->height);
            if (x < w->width / 2) continue;
            AltSite *s = &w->sites[idx(w, x, y)];
            if (!s->type || !s->heat) continue;
            s->heat--;
            w->sink_out++;
            w->counters.heat_sink_units++;
        }
    }
}
