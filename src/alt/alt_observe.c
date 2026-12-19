#include "alt.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    AltStructDesc d;
    uint32_t *cells;
    uint8_t *types; /* snapshot attributes, independent of later states */
    uint8_t *masks;
    uint32_t track_id;      /* phase 21: temporal identity within observer */
    uint64_t birth_update;  /* observer update index when first seen */
} ObsComp;
typedef struct {
    ObsComp *v;
    int n, cap;
} CompList;

/* Phase-21 historical structure class: one snapshot representative per
   distinct (size, signature) seen at any point in the run.  Used to detect
   relations between structures that arise after the initial snapshot. */
typedef struct {
    AltStructDesc d;
    uint32_t *cells;
    uint8_t *types;
    uint8_t *masks;
    uint64_t first_update, last_update, sightings;
    uint32_t last_track_id;
} HistClass;

struct AltObserver {
    uint64_t updates;
    int first_w, first_h;
    int init_n, prev_n;
    ObsComp *initial;
    ObsComp *prev;
    int *init_owner; /* per-cell owner index of initial snapshot (-1 none) */
    int *prev_owner;
    int *cur_owner;
    size_t owner_cap;
    AltObserverSummary sum;
    /* Phase-21 cumulative temporal tracking. */
    uint32_t next_track_id;
    uint64_t track_created, track_ended;
    uint64_t track_preserved, track_moved, track_rotated;
    uint64_t track_grew, track_shrank;
    uint64_t track_fragmented, track_merged, track_reconfigured;
    uint64_t track_cells_added, track_cells_removed;
    uint64_t track_new_related, track_new_related_later,
             track_new_independent;
    uint64_t track_age_sum, track_age_count, track_max_age;
    uint64_t track_prev_related;
    /* History of classes (post-initial structures included). */
    HistClass *hist;
    int hist_n, hist_cap;
    /* Optional observational particle identifiers. */
    bool particle_ids;
    uint32_t *pid;          /* per-cell particle id, 0 = none */
    uint32_t *pid_prev;     /* previous snapshot ids for provenance */
    uint32_t next_pid;
    uint64_t pid_assigned, pid_carried, pid_moved;
    uint64_t prov_inherited, prov_new;
    /* Cost counters. */
    uint64_t sig_comparisons, geom_comparisons;
    /* Per-update enclosed region count. */
    uint64_t enclosed_regions;
    /* Phase-22 change tracking: skip extraction when structure is unchanged. */
    uint64_t last_struct_hash;
    bool has_last_struct;
    uint64_t skipped_updates;
};

static void comp_free(ObsComp *c) {
    free(c->cells); free(c->types); free(c->masks);
    c->cells = NULL; c->types = NULL; c->masks = NULL;
    c->d.size = 0;
}
static void list_free(CompList *l) {
    for (int i = 0; i < l->n; ++i) comp_free(&l->v[i]);
    free(l->v);
    l->v = NULL; l->n = l->cap = 0;
}
static bool list_push(CompList *l, const ObsComp *c) {
    if (l->n == l->cap) {
        int nc = l->cap ? l->cap * 2 : 16;
        ObsComp *nv = realloc(l->v, (size_t)nc * sizeof *nv);
        if (!nv) return false;
        l->v = nv; l->cap = nc;
    }
    l->v[l->n++] = *c;
    return true;
}
static bool list_copy(const CompList *src, int *dst_n, ObsComp **dst) {
    *dst_n = src->n;
    *dst = NULL;
    if (!src->n) return true;
    ObsComp *v = calloc((size_t)src->n, sizeof *v);
    if (!v) return false;
    for (int i = 0; i < src->n; ++i) {
        int sz = src->v[i].d.size;
        v[i].d = src->v[i].d;
        v[i].track_id = src->v[i].track_id;
        v[i].birth_update = src->v[i].birth_update;
        v[i].cells = malloc((size_t)sz * sizeof(uint32_t));
        v[i].types = malloc((size_t)sz);
        v[i].masks = malloc((size_t)sz);
        if (!v[i].cells || !v[i].types || !v[i].masks) {
            for (int k = 0; k <= i; ++k) {
                free(v[k].cells); free(v[k].types); free(v[k].masks);
            }
            free(v);
            return false;
        }
        memcpy(v[i].cells, src->v[i].cells, (size_t)sz * sizeof(uint32_t));
        memcpy(v[i].types, src->v[i].types, (size_t)sz);
        memcpy(v[i].masks, src->v[i].masks, (size_t)sz);
    }
    *dst = v;
    return true;
}
static void comps_free(ObsComp *v, int n) {
    if (!v) return;
    for (int i = 0; i < n; ++i) {
        free(v[i].cells); free(v[i].types); free(v[i].masks);
    }
    free(v);
}
static void hist_free(HistClass *h, int n) {
    if (!h) return;
    for (int i = 0; i < n; ++i) {
        free(h[i].cells); free(h[i].types); free(h[i].masks);
    }
}

/* Extract bonded components read-only.  Uses only local allocations. */
static bool extract_components(const AltWorld *w, CompList *out) {
    memset(out, 0, sizeof *out);
    size_t count = w->count;
    uint8_t *seen = calloc(count, 1);
    uint32_t *queue = malloc(count * sizeof(uint32_t));
    int32_t *cbuf = malloc(count * sizeof(int32_t));
    if (!seen || !queue || !cbuf) {
        free(seen); free(queue); free(cbuf);
        return false;
    }
    static const int8_t DX[4] = {0, 1, 0, -1};
    static const int8_t DY[4] = {-1, 0, 1, 0};
    bool ok = true;
    for (size_t start = 0; start < count && ok; ++start) {
        const AltSite *s0 = &w->sites[start];
        if (!s0->type || !(s0->bonds & ALT_BONDS_MASK) || seen[start])
            continue;
        uint32_t head = 0, tail = 0;
        queue[tail++] = (uint32_t)start;
        seen[start] = 1;
        ObsComp c;
        memset(&c, 0, sizeof c);
        c.d.anchor = (uint32_t)start;
        while (head < tail) {
            uint32_t u = queue[head++];
            const AltSite *s = &w->sites[u];
            c.d.size++;
            if (s->type < ALT_TYPE_COUNT) c.d.counts[s->type]++;
            int dg = (int)alt_site_degree(s->bonds);
            if (dg > c.d.max_degree) c.d.max_degree = dg;
            c.d.edges += dg;
            int ux = (int)(u % (uint32_t)w->width);
            int uy = (int)(u / (uint32_t)w->width);
            for (int d = 0; d < 4; ++d) {
                if (!(s->bonds & (1u << d))) continue;
                int vx = ux + DX[d], vy = uy + DY[d];
                if (vx < 0 || vy < 0 || vx >= w->width || vy >= w->height)
                    continue;
                uint32_t v = (uint32_t)((size_t)vy * (size_t)w->width +
                                        (size_t)vx);
                if (!seen[v]) { seen[v] = 1; queue[tail++] = v; }
            }
        }
        c.d.edges /= 2;
        c.d.cycles = c.d.edges - c.d.size + 1;
        if (c.d.cycles < 0) c.d.cycles = 0;
        c.d.branched = c.d.max_degree >= 3 ? 1 : 0;
        int sz = c.d.size;
        c.cells = malloc((size_t)sz * sizeof(uint32_t));
        c.types = malloc((size_t)sz);
        c.masks = malloc((size_t)sz);
        if (!c.cells || !c.types || !c.masks) { comp_free(&c); ok = false; break; }
        for (int j = 0; j < sz; ++j) {
            const AltSite *s = &w->sites[queue[j]];
            c.cells[j] = queue[j];
            c.types[j] = s->type;
            c.masks[j] = (uint8_t)(s->bonds & ALT_BONDS_MASK);
        }
        c.d.sig = alt_canonical_sig(w, c.cells, sz, cbuf, count);
        if (!c.d.sig) c.d.sig = 1;
        if (!list_push(out, &c)) { comp_free(&c); ok = false; break; }
    }
    free(seen); free(queue); free(cbuf);
    if (!ok) list_free(out);
    return ok;
}

int alt_observe_components(const AltWorld *w, AltStructDesc *out, int cap) {
    if (!w || !out || cap <= 0) return 0;
    CompList l;
    if (!extract_components(w, &l)) return 0;
    int n = l.n < cap ? l.n : cap;
    for (int i = 0; i < n; ++i) out[i] = l.v[i].d;
    list_free(&l);
    return n;
}
bool alt_struct_equivalent(const AltStructDesc *a, const AltStructDesc *b) {
    if (!a || !b) return false;
    if (a->size != b->size || a->sig != b->sig) return false;
    for (int t = 0; t < ALT_TYPE_COUNT; ++t)
        if (a->counts[t] != b->counts[t]) return false;
    return true;
}
double alt_composition_similarity(const AltStructDesc *a,
                                  const AltStructDesc *b) {
    if (!a || !b) return 0.0;
    int ta = 0, tb = 0, l1 = 0;
    for (int t = 0; t < ALT_TYPE_COUNT; ++t) {
        ta += (int)a->counts[t];
        tb += (int)b->counts[t];
        int d = (int)a->counts[t] - (int)b->counts[t];
        l1 += d < 0 ? -d : d;
    }
    if (ta + tb == 0) return 0.0;
    double s = 1.0 - (double)l1 / (double)(ta + tb);
    return s < 0.0 ? 0.0 : s > 1.0 ? 1.0 : s;
}

typedef struct { int64_t key; uint8_t type; uint8_t mask; } ObsKey;
static uint8_t rotate_mask(uint8_t mask, int rot) {
    uint8_t out = 0;
    for (int d = 0; d < 4; ++d)
        if (mask & (1u << d)) out |= (uint8_t)(1u << ((d + rot) & 3));
    return out;
}
/* Partial similarity using components already extracted.  Small fixed-size
   stack buffers avoid per-comparison allocation; candidate translations are
   pruned by type and rotated bond mask (phase-21 observer cost fix). */
#define OBS_PARTIAL_MAX 48
static void isort_key(ObsKey *v, int n) {
    for (int i = 1; i < n; ++i) {
        ObsKey k = v[i];
        int j = i - 1;
        while (j >= 0 && (v[j].key > k.key ||
               (v[j].key == k.key && (v[j].type > k.type ||
                (v[j].type == k.type && v[j].mask > k.mask))))) {
            v[j + 1] = v[j]; j--;
        }
        v[j + 1] = k;
    }
}
static double partial_lists(const AltWorld *w, const ObsComp *A,
                            const ObsComp *B) {
    if (!A || !B || !A->d.size || !B->d.size) return 0.0;
    int na = A->d.size, nb = B->d.size;
    if (na > OBS_PARTIAL_MAX || nb > OBS_PARTIAL_MAX)
        return alt_composition_similarity(&A->d, &B->d) * 0.25;
    ObsKey ka[OBS_PARTIAL_MAX], kb[OBS_PARTIAL_MAX];
    int bx[OBS_PARTIAL_MAX], by[OBS_PARTIAL_MAX];
    int arx[OBS_PARTIAL_MAX], ary[OBS_PARTIAL_MAX];
    uint8_t am[OBS_PARTIAL_MAX];
    for (int j = 0; j < nb; ++j) {
        uint32_t u = B->cells[j];
        bx[j] = (int)(u % (uint32_t)w->width);
        by[j] = (int)(u / (uint32_t)w->width);
        kb[j].key = (int64_t)by[j] * 4096 + bx[j];
        kb[j].type = B->types[j];
        kb[j].mask = B->masks[j];
    }
    isort_key(kb, nb);
    int best = 0;
    for (int rot = 0; rot < 4; ++rot) {
        for (int i = 0; i < na; ++i) {
            uint32_t u = A->cells[i];
            int x = (int)(u % (uint32_t)w->width);
            int y = (int)(u / (uint32_t)w->width);
            for (int q = 0; q < rot; ++q) { int t = x; x = -y; y = t; }
            arx[i] = x; ary[i] = y;
            am[i] = rotate_mask(A->masks[i], rot);
        }
        for (int ia = 0; ia < na; ++ia) {
            for (int ib = 0; ib < nb; ++ib) {
                if (A->types[ia] != B->types[ib] ||
                    am[ia] != B->masks[ib]) continue;
                int dx = bx[ib] - arx[ia], dy = by[ib] - ary[ia];
                for (int j = 0; j < na; ++j) {
                    ka[j].key = (int64_t)(ary[j] + dy) * 4096 +
                                (arx[j] + dx);
                    ka[j].type = A->types[j];
                    ka[j].mask = am[j];
                }
                isort_key(ka, na);
                int p = 0, q = 0, match = 0;
                while (p < na && q < nb) {
                    if (ka[p].key < kb[q].key) p++;
                    else if (ka[p].key > kb[q].key) q++;
                    else {
                        if (ka[p].type == kb[q].type &&
                            ka[p].mask == kb[q].mask)
                            match++;
                        p++; q++;
                    }
                }
                if (match > best) best = match;
            }
        }
    }
    int denom = na > nb ? na : nb;
    return denom ? (double)best / (double)denom : 0.0;
}
double alt_partial_similarity(const AltWorld *w, uint32_t seed_a,
                              uint32_t seed_b) {
    if (!w || seed_a >= w->count || seed_b >= w->count) return 0.0;
    CompList l;
    if (!extract_components(w, &l)) return 0.0;
    int ia = -1, ib = -1;
    for (int k = 0; k < l.n; ++k) {
        for (int j = 0; j < l.v[k].d.size; ++j) {
            if (l.v[k].cells[j] == seed_a) ia = k;
            if (l.v[k].cells[j] == seed_b) ib = k;
        }
    }
    double s = 0.0;
    if (ia >= 0 && ib >= 0) s = partial_lists(w, &l.v[ia], &l.v[ib]);
    list_free(&l);
    return s;
}

/* ---- phase-21 helpers: rigid motions, enclosure, history ---- */
typedef struct { int64_t key; uint8_t type; uint8_t mask; } GeoKey;
static int cmp_geo(const void *a, const void *b) {
    const GeoKey *x = a, *y = b;
    if (x->key != y->key) return x->key < y->key ? -1 : 1;
    if (x->type != y->type) return x->type < y->type ? -1 : 1;
    return (x->mask > y->mask) - (x->mask < y->mask);
}
/* Test whether two components of equal size are related by one of the four
   discrete rotations plus a translation.  On success sets rot and offset. */
static bool rigid_match(const AltWorld *w, const ObsComp *a, const ObsComp *b,
                        int *rot_out, int *dx_out, int *dy_out) {
    int n = a->d.size;
    if (n != b->d.size || n <= 0) return false;
    GeoKey *ka = malloc((size_t)n * sizeof *ka);
    GeoKey *kb = malloc((size_t)n * sizeof *kb);
    int *ax = malloc((size_t)n * sizeof(int)); int *ay = malloc((size_t)n * sizeof(int));
    int *bx = malloc((size_t)n * sizeof(int)); int *by = malloc((size_t)n * sizeof(int));
    if (!ka || !kb || !ax || !ay || !bx || !by) {
        free(ka); free(kb); free(ax); free(ay); free(bx); free(by);
        return false;
    }
    int minbx = 1 << 30, minby = 1 << 30;
    for (int j = 0; j < n; ++j) {
        int x = (int)(b->cells[j] % (uint32_t)w->width);
        int y = (int)(b->cells[j] / (uint32_t)w->width);
        bx[j] = x; by[j] = y;
        if (x < minbx) minbx = x;
        if (y < minby) minby = y;
        kb[j].key = (int64_t)(y - minby) * 4096 + (x - minbx);
        kb[j].type = b->types[j]; kb[j].mask = b->masks[j];
    }
    qsort(kb, (size_t)n, sizeof *kb, cmp_geo);
    bool found = false;
    for (int rot = 0; rot < 4 && !found; ++rot) {
        int minax = 1 << 30, minay = 1 << 30;
        for (int i = 0; i < n; ++i) {
            int x = (int)(a->cells[i] % (uint32_t)w->width);
            int y = (int)(a->cells[i] / (uint32_t)w->width);
            for (int q = 0; q < rot; ++q) { int t = x; x = -y; y = t; }
            ax[i] = x; ay[i] = y;
            if (x < minax) minax = x;
            if (y < minay) minay = y;
        }
        for (int i = 0; i < n; ++i) {
            ka[i].key = (int64_t)(ay[i] - minay) * 4096 + (ax[i] - minax);
            ka[i].type = a->types[i];
            ka[i].mask = rotate_mask(a->masks[i], rot);
        }
        qsort(ka, (size_t)n, sizeof *ka, cmp_geo);
        bool eq = true;
        for (int i = 0; i < n; ++i) {
            if (ka[i].key != kb[i].key || ka[i].type != kb[i].type ||
                ka[i].mask != kb[i].mask) { eq = false; break; }
        }
        if (eq) {
            found = true;
            if (rot_out) *rot_out = rot;
            if (dx_out) *dx_out = minbx - minax;
            if (dy_out) *dy_out = minby - minay;
        }
    }
    free(ka); free(kb); free(ax); free(ay); free(bx); free(by);
    return found;
}
/* Map a cell through the rigid transform detected by rigid_match. */
static bool map_cell(const AltWorld *w, uint32_t cell, int rot, int dx, int dy,
                     uint32_t *out) {
    int x = (int)(cell % (uint32_t)w->width);
    int y = (int)(cell / (uint32_t)w->width);
    for (int q = 0; q < rot; ++q) { int t = x; x = -y; y = t; }
    x += dx; y += dy;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height) return false;
    *out = (uint32_t)((size_t)y * (size_t)w->width + (size_t)x);
    return true;
}
static uint64_t count_enclosed_regions(const AltWorld *w) {
    size_t count = w->count;
    uint8_t *seen = calloc(count, 1);
    uint32_t *q = malloc(count * sizeof(uint32_t));
    if (!seen || !q) { free(seen); free(q); return 0; }
    static const int8_t DX[4] = {0, 1, 0, -1};
    static const int8_t DY[4] = {-1, 0, 1, 0};
    uint64_t regions = 0;
    for (size_t start = 0; start < count; ++start) {
        if (w->sites[start].type || seen[start]) continue;
        uint32_t head = 0, tail = 0;
        q[tail++] = (uint32_t)start;
        seen[start] = 1;
        bool touches_border = false;
        while (head < tail) {
            uint32_t u = q[head++];
            int x = (int)(u % (uint32_t)w->width);
            int y = (int)(u / (uint32_t)w->width);
            if (x == 0 || y == 0 || x == w->width - 1 || y == w->height - 1)
                touches_border = true;
            for (int d = 0; d < 4; ++d) {
                int nx = x + DX[d], ny = y + DY[d];
                if (nx < 0 || ny < 0 || nx >= w->width || ny >= w->height)
                    continue;
                uint32_t v = (uint32_t)((size_t)ny * (size_t)w->width + (size_t)nx);
                if (!w->sites[v].type && !seen[v]) {
                    seen[v] = 1; q[tail++] = v;
                }
            }
        }
        if (!touches_border) regions++;
    }
    free(seen); free(q);
    return regions;
}
static void hist_add(AltObserver *o, const ObsComp *c, uint64_t upd) {
    for (int i = 0; i < o->hist_n; ++i) {
        HistClass *h = &o->hist[i];
        if (h->d.size == c->d.size && h->d.sig == c->d.sig) {
            h->last_update = upd;
            h->sightings++;
            h->last_track_id = c->track_id;
            return;
        }
    }
    int slot = -1;
    if (o->hist_n < o->hist_cap) {
        slot = o->hist_n++;
    } else {
        uint64_t oldest = UINT64_MAX;
        slot = 0;
        for (int i = 0; i < o->hist_n; ++i)
            if (o->hist[i].last_update < oldest) {
                oldest = o->hist[i].last_update; slot = i;
            }
        free(o->hist[slot].cells);
        free(o->hist[slot].types);
        free(o->hist[slot].masks);
    }
    HistClass *h = &o->hist[slot];
    memset(h, 0, sizeof *h);
    int sz = c->d.size;
    h->d = c->d;
    h->cells = malloc((size_t)sz * sizeof(uint32_t));
    h->types = malloc((size_t)sz);
    h->masks = malloc((size_t)sz);
    if (!h->cells || !h->types || !h->masks) {
        free(h->cells); free(h->types); free(h->masks);
        memset(h, 0, sizeof *h);
        if (slot == o->hist_n - 1) o->hist_n--;
        return;
    }
    memcpy(h->cells, c->cells, (size_t)sz * sizeof(uint32_t));
    memcpy(h->types, c->types, (size_t)sz);
    memcpy(h->masks, c->masks, (size_t)sz);
    h->first_update = upd;
    h->last_update = upd;
    h->sightings = 1;
    h->last_track_id = c->track_id;
}
/* Relation of a newly created component to structure classes seen earlier
   (initial snapshot and any structure that existed in prior updates). */
static int hist_relation(AltObserver *o, const AltWorld *w, const ObsComp *c,
                         uint64_t *max_partial_x100, bool *related_later) {
    int best_rel = 0; /* 0 none, 1 partial, 2 exact */
    bool later = false;
    for (int i = 0; i < o->hist_n; ++i) {
        HistClass *h = &o->hist[i];
        if (h->d.size == c->d.size) {
            o->sig_comparisons++;
            if (h->d.sig == c->d.sig) {
                if (h->first_update > 0) later = true;
                best_rel = 2;
                continue; /* other later classes cannot improve an exact match */
            }
        }
        double comp = alt_composition_similarity(&c->d, &h->d);
        if (comp < 0.8) continue;
        if (c->d.size > 48 || h->d.size > 48) continue;
        ObsComp hc;
        memset(&hc, 0, sizeof hc);
        hc.d = h->d; hc.cells = h->cells; hc.types = h->types;
        hc.masks = h->masks;
        o->geom_comparisons++;
        double ps = partial_lists(w, c, &hc);
        if (max_partial_x100) {
            uint64_t px = (uint64_t)(ps * 100.0 + 0.5);
            if (px > *max_partial_x100) *max_partial_x100 = px;
        }
        if (ps >= 0.5) {
            if (h->first_update > 0) later = true;
            if (best_rel < 1) best_rel = 1;
        }
    }
    if (related_later) *related_later = later;
    return best_rel;
}

AltObserver *alt_observer_create(void) {
    AltObserver *o = calloc(1, sizeof *o);
    if (!o) return NULL;
    o->hist_cap = 2048;
    o->hist = calloc((size_t)o->hist_cap, sizeof *o->hist);
    if (!o->hist) { free(o); return NULL; }
    o->hist_n = 0;
    o->next_track_id = 1;
    o->next_pid = 1;
    return o;
}
void alt_observer_free(AltObserver *o) {
    if (!o) return;
    comps_free(o->initial, o->init_n);
    comps_free(o->prev, o->prev_n);
    hist_free(o->hist, o->hist_n);
    free(o->hist);
    free(o->init_owner);
    free(o->prev_owner);
    free(o->cur_owner);
    free(o->pid);
    free(o);
}
void alt_observer_enable_particle_ids(AltObserver *o, bool enabled) {
    if (o) o->particle_ids = enabled;
}
bool alt_observer_particle_id(const AltObserver *o, uint32_t cell,
                              uint32_t *pid_out) {
    if (!o || !pid_out || !o->pid || o->owner_cap == 0 ||
        cell >= o->owner_cap) return false;
    *pid_out = o->pid[cell];
    return o->pid[cell] != 0;
}
size_t alt_observer_memory_bytes(const AltObserver *o) {
    if (!o) return 0;
    size_t base = sizeof *o;
    size_t comps = 0;
    for (int pass = 0; pass < 2; ++pass) {
        const ObsComp *v = pass == 0 ? o->initial : o->prev;
        int n = pass == 0 ? o->init_n : o->prev_n;
        for (int i = 0; i < n; ++i)
            comps += (size_t)v[i].d.size * (sizeof(uint32_t) + 2);
    }
    for (int i = 0; i < o->hist_n; ++i)
        comps += (size_t)o->hist[i].d.size * (sizeof(uint32_t) + 2);
    size_t owners = o->owner_cap * (3 * sizeof(int) + sizeof(uint32_t));
    return base + comps + owners + (size_t)o->hist_cap * sizeof(HistClass);
}
static void rebuild_owner(const ObsComp *comps, int n, int *owner, size_t cells) {
    for (size_t i = 0; i < cells; ++i) owner[i] = -1;
    for (int k = 0; k < n; ++k)
        for (int j = 0; j < comps[k].d.size; ++j)
            if (comps[k].cells[j] < cells) owner[comps[k].cells[j]] = k;
}
static bool same_cellset(const ObsComp *a, const ObsComp *b) {
    if (a->d.size != b->d.size) return false;
    for (int i = 0; i < a->d.size; ++i) {
        bool found = false;
        for (int j = 0; j < b->d.size; ++j)
            if (a->cells[i] == b->cells[j]) { found = true; break; }
        if (!found) return false;
    }
    return true;
}
static bool same_counts(const AltStructDesc *a, const AltStructDesc *b) {
    for (int t = 0; t < ALT_TYPE_COUNT; ++t)
        if (a->counts[t] != b->counts[t]) return false;
    return true;
}
typedef struct { uint64_t sig; uint32_t size; int idx; } SigIdx;
static int cmp_sigidx(const void *a, const void *b) {
    const SigIdx *x = a, *y = b;
    if (x->sig != y->sig) return x->sig < y->sig ? -1 : 1;
    if (x->size != y->size) return x->size < y->size ? -1 : 1;
    return (x->idx > y->idx) - (x->idx < y->idx);
}
static void build_sigidx(const CompList *l, SigIdx **out) {
    *out = NULL;
    if (!l->n) return;
    SigIdx *v = malloc((size_t)l->n * sizeof *v);
    if (!v) return;
    for (int i = 0; i < l->n; ++i) {
        v[i].sig = l->v[i].d.sig;
        v[i].size = (uint32_t)l->v[i].d.size;
        v[i].idx = i;
    }
    qsort(v, (size_t)l->n, sizeof *v, cmp_sigidx);
    *out = v;
}
/* Range [lo,hi) in sorted index with given (sig,size). */
static void sigidx_range(const SigIdx *v, int n, uint32_t size,
                         uint64_t sig, int *lo, int *hi) {
    int a = 0, b = n;
    while (a < b) {
        int m = (a + b) / 2;
        if (v[m].sig < sig || (v[m].sig == sig && v[m].size < size)) a = m + 1;
        else b = m;
    }
    int l = a;
    b = n;
    while (a < b) {
        int m = (a + b) / 2;
        if (v[m].sig < sig || (v[m].sig == sig && v[m].size <= size)) a = m + 1;
        else b = m;
    }
    *lo = l; *hi = a;
}
static int distinct_compositions(CompList *l) {
    int n = 0;
    for (int i = 0; i < l->n; ++i) {
        bool dup = false;
        for (int k = 0; k < i; ++k)
            if (same_counts(&l->v[k].d, &l->v[i].d)) { dup = true; break; }
        if (!dup) n++;
    }
    return n;
}

static uint64_t observer_struct_hash(const AltWorld *w) {
    uint64_t h = UINT64_C(14695981039346656037);
    for (int i = 0; i < 8; ++i)
        h = (h ^ (unsigned char)((unsigned)w->width >> (8 * i))) *
            UINT64_C(1099511628211);
    for (size_t i = 0; i < w->count; ++i) {
        const AltSite *s = &w->sites[i];
        if (!s->type) continue;
        h = (h ^ s->type) * UINT64_C(1099511628211);
        h = (h ^ (s->bonds & ALT_BONDS_MASK)) * UINT64_C(1099511628211);
        h = (h ^ s->orient) * UINT64_C(1099511628211);
        h = (h ^ (unsigned char)(i & 0xFFu)) * UINT64_C(1099511628211);
    }
    return h;
}
void alt_observer_update(AltObserver *o, const AltWorld *w) {
    if (!o || !w || !w->sites) return;
    /* Phase-22: if neither occupied cells nor bond/orientation structure changed
       since the last effective sample, reuse the previous result. */
    uint64_t struct_hash = observer_struct_hash(w);
    if (o->has_last_struct && o->updates > 0 &&
        struct_hash == o->last_struct_hash) {
        o->skipped_updates++;
        o->sum.skipped_updates = o->skipped_updates;
        return;
    }
    o->last_struct_hash = struct_hash;
    o->has_last_struct = true;
    CompList cur;
    if (!extract_components(w, &cur)) return;
    size_t cells = w->count;
    if (o->owner_cap != cells) {
        free(o->init_owner); free(o->prev_owner); free(o->cur_owner);
        free(o->pid);
        o->init_owner = malloc(cells * sizeof(int));
        o->prev_owner = malloc(cells * sizeof(int));
        o->cur_owner = malloc(cells * sizeof(int));
        o->pid = NULL;
        o->owner_cap = (o->init_owner && o->prev_owner && o->cur_owner) ? cells : 0;
        if (!o->owner_cap) { list_free(&cur); return; }
    }
    if (o->updates == 0) {
        o->init_n = 0;
        list_copy(&cur, &o->init_n, &o->initial);
        o->prev_n = 0;
        list_copy(&cur, &o->prev_n, &o->prev);
        rebuild_owner(o->initial, o->init_n, o->init_owner, cells);
        rebuild_owner(o->prev, o->prev_n, o->prev_owner, cells);
        o->first_w = w->width; o->first_h = w->height;
    }
    AltObserverSummary s;
    memset(&s, 0, sizeof s);
    s.updates = o->updates + 1;
    s.initial_structures = (uint64_t)o->init_n;
    s.final_structures = (uint64_t)cur.n;
    SigIdx *cur_idx = NULL, *prev_idx = NULL;
    build_sigidx(&cur, &cur_idx);
    {
        CompList prevl = {o->prev, o->prev_n, o->prev_n};
        build_sigidx(&prevl, &prev_idx);
    }
    {
        int classes = 0;
        for (int i = 0; i < cur.n; ++i) {
            if (i > 0 && cur_idx) {
                o->sig_comparisons++;
                if (cur_idx[i].sig == cur_idx[i - 1].sig &&
                    cur_idx[i].size == cur_idx[i - 1].size) continue;
            } else if (i == 0) {
                /* first in sorted order */
            }
            classes++;
        }
        s.sig_classes = (uint64_t)classes;
    }
    s.composition_classes = (uint64_t)distinct_compositions(&cur);
    /* Equivalent pairs counted combinatorially within (sig,size) runs. */
    if (cur_idx) {
        for (int a = 0; a < cur.n; ) {
            int b = a + 1;
            while (b < cur.n && cur_idx[b].sig == cur_idx[a].sig &&
                   cur_idx[b].size == cur_idx[a].size) {
                b++; o->sig_comparisons++;
            }
            uint64_t k = (uint64_t)(b - a);
            if (k > 1) {
                s.equivalent_pairs += k * (k - 1) / 2;
                if (s.max_partial_x100 < 100) s.max_partial_x100 = 100;
            }
            a = b;
        }
    }
    /* Current component pair relations (indexed by signature first). */
    for (int i = 0; i < cur.n; ++i) {
        for (int j = i + 1; j < cur.n; ++j) {
            if (cur.v[i].d.size == cur.v[j].d.size &&
                cur.v[i].d.sig == cur.v[j].d.sig)
                continue; /* equivalent pair already counted by index */
            o->sig_comparisons++;
            double comp = alt_composition_similarity(&cur.v[i].d, &cur.v[j].d);
            if (comp >= 0.8) {
                o->geom_comparisons++;
                double ps = partial_lists(w, &cur.v[i], &cur.v[j]);
                uint64_t px = (uint64_t)(ps * 100.0 + 0.5);
                if (px > s.max_partial_x100) s.max_partial_x100 = px;
                if (ps >= 0.5) s.related_pairs++;
            }
        }
    }
    /* Relations to the initial snapshot: new related vs fragment vs original. */
    for (int i = 0; i < cur.n; ++i) {
        int overlap = -1;
        bool mixed_owner = false;
        for (int j = 0; j < cur.v[i].d.size; ++j) {
            uint32_t u = cur.v[i].cells[j];
            int own = u < cells ? o->init_owner[u] : -1;
            if (own >= 0) {
                if (overlap < 0) overlap = own;
                else if (overlap != own) mixed_owner = true;
            }
        }
        if (overlap >= 0 || mixed_owner) {
            if (overlap >= 0 && !mixed_owner &&
                same_cellset(&cur.v[i], &o->initial[overlap]) &&
                cur.v[i].d.sig == o->initial[overlap].d.sig) {
                s.original_survivors++;
            } else {
                bool subset = overlap >= 0 && !mixed_owner;
                if (subset) {
                    for (int j = 0; j < cur.v[i].d.size; ++j) {
                        uint32_t u = cur.v[i].cells[j];
                        if (u >= cells || o->init_owner[u] != overlap) {
                            subset = false; break;
                        }
                    }
                }
                if (subset) s.fragments++;
                else s.modified++;
            }
            continue;
        }
        s.new_structures++;
        if (o->init_n == 0) { s.new_independent++; continue; }
        bool related = false;
        for (int k = 0; k < o->init_n; ++k) {
            if (alt_struct_equivalent(&cur.v[i].d, &o->initial[k].d)) {
                related = true; break;
            }
            double comp = alt_composition_similarity(&cur.v[i].d,
                                                     &o->initial[k].d);
            if (comp >= 0.8) {
                o->geom_comparisons++;
                double ps = partial_lists(w, &cur.v[i], &o->initial[k]);
                uint64_t px = (uint64_t)(ps * 100.0 + 0.5);
                if (px > s.max_partial_x100) s.max_partial_x100 = px;
                if (ps >= 0.5) { related = true; break; }
            }
        }
        if (related) s.new_related++;
        else s.new_independent++;
    }
    /* Turnover: same signature/size as previous sample but different set. */
    for (int i = 0; i < cur.n; ++i) {
        int lo = 0, hi = 0;
        if (prev_idx) {
            sigidx_range(prev_idx, o->prev_n, (uint32_t)cur.v[i].d.size,
                         cur.v[i].d.sig, &lo, &hi);
        } else {
            for (int k = 0; k < o->prev_n; ++k)
                if (o->prev[k].d.sig == cur.v[i].d.sig &&
                    o->prev[k].d.size == cur.v[i].d.size) o->sig_comparisons++;
            continue;
        }
        bool moved = false, same = false;
        for (int q = lo; q < hi; ++q) {
            int k = prev_idx[q].idx;
            o->sig_comparisons++;
            if (same_cellset(&cur.v[i], &o->prev[k])) same = true;
            else moved = true;
        }
        if (moved && !same) s.turnover_persist++;
    }
    s.turnover_persist += o->sum.turnover_persist;

    /* ---- phase-21 temporal tracking and provenance ---- */
    int nc = cur.n, np = o->prev_n;
    uint64_t upd = o->updates;
    int *cp_own = malloc((size_t)(nc ? nc : 1) * sizeof *cp_own);
    int *pc_own = malloc((size_t)(np ? np : 1) * sizeof *pc_own);
    int *inter_cur = calloc((size_t)(nc ? nc : 1), sizeof *inter_cur);
    int *inter_prev = calloc((size_t)(np ? np : 1), sizeof *inter_prev);
    bool *cp_multi = calloc((size_t)(nc ? nc : 1), sizeof *cp_multi);
    bool *pc_multi = calloc((size_t)(np ? np : 1), sizeof *pc_multi);
    bool *cur_done = calloc((size_t)(nc ? nc : 1), sizeof *cur_done);
    bool *prev_done = calloc((size_t)(np ? np : 1), sizeof *prev_done);
    uint32_t *newpid = NULL;
    uint32_t prev_max_pid = o->next_pid ? o->next_pid - 1u : 0;
    if (o->particle_ids) newpid = calloc(cells, sizeof *newpid);
    bool temporal_ok = cp_own && pc_own && inter_cur && inter_prev &&
                       cp_multi && pc_multi && cur_done && prev_done;
    if (temporal_ok) {
        for (int i = 0; i < nc; ++i) cp_own[i] = -1;
        for (int k = 0; k < np; ++k) pc_own[k] = -1;
        for (int i = 0; i < nc; ++i) {
            for (int j = 0; j < cur.v[i].d.size; ++j) {
                uint32_t u = cur.v[i].cells[j];
                if (u >= cells) continue;
                int k = o->prev_owner[u];
                if (k < 0 || k >= np) continue;
                inter_cur[i]++;
                inter_prev[k]++;
                if (cp_own[i] < 0) cp_own[i] = k;
                else if (cp_own[i] != k) cp_multi[i] = true;
                if (pc_own[k] < 0) pc_own[k] = i;
                else if (pc_own[k] != i) pc_multi[k] = true;
            }
        }
        uint64_t carried = 0;
        if (upd == 0) {
            for (int i = 0; i < nc; ++i) {
                cur.v[i].track_id = o->next_track_id++;
                cur.v[i].birth_update = 0;
                o->track_created++;
            }
            if (o->particle_ids && newpid) {
                if (!o->pid) o->pid = calloc(cells, sizeof *o->pid);
                for (size_t u = 0; u < cells; ++u) {
                    if (!w->sites[u].type) continue;
                    uint32_t id = o->next_pid++;
                    if (o->pid) o->pid[u] = id;
                    newpid[u] = id;
                    o->pid_assigned++;
                }
            }
        } else {
            for (int k = 0; k < np; ++k)
                if (pc_multi[k]) o->track_fragmented++;
            for (int i = 0; i < nc; ++i)
                if (cp_multi[i]) o->track_merged++;
            /* 1:1 overlap matches. */
            for (int i = 0; i < nc; ++i) {
                if (cp_own[i] < 0 || cp_multi[i]) continue;
                int k = cp_own[i];
                if (pc_multi[k] || prev_done[k]) continue;
                prev_done[k] = true; cur_done[i] = true;
                ObsComp *p = &o->prev[k];
                ObsComp *c = &cur.v[i];
                c->track_id = p->track_id;
                c->birth_update = p->birth_update;
                uint64_t age = upd - c->birth_update;
                if (age > o->track_max_age) o->track_max_age = age;
                bool same_set = (c->d.size == p->d.size &&
                                 inter_cur[i] == c->d.size);
                int rot = 0, dx = 0, dy = 0;
                bool rigid = false;
                if (!same_set)
                    rigid = rigid_match(w, p, c, &rot, &dx, &dy);
                if (same_set) {
                    if (c->d.sig == p->d.sig) o->track_preserved++;
                    else o->track_reconfigured++;
                } else if (rigid) {
                    if (rot) o->track_rotated++;
                    else o->track_moved++;
                } else {
                    int added = c->d.size - inter_cur[i];
                    int removed = p->d.size - inter_cur[i];
                    if (added > 0) {
                        o->track_grew++; o->track_cells_added += (uint64_t)added;
                    }
                    if (removed > 0) {
                        o->track_shrank++;
                        o->track_cells_removed += (uint64_t)removed;
                    }
                    if (added > 0 && removed > 0) o->track_reconfigured++;
                }
                if (o->particle_ids && rigid && o->pid && newpid) {
                    for (int j = 0; j < p->d.size; ++j) {
                        uint32_t dst;
                        if (!map_cell(w, p->cells[j], rot, dx, dy, &dst))
                            continue;
                        uint32_t id = o->pid[p->cells[j]];
                        if (!id) continue;
                        if (!newpid[dst]) {
                            newpid[dst] = id;
                            carried++;
                            if (dst != p->cells[j]) o->pid_moved++;
                        }
                    }
                }
            }
            /* Displacement without overlap: equivalent signature, rigid map. */
            for (int i = 0; i < nc; ++i) {
                if (cur_done[i] || cp_own[i] >= 0) continue;
                int best = -1, brot = 0, bdx = 0, bdy = 0;
                int plo = 0, phi = np;
                if (prev_idx)
                    sigidx_range(prev_idx, np, (uint32_t)cur.v[i].d.size,
                                 cur.v[i].d.sig, &plo, &phi);
                for (int q = plo; q < phi; ++q) {
                    int k = prev_idx ? prev_idx[q].idx : q;
                    if (prev_done[k] || pc_own[k] >= 0) continue;
                    if (o->prev[k].d.size != cur.v[i].d.size) continue;
                    o->sig_comparisons++;
                    if (o->prev[k].d.sig != cur.v[i].d.sig) continue;
                    int rot = 0, dx = 0, dy = 0;
                    if (rigid_match(w, &o->prev[k], &cur.v[i], &rot, &dx, &dy)) {
                        best = k; brot = rot; bdx = dx; bdy = dy;
                        break;
                    }
                }
                if (best < 0) continue;
                prev_done[best] = true; cur_done[i] = true;
                cur.v[i].track_id = o->prev[best].track_id;
                cur.v[i].birth_update = o->prev[best].birth_update;
                uint64_t age = upd - cur.v[i].birth_update;
                if (age > o->track_max_age) o->track_max_age = age;
                if (brot) o->track_rotated++;
                else o->track_moved++;
                if (o->particle_ids && o->pid && newpid) {
                    for (int j = 0; j < o->prev[best].d.size; ++j) {
                        uint32_t dst;
                        if (!map_cell(w, o->prev[best].cells[j], brot, bdx, bdy,
                                      &dst)) continue;
                        uint32_t id = o->pid[o->prev[best].cells[j]];
                        if (!id || newpid[dst]) continue;
                        newpid[dst] = id;
                        carried++;
                        if (dst != o->prev[best].cells[j]) o->pid_moved++;
                    }
                }
            }
            /* New components: assign identity and relate to historical classes. */
            for (int i = 0; i < nc; ++i) {
                if (cur_done[i]) continue;
                cur.v[i].track_id = o->next_track_id++;
                cur.v[i].birth_update = upd;
                o->track_created++;
                bool later = false;
                int rel = hist_relation(o, w, &cur.v[i], &s.max_partial_x100,
                                        &later);
                if (rel >= 1) {
                    o->track_new_related++;
                    if (later) o->track_new_related_later++;
                } else {
                    o->track_new_independent++;
                }
            }
            for (int k = 0; k < np; ++k) {
                if (prev_done[k]) continue;
                o->track_ended++;
                uint64_t age = upd - o->prev[k].birth_update;
                o->track_age_sum += age;
                o->track_age_count++;
                if (age > o->track_max_age) o->track_max_age = age;
            }
            if (o->particle_ids && newpid) {
                if (!o->pid) o->pid = calloc(cells, sizeof *o->pid);
                if (o->pid) {
                    for (size_t u = 0; u < cells; ++u) {
                        if (!w->sites[u].type || newpid[u]) continue;
                        uint32_t id = o->pid[u];
                        if (id) { newpid[u] = id; carried++; }
                    }
                }
                for (size_t u = 0; u < cells; ++u) {
                    if (!w->sites[u].type || newpid[u]) continue;
                    newpid[u] = o->next_pid++;
                    o->pid_assigned++;
                }
                o->pid_carried += carried;
                for (int i = 0; i < nc; ++i)
                    for (int j = 0; j < cur.v[i].d.size; ++j) {
                        uint32_t id = newpid[cur.v[i].cells[j]];
                        if (id && id <= prev_max_pid) o->prov_inherited++;
                        else o->prov_new++;
                    }
            }
        }
        if (upd == 0 && o->particle_ids) {
            for (int i = 0; i < nc; ++i)
                for (int j = 0; j < cur.v[i].d.size; ++j)
                    o->prov_new++;
        }
        if (o->particle_ids && newpid) {
            free(o->pid);
            o->pid = newpid;
            newpid = NULL;
        }
    }
    free(newpid);
    free(cp_own); free(pc_own); free(inter_cur); free(inter_prev);
    free(cp_multi); free(pc_multi); free(cur_done); free(prev_done);

    free(cur_idx);
    free(prev_idx);
    if (o->hist && o->hist_cap) {
        for (int i = 0; i < cur.n; ++i)
            hist_add(o, &cur.v[i], upd);
    }
    o->enclosed_regions = count_enclosed_regions(w);

    comps_free(o->prev, o->prev_n);
    o->prev_n = 0; o->prev = NULL;
    list_copy(&cur, &o->prev_n, &o->prev);
    rebuild_owner(o->prev, o->prev_n, o->prev_owner, cells);

    /* Fill phase-21 cumulative summary fields. */
    s.track_created = o->track_created;
    s.track_ended = o->track_ended;
    s.track_active = (uint64_t)cur.n;
    s.track_preserved = o->track_preserved;
    s.track_moved = o->track_moved;
    s.track_rotated = o->track_rotated;
    s.track_grew = o->track_grew;
    s.track_shrank = o->track_shrank;
    s.track_fragmented = o->track_fragmented;
    s.track_merged = o->track_merged;
    s.track_reconfigured = o->track_reconfigured;
    s.track_cells_added = o->track_cells_added;
    s.track_cells_removed = o->track_cells_removed;
    s.track_new_related = o->track_new_related;
    s.track_new_related_later = o->track_new_related_later;
    s.track_new_independent = o->track_new_independent;
    s.track_mean_life_x100 = o->track_age_count && o->track_age_sum != UINT64_MAX
        ? (o->track_age_sum * 100u) / o->track_age_count : 0;
    s.track_max_age = o->track_max_age;
    s.history_classes = (uint64_t)o->hist_n;
    s.sig_comparisons = o->sig_comparisons;
    s.geom_comparisons = o->geom_comparisons;
    s.enclosed_regions = o->enclosed_regions;
    s.skipped_updates = o->skipped_updates;
    s.particle_ids_assigned = o->pid_assigned;
    s.particle_ids_carried = o->pid_carried;
    s.particle_ids_moved = o->pid_moved;
    s.provenance_inherited_cells = o->prov_inherited;
    s.provenance_new_cells = o->prov_new;
    o->sum = s;
    o->updates++;
    list_free(&cur);
}
void alt_observer_summary(const AltObserver *o, AltObserverSummary *out) {
    if (!out) return;
    memset(out, 0, sizeof *out);
    if (o) *out = o->sum;
}
