#include "alt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const unsigned char alt_magic[8] = {'A','L','T','1','8','\r','\n',0};
typedef struct {
    uint64_t tick, rng, reservoir_initial, reservoir, supplied, sink_out;
    uint64_t supply_done, sink_done, initial_charge, moves, rotations,
             group_moves;
    int64_t initial_total;
    uint64_t groups_sum, samples, active_frames, turnover_sum,
             first_bonded_sites, first_still_bonded, max_charge_in_groups,
             sum_charge_in_groups, frames_group_charge;
    int64_t disturbance_out;
    uint64_t charge_disturbed, disturbance_sites;
    uint64_t initial_atom_a, initial_atom_b, atom_a_disturbed, atom_b_disturbed;
    int32_t disturb_bonded_before, disturb_bonded_immediate,
            disturb_groups_before, disturb_groups_immediate;
} AltSaveState;
/* Exact phase-19 (ALT18 v2) layouts, kept only for backwards loading. */
typedef struct {
    int width, height;
    bool arms, affinity, arm_valence, potential, chemistry, transport, thermal,
         group_move, structural_dynamics, supply, sink;
    uint32_t barrier_form, barrier_break;
    uint64_t reservoir;
    uint32_t supply_rate, supply_period, sink_rate, sink_period;
    uint32_t form_rate, break_rate, rotate_rate, move_rate, group_rate;
    uint32_t chem_rate, share_rate, diffuse_rate, supply_tries;
    uint32_t exchange_zone;
    bool supply_free_only, supply_excite, step_audit;
    uint32_t active_cost;
    uint64_t seed;
} AltConfigV2;
/* Exact phase-20 (ALT18 v3) config layout, without phase-21 branched flag. */
typedef struct {
    int width, height;
    bool arms, affinity, arm_valence, potential, chemistry, transport, thermal,
         group_move, structural_dynamics, supply, sink;
    uint32_t barrier_form, barrier_break;
    uint64_t reservoir;
    uint32_t supply_rate, supply_period, sink_rate, sink_period;
    uint32_t form_rate, break_rate, rotate_rate, move_rate, group_rate;
    uint32_t chem_rate, share_rate, diffuse_rate, supply_tries;
    uint32_t exchange_zone;
    bool supply_free_only, supply_excite, step_audit;
    uint32_t active_cost;
    uint64_t seed;
    bool selective, alignment, catalysis;
    uint64_t supply_limit;
} AltConfigV3;
typedef struct {
    uint64_t bond_form, bond_break, form_rej_incompat, form_rej_barrier,
             form_rej_heat, break_rej_barrier, break_rej_heat;
    uint64_t rotations, moves, group_moves, group_move_rejected;
    uint64_t chem_incorporate, chem_release, chem_exchange;
    uint64_t chem_rej, chem_heat_rejected;
    uint64_t charge_shared_units, heat_diffused_units;
    uint64_t charge_supplied, supply_rejected_zone, supply_rejected_ineligible,
             supply_rejected_bonded, supply_rejected_full,
             supply_rejected_empty_reservoir, supply_attempts;
    uint64_t charge_spent_bonds, charge_spent_chem, charge_spent_move;
    uint64_t charge_to_heat, heat_sink_units;
    uint64_t charge_from_chem, charge_to_chem;
    uint64_t excitation_supplied, excitation_energy;
    uint64_t chem_relax, chem_transfer, chem_free_reaction, chem_catalyzed;
    uint64_t chem_reorient, chem_pivot, chem_orient, chem_excite_charge;
    uint64_t chem_rej_incompat, chem_rej_energy, chem_rej_bonds;
    uint64_t bond_heat_released, bond_heat_absorbed;
    uint64_t events_total;
} AltCountersV2;
/* Exact phase-18 (ALT18 v1) layouts, kept only for backwards loading. */
typedef struct {
    int width, height;
    bool arms, affinity, arm_valence, potential, chemistry, transport, thermal,
         group_move, supply, sink;
    uint32_t barrier_form, barrier_break;
    uint64_t reservoir;
    uint32_t supply_rate, supply_period, sink_rate, sink_period;
    uint32_t form_rate, break_rate, rotate_rate, move_rate, group_rate;
    uint32_t chem_rate, share_rate, diffuse_rate, supply_tries;
    uint32_t exchange_zone;
    bool supply_free_only, step_audit;
    uint64_t seed;
} AltConfigV1;
typedef struct {
    uint64_t bond_form, bond_break, form_rej_incompat, form_rej_barrier,
             form_rej_heat, break_rej_barrier, break_rej_heat;
    uint64_t rotations, moves, group_moves, group_move_rejected;
    uint64_t chem_incorporate, chem_release, chem_exchange;
    uint64_t chem_rej, chem_heat_rejected;
    uint64_t charge_shared_units, heat_diffused_units;
    uint64_t charge_supplied, supply_rejected_zone, supply_rejected_ineligible,
             supply_rejected_bonded, supply_rejected_full,
             supply_rejected_empty_reservoir, supply_attempts;
    uint64_t charge_spent_bonds, charge_spent_chem, charge_spent_move;
    uint64_t charge_to_heat, heat_sink_units;
    uint64_t bond_heat_released, bond_heat_absorbed;
    uint64_t events_total;
} AltCountersV1;
typedef struct {
    uint64_t tick, rng, reservoir_initial, reservoir, supplied, sink_out;
    uint64_t supply_done, sink_done, initial_charge, moves, rotations,
             group_moves;
    int64_t initial_total;
    uint64_t groups_sum, samples, active_frames, turnover_sum,
             first_bonded_sites, first_still_bonded, max_charge_in_groups,
             sum_charge_in_groups, frames_group_charge;
    uint64_t disturbance_out, charge_disturbed, disturbance_sites;
    int32_t disturb_bonded_before, disturb_bonded_immediate,
            disturb_groups_before, disturb_groups_immediate;
} AltSaveStateV1;
typedef struct { FILE *f; uint64_t h; bool ok; } AltIO;
static void io_write(AltIO *io, const void *p, size_t n) {
    const unsigned char *b = (const unsigned char *)p;
    for (size_t i = 0; i < n; ++i) io->h = (io->h ^ b[i]) * UINT64_C(1099511628211);
    if (io->f && fwrite(p, 1, n, io->f) != n) io->ok = false;
}
static bool io_read(AltIO *io, void *p, size_t n) {
    if (fread(p, 1, n, io->f) != n) return false;
    const unsigned char *b = (const unsigned char *)p;
    for (size_t i = 0; i < n; ++i) io->h = (io->h ^ b[i]) * UINT64_C(1099511628211);
    return true;
}
static AltSaveState capture_state(const AltWorld *w) {
    AltSaveState s;
    memset(&s, 0, sizeof s);
    s.tick = w->tick; s.rng = w->rng;
    s.reservoir_initial = w->reservoir_initial; s.reservoir = w->reservoir;
    s.supplied = w->supplied; s.sink_out = w->sink_out;
    s.supply_done = w->supply_done; s.sink_done = w->sink_done;
    s.initial_charge = w->initial_charge; s.moves = w->moves;
    s.rotations = w->rotations; s.group_moves = w->group_moves;
    s.initial_total = w->initial_total;
    s.groups_sum = w->groups_sum; s.samples = w->samples;
    s.active_frames = w->active_frames; s.turnover_sum = w->turnover_sum;
    s.first_bonded_sites = w->first_bonded_sites;
    s.first_still_bonded = w->first_still_bonded;
    s.max_charge_in_groups = w->max_charge_in_groups;
    s.sum_charge_in_groups = w->sum_charge_in_groups;
    s.frames_group_charge = w->frames_group_charge;
    s.initial_atom_a = w->initial_atom_a;
    s.initial_atom_b = w->initial_atom_b;
    s.atom_a_disturbed = w->atom_a_disturbed;
    s.atom_b_disturbed = w->atom_b_disturbed;
    s.disturbance_out = w->disturbance_out;
    s.charge_disturbed = w->charge_disturbed;
    s.disturbance_sites = w->disturbance_sites;
    s.disturb_bonded_before = w->disturb_bonded_before;
    s.disturb_bonded_immediate = w->disturb_bonded_immediate;
    s.disturb_groups_before = w->disturb_groups_before;
    s.disturb_groups_immediate = w->disturb_groups_immediate;
    return s;
}
bool alt_save(const AltWorld *w, const char *path) {
    if (!w || !path || !*path || !alt_audit(w, NULL)) return false;
    size_t len = strlen(path);
    if (len > 4000) return false;
    char *tmp = malloc(len + 32);
    if (!tmp) return false;
    FILE *f = NULL;
    for (unsigned k = 0; k < 100 && !f; ++k) {
        (void)snprintf(tmp, len + 32, "%s.tmp.%u", path, k);
        f = fopen(tmp, "wbx");
    }
    if (!f) { free(tmp); return false; }
    AltIO io = {f, UINT64_C(14695981039346656037), true};
    uint32_t version = 4;
    uint32_t sc = (uint32_t)sizeof(AltConfig);
    uint32_t cc = (uint32_t)sizeof(AltCounters);
    uint32_t site_size = (uint32_t)sizeof(AltSite);
    AltSaveState state = capture_state(w);
    io_write(&io, alt_magic, 8);
    io_write(&io, &version, 4);
    io_write(&io, &sc, 4); io_write(&io, &cc, 4);
    io_write(&io, &site_size, 4);
    io_write(&io, &w->config, sizeof w->config);
    io_write(&io, &w->counters, sizeof w->counters);
    io_write(&io, &state, sizeof state);
    io_write(&io, w->sites, w->count * sizeof(AltSite));
    io_write(&io, w->prev_bonded, w->count);
    io_write(&io, w->first_bonded, w->count);
    uint64_t check = io.h;
    io_write(&io, &check, 8);
    if (fclose(f) != 0) io.ok = false;
    if (io.ok && rename(tmp, path) != 0) io.ok = false;
    if (!io.ok) (void)remove(tmp);
    free(tmp);
    return io.ok;
}
static void config_from_v2(const AltConfigV2 *o, AltConfig *n) {
    memset(n, 0, sizeof *n);
    n->width = o->width; n->height = o->height;
    n->arms = o->arms; n->affinity = o->affinity;
    n->arm_valence = o->arm_valence; n->potential = o->potential;
    n->chemistry = o->chemistry; n->transport = o->transport;
    n->thermal = o->thermal; n->group_move = o->group_move;
    n->structural_dynamics = o->structural_dynamics;
    n->supply = o->supply; n->sink = o->sink;
    n->barrier_form = o->barrier_form; n->barrier_break = o->barrier_break;
    n->reservoir = o->reservoir;
    n->supply_rate = o->supply_rate; n->supply_period = o->supply_period;
    n->sink_rate = o->sink_rate; n->sink_period = o->sink_period;
    n->form_rate = o->form_rate; n->break_rate = o->break_rate;
    n->rotate_rate = o->rotate_rate; n->move_rate = o->move_rate;
    n->group_rate = o->group_rate; n->chem_rate = o->chem_rate;
    n->share_rate = o->share_rate; n->diffuse_rate = o->diffuse_rate;
    n->supply_tries = o->supply_tries; n->exchange_zone = o->exchange_zone;
    n->supply_free_only = o->supply_free_only;
    n->supply_excite = o->supply_excite;
    n->step_audit = o->step_audit;
    n->active_cost = o->active_cost;
    n->seed = o->seed;
    /* Phase-20 extensions absent from v2 keep phase-19 behaviour. */
    n->selective = false;
    n->alignment = false;
    n->catalysis = true; /* catalysis was unconditional in phase 19 */
    n->supply_limit = 0;
}
static void counters_from_v2(const AltCountersV2 *o, AltCounters *n) {
    memset(n, 0, sizeof *n);
    n->bond_form = o->bond_form; n->bond_break = o->bond_break;
    n->form_rej_incompat = o->form_rej_incompat;
    n->form_rej_barrier = o->form_rej_barrier;
    n->form_rej_heat = o->form_rej_heat;
    n->break_rej_barrier = o->break_rej_barrier;
    n->break_rej_heat = o->break_rej_heat;
    n->rotations = o->rotations; n->moves = o->moves;
    n->group_moves = o->group_moves;
    n->group_move_rejected = o->group_move_rejected;
    n->chem_incorporate = o->chem_incorporate;
    n->chem_release = o->chem_release;
    n->chem_exchange = o->chem_exchange;
    n->chem_rej = o->chem_rej;
    n->chem_heat_rejected = o->chem_heat_rejected;
    n->charge_shared_units = o->charge_shared_units;
    n->heat_diffused_units = o->heat_diffused_units;
    n->charge_supplied = o->charge_supplied;
    n->supply_rejected_zone = o->supply_rejected_zone;
    n->supply_rejected_ineligible = o->supply_rejected_ineligible;
    n->supply_rejected_bonded = o->supply_rejected_bonded;
    n->supply_rejected_full = o->supply_rejected_full;
    n->supply_rejected_empty_reservoir = o->supply_rejected_empty_reservoir;
    n->supply_attempts = o->supply_attempts;
    n->charge_spent_bonds = o->charge_spent_bonds;
    n->charge_spent_chem = o->charge_spent_chem;
    n->charge_spent_move = o->charge_spent_move;
    n->charge_to_heat = o->charge_to_heat;
    n->heat_sink_units = o->heat_sink_units;
    n->charge_from_chem = o->charge_from_chem;
    n->charge_to_chem = o->charge_to_chem;
    n->excitation_supplied = o->excitation_supplied;
    n->excitation_energy = o->excitation_energy;
    n->chem_relax = o->chem_relax;
    n->chem_transfer = o->chem_transfer;
    n->chem_free_reaction = o->chem_free_reaction;
    n->chem_catalyzed = o->chem_catalyzed;
    n->chem_reorient = o->chem_reorient;
    n->chem_pivot = o->chem_pivot;
    n->chem_orient = o->chem_orient;
    n->chem_excite_charge = o->chem_excite_charge;
    n->chem_rej_incompat = o->chem_rej_incompat;
    n->chem_rej_energy = o->chem_rej_energy;
    n->chem_rej_bonds = o->chem_rej_bonds;
    n->bond_heat_released = o->bond_heat_released;
    n->bond_heat_absorbed = o->bond_heat_absorbed;
    n->events_total = o->events_total;
}
static void config_from_v3(const AltConfigV3 *o, AltConfig *n) {
    memset(n, 0, sizeof *n);
    n->width = o->width; n->height = o->height;
    n->arms = o->arms; n->affinity = o->affinity;
    n->arm_valence = o->arm_valence; n->potential = o->potential;
    n->chemistry = o->chemistry; n->transport = o->transport;
    n->thermal = o->thermal; n->group_move = o->group_move;
    n->structural_dynamics = o->structural_dynamics;
    n->supply = o->supply; n->sink = o->sink;
    n->barrier_form = o->barrier_form; n->barrier_break = o->barrier_break;
    n->reservoir = o->reservoir;
    n->supply_rate = o->supply_rate; n->supply_period = o->supply_period;
    n->sink_rate = o->sink_rate; n->sink_period = o->sink_period;
    n->form_rate = o->form_rate; n->break_rate = o->break_rate;
    n->rotate_rate = o->rotate_rate; n->move_rate = o->move_rate;
    n->group_rate = o->group_rate; n->chem_rate = o->chem_rate;
    n->share_rate = o->share_rate; n->diffuse_rate = o->diffuse_rate;
    n->supply_tries = o->supply_tries; n->exchange_zone = o->exchange_zone;
    n->supply_free_only = o->supply_free_only;
    n->supply_excite = o->supply_excite;
    n->step_audit = o->step_audit;
    n->active_cost = o->active_cost;
    n->seed = o->seed;
    n->selective = o->selective;
    n->alignment = o->alignment;
    n->catalysis = o->catalysis;
    n->supply_limit = o->supply_limit;
    n->branched = false; /* phase-21 extension absent from v3 */
}
static void config_from_v1(const AltConfigV1 *o, AltConfig *n) {
    memset(n, 0, sizeof *n);
    n->width = o->width; n->height = o->height;
    n->arms = o->arms; n->affinity = o->affinity;
    n->arm_valence = o->arm_valence; n->potential = o->potential;
    n->chemistry = o->chemistry; n->transport = o->transport;
    n->thermal = o->thermal; n->group_move = o->group_move;
    n->supply = o->supply; n->sink = o->sink;
    n->barrier_form = o->barrier_form; n->barrier_break = o->barrier_break;
    n->reservoir = o->reservoir;
    n->supply_rate = o->supply_rate; n->supply_period = o->supply_period;
    n->sink_rate = o->sink_rate; n->sink_period = o->sink_period;
    n->form_rate = o->form_rate; n->break_rate = o->break_rate;
    n->rotate_rate = o->rotate_rate; n->move_rate = o->move_rate;
    n->group_rate = o->group_rate; n->chem_rate = o->chem_rate;
    n->share_rate = o->share_rate; n->diffuse_rate = o->diffuse_rate;
    n->supply_tries = o->supply_tries; n->exchange_zone = o->exchange_zone;
    n->supply_free_only = o->supply_free_only;
    n->step_audit = o->step_audit;
    n->seed = o->seed;
    /* Phase-19 extensions absent from v1 keep inert defaults. */
    n->structural_dynamics = false;
    n->supply_excite = false;
    n->active_cost = 0;
    /* Phase-20 extensions absent from v1 also keep prior behaviour. */
    n->selective = false;
    n->alignment = false;
    n->catalysis = true;
    n->supply_limit = 0;
}
static void counters_from_v1(const AltCountersV1 *o, AltCounters *n) {
    memset(n, 0, sizeof *n);
    n->bond_form = o->bond_form; n->bond_break = o->bond_break;
    n->form_rej_incompat = o->form_rej_incompat;
    n->form_rej_barrier = o->form_rej_barrier;
    n->form_rej_heat = o->form_rej_heat;
    n->break_rej_barrier = o->break_rej_barrier;
    n->break_rej_heat = o->break_rej_heat;
    n->rotations = o->rotations; n->moves = o->moves;
    n->group_moves = o->group_moves;
    n->group_move_rejected = o->group_move_rejected;
    n->chem_incorporate = o->chem_incorporate;
    n->chem_release = o->chem_release;
    n->chem_exchange = o->chem_exchange;
    n->chem_rej = o->chem_rej;
    n->chem_heat_rejected = o->chem_heat_rejected;
    n->charge_shared_units = o->charge_shared_units;
    n->heat_diffused_units = o->heat_diffused_units;
    n->charge_supplied = o->charge_supplied;
    n->supply_rejected_zone = o->supply_rejected_zone;
    n->supply_rejected_ineligible = o->supply_rejected_ineligible;
    n->supply_rejected_bonded = o->supply_rejected_bonded;
    n->supply_rejected_full = o->supply_rejected_full;
    n->supply_rejected_empty_reservoir = o->supply_rejected_empty_reservoir;
    n->supply_attempts = o->supply_attempts;
    n->charge_spent_bonds = o->charge_spent_bonds;
    n->charge_spent_chem = o->charge_spent_chem;
    n->charge_spent_move = o->charge_spent_move;
    n->charge_to_heat = o->charge_to_heat;
    n->heat_sink_units = o->heat_sink_units;
    n->bond_heat_released = o->bond_heat_released;
    n->bond_heat_absorbed = o->bond_heat_absorbed;
    n->events_total = o->events_total;
}
static bool alt_load_v1(AltWorld *out, FILE *f, AltIO *iov) {
    AltConfigV1 cv1;
    AltCountersV1 kv1;
    AltSaveStateV1 sv1;
    memset(&cv1, 0, sizeof cv1);
    memset(&kv1, 0, sizeof kv1);
    memset(&sv1, 0, sizeof sv1);
    if (!io_read(iov, &cv1, sizeof cv1) ||
        cv1.width < 4 || cv1.width > 512 ||
        cv1.height < 4 || cv1.height > 512)
        return false;
    AltConfig cfg;
    config_from_v1(&cv1, &cfg);
    AltWorld w;
    if (!alt_world_init(&w, &cfg)) return false;
    size_t count = w.count;
    if (!io_read(iov, &kv1, sizeof kv1) ||
        !io_read(iov, &sv1, sizeof sv1) ||
        !io_read(iov, w.sites, count * sizeof(AltSite))) {
        alt_world_free(&w); return false;
    }
    uint64_t expected = iov->h;
    uint64_t actual = 0;
    if (!io_read(iov, &actual, 8) || actual != expected ||
        fread(&actual, 1, 1, f) != 0) {
        alt_world_free(&w); return false;
    }
    counters_from_v1(&kv1, &w.counters);
    w.tick = sv1.tick; w.rng = sv1.rng;
    w.reservoir_initial = sv1.reservoir_initial;
    w.reservoir = sv1.reservoir; w.supplied = sv1.supplied;
    w.sink_out = sv1.sink_out;
    w.supply_done = sv1.supply_done; w.sink_done = sv1.sink_done;
    w.initial_charge = sv1.initial_charge;
    w.initial_total = sv1.initial_total;
    w.moves = sv1.moves; w.rotations = sv1.rotations;
    w.group_moves = sv1.group_moves;
    w.groups_sum = sv1.groups_sum; w.samples = sv1.samples;
    w.active_frames = sv1.active_frames; w.turnover_sum = sv1.turnover_sum;
    w.first_bonded_sites = sv1.first_bonded_sites;
    w.first_still_bonded = sv1.first_still_bonded;
    w.max_charge_in_groups = sv1.max_charge_in_groups;
    w.sum_charge_in_groups = sv1.sum_charge_in_groups;
    w.frames_group_charge = sv1.frames_group_charge;
    w.disturbance_out = (int64_t)sv1.disturbance_out;
    w.charge_disturbed = sv1.charge_disturbed;
    w.disturbance_sites = sv1.disturbance_sites;
    w.disturb_bonded_before = sv1.disturb_bonded_before;
    w.disturb_bonded_immediate = sv1.disturb_bonded_immediate;
    w.disturb_groups_before = sv1.disturb_groups_before;
    w.disturb_groups_immediate = sv1.disturb_groups_immediate;
    uint64_t aa = 0, ab = 0;
    for (size_t i = 0; i < w.count; ++i) {
        const AltSite *s = &w.sites[i];
        if (!s->type) continue;
        aa += alt_atom_a[s->type]; ab += alt_atom_b[s->type];
        uint8_t now = (s->bonds & ALT_BONDS_MASK) ? 1 : 0;
        w.prev_bonded[i] = now; w.first_bonded[i] = now;
    }
    w.initial_atom_a = aa; w.initial_atom_b = ab;
    w.atom_a_disturbed = 0; w.atom_b_disturbed = 0;
    if (!alt_audit(&w, NULL)) { alt_world_free(&w); return false; }
    if (w.sig_hashes) memset(w.sig_hashes, 0, w.sig_cap * sizeof(uint64_t));
    *out = w;
    return true;
}
bool alt_load(AltWorld *out, const char *path) {
    if (!out || !path || !*path) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    AltIO io = {f, UINT64_C(14695981039346656037), true};
    unsigned char magic[8];
    uint32_t version = 0, sc = 0, cc = 0, site_size = 0;
    AltConfig cfg;
    AltCounters counters;
    AltSaveState state;
    memset(&cfg, 0, sizeof cfg);
    memset(&counters, 0, sizeof counters);
    memset(&state, 0, sizeof state);
    if (!io_read(&io, magic, 8) || memcmp(magic, alt_magic, 8) ||
        !io_read(&io, &version, 4) ||
        !io_read(&io, &sc, 4) || !io_read(&io, &cc, 4) ||
        !io_read(&io, &site_size, 4)) {
        fclose(f); return false;
    }
    if (version == 1) {
        if (sc != sizeof(AltConfigV1) || cc != sizeof(AltCountersV1) ||
            site_size != sizeof(AltSite)) {
            fclose(f); return false;
        }
        AltWorld loaded;
        memset(&loaded, 0, sizeof loaded);
        bool ok = alt_load_v1(&loaded, f, &io);
        fclose(f);
        if (!ok) return false;
        *out = loaded;
        return true;
    }
    if (version == 2) {
        if (sc != sizeof(AltConfigV2) || cc != sizeof(AltCountersV2) ||
            site_size != sizeof(AltSite)) {
            fclose(f); return false;
        }
        AltConfigV2 cv2;
        AltCountersV2 kv2;
        if (!io_read(&io, &cv2, sizeof cv2)) { fclose(f); return false; }
        config_from_v2(&cv2, &cfg);
        if (cfg.width < 4 || cfg.width > 512 ||
            cfg.height < 4 || cfg.height > 512) {
            fclose(f); return false;
        }
        AltWorld w;
        if (!alt_world_init(&w, &cfg)) { fclose(f); return false; }
        size_t count = w.count;
        if (!io_read(&io, &kv2, sizeof kv2) ||
            !io_read(&io, &state, sizeof state) ||
            !io_read(&io, w.sites, count * sizeof(AltSite)) ||
            !io_read(&io, w.prev_bonded, count) ||
            !io_read(&io, w.first_bonded, count)) {
            alt_world_free(&w); fclose(f); return false;
        }
        counters_from_v2(&kv2, &w.counters);
        uint64_t expected = io.h;
        uint64_t actual = 0;
        if (!io_read(&io, &actual, 8) || actual != expected) {
            alt_world_free(&w); fclose(f); return false;
        }
        unsigned char extra;
        if (fread(&extra, 1, 1, f) != 0) {
            alt_world_free(&w); fclose(f); return false;
        }
        fclose(f);
        bool ok = true;
        w.tick = state.tick; w.rng = state.rng;
        w.reservoir_initial = state.reservoir_initial;
        w.reservoir = state.reservoir; w.supplied = state.supplied;
        w.sink_out = state.sink_out;
        w.supply_done = state.supply_done; w.sink_done = state.sink_done;
        w.initial_charge = state.initial_charge;
        w.moves = state.moves; w.rotations = state.rotations;
        w.group_moves = state.group_moves;
        w.initial_total = state.initial_total;
        w.groups_sum = state.groups_sum; w.samples = state.samples;
        w.active_frames = state.active_frames;
        w.turnover_sum = state.turnover_sum;
        w.first_bonded_sites = state.first_bonded_sites;
        w.first_still_bonded = state.first_still_bonded;
        w.max_charge_in_groups = state.max_charge_in_groups;
        w.sum_charge_in_groups = state.sum_charge_in_groups;
        w.frames_group_charge = state.frames_group_charge;
        w.initial_atom_a = state.initial_atom_a;
        w.initial_atom_b = state.initial_atom_b;
        w.atom_a_disturbed = state.atom_a_disturbed;
        w.atom_b_disturbed = state.atom_b_disturbed;
        w.disturbance_out = state.disturbance_out;
        w.charge_disturbed = state.charge_disturbed;
        w.disturbance_sites = state.disturbance_sites;
        w.disturb_bonded_before = state.disturb_bonded_before;
        w.disturb_bonded_immediate = state.disturb_bonded_immediate;
        w.disturb_groups_before = state.disturb_groups_before;
        w.disturb_groups_immediate = state.disturb_groups_immediate;
        if (!alt_audit(&w, NULL)) ok = false;
        if (!ok) { alt_world_free(&w); return false; }
        if (w.sig_hashes) memset(w.sig_hashes, 0, w.sig_cap * sizeof(uint64_t));
        *out = w;
        return true;
    }
    if (version == 3) {
        if (sc != sizeof(AltConfigV3) || cc != sizeof(AltCounters) ||
            site_size != sizeof(AltSite)) {
            fclose(f); return false;
        }
        AltConfigV3 cv3;
        if (!io_read(&io, &cv3, sizeof cv3)) { fclose(f); return false; }
        config_from_v3(&cv3, &cfg);
    } else if (version != 4 || sc != sizeof(AltConfig) ||
        cc != sizeof(AltCounters) || site_size != sizeof(AltSite) ||
        !io_read(&io, &cfg, sizeof cfg)) {
        fclose(f); return false;
    }
    if (cfg.width < 4 || cfg.width > 512 || cfg.height < 4 || cfg.height > 512) {
        fclose(f); return false;
    }
    AltWorld w;
    if (!alt_world_init(&w, &cfg)) { fclose(f); return false; }
    size_t count = w.count;
    if (!io_read(&io, &counters, sizeof counters) ||
        !io_read(&io, &state, sizeof state) ||
        !io_read(&io, w.sites, count * sizeof(AltSite)) ||
        !io_read(&io, w.prev_bonded, count) ||
        !io_read(&io, w.first_bonded, count)) {
        alt_world_free(&w); fclose(f); return false;
    }
    uint64_t expected = io.h;
    uint64_t actual = 0;
    if (!io_read(&io, &actual, 8) || actual != expected) {
        alt_world_free(&w); fclose(f); return false;
    }
    /* Reject trailing bytes. */
    unsigned char extra;
    if (fread(&extra, 1, 1, f) != 0) {
        alt_world_free(&w); fclose(f); return false;
    }
    fclose(f);
    w.counters = counters;
    w.tick = state.tick; w.rng = state.rng;
    w.reservoir_initial = state.reservoir_initial;
    w.reservoir = state.reservoir; w.supplied = state.supplied;
    w.sink_out = state.sink_out;
    w.supply_done = state.supply_done; w.sink_done = state.sink_done;
    w.initial_charge = state.initial_charge;
    w.moves = state.moves; w.rotations = state.rotations;
    w.group_moves = state.group_moves;
    w.initial_total = state.initial_total;
    w.groups_sum = state.groups_sum; w.samples = state.samples;
    w.active_frames = state.active_frames; w.turnover_sum = state.turnover_sum;
    w.first_bonded_sites = state.first_bonded_sites;
    w.first_still_bonded = state.first_still_bonded;
    w.max_charge_in_groups = state.max_charge_in_groups;
    w.sum_charge_in_groups = state.sum_charge_in_groups;
    w.frames_group_charge = state.frames_group_charge;
    w.initial_atom_a = state.initial_atom_a;
    w.initial_atom_b = state.initial_atom_b;
    w.atom_a_disturbed = state.atom_a_disturbed;
    w.atom_b_disturbed = state.atom_b_disturbed;
    w.disturbance_out = state.disturbance_out;
    w.charge_disturbed = state.charge_disturbed;
    w.disturbance_sites = state.disturbance_sites;
    w.disturb_bonded_before = state.disturb_bonded_before;
    w.disturb_bonded_immediate = state.disturb_bonded_immediate;
    w.disturb_groups_before = state.disturb_groups_before;
    w.disturb_groups_immediate = state.disturb_groups_immediate;
    if (!alt_audit(&w, NULL)) { alt_world_free(&w); return false; }
    if (w.sig_hashes) memset(w.sig_hashes, 0, w.sig_cap * sizeof(uint64_t));
    *out = w;
    return true;
}
