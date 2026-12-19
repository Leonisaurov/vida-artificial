#include "alt.h"
#include <stdlib.h>
#include <string.h>

static uint64_t mix_byte(uint64_t h, unsigned char b) {
    return (h ^ b) * UINT64_C(1099511628211);
}
void alt_config_default(AltConfig *c) {
    memset(c, 0, sizeof *c);
    c->width = 48; c->height = 48;
    c->barrier_form = 1; c->barrier_break = 1;
    c->supply_period = 1; c->sink_period = 1;
    c->form_rate = 10; c->break_rate = 6; c->rotate_rate = 20;
    c->move_rate = 15; c->group_rate = 2; c->chem_rate = 10;
    c->share_rate = 20; c->diffuse_rate = 20; c->supply_tries = 1;
    c->chemistry = true; c->transport = true; c->thermal = true;
    c->group_move = true; c->structural_dynamics = true;
    c->supply_free_only = true;
    c->supply_excite = false; c->active_cost = 0;
    c->exchange_zone = 0;
    c->step_audit = true;
    c->seed = 1;
    alt_config_mode(c, ALT_MODE_D);
}
void alt_config_mode(AltConfig *c, int mode) {
    if (!c) return;
    switch (mode) {
        case ALT_MODE_A:
            c->arms = c->affinity = c->arm_valence = c->potential = false; break;
        case ALT_MODE_B:
            c->arms = c->affinity = c->arm_valence = false; c->potential = true; break;
        case ALT_MODE_C:
            c->arms = c->affinity = c->arm_valence = true; c->potential = false; break;
        default:
            c->arms = c->affinity = c->arm_valence = c->potential = true; break;
    }
}
static uint64_t next_rng(AltWorld *w) {
    uint64_t x = w->rng;
    x ^= x >> 12; x ^= x << 25; x ^= x >> 27;
    w->rng = x;
    return x * UINT64_C(2685821657736338717);
}
uint32_t alt_rand(AltWorld *w, uint32_t n) {
    return n ? (uint32_t)(next_rng(w) % n) : 0;
}
bool alt_chance(AltWorld *w, uint32_t percent) {
    return percent > 0 && alt_rand(w, 100) < percent;
}
bool alt_world_init(AltWorld *w, const AltConfig *c) {
    if (!w || !c) return false;
    memset(w, 0, sizeof *w);
    if (c->width < 4 || c->height < 4 || c->width > 512 || c->height > 512)
        return false;
    w->width = c->width; w->height = c->height;
    w->count = (size_t)c->width * (size_t)c->height;
    w->config = *c;
    w->sites = calloc(w->count, sizeof(AltSite));
    w->seen = calloc(w->count, 1);
    w->queue = malloc(w->count * sizeof(uint32_t));
    w->group_id = malloc(w->count * sizeof(uint32_t));
    w->prev_bonded = calloc(w->count, 1);
    w->first_bonded = calloc(w->count, 1);
    w->canon_cap = w->count * 5 + 16;
    w->canon_buf = malloc(w->canon_cap * sizeof(int32_t));
    w->sig_cap = 4096;
    w->sig_hashes = malloc(w->sig_cap * sizeof(uint64_t));
    if (!w->sites || !w->seen || !w->queue || !w->group_id ||
        !w->prev_bonded || !w->first_bonded || !w->canon_buf || !w->sig_hashes) {
        alt_world_free(w);
        return false;
    }
    w->rng = c->seed * UINT64_C(0x9e3779b97f4a7c15) + UINT64_C(0x1234567);
    if (!w->rng) w->rng = 1;
    w->reservoir_initial = w->reservoir = c->reservoir;
    w->initial_total = alt_total_energy(w, NULL);
    return true;
}
void alt_world_free(AltWorld *w) {
    if (!w) return;
    free(w->sites); free(w->seen); free(w->queue); free(w->group_id);
    free(w->prev_bonded); free(w->first_bonded);
    free(w->canon_buf); free(w->sig_hashes);
    memset(w, 0, sizeof *w);
}
bool alt_world_destroy_check(const AltWorld *w) {
    int64_t bond = 0;
    return alt_audit(w, &bond);
}
static const char *const ALT_SCENARIO_NAMES[ALT_SCENARIO_COUNT] = {
    "disperso", "energia quimica", "renovacion", "flujo disperso",
    "recuperacion", "captura controlada"
};
const char *alt_scenario_name(int scenario) {
    if (scenario < 0 || scenario >= ALT_SCENARIO_COUNT) return "desconocido";
    return ALT_SCENARIO_NAMES[scenario];
}
static void scen_put(AltWorld *w, int x, int y, uint8_t type, uint8_t orient,
                     uint32_t heat, uint8_t charge) {
    if (x < 0 || y < 0 || x >= w->width || y >= w->height) return;
    AltSite *s = &w->sites[(size_t)y * (size_t)w->width + (size_t)x];
    *s = (AltSite){.heat = heat, .type = type, .orient = orient,
                   .charge = charge};
}
static void scen_chain(AltWorld *w, int x, int y0, int len) {
    for (int k = 0; k < len; ++k)
        scen_put(w, x, y0 + k, 3, 0, 16, 0);
    for (int k = 0; k + 1 < len; ++k)
        (void)alt_try_bond(w, x, y0 + k, 2);
}
static void scen_ensure_size(AltConfig *c, int need) {
    if (c->width < need) c->width = need;
    if (c->height < need) c->height = need;
}
bool alt_scenario_init(AltWorld *w, const AltConfig *base, int scenario) {
    if (!w || !base || scenario < 0 || scenario >= ALT_SCENARIO_COUNT)
        return false;
    AltConfig c = *base;
    if (scenario == 0) {
        if (!alt_world_init(w, &c)) return false;
        int n = w->width * w->height;
        for (int k = 0; k < n; ++k) {
            AltSite *s = &w->sites[k];
            if ((int)alt_rand(w, 1000) >= 300) continue;
            s->type = (uint8_t)(1 + alt_rand(w, 4));
            s->heat = alt_rand(w, 5);
            s->orient = c.arms ? (uint8_t)alt_rand(w, 4) : 0;
        }
        alt_rebase(w);
        return true;
    }
    if (scenario == 1) {
        scen_ensure_size(&c, 16);
        c.chemistry = true;
        if (c.chem_rate < 20) c.chem_rate = 20;
        c.supply = true;
        c.supply_excite = true;
        c.supply_free_only = true;
        if (!c.reservoir) c.reservoir = 600;
        c.supply_rate = 8; c.supply_period = 1;
        if (c.supply_tries < 4) c.supply_tries = 4;
        c.sink = false;
        c.structural_dynamics = false;
        c.transport = false; c.group_move = false;
        c.barrier_form = 0; c.barrier_break = 0;
        if (!alt_world_init(w, &c)) return false;
        int cx = w->width / 2, cy = w->height / 2;
        for (int gx = 0; gx < 4; ++gx) {
            for (int gy = 0; gy < 3; ++gy) {
                int x = cx - 7 + gx * 4;
                int y = cy - 4 + gy * 3;
                /* Facing arms A(E) - B(W) in arms mode; harmless otherwise. */
                scen_put(w, x, y, 1, 3, 3, 0);
                scen_put(w, x + 1, y, 2, 1, 3, 0);
            }
        }
        alt_rebase(w);
        return true;
    }
    if (scenario == 2 || scenario == 4) {
        scen_ensure_size(&c, 24);
        c.chemistry = true;
        if (c.chem_rate < 20) c.chem_rate = 20;
        c.structural_dynamics = true;
        c.supply = true;
        c.supply_excite = false;
        c.supply_free_only = true;
        if (!c.reservoir) c.reservoir = 240;
        c.supply_rate = 2; c.supply_period = 1;
        c.sink = true;
        c.sink_rate = 1; c.sink_period = 2;
        c.barrier_form = 0; c.barrier_break = 0;
        c.transport = false; c.group_move = false;
        if (!alt_world_init(w, &c)) return false;
        int cx = w->width / 2, cy = w->height / 2;
        if (scenario == 2) {
            int cols[4] = {cx - 7, cx - 3, cx + 3, cx + 7};
            for (int k = 0; k < 4; ++k)
                scen_chain(w, cols[k], cy - 4, 4);
            for (int k = 0; k < 4; ++k) {
                scen_put(w, cols[k] - 1, cy - 2, 1, 3, 4, 0);
                scen_put(w, cols[k] + 1, cy, 2, 1, 4, 0);
                scen_put(w, cols[k], cy + 2, 2, 1, 4, 0);
            }
        } else {
            int cols[3] = {cx - 6, cx, cx + 6};
            for (int k = 0; k < 3; ++k)
                scen_chain(w, cols[k], cy - 3, 3);
            for (int k = 0; k < 3; ++k) {
                scen_put(w, cols[k] - 1, cy - 1, 1, 3, 4, 0);
                scen_put(w, cols[k] + 1, cy + 1, 2, 1, 4, 0);
            }
        }
        memset(&w->counters, 0, sizeof w->counters);
        alt_rebase(w);
        return true;
    }
    if (scenario == 5) {
        /* Controlled capture fixture: isolated free A/B pairs and preformed
           C chains.  Supply mode, free-only restriction and excitation are
           left to the caller's configuration so A/B/C capture can be compared
           on the same state; no transport/group motion/structural dynamics so
           only local chemistry later acts on what the supply produces. */
        scen_ensure_size(&c, 20);
        c.chemistry = true;
        if (c.chem_rate < 20) c.chem_rate = 20;
        c.supply = true;
        c.sink = false;
        c.transport = false; c.group_move = false;
        c.structural_dynamics = false;
        c.barrier_form = 0; c.barrier_break = 0;
        if (!c.reservoir) c.reservoir = 240;
        if (!c.supply_rate) c.supply_rate = 4;
        if (!c.supply_period) c.supply_period = 1;
        if (!c.supply_tries) c.supply_tries = 2;
        if (!alt_world_init(w, &c)) return false;
        int cx = w->width / 2, cy = w->height / 2;
        int slot = 0;
        for (int gy = 0; gy < 3; ++gy) {
            for (int gx = 0; gx < 5; ++gx) {
                int x = cx - 8 + gx * 4;
                int y = cy - 5 + gy * 4;
                if ((slot++ & 1) == 0) {
                    /* Free complementary pair that can react when oriented. */
                    scen_put(w, x, y, 1, 3, 3, 0);
                    scen_put(w, x + 1, y, 2, 1, 3, 0);
                } else {
                    /* Bonded chain of three C plus one free B next to it. */
                    scen_chain(w, x, y, 3);
                    scen_put(w, x + 1, y + 1, 2, 1, 3, 0);
                }
            }
        }
        memset(&w->counters, 0, sizeof w->counters);
        alt_rebase(w);
        return true;
    }
    /* scenario 3: dispersed flow, no designed structures */
    scen_ensure_size(&c, 24);
    c.chemistry = true; c.transport = true; c.thermal = true;
    c.group_move = true; c.structural_dynamics = true;
    c.supply = true; c.supply_excite = false; c.supply_free_only = true;
    if (!c.reservoir) c.reservoir = 400;
    c.supply_rate = 2; c.supply_period = 1;
    c.sink = true; c.sink_rate = 1; c.sink_period = 2;
    if (!alt_world_init(w, &c)) return false;
    int n = w->width * w->height;
    for (int k = 0; k < n; ++k) {
        AltSite *s = &w->sites[k];
        if ((int)alt_rand(w, 1000) >= 350) continue;
        s->type = (uint8_t)(1 + alt_rand(w, 4));
        s->heat = alt_rand(w, 6);
        s->orient = c.arms ? (uint8_t)alt_rand(w, 4) : 0;
    }
    alt_rebase(w);
    return true;
}
void alt_rebase(AltWorld *w) {
    if (!w || !w->sites) return;
    w->initial_charge = alt_charge_sum(w);
    uint64_t aa = 0, ab = 0;
    for (size_t i = 0; i < w->count; ++i) {
        const AltSite *s = &w->sites[i];
        if (!s->type) continue;
        aa += alt_atom_a[s->type];
        ab += alt_atom_b[s->type];
    }
    w->initial_atom_a = aa + w->atom_a_disturbed;
    w->initial_atom_b = ab + w->atom_b_disturbed;
    w->initial_total = alt_total_energy(w, NULL);
}
bool alt_disturb(AltWorld *w, uint32_t count) {
    if (!w || !w->sites || !count) return true;
    AltSnapshot before, after;
    alt_measure(w, &before);
    w->disturb_bonded_before = before.bonded_sites;
    w->disturb_groups_before = before.groups;
    int n = w->width * w->height;
    static const int dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
    for (uint32_t k = 0; k < count; ++k) {
        uint32_t p = alt_rand(w, (uint32_t)n);
        AltSite *s = &w->sites[p];
        if (!s->type) continue;
        int64_t energy_before = alt_total_energy(w, NULL);
        uint8_t type = s->type;
        w->atom_a_disturbed += alt_atom_a[type];
        w->atom_b_disturbed += alt_atom_b[type];
        w->charge_disturbed += s->charge;
        int x = (int)(p % (uint32_t)w->width), y = (int)(p / (uint32_t)w->width);
        for (int d = 0; d < 4; ++d) {
            if (!(s->bonds & (1u << d))) continue;
            int nx = x + dx[d], ny = y + dy[d];
            if (nx < 0 || ny < 0 || nx >= w->width || ny >= w->height) continue;
            AltSite *b = &w->sites[(size_t)ny * w->width + nx];
            b->bonds &= (uint8_t)~(1u << ((d + 2) & 3));
        }
        memset(s, 0, sizeof *s);
        ++w->disturbance_sites;
        /* Signed net energy exported by the perturbation.  Removing a site
           can raise the remaining world's energy (e.g. negative bond
           potential disappears faster than internal/chemical energy leaves);
           the negative delta records the external work that supplied it, so
           the global ledger stays exact in both directions. */
        int64_t energy_after = alt_total_energy(w, NULL);
        w->disturbance_out += energy_before - energy_after;
    }
    alt_measure(w, &after);
    w->disturb_bonded_immediate = after.bonded_sites;
    w->disturb_groups_immediate = after.groups;
    return alt_audit(w, NULL);
}
bool alt_step(AltWorld *w) {
    if (!w || !w->sites) return false;
    w->tick++;
    if (w->config.supply || w->config.sink) alt_supply_sink_phase(w);
    if (w->config.thermal) alt_thermal_phase(w);
    alt_rules_phase(w);
    if (w->config.chemistry) alt_chemistry_phase(w);
    if (w->config.transport) alt_transport_phase(w);
    return w->config.step_audit ? alt_audit(w, NULL) : true;
}
static uint64_t mix_u32(uint64_t h, uint32_t v) {
    for (int b = 0; b < 4; ++b) h = mix_byte(h, (unsigned char)(v >> (8 * b)));
    return h;
}
static uint64_t mix_u64(uint64_t h, uint64_t v) {
    for (int b = 0; b < 8; ++b) h = mix_byte(h, (unsigned char)(v >> (8 * b)));
    return h;
}
static uint64_t hash_site(uint64_t h, const AltSite *s) {
    h = mix_u32(h, s->heat);
    h = mix_byte(h, s->type);
    h = mix_byte(h, s->bonds);
    h = mix_byte(h, s->orient);
    return mix_byte(h, s->charge);
}
uint64_t alt_hash(const AltWorld *w) {
    uint64_t h = UINT64_C(14695981039346656037);
    /* Complete configuration (all interaction rates, barriers, supply mode,
       exchange zone and audit switch) so two worlds with different futures
       cannot share a hash. */
    const unsigned char *cb = (const unsigned char *)&w->config;
    for (size_t i = 0; i < sizeof w->config; ++i) h = mix_byte(h, cb[i]);
    const uint64_t nums[] = {
        w->tick, w->rng, w->reservoir_initial, w->reservoir, w->supplied,
        w->supply_done, w->sink_done, w->sink_out, w->initial_charge,
        w->initial_atom_a, w->initial_atom_b, w->atom_a_disturbed,
        w->atom_b_disturbed, w->charge_disturbed, w->disturbance_sites,
        (uint64_t)w->initial_total, (uint64_t)w->disturbance_out,
        w->moves, w->rotations, w->group_moves,
        w->samples, w->active_frames, w->turnover_sum, w->groups_sum,
        w->first_bonded_sites, w->first_still_bonded,
        w->max_charge_in_groups, w->sum_charge_in_groups,
        w->frames_group_charge};
    for (size_t k = 0; k < sizeof nums / sizeof nums[0]; ++k)
        h = mix_u64(h, nums[k]);
    h = mix_u64(h, (uint64_t)w->disturb_bonded_before);
    h = mix_u64(h, (uint64_t)w->disturb_bonded_immediate);
    h = mix_u64(h, (uint64_t)w->disturb_groups_before);
    h = mix_u64(h, (uint64_t)w->disturb_groups_immediate);
    const uint64_t counters[] = {
        w->counters.bond_form, w->counters.bond_break,
        w->counters.form_rej_incompat, w->counters.form_rej_barrier,
        w->counters.form_rej_heat, w->counters.break_rej_barrier,
        w->counters.break_rej_heat, w->counters.rotations, w->counters.moves,
        w->counters.group_moves, w->counters.group_move_rejected,
        w->counters.chem_incorporate, w->counters.chem_release,
        w->counters.chem_exchange, w->counters.chem_rej,
        w->counters.chem_heat_rejected, w->counters.charge_shared_units,
        w->counters.heat_diffused_units, w->counters.charge_supplied,
        w->counters.supply_rejected_zone,
        w->counters.supply_rejected_ineligible,
        w->counters.supply_rejected_bonded,
        w->counters.supply_rejected_full,
        w->counters.supply_rejected_empty_reservoir,
        w->counters.supply_attempts, w->counters.charge_spent_bonds,
        w->counters.charge_spent_chem, w->counters.charge_spent_move,
        w->counters.charge_to_heat, w->counters.heat_sink_units,
        w->counters.charge_from_chem, w->counters.charge_to_chem,
        w->counters.excitation_supplied, w->counters.excitation_energy,
        w->counters.chem_relax, w->counters.chem_transfer,
        w->counters.chem_free_reaction, w->counters.chem_catalyzed,
        w->counters.supply_rejected_active,
        w->counters.chem_reorient, w->counters.chem_pivot,
        w->counters.chem_orient, w->counters.chem_excite_charge,
        w->counters.chem_rej_incompat, w->counters.chem_rej_energy,
        w->counters.chem_rej_bonds, w->counters.bond_heat_released,
        w->counters.bond_heat_absorbed, w->counters.events_total};
    for (size_t k = 0; k < sizeof counters / sizeof counters[0]; ++k)
        h = mix_u64(h, counters[k]);
    for (size_t i = 0; i < w->count; ++i) h = hash_site(h, &w->sites[i]);
    for (size_t i = 0; i < w->count; ++i) {
        h = mix_byte(h, w->prev_bonded ? w->prev_bonded[i] : 0);
        h = mix_byte(h, w->first_bonded ? w->first_bonded[i] : 0);
    }
    return h;
}
