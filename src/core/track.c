#include "life_track.h"

#include <stdlib.h>
#include <string.h>

static const unsigned track_dirs[4] = {LIFE_N, LIFE_E, LIFE_S, LIFE_W};

static LifeTrackInfo *info_add(LifeTracker *t) {
    if (t->info_count == t->info_cap) {
        size_t cap = t->info_cap ? t->info_cap * 2u : 16u;
        LifeTrackInfo *grown = realloc(t->infos, cap * sizeof *grown);
        if (!grown) return NULL;
        t->infos = grown;
        t->info_cap = cap;
    }
    LifeTrackInfo *info = &t->infos[t->info_count++];
    memset(info, 0, sizeof *info);
    return info;
}

static void comp_free(LifeTrackComp *c) {
    free(c->sites); free(c->types); free(c->bonds); free(c->charges);
    memset(c, 0, sizeof *c);
}

static void log_push(LifeTracker *t, uint64_t tick, uint8_t kind, uint32_t id,
                     uint32_t other, uint32_t from_size, uint32_t to_size,
                     uint32_t site) {
    LifeTrackLog *l = &t->logs[t->log_head];
    l->tick = tick; l->kind = kind; l->id = id; l->other = other;
    l->from_size = from_size; l->to_size = to_size; l->site = site;
    t->log_head = (t->log_head + 1u) % LIFE_TRACK_LOG_MAX;
    if (t->log_count < LIFE_TRACK_LOG_MAX) ++t->log_count;
}

static void sample_push(LifeTracker *t, uint64_t tick, const LifeTrackInfo *info) {
    LifeTrackSample *s = &t->samples[t->sample_head];
    memset(s, 0, sizeof *s);
    s->tick = tick; s->id = info->id; s->size = info->size;
    s->bonds = info->bonds; s->cycles = info->cycles;
    s->charge = info->charge; s->heat = info->heat;
    s->internal = info->internal; s->energy = info->energy;
    s->bond_energy = info->bond_energy;
    for (unsigned k = 0; k < LIFE_TYPE_COUNT; ++k) s->counts[k] = info->counts[k];
    t->sample_head = (t->sample_head + 1u) % LIFE_TRACK_SAMPLE_MAX;
    if (t->sample_count < LIFE_TRACK_SAMPLE_MAX) ++t->sample_count;
}

static void fill_stats(const LifeWorld *w, const uint32_t *sites, size_t n,
                       LifeTrackInfo *out) {
    memset(out->counts, 0, sizeof out->counts);
    out->size = (uint32_t)n;
    out->bonds = 0; out->cycles = 0; out->charge = 0;
    out->heat = 0; out->internal = 0; out->energy = 0; out->bond_energy = 0;
    for (size_t k = 0; k < n; ++k) {
        const LifeSite *s = &w->sites[sites[k]];
        if (s->type < LIFE_TYPE_COUNT) {
            ++out->counts[s->type];
            out->internal += life_types[s->type].internal;
        }
        out->heat += s->heat;
        out->charge += s->charge;
        out->bonds += !!(s->bonds & LIFE_E) + !!(s->bonds & LIFE_S);
    }
    if (w->config.phases & LIFE_BOND_PROPS) {
        for (size_t k = 0; k < n; ++k) {
            const LifeSite *s = &w->sites[sites[k]];
            if (s->type >= LIFE_TYPE_COUNT) continue;
            for (unsigned q = 0; q < 2; ++q) {
                unsigned d = q == 0 ? LIFE_E : LIFE_S;
                if (!(s->bonds & d)) continue;
                size_t j = 0;
                if (life_neighbor(w, sites[k], d, &j))
                    out->bond_energy += life_bond_weight(w, sites[k], j);
            }
        }
    } else {
        out->bond_energy = out->bonds;
    }
    out->cycles = out->bonds + 1u > out->size ? out->bonds + 1u - out->size : 0;
    out->energy = out->internal + out->heat + out->charge + out->bond_energy;
}

/* Build bonded components of the world. Labels are UINT32_MAX for unbonded
   sites and component indices otherwise. Returns count via *out_count. */
static bool build_components(const LifeWorld *w, uint32_t *labels,
                             LifeTrackComp **out_comps, size_t *out_count) {
    size_t n = w->count;
    uint32_t *queue = malloc((n ? n : 1) * sizeof *queue);
    uint32_t *sizes = NULL;
    size_t comp_count = 0;
    LifeTrackComp *comps = NULL;
    if (!queue) return false;
    for (size_t i = 0; i < n; ++i) labels[i] = UINT32_MAX;
    for (size_t i = 0; i < n; ++i) {
        if (labels[i] != UINT32_MAX || !w->sites[i].bonds ||
            !w->sites[i].type) continue;
        if (comp_count % 64u == 0u) {
            uint32_t *ns = realloc(sizes, (comp_count + 64u) * sizeof *ns);
            if (!ns) { free(sizes); free(queue); return false; }
            sizes = ns;
        }
        size_t head = 0, tail = 0;
        queue[tail++] = (uint32_t)i;
        labels[i] = (uint32_t)comp_count;
        while (head < tail) {
            size_t a = queue[head++];
            for (unsigned d = 0; d < 4; ++d) {
                unsigned bit = track_dirs[d];
                if (!(w->sites[a].bonds & bit)) continue;
                size_t b;
                if (life_neighbor(w, a, bit, &b) && labels[b] == UINT32_MAX &&
                    w->sites[b].type) {
                    labels[b] = (uint32_t)comp_count;
                    queue[tail++] = (uint32_t)b;
                }
            }
        }
        sizes[comp_count++] = (uint32_t)tail;
    }
    if (comp_count) {
        comps = calloc(comp_count, sizeof *comps);
        if (!comps) { free(sizes); free(queue); return false; }
        for (size_t c = 0; c < comp_count; ++c) {
            comps[c].id = 0;
            comps[c].size = sizes[c];
            comps[c].sites = malloc(sizes[c] * sizeof *comps[c].sites);
            comps[c].types = malloc(sizes[c]);
            comps[c].bonds = malloc(sizes[c]);
            comps[c].charges = malloc(sizes[c]);
            if (!comps[c].sites || !comps[c].types || !comps[c].bonds ||
                !comps[c].charges) {
                for (size_t k = 0; k <= c; ++k) comp_free(&comps[k]);
                free(comps); free(sizes); free(queue);
                return false;
            }
        }
    }
    size_t *fill = calloc(comp_count ? comp_count : 1, sizeof *fill);
    if (!fill) {
        for (size_t c = 0; c < comp_count; ++c) comp_free(&comps[c]);
        free(comps); free(sizes); free(queue); return false;
    }
    for (size_t i = 0; i < n; ++i) {
        uint32_t c = labels[i];
        if (c == UINT32_MAX) continue;
        size_t k = fill[c]++;
        comps[c].sites[k] = (uint32_t)i;
        comps[c].types[k] = w->sites[i].type;
        comps[c].bonds[k] = w->sites[i].bonds;
        comps[c].charges[k] = w->sites[i].charge;
    }
    free(fill); free(sizes); free(queue);
    *out_comps = comps;
    *out_count = comp_count;
    return true;
}

void life_tracker_init(LifeTracker *tracker) {
    if (tracker) memset(tracker, 0, sizeof *tracker);
}

void life_tracker_free(LifeTracker *tracker) {
    if (!tracker) return;
    for (size_t c = 0; c < tracker->prev_count; ++c) comp_free(&tracker->prev[c]);
    free(tracker->prev);
    free(tracker->prev_focus_site);
    free(tracker->infos);
    memset(tracker, 0, sizeof *tracker);
}

static void tracker_reset(LifeTracker *t) {
    for (size_t c = 0; c < t->prev_count; ++c) comp_free(&t->prev[c]);
    free(t->prev); free(t->prev_focus_site); free(t->infos);
    size_t world_count = t->world_count;
    memset(t, 0, sizeof *t);
    t->world_count = world_count;
}

static LifeTrackInfo *info_by_id(LifeTracker *t, uint32_t id) {
    for (size_t k = 0; k < t->info_count; ++k)
        if (t->infos[k].id == id) return &t->infos[k];
    return NULL;
}

bool life_tracker_begin(LifeTracker *t, const LifeWorld *w, size_t site) {
    if (!t || !w || site >= w->count || !w->sites[site].bonds) return false;
    tracker_reset(t);
    t->world_count = w->count;
    t->last_tick = w->history.tick;
    uint32_t *labels = malloc((w->count ? w->count : 1) * sizeof *labels);
    if (!labels) return false;
    LifeTrackComp *comps = NULL;
    size_t comp_count = 0;
    if (!build_components(w, labels, &comps, &comp_count)) {
        free(labels); return false;
    }
    size_t found = SIZE_MAX;
    for (size_t c = 0; c < comp_count; ++c) {
        for (size_t k = 0; k < comps[c].size; ++k)
            if (comps[c].sites[k] == site) { found = c; break; }
        if (found != SIZE_MAX) break;
    }
    if (found == SIZE_MAX) {
        for (size_t c = 0; c < comp_count; ++c) comp_free(&comps[c]);
        free(comps); free(labels); return false;
    }
    LifeTrackInfo *info = info_add(t);
    if (!info) {
        for (size_t c = 0; c < comp_count; ++c) comp_free(&comps[c]);
        free(comps); free(labels); return false;
    }
    t->next_id = 1;
    info->id = 1; info->root_id = 1; info->parent_id = 0;
    info->birth_tick = (uint32_t)w->history.tick;
    info->active = true; info->focal = true; info->family = true;
    fill_stats(w, comps[found].sites, comps[found].size, info);
    comps[found].id = 1;
    t->prev = malloc(sizeof *t->prev);
    if (!t->prev) { free(labels); life_tracker_free(t); return false; }
    t->prev[0] = comps[found];
    t->prev_count = 1;
    memset(&comps[found], 0, sizeof comps[found]);
    for (size_t c = 0; c < comp_count; ++c) comp_free(&comps[c]);
    free(comps);
    t->prev_focus_site = calloc(w->count ? w->count : 1, 1);
    if (!t->prev_focus_site) { free(labels); life_tracker_free(t); return false; }
    for (size_t k = 0; k < t->prev[0].size; ++k)
        t->prev_focus_site[t->prev[0].sites[k]] = 1;
    free(labels);
    t->active = true; t->has_focus = true;
    t->last_active_tick = w->history.tick;
    t->primary_id = 1; t->root_id = 1;
    t->next_id = 2;
    log_push(t, w->history.tick, LIFE_TRACK_START, 1, 0, 0, info->size, (uint32_t)site);
    sample_push(t, w->history.tick, info);
    return true;
}

typedef struct {
    uint32_t size, bonds;
    uint32_t counts[LIFE_TYPE_COUNT];
} TrackSig;

static TrackSig comp_sig_prev(const LifeTrackComp *pc) {
    TrackSig sig;
    memset(&sig, 0, sizeof sig);
    sig.size = (uint32_t)pc->size;
    for (size_t k = 0; k < pc->size; ++k) {
        if (pc->types[k] < LIFE_TYPE_COUNT) ++sig.counts[pc->types[k]];
        sig.bonds += !!(pc->bonds[k] & LIFE_E) + !!(pc->bonds[k] & LIFE_S);
    }
    return sig;
}
static TrackSig comp_sig_cur(const LifeWorld *w, const LifeTrackComp *cc) {
    TrackSig sig;
    memset(&sig, 0, sizeof sig);
    sig.size = (uint32_t)cc->size;
    for (size_t k = 0; k < cc->size; ++k) {
        const LifeSite *s = &w->sites[cc->sites[k]];
        if (s->type < LIFE_TYPE_COUNT) ++sig.counts[s->type];
        sig.bonds += !!(s->bonds & LIFE_E) + !!(s->bonds & LIFE_S);
    }
    return sig;
}
static bool sig_equal(const TrackSig *a, const TrackSig *b) {
    if (a->size != b->size || a->bonds != b->bonds) return false;
    for (unsigned k = 0; k < LIFE_TYPE_COUNT; ++k)
        if (a->counts[k] != b->counts[k]) return false;
    return true;
}
static uint64_t sig_hash(const TrackSig *s) {
    uint64_t h = UINT64_C(14695981039346656037);
    h = (h ^ s->size) * UINT64_C(1099511628211);
    h = (h ^ s->bonds) * UINT64_C(1099511628211);
    for (unsigned k = 0; k < LIFE_TYPE_COUNT; ++k)
        h = (h ^ s->counts[k]) * UINT64_C(1099511628211);
    return h;
}
typedef struct {
    bool used;
    TrackSig sig;
    size_t prev_first, cur_first;
    uint32_t prev_n, cur_n;
} SigBucket;
static SigBucket *sig_bucket(SigBucket *table, size_t mask, const TrackSig *sig) {
    size_t pos = (size_t)sig_hash(sig) & mask;
    for (;;) {
        if (!table[pos].used) {
            table[pos].used = true;
            table[pos].sig = *sig;
            table[pos].prev_first = SIZE_MAX;
            table[pos].cur_first = SIZE_MAX;
            return &table[pos];
        }
        if (sig_equal(&table[pos].sig, sig)) return &table[pos];
        pos = (pos + 1u) & mask;
    }
}

bool life_tracker_advance(LifeTracker *t, const LifeWorld *w) {
    if (!t || !w || !t->active) return false;
    if (w->history.tick == t->last_tick) return true;
    t->last_tick = w->history.tick;
    uint32_t *labels = malloc((w->count ? w->count : 1) * sizeof *labels);
    if (!labels) return false;
    LifeTrackComp *cur = NULL;
    size_t cur_count = 0;
    if (!build_components(w, labels, &cur, &cur_count)) {
        free(labels); return false;
    }
    size_t *cur_primary = malloc((cur_count ? cur_count : 1) * sizeof *cur_primary);
    size_t *prev_primary = malloc((t->prev_count ? t->prev_count : 1) * sizeof *prev_primary);
    uint32_t *cur_best_overlap = calloc(cur_count ? cur_count : 1, sizeof *cur_best_overlap);
    uint32_t *prev_best_overlap = calloc(t->prev_count ? t->prev_count : 1, sizeof *prev_best_overlap);
    uint32_t *counts = calloc(cur_count ? cur_count : 1, sizeof *counts);
    size_t *touched = malloc((cur_count ? cur_count : 1) * sizeof *touched);
    if (!cur_primary || !prev_primary || !cur_best_overlap || !prev_best_overlap ||
        !counts || !touched) {
        free(labels); free(cur_primary); free(prev_primary);
        free(cur_best_overlap); free(prev_best_overlap); free(counts); free(touched);
        for (size_t c = 0; c < cur_count; ++c) comp_free(&cur[c]);
        free(cur); return false;
    }
    for (size_t c = 0; c < cur_count; ++c) cur_primary[c] = SIZE_MAX;
    for (size_t p = 0; p < t->prev_count; ++p) prev_primary[p] = SIZE_MAX;
    /* Linear overlap accounting: each previous site is visited once and a
       per-current counter with a touched list avoids a full zeroed matrix.
       This replaces the previous quadratic per-component recount. */
    for (size_t p = 0; p < t->prev_count; ++p) {
        if (!t->prev[p].id) continue;
        size_t ntouched = 0;
        for (size_t k = 0; k < t->prev[p].size; ++k) {
            uint32_t c = labels[t->prev[p].sites[k]];
            if (c == UINT32_MAX) continue;
            if (counts[c] == 0) touched[ntouched++] = c;
            ++counts[c];
        }
        for (size_t k = 0; k < ntouched; ++k) {
            size_t c = touched[k];
            uint32_t count = counts[c];
            counts[c] = 0;
            if (count > prev_best_overlap[p] ||
                (count == prev_best_overlap[p] && prev_primary[p] != SIZE_MAX &&
                 c < prev_primary[p])) {
                prev_best_overlap[p] = count;
                prev_primary[p] = c;
            }
            if (count > cur_best_overlap[c] ||
                (count == cur_best_overlap[c] && cur_primary[c] != SIZE_MAX &&
                 t->prev[p].id < t->prev[cur_primary[c]].id)) {
                cur_best_overlap[c] = count;
                cur_primary[c] = p;
            }
        }
    }
    size_t *prev_to_cur = malloc((t->prev_count ? t->prev_count : 1) * sizeof *prev_to_cur);
    size_t *cur_main_prev = malloc((cur_count ? cur_count : 1) * sizeof *cur_main_prev);
    uint32_t *cur_main_ov = calloc(cur_count ? cur_count : 1, sizeof *cur_main_ov);
    uint32_t *cur_id = calloc(cur_count ? cur_count : 1, sizeof *cur_id);
    bool *prev_alive = calloc(t->prev_count ? t->prev_count : 1, 1);
    if (!prev_to_cur || !cur_main_prev || !cur_main_ov || !cur_id || !prev_alive) {
        free(labels); free(cur_primary); free(prev_primary);
        free(cur_best_overlap); free(prev_best_overlap); free(counts); free(touched);
        free(prev_to_cur); free(cur_main_prev); free(cur_main_ov); free(cur_id);
        free(prev_alive);
        for (size_t c = 0; c < cur_count; ++c) comp_free(&cur[c]);
        free(cur); return false;
    }
    for (size_t p = 0; p < t->prev_count; ++p) {
        prev_to_cur[p] = prev_primary[p];
        prev_alive[p] = true;
    }
    for (size_t c = 0; c < cur_count; ++c) cur_main_prev[c] = SIZE_MAX;
    for (size_t p = 0; p < t->prev_count; ++p) {
        size_t c = prev_to_cur[p];
        if (c == SIZE_MAX) continue;
        uint32_t ov = prev_best_overlap[p];
        if (ov > cur_main_ov[c] ||
            (ov == cur_main_ov[c] && cur_main_prev[c] != SIZE_MAX &&
             t->prev[p].id < t->prev[cur_main_prev[c]].id)) {
            cur_main_ov[c] = ov;
            cur_main_prev[c] = p;
        }
    }
    /* Assign identities to current components. */
    for (size_t c = 0; c < cur_count; ++c) {
        if (cur_best_overlap[c] == 0) continue;
        if (cur_main_prev[c] != SIZE_MAX) {
            size_t p = cur_main_prev[c];
            for (size_t q = 0; q < t->prev_count; ++q) {
                if (q == p || prev_to_cur[q] != c || !prev_alive[q]) continue;
                uint32_t oid = t->prev[q].id;
                LifeTrackInfo *oi = info_by_id(t, oid);
                if (oi) { oi->active = false; oi->end_tick = (uint32_t)w->history.tick; }
                prev_alive[q] = false;
                ++t->merges_total;
                LifeTrackInfo *si = info_by_id(t, t->prev[p].id);
                if (si) ++si->merges;
                log_push(t, w->history.tick, LIFE_TRACK_MERGE, t->prev[p].id,
                         oid, (uint32_t)t->prev[q].size, 0,
                         cur[c].size ? cur[c].sites[0] : 0);
            }
            cur_id[c] = t->prev[p].id;
            LifeTrackInfo *old = info_by_id(t, cur_id[c]);
            if (old) {
                LifeTrackInfo before = *old;
                fill_stats(w, cur[c].sites, cur[c].size, old);
                old->active = true; old->end_tick = 0;
                if (old->size > before.size)
                    log_push(t, w->history.tick, LIFE_TRACK_GROW, old->id, 0,
                             before.size, old->size, cur[c].sites[0]);
                else if (old->size < before.size)
                    log_push(t, w->history.tick, LIFE_TRACK_SHRINK, old->id, 0,
                             before.size, old->size, cur[c].sites[0]);
                bool comp_changed = old->size == before.size;
                if (comp_changed) {
                    for (unsigned k = 0; k < LIFE_TYPE_COUNT; ++k)
                        if (old->counts[k] != before.counts[k]) comp_changed = false;
                }
                if (before.active && comp_changed)
                    log_push(t, w->history.tick, LIFE_TRACK_CHANGE, old->id, 0,
                             before.size, old->size, cur[c].sites[0]);
            }
        } else {
            /* Secondary fragment of a split: new child identity. */
            size_t p = cur_primary[c];
            uint32_t pid = p != SIZE_MAX ? t->prev[p].id : 0;
            LifeTrackInfo *info = info_add(t);
            if (info) {
                info->id = t->next_id++;
                LifeTrackInfo *parent = info_by_id(t, pid);
                info->root_id = parent ? parent->root_id : pid;
                info->parent_id = pid;
                info->birth_tick = (uint32_t)w->history.tick;
                info->active = true; info->focal = parent ? parent->focal : false;
                info->family = parent ? parent->family : false;
                fill_stats(w, cur[c].sites, cur[c].size, info);
                if (parent) ++parent->splits;
                ++t->splits_total;
                cur_id[c] = info->id;
                log_push(t, w->history.tick, LIFE_TRACK_SPLIT, info->id, pid,
                         parent ? parent->size : 0, info->size,
                         cur[c].size ? cur[c].sites[0] : 0);
            }
        }
        if (cur_id[c]) cur[c].id = cur_id[c];
    }
    /* Rigid-movement heuristic for unmatched previous/current components.
       Signatures are bucketed once (average linear cost) instead of scanning
       all previous components for every current component. */
    bool *prev_matched = calloc(t->prev_count ? t->prev_count : 1, 1);
    if (!prev_matched) {
        free(labels); free(cur_primary); free(prev_primary);
        free(cur_best_overlap); free(prev_best_overlap); free(counts); free(touched);
        free(prev_to_cur); free(cur_main_prev); free(cur_main_ov); free(cur_id);
        free(prev_alive);
        for (size_t c = 0; c < cur_count; ++c) comp_free(&cur[c]);
        free(cur); return false;
    }
    for (size_t p = 0; p < t->prev_count; ++p) prev_matched[p] = prev_to_cur[p] != SIZE_MAX;
    size_t table_size = 16;
    while (table_size < 2u * (t->prev_count + cur_count + 1u)) table_size <<= 1u;
    SigBucket *table = calloc(table_size, sizeof *table);
    if (!table) {
        free(prev_matched); free(labels); free(cur_primary); free(prev_primary);
        free(cur_best_overlap); free(prev_best_overlap); free(counts); free(touched);
        free(prev_to_cur); free(cur_main_prev); free(cur_main_ov); free(cur_id);
        free(prev_alive);
        for (size_t c = 0; c < cur_count; ++c) comp_free(&cur[c]);
        free(cur); return false;
    }
    size_t mask = table_size - 1u;
    for (size_t p = 0; p < t->prev_count; ++p) {
        if (prev_matched[p] || !t->prev[p].id) continue;
        TrackSig sig = comp_sig_prev(&t->prev[p]);
        SigBucket *b = sig_bucket(table, mask, &sig);
        ++b->prev_n;
        if (b->prev_first == SIZE_MAX) b->prev_first = p;
    }
    for (size_t c = 0; c < cur_count; ++c) {
        if (cur_id[c]) continue;
        TrackSig sig = comp_sig_cur(w, &cur[c]);
        SigBucket *b = sig_bucket(table, mask, &sig);
        ++b->cur_n;
        if (b->cur_first == SIZE_MAX) b->cur_first = c;
    }
    /* Collect unique one-to-one signature matches, ordered by previous id. */
    size_t nmatch = 0;
    for (size_t k = 0; k < table_size; ++k) {
        SigBucket *b = &table[k];
        if (b->used && b->prev_n == 1u && b->cur_n == 1u &&
            b->prev_first != SIZE_MAX && b->cur_first != SIZE_MAX)
            ++nmatch;
    }
    if (nmatch) {
        size_t (*matches)[2] = malloc(nmatch * sizeof *matches);
        if (matches) {
            size_t m = 0;
            for (size_t k = 0; k < table_size; ++k) {
                SigBucket *b = &table[k];
                if (b->used && b->prev_n == 1u && b->cur_n == 1u &&
                    b->prev_first != SIZE_MAX && b->cur_first != SIZE_MAX) {
                    matches[m][0] = b->prev_first;
                    matches[m][1] = b->cur_first;
                    ++m;
                }
            }
            /* Insertion sort by previous id (nmatch is usually tiny). */
            for (size_t a = 1; a < m; ++a) {
                size_t pa = matches[a][0], ca = matches[a][1];
                size_t b = a;
                while (b > 0 && t->prev[matches[b - 1][0]].id > t->prev[pa].id) {
                    matches[b][0] = matches[b - 1][0];
                    matches[b][1] = matches[b - 1][1];
                    --b;
                }
                matches[b][0] = pa; matches[b][1] = ca;
            }
            for (size_t a = 0; a < m; ++a) {
                size_t p = matches[a][0], c = matches[a][1];
                cur[c].id = t->prev[p].id;
                cur_id[c] = t->prev[p].id;
                prev_matched[p] = true;
                LifeTrackInfo *info = info_by_id(t, t->prev[p].id);
                if (info) {
                    fill_stats(w, cur[c].sites, cur[c].size, info);
                    info->active = true; info->end_tick = 0;
                    ++info->moves;
                    ++t->moves_total;
                }
                log_push(t, w->history.tick, LIFE_TRACK_MOVE, t->prev[p].id, 0,
                         (uint32_t)t->prev[p].size, (uint32_t)cur[c].size,
                         cur[c].size ? cur[c].sites[0] : 0);
            }
            free(matches);
        }
    }
    free(table);
    /* Unmatched previous components are lost. */
    for (size_t p = 0; p < t->prev_count; ++p) {
        if (prev_matched[p] || !t->prev[p].id) continue;
        LifeTrackInfo *info = info_by_id(t, t->prev[p].id);
        if (info && info->active) {
            info->active = false; info->end_tick = (uint32_t)w->history.tick;
            ++t->losses_total;
            log_push(t, w->history.tick, LIFE_TRACK_LOST, info->id, 0,
                     info->size, 0, 0);
        }
        prev_alive[p] = false;
    }
    /* Release previous component storage and keep only current components
       that belong to the tracked family. */
    for (size_t p = 0; p < t->prev_count; ++p) comp_free(&t->prev[p]);
    free(t->prev);
    size_t keep = 0;
    for (size_t c = 0; c < cur_count; ++c)
        if (cur_id[c]) ++keep;
    t->prev = keep ? calloc(keep, sizeof *t->prev) : NULL;
    t->prev_count = 0;
    if (keep && !t->prev) {
        for (size_t c = 0; c < cur_count; ++c) comp_free(&cur[c]);
        free(cur); free(labels); free(cur_primary); free(prev_primary);
        free(cur_best_overlap); free(prev_best_overlap); free(counts); free(touched);
        free(prev_to_cur); free(cur_main_prev); free(cur_main_ov); free(cur_id);
        free(prev_alive); free(prev_matched);
        return false;
    }
    memset(t->prev_focus_site, 0, w->count ? w->count : 1);
    for (size_t c = 0; c < cur_count; ++c) {
        if (cur_id[c]) {
            cur[c].id = cur_id[c];
            t->prev[t->prev_count++] = cur[c];
            memset(&cur[c], 0, sizeof cur[c]);
            for (size_t k = 0; k < t->prev[t->prev_count - 1].size; ++k)
                t->prev_focus_site[t->prev[t->prev_count - 1].sites[k]] = 1;
        } else {
            comp_free(&cur[c]);
        }
    }
    free(cur);
    free(cur_primary); free(prev_primary); free(cur_best_overlap);
    free(prev_best_overlap); free(counts); free(touched);
    free(prev_to_cur); free(cur_main_prev); free(cur_main_ov);
    free(cur_id); free(prev_alive); free(prev_matched);
    free(labels);
    /* Keep primary_id on an active family component. */
    LifeTrackInfo *prim = info_by_id(t, t->primary_id);
    if (!prim || !prim->active) {
        LifeTrackInfo *best = NULL;
        for (size_t k = 0; k < t->info_count; ++k) {
            LifeTrackInfo *info = &t->infos[k];
            if (!info->active || info->root_id != t->root_id) continue;
            if (!best || (info->size > best->size) ||
                (info->size == best->size && info->id < best->id))
                best = info;
        }
        t->primary_id = best ? best->id : 0;
    }
    prim = info_by_id(t, t->primary_id);
    if (prim && prim->active) sample_push(t, w->history.tick, prim);
    bool any_active = false;
    for (size_t k = 0; k < t->info_count; ++k)
        if (t->infos[k].active) any_active = true;
    if (any_active) t->last_active_tick = w->history.tick;
    t->active = any_active && t->has_focus;
    return true;
}

const LifeTrackInfo *life_tracker_current(const LifeTracker *t) {
    if (!t) return NULL;
    if (t->primary_id) {
        const LifeTrackInfo *info = life_tracker_info(t, t->primary_id);
        if (info && info->active) return info;
    }
    for (size_t k = 0; k < t->info_count; ++k)
        if (t->infos[k].active && t->infos[k].family) return &t->infos[k];
    return NULL;
}

const LifeTrackInfo *life_tracker_info(const LifeTracker *t, uint32_t id) {
    if (!t) return NULL;
    for (size_t k = 0; k < t->info_count; ++k)
        if (t->infos[k].id == id) return &t->infos[k];
    return NULL;
}

const LifeTrackInfo *life_tracker_at_site(const LifeTracker *t, size_t site) {
    if (!t) return NULL;
    for (size_t c = 0; c < t->prev_count; ++c) {
        for (size_t k = 0; k < t->prev[c].size; ++k) {
            if (t->prev[c].sites[k] == site)
                return life_tracker_info(t, t->prev[c].id);
        }
    }
    return NULL;
}

bool life_tracker_primary_site(const LifeTracker *t, size_t *site) {
    if (!t || !site) return false;
    uint32_t want = 0;
    if (t->primary_id) {
        const LifeTrackInfo *info = life_tracker_info(t, t->primary_id);
        if (info && info->active) want = t->primary_id;
    }
    if (!want) {
        for (size_t k = 0; k < t->info_count; ++k)
            if (t->infos[k].active && t->infos[k].family) { want = t->infos[k].id; break; }
    }
    if (!want) return false;
    for (size_t c = 0; c < t->prev_count; ++c) {
        if (t->prev[c].id != want || t->prev[c].size == 0) continue;
        *site = t->prev[c].sites[0];
        return true;
    }
    return false;
}

size_t life_tracker_log_recent(const LifeTracker *t, LifeTrackLog *out, size_t max) {
    if (!t || !out || !max) return 0;
    size_t n = t->log_count < max ? t->log_count : max;
    uint32_t start = (t->log_head + LIFE_TRACK_LOG_MAX - (uint32_t)n) % LIFE_TRACK_LOG_MAX;
    for (size_t k = 0; k < n; ++k) out[k] = t->logs[(start + k) % LIFE_TRACK_LOG_MAX];
    return n;
}

size_t life_tracker_samples(const LifeTracker *t, LifeTrackSample *out, size_t max) {
    if (!t || !out || !max) return 0;
    size_t n = t->sample_count < max ? t->sample_count : max;
    uint32_t start = (t->sample_head + LIFE_TRACK_SAMPLE_MAX - (uint32_t)n) % LIFE_TRACK_SAMPLE_MAX;
    for (size_t k = 0; k < n; ++k) out[k] = t->samples[(start + k) % LIFE_TRACK_SAMPLE_MAX];
    return n;
}
