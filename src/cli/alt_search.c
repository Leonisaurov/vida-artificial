#include "alt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* alt-search: external experimental instrument (phase 22).
   It never adds fitness, rewards or laws to the universe.  Modes:
     census   exact enumeration of physically realizable small
              configurations (2D orthogonal grid, exclusion, discrete
              orientations, valence, affinity and potential) modulo
              translation and rotation.
     evaluate bounded search/evaluation of fixtures with external metrics.
     assemble bounded dispersed-matter assembly probes.
   Output is CSV on stdout (or --out FILE). */

static bool parse_num(const char *s, long long *out);
typedef struct { int x, y; } Pt;
typedef struct { Pt c[8]; int n; } Shape;

static int shape_norm(Shape *s) {
    if (!s->n) return 0;
    int minx = s->c[0].x, miny = s->c[0].y;
    for (int i = 1; i < s->n; ++i) {
        if (s->c[i].x < minx) minx = s->c[i].x;
        if (s->c[i].y < miny) miny = s->c[i].y;
    }
    for (int i = 0; i < s->n; ++i) {
        s->c[i].x -= minx; s->c[i].y -= miny;
    }
    /* insertion sort points */
    for (int i = 1; i < s->n; ++i) {
        Pt p = s->c[i];
        int j = i - 1;
        while (j >= 0 && (s->c[j].y > p.y ||
               (s->c[j].y == p.y && s->c[j].x > p.x))) {
            s->c[j + 1] = s->c[j]; j--;
        }
        s->c[j + 1] = p;
    }
    return 1;
}
static int shape_rot(const Shape *in, int rot, Shape *out) {
    out->n = in->n;
    for (int i = 0; i < in->n; ++i) {
        int x = in->c[i].x, y = in->c[i].y;
        for (int q = 0; q < rot; ++q) { int t = x; x = -y; y = t; }
        out->c[i].x = x; out->c[i].y = y;
    }
    shape_norm(out);
    return 0;
}
static int shape_cmp(const Shape *a, const Shape *b) {
    if (a->n != b->n) return a->n < b->n ? -1 : 1;
    for (int i = 0; i < a->n; ++i) {
        if (a->c[i].x != b->c[i].x) return a->c[i].x < b->c[i].x ? -1 : 1;
        if (a->c[i].y != b->c[i].y) return a->c[i].y < b->c[i].y ? -1 : 1;
    }
    return 0;
}
static void shape_canonical(const Shape *in, Shape *out) {
    Shape best, tmp;
    shape_rot(in, 0, &best);
    for (int r = 1; r < 4; ++r) {
        shape_rot(in, r, &tmp);
        if (shape_cmp(&tmp, &best) < 0) best = tmp;
    }
    *out = best;
}

/* ---- free polyomino enumeration ---- */
typedef struct {
    Shape *v;
    int n, cap;
} ShapeList;
static bool sl_contains(const ShapeList *l, const Shape *s) {
    for (int i = 0; i < l->n; ++i) if (!shape_cmp(&l->v[i], s)) return true;
    return false;
}
static bool sl_add(ShapeList *l, const Shape *s) {
    Shape c;
    shape_canonical(s, &c);
    if (sl_contains(l, &c)) return true;
    if (l->n == l->cap) {
        int nc = l->cap ? l->cap * 2 : 16;
        Shape *nv = realloc(l->v, (size_t)nc * sizeof *nv);
        if (!nv) return false;
        l->v = nv; l->cap = nc;
    }
    l->v[l->n++] = c;
    return true;
}
static bool gen_polyominoes(int max_n, ShapeList *out) {
    memset(out, 0, sizeof *out);
    Shape one;
    one.n = 1; one.c[0] = (Pt){0, 0};
    if (!sl_add(out, &one)) return false;
    int start = 0, end = out->n;
    static const int dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
    for (int sz = 1; sz < max_n; ++sz) {
        int old_end = end;
        for (int i = start; i < old_end; ++i) {
            for (int k = 0; k < out->v[i].n; ++k) {
                for (int d = 0; d < 4; ++d) {
                    Pt p = {out->v[i].c[k].x + dx[d],
                            out->v[i].c[k].y + dy[d]};
                    bool dup = false;
                    for (int j = 0; j < out->v[i].n; ++j)
                        if (out->v[i].c[j].x == p.x &&
                            out->v[i].c[j].y == p.y) { dup = true; break; }
                    if (dup) continue;
                    Shape s = out->v[i];
                    s.c[s.n++] = p;
                    shape_norm(&s);
                    if (!sl_add(out, &s)) return false;
                }
            }
        }
        start = old_end;
        end = out->n;
    }
    return true;
}

/* ---- canonical configuration key (up to 6 cells) ---- */
#define CAND_MAX 6
#define CAND_BYTES (CAND_MAX * 3)
typedef struct {
    /* per-cell: x(3), y(3), type(3), orient(2), bonds(4) packed 2 bytes
       plus 1 spare byte per cell for a stable lexicographic order. */
    uint8_t b[CAND_BYTES];
} CandKey;
static int cand_cmp(const void *a, const void *b) {
    return memcmp(((const CandKey *)a)->b, ((const CandKey *)b)->b,
                  CAND_BYTES);
}
/* arms lookup with rotation: consistent with alt_canonical_sig. */
static uint8_t canon_bonds(uint8_t b, int rot) {
    uint8_t o = 0;
    for (int d = 0; d < 4; ++d)
        if (b & (1u << d)) o |= (uint8_t)(1u << ((d + rot) & 3));
    return o;
}
static void encode_cell(uint8_t *o, int x, int y, uint8_t type,
                        uint8_t orient, uint8_t bonds) {
    uint32_t v = (uint32_t)(x & 7) |
                 ((uint32_t)(y & 7) << 3) |
                 ((uint32_t)(type & 7) << 6) |
                 ((uint32_t)(orient & 3) << 9) |
                 ((uint32_t)(bonds & 15) << 11);
    o[0] = (uint8_t)(v & 0xFF);
    o[1] = (uint8_t)((v >> 8) & 0xFF);
    o[2] = 0;
}
typedef struct {
    int n;
    Pt pos[CAND_MAX];
    uint8_t type[CAND_MAX], orient[CAND_MAX], bonds[CAND_MAX];
} Cfg;
static void cfg_key(const Cfg *c, CandKey *key) {
    CandKey best;
    bool have = false;
    uint8_t rows[CAND_MAX][2];
    for (int rot = 0; rot < 4; ++rot) {
        Pt r[CAND_MAX];
        int minx = 1 << 20, miny = 1 << 20;
        for (int i = 0; i < c->n; ++i) {
            int x = c->pos[i].x, y = c->pos[i].y;
            for (int q = 0; q < rot; ++q) { int t = x; x = -y; y = t; }
            r[i] = (Pt){x, y};
            if (x < minx) minx = x;
            if (y < miny) miny = y;
        }
        for (int i = 0; i < c->n; ++i) {
            encode_cell(rows[i], r[i].x - minx, r[i].y - miny,
                        c->type[i],
                        (uint8_t)((c->orient[i] - rot) & 3),
                        canon_bonds(c->bonds[i], rot));
        }
        /* simple insertion sort of small rows */
        for (int i = 1; i < c->n; ++i) {
            uint8_t tmp[2] = {rows[i][0], rows[i][1]};
            int j = i - 1;
            while (j >= 0 && memcmp(rows[j], tmp, 2) > 0) {
                rows[j + 1][0] = rows[j][0];
                rows[j + 1][1] = rows[j][1];
                j--;
            }
            rows[j + 1][0] = tmp[0]; rows[j + 1][1] = tmp[1];
        }
        CandKey k;
        memset(&k, 0, sizeof k);
        for (int i = 0; i < c->n; ++i) {
            k.b[3 * i] = rows[i][0];
            k.b[3 * i + 1] = rows[i][1];
            k.b[3 * i + 2] = 0;
        }
        /* encode n in a spare byte of the first padding? Use trailing byte. */
        if (CAND_BYTES - 1 >= c->n * 3)
            k.b[CAND_BYTES - 1] = (uint8_t)c->n;
        if (!have || cand_cmp(&k, &best) < 0) { best = k; have = true; }
    }
    *key = best;
}

typedef struct {
    int i, j, dir; /* dir from i to j */
} Edge;
static int build_edges(const Shape *s, Edge *e) {
    static const int dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
    int ne = 0;
    for (int i = 0; i < s->n; ++i) {
        for (int j = i + 1; j < s->n; ++j) {
            for (int d = 0; d < 4; ++d) {
                if (s->c[i].x + dx[d] == s->c[j].x &&
                    s->c[i].y + dy[d] == s->c[j].y) {
                    e[ne++] = (Edge){i, j, d};
                    break;
                }
                if (s->c[j].x + dx[d] == s->c[i].x &&
                    s->c[j].y + dy[d] == s->c[i].y) {
                    /* dir from i to j is (d+2)&3 */
                    e[ne++] = (Edge){i, j, (d + 2) & 3};
                    break;
                }
            }
        }
    }
    return ne;
}
static unsigned cand_arm(const AltConfig *cfg, uint8_t type, uint8_t orient,
                         int dir) {
    AltSite s = {.type = type, .orient = orient};
    return alt_arm_at(cfg, &s, dir);
}
static unsigned cand_weight(const AltConfig *cfg, uint8_t ta, uint8_t oa,
                            int dir, uint8_t tb, uint8_t ob) {
    return alt_bond_weight(cfg, ta, oa, dir, tb, ob);
}

typedef struct {
    CandKey *v;
    size_t n, cap;
} KeyVec;
static bool kv_push(KeyVec *kv, const CandKey *k) {
    if (kv->n == kv->cap) {
        size_t nc = kv->cap ? kv->cap * 2 : 4096;
        CandKey *nv = realloc(kv->v, nc * sizeof *nv);
        if (!nv) return false;
        kv->v = nv; kv->cap = nc;
    }
    kv->v[kv->n++] = *k;
    return true;
}

typedef struct {
    const Shape *shape;
    int ne;
    Edge *edges;
    const AltConfig *cfg;
    int allowed_n[8];
    uint8_t allowed_t[8][16], allowed_o[8][16];
    uint8_t cur_t[8], cur_o[8];
    KeyVec *keys;
    size_t assignments, connected_assignments, failed_oom;
    uint64_t bond_subsets;
    int cell_order[8];
} Enumer;

static bool has_neighbour_dir(const Shape *s, int i, int d) {
    static const int dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
    int x = s->c[i].x + dx[d], y = s->c[i].y + dy[d];
    for (int j = 0; j < s->n; ++j)
        if (s->c[j].x == x && s->c[j].y == y) return true;
    return false;
}
static void enum_finish(Enumer *e, const unsigned *w) {
    int n = e->shape->n, ne = e->ne;
    unsigned comp_mask = 0;
    for (int k = 0; k < ne; ++k)
        if (w[k]) comp_mask |= (1u << k);
    if (!comp_mask) return;
    /* connectivity of compatible graph */
    int seen = 1, stack[8], sp = 0;
    stack[sp++] = 0;
    while (sp) {
        int u = stack[--sp];
        for (int k = 0; k < ne; ++k) {
            if (!(comp_mask & (1u << k))) continue;
            int v = -1;
            if (e->edges[k].i == u) v = e->edges[k].j;
            else if (e->edges[k].j == u) v = e->edges[k].i;
            if (v >= 0 && !(seen & (1 << v))) {
                seen |= 1 << v; stack[sp++] = v;
            }
        }
    }
    if (seen != (1 << n) - 1) return;
    e->connected_assignments++;
    /* enumerate non-empty bond subsets of compatible edges that are
       connected on all n vertices (unit weights since grid adjacency). */
    int m = 0, ci[8];
    for (int k = 0; k < ne; ++k)
        if (comp_mask & (1u << k)) ci[m++] = k;
    for (unsigned sub = 1; sub < (1u << m); ++sub) {
        int deg[8] = {0};
        bool ok = true;
        for (int k = 0; k < m && ok; ++k) {
            if (!(sub & (1u << k))) continue;
            Edge ed = e->edges[ci[k]];
            deg[ed.i]++; deg[ed.j]++;
            if ((unsigned)deg[ed.i] > alt_valence(e->cfg, e->cur_t[ed.i]) ||
                (unsigned)deg[ed.j] > alt_valence(e->cfg, e->cur_t[ed.j]))
                ok = false;
        }
        if (!ok) continue;
        int s2 = 1, st[8], sp2 = 0;
        st[sp2++] = 0;
        while (sp2) {
            int u = st[--sp2];
            for (int k = 0; k < m; ++k) {
                if (!(sub & (1u << k))) continue;
                Edge ed = e->edges[ci[k]];
                int v = -1;
                if (ed.i == u) v = ed.j;
                else if (ed.j == u) v = ed.i;
                if (v >= 0 && !(s2 & (1 << v))) {
                    s2 |= 1 << v; st[sp2++] = v;
                }
            }
        }
        if (s2 != (1 << n) - 1) continue;
        Cfg c;
        c.n = n;
        for (int i = 0; i < n; ++i) {
            c.pos[i] = e->shape->c[i];
            c.type[i] = e->cur_t[i];
            c.orient[i] = e->cur_o[i];
            c.bonds[i] = 0;
        }
        for (int k = 0; k < m; ++k) {
            if (!(sub & (1u << k))) continue;
            Edge ed = e->edges[ci[k]];
            c.bonds[ed.i] |= (uint8_t)(1u << ed.dir);
            c.bonds[ed.j] |= (uint8_t)(1u << ((ed.dir + 2) & 3));
        }
        CandKey key;
        cfg_key(&c, &key);
        if (!kv_push(e->keys, &key)) e->failed_oom++;
        e->bond_subsets++;
    }
}
static void enum_cells(Enumer *e, int idx, const unsigned *w) {
    if (idx == e->shape->n) {
        enum_finish(e, w);
        return;
    }
    int cell = e->cell_order[idx];
    for (int a = 0; a < e->allowed_n[cell]; ++a) {
        e->cur_t[cell] = e->allowed_t[cell][a];
        e->cur_o[cell] = e->allowed_o[cell][a];
        unsigned nw[8];
        for (int k = 0; k < e->ne; ++k) nw[k] = 0;
        for (int k = 0; k < e->ne; ++k) {
            const Edge *ed = &e->edges[k];
            bool di = false, dj = false;
            for (int z = 0; z <= idx; ++z) {
                if (e->cell_order[z] == ed->i) di = true;
                if (e->cell_order[z] == ed->j) dj = true;
            }
            if (di && dj) {
                nw[k] = cand_weight(e->cfg, e->cur_t[ed->i], e->cur_o[ed->i],
                                    ed->dir, e->cur_t[ed->j], e->cur_o[ed->j]);
            } else nw[k] = 0;
        }
        enum_cells(e, idx + 1, nw);
    }
}

static size_t collect_keys_n(const AltConfig *cfg, const ShapeList *shapes,
                             int n, KeyVec *keys) {
    size_t before = keys->n;
    for (int si = 0; si < shapes->n; ++si) {
        const Shape *s = &shapes->v[si];
        if (s->n != n) continue;
        Edge edges[8];
        int ne = build_edges(s, edges);
        Enumer e;
        memset(&e, 0, sizeof e);
        e.shape = s; e.ne = ne; e.edges = edges; e.cfg = cfg;
        e.keys = keys;
        for (int i = 0; i < n; ++i) e.cell_order[i] = i;
        for (int i = 0; i < n; ++i) {
            e.allowed_n[i] = 0;
            for (uint8_t t = 1; t < ALT_TYPE_COUNT; ++t) {
                for (uint8_t o = 0; o < 4; ++o) {
                    bool touch = false;
                    for (int d = 0; d < 4; ++d)
                        if (has_neighbour_dir(s, i, d) &&
                            cand_arm(cfg, t, o, d)) { touch = true; break; }
                    if (!touch) continue;
                    e.allowed_t[i][e.allowed_n[i]] = t;
                    e.allowed_o[i][e.allowed_n[i]] = o;
                    e.allowed_n[i]++;
                }
            }
        }
        unsigned w0[8] = {0};
        enum_cells(&e, 0, w0);
        if (e.failed_oom)
            fprintf(stderr, "alt-search: fallo de memoria en censo\n");
    }
    size_t count = keys->n - before;
    if (count > 1) qsort(&keys->v[before], count, sizeof(CandKey), cand_cmp);
    size_t u = before;
    for (size_t k = before; k < keys->n; ++k) {
        if (u > before && !memcmp(keys->v[k].b, keys->v[u - 1].b, CAND_BYTES))
            continue;
        keys->v[u++] = keys->v[k];
    }
    keys->n = u;
    return keys->n - before;
}
static void key_to_cfg(const CandKey *key, Cfg *c) {
    memset(c, 0, sizeof *c);
    c->n = key->b[CAND_BYTES - 1];
    for (int i = 0; i < c->n; ++i) {
        uint32_t v = (uint32_t)key->b[3 * i] |
                     ((uint32_t)key->b[3 * i + 1] << 8);
        c->pos[i].x = (int)(v & 7);
        c->pos[i].y = (int)((v >> 3) & 7);
        c->type[i] = (uint8_t)((v >> 6) & 7);
        c->orient[i] = (uint8_t)((v >> 9) & 3);
        c->bonds[i] = (uint8_t)((v >> 11) & 15);
    }
}
static void census_run(const AltConfig *cfg, int max_n, FILE *out) {
    ShapeList shapes;
    if (!gen_polyominoes(max_n, &shapes)) {
        fprintf(stderr, "alt-search: sin memoria para polinomios\n");
        return;
    }
    KeyVec keys;
    memset(&keys, 0, sizeof keys);
    for (int n = 2; n <= max_n; ++n) {
        size_t before = keys.n;
        size_t unique = collect_keys_n(cfg, &shapes, n, &keys);
        uint64_t by_degree[5] = {0}, by_edges[9] = {0}, by_cycles[5] = {0};
        uint64_t total_edges = 0, sum_potential = 0;
        for (size_t k = before; k < keys.n; ++k) {
            Cfg c;
            key_to_cfg(&keys.v[k], &c);
            int deg[8] = {0}, maxd = 0, edges_count = 0;
            uint32_t pot = 0;
            for (int i = 0; i < c.n; ++i) {
                deg[i] = (int)alt_site_degree(c.bonds[i]);
                if (deg[i] > maxd) maxd = deg[i];
                edges_count += deg[i];
                for (int d = 0; d < 4; ++d) {
                    if (!(c.bonds[i] & (1u << d))) continue;
                    int nx = c.pos[i].x + (d == 1 ? 1 : d == 3 ? -1 : 0);
                    int ny = c.pos[i].y + (d == 2 ? 1 : d == 0 ? -1 : 0);
                    for (int j = 0; j < c.n; ++j)
                        if (c.pos[j].x == nx && c.pos[j].y == ny && i < j)
                            pot += cand_weight(cfg, c.type[i], c.orient[i], d,
                                               c.type[j], c.orient[j]);
                }
            }
            edges_count /= 2;
            int cycles = edges_count - c.n + 1;
            if (cycles < 0) cycles = 0;
            total_edges += (uint64_t)edges_count;
            sum_potential += pot;
            by_degree[maxd < 5 ? maxd : 4]++;
            if (edges_count < 9) by_edges[edges_count]++;
            if (cycles < 5) by_cycles[cycles]++;
        }
        fprintf(out, "%d,%zu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,"
                "%llu,%.3f,%.3f\n",
                n, unique,
                (unsigned long long)by_degree[2],
                (unsigned long long)by_degree[3],
                (unsigned long long)by_degree[4],
                (unsigned long long)by_edges[1], (unsigned long long)by_edges[2],
                (unsigned long long)by_edges[3], (unsigned long long)by_edges[4],
                (unsigned long long)by_edges[5],
                (unsigned long long)by_cycles[0],
                (unsigned long long)by_cycles[1],
                unique ? (double)total_edges / (double)unique : 0.0,
                unique ? (double)sum_potential / (double)unique : 0.0);
    }
    free(keys.v);
    free(shapes.v);
}


/* ---- phase-22 evaluation harness (external instrument) ---- */
static uint64_t lcg_next(uint64_t *st) {
    *st = *st * UINT64_C(6364136223846793005) + UINT64_C(1442695040888963407);
    return *st >> 33;
}
typedef struct {
    int max_n;
    ShapeList shapes;
} ShapesCache;

static AltConfig eval_config(int selective, bool flow, bool excite) {
    AltConfig cfg;
    alt_config_default(&cfg);
    cfg.width = cfg.height = 24;
    cfg.arms = true;
    cfg.arm_valence = true;
    cfg.affinity = true;
    cfg.potential = true;
    cfg.branched = !selective;
    cfg.selective = selective;
    cfg.alignment = true;
    cfg.catalysis = true;
    cfg.chemistry = true;
    cfg.transport = true;
    cfg.thermal = true;
    cfg.group_move = true;
    cfg.structural_dynamics = true;
    cfg.barrier_form = 0;
    cfg.barrier_break = 3;
    cfg.form_rate = 20;
    cfg.break_rate = 3;
    cfg.move_rate = 15;
    cfg.chem_rate = 20;
    cfg.rotate_rate = 0;
    cfg.supply = flow;
    cfg.sink = flow;
    cfg.supply_excite = excite;
    cfg.supply_free_only = true;
    cfg.reservoir = flow ? 300 : 0;
    cfg.supply_rate = 2;
    cfg.supply_period = 1;
    cfg.sink_rate = 1;
    cfg.sink_period = 2;
    cfg.step_audit = true;
    return cfg;
}

/* Place a canonical configuration at the centre of w.  Bonds are formed
   through alt_try_bond (potential ledger stays exact). */
static bool place_fixture(AltWorld *w, const Cfg *c, bool prebond, int *cx_out,
                          int *cy_out) {
    int minx = 1 << 20, miny = 1 << 20, maxx = -(1 << 20), maxy = -(1 << 20);
    for (int i = 0; i < c->n; ++i) {
        if (c->pos[i].x < minx) minx = c->pos[i].x;
        if (c->pos[i].y < miny) miny = c->pos[i].y;
        if (c->pos[i].x > maxx) maxx = c->pos[i].x;
        if (c->pos[i].y > maxy) maxy = c->pos[i].y;
    }
    int cx = w->width / 2 - (minx + maxx) / 2;
    int cy = w->height / 2 - (miny + maxy) / 2;
    if (cx_out) *cx_out = cx;
    if (cy_out) *cy_out = cy;
    for (int i = 0; i < c->n; ++i) {
        int x = cx + c->pos[i].x, y = cy + c->pos[i].y;
        if (x < 1 || y < 1 || x >= w->width - 1 || y >= w->height - 1)
            return false;
        AltSite *s = &w->sites[(size_t)y * w->width + x];
        *s = (AltSite){.heat = 2, .type = c->type[i],
                       .orient = c->orient[i], .charge = 0};
    }
    if (!prebond) return true;
    for (int i = 0; i < c->n; ++i) {
        for (int d = 0; d < 4; ++d) {
            if (!(c->bonds[i] & (1u << d))) continue;
            int x = cx + c->pos[i].x, y = cy + c->pos[i].y;
            const AltSite *sa = &w->sites[(size_t)y * w->width + x];
            if (sa->bonds & (1u << d)) continue;
            if (!alt_try_bond(w, x, y, d)) return false;
        }
    }
    return true;
}
/* Deterministic free-matter ring, identical across candidates for a seed. */
static void place_ring(AltWorld *w, int cx, int cy, int density_permille,
                       uint64_t seed, uint64_t layout_salt) {
    uint64_t st = seed * UINT64_C(0x9e3779b97f4a7c15) + layout_salt;
    for (int oy = -9; oy <= 9; ++oy) {
        for (int ox = -9; ox <= 9; ++ox) {
            int ax = ox < 0 ? -ox : ox, ay = oy < 0 ? -oy : oy;
            int cheb = ax > ay ? ax : ay;
            if (cheb < 4 || cheb > 9) continue;
            if ((ox + oy) & 1) continue;
            if ((int)(lcg_next(&st) % 1000) >= density_permille) continue;
            int x = cx + ox, y = cy + oy;
            if (x < 0 || y < 0 || x >= w->width || y >= w->height) continue;
            AltSite *s = &w->sites[(size_t)y * w->width + x];
            if (s->type) continue;
            s->type = (uint8_t)(1 + lcg_next(&st) % 4);
            s->heat = 2;
            s->orient = (uint8_t)(lcg_next(&st) & 3);
        }
    }
}
static bool comp_match(const Cfg *c, const char *comp) {
    int need[ALT_TYPE_COUNT] = {0};
    int len = 0;
    for (const char *q = comp; *q; ++q) {
        if (*q < 'A' || *q > 'D') continue;
        need[*q - 'A' + 1]++;
        len++;
    }
    if (len == 1) {
        int t = comp[0] >= 'A' && comp[0] <= 'D' ? comp[0] - 'A' + 1 : 0;
        if (t <= 0) return false;
        for (int i = 0; i < c->n; ++i)
            if (c->type[i] != t) return false;
        return true;
    }
    if (len != c->n) return false;
    int have[ALT_TYPE_COUNT] = {0};
    for (int i = 0; i < c->n; ++i) have[c->type[i]]++;
    for (int t = 1; t < ALT_TYPE_COUNT; ++t)
        if (have[t] != need[t]) return false;
    return true;
}
static int cfg_class_stats(const Cfg *c, const AltConfig *cfg, int *edges_out,
                           int *cycles_out, int *maxdeg_out, int *pot_out) {
    int edges2 = 0, maxd = 0, pot = 0;
    for (int i = 0; i < c->n; ++i) {
        int dg = (int)alt_site_degree(c->bonds[i]);
        if (dg > maxd) maxd = dg;
        edges2 += dg;
        for (int d = 0; d < 4; ++d) {
            if (!(c->bonds[i] & (1u << d))) continue;
            int nx = c->pos[i].x + (d == 1 ? 1 : d == 3 ? -1 : 0);
            int ny = c->pos[i].y + (d == 2 ? 1 : d == 0 ? -1 : 0);
            for (int j = 0; j < c->n; ++j)
                if (c->pos[j].x == nx && c->pos[j].y == ny && i < j)
                    pot += (int)cand_weight(cfg, c->type[i], c->orient[i], d,
                                            c->type[j], c->orient[j]);
        }
    }
    *edges_out = edges2 / 2;
    *cycles_out = edges2 / 2 - c->n + 1;
    if (*cycles_out < 0) *cycles_out = 0;
    *maxdeg_out = maxd;
    *pot_out = pot;
    return 0;
}
/* Select up to budget candidates of size n and composition (stratified by
   geometry class) from the exact realizable census. */
static size_t select_candidates(const AltConfig *cfg, const ShapeList *shapes,
                                int n, const char *comp, size_t budget,
                                CandKey **out) {
    KeyVec keys;
    memset(&keys, 0, sizeof keys);
    collect_keys_n(cfg, shapes, n, &keys);
    bool *used = calloc(keys.n ? keys.n : 1, sizeof(bool));
    bool *class_taken = calloc(keys.n ? keys.n : 1, sizeof(bool));
    CandKey *sel = malloc((budget ? budget : 1) * sizeof *sel);
    size_t sn = 0;
    if (!used || !class_taken || !sel) {
        free(used); free(class_taken); free(sel); free(keys.v);
        *out = NULL; return 0;
    }
    /* pass 1: first matching candidate per (maxdeg,edges,cycles) class */
    for (size_t k = 0; k < keys.n && sn < budget; ++k) {
        Cfg c;
        key_to_cfg(&keys.v[k], &c);
        if (!comp_match(&c, comp)) continue;
        int e, cy, md, po;
        cfg_class_stats(&c, cfg, &e, &cy, &md, &po);
        bool seen = false;
        for (size_t j = 0; j < sn; ++j) {
            Cfg d;
            key_to_cfg(&sel[j], &d);
            int e2, cy2, md2, po2;
            cfg_class_stats(&d, cfg, &e2, &cy2, &md2, &po2);
            if (e == e2 && cy == cy2 && md == md2) { seen = true; break; }
        }
        if (!seen) {
            sel[sn++] = keys.v[k];
            used[k] = true;
            class_taken[k] = true;
        }
    }
    /* pass 2: fill remaining budget in canonical order */
    for (size_t k = 0; k < keys.n && sn < budget; ++k) {
        if (used[k]) continue;
        Cfg c;
        key_to_cfg(&keys.v[k], &c);
        if (!comp_match(&c, comp)) continue;
        sel[sn++] = keys.v[k];
        used[k] = true;
    }
    free(used); free(class_taken); free(keys.v);
    *out = sel;
    return sn;
}

static int eval_run(const AltConfig *base, const Cfg *cand, int cand_idx,
                    int steps, uint64_t seed, int density, uint64_t disturb_at,
                    uint64_t disturb_count, FILE *out) {
    AltConfig cfg = *base;
    AltWorld w;
    if (!alt_world_init(&w, &cfg)) return 1;
    int cx = 0, cy = 0;
    bool placed = place_fixture(&w, cand, true, &cx, &cy);
    if (!placed) { alt_world_free(&w); return 1; }
    uint32_t cells[8];
    for (int i = 0; i < cand->n; ++i)
        cells[i] = (uint32_t)((size_t)(cy + cand->pos[i].y) *
                              (size_t)w.width + (size_t)(cx + cand->pos[i].x));
    int32_t *cbuf = malloc((size_t)cand->n * sizeof(int32_t));
    uint64_t cand_sig = cbuf ? alt_canonical_sig(&w, cells, cand->n, cbuf,
                                                 (size_t)cand->n) : 0;
    free(cbuf);
    place_ring(&w, w.width / 2, w.height / 2, density, seed, 0);
    alt_rebase(&w);
    AltObserver *obs = alt_observer_create();
    if (obs) alt_observer_update(obs, &w);
    bool audit = true;
    for (int step = 0; step < steps; ++step) {
        if (disturb_at && disturb_count && w.tick + 1 == disturb_at) {
            if (!alt_disturb(&w, (uint32_t)disturb_count)) {
                audit = false; break;
            }
        }
        if (!alt_step(&w)) { audit = false; break; }
        if (obs) alt_observer_update(obs, &w);
    }
    if (audit && !alt_audit(&w, NULL)) audit = false;
    AltSnapshot m;
    alt_measure(&w, &m);
    int64_t total = alt_total_energy(&w, NULL);
    AltObserverSummary os;
    memset(&os, 0, sizeof os);
    if (obs) alt_observer_summary(obs, &os);
    /* Is the exact candidate signature present at the end? */
    AltStructDesc descs[2048];
    int nd = alt_observe_components(&w, descs, 2048);
    bool candidate_present = false;
    for (int i = 0; i < nd; ++i)
        if (descs[i].size == cand->n && descs[i].sig == cand_sig) {
            candidate_present = true; break;
        }
    int e0, cyc0, md0, po0;
    cfg_class_stats(cand, &cfg, &e0, &cyc0, &md0, &po0);
    const AltCounters *k = &w.counters;
    fprintf(out,
            "%d,%d,%d,%d,%d,%d,%d,%llu,%d,%d,%llu,"
            "%d,%d,%d,%d,%d,%d,%d,%d,"
            "%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,"
            "%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,"
            "%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,"
            "%d,%llu\n",
            cand_idx, cand->n, e0, cyc0, md0, po0, steps,
            (unsigned long long)seed, density, disturb_count ? 1 : 0,
            (unsigned long long)disturb_count,
            m.groups, m.largest, m.bonded_sites, m.edges, m.cycles,
            m.max_degree, m.distinct_sigs, candidate_present ? 1 : 0,
            (unsigned long long)m.occupied,
            (unsigned long long)m.charge_in_groups,
            (unsigned long long)m.charge_in_free,
            (unsigned long long)m.heat, (unsigned long long)m.charge,
            (unsigned long long)m.internal,
            (unsigned long long)m.potential,
            (unsigned long long)total,
            (unsigned long long)k->chem_incorporate,
            (unsigned long long)k->chem_release,
            (unsigned long long)k->chem_transfer_from_free,
            (unsigned long long)k->chem_transfer,
            (unsigned long long)k->charge_free_to_group,
            (unsigned long long)k->chem_free_reaction,
            (unsigned long long)k->chem_catalyzed,
            (unsigned long long)k->charge_spent_bonds,
            (unsigned long long)k->charge_spent_move,
            (unsigned long long)k->charge_to_chem,
            (unsigned long long)k->bond_form,
            (unsigned long long)k->bond_break,
            (unsigned long long)os.track_created,
            (unsigned long long)os.track_ended,
            (unsigned long long)os.track_preserved,
            (unsigned long long)os.track_moved,
            (unsigned long long)os.track_rotated,
            (unsigned long long)os.track_new_related,
            (unsigned long long)os.track_new_related_later,
            (unsigned long long)os.original_survivors,
            (unsigned long long)os.new_structures,
            audit ? 1 : 0, (unsigned long long)alt_hash(&w));
    alt_observer_free(obs);
    alt_world_free(&w);
    return audit ? 0 : 1;
}

static void eval_header(FILE *out) {
    fputs("candidate,size,edges,cycles,max_degree,potential,steps,seed,density,"
          "perturbed,disturb_count,groups,largest,bonded_sites,edges_final,"
          "cycles_final,max_degree_final,distinct_sigs,candidate_present,"
          "occupied,charge_in_groups,charge_in_free,heat,charge,internal,"
          "potential_final,energy_total,chem_incorporate,chem_release,"
          "chem_transfer_from_free,chem_transfer,charge_free_to_group,"
          "chem_free_reaction,chem_catalyzed,charge_spent_bonds,"
          "charge_spent_move,charge_to_chem,bond_form,bond_break,"
          "obs_track_created,obs_track_ended,obs_track_preserved,"
          "obs_track_moved,obs_track_rotated,obs_track_new_related,"
          "obs_track_new_related_later,obs_original_survivors,"
          "obs_new_structures,audit_ok,hash\n", out);
}

static int evaluate_mode(int argc, char **argv) {
    int n = 5, steps = 60, seeds = 2, density = 350;
    size_t budget = 12;
    bool selective = false, flow = true, excite = true;
    uint64_t disturb_at = 0, disturb_count = 0;
    const char *comp = "D", *out_path = NULL;
    for (int i = 2; i < argc; ++i) {
        const char *a = argv[i];
        long long v = 0;
        if (!strcmp(a, "--selective")) { selective = true; continue; }
        if (!strcmp(a, "--branched")) { selective = false; continue; }
        if (!strcmp(a, "--no-flow")) { flow = false; continue; }
        if (!strcmp(a, "--flow")) { flow = true; continue; }
        if (!strcmp(a, "--no-excite")) { excite = false; continue; }
        if (!strcmp(a, "--excite")) { excite = true; continue; }
        if (!strcmp(a, "--composition")) { if (++i >= argc) return 2;
            comp = argv[i]; continue; }
        if (!strcmp(a, "--out")) { if (++i >= argc) return 2;
            out_path = argv[i]; continue; }
        if (++i >= argc || !parse_num(argv[i], &v)) return 2;
        if (!strcmp(a, "--size")) n = (int)v;
        else if (!strcmp(a, "--steps")) steps = (int)v;
        else if (!strcmp(a, "--seeds")) seeds = (int)v;
        else if (!strcmp(a, "--density")) density = (int)v;
        else if (!strcmp(a, "--budget")) budget = (size_t)(v > 0 ? v : 1);
        else if (!strcmp(a, "--disturb-at")) disturb_at = (uint64_t)v;
        else if (!strcmp(a, "--disturb-count")) disturb_count = (uint64_t)v;
        else return 2;
    }
    if (n < 2 || n > CAND_MAX || steps < 0 || seeds < 1) return 2;
    ShapesCache sc;
    memset(&sc, 0, sizeof sc);
    sc.max_n = n;
    if (!gen_polyominoes(n, &sc.shapes)) return 2;
    AltConfig cfg = eval_config(selective ? 1 : 0, flow, excite);
    CandKey *sel = NULL;
    size_t sn = select_candidates(&cfg, &sc.shapes, n, comp, budget, &sel);
    FILE *out = stdout;
    if (out_path) { out = fopen(out_path, "w"); if (!out) return 2; }
    eval_header(out);
    int rc = 0;
    for (size_t ci = 0; ci < sn; ++ci) {
        Cfg c;
        key_to_cfg(&sel[ci], &c);
        for (int s = 1; s <= seeds; ++s)
            rc |= eval_run(&cfg, &c, (int)ci, steps, (uint64_t)s, density,
                           disturb_at, disturb_count, out);
    }
    if (out_path) fclose(out);
    free(sel);
    free(sc.shapes.v);
    return rc;
}

static int assemble_mode(int argc, char **argv) {
    int n = 5, steps = 80, seeds = 2, density = 350;
    bool selective = false, flow = true, excite = false;
    bool seed_on = false, prebond = true;
    const char *comp = "D", *out_path = NULL, *types = "mixed";
    for (int i = 2; i < argc; ++i) {
        const char *a = argv[i];
        long long v = 0;
        if (!strcmp(a, "--selective")) { selective = true; continue; }
        if (!strcmp(a, "--branched")) { selective = false; continue; }
        if (!strcmp(a, "--no-flow")) { flow = false; continue; }
        if (!strcmp(a, "--flow")) { flow = true; continue; }
        if (!strcmp(a, "--no-excite")) { excite = false; continue; }
        if (!strcmp(a, "--excite")) { excite = true; continue; }
        if (!strcmp(a, "--seed")) { seed_on = true; continue; }
        if (!strcmp(a, "--no-prebond")) { prebond = false; continue; }
        if (!strcmp(a, "--composition")) { if (++i >= argc) return 2;
            comp = argv[i]; continue; }
        if (!strcmp(a, "--types")) { if (++i >= argc) return 2;
            types = argv[i]; continue; }
        if (!strcmp(a, "--out")) { if (++i >= argc) return 2;
            out_path = argv[i]; continue; }
        if (++i >= argc || !parse_num(argv[i], &v)) return 2;
        if (!strcmp(a, "--size")) n = (int)v;
        else if (!strcmp(a, "--steps")) steps = (int)v;
        else if (!strcmp(a, "--seeds")) seeds = (int)v;
        else if (!strcmp(a, "--density")) density = (int)v;
        else return 2;
    }
    if (n < 2 || n > CAND_MAX || seeds < 1) return 2;
    ShapesCache sc;
    memset(&sc, 0, sizeof sc);
    if (!gen_polyominoes(n, &sc.shapes)) return 2;
    AltConfig cfg = eval_config(selective ? 1 : 0, flow, excite);
    CandKey *sel = NULL;
    size_t sn = select_candidates(&cfg, &sc.shapes, n, comp, 1, &sel);
    FILE *out = stdout;
    if (out_path) { out = fopen(out_path, "w"); if (!out) return 2; }
    fputs("steps,seed,density,seed_on,prebond,groups,largest,bonded_sites,"
          "edges_final,max_degree_final,branched_sites,distinct_sigs,"
          "candidate_present,obs_initial,obs_final,obs_track_created,"
          "obs_track_ended,obs_track_preserved,obs_track_new_related,"
          "obs_track_new_related_later,obs_history_classes,"
          "chem_incorporate,chem_transfer_from_free,charge_free_to_group,"
          "charge_spent_bonds,charge_spent_move,charge_to_chem,audit_ok,hash\n",
          out);
    int rc = 0;
    for (int s = 1; s <= seeds; ++s) {
        AltConfig c2 = cfg;
        AltWorld w;
        if (!alt_world_init(&w, &c2)) { rc = 1; break; }
        int cx = w.width / 2, cy = w.height / 2;
        uint32_t tcells[8];
        int tn = 0;
        if (seed_on && sn) {
            Cfg c;
            key_to_cfg(&sel[0], &c);
            if (!place_fixture(&w, &c, prebond, &cx, &cy)) {
                alt_world_free(&w); rc = 1; break;
            }
            for (int i = 0; i < c.n; ++i)
                tcells[tn++] = (uint32_t)((size_t)(cy + c.pos[i].y) *
                                          (size_t)w.width +
                                          (size_t)(cx + c.pos[i].x));
        }
        uint64_t cand_sig = 0;
        if (tn) {
            int32_t *cbuf = malloc((size_t)tn * sizeof(int32_t));
            if (cbuf) {
                cand_sig = alt_canonical_sig(&w, tcells, tn, cbuf, (size_t)tn);
                free(cbuf);
            }
        }
        uint64_t st = (uint64_t)s * UINT64_C(0x9e3779b97f4a7c15) +
                      UINT64_C(0xabcdef12345);
        int nexp = w.width * w.height;
        for (int k = 0; k < nexp; ++k) {
            AltSite *site = &w.sites[k];
            if (site->type) continue;
            if ((int)(lcg_next(&st) % 1000) >= density) continue;
            uint8_t ty;
            if (!strcmp(types, "AB")) ty = (uint8_t)(1 + lcg_next(&st) % 2);
            else ty = (uint8_t)(1 + lcg_next(&st) % 4);
            site->type = ty;
            site->heat = (uint32_t)(lcg_next(&st) % 5);
            site->orient = (uint8_t)(lcg_next(&st) & 3);
        }
        alt_rebase(&w);
        AltObserver *obs = alt_observer_create();
        if (obs) alt_observer_update(obs, &w);
        bool audit = true;
        for (int step = 0; step < steps; ++step) {
            if (!alt_step(&w)) { audit = false; break; }
            if (obs) alt_observer_update(obs, &w);
        }
        if (audit && !alt_audit(&w, NULL)) audit = false;
        AltSnapshot m;
        alt_measure(&w, &m);
        AltObserverSummary os;
        memset(&os, 0, sizeof os);
        if (obs) alt_observer_summary(obs, &os);
        AltStructDesc descs[2048];
        int nd = alt_observe_components(&w, descs, 2048);
        bool cand_present = false;
        if (tn) {
            for (int i = 0; i < nd; ++i)
                if (descs[i].size == tn && descs[i].sig == cand_sig) {
                    cand_present = true; break;
                }
        }
        int branched_sites = 0;
        for (int i = 0; i < nd; ++i)
            if (descs[i].max_degree >= 3) branched_sites += descs[i].size;
        const AltCounters *k = &w.counters;
        fprintf(out, "%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%llu,%llu,%llu,"
                "%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%d,%llu\n",
                steps, s, density, seed_on ? 1 : 0, prebond ? 1 : 0,
                m.groups, m.largest, m.bonded_sites, m.edges, m.max_degree,
                branched_sites, m.distinct_sigs, cand_present ? 1 : 0,
                (unsigned long long)os.initial_structures,
                (unsigned long long)os.final_structures,
                (unsigned long long)os.track_created,
                (unsigned long long)os.track_ended,
                (unsigned long long)os.track_preserved,
                (unsigned long long)os.track_new_related,
                (unsigned long long)os.track_new_related_later,
                (unsigned long long)os.history_classes,
                (unsigned long long)k->chem_incorporate,
                (unsigned long long)k->chem_transfer_from_free,
                (unsigned long long)k->charge_free_to_group,
                (unsigned long long)k->charge_spent_bonds,
                (unsigned long long)k->charge_spent_move,
                (unsigned long long)k->charge_to_chem,
                audit ? 1 : 0, (unsigned long long)alt_hash(&w));
        alt_observer_free(obs);
        alt_world_free(&w);
        if (!audit) rc = 1;
    }
    if (out_path) fclose(out);
    free(sel);
    free(sc.shapes.v);
    return rc;
}

static void usage(FILE *f) {
    fputs("alt-search (fase 22): instrumento experimental externo\n"
          "Uso: alt-search census [--max-n N] [--selective|--branched]"
          " [--no-affinity] [--out FILE]\n"
          "     alt-search evaluate [--size N] [--composition D|A..]"
          " [--budget K] [--steps T] [--seeds S] [--density P]"
          " [--no-flow] [--no-excite] [--disturb-at T --disturb-count K]"
          " [--selective] [--out FILE]\n"
          "     alt-search assemble [--size N] [--composition D]"
          " [--steps T] [--seeds S] [--density P] [--types mixed|AB]"
          " [--seed] [--no-prebond] [--no-flow] [--no-excite] [--out FILE]\n", f);
}
static bool parse_num(const char *s, long long *out) {
    char *end = NULL;
    if (!s || !*s) return false;
    long long v = strtoll(s, &end, 10);
    if (!end || *end) return false;
    *out = v;
    return true;
}

int main(int argc, char **argv) {
    if (argc < 2) { usage(stderr); return 2; }
    const char *mode = argv[1];
    if (!strcmp(mode, "--help") || !strcmp(mode, "-h")) {
        usage(stdout); return 0;
    }
    if (!strcmp(mode, "census")) {
        AltConfig cfg;
        alt_config_default(&cfg);
        cfg.arms = true;
        cfg.arm_valence = true;
        cfg.affinity = true;
        cfg.potential = true;
        cfg.branched = true;
        cfg.selective = false;
        int max_n = 5;
        const char *out_path = NULL;
        for (int i = 2; i < argc; ++i) {
            const char *a = argv[i];
            if (!strcmp(a, "--branched")) { cfg.branched = true; continue; }
            if (!strcmp(a, "--selective")) {
                cfg.branched = false; cfg.selective = true; continue;
            }
            if (!strcmp(a, "--no-affinity")) { cfg.affinity = false; continue; }
            if (!strcmp(a, "--out")) {
                if (++i >= argc) return 2;
                out_path = argv[i]; continue;
            }
            if (!strcmp(a, "--max-n")) {
                long long v;
                if (++i >= argc || !parse_num(argv[i], &v) ||
                    v < 2 || v > CAND_MAX) return 2;
                max_n = (int)v; continue;
            }
            fprintf(stderr, "opcion desconocida: %s\n", a);
            return 2;
        }
        FILE *out = stdout;
        if (out_path) {
            out = fopen(out_path, "w");
            if (!out) return 2;
        }
        fputs("n,realizable_configs,maxdeg2,maxdeg3,maxdeg4,edges1,edges2,"
              "edges3,edges4,edges5,cycles0,cycles1,mean_edges,mean_potential\n",
              out);
        census_run(&cfg, max_n, out);
        if (out_path) fclose(out);
        return 0;
    }
    if (!strcmp(mode, "evaluate")) return evaluate_mode(argc, argv);
    if (!strcmp(mode, "assemble")) return assemble_mode(argc, argv);
    fprintf(stderr, "modo desconocido: %s\n", mode);
    return 2;
}
