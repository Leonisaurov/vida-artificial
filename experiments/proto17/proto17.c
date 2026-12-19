/* Phase 17 headless comparative prototype (independent of the engine).
 *
 * Modes:
 *   A  legacy-like: type compatibility table (0/1/2), formation pays heat,
 *      break returns heat, no directional state.
 *   B  potential bond energy: type compatibility, formation lowers potential
 *      and releases heat, break needs the equivalent energy plus a separate
 *      activation threshold; no directional state.
 *   C  directional affinities: discrete orientations (4 arms, values 0/1/2),
 *      engine-like heat cost; bonds only where facing arms are compatible.
 *   D  combination: directional affinities plus the potential model of B.
 *
 * Every mode keeps an exact integer ledger:
 *   engine-like (A, C): total = internal + heat + charge + bond_energy
 *   potential  (B, D): total = internal + heat + charge - bond_energy
 * plus reservoir and removed sink heat.  No cycle may create energy or turn
 * dispersed heat into usable charge; supply is the only external source and
 * it always decreases the reservoir exactly.  Sinks only remove heat into an
 * accounted exit.  All mechanisms are local and bounded.
 */
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define P17_MAX_W 256
#define P17_MAX_H 256
#define P17_CHARGE_MAX 15
#define P17_MAX_HEAT 1000000000u

typedef struct {
    uint32_t heat;
    uint8_t type;   /* 0 empty, 1..4 */
    uint8_t bonds;  /* N=1,E=2,S=4,W=8 */
    uint8_t charge;
    uint8_t orient; /* 0..3 discrete rotation */
    uint8_t arms;   /* 2 bits per direction: N,E,S,W */
    uint8_t pad;
} P17Site;

typedef struct {
    int w, h;
    P17Site *sites;
    uint64_t rng;
    int mode;             /* 0=A,1=B,2=C,3=D */
    bool directional;
    bool potential;
    uint32_t barrier_form;
    uint32_t barrier_break;
    uint64_t reservoir;
    uint64_t initial_reservoir;
    uint64_t supplied;
    uint64_t sink_out;
    uint64_t supply_attempts, rej_zone, rej_ineligible, rej_bonded,
             rej_full, rej_bonded_supply;
    int supply_zone;      /* 0 all, 1 left, 2 right */
    uint32_t supply_rate, supply_period;
    uint32_t sink_rate, sink_period;
    uint64_t supply_done, sink_done;
    /* counters */
    uint64_t bond_form, bond_break, form_rej_incompat, form_rej_barrier,
             form_rej_heat, break_rej_heat, break_rej_barrier,
             rotations, reject_supply_zone, reject_supply_bonded_supply;
    uint64_t charge_to_bond;
    /* energy ledger */
    int64_t initial_total;
    bool energy_ok, charge_ok;
    /* metric series */
    int32_t bonded_series[4096];
    int32_t max_series[4096];
    int32_t charge_group_series[4096];
    int nseries;
    int32_t sampled_frames_with_charge;
    uint8_t *first_bonded, *prev_bonded;
    int64_t groups_sum, max_groups, max_sigs, turnover_sum;
    int64_t samples, active_frames, first_bonded_count;
    int64_t still_bonded_final, ever_bonded_turnover;
} P17;

static const int8_t DX[4] = {0, 1, 0, -1};
static const int8_t DY[4] = {-1, 0, 1, 0};
static const uint8_t BIT[4] = {1, 2, 4, 8};

static const uint8_t BASE_ARMS[5][4] = {
    {0, 0, 0, 0},
    {2, 0, 0, 0},
    {1, 1, 0, 0},
    {2, 1, 1, 0},
    {2, 2, 1, 1},
};
static const uint16_t INTERNAL[5] = {0, 3, 1, 3, 4};
static const uint8_t VALENCE[5] = {0, 1, 1, 2, 3};

static uint64_t rng_next(P17 *p) {
    uint64_t x = p->rng;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    p->rng = x;
    return x * 2685821657736338717ull;
}
static uint32_t rng_b(P17 *p, uint32_t n) {
    return n ? (uint32_t)(rng_next(p) % n) : 0;
}
static bool rng_pct(P17 *p, uint32_t pct) {
    return pct > 0 && rng_b(p, 100) < pct;
}

static uint8_t arms_of(int type, uint8_t orient) {
    if (type < 1 || type > 4) return 0;
    uint8_t out = 0;
    for (int d = 0; d < 4; ++d) {
        uint8_t a = BASE_ARMS[type][(d + orient) & 3];
        out |= (uint8_t)(a << (2 * d));
    }
    return out;
}
static uint8_t arm_get(const P17Site *s, int d) {
    return (uint8_t)((s->arms >> (2 * d)) & 3u);
}
static int degree(uint8_t bonds) {
    int n = 0;
    for (int d = 0; d < 4; ++d) if (bonds & BIT[d]) ++n;
    return n;
}
static int valence(const P17 *p, uint8_t type) {
    if (p->directional) {
        int n = 0;
        for (int d = 0; d < 4; ++d) if (BASE_ARMS[type][d]) ++n;
        return n;
    }
    return VALENCE[type];
}
/* Compatibility and bond energy between site at (x,y) facing direction d and
   its neighbour.  Non-directional modes use the legacy compatibility table;
   directional modes require both facing arms to be present and compatible. */
static unsigned pair_energy(const P17 *p, const P17Site *a, int d,
                            const P17Site *b) {
    if (!a->type || !b->type) return 0;
    if (p->directional) {
        uint8_t aa = arm_get(a, d);
        uint8_t bb = arm_get(b, (d + 2) & 3);
        if (!aa || !bb) return 0;
        unsigned diff = aa > bb ? aa - bb : bb - aa;
        if (diff > 1) return 0;
        return aa < bb ? aa : bb; /* 1 with 1/2 -> 1; 2 with 2 -> 2 */
    }
    uint8_t ta = a->type, tb = b->type;
    if ((ta == 1 && tb == 2) || (ta == 2 && tb == 1) ||
        (ta == 3 && tb == 4) || (ta == 4 && tb == 3))
        return 2;
    if ((ta == 1 && tb == 1) || (ta == 2 && tb == 2) ||
        (ta == 4 && tb == 4))
        return 0;
    return 1;
}

static bool neighbor(const P17 *p, int x, int y, int d, int *nx, int *ny) {
    int xx = x + DX[d], yy = y + DY[d];
    if (xx < 0 || yy < 0 || xx >= p->w || yy >= p->h) return false;
    *nx = xx; *ny = yy;
    return true;
}

/* Energy ledger: internal + heat + charge + sign*bond_energy + reservoir +
   sink_out.  sign = +1 for engine-like modes, -1 for potential modes. */
static int64_t total_energy(const P17 *p, int64_t *bond_energy_out) {
    int64_t internal = 0, heat = 0, charge = 0, bond = 0;
    for (int y = 0; y < p->h; ++y) {
        for (int x = 0; x < p->w; ++x) {
            const P17Site *s = &p->sites[y * p->w + x];
            if (!s->type) continue;
            internal += INTERNAL[s->type];
            heat += s->heat;
            charge += s->charge;
            /* count east and south bonds once */
            for (int q = 0; q < 2; ++q) {
                int d = q == 0 ? 1 : 2;
                if (!(s->bonds & BIT[d])) continue;
                int nx, ny;
                if (!neighbor(p, x, y, d, &nx, &ny)) continue;
                bond += pair_energy(p, s, d, &p->sites[ny * p->w + nx]);
            }
        }
    }
    if (bond_energy_out) *bond_energy_out = bond;
    int64_t sign = p->potential ? -1 : 1;
    return internal + heat + charge + sign * bond +
           (int64_t)p->reservoir + (int64_t)p->sink_out;
}

static bool check_energy(P17 *p, int64_t *bond_out) {
    int64_t bond = 0;
    int64_t now = total_energy(p, &bond);
    if (bond_out) *bond_out = bond;
    if (now != p->initial_total) return false;
    /* Charge identity: no rule creates or destroys charge except supply. */
    int64_t charge = 0;
    for (int i = 0; i < p->w * p->h; ++i)
        if (p->sites[i].type) charge += p->sites[i].charge;
    if (charge + (int64_t)p->charge_to_bond != (int64_t)p->supplied)
        return false;
    return true;
}

/* ---- bond operations ---- */
static bool try_bond(P17 *p, int x, int y, int d) {
    int nx, ny;
    if (!neighbor(p, x, y, d, &nx, &ny)) return false;
    P17Site *a = &p->sites[y * p->w + x];
    P17Site *b = &p->sites[ny * p->w + nx];
    if (!a->type || !b->type) return false;
    if (a->bonds & BIT[d]) return false;
    if (degree(a->bonds) >= valence(p, a->type)) {
        ++p->form_rej_incompat; return false;
    }
    if (degree(b->bonds) >= valence(p, b->type)) {
        ++p->form_rej_incompat; return false;
    }
    unsigned w = pair_energy(p, a, d, b);
    if (!w) { ++p->form_rej_incompat; return false; }
    if (p->potential) {
        /* Formation lowers potential, releasing w heat; activation threshold
           is a separate local availability condition (borrowed heat, not
           consumed). */
        if (a->heat < p->barrier_form) { ++p->form_rej_barrier; return false; }
        if (a->heat + w > P17_MAX_HEAT) { ++p->form_rej_heat; return false; }
        a->heat += w;
    } else {
        /* Engine-like: the bond is paid from local heat or usable charge. */
        bool use_charge = a->charge >= w;
        if (!use_charge && a->heat < w) { ++p->form_rej_heat; return false; }
        if (use_charge) {
            a->charge = (uint8_t)(a->charge - w);
            p->charge_to_bond += w;
        } else a->heat -= w;
    }
    a->bonds |= BIT[d];
    b->bonds |= BIT[(d + 2) & 3];
    ++p->bond_form;
    return true;
}

static bool try_break(P17 *p, int x, int y, int d) {
    int nx, ny;
    if (!neighbor(p, x, y, d, &nx, &ny)) return false;
    P17Site *a = &p->sites[y * p->w + x];
    P17Site *b = &p->sites[ny * p->w + nx];
    if (!(a->bonds & BIT[d])) return false;
    unsigned w = pair_energy(p, a, d, b);
    if (!w) return false;
    /* Canonical receiver: lower linear index. */
    P17Site *recv = (y * p->w + x <= ny * p->w + nx) ? a : b;
    if (p->potential) {
        /* Break needs the full equivalent energy plus activation threshold
           as local heat availability. */
        if (recv->heat < p->barrier_break) { ++p->break_rej_barrier; return false; }
        if (recv->heat < w) { ++p->break_rej_heat; return false; }
        recv->heat -= w;
    } else {
        if (recv->heat + w > P17_MAX_HEAT) { ++p->break_rej_heat; return false; }
        recv->heat += w;
    }
    a->bonds &= (uint8_t)~BIT[d];
    b->bonds &= (uint8_t)~BIT[(d + 2) & 3];
    ++p->bond_break;
    return true;
}

static void rotate_free(P17 *p, P17Site *s, int x, int y) {
    if (!p->directional || !s->type) return;
    /* Only isolated (unbonded) particles reorient; this is geometric memory
       with 4 discrete states and no energy change. */
    if (s->bonds) return;
    s->orient = (uint8_t)((s->orient + 1u + rng_b(p, 3)) & 3u);
    s->arms = arms_of(s->type, s->orient);
    ++p->rotations;
    (void)x; (void)y;
}

/* ---- reservoir and sink, using cumulative quotas for slow supply ---- */
static bool zone_contains(int zone, int x, int y, int w, int h) {
    if (zone == 1) return x < w / 2;
    if (zone == 2) return x >= w / 2;
    (void)y; (void)h;
    return true;
}

static int g_allow_bonded = 0;
static void supply_step(P17 *p, uint64_t tick) {
    if (!p->supply_rate) return;
    uint64_t due = (tick * (uint64_t)p->supply_rate) /
                   (p->supply_period ? p->supply_period : 1);
    while (p->supply_done < due) {
        if (!p->reservoir) { p->supply_done = due; break; }
        ++p->supply_done;
        ++p->supply_attempts;
        int x = rng_b(p, (uint32_t)p->w);
        int y = rng_b(p, (uint32_t)p->h);
        if (!zone_contains(p->supply_zone, x, y, p->w, p->h)) {
            ++p->rej_zone;
            ++p->reject_supply_zone;
            continue;
        }
        P17Site *s = &p->sites[y * p->w + x];
        if (!s->type) { ++p->rej_ineligible; continue; }
        /* Free-only means sites without existing bonds; the directional
           prototype does not allow direct supply to bonded structures. */
        if (!g_allow_bonded && s->bonds) {
            ++p->rej_bonded;
            ++p->rej_bonded_supply;
            continue;
        }
        if (s->charge >= P17_CHARGE_MAX) { ++p->rej_full; continue; }
        ++s->charge;
        --p->reservoir;
        ++p->supplied;
    }
}

static void sink_step(P17 *p, uint64_t tick) {
    if (!p->sink_rate) return;
    uint64_t due = (tick * (uint64_t)p->sink_rate) /
                   (p->sink_period ? p->sink_period : 1);
    while (p->sink_done < due) {
        ++p->sink_done;
        int x = rng_b(p, (uint32_t)p->w);
        int y = rng_b(p, (uint32_t)p->h);
        P17Site *s = &p->sites[y * p->w + x];
        if (!s->type || !s->heat) continue;
        if (!zone_contains(2, x, y, p->w, p->h)) continue;
        --s->heat;
        ++p->sink_out;
    }
}

/* ---- group metrics ---- */
typedef struct {
    int groups, largest, bonded_sites, edges, cycles, branched, ring_groups,
        distinct_sigs, charge_in_groups, max_degree;
} P17Metrics;

static uint64_t mix_hash(uint64_t h, uint64_t v) {
    h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
    return h;
}

static void measure(P17 *p, P17Metrics *m) {
    memset(m, 0, sizeof *m);
    int n = p->w * p->h;
    uint8_t *seen = calloc((size_t)n, 1);
    int *queue = malloc((size_t)n * sizeof(int));
    if (!seen || !queue) { free(seen); free(queue); return; }
    uint64_t sigs[2048];
    int nsig = 0;
    for (int start = 0; start < n; ++start) {
        const P17Site *s0 = &p->sites[start];
        if (!s0->type || !s0->bonds || seen[start]) continue;
        int head = 0, tail = 0;
        queue[tail++] = start;
        seen[start] = 1;
        int size = 0, edges_twice = 0, maxdeg = 0, ring = 0;
        uint64_t sig = 1469598103934665603ull;
        while (head < tail) {
            int idx = queue[head++];
            int x = idx % p->w, y = idx / p->w;
            const P17Site *s = &p->sites[idx];
            ++size;
            int dg = degree(s->bonds);
            if (dg > maxdeg) maxdeg = dg;
            edges_twice += dg;
            m->charge_in_groups += s->charge;
            sig = mix_hash(sig, (uint64_t)s->type |
                              ((uint64_t)dg << 8) |
                              ((uint64_t)s->arms << 16));
            for (int d = 0; d < 4; ++d) {
                if (!(s->bonds & BIT[d])) continue;
                int nx, ny;
                if (!neighbor(p, x, y, d, &nx, &ny)) continue;
                int ni = ny * p->w + nx;
                if (!seen[ni]) { seen[ni] = 1; queue[tail++] = ni; }
            }
        }
        int edges = edges_twice / 2;
        int cycles = edges - size + 1;
        if (cycles < 0) cycles = 0;
        if (cycles > 0) ring = 1;
        ++m->groups;
        m->bonded_sites += size;
        m->edges += edges;
        m->cycles += cycles;
        if (ring) ++m->ring_groups;
        if (maxdeg >= 3) ++m->branched;
        if (size > m->largest) m->largest = size;
        if (maxdeg > m->max_degree) m->max_degree = maxdeg;
        sig = mix_hash(sig, (uint64_t)size);
        sig = mix_hash(sig, (uint64_t)edges);
        bool dup = false;
        for (int k = 0; k < nsig; ++k) if (sigs[k] == sig) { dup = true; break; }
        if (!dup && nsig < 2048) sigs[nsig++] = sig;
    }
    m->distinct_sigs = nsig;
    free(seen);
    free(queue);
}

static void sample_metrics(P17 *p) {
    P17Metrics m;
    measure(p, &m);
    int n = p->w * p->h;
    p->groups_sum += m.groups;
    if (m.groups > p->max_groups) p->max_groups = m.groups;
    if (m.distinct_sigs > p->max_sigs) p->max_sigs = m.distinct_sigs;
    if (m.bonded_sites > 0) ++p->active_frames;
    for (int i = 0; i < n; ++i) {
        uint8_t now = p->sites[i].type && p->sites[i].bonds ? 1 : 0;
        if (p->samples == 0) {
            p->first_bonded[i] = now;
            if (now) ++p->first_bonded_count;
        } else if (now != p->prev_bonded[i]) {
            ++p->turnover_sum;
        }
        p->prev_bonded[i] = now;
    }
    ++p->samples;
    if (p->nseries < 4096) {
        p->bonded_series[p->nseries] = m.bonded_sites;
        p->max_series[p->nseries] = m.largest;
        p->charge_group_series[p->nseries] = m.charge_in_groups;
        if (m.charge_in_groups > 0) ++p->sampled_frames_with_charge;
        ++p->nseries;
    }
}

static void parse_mode(P17 *p, char c) {
    switch (c) {
        case 'A': case 'a': p->mode = 0; break;
        case 'B': case 'b': p->mode = 1; break;
        case 'C': case 'c': p->mode = 2; break;
        case 'D': case 'd': p->mode = 3; break;
        default: p->mode = 0; break;
    }
    p->directional = (p->mode == 2 || p->mode == 3);
    p->potential = (p->mode == 1 || p->mode == 3);
}

int main(int argc, char **argv) {
    int size = 32, steps = 400, density = 300, heat0 = 4;
    int form_pct = 10, break_pct = 6, rotate_pct = 20;
    int supply_rate = 1, supply_period = 1, sink_rate = 0, sink_period = 1;
    int supply_zone = 0, every = 40, allow_bonded = 0;
    uint64_t seed = 1, budget = 200;
    uint32_t barrier_form = 1, barrier_break = 1;
    char mode = 'A';
    const char *out = NULL;
    const char *fixture = NULL;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--mode") && i + 1 < argc) mode = argv[++i][0];
        else if (!strcmp(argv[i], "--size") && i + 1 < argc) size = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--steps") && i + 1 < argc) steps = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--density") && i + 1 < argc) density = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--heat") && i + 1 < argc) heat0 = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--seed") && i + 1 < argc) seed = strtoull(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "--budget") && i + 1 < argc) budget = strtoull(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "--supply-rate") && i + 1 < argc) supply_rate = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--supply-period") && i + 1 < argc) supply_period = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--sink-rate") && i + 1 < argc) sink_rate = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--sink-period") && i + 1 < argc) sink_period = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--zone") && i + 1 < argc) {
            const char *z = argv[++i];
            supply_zone = !strcmp(z, "left") ? 1 : !strcmp(z, "right") ? 2 : 0;
        } else if (!strcmp(argv[i], "--barrier-form") && i + 1 < argc)
            barrier_form = (uint32_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--barrier-break") && i + 1 < argc)
            barrier_break = (uint32_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--form") && i + 1 < argc) form_pct = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--break") && i + 1 < argc) break_pct = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--rotate") && i + 1 < argc) rotate_pct = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--every") && i + 1 < argc) every = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--allow-bonded-supply")) allow_bonded = 1;
        else if (!strcmp(argv[i], "--fixture") && i + 1 < argc) fixture = argv[++i];
        else if (!strcmp(argv[i], "--output") && i + 1 < argc) out = argv[++i];
    }
    if (size < 4 || size > P17_MAX_W || steps < 1 || !every) return 2;
    g_allow_bonded = allow_bonded;
    P17 p;
    memset(&p, 0, sizeof p);
    p.w = size; p.h = size;
    p.sites = calloc((size_t)size * (size_t)size, sizeof(P17Site));
    p.first_bonded = calloc((size_t)size * (size_t)size, 1);
    p.prev_bonded = calloc((size_t)size * (size_t)size, 1);
    if (!p.sites || !p.first_bonded || !p.prev_bonded) return 2;
    parse_mode(&p, mode);
    p.rng = seed * 0x9e3779b97f4a7c15ull + 0x1234567ull;
    if (!p.rng) p.rng = 1;
    p.barrier_form = barrier_form;
    p.barrier_break = barrier_break;
    p.reservoir = budget;
    p.initial_reservoir = budget;
    p.supply_zone = supply_zone;
    p.supply_rate = (uint32_t)supply_rate;
    p.supply_period = (uint32_t)(supply_period > 0 ? supply_period : 1);
    p.sink_rate = (uint32_t)sink_rate;
    p.sink_period = (uint32_t)(sink_period > 0 ? sink_period : 1);
    if (fixture) {
        /* Designed positive controls for the measurement machinery: a fixed
           ring, chain or branch placed directly as initial condition.  These
           are never used as spontaneous formation evidence and no rule copies
           a template; dynamics remain local. */
        int cx = p.w / 2, cy = p.h / 2;
        int ringx[8] = {-1, 0, 1, 1, 1, 0, -1, -1};
        int ringy[8] = {-1, -1, -1, 0, 1, 1, 1, 0};
        if (!strcmp(fixture, "ring")) {
            for (int k = 0; k < 8; ++k) {
                int x = cx + ringx[k], y = cy + ringy[k];
                P17Site *s = &p.sites[y * p.w + x];
                s->type = (uint8_t)((k & 1) ? 4 : 3);
                int prevx = cx + ringx[(k + 7) & 7], prevy = cy + ringy[(k + 7) & 7];
                int nextx = cx + ringx[(k + 1) & 7], nexty = cy + ringy[(k + 1) & 7];
                int dx1 = prevx - x, dy1 = prevy - y;
                int dx2 = nextx - x, dy2 = nexty - y;
                for (int d = 0; d < 4; ++d) {
                    if ((DX[d] == dx1 && DY[d] == dy1) ||
                        (DX[d] == dx2 && DY[d] == dy2)) {
                        s->bonds |= BIT[d];
                        s->arms |= (uint8_t)(2u << (2 * d));
                    }
                }
            }
        } else if (!strcmp(fixture, "chain")) {
            for (int k = 0; k < 5; ++k) {
                int x = cx - 2 + k, y = cy;
                P17Site *s = &p.sites[y * p.w + x];
                s->type = (uint8_t)((k & 1) ? 4 : 3);
                if (k > 0) {
                    s->bonds |= BIT[3];
                    s->arms |= (uint8_t)(2u << (2 * 3));
                }
                if (k < 4) {
                    s->bonds |= BIT[1];
                    s->arms |= (uint8_t)(2u << (2 * 1));
                }
            }
        } else if (!strcmp(fixture, "branch")) {
            P17Site *c = &p.sites[cy * p.w + cx];
            c->type = 4;
            for (int k = 0; k < 3; ++k) {
                int d = k == 0 ? 0 : k == 1 ? 1 : 2;
                int x = cx + DX[d], y = cy + DY[d];
                P17Site *s = &p.sites[y * p.w + x];
                s->type = 3;
                c->bonds |= BIT[d];
                c->arms |= (uint8_t)(2u << (2 * d));
                s->bonds |= BIT[(d + 2) & 3];
                s->arms |= (uint8_t)(2u << (2 * ((d + 2) & 3)));
            }
        }
    } else {
        for (int y = 0; y < p.h; ++y) {
            for (int x = 0; x < p.w; ++x) {
                if ((int)rng_b(&p, 1000) < density) {
                    P17Site *s = &p.sites[y * p.w + x];
                    s->type = (uint8_t)(1 + rng_b(&p, 4));
                    s->heat = (uint32_t)rng_b(&p, (uint32_t)(heat0 + 1));
                    s->orient = (uint8_t)rng_b(&p, 4);
                    s->arms = p.directional ? arms_of(s->type, s->orient) : 0;
                }
            }
        }
    }
    p.initial_total = total_energy(&p, NULL);
    p.energy_ok = true;
    p.charge_ok = true;
    int n = p.w * p.h;
    clock_t t0 = clock();
    for (int tick = 1; tick <= steps; ++tick) {
        supply_step(&p, (uint64_t)tick);
        sink_step(&p, (uint64_t)tick);
        /* Local bounded pass: each occupied site gets a few local attempts. */
        for (int k = 0; k < n; ++k) {
            int idx = (int)rng_b(&p, (uint32_t)n);
            int x = idx % p.w, y = idx / p.w;
            P17Site *s = &p.sites[idx];
            if (!s->type) continue;
            if (p.directional && !s->bonds && rng_pct(&p, (uint32_t)rotate_pct))
                rotate_free(&p, s, x, y);
            if (rng_pct(&p, (uint32_t)form_pct)) {
                int d = (int)rng_b(&p, 4);
                try_bond(&p, x, y, d);
            }
            if (s->bonds && rng_pct(&p, (uint32_t)break_pct)) {
                int dirs[4], nd = 0;
                for (int d = 0; d < 4; ++d)
                    if (s->bonds & BIT[d]) dirs[nd++] = d;
                if (nd) try_break(&p, x, y, dirs[rng_b(&p, (uint32_t)nd)]);
            }
        }
        if (!check_energy(&p, NULL)) { p.energy_ok = false; break; }
        if (tick % every == 0 || tick == steps) {
            sample_metrics(&p);
        }
    }
    double elapsed = (double)(clock() - t0) / CLOCKS_PER_SEC;
    P17Metrics m;
    measure(&p, &m);
    int64_t bond = 0;
    int64_t total = total_energy(&p, &bond);
    int64_t internal = 0, heat = 0, charge = 0;
    int occupied = 0;
    for (int i = 0; i < n; ++i) {
        const P17Site *s = &p.sites[i];
        if (!s->type) continue;
        ++occupied;
        internal += INTERNAL[s->type];
        heat += s->heat;
        charge += s->charge;
    }
    /* Post-formation growth baseline: peak of the first quarter samples. */
    int warm = p.nseries / 4;
    if (warm < 1) warm = 1;
    if (warm >= p.nseries) warm = p.nseries - 1;
    int baseline = 0, postmax = 0;
    for (int k = 0; k <= warm; ++k)
        if (p.bonded_series[k] > baseline) baseline = p.bonded_series[k];
    for (int k = warm + 1; k < p.nseries; ++k)
        if (p.bonded_series[k] > postmax) postmax = p.bonded_series[k];
    int final_bonded = p.nseries ? p.bonded_series[p.nseries - 1] : 0;
    int sustained = 0;
    if (p.nseries && final_bonded > baseline) {
        sustained = 1;
        bool exceeded = false;
        for (int k = warm + 1; k < p.nseries; ++k) {
            if (p.bonded_series[k] > baseline) exceeded = true;
            else if (exceeded) { sustained = 0; break; }
        }
    }
    int transient = (postmax > baseline && final_bonded <= baseline) ? 1 : 0;
    for (int i = 0; i < n; ++i) {
        if (p.sites[i].type && p.sites[i].bonds && p.first_bonded[i])
            ++p.still_bonded_final;
    }
    int64_t memory_bytes = (int64_t)n * (int64_t)sizeof(P17Site) +
                           (int64_t)n * 2 +
                           (int64_t)p.nseries * 3 * (int64_t)sizeof(int32_t);
    FILE *f = stdout;
    if (out) f = fopen(out, "w");
    if (!f) f = stdout;
    fprintf(f, "mode,seed,size,steps,density,mode_directional,mode_potential,"
               "occupied,groups,largest,bonded_sites,edges,cycles,branched,"
               "ring_groups,distinct_sigs,charge_in_groups,frames_with_group_charge,"
               "internal,heat,charge,bond_energy,reservoir_final,"
               "initial_reservoir,supplied,sink_out,energy_total,energy_ok,"
               "charge_ok,bond_form,bond_break,form_rej_incompat,"
               "form_rej_barrier,form_rej_heat,break_rej_heat,break_rej_barrier,"
               "rotations,supply_attempts,supply_rej_zone,supply_rej_ineligible,"
               "supply_rej_bonded,supply_rej_full,supply_rejected_zone_count,"
               "supply_rejected_bonded_count,charge_to_bond,growth_baseline_bonded,"
               "growth_post_max_bonded,sustained_bonded_growth,"
               "transient_bonded_growth,barrier_form,barrier_break,"
               "supply_rate,supply_period,sink_rate,sink_period,samples,active_frames,"
               "mean_groups_x100,max_groups,max_distinct_sigs,"
               "bond_turnover_between_samples,first_bonded_sites,"
               "first_sites_still_bonded_final,persistence_x1000,memory_bytes,"
               "runtime_seconds\n");
    fprintf(f, "%c,%llu,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,"
               "%lld,%lld,%lld,%lld,%llu,%llu,%llu,%llu,%lld,%d,%d,"
               "%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,"
               "%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%d,%d,%d,%d,%u,%u,"
               "%u,%u,%u,%u,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%.6f\n",
            mode, (unsigned long long)seed, size, steps, density,
            (int)p.directional, (int)p.potential, occupied, m.groups,
            m.largest, m.bonded_sites, m.edges, m.cycles, m.branched,
            m.ring_groups, m.distinct_sigs, m.charge_in_groups,
            p.sampled_frames_with_charge, (long long)internal,
            (long long)heat, (long long)charge, (long long)bond,
            (unsigned long long)p.reservoir,
            (unsigned long long)p.initial_reservoir,
            (unsigned long long)p.supplied, (unsigned long long)p.sink_out,
            (long long)total, (int)p.energy_ok, (int)p.charge_ok,
            (unsigned long long)p.bond_form,
            (unsigned long long)p.bond_break,
            (unsigned long long)p.form_rej_incompat,
            (unsigned long long)p.form_rej_barrier,
            (unsigned long long)p.form_rej_heat,
            (unsigned long long)p.break_rej_heat,
            (unsigned long long)p.break_rej_barrier,
            (unsigned long long)p.rotations,
            (unsigned long long)p.supply_attempts,
            (unsigned long long)p.rej_zone,
            (unsigned long long)p.rej_ineligible,
            (unsigned long long)p.rej_bonded,
            (unsigned long long)p.rej_full,
            (unsigned long long)p.reject_supply_zone,
            (unsigned long long)p.rej_bonded_supply,
            (unsigned long long)p.charge_to_bond,
            baseline, postmax, sustained, transient, p.barrier_form,
            p.barrier_break, p.supply_rate, p.supply_period, p.sink_rate,
            p.sink_period, (long long)p.samples, (long long)p.active_frames,
            (long long)(p.samples ? (p.groups_sum * 100) / p.samples : 0),
            (long long)p.max_groups, (long long)p.max_sigs,
            (long long)p.turnover_sum, (long long)p.first_bonded_count,
            (long long)p.still_bonded_final,
            (long long)(p.first_bonded_count ?
                (p.still_bonded_final * 1000) / p.first_bonded_count : 0),
            (long long)memory_bytes, elapsed);
    if (out) fclose(f);
    free(p.sites);
    free(p.first_bonded);
    free(p.prev_bonded);
    return 0;
}
