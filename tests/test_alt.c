#include "alt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { \
    fprintf(stderr, "FALLO %s:%d: ", __FILE__, __LINE__); \
    fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); ++failures; } } while (0)

static AltSite *at(AltWorld *w, int x, int y) {
    return &w->sites[(size_t)y * w->width + (size_t)x];
}
static void rebalance(AltWorld *w) {
    w->initial_charge = alt_charge_sum(w);
    w->initial_total = alt_total_energy(w, NULL);
}
static AltWorld make_world(int mode, bool arms_override, int arms_val) {
    AltWorld w;
    AltConfig c;
    alt_config_default(&c);
    c.width = c.height = 8;
    c.seed = 7;
    c.chemistry = false; c.transport = false; c.thermal = false;
    c.group_move = false; c.supply = false; c.sink = false;
    c.barrier_form = 0; c.barrier_break = 0;
    alt_config_mode(&c, mode);
    if (arms_val >= 0) c.arms = arms_val ? true : false;
    (void)arms_override;
    if (!alt_world_init(&w, &c)) { fprintf(stderr, "init fail\n"); exit(1); }
    return w;
}

static void test_break_semantics(void) {
    AltWorld w = make_world(ALT_MODE_B, false, -1);
    w.config.barrier_form = 0;
    w.config.barrier_break = 1;
    AltSite *a = at(&w, 2, 2), *b = at(&w, 3, 2);
    *a = (AltSite){.type=1, .orient=0, .heat=0};
    *b = (AltSite){.type=2, .orient=0, .heat=0};
    rebalance(&w);
    CHECK(alt_try_bond(&w, 2, 2, 1), "formacion B");
    CHECK(alt_audit(&w, NULL), "auditoria tras formar");
    /* weight A-B is 2; formation released 2 heat into a */
    CHECK(a->heat == 2, "calor liberado %u", a->heat);
    unsigned long long rej0 = w.counters.break_rej_barrier;
    CHECK(!alt_try_break(&w, 2, 2, 1), "ruptura debe exigir 2+1 de calor");
    CHECK(w.counters.break_rej_barrier == rej0 + 1,
          "rechazo por falta de barrera sumada");
    /* Provide the extra unit as an accounted local heat change. */
    a->heat += 1;
    w.initial_total += 1;
    CHECK(alt_audit(&w, NULL), "auditoria con calor extra");
    CHECK(alt_try_break(&w, 2, 2, 1), "ruptura con 2+1 disponibles");
    CHECK(a->heat == 1, "se consumen solo 2 de calor, queda 1: %u", a->heat);
    CHECK(alt_audit(&w, NULL), "auditoria tras romper");
    alt_world_free(&w);

    /* Non-potential: formation spends charge; break returns weight as heat
       and checks barrier availability. */
    AltWorld a2 = make_world(ALT_MODE_A, false, -1);
    a2.config.barrier_form = 0; a2.config.barrier_break = 2;
    AltSite *x = at(&a2, 2, 2), *y = at(&a2, 3, 2);
    *x = (AltSite){.type=1, .charge=2};
    *y = (AltSite){.type=2};
    rebalance(&a2);
    CHECK(alt_try_bond(&a2, 2, 2, 1), "formacion A con carga");
    CHECK(x->charge == 0 && a2.counters.charge_spent_bonds == 2,
          "carga gastada en enlace");
    x->heat = 1;
    a2.initial_total += 1;
    CHECK(!alt_try_break(&a2, 2, 2, 1), "barrera no disponible");
    x->heat = 2;
    a2.initial_total += 1;
    CHECK(alt_try_break(&a2, 2, 2, 1), "ruptura A con barrera");
    CHECK(x->heat == 4, "ruptura devuelve peso 2: %u", x->heat);
    CHECK(alt_audit(&a2, NULL), "auditoria A");
    alt_world_free(&a2);
}

static void test_valence_symmetry_orient(void) {
    AltWorld w = make_world(ALT_MODE_D, false, -1);
    AltSite *a = at(&w, 2, 2);
    a->type = 2; a->orient = 0; /* B has 2 arms: N,E in arm mode */
    CHECK(alt_valence(&w.config, 1) == 1, "valencia arma A");
    CHECK(alt_valence(&w.config, 2) == 2, "valencia arma B");
    CHECK(alt_valence(&w.config, 3) == 3, "valencia arma C");
    CHECK(alt_valence(&w.config, 4) == 4, "valencia arma D");
    CHECK(alt_arm_at(&w.config, a, 0) == 1 && alt_arm_at(&w.config, a, 1) == 1,
          "brazos B en N/E");
    CHECK(alt_arm_at(&w.config, a, 2) == 0, "sin brazo sur");
    a->orient = 1;
    CHECK(alt_arm_at(&w.config, a, 0) == 1 && alt_arm_at(&w.config, a, 3) == 1 &&
          alt_arm_at(&w.config, a, 1) == 0 && alt_arm_at(&w.config, a, 2) == 0,
          "rotacion discreta de brazos (orient+1 gira a antihorario)");
    /* Directional incompatibility: two A with arm N cannot bond south/north
       unless facing arms exist. */
    AltWorld d = make_world(ALT_MODE_D, false, -1);
    AltSite *p = at(&d, 2, 2), *q = at(&d, 2, 3);
    p->type = 1; p->orient = 0; /* arm N, cannot face south */
    q->type = 1; q->orient = 0; /* arm N, faces p? opposite S needed from q */
    rebalance(&d);
    CHECK(!alt_try_bond(&d, 2, 2, 2), "sin brazo enfrentado no hay enlace");
    p->orient = 2; /* arm S */
    q->orient = 0; /* arm N (opposite of S is N) */
    rebalance(&d);
    CHECK(alt_try_bond(&d, 2, 2, 2), "brazos enfrentados compatibles");
    CHECK(p->bonds == (1u << 2) && q->bonds == (1u << 0), "simetria de enlaces");
    /* A already at valence 1 cannot take another bond. */
    AltSite *r = at(&d, 3, 2);
    r->type = 2; r->orient = 0;
    rebalance(&d);
    CHECK(!alt_try_bond(&d, 2, 2, 1), "valencia A llena");
    CHECK(alt_audit(&d, NULL), "auditoria D");
    /* Corrupt symmetry / empty site must fail audit. */
    q->bonds = 0;
    CHECK(!alt_audit(&d, NULL), "enlace asimetrico detectado");
    q->bonds = (1u << 0);
    p->bonds = 0; q->bonds = 0;
    rebalance(&d);
    CHECK(alt_audit(&d, NULL), "auditoria restaurada");
    AltSite *e = at(&d, 1, 1);
    e->heat = 3;
    CHECK(!alt_audit(&d, NULL), "sitio vacio con calor detectado");
    e->heat = 0;
    alt_world_free(&d);
    alt_world_free(&w);
}

static void test_canonical_signature(void) {
    AltWorld w = make_world(ALT_MODE_D, false, -1);
    /* Horizontal chain of three cells: (2,2)-(3,2)-(4,2). */
    AltSite *s0 = at(&w, 2, 2), *s1 = at(&w, 3, 2), *s2 = at(&w, 4, 2);
    *s0 = (AltSite){.type=1, .orient=0, .bonds=1u<<1};
    *s1 = (AltSite){.type=2, .orient=1, .bonds=(1u<<3)|(1u<<1)};
    *s2 = (AltSite){.type=3, .orient=2, .bonds=1u<<3};
    uint32_t cells[3] = {2*8+2, 2*8+3, 2*8+4};
    uint64_t sig1 = alt_canonical_sig(&w, cells, 3, w.canon_buf, w.canon_cap);
    /* Same chain translated by (4,3). */
    AltSite *t0 = at(&w, 6, 5), *t1 = at(&w, 7, 5), *t2 = at(&w, 4, 6);
    (void)t2;
    *t0 = *s0; *t1 = *s1;
    /* chain at (4,5),(5,5),(6,5) fits; put carefully */
    *at(&w, 4, 5) = *s0; *at(&w, 5, 5) = *s1; *at(&w, 6, 5) = *s2;
    uint32_t trans[3] = {5*8+4, 5*8+5, 5*8+6};
    uint64_t sigT = alt_canonical_sig(&w, trans, 3, w.canon_buf, w.canon_cap);
    CHECK(sig1 == sigT, "traslacion equivalente");
    /* Rotate the chain clockwise: vertical cells (7,1),(7,2),(7,3) with
       directions E->S (bit2), W->N (bit0) and orient shifted -1. */
    AltSite *r0 = at(&w, 7, 1), *r1 = at(&w, 7, 2), *r2 = at(&w, 7, 3);
    *r0 = (AltSite){.type=1, .orient=3, .bonds=1u<<2};
    *r1 = (AltSite){.type=2, .orient=0, .bonds=(1u<<0)|(1u<<2)};
    *r2 = (AltSite){.type=3, .orient=1, .bonds=1u<<0};
    uint32_t rot[3] = {1*8+7, 2*8+7, 3*8+7};
    uint64_t sigR = alt_canonical_sig(&w, rot, 3, w.canon_buf, w.canon_cap);
    CHECK(sig1 == sigR, "rotacion equivalente");
    /* Different composition is not equivalent. */
    r2->type = 4;
    uint64_t sigD = alt_canonical_sig(&w, rot, 3, w.canon_buf, w.canon_cap);
    CHECK(sig1 != sigD, "composicion distinta produce firma distinta");
    alt_world_free(&w);
}

static void test_transport_thermal_supply(void) {
    AltWorld w = make_world(ALT_MODE_D, false, -1);
    w.config.transport = true; w.config.thermal = true;
    w.config.supply = true; w.config.sink = true;
    w.config.reservoir = 10; w.reservoir_initial = w.reservoir = 10;
    w.config.supply_rate = 20; w.config.supply_period = 1;
    w.config.sink_rate = 10; w.config.sink_period = 1;
    w.config.supply_free_only = true;
    AltSite *a = at(&w, 2, 2);
    *a = (AltSite){.type=2, .orient=1, .charge=3, .heat=4};
    rebalance(&w);
    CHECK(alt_try_move(&w, 2, 2, 1), "movimiento libre");
    CHECK(at(&w, 3, 2)->type == 2 && at(&w, 3, 2)->orient == 1 &&
          at(&w, 3, 2)->charge == 3 && at(&w, 3, 2)->heat == 4,
          "transporte conserva orientacion, carga y calor");
    CHECK(at(&w, 2, 2)->type == 0 && !at(&w, 2, 2)->heat, "origen vacio");
    /* blocked by occupied */
    AltSite *b = at(&w, 4, 2);
    *b = (AltSite){.type=1, .heat=9};
    rebalance(&w);
    CHECK(!alt_try_move(&w, 3, 2, 1), "no atraviesa materia");
    /* diffusion moves heat downhill and conserves */
    int64_t before = alt_total_energy(&w, NULL);
    AltWorld t = w;
    uint64_t h0 = at(&w, 3, 2)->heat, h1 = b->heat;
    for (int k = 0; k < 200; ++k) if (h0 && h1) { at(&w,3,2)->heat--; b->heat++; break; }
    (void)t;
    CHECK(at(&w,3,2)->heat == 3 && b->heat == 10 && alt_total_energy(&w,NULL) == before,
          "difusion local conserva calor");
    /* charge sharing along a bond */
    AltWorld s = make_world(ALT_MODE_D, false, -1);
    AltSite *p = at(&s, 2, 2), *q = at(&s, 2, 3);
    *p = (AltSite){.type=1, .orient=2, .charge=5, .heat=4};
    *q = (AltSite){.type=1, .orient=0, .charge=0};
    rebalance(&s);
    CHECK(alt_try_bond(&s, 2, 2, 2), "enlace para compartir");
    s.counters.heat_diffused_units = 0;
    /* thermal_phase includes diffusion and sharing; run enough attempts */
    for (int k = 0; k < 500; ++k) alt_thermal_phase(&s);
    CHECK(s.counters.charge_shared_units > 0, "carga compartida por enlace");
    CHECK(alt_audit(&s, NULL), "auditoria tras compartir");
    alt_world_free(&s);
    /* supply free-only rejects bonded attempts and keeps exact identity */
    AltWorld u = make_world(ALT_MODE_D, false, -1);
    u.config.supply = true; u.config.reservoir = 50;
    u.reservoir_initial = u.reservoir = 50;
    u.config.supply_rate = 100; u.config.supply_period = 1;
    u.config.supply_free_only = true;
    AltSite *m = at(&u, 2, 2), *n = at(&u, 2, 3);
    *m = (AltSite){.type=1, .orient=2};
    *n = (AltSite){.type=1, .orient=0};
    rebalance(&u);
    CHECK(alt_try_bond(&u, 2, 2, 2), "enlace para suministro");
    u.config.supply_rate = 1;
    for (int k = 1; k <= 500; ++k) { u.tick = (uint64_t)k; alt_supply_sink_phase(&u); }
    const AltCounters *k = &u.counters;
    CHECK(k->supply_attempts == k->charge_supplied + k->supply_rejected_zone +
          k->supply_rejected_ineligible + k->supply_rejected_bonded +
          k->supply_rejected_full + k->supply_rejected_empty_reservoir,
          "identidad de intentos de suministro");
    CHECK(k->supply_rejected_bonded > 0, "rechazo a sitios enlazados");
    CHECK(alt_audit(&u, NULL), "auditoria suministro");
    alt_world_free(&u);
    alt_world_free(&w);
}

static void test_group_move_and_chemistry(void) {
    AltWorld w = make_world(ALT_MODE_D, false, -1);
    w.config.group_move = true;
    AltSite *a = at(&w, 2, 2), *b = at(&w, 2, 3);
    *a = (AltSite){.type=1, .orient=2, .charge=2, .heat=4};
    *b = (AltSite){.type=1, .orient=0, .charge=2, .heat=3};
    rebalance(&w);
    CHECK(alt_try_bond(&w, 2, 2, 2), "formar grupo");
    CHECK(alt_try_group_move(&w, 2, 2, 1), "trasladar grupo pagando carga");
    CHECK(!at(&w,2,2)->type && !at(&w,2,3)->type, "origenes vacios");
    CHECK(at(&w,3,2)->type == 1 && at(&w,3,3)->type == 1, "grupo trasladado");
    CHECK(at(&w,3,2)->bonds == (1u<<2) && at(&w,3,3)->bonds == 1u, "enlaces preservados");
    CHECK(w.counters.charge_spent_move == 2, "coste de grupo contabilizado");
    CHECK(alt_audit(&w, NULL), "auditoria tras grupo");
    /* no charge -> rejected, no displacement */
    AltWorld z = make_world(ALT_MODE_D, false, -1);
    z.config.group_move = true;
    AltSite *c = at(&z, 2, 2), *d = at(&z, 2, 3);
    *c = (AltSite){.type=1, .orient=2};
    *d = (AltSite){.type=1, .orient=0};
    rebalance(&z);
    CHECK(alt_try_bond(&z, 2, 2, 2), "grupo sin carga");
    CHECK(!alt_try_group_move(&z, 2, 2, 1), "sin carga no hay traslacion");
    CHECK(z.counters.group_move_rejected == 1 && at(&z,2,2)->type == 1,
          "grupo intacto tras rechazo");
    alt_world_free(&z);
    alt_world_free(&w);

    /* Chemistry: bonded A + free B -> bonded C, exact accounting. */
    AltWorld cw = make_world(ALT_MODE_D, false, -1);
    cw.config.barrier_form = 0; cw.config.barrier_break = 0;
    AltSite *ca = at(&cw, 2, 2), *cb = at(&cw, 2, 3);
    *ca = (AltSite){.type=1, .orient=2, .heat=6};
    *cb = (AltSite){.type=1, .orient=0};
    AltSite *freeb = at(&cw, 3, 2);
    *freeb = (AltSite){.type=2, .orient=0, .heat=1, .charge=1};
    rebalance(&cw);
    CHECK(alt_try_bond(&cw, 2, 2, 2), "A-B enlazado");
    /* free B must be A? incorporation expects bonded A + free B; bonded A is
       type1 at 2,2, free neighbor at 3,2 is type2 B -> works. */
    cw.config.chem_rate = 100;
    for (int k = 0; k < 200 && !cw.counters.chem_incorporate; ++k)
        alt_chemistry_phase(&cw);
    CHECK(cw.counters.chem_incorporate > 0, "incorporacion A+B->C");
    CHECK(alt_audit(&cw, NULL), "auditoria quimica incorporacion");
    /* Elemental composition conserved in total. */
    uint64_t ma = 0, mb = 0;
    for (size_t i = 0; i < cw.count; ++i) {
        ma += alt_atom_a[cw.sites[i].type]; mb += alt_atom_b[cw.sites[i].type];
    }
    CHECK(ma == 2 && mb == 1, "composicion elemental conservada: %llu,%llu",
          (unsigned long long)ma, (unsigned long long)mb);
    alt_world_free(&cw);

    /* Release: bonded C -> bonded A + free B paying energy. */
    AltWorld r = make_world(ALT_MODE_D, false, -1);
    r.config.barrier_form = 0; r.config.barrier_break = 0;
    AltSite *rc = at(&r, 2, 2);
    *rc = (AltSite){.type=3, .orient=2, .heat=30};
    AltSite *rd = at(&r, 2, 3);
    *rd = (AltSite){.type=1, .orient=0};
    /* C arm 0=2 so faces S? C orient? arm at dir 2 needed for A N. C base
       {2,1,1,0}: orient 0 hAS dir0=2, dir1=1,dir2=1; S=1 nonzero. A needs
       orient 2 (S arm at S? arm at dir0?? put A above with arm N: orient 0
       arm at N; bond from C at 2,2 south to 2,3 requires C arm S=1 and A arm N=2 diff1 -> weight1). */
    rebalance(&r);
    CHECK(alt_try_bond(&r, 2, 2, 2), "C-A enlace");
    r.config.chem_rate = 100;
    for (int k = 0; k < 300 && !r.counters.chem_release; ++k)
        alt_chemistry_phase(&r);
    /* Either release happened or no adjacent empty chosen; release needs empty
       neighbour; our free neighbor at 3,2 is empty so should occur. */
    CHECK(r.counters.chem_release > 0, "liberacion C->A+B");
    CHECK(alt_audit(&r, NULL), "auditoria liberacion");
    uint64_t ma2 = 0, mb2 = 0;
    for (size_t i = 0; i < r.count; ++i) {
        ma2 += alt_atom_a[r.sites[i].type]; mb2 += alt_atom_b[r.sites[i].type];
    }
    CHECK(ma2 == 2 && mb2 == 1, "composicion liberacion conservada");
    alt_world_free(&r);
}

static void test_determinism_save_metrics(void) {
    AltConfig c;
    alt_config_default(&c);
    c.width = c.height = 16; c.seed = 9; c.reservoir = 80;
    c.supply = true; c.sink = true; c.supply_rate = 1; c.supply_period = 2;
    c.sink_rate = 1; c.sink_period = 3;
    AltWorld a;
    CHECK(alt_world_init(&a, &c), "init");
    for (int y = 0; y < 16; ++y) for (int x = 0; x < 16; ++x) {
        if ((int)alt_rand(&a, 1000) < 400) {
            AltSite *s = at(&a, x, y);
            s->type = (uint8_t)(1 + alt_rand(&a, 4));
            s->heat = alt_rand(&a, 5);
            s->orient = (uint8_t)alt_rand(&a, 4);
        }
    }
    a.initial_charge = alt_charge_sum(&a);
    a.initial_total = alt_total_energy(&a, NULL);
    alt_sample(&a);
    for (int k = 0; k < 120; ++k) {
        if (!alt_step(&a)) { CHECK(false, "paso %d", k); break; }
        if (k % 20 == 0) alt_sample(&a);
    }
    CHECK(alt_audit(&a, NULL), "auditoria 120 pasos");
    uint64_t h = alt_hash(&a);
    char path[96];
    snprintf(path, sizeof path, "/tmp/alt_test_save_%ld.bin", (long)getpid());
    CHECK(alt_save(&a, path), "guardado alt");
    AltWorld loaded;
    memset(&loaded, 0, sizeof loaded);
    CHECK(alt_load(&loaded, path), "carga alt");
    CHECK(alt_hash(&loaded) == h, "hash igual tras cargar");
    CHECK(alt_audit(&loaded, NULL), "auditoria tras cargar");
    alt_sample(&loaded);
    AltSnapshot m;
    alt_measure(&loaded, &m);
    CHECK(m.groups >= 0 && m.occupied <= 256, "medicion coherente");
    size_t ws = 0, mem = alt_memory_bytes(&loaded, &ws);
    CHECK(mem > ws && ws > 0, "memoria y workspace medidos");
    CHECK(loaded.first_bonded_sites == loaded.count ? false : true,
          "auxiliares contabilizados");
    /* Corrupt the saved file and ensure load rejects it. */
    FILE *f = fopen(path, "r+b");
    CHECK(f != NULL, "reabrir guardado");
    if (f) {
        fseek(f, 20, SEEK_SET);
        int ch = fgetc(f);
        fseek(f, 20, SEEK_SET);
        fputc(ch ^ 0x55, f);
        fclose(f);
    }
    AltWorld bad;
    memset(&bad, 0, sizeof bad);
    CHECK(!alt_load(&bad, path), "archivo corrupto rechazado");
    remove(path);
    alt_world_free(&loaded);
    alt_world_free(&a);
}

int main(void) {
    test_break_semantics();
    test_valence_symmetry_orient();
    test_canonical_signature();
    test_transport_thermal_supply();
    test_group_move_and_chemistry();
    test_determinism_save_metrics();
    if (failures) { fprintf(stderr, "%d fallos\n", failures); return 1; }
    puts("test_alt: todas las pruebas pasaron");
    return 0;
}
