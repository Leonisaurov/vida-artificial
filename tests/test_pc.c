#include "pc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { \
    fprintf(stderr, "FALLO %s:%d: ", __FILE__, __LINE__); \
    fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); ++failures; } } while (0)

static PcWorld make_world(int size) {
    PcWorld w;
    PcConfig c;
    pc_config_default(&c);
    c.width = c.height = size;
    c.seed = 5;
    c.step_audit = true;
    if (!pc_world_init(&w, &c)) { fprintf(stderr, "init fail\n"); exit(1); }
    return w;
}
static PcSite *at(PcWorld *w, int x, int y) {
    return &w->sites[(size_t)y * (size_t)w->width + (size_t)x];
}
static void test_ring_fixture(void) {
    PcWorld w = make_world(8);
    CHECK(pc_fixture(&w, "ring"), "fixture ring");
    CHECK(pc_audit(&w), "auditoria ring");
    PcSnapshot m;
    pc_measure(&w, &m);
    CHECK(m.membranes == 1, "un anillo de membrana: %d", m.membranes);
    CHECK(m.groups == 2 && m.largest == 16, "anillo 16 + fuel: %d/%d", m.groups, m.largest);
    CHECK(m.edges == 16, "16 enlaces: %d", m.edges);
    CHECK(m.cycles == 1, "1 ciclo: %d", m.cycles);
    CHECK(m.closed_membranes == 1, "membrana cerrada: %d", m.closed_membranes);
    CHECK(m.charge_in_groups == 0 && m.charge_in_free == 4,
          "carga interior libre");
    pc_world_free(&w);
}
static void test_membrane_selective_flux(void) {
    /* Two bonded membrane cells with large heat difference: with selective
       flux the exchange is attenuated compared with no-flux. */
    PcWorld a = make_world(8), b = make_world(8);
    a.config.transport = b.config.transport = false;
    a.config.selective_flux = true;
    b.config.selective_flux = false;
    for (PcWorld *w = &a; w; w = w == &a ? &b : NULL) {
        *at(w, 3, 3) = (PcSite){.type = PC_X, .orient = 0, .heat = 100};
        *at(w, 3, 4) = (PcSite){.type = PC_X, .orient = 0, .heat = 0};
        w->initial_total = pc_total_energy(w);
        CHECK(pc_try_bond(w, 3, 3, 2), "enlace membrana");
        CHECK(pc_audit(w), "auditoria tras enlace");
        for (int k = 0; k < 20; ++k) pc_thermal_phase(w);
        CHECK(pc_audit(w), "auditoria tras difusion");
    }
    CHECK(at(&a, 3, 4)->heat < at(&b, 3, 4)->heat,
          "flujo selectivo atenua (%u vs %u)", at(&a, 3, 4)->heat,
          at(&b, 3, 4)->heat);
    CHECK(a.counters.heat_blocked + a.counters.heat_diffused > 0,
          "contadores de flujo");
    pc_world_free(&a);
    pc_world_free(&b);
}
static void test_cycle_thermo(void) {
    PcWorld w = make_world(8);
    w.config.transport = false;
    *at(&w, 3, 3) = (PcSite){.type = PC_Z, .orient = 0, .charge = 5};
    w.initial_total = pc_total_energy(&w);
    CHECK(pc_audit(&w), "auditoria inicial ciclo");
    int64_t e0 = pc_total_energy(&w);
    CHECK(pc_try_cycle(&w, 3, 3), "Z->W con carga");
    CHECK(at(&w, 3, 3)->type == PC_W && at(&w, 3, 3)->charge == 2 &&
          at(&w, 3, 3)->heat == 1, "conversion Z->W");
    CHECK(pc_total_energy(&w) == e0 && pc_audit(&w), "energia conservada Z->W");
    CHECK(pc_try_cycle(&w, 3, 3), "W->Z");
    CHECK(at(&w, 3, 3)->type == PC_Z && at(&w, 3, 3)->charge == 4,
          "W->Z devuelve 2 de carga (5 -> 3 -> 4)");
    CHECK(pc_total_energy(&w) == e0 && pc_audit(&w), "energia conservada W->Z");
    /* no heat -> charge path: a Z at charge 0 and heat 100 cannot convert */
    *at(&w, 3, 3) = (PcSite){.type = PC_Z, .orient = 0, .charge = 0, .heat = 100};
    w.initial_total = pc_total_energy(&w);
    CHECK(!pc_try_cycle(&w, 3, 3), "calor no se convierte en carga");
    CHECK(at(&w, 3, 3)->type == PC_Z && at(&w, 3, 3)->charge == 0,
          "sin ruta calor->carga");
    CHECK(pc_audit(&w), "auditoria final ciclo");
    pc_world_free(&w);
}
static void test_template_copy(void) {
    PcWorld w = make_world(8);
    w.config.move_rate = 0;
    w.config.rotate_rate = 0;
    w.config.form_rate = 0;
    w.config.break_rate = 0;
    w.config.thermal = false;
    w.config.supply = false;
    CHECK(pc_fixture(&w, "template"), "fixture template");
    CHECK(pc_audit(&w), "auditoria template");
    /* Negative control before bonding: Q(4,4) next to unpaired Q(4,3). */
    uint64_t rej0 = w.counters.copy_rej_template;
    CHECK(!pc_try_copy(&w, 4, 4, 0), "sin plantilla enlazada no copia");
    CHECK(w.counters.copy_rej_template == rej0 + 1, "rechazo por plantilla");
    /* Template P at x=3, Q at x=4 with charge 4; pair Q(y=4) to the
       template and let the free Q(y=5) form the complementary Q-Q bond
       through the local copy rule (needs 2 charge). */
    CHECK(pc_try_bond(&w, 3, 4, 1), "union P-Q y=4");
    int64_t e0 = pc_total_energy(&w);
    w.initial_total = e0;
    uint64_t su0 = w.counters.copy_success;
    CHECK(pc_try_copy(&w, 4, 5, 0), "copia Q-Q y=4->5");
    CHECK(w.counters.copy_success == su0 + 1, "contador copia");
    CHECK(at(&w, 4, 5)->charge == 2, "carga consumida: %u", at(&w, 4, 5)->charge);
    CHECK(pc_total_energy(&w) == e0 && pc_audit(&w), "energia y auditoria copia");
    /* A Q without charge cannot be copied even with a valid template. */
    CHECK(pc_try_bond(&w, 3, 5, 1), "union P-Q y=5");
    at(&w, 4, 6)->charge = 0;
    w.initial_total = pc_total_energy(&w);
    uint64_t en0 = w.counters.copy_rej_energy;
    CHECK(!pc_try_copy(&w, 4, 6, 0), "sin carga no copia");
    CHECK(w.counters.copy_rej_energy == en0 + 1, "rechazo por energia");
    CHECK(pc_audit(&w), "auditoria final copia");
    pc_world_free(&w);
}
static void test_supply_sink_and_determinism(void) {
    PcConfig c;
    pc_config_default(&c);
    c.width = c.height = 16;
    c.seed = 9;
    c.reservoir = 50;
    c.supply = true;
    c.sink = true;
    PcWorld a, b;
    CHECK(pc_world_init(&a, &c) && pc_world_init(&b, &c), "init");
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x)
            if (((x * 7 + y * 3) % 5) == 0) {
                *at(&a, x, y) = (PcSite){.type = (uint8_t)(1 + (x + y) % 6),
                                         .orient = (uint8_t)((x + y) & 3),
                                         .heat = 3, .charge = 2};
                *at(&b, x, y) = *at(&a, x, y);
            }
    a.initial_total = b.initial_total = pc_total_energy(&a);
    a.initial_charge = b.initial_charge = pc_charge_sum(&a);
    uint64_t h0 = pc_hash(&a);
    for (int t = 0; t < 60; ++t) {
        CHECK(pc_step(&a), "step a %d", t);
        CHECK(pc_step(&b), "step b %d", t);
    }
    CHECK(pc_hash(&a) == pc_hash(&b), "determinismo");
    CHECK(pc_hash(&a) != h0, "el mundo evoluciona");
    CHECK(a.supplied <= 50 && a.reservoir == 50 - a.supplied,
          "reservorio contabilizado");
    CHECK(a.flow_in == a.supplied, "flow_in = suministrado");
    CHECK(pc_audit(&a), "auditoria tras pasos");
    /* save/load round trip preserves state and hash */
    const char *path = "pc_test_save.tmp";
    CHECK(pc_save(&a, path), "guardado");
    PcWorld r;
    CHECK(pc_load(&r, path), "carga");
    CHECK(pc_hash(&r) == pc_hash(&a), "hash tras carga");
    CHECK(pc_audit(&r), "auditoria tras carga");
    CHECK(pc_step(&r) && pc_step(&a) && pc_hash(&r) == pc_hash(&a),
          "misma trayectoria tras carga");
    pc_world_free(&r);
    pc_world_free(&a);
    pc_world_free(&b);
    remove(path);
}
int main(void) {
    test_ring_fixture();
    test_membrane_selective_flux();
    test_cycle_thermo();
    test_template_copy();
    test_supply_sink_and_determinism();
    if (failures) {
        fprintf(stderr, "%d fallos\n", failures);
        return 1;
    }
    puts("pc-tests ok");
    return 0;
}
