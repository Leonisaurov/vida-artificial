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
    uint64_t disturbance_out, charge_disturbed, disturbance_sites;
    int32_t disturb_bonded_before, disturb_bonded_immediate,
            disturb_groups_before, disturb_groups_immediate;
} AltSaveState;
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
    uint32_t version = 1;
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
    uint64_t check = io.h;
    io_write(&io, &check, 8);
    if (fclose(f) != 0) io.ok = false;
    if (io.ok && rename(tmp, path) != 0) io.ok = false;
    if (!io.ok) (void)remove(tmp);
    free(tmp);
    return io.ok;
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
        !io_read(&io, &version, 4) || version != 1 ||
        !io_read(&io, &sc, 4) || sc != sizeof(AltConfig) ||
        !io_read(&io, &cc, 4) || cc != sizeof(AltCounters) ||
        !io_read(&io, &site_size, 4) || site_size != sizeof(AltSite) ||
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
        !io_read(&io, w.sites, count * sizeof(AltSite))) {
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
    w.disturbance_out = state.disturbance_out;
    w.charge_disturbed = state.charge_disturbed;
    w.disturbance_sites = state.disturbance_sites;
    w.disturb_bonded_before = state.disturb_bonded_before;
    w.disturb_bonded_immediate = state.disturb_bonded_immediate;
    w.disturb_groups_before = state.disturb_groups_before;
    w.disturb_groups_immediate = state.disturb_groups_immediate;
    if (!alt_audit(&w, NULL)) { alt_world_free(&w); return false; }
    for (size_t i = 0; i < w.count; ++i) {
        uint8_t now = w.sites[i].type && w.sites[i].bonds ? 1 : 0;
        w.prev_bonded[i] = now;
        w.first_bonded[i] = now;
    }
    if (w.sig_hashes) memset(w.sig_hashes, 0, w.sig_cap * sizeof(uint64_t));
    *out = w;
    return true;
}
