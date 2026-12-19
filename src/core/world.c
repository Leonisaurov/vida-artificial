#include "life.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <limits.h>

const LifeTypeInfo life_types[LIFE_TYPE_COUNT] = {
    {0,0,0,0,0}, {1,1,0,3,1}, {1,0,1,1,1}, {2,1,1,3,2},
    {2,1,1,5,0}, {2,1,1,4,3}
};
static const unsigned dirs[4] = {LIFE_N,LIFE_E,LIFE_S,LIFE_W};
static unsigned opposite(unsigned d) { return ((d << 2u) | (d >> 2u)) & 15u; }
static uint32_t event_mask_for(uint8_t type) {
    switch (type) {
    case LIFE_EVENT_MOVE: return LIFE_EMASK_MOVE;
    case LIFE_EVENT_REACTION_FORWARD: case LIFE_EVENT_REACTION_REVERSE: return LIFE_EMASK_REACTION;
    case LIFE_EVENT_BOND_FORM: case LIFE_EVENT_BOND_BREAK: return LIFE_EMASK_BOND;
    case LIFE_EVENT_BIRTH: case LIFE_EVENT_DEATH: return LIFE_EMASK_CONTROL;
    case LIFE_EVENT_DIFFUSION: return LIFE_EMASK_DIFFUSION;
    case LIFE_EVENT_EXCHANGE_IN: case LIFE_EVENT_EXCHANGE_OUT: return LIFE_EMASK_EXCHANGE;
    case LIFE_EVENT_GROUP_MOVE: return LIFE_EMASK_COLLECTIVE;
    case LIFE_EVENT_STRUCT_COPY: return LIFE_EMASK_STRUCT;
    case LIFE_EVENT_BRANCH: case LIFE_EVENT_CHARGE:
    case LIFE_EVENT_DISCHARGE: case LIFE_EVENT_RELAX: return LIFE_EMASK_EXTENDED;
    case LIFE_EVENT_REWIRE: return LIFE_EMASK_REORG;
    case LIFE_EVENT_CARRY: return LIFE_EMASK_CARRY;
    case LIFE_EVENT_SUPPLY: case LIFE_EVENT_RESERVOIR_INFLOW: return LIFE_EMASK_EXTERNAL;
    case LIFE_EVENT_HEAT_SINK: return LIFE_EMASK_SPATIAL;
    case LIFE_EVENT_INCORPORATE: case LIFE_EVENT_RELEASE:
    case LIFE_EVENT_TRANSMUTE: return LIFE_EMASK_STRUCTCHEM;
    case LIFE_EVENT_ENERGY_SHARE: return LIFE_EMASK_BONDPROPS;
    default: return 0;
    }
}
/* Scientific counters are always updated for every accepted operation,
   independently of the optional visual ring and its mask. Recording never
   draws random numbers and never touches simulated fields. */
static void record_event(LifeWorld *w, uint8_t type, size_t index, size_t other,
                         int64_t heat_delta, int64_t energy_delta, uint32_t amount, uint8_t aux) {
    if (type < LIFE_EVENT_TYPE_MAX) ++w->counters.events[type];
    ++w->counters.total;
    if (!w->events_on || !w->events || !(w->event_mask & event_mask_for(type))) return;
    LifeEvent *e = &w->events[w->event_head];
    e->seq = w->event_total++;
    e->tick = w->history.tick + (w->in_step ? 1u : 0u);
    e->index = (uint32_t)index;
    e->other = (uint32_t)other;
    e->heat_delta = heat_delta;
    e->energy_delta = energy_delta;
    e->amount = amount;
    e->type = type;
    e->aux = aux;
    e->reserved = 0;
    w->event_head = (w->event_head + 1u) % LIFE_EVENT_CAPACITY;
    if (w->event_count < LIFE_EVENT_CAPACITY) ++w->event_count;
}
static unsigned degree(unsigned b) {
    unsigned n = 0;
    for (; b; b &= b-1u) ++n;
    return n;
}
/* Bond-property laws. Legacy worlds keep a uniform bond of weight 1 and
   stability 1 (all previous trajectories and hashes unchanged). When
   LIFE_BOND_PROPS is active, compatibility and bond order/weight depend on
   the two participating component types, and stability also depends on the
   local coordination of the endpoints (crowded D coordination is strained). */
static unsigned bond_weight_types(const LifeConfig *c, uint8_t ta, uint8_t tb) {
    if (!(c->phases & LIFE_BOND_PROPS)) return 1u;
    if (!ta || !tb || ta >= LIFE_TYPE_COUNT || tb >= LIFE_TYPE_COUNT ||
        ta == LIFE_R || tb == LIFE_R) return 0u;
    if ((ta == LIFE_A && tb == LIFE_B) || (ta == LIFE_B && tb == LIFE_A))
        return 2u; /* complementary strong bond */
    if ((ta == LIFE_C && tb == LIFE_D) || (ta == LIFE_D && tb == LIFE_C))
        return 2u; /* strong C-D bond */
    if (ta == LIFE_A && tb == LIFE_A) return 0u; /* incompatible pairs */
    if (ta == LIFE_B && tb == LIFE_B) return 0u;
    if (ta == LIFE_D && tb == LIFE_D) return 0u;
    return 1u; /* A-C, B-C, C-C, A-D, B-D */
}
unsigned life_bond_weight(const LifeWorld *w, size_t i, size_t j) {
    if (!w || i >= w->count || j >= w->count) return 0u;
    return bond_weight_types(&w->config, w->sites[i].type, w->sites[j].type);
}
static unsigned preferred_degree(uint8_t type) {
    if (type == LIFE_A || type == LIFE_B) return 1u;
    if (type == LIFE_C || type == LIFE_D) return 2u;
    return 1u;
}
unsigned life_bond_stability(const LifeWorld *w, size_t i, unsigned d) {
    if (!w || i >= w->count) return 0u;
    size_t j = 0;
    if (!life_neighbor(w, i, d, &j)) return 0u;
    const LifeSite *a = &w->sites[i], *b = &w->sites[j];
    if (!(a->bonds & d) || !(b->bonds & opposite(d))) return 0u;
    if (!(w->config.phases & LIFE_BOND_PROPS)) return 1u;
    unsigned wt = bond_weight_types(&w->config, a->type, b->type);
    if (!wt) return 0u;
    bool crowded = degree(a->bonds) > preferred_degree(a->type) ||
                   degree(b->bonds) > preferred_degree(b->type);
    if (wt >= 2u) return crowded ? 1u : 2u;
    return crowded ? 0u : 1u;
}
/* Sum of bond weights incident to site i if its type were `type`. Used by
   type-changing phases under LIFE_BOND_PROPS so that bond energy is strictly
   conserved across composition transformations. */
static unsigned incident_bond_energy(const LifeWorld *w, size_t i, uint8_t type) {
    unsigned sum = 0;
    for (unsigned k = 0; k < 4; ++k) {
        unsigned d = dirs[k];
        if (!(w->sites[i].bonds & d)) continue;
        size_t j = 0;
        if (life_neighbor(w, i, d, &j))
            sum += bond_weight_types(&w->config, type, w->sites[j].type);
    }
    return sum;
}
static bool config_ok(const LifeConfig *c) {
    return c && c->width >= 3 && c->height >= 3 &&
        c->width <= LIFE_MAX_DIM && c->height <= LIFE_MAX_DIM &&
        c->density <= 1000 && c->mutation <= 1000 && c->heat <= 1000000 && c->flux <= 1000000 &&
        (c->substeps == 1 || c->substeps == 2 || c->substeps == 4) &&
        !(c->phases & ~(unsigned)(LIFE_ALL | LIFE_COLLECTIVE | LIFE_STRUCT_COPY |
                                  LIFE_EXTENDED | LIFE_CARRIED | LIFE_REORGANIZE |
                                  LIFE_OPEN_ENERGY | LIFE_COMPARTMENTS |
                                  LIFE_SPATIAL_ENERGY | LIFE_STRUCT_CHEM |
                                  LIFE_SUPPLY_TARGETED | LIFE_BOND_PROPS |
                                  LIFE_BOND_ACCOUNTING | LIFE_SUPPLY_FREE_ONLY)) &&
        (c->mode == LIFE_DISPERSED || c->mode == LIFE_CONTROL) &&
        (c->boundary == LIFE_PERIODIC || c->boundary == LIFE_CLOSED) &&
        (!!(c->phases & LIFE_OPEN_ENERGY) <= !!(c->phases & LIFE_EXTENDED)) &&
        (!!(c->phases & LIFE_SPATIAL_ENERGY) <= !!(c->phases & LIFE_OPEN_ENERGY)) &&
        (!!(c->phases & LIFE_STRUCT_CHEM) <= !!(c->phases & LIFE_EXTENDED)) &&
        (!!(c->phases & LIFE_SUPPLY_TARGETED) <= !!(c->phases & LIFE_SPATIAL_ENERGY)) &&
        (!!(c->phases & LIFE_BOND_PROPS) <= !!(c->phases & LIFE_EXTENDED)) &&
        (!!(c->phases & LIFE_BOND_ACCOUNTING) <=
         (!!(c->phases & LIFE_BOND_PROPS) && !!(c->phases & LIFE_STRUCT_CHEM))) &&
        (!!(c->phases & LIFE_SUPPLY_FREE_ONLY) <= !!(c->phases & LIFE_OPEN_ENERGY)) &&
        (c->ext_mode <= LIFE_EXT_VARIABLE) &&
        (!(c->phases & LIFE_OPEN_ENERGY) ||
         (c->ext_period >= 1 && c->ext_period <= 1000000 &&
          c->ext_rate <= 1000000 && c->ext_xfer <= 4096)) &&
        (!(c->phases & LIFE_SPATIAL_ENERGY) ||
         (c->supply_zone <= LIFE_ZONE_BORDER && c->sink_zone <= LIFE_ZONE_BORDER &&
          c->sink_rate <= 1000000)) &&
        ((c->phases & LIFE_OPEN_ENERGY) ||
         (!c->ext_mode && !c->ext_stock && !c->ext_rate && !c->ext_period && !c->ext_xfer)) &&
        ((c->phases & LIFE_SPATIAL_ENERGY) ||
         (!c->supply_zone && !c->sink_zone && !c->sink_rate));
}
LifeConfig life_default_config(void) {
    LifeConfig c = {256,256,450,12,25,LIFE_ALL,0,1,LIFE_DISPERSED,LIFE_PERIODIC,0,0,0,0,0,0,0,0};
    return c;
}
bool life_neighbor(const LifeWorld *w, size_t i, unsigned d, size_t *out) {
    if (!w || i >= w->count || !out) return false;
    size_t width=w->config.width, n=w->count;
    bool wrap=w->config.boundary == LIFE_PERIODIC;
    switch (d) {
    case LIFE_N:
        if (i < width) { if (!wrap) return false; *out=n-width+i; }
        else *out=i-width;
        break;
    case LIFE_S:
        if (i >= n-width) { if (!wrap) return false; *out=i-(n-width); }
        else *out=i+width;
        break;
    case LIFE_E:
        if (i%width == width-1) { if (!wrap) return false; *out=i-(width-1); }
        else *out=i+1;
        break;
    case LIFE_W:
        if (i%width == 0) { if (!wrap) return false; *out=i+(width-1); }
        else *out=i-1;
        break;
    default: return false;
    }
    return true;
}
bool life_zone_contains(uint32_t zone, uint32_t x, uint32_t y,
                        uint32_t width, uint32_t height) {
    if (!width || !height || x >= width || y >= height) return false;
    switch (zone) {
    case LIFE_ZONE_ALL: return true;
    case LIFE_ZONE_LEFT: return x < width / 2u;
    case LIFE_ZONE_RIGHT: return x >= width / 2u;
    case LIFE_ZONE_CENTER: {
        uint32_t x0 = width / 3u, x1 = width - width / 3u;
        uint32_t y0 = height / 3u, y1 = height - height / 3u;
        return x >= x0 && x < x1 && y >= y0 && y < y1;
    }
    case LIFE_ZONE_BORDER:
        return x == 0 || y == 0 || x + 1u == width || y + 1u == height;
    default: return false;
    }
}
void life_world_destroy(LifeWorld *w) {
    if (!w) return;
    free(w->sites); free(w->lineage); free(w->parent); free(w->born);
    free(w->snapshot); free(w->visited); free(w->queue); free(w->region_class); free(w->events);
    memset(w,0,sizeof *w);
}
/* Allocate an empty world; also used by the validated loader. */
bool life_allocate(LifeWorld *w, const LifeConfig *c) {
    if (!w || !config_ok(c)) return false;
    memset(w,0,sizeof *w);
    w->config = *c;
    w->count = (size_t)c->width*c->height;
    w->sites = calloc(w->count,sizeof *w->sites);
    if (c->mode == LIFE_CONTROL) {
        w->lineage = calloc(w->count,sizeof *w->lineage);
        w->parent = calloc(w->count,sizeof *w->parent);
        w->born = calloc(w->count,sizeof *w->born);
        w->snapshot = calloc(w->count,1);
    }
    if (!w->sites || (c->mode == LIFE_CONTROL &&
        (!w->lineage || !w->parent || !w->born || !w->snapshot))) {
        life_world_destroy(w);
        return false;
    }
    return true;
}
bool life_world_clone(LifeWorld *dst, const LifeWorld *src) {
    if (!dst || !src || !src->sites || !life_allocate(dst, &src->config)) return false;
    dst->rng = src->rng;
    dst->history = src->history;
    dst->counters = src->counters;
    dst->external = src->external;
    memcpy(dst->sites, src->sites, src->count * sizeof *dst->sites);
    if (src->config.mode == LIFE_CONTROL) {
        memcpy(dst->lineage, src->lineage, src->count * sizeof *dst->lineage);
        memcpy(dst->parent, src->parent, src->count * sizeof *dst->parent);
        memcpy(dst->born, src->born, src->count * sizeof *dst->born);
    }
    return true;
}
bool life_world_create(LifeWorld *w, const LifeConfig *c, uint64_t seed) {
    if (!life_allocate(w,c)) return false;
    life_rng_seed(&w->rng,seed,54);
    w->history.seed=seed;
    for (size_t i=0;i<w->count;++i) {
        LifeSite *s = &w->sites[i];
        s->heat = life_rng_bounded(&w->rng,c->heat+1u);
        if (life_rng_bounded(&w->rng,1000) < c->density)
            s->type = (uint8_t)(LIFE_A + life_rng_bounded(&w->rng,3));
    }
    if (c->mode == LIFE_CONTROL) {
        size_t i = (size_t)(c->height/2)*c->width + c->width/2;
        w->sites[i].type = LIFE_R;
        w->sites[i].gene = 1;
        w->lineage[i] = 1;
        w->history.next_id = 2;
    } else w->history.next_id = 1;
    LifeTotals t = life_totals(w);
    w->history.initial_energy = t.energy;
    w->history.initial_mass = t.mass;
    w->history.initial_a = t.a;
    w->history.initial_b = t.b;
    if (c->phases & LIFE_OPEN_ENERGY) {
        w->external.initial_reservoir = c->ext_stock;
        w->external.reservoir = c->ext_stock;
    }
    return true;
}
LifeTotals life_totals(const LifeWorld *w) {
    LifeTotals t = {0};
    for (size_t i=0;i<w->count;++i) {
        LifeSite s = w->sites[i];
        if (s.type >= LIFE_TYPE_COUNT) continue;
        LifeTypeInfo a = life_types[s.type];
        t.mass += a.mass; t.a += a.a; t.b += a.b;
        t.heat += s.heat; t.charge += s.charge;
        ++t.type_count[s.type];
        if (s.type == LIFE_D) ++t.d;
        t.energy += (uint64_t)s.heat + a.internal + s.charge;
        /* East and south count each undirected edge once. */
        t.bonds += !!(s.bonds & LIFE_E) + !!(s.bonds & LIFE_S);
        t.replicators += s.type == LIFE_R;
    }
    if (w->config.phases & LIFE_BOND_PROPS) {
        for (size_t i = 0; i < w->count; ++i) {
            const LifeSite *s = &w->sites[i];
            if (!s->type || s->type >= LIFE_TYPE_COUNT || !s->bonds) continue;
            for (unsigned q = 0; q < 2; ++q) {
                unsigned d = q == 0 ? LIFE_E : LIFE_S;
                if (!(s->bonds & d)) continue;
                size_t j = 0;
                if (life_neighbor(w, i, d, &j))
                    t.bond_energy += bond_weight_types(&w->config, s->type,
                                                       w->sites[j].type);
            }
        }
    } else {
        t.bond_energy = t.bonds;
    }
    t.energy += t.bond_energy;
    return t;
}
bool life_try_bond(LifeWorld *w, size_t i, unsigned d) {
    size_t j;
    if (!life_neighbor(w,i,d,&j)) return false;
    LifeSite *a=&w->sites[i], *b=&w->sites[j];
    if (!a->type || !b->type || a->type >= LIFE_TYPE_COUNT || b->type >= LIFE_TYPE_COUNT ||
        (a->bonds & d) || degree(a->bonds) >= life_types[a->type].valence ||
        degree(b->bonds) >= life_types[b->type].valence) return false;
    unsigned cost = bond_weight_types(&w->config, a->type, b->type);
    if (!cost) return false; /* incompatible pair under bond properties */
    /* Extended chemistry can pay bond formation with usable charge (work)
       instead of dispersed heat; legacy worlds always use heat. */
    bool use_charge = (w->config.phases & LIFE_EXTENDED) && a->charge >= cost;
    if (!use_charge && a->heat < cost) return false;
    if (use_charge) { a->charge = (uint8_t)(a->charge - cost); w->counters.charge_to_bond += cost; }
    else { a->heat -= cost; w->counters.heat_to_bond += cost; }
    if (w->config.phases & LIFE_BOND_PROPS) ++w->counters.bond_props_formations;
    a->bonds |= (uint8_t)d;
    b->bonds |= (uint8_t)opposite(d);
    record_event(w, LIFE_EVENT_BOND_FORM, i, j, use_charge ? 0 : -(int64_t)cost,
                 0, cost, (uint8_t)d);
    return true;
}
bool life_break_bond(LifeWorld *w, size_t i, unsigned d) {
    size_t j;
    if (!life_neighbor(w,i,d,&j)) return false;
    LifeSite *a=&w->sites[i], *b=&w->sites[j];
    if (!(a->bonds & d) || !(b->bonds & opposite(d))) return false;
    unsigned released = bond_weight_types(&w->config, a->type, b->type);
    if (!released) return false;
    /* The canonical endpoint receives the released bond energy. */
    LifeSite *receiver = &w->sites[i < j ? i : j];
    if (receiver->heat > UINT32_MAX - released) return false;
    receiver->heat += released;
    w->counters.bond_to_heat += released;
    if (w->config.phases & LIFE_BOND_PROPS) ++w->counters.bond_props_breaks;
    a->bonds &= (uint8_t)~d;
    b->bonds &= (uint8_t)~opposite(d);
    record_event(w, LIFE_EVENT_BOND_BREAK, i, j, (int64_t)released, 0, released, (uint8_t)d);
    return true;
}
/* Heat after changing site i from old_type to new_type with a base heat
   delta. Under LIFE_BOND_PROPS the incident bond energy must stay equal
   (phase 14 hard gate). With LIFE_BOND_ACCOUNTING the difference is booked
   exactly against local heat; transformations that would require negative
   heat or overflow are rejected. */
static bool structural_heat_after_bond_change(const LifeWorld *w, size_t i,
                                              uint8_t old_type,
                                              uint8_t new_type,
                                              int64_t base_delta,
                                              uint32_t *out) {
    bool props = (w->config.phases & LIFE_BOND_PROPS) != 0;
    bool accounting = (w->config.phases & LIFE_BOND_ACCOUNTING) != 0;
    int64_t heat = (int64_t)w->sites[i].heat + base_delta;
    if (props) {
        /* Every existing bond must remain compatible with the new type. */
        for (unsigned k = 0; k < 4; ++k) {
            unsigned d = dirs[k];
            if (!(w->sites[i].bonds & d)) continue;
            size_t j = 0;
            if (life_neighbor(w, i, d, &j) &&
                !bond_weight_types(&w->config, new_type, w->sites[j].type))
                return false;
        }
        unsigned old_e = incident_bond_energy(w, i, old_type);
        unsigned new_e = incident_bond_energy(w, i, new_type);
        if (!accounting && old_e != new_e) return false;
        if (accounting) heat += (int64_t)old_e - (int64_t)new_e;
    }
    if (heat < 0 || heat > (int64_t)UINT32_MAX) return false;
    *out = (uint32_t)heat;
    return true;
}
static bool adjacent_to_bond(const LifeWorld *w, size_t i, size_t pair) {
    for (unsigned k = 0; k < 4; ++k) {
        size_t j;
        if (life_neighbor(w, i, dirs[k], &j) && j != pair && w->sites[j].bonds) return true;
    }
    return false;
}
bool life_try_reaction(LifeWorld *w, size_t i, unsigned d) {
    size_t j;
    if (!life_neighbor(w,i,d,&j)) return false;
    LifeSite *a=&w->sites[i], *b=&w->sites[j];
    if (a->bonds || b->bonds) return false;
    if ((a->type == LIFE_A && b->type == LIFE_B) ||
        (a->type == LIFE_B && b->type == LIFE_A)) {
        /* Extended chemistry: next to an existing bond, A + B can form the
           trivalent isomer D without releasing heat (A+B and D both have
           internal energy 4). Otherwise the legacy exothermic C pathway. */
        bool make_d = (w->config.phases & LIFE_EXTENDED) &&
            (adjacent_to_bond(w, i, j) || adjacent_to_bond(w, j, i));
        if (make_d) {
            a->type = LIFE_D; b->type = LIFE_EMPTY;
            record_event(w, LIFE_EVENT_BRANCH, i, j, 0, 0, 1, (uint8_t)d);
            return true;
        }
        if (a->heat == UINT32_MAX) return false;
        a->type = LIFE_C; b->type = LIFE_EMPTY; ++a->heat;
        ++w->counters.internal_to_heat;
        record_event(w, LIFE_EVENT_REACTION_FORWARD, i, j, 1, 0, 1, (uint8_t)d);
        return true;
    }
    if (a->type == LIFE_C && b->type == LIFE_EMPTY) {
        /* Extended chemistry: raising internal chemical energy requires usable
           work (charge), never dispersed heat. This closes the indirect
           heat -> C -> A+B -> D -> C -> charge route. */
        if (w->config.phases & LIFE_EXTENDED) {
            if (!a->charge) return false;
            --a->charge;
            a->type = LIFE_A; b->type = LIFE_B;
            ++w->counters.charge_to_internal;
            ++w->counters.reverse_charge_events;
            record_event(w, LIFE_EVENT_REACTION_REVERSE, i, j, 0, 0, 1, (uint8_t)d | 0x80u);
            return true;
        }
        if (!a->heat) return false;
        a->type = LIFE_A; b->type = LIFE_B; --a->heat;
        ++w->counters.heat_to_internal;
        ++w->counters.reverse_heat_events;
        record_event(w, LIFE_EVENT_REACTION_REVERSE, i, j, -1, 0, 1, (uint8_t)d);
        return true;
    }
    return false;
}
/* Optional structural chemistry (LIFE_STRUCT_CHEM). Bonded sites can change
   composition locally while preserving mass, atoms, internal+bond energy and
   valence limits:
   - incorporation: bonded A (or B) + adjacent free complementary B (or A)
     -> bonded C + 1 heat (energy: 3+1 = 3+1).
   - release: bonded C with degree <= 1 and charge > 0 -> bonded A +
     adjacent free B (orientation independent), consuming 1 charge
     (internal rises by 1).
   - transmutation: bonded site and adjacent free chemical component exchange
     their types when the new type supports the existing bond degree; types,
     mass, atoms, internal energy and bonds are all preserved.
   Only sites without an existing bond can be absorbed/released/swapped, so
   bonded groups keep their bond graph during composition changes. */
bool life_try_structural(LifeWorld *w, size_t i, unsigned d) {
    if (!w || i >= w->count || !(w->config.phases & LIFE_STRUCT_CHEM))
        return false;
    size_t j;
    if (!life_neighbor(w, i, d, &j)) return false;
    LifeSite *a = &w->sites[i], *b = &w->sites[j];
    if (!a->bonds || a->type < LIFE_A || a->type > LIFE_D ||
        a->type == LIFE_R || b->bonds) return false;
    if (b->type >= LIFE_TYPE_COUNT || b->type == LIFE_R) return false;
    /* Incorporation of a complementary free component. */
    if ((a->type == LIFE_A || a->type == LIFE_B) &&
        (b->type == LIFE_A || b->type == LIFE_B) && a->type != b->type) {
        uint8_t old = a->type;
        uint8_t free_type = b->type;
        if (degree(a->bonds) > life_types[LIFE_C].valence) return false;
        uint32_t old_heat = a->heat;
        uint32_t heat_after = 0;
        if (!structural_heat_after_bond_change(w, i, old, LIFE_C, 1,
                                               &heat_after)) return false;
        a->type = LIFE_C;
        b->type = LIFE_EMPTY;
        a->heat = heat_after;
        ++w->counters.internal_to_heat;
        ++w->counters.struct_incorporations;
        record_event(w, LIFE_EVENT_INCORPORATE, i, j,
                     (int64_t)heat_after - (int64_t)old_heat, 0,
                     (uint32_t)free_type, old);
        return true;
    }
    /* Release of free complementary matter from a bonded C. */
    if (a->type == LIFE_C && b->type == LIFE_EMPTY) {
        if (degree(a->bonds) > life_types[LIFE_A].valence || !a->charge)
            return false;
        /* Rotation/reflection invariant convention: the bonded site keeps A
           and the newly freed neighbour receives B. Direction no longer
           selects the outcome, so rotated/reflected fixtures agree. */
        uint8_t new_a = (uint8_t)LIFE_A;
        uint8_t free_type = (uint8_t)LIFE_B;
        uint32_t old_heat = a->heat;
        uint32_t heat_after = 0;
        if (!structural_heat_after_bond_change(w, i, LIFE_C, new_a, 0,
                                               &heat_after)) return false;
        a->type = new_a;
        b->type = free_type;
        a->heat = heat_after;
        --a->charge;
        ++w->counters.charge_to_internal;
        ++w->counters.struct_releases;
        record_event(w, LIFE_EVENT_RELEASE, i, j,
                     (int64_t)heat_after - (int64_t)old_heat, 0,
                     (uint32_t)free_type, (uint8_t)LIFE_C);
        return true;
    }
    /* Composition exchange with a free chemical neighbour. */
    if (b->type >= LIFE_A && b->type <= LIFE_D && b->type != LIFE_R &&
        b->type != a->type &&
        degree(a->bonds) <= life_types[b->type].valence &&
        degree(a->bonds) <= life_types[a->type].valence) {
        uint8_t old = a->type;
        uint8_t fresh = b->type;
        uint32_t old_heat = a->heat;
        uint32_t heat_after = 0;
        if (!structural_heat_after_bond_change(w, i, old, fresh, 0,
                                               &heat_after)) return false;
        a->type = fresh;
        b->type = old;
        a->heat = heat_after;
        ++w->counters.struct_transmutes;
        record_event(w, LIFE_EVENT_TRANSMUTE, i, j,
                     (int64_t)heat_after - (int64_t)old_heat, 0,
                     (uint32_t)fresh, old);
        return true;
    }
    return false;
}
bool life_exchange(LifeWorld *w, size_t i, int64_t amount) {
    if (!w || i >= w->count) return false;
    if (amount >= 0) {
        uint64_t n=(uint64_t)amount;
        if (n > UINT32_MAX-w->sites[i].heat ||
            n > UINT64_MAX-w->history.initial_energy ||
            w->history.energy_in > UINT64_MAX-w->history.initial_energy-n) return false;
        w->sites[i].heat += (uint32_t)n;
        w->history.energy_in += n;
        record_event(w, LIFE_EVENT_EXCHANGE_IN, i, i, (int64_t)n, (int64_t)n, (uint32_t)n, 0);
    } else {
        uint64_t n=(uint64_t)(-(amount+1))+1u;
        if (n > w->sites[i].heat || n > UINT64_MAX-w->history.energy_out) return false;
        w->sites[i].heat -= (uint32_t)n;
        w->history.energy_out += n;
        record_event(w, LIFE_EVENT_EXCHANGE_OUT, i, i, -(int64_t)n, -(int64_t)n, (uint32_t)n, 0);
    }
    return true;
}
static void visit_transport(LifeWorld *w, size_t i) {
    LifeSite *a=&w->sites[i];
    if (!a->type || a->type == LIFE_R || a->bonds) return;
    size_t j;
    unsigned d=dirs[life_rng_bounded(&w->rng,4)];
    if (life_neighbor(w,i,d,&j) && !w->sites[j].type) {
        uint8_t moved=a->type;
        uint8_t carried=0;
        if (w->config.phases & LIFE_CARRIED) {
            uint8_t q=a->charge;
            unsigned room=(unsigned)LIFE_CHARGE_MAX-w->sites[j].charge;
            if (q > room) return; /* reserve cannot merge without exceeding capacity */
            carried=q;
            w->sites[j].charge=(uint8_t)(w->sites[j].charge+q);
            a->charge=0;
        }
        w->sites[j].type = moved;
        a->type = LIFE_EMPTY;
        if (carried) {
            w->counters.carried_charge_units += carried;
            record_event(w, LIFE_EVENT_CARRY, i, j, 0, 0, carried, moved);
        }
        record_event(w, LIFE_EVENT_MOVE, i, j, 0, 0, 1, moved);
    }
}
static void visit_diffusion(LifeWorld *w, size_t i) {
    size_t j;
    unsigned d=dirs[life_rng_bounded(&w->rng,4)];
    if (!life_neighbor(w,i,d,&j)) return;
    /* Compartments: a bonded group is a thermal wall; heat crosses only
       bonds or edges with no bonded endpoint. */
    if ((w->config.phases & LIFE_COMPARTMENTS) &&
        !(w->sites[i].bonds & d) &&
        (w->sites[i].bonds || w->sites[j].bonds)) return;
    uint32_t a=w->sites[i].heat, b=w->sites[j].heat;
    if (a > b) {
        uint32_t q=(a-b)/(4u*w->config.substeps);
        w->sites[i].heat-=q; w->sites[j].heat+=q;
        if (q) record_event(w, LIFE_EVENT_DIFFUSION, i, j, 0, 0, q, 0);
    } else {
        uint32_t q=(b-a)/(4u*w->config.substeps);
        w->sites[j].heat-=q; w->sites[i].heat+=q;
        if (q) record_event(w, LIFE_EVENT_DIFFUSION, j, i, 0, 0, q, 0);
    }
}
static void clear_lineage(LifeWorld *w, size_t i) {
    w->lineage[i]=0; w->parent[i]=0; w->born[i]=0;
}
/* Active copying can use one heat unit only in a local gradient. */
static bool copy_energy_available(const LifeWorld *w, size_t i) {
    uint32_t heat=w->sites[i].heat;
    if (heat < 2) return false;
    for (unsigned k=0;k<4;++k) {
        size_t j;
        if (life_neighbor(w,i,dirs[k],&j) && w->sites[j].heat <= heat-2u) return true;
    }
    return false;
}
static void control_visit(LifeWorld *w, size_t i) {
    LifeSite *p=&w->sites[i];
    if (p->type != LIFE_R) return;
    if (w->history.exposure[p->gene] != UINT64_MAX) ++w->history.exposure[p->gene];
    /* A programmed decay provides turnover and releases the information cost. */
    if (life_rng_bounded(&w->rng,128u*w->config.substeps) == 0 && p->heat < UINT32_MAX) {
        unsigned start=life_rng_bounded(&w->rng,4);
        for (unsigned k=0;k<4;++k) {
            size_t j;
            if (life_neighbor(w,i,dirs[(start+k)%4],&j) && !w->sites[j].type) {
                p->type=LIFE_A; p->gene=0; ++p->heat;
                w->sites[j].type=LIFE_B;
                clear_lineage(w,i); ++w->history.deaths;
                ++w->counters.internal_to_heat;
                record_event(w, LIFE_EVENT_DEATH, i, j, 1, 0, 1, 0);
                return;
            }
        }
    }
    if (w->history.next_id == UINT64_MAX) return;
    if (w->config.substeps > 1 && life_rng_bounded(&w->rng,w->config.substeps)) return;
    unsigned start=life_rng_bounded(&w->rng,4);
    bool ext=(w->config.phases & LIFE_EXTENDED)!=0;
    for (unsigned k=0;k<4;++k) {
        size_t a;
        if (!life_neighbor(w,i,dirs[(start+k)%4],&a)) continue;
        LifeSite *sa=&w->sites[a];
        if (sa->type != LIFE_A || sa->bonds) continue;
        /* Extended chemistry pays the increase of internal chemical energy
           with charge; legacy worlds keep the local heat-gradient rule. */
        if (ext) { if (!sa->charge) continue; }
        else { if (!copy_energy_available(w,a)) continue; }
        /* Bit 0 selects warm (>=4) or cool (<4) local resource sites. */
        if ((sa->heat >= 4u) != ((p->gene & 1u) != 0)) continue;
        unsigned bs=life_rng_bounded(&w->rng,4);
        for (unsigned m=0;m<4;++m) {
            size_t b;
            if (!life_neighbor(w,a,dirs[(bs+m)%4],&b)) continue;
            LifeSite *sb=&w->sites[b];
            if (sb->type != LIFE_B || sb->bonds) continue;
            uint8_t gene=p->gene;
            if (life_rng_bounded(&w->rng,1000) < w->config.mutation) {
                gene ^= (uint8_t)(1u << life_rng_bounded(&w->rng,2));
                ++w->history.mutations;
            }
            if (ext) { --sa->charge; ++w->counters.charge_to_internal; }
            else { --sa->heat; ++w->counters.heat_to_internal; }
            sa->type=LIFE_R; sa->gene=gene;
            sb->type=LIFE_EMPTY;
            w->lineage[a]=w->history.next_id++;
            w->parent[a]=w->lineage[i]; w->born[a]=w->history.tick+1u;
            ++w->history.births;
            ++w->history.offspring[p->gene];
            record_event(w, LIFE_EVENT_BIRTH, a, i, -1, 0, 1, gene);
            return;
        }
    }
}
static size_t visit_index(size_t start, size_t k, size_t n, bool reverse) {
    if (reverse) return k <= start ? start-k : n-(k-start);
    return k < n-start ? start+k : k-(n-start);
}
/* Extended chemistry (phase 8, optional; only consumes RNG when enabled).
   A + B next to an existing bond can form trivalent D without releasing
   heat (handled in life_try_reaction). D with degree <= 2 can relax to C,
   storing one unit of usable charge if there is room (or releasing heat
   if the store is full). Charge is usable chemical work: it pays bond
   formation, structural copying, active movement and the reverse reaction
   C -> A + B; it can dissipate to heat. In extended chemistry any increase
   of internal chemical energy is paid with charge, so dispersed heat can
   never be converted into charge (usable chemical exergy + charge is
   non-increasing). Total energy (internal + bonds + heat + charge) is
   conserved. */
static void extended_visit(LifeWorld *w, size_t i) {
    LifeSite *s = &w->sites[i];
    if (s->type == LIFE_D && degree(s->bonds) <= 2 &&
        (!(w->config.phases & LIFE_BOND_PROPS) ||
         incident_bond_energy(w, i, LIFE_D) == incident_bond_energy(w, i, LIFE_C))) {
        if (life_rng_bounded(&w->rng, 24) == 0) {
            if (s->charge < LIFE_CHARGE_MAX) {
                s->type = LIFE_C;
                ++s->charge;
                ++w->counters.internal_to_charge;
                record_event(w, LIFE_EVENT_CHARGE, i, i, 0, 0, 1, 0);
            } else if (s->heat < UINT32_MAX) {
                s->type = LIFE_C;
                ++s->heat;
                ++w->counters.internal_to_heat;
                record_event(w, LIFE_EVENT_RELAX, i, i, 1, 0, 1, 0);
            }
            return;
        }
    }
    if (s->charge > 0 && s->heat < UINT32_MAX &&
        life_rng_bounded(&w->rng, 64) == 0) {
        --s->charge;
        ++s->heat;
        ++w->counters.charge_to_heat;
        record_event(w, LIFE_EVENT_DISCHARGE, i, i, 1, 0, 1, 0);
    }
}
static void extended_phase(LifeWorld *w) {
    size_t n = w->count;
    if (!n) return;
    size_t start = life_rng_bounded(&w->rng, (uint32_t)n);
    bool reverse = life_rng_bounded(&w->rng, 2) != 0;
    for (size_t k = 0; k < n; ++k) {
        size_t i = visit_index(start, k, n, reverse);
        if (w->config.substeps > 1 && life_rng_bounded(&w->rng, w->config.substeps)) continue;
        extended_visit(w, i);
    }
}
static int compare_u32(const void *a, const void *b) {
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return (x > y) - (x < y);
}
/* Optional experimental phase: a bonded group attempts a rigid one-site
   translation. Collisions reject the whole move; heat stays in place, so
   mass, internal energy and bonds are conserved exactly. */
static void collective_phase(LifeWorld *w) {
    size_t n = w->count, ww = w->config.width, wh = w->config.height;
    if (!n) return;
    if (!w->visited) w->visited = calloc(n, 1);
    if (!w->queue) w->queue = malloc(n * sizeof *w->queue);
    if (!w->visited || !w->queue) return;
    memset(w->visited, 0, n);
    size_t start = life_rng_bounded(&w->rng, (uint32_t)n);
    bool reverse = life_rng_bounded(&w->rng, 2) != 0;
    for (size_t k = 0; k < n; ++k) {
        size_t i = visit_index(start, k, n, reverse);
        if (w->visited[i]) continue;
        if (!w->sites[i].bonds || !w->sites[i].type) continue;
        /* Collect the connected group, marking it as current (2). */
        size_t head = 0, tail = 0;
        w->queue[tail++] = (uint32_t)i;
        w->visited[i] = 2;
        while (head < tail) {
            size_t a = w->queue[head++];
            for (unsigned q = 0; q < 4; ++q) {
                unsigned d = dirs[q];
                if (!(w->sites[a].bonds & d)) continue;
                size_t b;
                if (life_neighbor(w, a, d, &b) && !w->visited[b]) {
                    w->visited[b] = 2;
                    w->queue[tail++] = (uint32_t)b;
                }
            }
        }
        /* One movement opportunity per group per step. */
        if (life_rng_bounded(&w->rng, 4) == 0) {
            unsigned d = dirs[life_rng_bounded(&w->rng, 4)];
            bool can = true;
            /* Reject wrapping moves to keep the rigid translation orderable. */
            for (size_t m = 0; m < tail && can; ++m) {
                size_t a = w->queue[m];
                size_t ax = a % ww, ay = a / ww;
                if (d == LIFE_N && ay == 0) { can = false; break; }
                if (d == LIFE_S && ay + 1 >= wh) { can = false; break; }
                if (d == LIFE_W && ax == 0) { can = false; break; }
                if (d == LIFE_E && ax + 1 >= ww) { can = false; break; }
                size_t b = 0;
                if (!life_neighbor(w, a, d, &b)) { can = false; break; }
                /* Target must be empty or part of this same group. */
                if (w->sites[b].type && w->visited[b] != 2) can = false;
                /* Extended chemistry: active movement is paid with usable
                   charge at each source site, converted to heat on work. */
                bool ext=(w->config.phases & LIFE_EXTENDED)!=0;
                if (ext && (!w->sites[a].charge || w->sites[a].heat == UINT32_MAX)) can = false;
                /* With carried reserves the remaining charge moves with the
                   member; if the target is outside the group it may already
                   hold a site deposit, so capacity must fit both. */
                if ((w->config.phases & LIFE_CARRIED) && can &&
                    w->visited[b] != 2) {
                    unsigned remaining=w->sites[a].charge-(ext?1u:0u);
                    if (remaining + (unsigned)w->sites[b].charge > LIFE_CHARGE_MAX)
                        can = false;
                }
            }
            if (can) {
                qsort(w->queue, tail, sizeof *w->queue, compare_u32);
                bool descending = (d == LIFE_E || d == LIFE_S);
                uint32_t anchor = w->queue[0];
                size_t anchor_idx = (size_t)anchor;
                size_t anchor_t = anchor_idx;
                if (life_neighbor(w, anchor_idx, d, &anchor_t)) { }
                uint32_t anchor_target = (uint32_t)anchor_t;
                bool paid = (w->config.phases & LIFE_EXTENDED) != 0;
                bool carried = (w->config.phases & LIFE_CARRIED) != 0;
                uint64_t moved_charge = 0;
                for (size_t step = 0; step < tail; ++step) {
                    size_t idx = descending ? tail - 1 - step : step;
                    size_t a = w->queue[idx];
                    size_t b = 0;
                    if (!life_neighbor(w, a, d, &b)) continue;
                    /* Front-to-back order guarantees the destination is empty. */
                    if (paid) {
                        --w->sites[a].charge;
                        ++w->sites[a].heat;
                    }
                    if (carried) {
                        uint8_t rem = w->sites[a].charge;
                        w->sites[b].charge = (uint8_t)(w->sites[b].charge + rem);
                        w->sites[a].charge = 0;
                        moved_charge += rem;
                    }
                    w->sites[b].type = w->sites[a].type;
                    w->sites[b].bonds = w->sites[a].bonds;
                    w->sites[b].gene = w->sites[a].gene;
                    w->sites[a].type = LIFE_EMPTY;
                    w->sites[a].bonds = 0;
                    w->sites[a].gene = 0;
                }
                if (paid) {
                    w->counters.charge_to_heat += tail;
                    ++w->counters.paid_group_moves;
                    w->counters.paid_group_sites += tail;
                }
                if (moved_charge) {
                    w->counters.carried_charge_units += moved_charge;
                    record_event(w, LIFE_EVENT_CARRY, anchor_idx, anchor_target,
                                 0, 0, (uint32_t)moved_charge, (uint8_t)d);
                }
                record_event(w, LIFE_EVENT_GROUP_MOVE, anchor_idx, anchor_target,
                             paid ? (int64_t)tail : 0, 0, (uint32_t)tail, (uint8_t)d);
                /* Mark both old and new positions as processed for this phase. */
                for (size_t m = 0; m < tail; ++m) {
                    w->visited[w->queue[m]] = 1;
                    size_t b;
                    if (life_neighbor(w, (size_t)w->queue[m], d, &b)) w->visited[b] = 1;
                }
                continue;
            }
        }
        for (size_t m = 0; m < tail; ++m) w->visited[w->queue[m]] = 1;
    }
}
/* Optional experimental phase: a bonded template copies its structure onto
   free components placed in a translated adjacent region. Target sites must
   already hold the same free component types, so mass and composition are
   conserved. Each copied bond consumes one heat unit from its initiator and
   adds one bond energy unit, so total energy is conserved. With probability
   mutation/1000 per copied bond the bond is omitted (structural mutation);
   if no bond survives, no copy is recorded. */
static void structural_copy_phase(LifeWorld *w) {
    size_t n = w->count, ww = w->config.width, wh = w->config.height;
    if (!n) return;
    if (!w->visited) w->visited = calloc(n, 1);
    if (!w->queue) w->queue = malloc(n * sizeof *w->queue);
    if (!w->visited || !w->queue) return;
    memset(w->visited, 0, n);
    size_t start = life_rng_bounded(&w->rng, (uint32_t)n);
    bool reverse = life_rng_bounded(&w->rng, 2) != 0;
    for (size_t k = 0; k < n; ++k) {
        size_t i = visit_index(start, k, n, reverse);
        if (w->visited[i]) continue;
        if (!w->sites[i].bonds || !w->sites[i].type) continue;
        size_t head = 0, tail = 0;
        w->queue[tail++] = (uint32_t)i;
        w->visited[i] = 2;
        while (head < tail) {
            size_t a = w->queue[head++];
            for (unsigned q = 0; q < 4; ++q) {
                unsigned d = dirs[q];
                if (!(w->sites[a].bonds & d)) continue;
                size_t b;
                if (life_neighbor(w, a, d, &b) && !w->visited[b]) {
                    w->visited[b] = 2;
                    w->queue[tail++] = (uint32_t)b;
                }
            }
        }
        /* One copy attempt opportunity per template group per step. */
        if (life_rng_bounded(&w->rng, 8) == 0) {
            unsigned dir = dirs[life_rng_bounded(&w->rng, 4)];
            uint32_t minx = (uint32_t)ww, maxx = 0, miny = (uint32_t)wh, maxy = 0;
            for (size_t m = 0; m < tail; ++m) {
                uint32_t x = w->queue[m] % (uint32_t)ww, y = w->queue[m] / (uint32_t)ww;
                if (x < minx) minx = x;
                if (x > maxx) maxx = x;
                if (y < miny) miny = y;
                if (y > maxy) maxy = y;
            }
            int dx = 0, dy = 0;
            if (dir == LIFE_E) dx = (int)(maxx - minx) + 2;
            else if (dir == LIFE_W) dx = -((int)(maxx - minx) + 2);
            else if (dir == LIFE_S) dy = (int)(maxy - miny) + 2;
            else if (dir == LIFE_N) dy = -((int)(maxy - miny) + 2);
            bool can = true;
            for (size_t m = 0; m < tail && can; ++m) {
                size_t a = w->queue[m];
                LifeSite tpl = w->sites[a];
                /* Reject templates whose bonds wrap across a periodic edge:
                   the rigid translation below uses non-wrapping coordinates. */
                if (((tpl.bonds & LIFE_E) && a % ww == ww - 1) ||
                    ((tpl.bonds & LIFE_S) && a / ww == wh - 1)) { can = false; break; }
                int tx = (int)(a % ww) + dx, ty = (int)(a / ww) + dy;
                if (tx < 0 || ty < 0 || tx >= (int)ww || ty >= (int)wh) { can = false; break; }
                size_t ti = (size_t)ty * ww + (size_t)tx;
                LifeSite ts = w->sites[ti];
                if (w->visited[ti] || ts.bonds || ts.type != tpl.type ||
                    ts.type < LIFE_A || ts.type >= LIFE_R) { can = false; break; }
                unsigned required = 0;
                if (tpl.bonds & LIFE_E)
                    required += bond_weight_types(&w->config, tpl.type,
                                                  w->sites[a + 1].type);
                if (tpl.bonds & LIFE_S)
                    required += bond_weight_types(&w->config, tpl.type,
                                                  w->sites[a + ww].type);
                if ((uint64_t)ts.heat + ts.charge < required) { can = false; break; }
            }
            if (can) {
                qsort(w->queue, tail, sizeof *w->queue, compare_u32);
                bool ext = (w->config.phases & LIFE_EXTENDED) != 0;
                unsigned formed = 0, heat_spent = 0;
                for (size_t m = 0; m < tail; ++m) {
                    size_t a = w->queue[m];
                    LifeSite tpl = w->sites[a];
                    size_t ta = (size_t)((int)(a / ww) + dy) * ww + (size_t)((int)(a % ww) + dx);
                    for (unsigned q = 0; q < 2; ++q) {
                        unsigned bd = q == 0 ? LIFE_E : LIFE_S;
                        if (!(tpl.bonds & bd)) continue;
                        if (w->config.mutation &&
                            life_rng_bounded(&w->rng, 1000) < w->config.mutation) continue;
                        size_t tb = ta + (q == 0 ? 1u : ww);
                        unsigned cost = bond_weight_types(&w->config,
                            w->sites[ta].type, w->sites[tb].type);
                        if (!cost) continue;
                        bool use_charge = ext && w->sites[ta].charge >= cost;
                        if (!use_charge && w->sites[ta].heat < cost) continue;
                        if (use_charge) {
                            w->sites[ta].charge = (uint8_t)(w->sites[ta].charge - cost);
                            w->counters.charge_to_structure += cost;
                        } else {
                            w->sites[ta].heat -= cost;
                            heat_spent += cost;
                            w->counters.heat_to_structure += cost;
                        }
                        w->sites[ta].bonds |= (uint8_t)bd;
                        w->sites[tb].bonds |= (uint8_t)opposite(bd);
                        w->visited[ta] = 4;
                        w->visited[tb] = 4;
                        ++formed;
                    }
                }
                if (formed) {
                    uint32_t copied = 0, copy_anchor = (uint32_t)n;
                    for (size_t m = 0; m < tail; ++m) {
                        size_t a = w->queue[m];
                        size_t ta = (size_t)((int)(a / ww) + dy) * ww + (size_t)((int)(a % ww) + dx);
                        if (w->visited[ta] == 4) {
                            ++copied;
                            if (ta < copy_anchor) copy_anchor = (uint32_t)ta;
                            w->visited[ta] = 1;
                        }
                    }
                    record_event(w, LIFE_EVENT_STRUCT_COPY, w->queue[0], copy_anchor,
                                 -(int64_t)heat_spent, 0, copied, (uint8_t)dir);
                }
            }
        }
        for (size_t m = 0; m < tail; ++m) w->visited[w->queue[m]] = 1;
    }
}
/* Optional structural reorganization phase: a site with at least one bond can
   move one of its bonds to another compatible free neighbour. The number of
   bonds and the total energy are unchanged (one bond disappears and another
   appears, with no heat exchange). This is a general local rewiring rule; it
   does not encode any organism or behaviour. */
static void reorganization_visit(LifeWorld *w, size_t i) {
    LifeSite *a = &w->sites[i];
    if (!a->type || !a->bonds) return;
    if (life_rng_bounded(&w->rng, 64) != 0) return;
    unsigned start = life_rng_bounded(&w->rng, 4);
    for (unsigned k = 0; k < 4; ++k) {
        unsigned q = (start + k) % 4;
        unsigned d = dirs[q];
        if (!(a->bonds & d)) continue;
        size_t j = 0;
        if (!life_neighbor(w, i, d, &j)) continue;
        unsigned ne = (q + 1u + life_rng_bounded(&w->rng, 3)) % 4;
        unsigned e = dirs[ne];
        if (a->bonds & e) continue;
        size_t m = 0;
        if (!life_neighbor(w, i, e, &m)) continue;
        LifeSite *c = &w->sites[m];
        if (!c->type || c->type >= LIFE_TYPE_COUNT) continue;
        if (c->bonds & opposite(e)) continue;
        if (degree(c->bonds) >= life_types[c->type].valence) continue;
        LifeSite *b = &w->sites[j];
        if (w->config.phases & LIFE_BOND_PROPS) {
            unsigned old_w = bond_weight_types(&w->config, a->type, b->type);
            unsigned new_w = bond_weight_types(&w->config, a->type, c->type);
            /* Migration preserves bond energy: compatible and same weight. */
            if (!new_w || new_w != old_w) continue;
        }
        /* Move the bond i-j to i-m, preserving symmetry and energy. */
        a->bonds &= (uint8_t)~d;
        b->bonds &= (uint8_t)~opposite(d);
        a->bonds |= (uint8_t)e;
        c->bonds |= (uint8_t)opposite(e);
        ++w->counters.rewires;
        record_event(w, LIFE_EVENT_REWIRE, i, j, 0, 0, (uint32_t)m, (uint8_t)e);
        return;
    }
}
static void reorganization_phase(LifeWorld *w) {
    size_t n = w->count;
    if (!n) return;
    size_t start = life_rng_bounded(&w->rng, (uint32_t)n);
    bool reverse = life_rng_bounded(&w->rng, 2) != 0;
    for (size_t k = 0; k < n; ++k) {
        size_t i = visit_index(start, k, n, reverse);
        if (w->config.substeps > 1 && life_rng_bounded(&w->rng, w->config.substeps)) continue;
        reorganization_visit(w, i);
    }
}
/* Optional structural chemistry phase. Each visited bonded site attempts one
   local composition operation with a random neighbour; RNG is consumed only
   when the phase is active, so legacy trajectories and hashes are unchanged. */
static void structural_chem_phase(LifeWorld *w) {
    size_t n = w->count;
    if (!n) return;
    size_t start = life_rng_bounded(&w->rng, (uint32_t)n);
    bool reverse = life_rng_bounded(&w->rng, 2) != 0;
    for (size_t k = 0; k < n; ++k) {
        size_t i = visit_index(start, k, n, reverse);
        if (!w->sites[i].bonds || w->sites[i].type < LIFE_A ||
            w->sites[i].type > LIFE_D || w->sites[i].type == LIFE_R) continue;
        if (w->config.substeps > 1 && life_rng_bounded(&w->rng, w->config.substeps))
            continue;
        if (life_rng_bounded(&w->rng, 8) != 0) continue;
        unsigned d = dirs[life_rng_bounded(&w->rng, 4)];
        (void)life_try_structural(w, i, d);
    }
}
/* Bond properties: connected sites share usable charge across existing bonds
   by a lossless unit transfer from a richer endpoint to a poorer one when the
   difference is at least 2. Total charge and total energy are conserved
   exactly; charge is never created or dissipated by sharing. */
static void bond_energy_phase(LifeWorld *w) {
    size_t n = w->count;
    for (size_t i = 0; i < n; ++i) {
        LifeSite *a = &w->sites[i];
        if (!a->type || !a->bonds) continue;
        for (unsigned q = 0; q < 2; ++q) {
            unsigned d = q == 0 ? LIFE_E : LIFE_S;
            if (!(a->bonds & d)) continue;
            size_t j = 0;
            if (!life_neighbor(w, i, d, &j)) continue;
            LifeSite *b = &w->sites[j];
            if (!b->type || !(b->bonds & opposite(d))) continue;
            if (a->charge > b->charge + 1u) {
                --a->charge; ++b->charge;
                ++w->counters.energy_shares;
                record_event(w, LIFE_EVENT_ENERGY_SHARE, i, j, 0, 0, 1, 0);
            } else if (b->charge > a->charge + 1u) {
                --b->charge; ++a->charge;
                ++w->counters.energy_shares;
                record_event(w, LIFE_EVENT_ENERGY_SHARE, j, i, 0, 0, 1, 0);
            }
        }
    }
}
/* Distribute a per-virtual-time-unit budget across substeps: each tick gets
   the integer quotient plus one for the first `remainder` ticks of the virtual
   unit. At substeps == 1 this is exactly the original per-tick amount. */
static uint32_t virtual_time_quota(uint32_t total, uint64_t tick, uint32_t substeps) {
    if (!substeps) return total;
    uint32_t q = total / substeps;
    uint32_t r = total % substeps;
    return q + ((tick % substeps) < r ? 1u : 0u);
}
/* Optional open universe: an external usable-energy reservoir. Inflow is
   added according to ext_mode (finite: none, constant: ext_rate per virtual
   time unit, variable: ext_rate during on blocks of ext_period virtual time
   units, alternating with off blocks). Supply moves up to ext_xfer transfer
   attempts per virtual time unit from the reservoir into the usable charge of
   random chemical components (never R), respecting LIFE_CHARGE_MAX. With
   LIFE_SPATIAL_ENERGY only sites inside supply_zone can receive charge.
   Reservoir stock and all transfers are tracked so global usable+thermal
   energy including the reservoir is conserved. */
static void external_phase(LifeWorld *w) {
    LifeExternal *e = &w->external;
    const LifeConfig *c = &w->config;
    if (!(c->phases & LIFE_OPEN_ENERGY)) return;
    uint64_t tick = w->history.tick;
    uint32_t sub = c->substeps ? c->substeps : 1u;
    uint32_t add = 0;
    if (c->ext_mode == LIFE_EXT_CONSTANT)
        add = virtual_time_quota(c->ext_rate, tick, sub);
    else if (c->ext_mode == LIFE_EXT_VARIABLE &&
             (((tick / sub) / c->ext_period) % 2u) == 0)
        add = virtual_time_quota(c->ext_rate, tick, sub);
    if (add) {
        uint64_t room = UINT64_MAX - e->reservoir;
        if ((uint64_t)add > room) add = (uint32_t)room;
        if (add) {
            e->reservoir += add;
            e->inflow += add;
            w->counters.external_inflow_units += add;
            record_event(w, LIFE_EVENT_RESERVOIR_INFLOW, 0, 0, 0,
                         (int64_t)add, add, 0);
        }
    }
    uint32_t xfer = virtual_time_quota(c->ext_xfer, tick, sub);
    bool spatial = (c->phases & LIFE_SPATIAL_ENERGY) != 0;
    bool targeted = (c->phases & LIFE_SUPPLY_TARGETED) != 0;
    bool free_only = (c->phases & LIFE_SUPPLY_FREE_ONLY) != 0;
    for (uint32_t k = 0; k < xfer && e->reservoir > 0; ++k) {
        ++w->counters.supply_attempts;
        size_t i = 0;
        if (targeted) {
            /* Sample uniformly inside the spatial supply zone. */
            uint32_t x = 0, y = 0, ww = c->width, wh = c->height;
            uint32_t zone = c->supply_zone;
            if (zone == LIFE_ZONE_LEFT) {
                x = life_rng_bounded(&w->rng, ww / 2u);
                y = life_rng_bounded(&w->rng, wh);
            } else if (zone == LIFE_ZONE_RIGHT) {
                x = ww / 2u + life_rng_bounded(&w->rng, ww - ww / 2u);
                y = life_rng_bounded(&w->rng, wh);
            } else if (zone == LIFE_ZONE_CENTER) {
                uint32_t x0 = ww / 3u, x1 = ww - ww / 3u;
                uint32_t y0 = wh / 3u, y1 = wh - wh / 3u;
                x = x0 + life_rng_bounded(&w->rng, x1 - x0);
                y = y0 + life_rng_bounded(&w->rng, y1 - y0);
            } else if (zone == LIFE_ZONE_BORDER) {
                uint32_t top_bottom = 2u * ww;
                uint32_t side = wh > 2u ? wh - 2u : 0u;
                uint32_t pick = life_rng_bounded(&w->rng, top_bottom + 2u * side);
                if (pick < ww) { x = pick; y = 0; }
                else if (pick < top_bottom) { x = pick - ww; y = wh - 1u; }
                else {
                    uint32_t q = pick - top_bottom;
                    x = q < side ? 0u : ww - 1u;
                    y = 1u + (q % (side ? side : 1u));
                }
            } else {
                x = life_rng_bounded(&w->rng, ww);
                y = life_rng_bounded(&w->rng, wh);
            }
            i = (size_t)y * ww + x;
        } else {
            i = life_rng_bounded(&w->rng, (uint32_t)w->count);
            if (spatial) {
                uint32_t x = (uint32_t)(i % c->width), y = (uint32_t)(i / c->width);
                if (!life_zone_contains(c->supply_zone, x, y, c->width, c->height)) {
                    ++w->counters.supply_rejected_zone;
                    continue;
                }
            }
        }
        LifeSite *s = &w->sites[i];
        if (!s->type || s->type == LIFE_R || s->type >= LIFE_TYPE_COUNT) {
            ++w->counters.supply_rejected_ineligible;
            continue;
        }
        if (free_only && s->bonds) {
            ++w->counters.supply_rejected_bonded;
            continue;
        }
        if (s->charge >= LIFE_CHARGE_MAX) {
            ++w->counters.supply_rejected_full;
            continue;
        }
        ++s->charge;
        --e->reservoir;
        ++e->supplied;
        ++w->counters.external_supply_units;
        record_event(w, LIFE_EVENT_SUPPLY, i, i, 0, 0, 1, 0);
    }
}
/* Optional spatial heat sinks: remove up to sink_rate heat units per virtual
   time unit from sites inside sink_zone. Removed heat is accounted as
   history.energy_out (never converted to charge or reservoir energy), so the
   global balance remains exact and usable/dispersed energy stay separated. */
static void spatial_sink_phase(LifeWorld *w) {
    const LifeConfig *c = &w->config;
    if (!(c->phases & LIFE_SPATIAL_ENERGY)) return;
    if (c->sink_zone == LIFE_SINK_NONE || !c->sink_rate) return;
    uint32_t quota = virtual_time_quota(c->sink_rate, w->history.tick,
                                        c->substeps ? c->substeps : 1u);
    for (uint32_t k = 0; k < quota; ++k) {
        size_t i = life_rng_bounded(&w->rng, (uint32_t)w->count);
        LifeSite *s = &w->sites[i];
        if (!s->heat) continue;
        uint32_t x = (uint32_t)(i % c->width), y = (uint32_t)(i / c->width);
        if (!life_zone_contains(c->sink_zone, x, y, c->width, c->height)) continue;
        if (w->history.energy_out == UINT64_MAX) return;
        --s->heat;
        ++w->history.energy_out;
        ++w->counters.heat_sink_units;
        record_event(w, LIFE_EVENT_HEAT_SINK, i, i, -1, -1, 1, 0);
    }
}
bool life_step(LifeWorld *w, LifeProfile *profile) {
    if (!w || !w->sites || w->history.tick == UINT64_MAX) return false;
    clock_t t=0;
    if (profile) t=clock();
    w->in_step = true;
    for (unsigned phase=0;phase<5;++phase) {
        unsigned mask = phase==0 ? LIFE_TRANSPORT : phase==1 ? LIFE_DIFFUSION :
                        phase==2 ? LIFE_REACTIONS : LIFE_BONDS;
        if (phase < 4 && !(w->config.phases & mask)) continue;
        if (phase == 4 && w->config.mode != LIFE_CONTROL) continue;
        size_t start=life_rng_bounded(&w->rng,(uint32_t)w->count);
        bool reverse=life_rng_bounded(&w->rng,2) != 0;
        if (phase == 4) {
            for (size_t i=0;i<w->count;++i) w->snapshot[i]=(uint8_t)(w->sites[i].type == LIFE_R);
        }
        for (size_t k=0;k<w->count;++k) {
            size_t i=visit_index(start,k,w->count,reverse);
            if ((phase == 0 || phase == 2 || phase == 3) && w->config.substeps > 1 &&
                life_rng_bounded(&w->rng,w->config.substeps)) continue;
            if (phase == 0) visit_transport(w,i);
            else if (phase == 1) visit_diffusion(w,i);
            else if (phase == 2) {
                if (life_rng_bounded(&w->rng,8)==0)
                    (void)life_try_reaction(w,i,dirs[life_rng_bounded(&w->rng,4)]);
            } else if (phase == 3) {
                unsigned d=dirs[life_rng_bounded(&w->rng,4)];
                if (w->sites[i].bonds & d) {
                    if (w->config.phases & LIFE_BOND_PROPS) {
                        unsigned st = life_bond_stability(w, i, d);
                        unsigned threshold = st >= 2u ? 1u : st == 1u ? 4u : 16u;
                        if (life_rng_bounded(&w->rng,256) < threshold)
                            (void)life_break_bond(w,i,d);
                    } else if (life_rng_bounded(&w->rng,64)==0)
                        (void)life_break_bond(w,i,d);
                } else if (life_rng_bounded(&w->rng,32)==0) (void)life_try_bond(w,i,d);
            } else if (w->snapshot[i]) control_visit(w,i);
        }
        if (profile) {
            clock_t end=clock();
            double seconds=(double)(end-t)/CLOCKS_PER_SEC;
            if (phase==0) profile->transport+=seconds;
            if (phase==1) profile->diffusion+=seconds;
            if (phase==2) profile->chemistry+=seconds;
            if (phase==3) profile->bonds+=seconds;
            if (phase==4) profile->control+=seconds;
            t=end;
        }
    }
    clock_t extra_t = clock();
    if (w->config.phases & LIFE_STRUCT_CHEM) {
        structural_chem_phase(w);
        if (profile) {
            clock_t end = clock();
            profile->structural_chem += (double)(end - extra_t) / CLOCKS_PER_SEC;
            extra_t = end;
        }
    }
    if (w->config.phases & LIFE_EXTENDED) {
        extended_phase(w);
        if (profile) {
            clock_t end = clock();
            profile->extended += (double)(end - extra_t) / CLOCKS_PER_SEC;
            extra_t = end;
        }
    }
    if (w->config.phases & LIFE_BOND_PROPS) {
        bond_energy_phase(w);
        if (profile) {
            clock_t end = clock();
            profile->bond_props += (double)(end - extra_t) / CLOCKS_PER_SEC;
            extra_t = end;
        }
    }
    if (w->config.phases & LIFE_REORGANIZE) {
        reorganization_phase(w);
        if (profile) {
            clock_t end = clock();
            profile->reorganization += (double)(end - extra_t) / CLOCKS_PER_SEC;
            extra_t = end;
        }
    }
    if (w->config.phases & LIFE_COLLECTIVE) {
        collective_phase(w);
        if (profile) {
            clock_t end = clock();
            profile->collective += (double)(end - extra_t) / CLOCKS_PER_SEC;
            extra_t = end;
        }
    }
    if (w->config.phases & LIFE_STRUCT_COPY) {
        structural_copy_phase(w);
        if (profile) {
            clock_t end = clock();
            profile->structural_copy += (double)(end - extra_t) / CLOCKS_PER_SEC;
            extra_t = end;
        }
    }
    if (w->config.phases & LIFE_OPEN_ENERGY) {
        external_phase(w);
        if (profile) {
            clock_t end = clock();
            profile->external += (double)(end - extra_t) / CLOCKS_PER_SEC;
            extra_t = end;
        }
    }
    if (w->config.phases & LIFE_SPATIAL_ENERGY) {
        spatial_sink_phase(w);
        if (profile) {
            clock_t end = clock();
            profile->spatial += (double)(end - extra_t) / CLOCKS_PER_SEC;
            extra_t = end;
        }
    }
    if (w->config.flux) {
        size_t a=life_rng_bounded(&w->rng,(uint32_t)w->count);
        size_t b=life_rng_bounded(&w->rng,(uint32_t)w->count);
        uint32_t sub=w->config.substeps;
        uint32_t add=w->config.flux/sub +
            (w->history.tick%sub < w->config.flux%sub ? 1u : 0u);
        uint32_t take=add;
        if (add > UINT32_MAX-w->sites[a].heat) add=UINT32_MAX-w->sites[a].heat;
        uint64_t room=UINT64_MAX-w->history.initial_energy-w->history.energy_in;
        if (add > room) add=(uint32_t)room;
        (void)life_exchange(w,a,(int64_t)add);
        if (take > w->sites[b].heat) take=w->sites[b].heat;
        (void)life_exchange(w,b,-(int64_t)take);
    }
    ++w->history.tick;
    w->in_step = false;
    return true;
}
bool life_validate(const LifeWorld *w) {
    if (!w || !w->sites || !config_ok(&w->config) ||
        w->count != (size_t)w->config.width*w->config.height || !(w->rng.inc & 1u) ||
        !w->history.next_id) return false;
    bool control=w->config.mode == LIFE_CONTROL;
    if (control && (!w->lineage || !w->parent || !w->born || !w->snapshot)) return false;
    uint64_t replicators=0, children=0;
    for (unsigned g=0;g<4;++g) {
        if (w->history.offspring[g] > w->history.births-children ||
            w->history.offspring[g] > w->history.exposure[g]) return false;
        children+=w->history.offspring[g];
    }
    if (children != w->history.births || w->history.mutations > w->history.births) return false;
    if (control) {
        if (w->history.births > UINT64_MAX-2 ||
            w->history.next_id != w->history.births+2 ||
            w->history.deaths > w->history.births+1) return false;
    } else if (w->history.next_id != 1 || w->history.births ||
               w->history.deaths || w->history.mutations) return false;
    const bool extended = (w->config.phases & LIFE_EXTENDED) != 0;
    const bool open = (w->config.phases & LIFE_OPEN_ENERGY) != 0;
    if (open) {
        if (w->external.initial_reservoir != w->config.ext_stock ||
            w->external.supplied > w->external.initial_reservoir + w->external.inflow ||
            w->external.reservoir !=
                w->external.initial_reservoir + w->external.inflow - w->external.supplied)
            return false;
    } else if (w->external.initial_reservoir || w->external.reservoir ||
               w->external.inflow || w->external.supplied) return false;
    for (size_t i=0;i<w->count;++i) {
        LifeSite s=w->sites[i];
        replicators+=s.type == LIFE_R;
        if (s.type >= LIFE_TYPE_COUNT || (s.bonds & ~15u) ||
            degree(s.bonds)>life_types[s.type].valence ||
            (s.type != LIFE_R && s.gene) || (s.type == LIFE_R && (!control || s.gene > 3))) return false;
        if (s.type == LIFE_D && !extended) return false;
        if (s.charge > (extended ? LIFE_CHARGE_MAX : 0u)) return false;
        if (control) {
            if (s.type == LIFE_R) {
                if (!w->lineage[i] || w->lineage[i] >= w->history.next_id ||
                    (w->lineage[i] == 1 ? (w->parent[i] != 0 || w->born[i] != 0) : !w->parent[i]) ||
                    w->parent[i] >= w->lineage[i] || w->born[i] > w->history.tick) return false;
            } else if (w->lineage[i] || w->parent[i] || w->born[i]) return false;
        }
        for (unsigned k=0;k<4;++k) if (s.bonds & dirs[k]) {
            size_t j;
            if (!life_neighbor(w,i,dirs[k],&j) ||
                !(w->sites[j].bonds & opposite(dirs[k])) || !w->sites[j].type) return false;
            if ((w->config.phases & LIFE_BOND_PROPS) &&
                !bond_weight_types(&w->config, s.type, w->sites[j].type)) return false;
        }
    }
    if (control && replicators != w->history.births+1-w->history.deaths) return false;
    return true;
}
bool life_balanced(const LifeWorld *w) {
    LifeTotals t=life_totals(w);
    const LifeHistory *h=&w->history;
    const LifeExternal *e=&w->external;
    if (e->initial_reservoir > UINT64_MAX-h->initial_energy ||
        e->inflow > UINT64_MAX-h->energy_in) return false;
    uint64_t initial = h->initial_energy + e->initial_reservoir;
    uint64_t inflow = h->energy_in + e->inflow;
    if (inflow > UINT64_MAX-initial || h->energy_out > initial+inflow ||
        t.energy > UINT64_MAX-e->reservoir) return false;
    /* Reservoir ledger and global conservation including the reservoir. */
    if (e->supplied > e->initial_reservoir + e->inflow ||
        e->reservoir != e->initial_reservoir + e->inflow - e->supplied)
        return false;
    return t.mass==h->initial_mass && t.a==h->initial_a && t.b==h->initial_b &&
        t.energy + e->reservoir == initial + inflow - h->energy_out;
}
bool life_events_enable(LifeWorld *w, uint32_t mask) {
    if (!w) return false;
    if (!w->events) w->events=calloc(LIFE_EVENT_CAPACITY,sizeof *w->events);
    if (!w->events) return false;
    w->event_head=0; w->event_count=0; w->event_total=0;
    w->event_mask=mask & LIFE_EMASK_ALL;
    w->events_on=true;
    return true;
}
void life_events_set_mask(LifeWorld *w, uint32_t mask) {
    if (w) w->event_mask=mask & LIFE_EMASK_ALL;
}
void life_events_disable(LifeWorld *w) {
    if (w) w->events_on=false;
}
uint64_t life_events_total(const LifeWorld *w) {
    return w ? w->event_total : 0;
}
size_t life_events_poll(const LifeWorld *w, uint64_t after_seq,
                        LifeEvent *out, size_t max, uint64_t *next_seq) {
    if (next_seq) *next_seq=after_seq;
    if (!w || !out || !max || !w->events || !w->events_on) return 0;
    uint64_t total=w->event_total;
    uint64_t first=total>w->event_count ? total-w->event_count : 0;
    uint64_t start=after_seq>first ? after_seq : first;
    if (start>=total) {
        if (next_seq) *next_seq=total>after_seq ? total : after_seq;
        return 0;
    }
    size_t n=(size_t)(total-start);
    if (n>max) n=max;
    for (size_t k=0;k<n;++k) {
        uint64_t seq=start+k;
        out[k]=w->events[seq % LIFE_EVENT_CAPACITY];
    }
    if (next_seq) *next_seq=start+n;
    return n;
}
size_t life_events_recent(const LifeWorld *w, LifeEvent *out, size_t max) {
    if (!w || !out || !max || !w->events || !w->events_on || !w->event_count) return 0;
    size_t n=w->event_count<max ? w->event_count : max;
    uint64_t start=w->event_total-n;
    for (size_t k=0;k<n;++k)
        out[k]=w->events[(start+k) % LIFE_EVENT_CAPACITY];
    return n;
}
void life_counters_get(const LifeWorld *w, LifeCounters *out) {
    if (!out) return;
    if (!w) { memset(out, 0, sizeof *out); return; }
    *out = w->counters;
}
static uint64_t signature_mix(uint64_t h, uint64_t v) {
    h ^= v + UINT64_C(0x9e3779b97f4a7c15) + (h << 6) + (h >> 2);
    return h;
}
static int compare_u64(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}
typedef struct {
    size_t size;
    uint64_t heat;
    size_t min_index;
    bool has_bond, touches_border;
    bool x0, x1, y0, y1;
} RegionFlood;

static bool region_edge_blocked(const LifeWorld *w, size_t i, size_t j, unsigned d) {
    if (!(w->config.phases & LIFE_COMPARTMENTS)) return false;
    return !(w->sites[i].bonds & d) && (w->sites[i].bonds || w->sites[j].bonds);
}
static void region_flood(LifeWorld *w, size_t start, RegionFlood *out) {
    size_t head = 0, tail = 0;
    w->queue[tail++] = (uint32_t)start;
    w->visited[start] = 1;
    *out = (RegionFlood){0, 0, start, false, false, false, false, false, false};
    while (head < tail) {
        size_t a = w->queue[head++];
        const LifeSite *s = &w->sites[a];
        out->size++;
        out->heat += s->heat;
        if (s->bonds) out->has_bond = true;
        uint32_t x = (uint32_t)(a % w->config.width);
        uint32_t y = (uint32_t)(a / w->config.width);
        if (x == 0 || y == 0 || x + 1u == w->config.width || y + 1u == w->config.height)
            out->touches_border = true;
        if (x == 0) out->x0 = true;
        if (x + 1u == w->config.width) out->x1 = true;
        if (y == 0) out->y0 = true;
        if (y + 1u == w->config.height) out->y1 = true;
        for (unsigned q = 0; q < 4; ++q) {
            unsigned d = dirs[q];
            size_t b;
            if (!life_neighbor(w, a, d, &b) || w->visited[b]) continue;
            if (region_edge_blocked(w, a, b, d)) continue;
            w->visited[b] = 1;
            w->queue[tail++] = (uint32_t)b;
        }
    }
}
bool life_groups(LifeWorld *w, LifeGroups *g) {
    if (!w || !g) return false;
    if (!w->visited) w->visited=malloc(w->count);
    if (!w->queue) w->queue=malloc(w->count*sizeof *w->queue);
    if (!w->visited || !w->queue) return false;
    memset(w->visited,0,w->count);
    *g=(LifeGroups){0};
    uint64_t bond_ends=0;
    size_t max_groups = w->count / 2u + 1u;
    uint64_t *sigs = malloc(max_groups * sizeof *sigs);
    size_t nsig = 0;
    for (size_t i=0;i<w->count;++i) {
        if (!w->sites[i].bonds || w->visited[i]) continue;
        size_t head=0, tail=0;
        w->queue[tail++]=(uint32_t)i; w->visited[i]=1;
        unsigned site_cnt[LIFE_TYPE_COUNT][5] = {{0}};
        unsigned pair_cnt[LIFE_TYPE_COUNT][LIFE_TYPE_COUNT] = {{0}};
        bool any_branch = false;
        uint64_t group_edges = 0;
        while (head<tail) {
            size_t a=w->queue[head++];
            LifeSite sa = w->sites[a];
            unsigned dg=degree(sa.bonds);
            bond_ends+=dg;
            if (dg>=3) { ++g->branched; any_branch = true; }
            if (dg > g->max_degree) g->max_degree = dg;
            if (sa.type < LIFE_TYPE_COUNT) site_cnt[sa.type][dg < 5 ? dg : 4]++;
            for (unsigned k=0;k<4;++k) if (sa.bonds & dirs[k]) {
                size_t b;
                if (life_neighbor(w,a,dirs[k],&b)) {
                    if (a < b) {
                        ++group_edges;
                        uint8_t ta = sa.type < LIFE_TYPE_COUNT ? sa.type : 0;
                        uint8_t tb = w->sites[b].type < LIFE_TYPE_COUNT ? w->sites[b].type : 0;
                        if (ta > tb) { uint8_t t = ta; ta = tb; tb = t; }
                        pair_cnt[ta][tb]++;
                    }
                    if (!w->visited[b]) {
                        w->visited[b]=1; w->queue[tail++]=(uint32_t)b;
                    }
                }
            }
        }
        ++g->groups; g->bonded_sites+=tail;
        if (tail>g->largest) g->largest=tail;
        unsigned bin = tail <= 2 ? 0 : tail == 3 ? 1 : tail == 4 ? 2 :
                       tail == 5 ? 3 : tail <= 10 ? 4 : tail <= 20 ? 5 :
                       tail <= 50 ? 6 : 7;
        g->size_hist[bin]++;
        uint64_t group_cycles = 0;
        if (group_edges + 1u > (uint64_t)tail)
            group_cycles = group_edges + 1u - (uint64_t)tail;
        g->cycles += group_cycles;
        if (group_cycles) g->ring_groups++; else g->tree_groups++;
        if (any_branch) g->branched_groups++;
        uint64_t sig = UINT64_C(14695981039346656037);
        for (unsigned t = 0; t < LIFE_TYPE_COUNT; ++t)
            for (unsigned dg = 0; dg < 5; ++dg)
                sig = signature_mix(sig, site_cnt[t][dg]);
        for (unsigned t1 = 0; t1 < LIFE_TYPE_COUNT; ++t1)
            for (unsigned t2 = t1; t2 < LIFE_TYPE_COUNT; ++t2)
                sig = signature_mix(sig, pair_cnt[t1][t2]);
        sig = signature_mix(sig, group_cycles);
        if (sigs) sigs[nsig++] = sig;
    }
    uint64_t bonds=bond_ends/2u;
    if (g->groups && bonds+g->groups>g->bonded_sites)
        g->cycles=bonds+g->groups-g->bonded_sites;
    if (sigs) {
        qsort(sigs, nsig, sizeof *sigs, compare_u64);
        for (size_t k = 0; k < nsig; ++k)
            if (k == 0 || sigs[k] != sigs[k-1]) g->diverse_signatures++;
        free(sigs);
    }
    /* Edges that the compartments rule treats as thermal walls: not a bond
       and at least one endpoint belongs to a bonded group. */
    for (size_t i = 0; i < w->count; ++i) {
        for (unsigned q = 0; q < 2; ++q) {
            unsigned d = q == 0 ? LIFE_E : LIFE_S;
            size_t j;
            if (!life_neighbor(w, i, d, &j)) continue;
            bool bond = (w->sites[i].bonds & d) != 0;
            if (!bond && (w->sites[i].bonds || w->sites[j].bonds))
                g->boundary_edges++;
        }
    }
    /* Spatial region analysis (instrumentation only, reuses workspace).
       Wall components are bonded groups; non-wall components are connected
       across passable grid edges under the active compartments rule. */
    if (!w->region_class && w->count)
        w->region_class = malloc(w->count);
    if (w->count && !w->region_class) return false;
    if (!(w->config.phases & LIFE_COMPARTMENTS) || !w->count) {
        bool per = w->config.boundary == LIFE_PERIODIC;
        if (w->count) memset(w->region_class,
                             per ? LIFE_REGION_PERIODIC : LIFE_REGION_EXTERIOR,
                             w->count);
        if (per) {
            g->periodic_regions = w->count ? 1 : 0;
            g->periodic_sites = w->count;
            g->periodic_heat = life_totals(w).heat;
        } else {
            g->exterior_regions = w->count ? 1 : 0;
            g->exterior_sites = w->count;
            g->exterior_heat = life_totals(w).heat;
        }
        g->wall_blocked_edges = 0;
        g->permeable_boundary_edges = g->boundary_edges;
        return true;
    }
    memset(w->visited, 0, w->count);
    for (size_t i = 0; i < w->count; ++i) {
        if (w->visited[i]) continue;
        RegionFlood f;
        region_flood(w, i, &f);
        uint8_t cls;
        bool exterior = false, interior = false, periodic = false;
        if (f.has_bond) {
            cls = LIFE_REGION_WALL;
        } else if (w->config.boundary == LIFE_CLOSED) {
            if (f.touches_border) { cls = LIFE_REGION_EXTERIOR; exterior = true; }
            else { cls = LIFE_REGION_INTERIOR; interior = true; }
        } else {
            /* On the torus, touching both opposite borders means the component
               is connected across the periodic seam and wraps the space. */
            bool wraps = (f.x0 && f.x1) || (f.y0 && f.y1);
            if (wraps) { cls = LIFE_REGION_PERIODIC; periodic = true; }
            else { cls = LIFE_REGION_INTERIOR; interior = true; }
        }
        for (size_t k = 0; k < f.size; ++k)
            w->region_class[w->queue[k]] = cls;
        if (exterior) {
            ++g->exterior_regions;
            g->exterior_sites += f.size;
            g->exterior_heat += f.heat;
        } else if (periodic) {
            ++g->periodic_regions;
            g->periodic_sites += f.size;
            g->periodic_heat += f.heat;
        } else if (interior) {
            ++g->interior_regions;
            g->interior_sites += f.size;
            g->interior_heat += f.heat;
            if (f.size > g->largest_interior) g->largest_interior = f.size;
        }
    }
    g->wall_blocked_edges = g->boundary_edges;
    g->permeable_boundary_edges = 0;
    return true;
}
