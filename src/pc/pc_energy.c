#include "pc.h"
#include <string.h>

/* Reference tables.  Arms are N,E,S,W at orientation 0; orientation rotates
   them clockwise (arm at direction d = base[(d - orient) & 3]).
   X: {N:1,S:3} straight membrane unit (valence 2, internal 2)
   Y: {N:1,E:3} bent membrane unit/corner (valence 2, internal 2)
   Z: no arms, low-energy store (valence 0, internal 4, mass 2)
   W: no arms, high-energy store isomer of Z (valence 0, internal 6, mass 2)
   P: {N:2,E:1,S:2} template monomer (valence 3, internal 2)
   Q: {N:2,E:2,S:2,W:3} complement (valence 4, internal 2)
   Z and W share composition: one Z atom each. */
const uint8_t pc_base_arms[PC_TYPE_COUNT][4] = {
    {0, 0, 0, 0}, /* empty */
    {1, 0, 3, 0}, /* X */
    {1, 3, 0, 0}, /* Y */
    {0, 0, 0, 0}, /* Z */
    {0, 0, 0, 0}, /* W */
    {2, 1, 2, 0}, /* P */
    {2, 2, 2, 3}  /* Q */
};
const uint8_t pc_internal_table[PC_TYPE_COUNT] = {0, 2, 2, 4, 6, 2, 2};
const uint8_t pc_mass_table[PC_TYPE_COUNT] = {0, 1, 1, 2, 2, 1, 1};
const uint8_t pc_valence_table[PC_TYPE_COUNT] = {0, 2, 2, 0, 0, 3, 4};
const uint8_t pc_atom_x[PC_TYPE_COUNT] = {0, 1, 0, 0, 0, 0, 0};
const uint8_t pc_atom_y[PC_TYPE_COUNT] = {0, 0, 1, 0, 0, 0, 0};
const uint8_t pc_atom_z[PC_TYPE_COUNT] = {0, 0, 0, 1, 1, 0, 0};
const uint8_t pc_atom_p[PC_TYPE_COUNT] = {0, 0, 0, 0, 0, 1, 0};
const uint8_t pc_atom_q[PC_TYPE_COUNT] = {0, 0, 0, 0, 0, 0, 1};

unsigned pc_internal(uint8_t type) {
    return type < PC_TYPE_COUNT ? pc_internal_table[type] : 0;
}
unsigned pc_mass(uint8_t type) {
    return type < PC_TYPE_COUNT ? pc_mass_table[type] : 0;
}
uint8_t pc_arms(uint8_t type, uint8_t orient, int dir) {
    if (type >= PC_TYPE_COUNT || dir < 0 || dir > 3) return 0;
    return pc_base_arms[type][(dir - (int)(orient & 3u) + 4) & 3];
}
unsigned pc_valence(const PcConfig *c, uint8_t type) {
    if (type >= PC_TYPE_COUNT) return 0;
    (void)c;
    return pc_valence_table[type];
}
/* Compatibility classes: 1<->3 weight 3 (strong), 2<->2 weight 1 (weak).
   Arm value 0 never bonds.  The config toggles restrict which families may
   participate so mechanisms can be validated in isolation. */
unsigned pc_bond_class(const PcConfig *c, uint8_t ta, uint8_t oa, int d,
                       uint8_t tb, uint8_t ob) {
    if (ta == PC_EMPTY || tb == PC_EMPTY || ta >= PC_TYPE_COUNT ||
        tb >= PC_TYPE_COUNT) return 0;
    bool ma = (ta == PC_X || ta == PC_Y);
    bool mb = (tb == PC_X || tb == PC_Y);
    bool pa = (ta == PC_P || ta == PC_Q);
    bool pb = (tb == PC_P || tb == PC_Q);
    if (ma && mb) { if (!c->membrane_bonds) return 0; }
    else if (pa && pb) { if (!c->template_bonds) return 0; }
    else if (ma && pb) { if (!c->membrane_bonds || !c->template_bonds) return 0; }
    else if (pa && mb) { if (!c->membrane_bonds || !c->template_bonds) return 0; }
    else return 0; /* Z/W do not bond */
    uint8_t a = pc_arms(ta, oa, d);
    uint8_t b = pc_arms(tb, ob, (d + 2) & 3);
    if (a == 0 || b == 0) return 0;
    if ((a == 1 && b == 3) || (a == 3 && b == 1)) return 3;
    if (a == 2 && b == 2) return 1;
    return 0;
}
static int dir_x(int d) { static const int dx[4] = {0, 1, 0, -1}; return dx[d]; }
static int dir_y(int d) { static const int dy[4] = {-1, 0, 1, 0}; return dy[d]; }
/* Neighbor coordinate; returns false at closed edges. */
static bool neighbor(const PcWorld *w, int x, int y, int d, int *nx, int *ny) {
    int px = x + dir_x(d), py = y + dir_y(d);
    if (w->config.periodic) {
        if (px < 0) px += w->width;
        if (px >= w->width) px -= w->width;
        if (py < 0) py += w->height;
        if (py >= w->height) py -= w->height;
    } else if (px < 0 || py < 0 || px >= w->width || py >= w->height) {
        return false;
    }
    *nx = px; *ny = py;
    return true;
}
bool pc_neighbor(const PcWorld *w, int x, int y, int d, int *nx, int *ny) {
    return neighbor(w, x, y, d, nx, ny);
}
const PcSite *pc_site(const PcWorld *w, int x, int y) {
    if (x < 0 || y < 0 || x >= w->width || y >= w->height) return NULL;
    return &w->sites[(size_t)y * (size_t)w->width + (size_t)x];
}
PcSite *pc_site_mut(PcWorld *w, int x, int y) {
    if (x < 0 || y < 0 || x >= w->width || y >= w->height) return NULL;
    return &w->sites[(size_t)y * (size_t)w->width + (size_t)x];
}
int64_t pc_potential_energy(const PcWorld *w) {
    int64_t pot = 0;
    for (int y = 0; y < w->height; ++y) {
        for (int x = 0; x < w->width; ++x) {
            const PcSite *s = &w->sites[(size_t)y * (size_t)w->width + (size_t)x];
            if (s->type == PC_EMPTY) continue;
            for (int d = 1; d <= 2; ++d) { /* E and S count each edge once */
                if (!(s->bonds & (1u << d))) continue;
                int nx, ny;
                if (!neighbor(w, x, y, d, &nx, &ny)) continue;
                const PcSite *b = &w->sites[(size_t)ny * (size_t)w->width +
                                            (size_t)nx];
                pot += (int64_t)pc_bond_class(&w->config, s->type, s->orient, d,
                                              b->type, b->orient);
            }
        }
    }
    return pot;
}
int64_t pc_total_energy(const PcWorld *w) {
    int64_t total = 0;
    for (int y = 0; y < w->height; ++y) {
        for (int x = 0; x < w->width; ++x) {
            const PcSite *s = &w->sites[(size_t)y * (size_t)w->width + (size_t)x];
            total += (int64_t)pc_internal(s->type) + (int64_t)s->heat +
                     (int64_t)s->charge;
        }
    }
    return total - pc_potential_energy(w);
}
uint64_t pc_charge_sum(const PcWorld *w) {
    uint64_t sum = 0;
    for (size_t i = 0; i < w->count; ++i) sum += w->sites[i].charge;
    return sum;
}
bool pc_audit(const PcWorld *w) {
    if (!w || !w->sites) return false;
    for (int y = 0; y < w->height; ++y) {
        for (int x = 0; x < w->width; ++x) {
            const PcSite *s = &w->sites[(size_t)y * (size_t)w->width + (size_t)x];
            if (s->type >= PC_TYPE_COUNT) return false;
            if (s->heat > PC_MAX_HEAT || s->charge > PC_CHARGE_MAX) return false;
            if (s->orient > 3) return false;
            if ((s->bonds & ~(PC_BONDS_MASK | PC_ACTIVE_BIT)) != 0) return false;
            if (s->type == PC_EMPTY && (s->bonds || s->heat || s->charge))
                return false;
            int deg = 0;
            for (int d = 0; d < 4; ++d) {
                if (!(s->bonds & (1u << d))) continue;
                ++deg;
                int nx, ny;
                if (!neighbor(w, x, y, d, &nx, &ny)) return false;
                const PcSite *b = &w->sites[(size_t)ny * (size_t)w->width +
                                            (size_t)nx];
                if (!(b->bonds & (1u << ((d + 2) & 3)))) return false;
                if (pc_bond_class(&w->config, s->type, s->orient, d,
                                  b->type, b->orient) == 0) return false;
            }
            if (deg > (int)pc_valence(&w->config, s->type)) return false;
        }
    }
    int64_t physical = pc_total_energy(w);
    /* Exact ledger: E + reservoir + flow_out == E0 + R0.  Supply moves one
       unit from reservoir to physical energy; sink moves heat to flow_out. */
    int64_t lhs = physical + (int64_t)w->reservoir + (int64_t)w->flow_out;
    int64_t rhs = w->initial_total + (int64_t)w->config.reservoir;
    return lhs == rhs;
}
