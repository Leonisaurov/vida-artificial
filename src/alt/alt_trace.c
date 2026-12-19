#include "alt.h"
#include <stdlib.h>
#include <string.h>

/* Phase-22 exact elemental trace.  Every initial A atom and B atom has a
   unique id; cells of type C/D hold one A id and one B id.  Operations
   performed by the engine move/merge/split ids and append classified
   events.  The trace never modifies AltWorld state, never consumes RNG and
   is never serialized, so worlds run with and without it are identical. */
struct AltTrace {
    int width, height;
    size_t count;
    uint32_t *aid; /* per-cell A atom id (0 none) */
    uint32_t *bid; /* per-cell B atom id (0 none) */
    uint32_t next_a, next_b;
    uint64_t atom_a_total, atom_b_total;
    uint64_t removed_sites, removed_a, removed_b;
    uint64_t events, moves, group_moves, group_move_cells;
    uint64_t bond_formed, bond_broken, fusions, cycles, fragmentations;
    uint64_t attachments, detachments;
    uint64_t incorporate, release, isomerise, free_reaction, catalyzed;
    uint64_t pivots, orientations, relax, transfer, excite, align, conflicts;
    AltTraceEvent *log;
    size_t log_cap, log_n;
    uint64_t truncated;
    /* scratch for connectivity checks (fusion/fragmentation) */
    uint8_t *seen;
    uint32_t *queue;
};

static void log_event(AltTrace *t, AltTraceEvent ev) {
    t->events++;
    if (!t->log) return;
    if (t->log_n < t->log_cap) t->log[t->log_n++] = ev;
    else t->truncated++;
}

AltTrace *alt_trace_create(const AltWorld *w, size_t max_events) {
    if (!w || !w->sites) return NULL;
    AltTrace *t = calloc(1, sizeof *t);
    if (!t) return NULL;
    t->width = w->width;
    t->height = w->height;
    t->count = w->count;
    t->aid = calloc(w->count, sizeof(uint32_t));
    t->bid = calloc(w->count, sizeof(uint32_t));
    t->seen = calloc(w->count, 1);
    t->queue = malloc(w->count * sizeof(uint32_t));
    if (max_events) {
        t->log = malloc(max_events * sizeof *t->log);
        t->log_cap = t->log ? max_events : 0;
    }
    if (!t->aid || !t->bid || !t->seen || !t->queue ||
        (max_events && !t->log)) {
        alt_trace_free(t);
        return NULL;
    }
    for (size_t i = 0; i < w->count; ++i) {
        uint8_t ty = w->sites[i].type;
        if (!ty) continue;
        if (ty == 1 || ty == 3 || ty == 4) t->aid[i] = ++t->next_a;
        if (ty == 2 || ty == 3 || ty == 4) t->bid[i] = ++t->next_b;
    }
    t->atom_a_total = t->next_a;
    t->atom_b_total = t->next_b;
    return t;
}

void alt_trace_free(AltTrace *t) {
    if (!t) return;
    free(t->aid);
    free(t->bid);
    free(t->seen);
    free(t->queue);
    free(t->log);
    free(t);
}

bool alt_trace_attach(AltWorld *w, AltTrace *t) {
    if (!w || !t || !w->sites) return false;
    if ((size_t)w->width * (size_t)w->height != t->count ||
        w->width != t->width || w->height != t->height) return false;
    if (w->trace && w->trace != t) return false;
    w->trace = t;
    return true;
}

void alt_trace_detach(AltWorld *w) {
    if (w) w->trace = NULL;
}

static bool cell_xy(const AltWorld *w, uint32_t cell, int *x, int *y) {
    if ((size_t)cell >= w->count) return false;
    *x = (int)(cell % (uint32_t)w->width);
    *y = (int)(cell / (uint32_t)w->width);
    return true;
}
static uint32_t cell_idx(const AltWorld *w, int x, int y) {
    return (uint32_t)((size_t)y * (size_t)w->width + (size_t)x);
}

/* BFS from `from` to `to` along bonds.  If skip_a >= 0, the direct edge
   between cell skip_a in direction skip_dir and its neighbour is ignored
   (used to detect whether a new bond closes a cycle). */
static bool trace_reach(AltTrace *t, const AltWorld *w, uint32_t from,
                        uint32_t to, long skip_a, int skip_dir) {
    static const int8_t DX[4] = {0, 1, 0, -1};
    static const int8_t DY[4] = {-1, 0, 1, 0};
    if (from == to) return true;
    uint32_t head = 0, tail = 0;
    t->queue[tail++] = from;
    t->seen[from] = 1;
    bool found = false;
    while (head < tail && !found) {
        uint32_t u = t->queue[head++];
        int ux, uy;
        if (!cell_xy(w, u, &ux, &uy)) break;
        const AltSite *s = &w->sites[u];
        for (int d = 0; d < 4; ++d) {
            if (!(s->bonds & (1u << d))) continue;
            if (skip_a >= 0 && u == (uint32_t)skip_a && d == skip_dir) continue;
            if (skip_a >= 0 && u == to &&
                d == ((skip_dir + 2) & 3)) continue;
            int vx = ux + DX[d], vy = uy + DY[d];
            if (vx < 0 || vy < 0 || vx >= w->width || vy >= w->height) continue;
            uint32_t v = cell_idx(w, vx, vy);
            if (t->seen[v]) continue;
            if (v == to) { found = true; break; }
            t->seen[v] = 1;
            t->queue[tail++] = v;
        }
    }
    for (uint32_t k = 0; k < tail; ++k) t->seen[t->queue[k]] = 0;
    return found;
}

void alt_trace_on_move(AltWorld *w, size_t from, size_t to) {
    AltTrace *t = w ? w->trace : NULL;
    if (!t || from >= t->count || to >= t->count) return;
    AltTraceEvent ev;
    memset(&ev, 0, sizeof ev);
    ev.kind = ALT_TRACE_MOVE;
    ev.cell_a = (uint32_t)from; ev.cell_b = (uint32_t)to;
    ev.atom_a1 = t->aid[from]; ev.atom_b1 = t->bid[from];
    t->aid[to] = t->aid[from]; t->bid[to] = t->bid[from];
    t->aid[from] = 0; t->bid[from] = 0;
    t->moves++;
    log_event(t, ev);
}

void alt_trace_on_group_move(AltWorld *w, const uint32_t *origins,
                             uint32_t n, int dir) {
    AltTrace *t = w ? w->trace : NULL;
    if (!t || !origins || dir < 0 || dir > 3) return;
    static const int8_t DX[4] = {0, 1, 0, -1};
    static const int8_t DY[4] = {-1, 0, 1, 0};
    uint32_t *sa = malloc((size_t)n * sizeof(uint32_t));
    uint32_t *sb = malloc((size_t)n * sizeof(uint32_t));
    uint32_t *dst = malloc((size_t)n * sizeof(uint32_t));
    if (!sa || !sb || !dst) { free(sa); free(sb); free(dst); return; }
    bool ok = true;
    for (uint32_t k = 0; k < n; ++k) {
        uint32_t u = origins[k];
        if (u >= t->count) { ok = false; break; }
        int x = 0, y = 0;
        if (!cell_xy(w, u, &x, &y)) { ok = false; break; }
        int vx = x + DX[dir], vy = y + DY[dir];
        if (vx < 0 || vy < 0 || vx >= w->width || vy >= w->height) {
            ok = false; break;
        }
        dst[k] = cell_idx(w, vx, vy);
        sa[k] = t->aid[u]; sb[k] = t->bid[u];
    }
    if (ok) {
        for (uint32_t k = 0; k < n; ++k) {
            t->aid[origins[k]] = 0; t->bid[origins[k]] = 0;
        }
        for (uint32_t k = 0; k < n; ++k) {
            t->aid[dst[k]] = sa[k]; t->bid[dst[k]] = sb[k];
            AltTraceEvent ev;
            memset(&ev, 0, sizeof ev);
            ev.kind = ALT_TRACE_GROUP_MOVE;
            ev.dir = (uint8_t)dir;
            ev.cell_a = origins[k]; ev.cell_b = dst[k];
            ev.atom_a1 = sa[k]; ev.atom_b1 = sb[k];
            log_event(t, ev);
        }
        t->group_moves++;
        t->group_move_cells += n;
    }
    free(sa); free(sb); free(dst);
}

void alt_trace_on_bond(AltWorld *w, size_t a, int dir, size_t b) {
    AltTrace *t = w ? w->trace : NULL;
    if (!t || a >= t->count || b >= t->count || dir < 0 || dir > 3) return;
    const AltSite *sa = &w->sites[a];
    const AltSite *sb = &w->sites[b];
    int deg_a_before = (int)alt_site_degree(sa->bonds) - 1;
    int deg_b_before = (int)alt_site_degree(sb->bonds) - 1;
    if (deg_a_before < 0) deg_a_before = 0;
    if (deg_b_before < 0) deg_b_before = 0;
    bool cycle = trace_reach(t, w, (uint32_t)a, (uint32_t)b, (long)a, dir);
    AltTraceEvent ev;
    memset(&ev, 0, sizeof ev);
    ev.kind = ALT_TRACE_BOND_FORM;
    ev.dir = (uint8_t)dir;
    ev.flags = (uint16_t)((deg_a_before ? 1u : 0u) |
                          (deg_b_before ? 2u : 0u) |
                          (cycle ? 4u : 0u));
    ev.cell_a = (uint32_t)a; ev.cell_b = (uint32_t)b;
    ev.atom_a1 = t->aid[a]; ev.atom_b1 = t->bid[a];
    ev.atom_a2 = t->aid[b]; ev.atom_b2 = t->bid[b];
    t->bond_formed++;
    if (cycle) {
        t->cycles++;
        log_event(t, ev);
    } else if (deg_a_before > 0 && deg_b_before > 0) {
        t->fusions++;
        ev.kind = ALT_TRACE_FUSION;
        log_event(t, ev);
    } else if ((deg_a_before > 0) != (deg_b_before > 0)) {
        t->attachments++;
        ev.kind = ALT_TRACE_ATTACH;
        log_event(t, ev);
    } else {
        log_event(t, ev);
    }
}

void alt_trace_on_break(AltWorld *w, size_t a, int dir, size_t b) {
    AltTrace *t = w ? w->trace : NULL;
    if (!t || a >= t->count || b >= t->count || dir < 0 || dir > 3) return;
    bool connected = trace_reach(t, w, (uint32_t)a, (uint32_t)b, -1, 0);
    const AltSite *sa = &w->sites[a];
    const AltSite *sb = &w->sites[b];
    bool detached = alt_site_degree(sa->bonds) == 0 ||
                    alt_site_degree(sb->bonds) == 0;
    AltTraceEvent ev;
    memset(&ev, 0, sizeof ev);
    ev.kind = ALT_TRACE_BOND_BREAK;
    ev.dir = (uint8_t)dir;
    ev.flags = (uint16_t)((!connected ? 1u : 0u) | (detached ? 2u : 0u));
    ev.cell_a = (uint32_t)a; ev.cell_b = (uint32_t)b;
    ev.atom_a1 = t->aid[a]; ev.atom_b1 = t->bid[a];
    ev.atom_a2 = t->aid[b]; ev.atom_b2 = t->bid[b];
    t->bond_broken++;
    if (!connected) {
        t->fragmentations++;
        ev.kind = ALT_TRACE_FRAGMENTATION;
        log_event(t, ev);
    } else {
        log_event(t, ev);
    }
    if (detached) t->detachments++;
}

void alt_trace_on_merge(AltWorld *w, size_t keep, size_t gone, int kind) {
    AltTrace *t = w ? w->trace : NULL;
    if (!t || keep >= t->count || gone >= t->count || keep == gone) return;
    AltTraceEvent ev;
    memset(&ev, 0, sizeof ev);
    ev.kind = (uint8_t)kind;
    ev.cell_a = (uint32_t)keep; ev.cell_b = (uint32_t)gone;
    ev.atom_a1 = t->aid[keep]; ev.atom_b1 = t->bid[keep];
    ev.atom_a2 = t->aid[gone]; ev.atom_b2 = t->bid[gone];
    if (!t->aid[keep] && t->aid[gone]) t->aid[keep] = t->aid[gone];
    else if (t->aid[keep] && t->aid[gone]) t->conflicts++;
    if (!t->bid[keep] && t->bid[gone]) t->bid[keep] = t->bid[gone];
    else if (t->bid[keep] && t->bid[gone]) t->conflicts++;
    t->aid[gone] = 0; t->bid[gone] = 0;
    if (kind == ALT_TRACE_INCORPORATE) t->incorporate++;
    else if (kind == ALT_TRACE_FREE_REACTION) t->free_reaction++;
    else if (kind == ALT_TRACE_CATALYZED) t->catalyzed++;
    log_event(t, ev);
}

void alt_trace_on_split(AltWorld *w, size_t keep, size_t gone, int kind) {
    AltTrace *t = w ? w->trace : NULL;
    if (!t || keep >= t->count || gone >= t->count || keep == gone) return;
    AltTraceEvent ev;
    memset(&ev, 0, sizeof ev);
    ev.kind = (uint8_t)kind;
    ev.cell_a = (uint32_t)keep; ev.cell_b = (uint32_t)gone;
    ev.atom_a1 = t->aid[keep]; ev.atom_b1 = t->bid[keep];
    ev.atom_a2 = t->aid[gone]; ev.atom_b2 = t->bid[gone];
    if (!t->aid[keep] || !t->bid[keep] || t->aid[gone] || t->bid[gone]) {
        t->conflicts++;
    }
    t->aid[gone] = 0;
    t->bid[gone] = t->bid[keep];
    t->bid[keep] = 0;
    if (kind == ALT_TRACE_RELEASE) t->release++;
    log_event(t, ev);
}

void alt_trace_on_transform(AltWorld *w, size_t cell, int kind) {
    AltTrace *t = w ? w->trace : NULL;
    if (!t || cell >= t->count) return;
    AltTraceEvent ev;
    memset(&ev, 0, sizeof ev);
    ev.kind = (uint8_t)kind;
    ev.cell_a = (uint32_t)cell;
    ev.atom_a1 = t->aid[cell]; ev.atom_b1 = t->bid[cell];
    if (kind == ALT_TRACE_ISOMERISE) t->isomerise++;
    else if (kind == ALT_TRACE_FREE_REACTION) t->free_reaction++;
    else if (kind == ALT_TRACE_CATALYZED) t->catalyzed++;
    else if (kind == ALT_TRACE_INCORPORATE) t->incorporate++;
    else if (kind == ALT_TRACE_RELAX) t->relax++;
    else if (kind == ALT_TRACE_TRANSFER) t->transfer++;
    else if (kind == ALT_TRACE_EXCITE) t->excite++;
    else if (kind == ALT_TRACE_ALIGN) t->align++;
    log_event(t, ev);
}

void alt_trace_on_pivot(AltWorld *w, size_t from, size_t to) {
    AltTrace *t = w ? w->trace : NULL;
    if (!t || from >= t->count || to >= t->count) return;
    AltTraceEvent ev;
    memset(&ev, 0, sizeof ev);
    ev.kind = ALT_TRACE_PIVOT;
    ev.cell_a = (uint32_t)from; ev.cell_b = (uint32_t)to;
    ev.atom_a1 = t->aid[from]; ev.atom_b1 = t->bid[from];
    if (!t->aid[from] && !t->bid[from]) t->conflicts++;
    if (t->aid[to] || t->bid[to]) t->conflicts++;
    t->aid[to] = t->aid[from]; t->bid[to] = t->bid[from];
    t->aid[from] = 0; t->bid[from] = 0;
    t->pivots++;
    log_event(t, ev);
}

void alt_trace_on_orient(AltWorld *w, size_t cell) {
    AltTrace *t = w ? w->trace : NULL;
    if (!t || cell >= t->count) return;
    AltTraceEvent ev;
    memset(&ev, 0, sizeof ev);
    ev.kind = ALT_TRACE_ORIENT;
    ev.cell_a = (uint32_t)cell;
    ev.atom_a1 = t->aid[cell]; ev.atom_b1 = t->bid[cell];
    t->orientations++;
    log_event(t, ev);
}

void alt_trace_on_remove(AltWorld *w, size_t cell) {
    AltTrace *t = w ? w->trace : NULL;
    if (!t || cell >= t->count) return;
    AltTraceEvent ev;
    memset(&ev, 0, sizeof ev);
    ev.kind = ALT_TRACE_REMOVE;
    ev.cell_a = (uint32_t)cell;
    ev.atom_a1 = t->aid[cell]; ev.atom_b1 = t->bid[cell];
    if (t->aid[cell]) { t->removed_a++; t->aid[cell] = 0; }
    if (t->bid[cell]) { t->removed_b++; t->bid[cell] = 0; }
    t->removed_sites++;
    log_event(t, ev);
}

bool alt_trace_audit(const AltTrace *ct, const AltWorld *w) {
    const AltTrace *t = ct;
    if (!t || !w || !w->sites) return false;
    if (w->width != t->width || w->height != t->height ||
        w->count != t->count) return false;
    if (t->conflicts) return false;
    uint8_t *sa = calloc((size_t)t->atom_a_total + 1, 1);
    uint8_t *sb = calloc((size_t)t->atom_b_total + 1, 1);
    if (!sa || !sb) { free(sa); free(sb); return false; }
    bool ok = true;
    uint64_t live_a = 0, live_b = 0;
    for (size_t i = 0; i < w->count && ok; ++i) {
        const AltSite *s = &w->sites[i];
        uint32_t a = t->aid[i], b = t->bid[i];
        if (!s->type) {
            if (a || b) ok = false;
            continue;
        }
        bool need_a = (s->type == 1 || s->type == 3 || s->type == 4);
        bool need_b = (s->type == 2 || s->type == 3 || s->type == 4);
        if (need_a != (a != 0) || need_b != (b != 0)) { ok = false; break; }
        if (a) {
            if (a > t->atom_a_total || sa[a]) { ok = false; break; }
            sa[a] = 1; live_a++;
        }
        if (b) {
            if (b > t->atom_b_total || sb[b]) { ok = false; break; }
            sb[b] = 1; live_b++;
        }
    }
    if (ok) {
        if (live_a + t->removed_a != t->atom_a_total) ok = false;
        if (live_b + t->removed_b != t->atom_b_total) ok = false;
        /* Removed atoms must not still be live anywhere. */
        for (size_t i = 0; i < w->count && ok; ++i) {
            if (!w->sites[i].type) continue;
            if (t->aid[i] > t->atom_a_total || t->bid[i] > t->atom_b_total)
                ok = false;
        }
    }
    free(sa); free(sb);
    return ok;
}

void alt_trace_summary(const AltTrace *ct, const AltWorld *w,
                       AltTraceSummary *out) {
    if (!out) return;
    memset(out, 0, sizeof *out);
    const AltTrace *t = ct;
    if (!t) return;
    uint64_t live_a = 0, live_b = 0;
    if (w && w->sites && w->count == t->count) {
        for (size_t i = 0; i < w->count; ++i) {
            if (t->aid[i]) live_a++;
            if (t->bid[i]) live_b++;
        }
    }
    out->events = t->events;
    out->moves = t->moves;
    out->group_moves = t->group_moves;
    out->group_move_cells = t->group_move_cells;
    out->bond_formed = t->bond_formed;
    out->bond_broken = t->bond_broken;
    out->fusions = t->fusions;
    out->cycles_formed = t->cycles;
    out->fragmentations = t->fragmentations;
    out->attachments = t->attachments;
    out->detachments = t->detachments;
    out->incorporate = t->incorporate;
    out->release = t->release;
    out->isomerise = t->isomerise;
    out->free_reaction = t->free_reaction;
    out->catalyzed = t->catalyzed;
    out->pivots = t->pivots;
    out->orientations = t->orientations;
    out->relax = t->relax;
    out->transfer = t->transfer;
    out->excite = t->excite;
    out->align = t->align;
    out->removed_sites = t->removed_sites;
    out->removed_atom_a = t->removed_a;
    out->removed_atom_b = t->removed_b;
    out->atom_a_total = t->atom_a_total;
    out->atom_b_total = t->atom_b_total;
    out->live_atom_a = live_a;
    out->live_atom_b = live_b;
    out->logged_events = t->log_n;
    out->events_truncated = t->truncated;
    out->audit_ok = 0;
}

uint32_t alt_trace_atom_a(const AltTrace *t, uint32_t cell) {
    if (!t || cell >= t->count) return 0;
    return t->aid[cell];
}
uint32_t alt_trace_atom_b(const AltTrace *t, uint32_t cell) {
    if (!t || cell >= t->count) return 0;
    return t->bid[cell];
}
int alt_trace_event_count(const AltTrace *t) {
    if (!t) return 0;
    return (int)t->log_n;
}
bool alt_trace_event(const AltTrace *t, int idx, AltTraceEvent *out) {
    if (!t || !out || idx < 0 || (size_t)idx >= t->log_n) return false;
    *out = t->log[idx];
    return true;
}
