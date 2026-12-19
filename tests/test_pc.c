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
static void test_audit_along_vs_transversal(void) {
    /* Verify that membrane_pair() attenuates ONLY tangential flow along bonded
       X-Y edges, NOT transversal flow between interior Z and wall X. */
    PcWorld a = make_world(8), b = make_world(8);
    a.config.transport = b.config.transport = false;
    a.config.cycle_enabled = b.config.cycle_enabled = false;
    a.config.template_copy = b.config.template_copy = false;
    a.config.form_rate = b.config.form_rate = 0;
    a.config.break_rate = b.config.break_rate = 0;
    a.config.diffuse_rate = b.config.diffuse_rate = 100;
    a.config.selective_flux = true;
    b.config.selective_flux = false;
    PcFluxAudit fa = {0}, fb = {0};
    for (int run = 0; run < 2; ++run) {
        PcWorld *w = run == 0 ? &a : &b;
        PcFluxAudit *fx = run == 0 ? &fa : &fb;
        CHECK(pc_fixture(w, "ring"), "fixture ring audit");
        /* Hot interior Z adjacent to wall X at (4,2), plus hot wall X at (3,2)
           with difference 10 between (3,2) and (4,2) (below selective threshold 16). */
        *at(w, 4, 3) = (PcSite){.type = PC_Z, .orient = 0, .heat = 60, .charge = 0};
        at(w, 3, 2)->heat = 10;
        at(w, 4, 2)->heat = 0;
        w->initial_total = pc_total_energy(w);
        CHECK(pc_step_audited(w, fx), "step audited");
        CHECK(pc_audit(w), "auditoria transversal");
    }
    CHECK(fa.heat_blocked_along > 0, "bloqueo tangencial con selective_flux");
    CHECK(fb.heat_blocked_along == 0, "sin bloqueo tangencial sin selective_flux");
    CHECK(fa.heat_across_wall_in > 0, "calor fluye transversalmente interior->pared");
    CHECK(fa.heat_blocked_across == 0, "membrane_pair no bloquea flujo transversal");
    /* In fact, because selective_flux blocked tangential warming of (4,2) from (3,2),
       the transversal gradient into (4,2) stayed slightly LARGER (15 vs 14). */
    CHECK(fa.heat_across_wall_in >= fb.heat_across_wall_in,
          "selective_flux no atenua el flujo transversal (%llu vs %llu)",
          (unsigned long long)fa.heat_across_wall_in,
          (unsigned long long)fb.heat_across_wall_in);
    pc_world_free(&a);
    pc_world_free(&b);
}
static void test_audit_ordinary_qq_vs_copy(void) {
    /* Verify that pc_try_bond CAN form Q-Q bonds without any P template
       present (and without spending charge), while pc_try_copy requires P.
       Q base arms are {N:2, E:2, S:2, W:3}, so vertical Q-Q (d=2, S<->N) is 2<->2. */
    PcWorld w = make_world(8);
    w.config.transport = false;
    w.config.thermal = false;
    w.config.cycle_enabled = false;
    w.config.template_bonds = true;
    w.config.template_copy = true;
    *at(&w, 3, 3) = (PcSite){.type = PC_Q, .orient = 0, .heat = 0, .charge = 0};
    *at(&w, 3, 4) = (PcSite){.type = PC_Q, .orient = 0, .heat = 0, .charge = 0};
    w.initial_total = pc_total_energy(&w);
    PcFluxAudit topo = {0};
    pc_audit_assembly_topology(&w, &topo);
    CHECK(topo.ordinary_qq_eligible_pairs == 1, "par Q-Q ordinario elegible");
    CHECK(topo.template_qq_eligible_pairs == 0, "sin plantilla P cerca");
    /* pc_try_copy must reject because there is no P template paired. */
    CHECK(!pc_try_copy(&w, 3, 3, 2), "pc_try_copy rechaza sin P");
    /* Ordinary pc_try_bond DOES form the Q-Q bond, releasing 1 heat, 0 charge! */
    int64_t e0 = pc_total_energy(&w);
    CHECK(pc_try_bond(&w, 3, 3, 2), "pc_try_bond SI forma Q-Q sin P");
    CHECK(at(&w, 3, 3)->heat == 1 && at(&w, 3, 3)->charge == 0,
          "enlace Q-Q ordinario libera calor y no gasta carga");
    CHECK(pc_total_energy(&w) == e0 && pc_audit(&w), "conservacion Q-Q ordinario");
    CHECK(w.counters.template_bond_form == 1 && w.counters.copy_success == 0,
          "template_bond_form mezcla enlaces ordinarios Q-Q");
    /* Turning off template_bonds disables ordinary Q-Q too (not a clean no-template control). */
    PcWorld off = make_world(8);
    off.config.template_bonds = false;
    *at(&off, 3, 3) = (PcSite){.type = PC_Q, .orient = 0};
    *at(&off, 3, 4) = (PcSite){.type = PC_Q, .orient = 0};
    off.initial_total = pc_total_energy(&off);
    CHECK(!pc_try_bond(&off, 3, 3, 2), "no-template desactiva Q-Q ordinario");
    pc_world_free(&off);
    pc_world_free(&w);
}
static void test_audit_cycle_vs_enclosing_membrane(void) {
    /* A solid 2x2 square of Y corners has 4 edges >= 4 vertices (graph cycle),
       so closed_membranes == 1, yet it encloses 0 interior cells! */
    PcWorld sq = make_world(8);
    *at(&sq, 3, 3) = (PcSite){.type = PC_Y, .orient = 1}; /* E:1, S:3 */
    *at(&sq, 4, 3) = (PcSite){.type = PC_Y, .orient = 2}; /* S:1, W:3 */
    *at(&sq, 4, 4) = (PcSite){.type = PC_Y, .orient = 3}; /* W:1, N:3 */
    *at(&sq, 3, 4) = (PcSite){.type = PC_Y, .orient = 0}; /* N:1, E:3 */
    CHECK(pc_try_bond(&sq, 3, 3, 1), "sq E");
    CHECK(pc_try_bond(&sq, 4, 3, 2), "sq S");
    CHECK(pc_try_bond(&sq, 4, 4, 3), "sq W");
    CHECK(pc_try_bond(&sq, 3, 4, 0), "sq N");
    sq.initial_total = pc_total_energy(&sq);
    CHECK(pc_audit(&sq), "auditoria 2x2");
    PcSnapshot ms;
    PcRegionSummary rs;
    pc_measure(&sq, &ms);
    pc_classify_regions(&sq, &rs, NULL);
    CHECK(ms.closed_membranes == 1, "2x2 tiene ciclo de grafo");
    CHECK(rs.cycle_membranes == 1, "cycle_membranes == 1");
    CHECK(rs.enclosing_membranes == 0, "2x2 NO encierra interior");
    CHECK(rs.interior_sites == 0, "0 sitios interiores en 2x2");
    pc_world_free(&sq);

    /* Compare with the hollow 5x5 ring fixture: encloses 3x3 = 9 interior sites. */
    PcWorld rg = make_world(8);
    CHECK(pc_fixture(&rg, "ring"), "ring fixture");
    PcRegionSummary rr;
    pc_classify_regions(&rg, &rr, NULL);
    CHECK(rr.cycle_membranes == 1, "ring cycle_membranes == 1");
    CHECK(rr.enclosing_membranes == 1, "ring enclosing_membranes == 1");
    CHECK(rr.interior_sites == 9, "ring encierra 9 sitios: %llu",
          (unsigned long long)rr.interior_sites);
    CHECK(rr.along_membrane_edges == 16, "16 aristas tangenciales");
    CHECK(rr.interior_boundary_edges == 12, "12 aristas transversales int-pared");
    pc_world_free(&rg);
}
static void test_audit_periodic_seam_and_hash_equiv(void) {
    /* Verify periodic band crossing torus seam is classified as PERIODIC, not INTERIOR. */
    PcWorld p = make_world(8);
    p.config.periodic = true;
    for (int y = 0; y < 8; ++y) {
        *at(&p, 3, y) = (PcSite){.type = PC_X, .orient = 0}; /* N:1, S:3 */
    }
    for (int y = 0; y < 8; ++y) {
        CHECK(pc_try_bond(&p, 3, y, 2), "banda periodica %d", y);
    }
    p.initial_total = pc_total_energy(&p);
    CHECK(pc_audit(&p), "auditoria banda periodica");
    PcRegionSummary rp;
    pc_classify_regions(&p, &rp, NULL);
    CHECK(rp.periodic_regions >= 1, "banda periodica detectada");
    CHECK(rp.interior_regions == 0, "no hay interior encerrado");
    pc_world_free(&p);

    /* Verify pc_step_audited produces exact same pc_hash as pc_step. */
    PcConfig c;
    pc_config_default(&c);
    c.width = c.height = 16;
    c.seed = 42;
    c.reservoir = 40;
    c.supply = true;
    c.sink = true;
    PcWorld w1, w2;
    CHECK(pc_world_init(&w1, &c) && pc_world_init(&w2, &c), "init equiv");
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x)
            if (((x * 5 + y * 11) % 4) == 0) {
                PcSite s = {.type = (uint8_t)(1 + (x + y) % 6),
                            .orient = (uint8_t)((x * 3 + y) & 3),
                            .heat = 4, .charge = 3};
                *at(&w1, x, y) = s;
                *at(&w2, x, y) = s;
            }
    w1.initial_total = w2.initial_total = pc_total_energy(&w1);
    PcFluxAudit audit = {0};
    for (int t = 0; t < 40; ++t) {
        CHECK(pc_step(&w1), "step w1");
        CHECK(pc_step_audited(&w2, &audit), "step audited w2");
    }
    CHECK(pc_hash(&w1) == pc_hash(&w2), "pc_step_audited identico a pc_step");
    pc_world_free(&w1);
    pc_world_free(&w2);
}
int main(void) {
    test_ring_fixture();
    test_membrane_selective_flux();
    test_cycle_thermo();
    test_template_copy();
    test_supply_sink_and_determinism();
    test_audit_along_vs_transversal();
    test_audit_ordinary_qq_vs_copy();
    test_audit_cycle_vs_enclosing_membrane();
    test_audit_periodic_seam_and_hash_equiv();
    if (failures) {
        fprintf(stderr, "%d fallos\n", failures);
        return 1;
    }
    puts("pc-tests ok");
    return 0;
}
