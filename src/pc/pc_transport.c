#include "pc.h"
#include "internal.h"

static bool membrane_pair(int d, const PcSite *a, const PcSite *b) {
    bool ma = (a->type == PC_X || a->type == PC_Y);
    bool mb = (b->type == PC_X || b->type == PC_Y);
    if (!(ma && mb)) return false;
    return (a->bonds & (1u << d)) != 0;
}
bool pc_try_move(PcWorld *w, int x, int y, int d) {
    if (!w || d < 0 || d > 3) return false;
    PcSite *a = pc_site_mut(w, x, y);
    int nx, ny;
    if (!a || !a->type || !pc_neighbor(w, x, y, d, &nx, &ny)) return false;
    if (a->bonds & PC_BONDS_MASK) return false;
    PcSite *b = pc_site_mut(w, nx, ny);
    if (!b || b->type) return false;
    *b = *a;
    *a = (PcSite){0};
    ++w->counters.moves;
    ++w->counters.events_total;
    return true;
}
bool pc_try_rotate(PcWorld *w, int x, int y) {
    if (!w) return false;
    PcSite *a = pc_site_mut(w, x, y);
    if (!a || !a->type || (a->bonds & PC_BONDS_MASK)) return false;
    a->orient = (uint8_t)((a->orient + 1u) & 3u);
    ++w->counters.rotations;
    ++w->counters.events_total;
    return true;
}
void pc_transport_phase(PcWorld *w) {
    const PcConfig *c = &w->config;
    for (int y = 0; y < w->height; ++y) {
        for (int x = 0; x < w->width; ++x) {
            PcSite *s = pc_site_mut(w, x, y);
            if (!s->type || (s->bonds & PC_BONDS_MASK)) continue;
            if (pc_chance(w, c->move_rate)) {
                int d = (int)pc_rand(w, 4);
                (void)pc_try_move(w, x, y, d);
            }
            s = pc_site_mut(w, x, y);
            if (s && s->type && !(s->bonds & PC_BONDS_MASK) &&
                pc_chance(w, c->rotate_rate)) {
                (void)pc_try_rotate(w, x, y);
            }
        }
    }
}
/* Heat diffusion between occupied neighbours.  A membrane bond attenuates
   heat exchange locally (higher threshold, smaller share).
   SCIENTIFIC AUDIT (phase 24): membrane_pair() only matches bonded X-Y pairs,
   so it attenuates TANGENTIAL conduction along the membrane, NOT transversal
   permeability between interior and exterior.  When audit != NULL, we record
   along-membrane vs transversal transfers separately without altering rules. */
void pc_thermal_phase_audited(PcWorld *w, const uint8_t *reg_map, PcFluxAudit *audit) {
    for (int y = 0; y < w->height; ++y) {
        for (int x = 0; x < w->width; ++x) {
            size_t ia = (size_t)y * (size_t)w->width + (size_t)x;
            PcSite *a = &w->sites[ia];
            if (!a->type) continue;
            for (int d = 1; d <= 2; ++d) {
                int nx, ny;
                if (!pc_neighbor(w, x, y, d, &nx, &ny)) continue;
                size_t ib = (size_t)ny * (size_t)w->width + (size_t)nx;
                PcSite *b = &w->sites[ib];
                if (!b->type) continue;
                if (!pc_chance(w, w->config.diffuse_rate)) continue;
                bool mp = membrane_pair(d, a, b);
                bool att = w->config.selective_flux && mp;
                uint32_t hi = a->heat > b->heat ? a->heat : b->heat;
                uint32_t lo = a->heat > b->heat ? b->heat : a->heat;
                uint32_t diff = hi - lo;
                if (!diff) continue;
                uint32_t threshold = att ? 16u : 4u;
                if (diff < threshold) {
                    if (att) {
                        ++w->counters.heat_blocked;
                        if (audit) ++audit->heat_blocked_along;
                    }
                    continue;
                }
                uint32_t amount = diff / (att ? 8u : 4u);
                if (!amount) amount = 1;
                if (amount > (hi - lo) / 2u) amount = (hi - lo) / 2u;
                if (!amount) continue;
                if (a->heat > b->heat) { a->heat -= amount; b->heat += amount; }
                else { b->heat -= amount; a->heat += amount; }
                w->counters.heat_diffused += amount;
                if (audit) {
                    if (mp) {
                        audit->heat_along_membrane += amount;
                    } else if (reg_map) {
                        uint8_t ra = reg_map[ia], rb = reg_map[ib];
                        bool wall_a = (ra == PC_REG_WALL);
                        bool wall_b = (rb == PC_REG_WALL);
                        if ((wall_a && rb == PC_REG_INTERIOR) ||
                            (wall_b && ra == PC_REG_INTERIOR))
                            audit->heat_across_wall_in += amount;
                        else if ((wall_a && rb == PC_REG_EXTERIOR) ||
                                 (wall_b && ra == PC_REG_EXTERIOR))
                            audit->heat_across_wall_out += amount;
                        else
                            audit->heat_other += amount;
                    } else {
                        audit->heat_other += amount;
                    }
                }
            }
        }
    }
}
void pc_thermal_phase(PcWorld *w) {
    pc_thermal_phase_audited(w, NULL, NULL);
}
/* Charge sharing along existing bonds.  Membrane bonds restrict charge flux
   below a local threshold and share a smaller fraction.  Because sharing only
   follows existing bonds, membrane_pair() strictly measures tangential flow
   along bonded X-Y chains. */
void pc_share_phase_audited(PcWorld *w, const uint8_t *reg_map, PcFluxAudit *audit) {
    (void)reg_map;
    for (int y = 0; y < w->height; ++y) {
        for (int x = 0; x < w->width; ++x) {
            PcSite *a = pc_site_mut(w, x, y);
            if (!a->type) continue;
            for (int d = 1; d <= 2; ++d) {
                if (!(a->bonds & (1u << d))) continue;
                int nx, ny;
                if (!pc_neighbor(w, x, y, d, &nx, &ny)) continue;
                PcSite *b = pc_site_mut(w, nx, ny);
                if (!b->type || !(b->bonds & (1u << ((d + 2) & 3)))) continue;
                if (!pc_chance(w, w->config.share_rate)) continue;
                bool mp = membrane_pair(d, a, b);
                bool att = w->config.selective_flux && mp;
                int diff = (int)a->charge - (int)b->charge;
                uint32_t mag = (uint32_t)(diff < 0 ? -diff : diff);
                if (!mag) continue;
                uint32_t threshold = att ? 6u : 2u;
                if (mag < threshold) {
                    if (att) {
                        ++w->counters.charge_blocked;
                        if (audit) ++audit->charge_blocked_along;
                    }
                    continue;
                }
                uint32_t amount = mag / (att ? 4u : 2u);
                if (!amount) amount = 1;
                int sign = diff > 0 ? 1 : -1;
                PcSite *from = sign > 0 ? a : b;
                PcSite *to = sign > 0 ? b : a;
                if (amount > (uint32_t)from->charge) amount = from->charge;
                if (amount > PC_CHARGE_MAX - (uint32_t)to->charge)
                    amount = PC_CHARGE_MAX - (uint32_t)to->charge;
                if (!amount) continue;
                from->charge = (uint8_t)(from->charge - amount);
                to->charge = (uint8_t)(to->charge + amount);
                w->counters.charge_shared += amount;
                if (audit) {
                    if (mp) {
                        audit->charge_along_membrane += amount;
                    } else {
                        bool ma = (a->type == PC_X || a->type == PC_Y);
                        bool mb = (b->type == PC_X || b->type == PC_Y);
                        if (ma != mb) audit->charge_across_wall += amount;
                        else audit->charge_other += amount;
                    }
                }
            }
        }
    }
}
void pc_share_phase(PcWorld *w) {
    pc_share_phase_audited(w, NULL, NULL);
}
void pc_supply_sink_phase(PcWorld *w) {
    const PcConfig *c = &w->config;
    if (c->supply && c->supply_period &&
        (w->tick % c->supply_period) == 0) {
        for (uint32_t k = 0; k < c->supply_rate; ++k) {
            ++w->counters.supply_attempts;
            if (c->supply_limit && w->supplied >= c->supply_limit) {
                ++w->counters.supply_rejected_limit;
                continue;
            }
            if (w->reservoir == 0) {
                ++w->counters.supply_rejected_reservoir;
                continue;
            }
            int x = (int)pc_rand(w, (uint32_t)w->width);
            int y = (int)pc_rand(w, (uint32_t)w->height);
            PcSite *s = pc_site_mut(w, x, y);
            if (!s->type || s->type == PC_W || (s->bonds & PC_BONDS_MASK)) {
                ++w->counters.supply_rejected_ineligible;
                continue;
            }
            if (s->charge >= PC_CHARGE_MAX) {
                ++w->counters.supply_rejected_full;
                continue;
            }
            s->charge = (uint8_t)(s->charge + 1u);
            --w->reservoir;
            ++w->supplied;
            ++w->flow_in;
            ++w->counters.supply_delivered;
        }
    }
    if (c->sink && c->sink_period && (w->tick % c->sink_period) == 0) {
        for (uint32_t k = 0; k < c->sink_rate; ++k) {
            int x = (int)pc_rand(w, (uint32_t)w->width);
            int y = (int)pc_rand(w, (uint32_t)w->height);
            PcSite *s = pc_site_mut(w, x, y);
            if (!s->type || !s->heat) continue;
            --s->heat;
            ++w->flow_out;
            ++w->counters.sink_units;
        }
    }
}
