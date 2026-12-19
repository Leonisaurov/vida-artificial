#include "pc.h"
#include "internal.h"
#include <stdlib.h>
#include <string.h>

static int pop4(uint8_t b) {
    b &= PC_BONDS_MASK;
    int d = 0;
    while (b) { b &= (uint8_t)(b - 1); ++d; }
    return d;
}
static uint8_t rot_bonds(uint8_t b, int r) {
    uint8_t out = 0;
    for (int d = 0; d < 4; ++d)
        if (b & (1u << d)) out |= (uint8_t)(1u << ((d + r) & 3));
    return out;
}
/* Canonical signature of a cell set: invariant under translation and the
   four discrete rotations.  Cells are encoded as (dx, dy, type, orient,
   bonds) in row-major order after translating the bounding box origin. */
uint64_t pc_canonical_sig(const PcWorld *w, const uint32_t *cells, int n,
                          int32_t *buf, size_t cap) {
    if (!w || !cells || n <= 0 || !buf || cap < (size_t)n * 5) return 0;
    uint64_t best = 0;
    bool have = false;
    for (int r = 0; r < 4; ++r) {
        int minx = 1 << 30, miny = 1 << 30;
        for (int i = 0; i < n; ++i) {
            int x = (int)(cells[i] % (uint32_t)w->width);
            int y = (int)(cells[i] / (uint32_t)w->width);
            int rx, ry;
            switch (r) {
                case 0: rx = x; ry = y; break;
                case 1: rx = -y; ry = x; break;
                case 2: rx = -x; ry = -y; break;
                default: rx = y; ry = -x; break;
            }
            if (rx < minx) minx = rx;
            if (ry < miny) miny = ry;
        }
        for (int i = 0; i < n; ++i) {
            int x = (int)(cells[i] % (uint32_t)w->width);
            int y = (int)(cells[i] / (uint32_t)w->width);
            int rx, ry;
            switch (r) {
                case 0: rx = x; ry = y; break;
                case 1: rx = -y; ry = x; break;
                case 2: rx = -x; ry = -y; break;
                default: rx = y; ry = -x; break;
            }
            const PcSite *s = &w->sites[cells[i]];
            buf[i * 5 + 0] = rx - minx;
            buf[i * 5 + 1] = ry - miny;
            buf[i * 5 + 2] = s->type;
            buf[i * 5 + 3] = (int32_t)((s->orient + r) & 3);
            buf[i * 5 + 4] = (int32_t)rot_bonds(s->bonds, r);
        }
        /* insertion sort by (y, x, type, orient, bonds) */
        for (int i = 1; i < n; ++i) {
            int32_t key[5];
            memcpy(key, &buf[i * 5], sizeof key);
            int j = i - 1;
            while (j >= 0) {
                int cmp = 0;
                for (int k = 0; k < 5; ++k) {
                    if (buf[j * 5 + k] != key[k]) {
                        cmp = buf[j * 5 + k] < key[k] ? -1 : 1;
                        break;
                    }
                }
                if (cmp <= 0) break;
                memcpy(&buf[(j + 1) * 5], &buf[j * 5], sizeof key);
                --j;
            }
            memcpy(&buf[(j + 1) * 5], key, sizeof key);
        }
        uint64_t h = UINT64_C(14695981039346656037);
        for (int i = 0; i < n * 5; ++i) {
            uint32_t v = (uint32_t)buf[i];
            for (int b = 0; b < 4; ++b)
                h = (h ^ (unsigned char)(v >> (8 * b))) *
                    UINT64_C(1099511628211);
        }
        if (!have || h < best) { best = h; have = true; }
    }
    return best;
}
void pc_measure(PcWorld *w, PcSnapshot *out) {
    memset(out, 0, sizeof *out);
    if (!w || !w->sites) return;
    memset(w->seen, 0, w->count);
    for (int y = 0; y < w->height; ++y) {
        for (int x = 0; x < w->width; ++x) {
            size_t idx = (size_t)y * (size_t)w->width + (size_t)x;
            const PcSite *s = &w->sites[idx];
            if (!s->type) { ++out->free_sites; continue; }
            ++out->occupied;
            out->internal += pc_internal(s->type);
            out->heat += s->heat;
            out->charge += s->charge;
            if (s->type == PC_W) ++out->active_sites;
            out->atom_x += pc_atom_x[s->type];
            out->atom_y += pc_atom_y[s->type];
            out->atom_z += pc_atom_z[s->type];
            out->atom_p += pc_atom_p[s->type];
            out->atom_q += pc_atom_q[s->type];
            out->mass += pc_mass(s->type);
        }
    }
    out->potential = (uint64_t)pc_potential_energy(w);
    int edges = 0;
    for (size_t i = 0; i < w->count; ++i)
        edges += pop4(w->sites[i].bonds);
    edges /= 2;
    out->edges = edges;
    /* bonded components and signatures */
    uint64_t *sig_list = NULL;
    size_t sig_n = 0, sig_cap = 0;
    for (int y = 0; y < w->height; ++y) {
        for (int x = 0; x < w->width; ++x) {
            size_t start = (size_t)y * (size_t)w->width + (size_t)x;
            if (w->seen[start] || !w->sites[start].type) continue;
            uint32_t head = 0, tail = 0;
            w->queue[tail++] = (uint32_t)start;
            w->seen[start] = 1;
            int size = 0, maxdeg = 0, memb = 0, tmpl = 0, degsum = 0;
            bool has_bond = false;
            uint32_t charge_sum = 0;
            while (head < tail) {
                uint32_t c = w->queue[head++];
                int cx = (int)(c % (uint32_t)w->width);
                int cy = (int)(c / (uint32_t)w->width);
                const PcSite *s = &w->sites[c];
                w->group_id[c] = (uint32_t)start;
                ++size;
                int deg = pop4(s->bonds);
                degsum += deg;
                if (deg > maxdeg) maxdeg = deg;
                if (deg) has_bond = true;
                if (s->type == PC_X || s->type == PC_Y) ++memb;
                if (s->type == PC_P || s->type == PC_Q) ++tmpl;
                charge_sum += s->charge;
                for (int d = 0; d < 4; ++d) {
                    if (!(s->bonds & (1u << d))) continue;
                    int nx, ny;
                    if (!pc_neighbor(w, cx, cy, d, &nx, &ny)) continue;
                    size_t ni = (size_t)ny * (size_t)w->width + (size_t)nx;
                    if (w->seen[ni]) continue;
                    w->seen[ni] = 1;
                    w->queue[tail++] = (uint32_t)ni;
                }
            }
            ++out->groups;
            if (size > out->largest) out->largest = size;
            if (maxdeg > out->max_degree) out->max_degree = maxdeg;
            if (size > 1 && has_bond) out->bonded_sites += size;
            if (size > 1 && memb == size) {
                ++out->membranes;
                if (degsum / 2 >= size) ++out->closed_membranes;
            }
            if (size > 1 && tmpl == size) ++out->templates;
            if (size > 1 && has_bond) out->charge_in_groups += charge_sum;
            else out->charge_in_free += charge_sum;
            if (size > 1 && has_bond) {
                uint64_t sig = pc_canonical_sig(w, w->queue, size, w->canon_buf,
                                                w->canon_cap);
                bool seen_sig = false;
                for (size_t k = 0; k < sig_n; ++k)
                    if (sig_list[k] == sig) { seen_sig = true; break; }
                if (!seen_sig) {
                    if (sig_n == sig_cap) {
                        size_t nc = sig_cap ? sig_cap * 2 : 64;
                        uint64_t *tmp = realloc(sig_list, nc * sizeof *tmp);
                        if (tmp) { sig_list = tmp; sig_cap = nc; }
                    }
                    if (sig_n < sig_cap) sig_list[sig_n++] = sig;
                }
            }
        }
    }
    out->distinct_sigs = (int)sig_n;
    free(sig_list);
    /* cycles = edges - sites + components (bonded graph) */
    int cyc = edges - out->bonded_sites +
              (out->bonded_sites ? 0 : 0);
    /* count bonded components (size > 1) for the cycle formula */
    int bcomp = 0;
    memset(w->seen, 0, w->count);
    for (int y = 0; y < w->height; ++y) {
        for (int x = 0; x < w->width; ++x) {
            size_t start = (size_t)y * (size_t)w->width + (size_t)x;
            const PcSite *s = &w->sites[start];
            if (!s->type || w->seen[start] || !(s->bonds & PC_BONDS_MASK))
                continue;
            uint32_t head = 0, tail = 0;
            w->queue[tail++] = (uint32_t)start;
            w->seen[start] = 1;
            int size = 0;
            while (head < tail) {
                uint32_t c = w->queue[head++];
                int cx = (int)(c % (uint32_t)w->width);
                int cy = (int)(c / (uint32_t)w->width);
                ++size;
                const PcSite *cs = &w->sites[c];
                for (int d = 0; d < 4; ++d) {
                    if (!(cs->bonds & (1u << d))) continue;
                    int nx, ny;
                    if (!pc_neighbor(w, cx, cy, d, &nx, &ny)) continue;
                    size_t ni = (size_t)ny * (size_t)w->width + (size_t)nx;
                    if (w->seen[ni]) continue;
                    w->seen[ni] = 1;
                    w->queue[tail++] = (uint32_t)ni;
                }
            }
            if (size > 1) ++bcomp;
        }
    }
    cyc = edges - out->bonded_sites + bcomp;
    out->cycles = cyc > 0 ? cyc : 0;
}
size_t pc_memory_bytes(const PcWorld *w, size_t *workspace_out) {
    if (!w) { if (workspace_out) *workspace_out = 0; return 0; }
    size_t state = w->count * sizeof(PcSite);
    size_t ws = w->count * (1 + sizeof(uint32_t) * 2) +
                w->canon_cap * sizeof(int32_t);
    if (workspace_out) *workspace_out = ws;
    return state + ws;
}
