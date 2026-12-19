#include "alt.h"
#include <string.h>

const uint16_t alt_internal[ALT_TYPE_COUNT] = {0, 3, 1, 3, 4};
const uint8_t alt_active_energy[ALT_TYPE_COUNT] = {0, 2, 2, 3, 3};
/* Elemental mass/composition: C and D contain two abstract atoms (A+B). */
const uint8_t alt_mass[ALT_TYPE_COUNT] = {0, 1, 1, 2, 2};
/* Spatial occupancy: every non-empty site occupies exactly one cell. */
const uint8_t alt_occupancy[ALT_TYPE_COUNT] = {0, 1, 1, 1, 1};
const uint8_t alt_atom_a[ALT_TYPE_COUNT] = {0, 1, 0, 1, 1};
const uint8_t alt_atom_b[ALT_TYPE_COUNT] = {0, 0, 1, 1, 1};
const uint8_t alt_legacy_valence[ALT_TYPE_COUNT] = {0, 1, 1, 2, 3};
const uint8_t alt_base_arms[ALT_TYPE_COUNT][4] = {
    {0, 0, 0, 0}, {2, 0, 0, 0}, {1, 1, 0, 0},
    {2, 1, 1, 0}, {2, 2, 1, 1}
};
/* Phase-20 selective complementary arms (values 1/2/3):
   1 (donor) faces 3 (acceptor) with weight 3; 2 faces only 2 with weight 1.
   A has one donor arm, B one acceptor arm, C is a straight donor/acceptor
   pair (N=1, S=3) and D is a bent donor/weak-acceptor pair (N=1, E=2).
   Thus A+B can react when facing, C chains head-to-tail, D pairs weakly
   with D when its 2 arm faces another 2 arm, and other pairs are rejected. */
const uint8_t alt_select_arms[ALT_TYPE_COUNT][4] = {
    {0, 0, 0, 0}, {1, 0, 0, 0}, {3, 0, 0, 0},
    {1, 0, 3, 0}, {1, 2, 0, 0}
};
/* Phase-21 compact branched arm geometry (index 0=N,1=E,2=S,3=W):
   A has three donor arms, B two acceptors plus one weak arm, C is a
   bifunctional donor/acceptor linker and D is a tetrafunctional node with
   strong and weak faces.  Geometry lives here; the energetic affinity table
   below is independent from it. */
const uint8_t alt_branch_arms[ALT_TYPE_COUNT][4] = {
    {0, 0, 0, 0}, {1, 1, 1, 0}, {3, 3, 2, 0},
    {1, 3, 0, 0}, {1, 3, 2, 2}
};
unsigned alt_branch_affinity_weight(uint8_t a, uint8_t b) {
    if (!a || !b) return 0;
    if ((a == 1 && b == 3) || (a == 3 && b == 1)) return 3;
    if (a == 2 && b == 2) return 1;
    return 0;
}
static const uint8_t (*arm_table(const AltConfig *c))[4] {
    if (c->branched) return alt_branch_arms;
    return c->selective ? alt_select_arms : alt_base_arms;
}
static const int8_t ADX[4] = {0, 1, 0, -1};
static const int8_t ADY[4] = {-1, 0, 1, 0};

uint8_t alt_arms(const AltConfig *c, uint8_t type, uint8_t orient) {
    if (!type || type >= ALT_TYPE_COUNT) return 0;
    if (!c->arms && !c->selective && !c->branched) return 0;
    uint8_t out = 0;
    const uint8_t (*tab)[4] = arm_table(c);
    for (int d = 0; d < 4; ++d) {
        uint8_t a = tab[type][(d + orient) & 3];
        out |= (uint8_t)(a << (2 * d));
    }
    return out;
}
uint8_t alt_arm_at(const AltConfig *c, const AltSite *s, int d) {
    if (d < 0 || d > 3 || !s->type) return 0;
    uint8_t a = alt_arms(c, s->type, s->orient);
    return (uint8_t)((a >> (2 * d)) & 3u);
}
unsigned alt_valence(const AltConfig *c, uint8_t type) {
    if (!type || type >= ALT_TYPE_COUNT) return 0;
    if ((c->arm_valence || c->branched) && (c->arms || c->selective || c->branched)) {
        unsigned n = 0;
        const uint8_t (*tab)[4] = arm_table(c);
        for (int d = 0; d < 4; ++d) if (tab[type][(d + 0) & 3]) ++n;
        return n;
    }
    return alt_legacy_valence[type];
}
static unsigned legacy_weight(uint8_t a, uint8_t b) {
    if (!a || !b || a >= ALT_TYPE_COUNT || b >= ALT_TYPE_COUNT) return 0;
    if ((a == 1 && b == 2) || (a == 2 && b == 1) ||
        (a == 3 && b == 4) || (a == 4 && b == 3)) return 2;
    if ((a == 1 && b == 1) || (a == 2 && b == 2) || (a == 4 && b == 4))
        return 0;
    return 1;
}
unsigned alt_bond_weight(const AltConfig *c, uint8_t ta, uint8_t oa, int dir,
                         uint8_t tb, uint8_t ob) {
    if (dir < 0 || dir > 3) return 0;
    if (!c->arms && !c->selective && !c->branched)
        return legacy_weight(ta, tb);
    uint8_t aa = alt_arm_at(c, &(AltSite){.type=ta, .orient=oa}, dir);
    uint8_t bb = alt_arm_at(c, &(AltSite){.type=tb, .orient=ob}, (dir + 2) & 3);
    if (!aa || !bb) return 0;
    if (c->branched) {
        if (!c->affinity) return 1; /* geometry only: affinities disabled */
        return alt_branch_affinity_weight(aa, bb);
    }
    if (c->selective) {
        if (!c->affinity) return 1; /* geometry only: affinities disabled */
        if ((aa == 1 && bb == 3) || (aa == 3 && bb == 1)) return 3;
        if (aa == 2 && bb == 2) return 1;
        return 0;
    }
    if (!c->affinity) return 1;
    unsigned diff = aa > bb ? (unsigned)(aa - bb) : (unsigned)(bb - aa);
    if (diff > 1) return 0;
    return aa < bb ? aa : bb;
}
int alt_site_mass(uint8_t type) {
    return type < ALT_TYPE_COUNT ? alt_mass[type] : 0;
}
unsigned alt_site_degree(uint8_t bonds) {
    unsigned n = 0;
    for (int d = 0; d < 4; ++d) if ((bonds & ALT_BONDS_MASK) & (1u << d)) ++n;
    return n;
}
bool alt_site_active(const AltSite *s) {
    return s && s->type && (s->bonds & ALT_ACTIVE_BIT);
}
int64_t alt_chemical_energy(const AltWorld *w) {
    int64_t e = 0;
    for (size_t i = 0; i < w->count; ++i) {
        const AltSite *s = &w->sites[i];
        if (s->type && (s->bonds & ALT_ACTIVE_BIT))
            e += alt_active_energy[s->type];
    }
    return e;
}
static int degree8(uint8_t bonds) { return (int)alt_site_degree(bonds); }
int64_t alt_potential_energy(const AltWorld *w) {
    int64_t p = 0;
    for (int y = 0; y < w->height; ++y) {
        for (int x = 0; x < w->width; ++x) {
            const AltSite *s = &w->sites[y * w->width + x];
            if (!s->type) continue;
            for (int q = 0; q < 2; ++q) {
                int d = q == 0 ? 1 : 2;
                if (!(s->bonds & (1u << d))) continue;
                int nx = x + ADX[d], ny = y + ADY[d];
                if (nx < 0 || ny < 0 || nx >= w->width || ny >= w->height) continue;
                const AltSite *b = &w->sites[ny * w->width + nx];
                unsigned bw = alt_bond_weight(&w->config, s->type, s->orient, d,
                                              b->type, b->orient);
                p += bw;
            }
        }
    }
    return p;
}
int64_t alt_total_energy(const AltWorld *w, int64_t *bond_energy_out) {
    int64_t internal = 0, heat = 0, charge = 0;
    for (size_t i = 0; i < w->count; ++i) {
        const AltSite *s = &w->sites[i];
        if (!s->type) continue;
        internal += alt_internal[s->type];
        heat += s->heat;
        charge += s->charge;
    }
    int64_t bond = alt_potential_energy(w);
    int64_t chem = alt_chemical_energy(w);
    if (bond_energy_out) *bond_energy_out = bond;
    int64_t sign = w->config.potential ? -1 : 1;
    return internal + heat + charge + chem + sign * bond +
           (int64_t)w->reservoir + (int64_t)w->sink_out +
           w->disturbance_out;
}
uint64_t alt_charge_sum(const AltWorld *w) {
    uint64_t c = 0;
    for (size_t i = 0; i < w->count; ++i)
        if (w->sites[i].type) c += w->sites[i].charge;
    return c;
}
bool alt_audit(const AltWorld *w, int64_t *bond_energy_out) {
    if (!w || !w->sites || w->width <= 0 || w->height <= 0) return false;
    if ((size_t)w->width * (size_t)w->height != w->count) return false;
    const AltConfig *c = &w->config;
    for (int y = 0; y < w->height; ++y) {
        for (int x = 0; x < w->width; ++x) {
            const AltSite *s = &w->sites[y * w->width + x];
            if (!s->type) {
                if (s->heat || s->bonds || s->orient || s->charge) return false;
                continue;
            }
            if (s->type >= ALT_TYPE_COUNT) return false;
            if (s->orient > 3) return false;
            if (s->charge > ALT_CHARGE_MAX) return false;
            if (s->heat > ALT_MAX_HEAT) return false;
            if (s->bonds & 0x70u) return false; /* only bits 0-3 and active */
            if (degree8(s->bonds) > (int)alt_valence(c, s->type)) return false;
            for (int d = 0; d < 4; ++d) {
                if (!(s->bonds & (1u << d))) continue;
                int nx = x + ADX[d], ny = y + ADY[d];
                if (nx < 0 || ny < 0 || nx >= w->width || ny >= w->height)
                    return false;
                const AltSite *b = &w->sites[ny * w->width + nx];
                if (!b->type || !(b->bonds & (1u << ((d + 2) & 3)))) return false;
                if (!alt_bond_weight(c, s->type, s->orient, d,
                                     b->type, b->orient)) return false;
            }
        }
    }
    int64_t bond = 0;
    if (alt_total_energy(w, &bond) != w->initial_total) return false;
    if (bond_energy_out) *bond_energy_out = bond;
    uint64_t current = alt_charge_sum(w);
    if ((uint64_t)w->initial_charge + w->supplied +
        w->counters.charge_from_chem !=
        current + w->counters.charge_spent_bonds +
        w->counters.charge_spent_chem + w->counters.charge_spent_move +
        w->counters.charge_to_heat + w->counters.charge_to_chem +
        w->charge_disturbed)
        return false;
    uint64_t drawn = w->supplied + w->counters.excitation_energy;
    if (w->reservoir_initial < drawn) return false;
    if (w->reservoir_initial - drawn != w->reservoir) return false;
    uint64_t aa = 0, ab = 0;
    for (size_t i = 0; i < w->count; ++i) {
        const AltSite *s = &w->sites[i];
        if (!s->type) continue;
        aa += alt_atom_a[s->type];
        ab += alt_atom_b[s->type];
    }
    if (aa + w->atom_a_disturbed != w->initial_atom_a) return false;
    if (ab + w->atom_b_disturbed != w->initial_atom_b) return false;
    return true;
}
