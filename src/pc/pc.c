#include "pc.h"
#include "internal.h"
#include <stdlib.h>
#include <string.h>

void pc_config_default(PcConfig *c) {
    memset(c, 0, sizeof *c);
    c->width = c->height = 32;
    c->membrane_bonds = true;
    c->selective_flux = true;
    c->cycle_enabled = true;
    c->template_bonds = true;
    c->template_copy = true;
    c->thermal = true;
    c->transport = true;
    c->supply = false;
    c->sink = false;
    c->periodic = false;
    c->barrier_form = 0;
    c->barrier_break = 1;
    c->form_rate = 10;
    c->break_rate = 4;
    c->move_rate = 15;
    c->rotate_rate = 15;
    c->cycle_rate = 8;
    c->share_rate = 20;
    c->diffuse_rate = 20;
    c->supply_rate = 2;
    c->supply_period = 2;
    c->supply_tries = 0; /* replaced by supply_rate per period */
    c->sink_rate = 1;
    c->sink_period = 4;
    c->copy_rate = 10;
    c->reservoir = 0;
    c->supply_limit = 0;
    c->seed = 1;
    c->step_audit = true;
}
static uint64_t next_rng(PcWorld *w) {
    uint64_t x = w->rng;
    x ^= x >> 12; x ^= x << 25; x ^= x >> 27;
    w->rng = x;
    return x * UINT64_C(2685821657736338717);
}
uint32_t pc_rand(PcWorld *w, uint32_t n) {
    return n ? (uint32_t)(next_rng(w) % n) : 0;
}
bool pc_chance(PcWorld *w, uint32_t percent) {
    return percent > 0 && pc_rand(w, 100) < percent;
}
bool pc_world_init(PcWorld *w, const PcConfig *c) {
    if (!w || !c) return false;
    memset(w, 0, sizeof *w);
    if (c->width < 4 || c->height < 4 || c->width > 512 || c->height > 512)
        return false;
    w->width = c->width;
    w->height = c->height;
    w->count = (size_t)c->width * (size_t)c->height;
    w->config = *c;
    w->sites = calloc(w->count, sizeof(PcSite));
    w->seen = calloc(w->count, 1);
    w->queue = malloc(w->count * sizeof(uint32_t));
    w->group_id = malloc(w->count * sizeof(uint32_t));
    w->canon_cap = w->count * 6 + 16;
    w->canon_buf = malloc(w->canon_cap * sizeof(int32_t));
    if (!w->sites || !w->seen || !w->queue || !w->group_id || !w->canon_buf) {
        pc_world_free(w);
        return false;
    }
    w->rng = c->seed * UINT64_C(0x9e3779b97f4a7c15) + UINT64_C(0x2545f491);
    if (!w->rng) w->rng = 1;
    w->reservoir_initial = w->reservoir = c->reservoir;
    w->initial_total = pc_total_energy(w);
    return true;
}
void pc_world_free(PcWorld *w) {
    if (!w) return;
    free(w->sites);
    free(w->seen);
    free(w->queue);
    free(w->group_id);
    free(w->canon_buf);
    memset(w, 0, sizeof *w);
}
static void put(PcWorld *w, int x, int y, uint8_t type, uint8_t orient,
                uint32_t heat, uint8_t charge) {
    PcSite *s = pc_site_mut(w, x, y);
    if (!s) return;
    *s = (PcSite){.heat = heat, .type = type, .orient = orient,
                  .charge = charge};
}
/* Designed positive-control fixtures.  They are prefabricated arrangements
   used only as explicit controls ("semilla diseñada"); they are never
   produced by the rules and are marked as designed in every experiment. */
bool pc_fixture(PcWorld *w, const char *name) {
    if (!w || !w->sites || !name || !*name) return false;
    if (strcmp(name, "none") == 0) return true;
    if (strcmp(name, "ring") == 0) {
        if (w->width < 8 || w->height < 8) return false;
        for (int x = 3; x <= 5; ++x) {
            put(w, x, 2, PC_X, 1, 0, 0);
            put(w, x, 6, PC_X, 3, 0, 0);
        }
        for (int y = 3; y <= 5; ++y) {
            put(w, 2, y, PC_X, 0, 0, 0);
            put(w, 6, y, PC_X, 2, 0, 0);
        }
        put(w, 2, 2, PC_Y, 1, 0, 0);
        put(w, 6, 2, PC_Y, 2, 0, 0);
        put(w, 6, 6, PC_Y, 3, 0, 0);
        put(w, 2, 6, PC_Y, 0, 0, 0);
        /* pre-bond the 16 membrane edges */
        for (int x = 2; x <= 5; ++x) (void)pc_try_bond(w, x, 2, 1);
        for (int x = 2; x <= 5; ++x) (void)pc_try_bond(w, x, 6, 1);
        for (int y = 2; y <= 5; ++y) (void)pc_try_bond(w, 2, y, 2);
        for (int y = 2; y <= 5; ++y) (void)pc_try_bond(w, 6, y, 2);
        /* fuel inside the ring */
        put(w, 4, 4, PC_Z, 0, 0, 4);
        w->initial_total = pc_total_energy(w);
        return pc_audit(w);
    }
    if (strcmp(name, "template") == 0) {
        if (w->width < 8 || w->height < 8) return false;
        for (int y = 3; y <= 6; ++y) {
            put(w, 3, y, PC_P, 0, 0, 0);
            put(w, 4, y, PC_Q, 0, 0, 4);
        }
        for (int y = 3; y < 6; ++y) (void)pc_try_bond(w, 3, y, 2);
        w->initial_total = pc_total_energy(w);
        return pc_audit(w);
    }
    if (strcmp(name, "cycle") == 0) {
        put(w, 4, 4, PC_Z, 0, 0, 5);
        put(w, 5, 4, PC_W, 0, 0, 0);
        put(w, 4, 5, PC_Z, 0, 0, 0);
        put(w, 5, 5, PC_Z, 0, 0, 0);
        w->initial_total = pc_total_energy(w);
        return pc_audit(w);
    }
    return false;
}
bool pc_step(PcWorld *w) {
    if (!w || !w->sites) return false;
    w->tick++;
    if (w->config.supply || w->config.sink) pc_supply_sink_phase(w);
    if (w->config.thermal) {
        pc_thermal_phase(w);
        pc_share_phase(w);
    }
    pc_rules_phase(w);
    if (w->config.cycle_enabled) pc_cycle_phase(w);
    if (w->config.template_copy) pc_copy_phase(w);
    if (w->config.transport) pc_transport_phase(w);
    return w->config.step_audit ? pc_audit(w) : true;
}
/* Identical to pc_step(), but accumulates read-only tangential vs transversal
   flux and ordinary Q-Q vs template-assisted Q-Q bond events into *audit.
   Produces the exact same state, RNG stream, and pc_hash() as pc_step(). */
bool pc_step_audited(PcWorld *w, PcFluxAudit *audit) {
    if (!w || !w->sites) return false;
    if (!audit) return pc_step(w);
    w->tick++;
    if (w->config.supply || w->config.sink) pc_supply_sink_phase(w);
    if (w->config.thermal) {
        PcRegionSummary reg;
        uint8_t *rmap = malloc(w->count);
        if (rmap) pc_classify_regions(w, &reg, rmap);
        pc_thermal_phase_audited(w, rmap, audit);
        pc_share_phase_audited(w, rmap, audit);
        free(rmap);
    }
    pc_rules_phase_audited(w, audit);
    if (w->config.cycle_enabled) pc_cycle_phase(w);
    if (w->config.template_copy) pc_copy_phase_audited(w, audit);
    if (w->config.transport) pc_transport_phase(w);
    return w->config.step_audit ? pc_audit(w) : true;
}
static uint64_t mix_byte(uint64_t h, unsigned char b) {
    return (h ^ b) * UINT64_C(1099511628211);
}
static uint64_t mix_u32(uint64_t h, uint32_t v) {
    for (int b = 0; b < 4; ++b) h = mix_byte(h, (unsigned char)(v >> (8 * b)));
    return h;
}
static uint64_t mix_u64(uint64_t h, uint64_t v) {
    for (int b = 0; b < 8; ++b) h = mix_byte(h, (unsigned char)(v >> (8 * b)));
    return h;
}
uint64_t pc_hash(const PcWorld *w) {
    uint64_t h = UINT64_C(14695981039346656037);
    const unsigned char *cb = (const unsigned char *)&w->config;
    for (size_t i = 0; i < sizeof w->config; ++i) h = mix_byte(h, cb[i]);
    h = mix_u64(h, w->tick);
    h = mix_u64(h, w->rng);
    h = mix_u64(h, w->reservoir_initial);
    h = mix_u64(h, w->reservoir);
    h = mix_u64(h, w->supplied);
    h = mix_u64(h, w->flow_in);
    h = mix_u64(h, w->flow_out);
    h = mix_u64(h, (uint64_t)w->initial_total);
    const uint64_t ctrs[] = {
        w->counters.bond_form, w->counters.bond_break,
        w->counters.form_rej_incompat, w->counters.form_rej_barrier,
        w->counters.form_rej_heat, w->counters.break_rej_barrier,
        w->counters.break_rej_heat, w->counters.moves,
        w->counters.rotations, w->counters.cycle_zw,
        w->counters.cycle_wz, w->counters.cycle_rej,
        w->counters.cycle_spent_charge, w->counters.charge_spent_bonds,
        w->counters.charge_to_heat, w->counters.charge_shared,
        w->counters.heat_diffused, w->counters.heat_blocked,
        w->counters.charge_blocked, w->counters.supply_attempts,
        w->counters.supply_delivered, w->counters.supply_rejected_full,
        w->counters.supply_rejected_reservoir,
        w->counters.supply_rejected_ineligible,
        w->counters.supply_rejected_limit, w->counters.sink_units,
        w->counters.copy_attempts, w->counters.copy_success,
        w->counters.copy_rej_template, w->counters.copy_rej_energy,
        w->counters.copy_rej_site, w->counters.template_bond_form,
        w->counters.template_bond_break, w->counters.events_total};
    for (size_t k = 0; k < sizeof ctrs / sizeof ctrs[0]; ++k)
        h = mix_u64(h, ctrs[k]);
    for (size_t i = 0; i < w->count; ++i) {
        const PcSite *s = &w->sites[i];
        h = mix_u32(h, s->heat);
        h = mix_byte(h, s->type);
        h = mix_byte(h, s->bonds);
        h = mix_byte(h, s->orient);
        h = mix_byte(h, s->charge);
    }
    return h;
}
