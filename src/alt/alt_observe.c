#include "alt.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    AltStructDesc d;
    uint32_t *cells;
    uint8_t *types; /* snapshot attributes, independent of later states */
    uint8_t *masks;
} ObsComp;
typedef struct {
    ObsComp *v;
    int n, cap;
} CompList;

struct AltObserver {
    uint64_t updates;
    int first_w, first_h;
    int init_n, prev_n;
    ObsComp *initial;
    ObsComp *prev;
    int *init_owner; /* per-cell owner index of initial snapshot (-1 none) */
    int *prev_owner;
    size_t owner_cap;
    AltObserverSummary sum;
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
static int cmp_key(const void *a, const void *b) {
    int64_t x = ((const ObsKey *)a)->key, y = ((const ObsKey *)b)->key;
    return (x > y) - (x < y);
}
static uint8_t rotate_mask(uint8_t mask, int rot) {
    uint8_t out = 0;
    for (int d = 0; d < 4; ++d)
        if (mask & (1u << d)) out |= (uint8_t)(1u << ((d + rot) & 3));
    return out;
}
/* Partial similarity using components already extracted. */
static double partial_lists(const AltWorld *w, const ObsComp *A,
                            const ObsComp *B) {
    if (!A || !B || !A->d.size || !B->d.size) return 0.0;
    int na = A->d.size, nb = B->d.size;
    if (na > 48 || nb > 48) {
        /* Observational cap for very large components: composition upper
           bound without alignment search (documented limitation). */
        return alt_composition_similarity(&A->d, &B->d) * 0.25;
    }
    ObsKey *ka = malloc((size_t)na * sizeof *ka);
    ObsKey *kb = malloc((size_t)nb * sizeof *kb);
    if (!ka || !kb) { free(ka); free(kb); return 0.0; }
    for (int i = 0; i < na; ++i) {
        uint32_t u = A->cells[i];
        int x = (int)(u % (uint32_t)w->width);
        int y = (int)(u / (uint32_t)w->width);
        ka[i].key = (int64_t)y * 4096 + x;
        ka[i].type = A->types[i];
        ka[i].mask = A->masks[i];
    }
    qsort(ka, (size_t)na, sizeof *ka, cmp_key);
    int best = 0;
    int *bx = malloc((size_t)nb * sizeof(int));
    int *by = malloc((size_t)nb * sizeof(int));
    if (!bx || !by) { free(ka); free(kb); free(bx); free(by); return 0.0; }
    for (int rot = 0; rot < 4; ++rot) {
        for (int j = 0; j < nb; ++j) {
            uint32_t u = B->cells[j];
            int x = (int)(u % (uint32_t)w->width);
            int y = (int)(u / (uint32_t)w->width);
            for (int q = 0; q < rot; ++q) { int t = x; x = -y; y = t; }
            bx[j] = x; by[j] = y;
        }
        for (int ia = 0; ia < na; ++ia) {
            int ax = (int)(A->cells[ia] % (uint32_t)w->width);
            int ay = (int)(A->cells[ia] / (uint32_t)w->width);
            for (int ib = 0; ib < nb; ++ib) {
                int dx = ax - bx[ib], dy = ay - by[ib];
                for (int j = 0; j < nb; ++j) {
                    kb[j].key = (int64_t)(by[j] + dy) * 4096 + (bx[j] + dx);
                    kb[j].type = B->types[j];
                    kb[j].mask = rotate_mask(B->masks[j], rot);
                }
                qsort(kb, (size_t)nb, sizeof *kb, cmp_key);
                int p = 0, q = 0, match = 0;
                while (p < na && q < nb) {
                    if (ka[p].key < kb[q].key) p++;
                    else if (ka[p].key > kb[q].key) q++;
                    else {
                        if (ka[p].type == kb[q].type &&
                            ka[p].mask == kb[q].mask) match++;
                        p++; q++;
                    }
                }
                if (match > best) best = match;
            }
        }
    }
    free(ka); free(kb); free(bx); free(by);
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

AltObserver *alt_observer_create(void) {
    AltObserver *o = calloc(1, sizeof *o);
    return o;
}
void alt_observer_free(AltObserver *o) {
    if (!o) return;
    comps_free(o->initial, o->init_n);
    comps_free(o->prev, o->prev_n);
    free(o->init_owner);
    free(o->prev_owner);
    free(o);
}
static void rebuild_owner(const ObsComp *comps, int n, int *owner, size_t cells) {
    for (size_t i = 0; i < cells; ++i) owner[i] = -1;
    for (int k = 0; k < n; ++k)
        for (int j = 0; j < comps[k].d.size; ++j)
            if (comps[k].cells[j] < cells) owner[comps[k].cells[j]] = k;
}
static bool same_cellset(const ObsComp *a, const ObsComp *b) {
    if (a->d.size != b->d.size) return false;
    /* Small structures: compare sorted copies or membership. */
    for (int i = 0; i < a->d.size; ++i) {
        bool found = false;
        for (int j = 0; j < b->d.size; ++j)
            if (a->cells[i] == b->cells[j]) { found = true; break; }
        if (!found) return false;
    }
    return true;
}
static int distinct_sigs(const CompList *l) {
    int n = 0;
    for (int i = 0; i < l->n; ++i) {
        bool dup = false;
        for (int k = 0; k < i; ++k)
            if (l->v[k].d.sig == l->v[i].d.sig &&
                l->v[k].d.size == l->v[i].d.size) { dup = true; break; }
        if (!dup) n++;
    }
    return n;
}
static bool same_counts(const AltStructDesc *a, const AltStructDesc *b) {
    for (int t = 0; t < ALT_TYPE_COUNT; ++t)
        if (a->counts[t] != b->counts[t]) return false;
    return true;
}
static int distinct_compositions(const CompList *l) {
    int n = 0;
    for (int i = 0; i < l->n; ++i) {
        bool dup = false;
        for (int k = 0; k < i; ++k)
            if (same_counts(&l->v[k].d, &l->v[i].d)) { dup = true; break; }
        if (!dup) n++;
    }
    return n;
}
void alt_observer_update(AltObserver *o, const AltWorld *w) {
    if (!o || !w || !w->sites) return;
    CompList cur;
    if (!extract_components(w, &cur)) return;
    size_t cells = w->count;
    if (o->owner_cap != cells) {
        free(o->init_owner); free(o->prev_owner);
        o->init_owner = malloc(cells * sizeof(int));
        o->prev_owner = malloc(cells * sizeof(int));
        o->owner_cap = (o->init_owner && o->prev_owner) ? cells : 0;
        if (!o->owner_cap) {
            list_free(&cur);
            return;
        }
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
    s.sig_classes = (uint64_t)distinct_sigs(&cur);
    s.composition_classes = (uint64_t)distinct_compositions(&cur);
    /* Current component pair relations. */
    for (int i = 0; i < cur.n; ++i) {
        for (int j = i + 1; j < cur.n; ++j) {
            bool eq = alt_struct_equivalent(&cur.v[i].d, &cur.v[j].d);
            if (eq) {
                s.equivalent_pairs++;
                if (s.max_partial_x100 < 100) s.max_partial_x100 = 100;
                continue;
            }
            double comp = alt_composition_similarity(&cur.v[i].d, &cur.v[j].d);
            if (comp >= 0.8) {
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
                /* Fragment: every cell still belongs to one initial component.
                   Otherwise it grew, changed chemistry or merged components. */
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
                double ps = partial_lists(w, &cur.v[i], &o->initial[k]);
                uint64_t px = (uint64_t)(ps * 100.0 + 0.5);
                if (px > s.max_partial_x100) s.max_partial_x100 = px;
                if (ps >= 0.5) { related = true; break; }
            }
        }
        if (related) s.new_related++;
        else s.new_independent++;
    }
    /* Turnover: same signature as previous sample but different cell set. */
    for (int i = 0; i < cur.n; ++i) {
        bool moved = false, same = false;
        for (int k = 0; k < o->prev_n; ++k) {
            if (o->prev[k].d.sig == cur.v[i].d.sig &&
                o->prev[k].d.size == cur.v[i].d.size) {
                if (same_cellset(&cur.v[i], &o->prev[k])) same = true;
                else moved = true;
            }
        }
        if (moved && !same) s.turnover_persist++;
    }
    s.turnover_persist += o->sum.turnover_persist;
    comps_free(o->prev, o->prev_n);
    o->prev_n = 0; o->prev = NULL;
    list_copy(&cur, &o->prev_n, &o->prev);
    rebuild_owner(o->prev, o->prev_n, o->prev_owner, cells);
    o->sum = s;
    o->updates++;
    list_free(&cur);
}
void alt_observer_summary(const AltObserver *o, AltObserverSummary *out) {
    if (!out) return;
    memset(out, 0, sizeof *out);
    if (o) *out = o->sum;
}
