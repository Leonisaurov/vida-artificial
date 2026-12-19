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
    c->group_move = true; c->supply_free_only = true;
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
bool alt_disturb(AltWorld *w, uint32_t count) {
    if (!w || !w->sites || !count) return true;
    AltSnapshot before, after;
    alt_measure(w, &before);
    w->disturb_bonded_before = before.bonded_sites;
    w->disturb_groups_before = before.groups;
    int64_t energy_before = alt_total_energy(w, NULL);
    int n = w->width * w->height;
    for (uint32_t k = 0; k < count; ++k) {
        uint32_t p = alt_rand(w, (uint32_t)n);
        AltSite *s = &w->sites[p];
        if (!s->type) continue;
        w->charge_disturbed += s->charge;
        int x = (int)(p % (uint32_t)w->width), y = (int)(p / (uint32_t)w->width);
        static const int dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
        for (int d = 0; d < 4; ++d) {
            if (!(s->bonds & (1u << d))) continue;
            int nx = x + dx[d], ny = y + dy[d];
            if (nx < 0 || ny < 0 || nx >= w->width || ny >= w->height) continue;
            AltSite *b = &w->sites[(size_t)ny * w->width + nx];
            b->bonds &= (uint8_t)~(1u << ((d + 2) & 3));
        }
        memset(s, 0, sizeof *s);
        ++w->disturbance_sites;
    }
    int64_t energy_after = alt_total_energy(w, NULL);
    if (energy_before > energy_after)
        w->disturbance_out += (uint64_t)(energy_before - energy_after);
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
static uint64_t hash_site(uint64_t h, const AltSite *s) {
    uint8_t buf[8] = {s->type, s->bonds, s->orient, s->charge,
        (uint8_t)s->heat, (uint8_t)(s->heat >> 8), (uint8_t)(s->heat >> 16),
        (uint8_t)(s->heat >> 24)};
    for (int i = 0; i < 8; ++i) h = mix_byte(h, buf[i]);
    return h;
}
uint64_t alt_hash(const AltWorld *w) {
    uint64_t h = UINT64_C(14695981039346656037);
    const AltConfig *c = &w->config;
    const uint32_t cfg[] = {(uint32_t)c->width, (uint32_t)c->height,
        c->arms, c->affinity, c->arm_valence, c->potential, c->chemistry,
        c->transport, c->thermal, c->group_move, c->supply, c->sink,
        c->supply_free_only, c->barrier_form, c->barrier_break,
        c->supply_rate, c->supply_period, c->sink_rate, c->sink_period};
    for (size_t k = 0; k < sizeof cfg / sizeof cfg[0]; ++k) {
        uint32_t v = cfg[k];
        for (int b = 0; b < 4; ++b) h = mix_byte(h, (unsigned char)(v >> (8 * b)));
    }
    uint64_t nums[] = {w->tick, w->rng, w->reservoir_initial, w->reservoir,
                       w->supplied, w->sink_out, (uint64_t)w->initial_total};
    for (size_t k = 0; k < sizeof nums / sizeof nums[0]; ++k)
        for (int b = 0; b < 8; ++b) h = mix_byte(h, (unsigned char)(nums[k] >> (8 * b)));
    for (size_t i = 0; i < w->count; ++i) h = hash_site(h, &w->sites[i]);
    return h;
}
