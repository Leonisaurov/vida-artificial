#include "pc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const unsigned char pc_magic[8] = {'P','C','2','3','\r','\n',0,0};
typedef struct {
    uint64_t tick, rng, reservoir_initial, reservoir, supplied, flow_in,
             flow_out, initial_charge;
    int64_t initial_total;
} PcSaveState;
typedef struct { FILE *f; uint64_t h; bool ok; } PcIO;
static void io_write(PcIO *io, const void *p, size_t n) {
    const unsigned char *b = (const unsigned char *)p;
    for (size_t i = 0; i < n; ++i)
        io->h = (io->h ^ b[i]) * UINT64_C(1099511628211);
    if (io->f && fwrite(p, 1, n, io->f) != n) io->ok = false;
}
static bool io_read(PcIO *io, void *p, size_t n) {
    if (fread(p, 1, n, io->f) != n) return false;
    const unsigned char *b = (const unsigned char *)p;
    for (size_t i = 0; i < n; ++i)
        io->h = (io->h ^ b[i]) * UINT64_C(1099511628211);
    return true;
}
bool pc_save(const PcWorld *w, const char *path) {
    if (!w || !path || !*path || !pc_audit(w)) return false;
    size_t len = strlen(path);
    if (len > 4000) return false;
    char *tmp = malloc(len + 32);
    if (!tmp) return false;
    FILE *f = NULL;
    for (unsigned k = 0; k < 100 && !f; ++k) {
        (void)snprintf(tmp, len + 32, "%s.tmp.%u", path, k);
        f = fopen(tmp, "wbx");
    }
    if (!f) { free(tmp); return false; }
    PcIO io = {f, UINT64_C(14695981039346656037), true};
    uint32_t version = 1;
    uint32_t sc = (uint32_t)sizeof(PcConfig);
    uint32_t cc = (uint32_t)sizeof(PcCounters);
    uint32_t ss = (uint32_t)sizeof(PcSite);
    PcSaveState st;
    memset(&st, 0, sizeof st);
    st.tick = w->tick; st.rng = w->rng;
    st.reservoir_initial = w->reservoir_initial;
    st.reservoir = w->reservoir; st.supplied = w->supplied;
    st.flow_in = w->flow_in; st.flow_out = w->flow_out;
    st.initial_charge = w->initial_charge;
    st.initial_total = w->initial_total;
    io_write(&io, pc_magic, 8);
    io_write(&io, &version, 4);
    io_write(&io, &sc, 4);
    io_write(&io, &cc, 4);
    io_write(&io, &ss, 4);
    io_write(&io, &w->config, sizeof w->config);
    io_write(&io, &w->counters, sizeof w->counters);
    io_write(&io, &st, sizeof st);
    io_write(&io, w->sites, w->count * sizeof(PcSite));
    uint64_t digest = io.h;
    if (fwrite(&digest, 1, sizeof digest, f) != sizeof digest) io.ok = false;
    if (fclose(f) != 0) io.ok = false;
    if (io.ok && rename(tmp, path) != 0) io.ok = false;
    if (!io.ok) remove(tmp);
    free(tmp);
    return io.ok;
}
bool pc_load(PcWorld *w, const char *path) {
    if (!w || !path) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    PcIO io = {f, UINT64_C(14695981039346656037), true};
    unsigned char magic[8];
    uint32_t version = 0, sc = 0, cc = 0, ss = 0;
    bool ok = io_read(&io, magic, 8) && memcmp(magic, pc_magic, 8) == 0;
    ok = ok && io_read(&io, &version, 4) && version == 1;
    ok = ok && io_read(&io, &sc, 4) && sc == sizeof(PcConfig);
    ok = ok && io_read(&io, &cc, 4) && cc == sizeof(PcCounters);
    ok = ok && io_read(&io, &ss, 4) && ss == sizeof(PcSite);
    PcConfig cfg;
    PcCounters ctr;
    PcSaveState st;
    memset(&cfg, 0, sizeof cfg);
    memset(&ctr, 0, sizeof ctr);
    memset(&st, 0, sizeof st);
    ok = ok && io_read(&io, &cfg, sizeof cfg);
    ok = ok && io_read(&io, &ctr, sizeof ctr);
    ok = ok && io_read(&io, &st, sizeof st);
    if (ok && (cfg.width < 4 || cfg.height < 4 || cfg.width > 512 ||
               cfg.height > 512)) ok = false;
    size_t count = ok ? (size_t)cfg.width * (size_t)cfg.height : 0;
    PcSite *sites = ok ? malloc(count * sizeof(PcSite)) : NULL;
    if (ok && !sites) ok = false;
    if (ok && !io_read(&io, sites, count * sizeof(PcSite))) ok = false;
    uint64_t digest = io.h, expect = 0;
    if (ok && (fread(&expect, 1, sizeof expect, f) != sizeof expect ||
               expect != digest)) ok = false;
    int extra = ok ? fgetc(f) : EOF;
    if (ok && extra != EOF) ok = false;
    fclose(f);
    if (!ok) { free(sites); return false; }
    PcWorld tmp;
    if (!pc_world_init(&tmp, &cfg)) { free(sites); return false; }
    free(tmp.sites);
    tmp.sites = sites;
    tmp.tick = st.tick; tmp.rng = st.rng;
    tmp.reservoir_initial = st.reservoir_initial;
    tmp.reservoir = st.reservoir; tmp.supplied = st.supplied;
    tmp.flow_in = st.flow_in; tmp.flow_out = st.flow_out;
    tmp.initial_charge = st.initial_charge;
    tmp.initial_total = st.initial_total;
    tmp.counters = ctr;
    if (!pc_audit(&tmp)) { pc_world_free(&tmp); return false; }
    *w = tmp;
    return true;
}
