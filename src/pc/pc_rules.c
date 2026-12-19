#include "pc.h"
#include "internal.h"
#include <stdlib.h>

static int degree_of(const PcSite *s) {
    int d = 0;
    uint8_t m = s->bonds & PC_BONDS_MASK;
    while (m) { m &= (uint8_t)(m - 1); ++d; }
    return d;
}
static bool is_template(uint8_t t) { return t == PC_P || t == PC_Q; }

bool pc_try_bond(PcWorld *w, int x, int y, int d) {
    if (!w || d < 0 || d > 3) return false;
    PcSite *a = pc_site_mut(w, x, y);
    int nx, ny;
    if (!a || !pc_neighbor(w, x, y, d, &nx, &ny)) return false;
    PcSite *b = pc_site_mut(w, nx, ny);
    if (!a->type || !b->type || (a->bonds & (1u << d))) return false;
    if (degree_of(a) >= (int)pc_valence(&w->config, a->type) ||
        degree_of(b) >= (int)pc_valence(&w->config, b->type)) {
        ++w->counters.form_rej_incompat;
        return false;
    }
    unsigned bw = pc_bond_class(&w->config, a->type, a->orient, d,
                                b->type, b->orient);
    if (!bw) { ++w->counters.form_rej_incompat; return false; }
    /* Potential bond: formation lowers potential and releases bw heat on the
       first site; barrier_form is only a local availability threshold. */
    if (a->heat < w->config.barrier_form) {
        ++w->counters.form_rej_barrier;
        return false;
    }
    if (a->heat + bw > PC_MAX_HEAT) {
        ++w->counters.form_rej_heat;
        return false;
    }
    a->heat += bw;
    a->bonds |= (uint8_t)(1u << d);
    b->bonds |= (uint8_t)(1u << ((d + 2) & 3));
    ++w->counters.bond_form;
    if (is_template(a->type) && is_template(b->type))
        ++w->counters.template_bond_form;
    ++w->counters.events_total;
    return true;
}
bool pc_try_break(PcWorld *w, int x, int y, int d) {
    if (!w || d < 0 || d > 3) return false;
    PcSite *a = pc_site_mut(w, x, y);
    int nx, ny;
    if (!a || !pc_neighbor(w, x, y, d, &nx, &ny)) return false;
    PcSite *b = pc_site_mut(w, nx, ny);
    if (!(a->bonds & (1u << d))) return false;
    unsigned bw = pc_bond_class(&w->config, a->type, a->orient, d,
                                b->type, b->orient);
    if (!bw) return false;
    PcSite *recv = a < b ? a : b;
    PcSite *keep = a < b ? b : a;
    (void)keep;
    if (recv->heat < bw + w->config.barrier_break) {
        ++w->counters.break_rej_barrier;
        return false;
    }
    recv->heat -= bw;
    a->bonds &= (uint8_t)~(1u << d);
    b->bonds &= (uint8_t)~(1u << ((d + 2) & 3));
    ++w->counters.bond_break;
    if (is_template(a->type) && is_template(b->type))
        ++w->counters.template_bond_break;
    ++w->counters.events_total;
    return true;
}
/* Local energy-store cycle Z <-> W.  Z + 3 charge -> W releases 1 heat
   (dissipative storage: internal +2, heat +1, charge -3).  W -> Z converts
   internal -2 into +2 charge; no path turns heat into charge. */
bool pc_try_cycle(PcWorld *w, int x, int y) {
    if (!w || !w->config.cycle_enabled) return false;
    PcSite *s = pc_site_mut(w, x, y);
    if (!s) return false;
    if (s->type == PC_Z) {
        if (s->charge < 3 || s->heat + 1 > PC_MAX_HEAT) {
            ++w->counters.cycle_rej;
            return false;
        }
        s->charge = (uint8_t)(s->charge - 3);
        s->heat += 1;
        s->type = PC_W;
        ++w->counters.cycle_zw;
        w->counters.cycle_spent_charge += 3;
        ++w->counters.events_total;
        return true;
    }
    if (s->type == PC_W) {
        if ((unsigned)s->charge + 2 > PC_CHARGE_MAX) {
            ++w->counters.cycle_rej;
            return false;
        }
        s->charge = (uint8_t)(s->charge + 2);
        s->type = PC_Z;
        ++w->counters.cycle_wz;
        ++w->counters.events_total;
        return true;
    }
    return false;
}
static bool paired_to_template(const PcWorld *w, int x, int y,
                               const PcSite *q) {
    for (int e = 0; e < 4; ++e) {
        if (!(q->bonds & (1u << e))) continue;
        int nx, ny;
        if (!pc_neighbor(w, x, y, e, &nx, &ny)) continue;
        const PcSite *p = pc_site(w, nx, ny);
        if (!p || p->type != PC_P) continue;
        if (pc_bond_class(&w->config, q->type, q->orient, e, p->type,
                          p->orient) == 3) return true;
    }
    return false;
}
/* Template-directed local strand assembly: a free Q with charge bonds to an
   adjacent Q that is already paired to a P template.  No structure is copied
   globally; the new bond needs 2 charge converted to heat and the template
   only positions the paired Q through local complementary affinity. */
bool pc_try_copy(PcWorld *w, int x, int y, int d) {
    if (!w || !w->config.template_copy || d < 0 || d > 3) return false;
    PcSite *a = pc_site_mut(w, x, y);
    int nx, ny;
    if (!a || !pc_neighbor(w, x, y, d, &nx, &ny)) return false;
    PcSite *b = pc_site_mut(w, nx, ny);
    if (!a->type || !b->type) return false;
    if (a->type != PC_Q || b->type != PC_Q) {
        ++w->counters.copy_rej_site;
        return false;
    }
    if ((a->bonds & PC_BONDS_MASK) || (b->bonds & (1u << ((d + 2) & 3)))) {
        ++w->counters.copy_rej_site;
        return false;
    }
    if ((a->bonds & (1u << d))) return false;
    unsigned bw = pc_bond_class(&w->config, a->type, a->orient, d,
                                b->type, b->orient);
    if (!bw) { ++w->counters.copy_rej_template; return false; }
    if (!paired_to_template(w, nx, ny, b)) {
        ++w->counters.copy_rej_template;
        return false;
    }
    if (a->charge < 2) {
        ++w->counters.copy_rej_energy;
        return false;
    }
    if (a->heat + 2 + bw > PC_MAX_HEAT) {
        ++w->counters.copy_rej_energy;
        return false;
    }
    a->charge = (uint8_t)(a->charge - 2);
    a->heat += 2 + bw;
    w->counters.charge_to_heat += 2;
    a->bonds |= (uint8_t)(1u << d);
    b->bonds |= (uint8_t)(1u << ((d + 2) & 3));
    ++w->counters.bond_form;
    ++w->counters.template_bond_form;
    ++w->counters.copy_success;
    ++w->counters.events_total;
    return true;
}
void pc_rules_phase_audited(PcWorld *w, PcFluxAudit *audit) {
    const PcConfig *c = &w->config;
    for (int y = 0; y < w->height; ++y) {
        for (int x = 0; x < w->width; ++x) {
            PcSite *s = pc_site_mut(w, x, y);
            if (!s->type) continue;
            if (pc_chance(w, c->form_rate)) {
                int d = (int)pc_rand(w, 4);
                uint8_t ta = s->type;
                int nx, ny;
                uint8_t tb = pc_neighbor(w, x, y, d, &nx, &ny)
                                 ? pc_site(w, nx, ny)->type
                                 : PC_EMPTY;
                if (pc_try_bond(w, x, y, d) && audit) {
                    if (ta == PC_Q && tb == PC_Q)
                        ++audit->qq_bond_ordinary;
                    else if (is_template(ta) && is_template(tb))
                        ++audit->pq_bond_ordinary;
                }
            }
            if ((s->bonds & PC_BONDS_MASK) && pc_chance(w, c->break_rate)) {
                int d = (int)pc_rand(w, 4);
                (void)pc_try_break(w, x, y, d);
            }
        }
    }
}
void pc_rules_phase(PcWorld *w) {
    pc_rules_phase_audited(w, NULL);
}
void pc_cycle_phase(PcWorld *w) {
    for (int y = 0; y < w->height; ++y) {
        for (int x = 0; x < w->width; ++x) {
            PcSite *s = pc_site_mut(w, x, y);
            if (s->type != PC_Z && s->type != PC_W) continue;
            if (!pc_chance(w, w->config.cycle_rate)) continue;
            (void)pc_try_cycle(w, x, y);
        }
    }
}
void pc_copy_phase_audited(PcWorld *w, PcFluxAudit *audit) {
    for (int y = 0; y < w->height; ++y) {
        for (int x = 0; x < w->width; ++x) {
            PcSite *s = pc_site_mut(w, x, y);
            if (s->type != PC_Q || (s->bonds & PC_BONDS_MASK)) continue;
            if (!pc_chance(w, w->config.copy_rate)) continue;
            int d = (int)pc_rand(w, 4);
            ++w->counters.copy_attempts;
            if (pc_try_copy(w, x, y, d) && audit)
                ++audit->qq_bond_template_copy;
        }
    }
}
void pc_copy_phase(PcWorld *w) {
    pc_copy_phase_audited(w, NULL);
}
