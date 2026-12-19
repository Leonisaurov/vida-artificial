#include "alt.h"
#include <stdlib.h>
#include <string.h>

static const int8_t DX[4] = {0, 1, 0, -1};
static const int8_t DY[4] = {-1, 0, 1, 0};
static int degree8(uint8_t b) { return (int)alt_site_degree(b); }
static uint64_t fnv1a(uint64_t h, uint32_t v) {
    for (int k = 0; k < 4; ++k)
        h = (h ^ (unsigned char)(v >> (8 * k))) * UINT64_C(1099511628211);
    return h;
}
static int cmp_i32(const void *a, const void *b) {
    int32_t x = *(const int32_t *)a, y = *(const int32_t *)b;
    return (x > y) - (x < y);
}
uint64_t alt_canonical_sig(const AltWorld *w, const uint32_t *cells, int n,
                           int32_t *buf, size_t cap) {
    if (!w || !cells || n <= 0 || !buf || cap < (size_t)n) return 0;
    uint64_t best = UINT64_MAX;
    for (int rot = 0; rot < 4; ++rot) {
        int minx = 1 << 30, miny = 1 << 30;
        for (int r = 0; r < n; ++r) {
            uint32_t u = cells[r];
            int x = (int)(u % (uint32_t)w->width);
            int y = (int)(u / (uint32_t)w->width);
            for (int q = 0; q < rot; ++q) { int t = x; x = -y; y = t; }
            if (x < minx) minx = x;
            if (y < miny) miny = y;
        }
        for (int r = 0; r < n; ++r) {
            const AltSite *s = &w->sites[cells[r]];
            int x = (int)(cells[r] % (uint32_t)w->width);
            int y = (int)(cells[r] / (uint32_t)w->width);
            for (int q = 0; q < rot; ++q) { int t = x; x = -y; y = t; }
            x -= minx; y -= miny;
            uint8_t bonds = 0;
            for (int d = 0; d < 4; ++d)
                if (s->bonds & (1u << d))
                    bonds |= (uint8_t)(1u << ((d + rot) & 3));
            uint8_t orient = 0;
            if (w->config.arms || w->config.selective || w->config.branched)
                orient = (uint8_t)((s->orient - rot) & 3);
            uint32_t code = ((uint32_t)x * 1024u + (uint32_t)y) << 11;
            code |= ((uint32_t)s->type << 8) | ((uint32_t)orient << 6) | bonds;
            buf[r] = (int32_t)code;
        }
        qsort(buf, (size_t)n, sizeof(int32_t), cmp_i32);
        uint64_t h = UINT64_C(14695981039346656037);
        for (int r = 0; r < n; ++r) h = fnv1a(h, (uint32_t)buf[r]);
        h = fnv1a(h, (uint32_t)n);
        if (h < best) best = h;
    }
    return best;
}
void alt_measure(AltWorld *w, AltSnapshot *out) {
    AltSnapshot local;
    if (!out) out = &local;
    memset(out, 0, sizeof *out);
    if (!w || !w->sites) return;
    size_t n = w->count;
    int64_t potential = 0;
    for (size_t i = 0; i < n; ++i) {
        const AltSite *s = &w->sites[i];
        if (!s->type) continue;
        out->occupied++;
        out->internal += alt_internal[s->type];
        out->heat += s->heat;
        out->charge += s->charge;
        out->mass += alt_mass[s->type];
        out->atom_a += alt_atom_a[s->type];
        out->atom_b += alt_atom_b[s->type];
        if (s->bonds & ALT_ACTIVE_BIT) {
            out->active_sites++;
            out->chem_energy += alt_active_energy[s->type];
        }
    }
    potential = alt_potential_energy(w);
    out->potential = (uint64_t)potential;
    size_t sig_count = 0;
    for (size_t start = 0; start < n; ++start) {
        const AltSite *s0 = &w->sites[start];
        if (!s0->type || !(s0->bonds & ALT_BONDS_MASK) ||
            w->seen[start]) continue;
        uint32_t head = 0, tail = 0;
        w->queue[tail++] = (uint32_t)start;
        w->seen[start] = 1;
        int edges_twice = 0, maxdeg = 0, size = 0;
        while (head < tail) {
            uint32_t u = w->queue[head++];
            const AltSite *s = &w->sites[u];
            ++size;
            int dg = degree8(s->bonds);
            if (dg > maxdeg) maxdeg = dg;
            edges_twice += dg;
            out->charge_in_groups += s->charge;
            int ux = (int)(u % (uint32_t)w->width);
            int uy = (int)(u / (uint32_t)w->width);
            for (int d = 0; d < 4; ++d) {
                if (!(s->bonds & (1u << d))) continue;
                int vx = ux + DX[d], vy = uy + DY[d];
                if (vx < 0 || vy < 0 || vx >= w->width || vy >= w->height) continue;
                uint32_t v = (uint32_t)((size_t)vy * (size_t)w->width + (size_t)vx);
                if (!w->seen[v]) { w->seen[v] = 1; w->queue[tail++] = v; }
            }
        }
        int edges = edges_twice / 2;
        int cycles = edges - size + 1;
        if (cycles < 0) cycles = 0;
        ++out->groups;
        out->bonded_sites += size;
        out->edges += edges;
        out->cycles += cycles;
        if (cycles > 0) ++out->ring_groups;
        if (maxdeg >= 3) ++out->branched;
        if (maxdeg > out->max_degree) out->max_degree = maxdeg;
        if (size > out->largest) out->largest = size;
        uint64_t sig = alt_canonical_sig(w, w->queue, size, w->canon_buf,
                                         w->canon_cap);
        bool dup = false;
        for (size_t k = 0; k < sig_count; ++k)
            if (w->sig_hashes[k] == sig) { dup = true; break; }
        if (!dup && sig_count < w->sig_cap) w->sig_hashes[sig_count++] = sig;
    }
    out->distinct_sigs = (int)sig_count;
    out->free_sites = out->occupied - out->bonded_sites;
    out->charge_in_free = out->charge - out->charge_in_groups;
    for (size_t i = 0; i < n; ++i) w->seen[i] = 0;
    w->sig_count = sig_count;
}
void alt_sample(AltWorld *w) {
    if (!w || !w->sites) return;
    AltSnapshot m;
    alt_measure(w, &m);
    w->groups_sum += (uint64_t)m.groups;
    if (m.groups > 0) w->active_frames++;
    if (m.charge_in_groups > w->max_charge_in_groups)
        w->max_charge_in_groups = m.charge_in_groups;
    w->sum_charge_in_groups += m.charge_in_groups;
    if (m.charge_in_groups > 0) w->frames_group_charge++;
    if (w->samples == 0) {
        for (size_t i = 0; i < w->count; ++i) {
            uint8_t now = w->sites[i].type &&
                          (w->sites[i].bonds & ALT_BONDS_MASK) ? 1 : 0;
            w->first_bonded[i] = now;
            w->prev_bonded[i] = now;
            if (now) w->first_bonded_sites++;
        }
    } else {
        for (size_t i = 0; i < w->count; ++i) {
            uint8_t now = w->sites[i].type &&
                          (w->sites[i].bonds & ALT_BONDS_MASK) ? 1 : 0;
            if (now != w->prev_bonded[i]) {
                w->turnover_sum++;
                w->prev_bonded[i] = now;
            }
        }
    }
    w->samples++;
}
uint64_t alt_persistence_permille(AltWorld *w) {
    if (!w || !w->first_bonded_sites) return 0;
    uint64_t still = 0;
    for (size_t i = 0; i < w->count; ++i)
        if (w->sites[i].type && (w->sites[i].bonds & ALT_BONDS_MASK) &&
            w->first_bonded[i]) still++;
    w->first_still_bonded = still;
    return still * 1000u / w->first_bonded_sites;
}
size_t alt_memory_bytes(const AltWorld *w, size_t *workspace_out) {
    if (!w) return 0;
    size_t n = w->count;
    size_t state = sizeof *w + n * sizeof(AltSite);
    size_t ws = n * 1 + n * sizeof(uint32_t) * 2 + n * 1 +
                w->canon_cap * sizeof(int32_t) +
                w->sig_cap * sizeof(uint64_t);
    if (workspace_out) *workspace_out = ws;
    return state + ws;
}
bool alt_signature_validate(const AltConfig *c, uint8_t type, uint8_t orient,
                            uint8_t bonds) {
    if (!c || !type || type >= ALT_TYPE_COUNT || orient > 3) return false;
    if (bonds & 0x70u) return false;
    if (degree8(bonds) > (int)alt_valence(c, type)) return false;
    for (int d = 0; d < 4; ++d)
        if ((bonds & (1u << d)) && !alt_arm_at(c, &(AltSite){.type=type,
                .orient=orient}, d))
            return false;
    return true;
}
