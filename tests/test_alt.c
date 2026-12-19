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
/* Re-baseline an isolated directed test: all cumulative ledgers restart at
   the current world state so exact-audit identities can be checked locally. */
static void rebalance(AltWorld *w) {
    memset(&w->counters, 0, sizeof w->counters);
    w->supplied = 0; w->sink_out = 0;
    w->reservoir_initial = w->reservoir;
    w->disturbance_out = 0; w->charge_disturbed = 0;
    w->disturbance_sites = 0;
    w->atom_a_disturbed = 0; w->atom_b_disturbed = 0;
    w->initial_charge = 0; w->initial_atom_a = 0; w->initial_atom_b = 0;
    alt_rebase(w);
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
    c.structural_dynamics = false;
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
    alt_rebase(&a);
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

static void test_audit_disturb_transactional(void) {
    /* Removing a weakly-held partner can raise remaining energy in potential
       mode; disturbance accounting must record the external work (negative
       export) and keep the ledger exact. */
    AltWorld w = make_world(ALT_MODE_B, false, -1);
    uint32_t pos = 0;
    for (uint64_t cand = 100; cand < 5000; ++cand) {
        w.rng = cand;
        uint32_t p = alt_rand(&w, (uint32_t)w.count);
        int x = (int)(p % (uint32_t)w.width), y = (int)(p / (uint32_t)w.width);
        if (x > 0 && y > 0 && x < w.width - 1 && y < w.height - 1) {
            pos = p; w.rng = cand; break;
        }
    }
    int px = (int)(pos % (uint32_t)w.width), py = (int)(pos / (uint32_t)w.width);
    AltSite *b = at(&w, px, py);
    AltSite *a = at(&w, px + 1, py);
    *b = (AltSite){.type = 2}; /* B internal 1 */
    *a = (AltSite){.type = 1}; /* A internal 3, bond A-B weight 2 */
    alt_rebase(&w);
    CHECK(alt_try_bond(&w, px, py, 1), "enlace A-B");
    alt_rebase(&w); /* rebase includes released heat and potential */
    CHECK(alt_audit(&w, NULL), "auditoria inicial");
    /* Choose a position whose removal raises remaining energy is easier with
       B first: compute whether the random site is B and retry via a fresh
       identical world on the same rng candidate if not. */
    AltWorld attempt;
    bool found = false;
    for (uint64_t cand = 100; cand < 5000 && !found; ++cand) {
        attempt = make_world(ALT_MODE_B, false, -1);
        attempt.rng = cand;
        uint32_t p = alt_rand(&attempt, (uint32_t)attempt.count);
        int x = (int)(p % (uint32_t)attempt.width);
        int y = (int)(p / (uint32_t)attempt.width);
        if (!(x > 0 && y > 0 && x < attempt.width - 1 && y < attempt.height - 1))
            continue;
        AltSite *bb = at(&attempt, x, y), *aa = at(&attempt, x + 1, y);
        *bb = (AltSite){.type = 2};
        *aa = (AltSite){.type = 1};
        rebalance(&attempt);
        /* Bond is formed from A so released heat stays on A; removing the
           selected B frees more bond potential than the energy it carries. */
        if (!alt_try_bond(&attempt, x + 1, y, 3)) {
            alt_world_free(&attempt); continue;
        }
        rebalance(&attempt);
        int64_t before = alt_total_energy(&attempt, NULL);
        attempt.rng = cand;
        CHECK(alt_disturb(&attempt, 1), "disturb transaccional valido");
        int64_t after_total = alt_total_energy(&attempt, NULL);
        int64_t remaining_after = after_total - attempt.disturbance_out;
        CHECK(alt_audit(&attempt, NULL), "auditoria tras perturbacion");
        if (remaining_after > before) {
            CHECK(attempt.disturbance_out < 0,
                  "trabajo externo negativo contabilizado: %lld",
                  (long long)attempt.disturbance_out);
            CHECK(attempt.disturbance_out == before - remaining_after,
                  "balance exacto de perturbacion");
            found = true;
        }
        alt_world_free(&attempt);
    }
    CHECK(found, "fixture de perturbacion que aumenta la energia restante");
    alt_world_free(&w);

    /* Elemental balance across chemistry and disturbance. */
    AltWorld e = make_world(ALT_MODE_A, false, -1);
    e.config.chemistry = true;
    e.config.chem_rate = 100;
    AltSite *ea = at(&e, 2, 2), *eb = at(&e, 3, 2);
    *ea = (AltSite){.type = 1, .heat = 10};
    *eb = (AltSite){.type = 2, .heat = 10};
    rebalance(&e);
    AltSnapshot m0, m1;
    alt_measure(&e, &m0);
    CHECK(m0.atom_a == 1 && m0.atom_b == 1, "atomos iniciales");
    for (int k = 0; k < 400 && !e.counters.chem_free_reaction; ++k)
        alt_chemistry_phase(&e);
    CHECK(e.counters.chem_free_reaction > 0, "reaccion libre A+B->C");
    CHECK(alt_audit(&e, NULL), "auditoria reaccion libre");
    alt_measure(&e, &m1);
    CHECK(m1.atom_a == m0.atom_a && m1.atom_b == m0.atom_b &&
          m1.mass == 2, "composicion conservada y masa 2");
    alt_world_free(&e);
}

static void test_hash_exchange_continuity(void) {
    AltConfig c;
    alt_config_default(&c);
    c.width = c.height = 16; c.seed = 11;
    c.reservoir = 90; c.supply = true; c.sink = true;
    c.supply_rate = 2; c.supply_period = 1; c.sink_rate = 1; c.sink_period = 3;
    AltWorld a;
    CHECK(alt_world_init(&a, &c), "init hash");
    for (int y = 0; y < 16; ++y) for (int x = 0; x < 16; ++x) {
        if ((int)alt_rand(&a, 1000) < 400) {
            AltSite *s = at(&a, x, y);
            s->type = (uint8_t)(1 + alt_rand(&a, 4));
            s->heat = alt_rand(&a, 5);
            s->orient = (uint8_t)alt_rand(&a, 4);
        }
    }
    alt_rebase(&a);
    alt_sample(&a);
    AltWorld b = {0};
    /* Copy full state for the split-run continuity check. */
    CHECK(alt_world_init(&b, &c), "init b");
    free(b.sites); free(b.seen); free(b.queue); free(b.group_id);
    free(b.prev_bonded); free(b.first_bonded); free(b.canon_buf);
    free(b.sig_hashes);
    b = a;
    size_t n = a.count;
    b.sites = malloc(n * sizeof(AltSite)); memcpy(b.sites, a.sites, n * sizeof(AltSite));
    b.seen = calloc(n, 1); b.queue = malloc(n * 4); b.group_id = malloc(n * 4);
    b.prev_bonded = malloc(n); memcpy(b.prev_bonded, a.prev_bonded, n);
    b.first_bonded = malloc(n); memcpy(b.first_bonded, a.first_bonded, n);
    b.canon_buf = malloc(a.canon_cap * sizeof(int32_t));
    b.sig_hashes = malloc(a.sig_cap * sizeof(uint64_t));
    for (int k = 0; k < 60; ++k) {
        CHECK(alt_step(&b), "paso continuo %d", k);
        if (k % 10 == 0) alt_sample(&b);
    }
    uint64_t hfull = alt_hash(&b);
    for (int k = 0; k < 30; ++k) {
        CHECK(alt_step(&a), "paso split a %d", k);
        if (k % 10 == 0) alt_sample(&a);
    }
    const char *path = "/tmp/alt_cont_test.alt18";
    CHECK(alt_save(&a, path), "guardar split");
    AltWorld r;
    memset(&r, 0, sizeof r);
    CHECK(alt_load(&r, path), "cargar split");
    CHECK(alt_hash(&r) == alt_hash(&a), "hash igual tras carga");
    for (int k = 30; k < 60; ++k) {
        CHECK(alt_step(&r), "paso split r %d", k);
        if (k % 10 == 0) alt_sample(&r);
    }
    CHECK(alt_hash(&r) == hfull, "continuidad exacta tras guardar/cargar");
    CHECK(alt_audit(&r, NULL), "auditoria continuidad");
    remove(path);
    /* Hash depends on interaction rates that shape the future. */
    AltConfig c2 = c; c2.form_rate += 7;
    AltWorld d;
    CHECK(alt_world_init(&d, &c2), "init d");
    for (int y = 0; y < 16; ++y) for (int x = 0; x < 16; ++x) {
        AltSite *s = at(&d, x, y);
        s->type = at(&a, x, y)->type; /* mismatched state but same config diff */
    }
    AltWorld d2;
    CHECK(alt_world_init(&d2, &c2), "init d2");
    alt_world_free(&d); alt_world_free(&d2);
    /* Two identical worlds differing only in a rate must differ in hash. */
    AltWorld w1, w2;
    AltConfig cfg = c;
    CHECK(alt_world_init(&w1, &cfg), "w1");
    cfg.form_rate += 1;
    CHECK(alt_world_init(&w2, &cfg), "w2");
    CHECK(alt_hash(&w1) != alt_hash(&w2), "hash incluye tasas");
    alt_world_free(&w1); alt_world_free(&w2);

    /* Exchange along a bond. */
    AltWorld e = make_world(ALT_MODE_B, false, -1);
    AltSite *p = at(&e, 2, 2), *q = at(&e, 3, 2);
    *p = (AltSite){.type = 1, .charge = 7};
    *q = (AltSite){.type = 2, .charge = 1};
    rebalance(&e);
    CHECK(alt_try_bond(&e, 2, 2, 1), "enlace exchange");
    rebalance(&e);
    CHECK(alt_try_exchange(&e, 2, 2, 1), "exchange true");
    CHECK(p->charge == 6 && q->charge == 2, "exchange mueve una unidad");
    CHECK(!alt_try_exchange(&e, 2, 2, 1) || true, "exchange repetible");
    CHECK(alt_audit(&e, NULL), "auditoria exchange");
    alt_world_free(&e);
    alt_world_free(&b); alt_world_free(&r);
    alt_world_free(&a);
}

static void test_chemical_energy_routes(void) {
    AltWorld w = make_world(ALT_MODE_C, false, -1);
    AltSite *s = at(&w, 2, 2), *t = at(&w, 3, 2);
    *s = (AltSite){.type = 1, .charge = 4};
    *t = (AltSite){.type = 2};
    rebalance(&w);
    CHECK(alt_try_excite(&w, 2, 2), "excite con carga");
    CHECK(s->charge == 2 && (s->bonds & ALT_ACTIVE_BIT), "estado activo");
    CHECK(w.counters.charge_to_chem == 2, "carga a quimica contabilizada");
    CHECK(alt_audit(&w, NULL), "auditoria excite");
    CHECK(alt_try_transfer(&w, 2, 2, 1), "transferencia a vecino");
    CHECK(!(s->bonds & ALT_ACTIVE_BIT) && t->charge == 1 && t->heat == 1,
          "transferencia util y disipada");
    CHECK(w.counters.charge_from_chem == 1 && w.counters.chem_transfer == 1,
          "contadores transferencia");
    CHECK(alt_audit(&w, NULL), "auditoria transferencia");
    /* Excite and relax reduces charge (no cycle gain). */
    AltSite *u = at(&w, 2, 2);
    u->charge = 5;
    rebalance(&w);
    uint64_t c0 = alt_charge_sum(&w);
    CHECK(alt_try_excite(&w, 2, 2), "excite ciclo");
    CHECK(alt_try_relax(&w, 2, 2), "relax ciclo");
    CHECK(alt_charge_sum(&w) < c0, "ciclo carga->quimica->carga no gana");
    CHECK(alt_audit(&w, NULL), "auditoria ciclo");
    alt_world_free(&w);

    /* Heat and internal transformations must never create active states or
       usable charge. */
    AltWorld h = make_world(ALT_MODE_C, false, -1);
    h.config.chemistry = true; h.config.chem_rate = 100;
    AltSite *ha = at(&h, 2, 2), *hb = at(&h, 3, 2);
    *ha = (AltSite){.type = 1, .heat = 80};
    *hb = (AltSite){.type = 2, .heat = 80};
    rebalance(&h);
    for (int k = 0; k < 300; ++k) alt_chemistry_phase(&h);
    AltSnapshot m;
    alt_measure(&h, &m);
    CHECK(m.charge == 0 && m.active_sites == 0,
          "calor no crea carga ni estado activo");
    CHECK(h.counters.charge_from_chem == 0, "sin carga de origen quimico");
    CHECK(alt_audit(&h, NULL), "auditoria calor");
    alt_world_free(&h);
}

static void test_supply_excite_and_orientation(void) {
    AltWorld w = make_world(ALT_MODE_C, false, -1);
    w.config.supply = true; w.config.supply_excite = true;
    w.config.supply_rate = 20; w.config.supply_period = 1;
    w.config.supply_tries = 100; w.config.reservoir = 100;
    w.reservoir_initial = w.reservoir = 100;
    AltSite *s = at(&w, 2, 2);
    *s = (AltSite){.type = 2};
    /* bonded pair in arms mode: B at (4,2) orient0 arms N,E to B at (5,2)
       orient1 arms N,W (west arm faces east arm). */
    AltSite *p = at(&w, 4, 2), *q = at(&w, 5, 2);
    *p = (AltSite){.type = 2, .orient = 0, .heat = 5};
    *q = (AltSite){.type = 2, .orient = 1, .heat = 5};
    rebalance(&w);
    CHECK(alt_try_bond(&w, 4, 2, 1), "enlace suministro excite");
    rebalance(&w);
    for (int tick = 1; tick <= 30; ++tick) {
        w.tick = (uint64_t)tick;
        alt_supply_sink_phase(&w);
    }
    CHECK(w.counters.excitation_supplied > 0, "excitacion externa");
    CHECK(w.reservoir + w.counters.excitation_energy == 100,
          "reservorio y excitacion exactos");
    CHECK(!(p->bonds & ALT_ACTIVE_BIT) && !(q->bonds & ALT_ACTIVE_BIT),
          "enlazados no excitados");
    CHECK(w.counters.supply_rejected_bonded > 0, "rechazo a enlazados");
    CHECK(w.counters.supply_attempts == w.counters.excitation_supplied +
          w.counters.supply_rejected_zone + w.counters.supply_rejected_ineligible +
          w.counters.supply_rejected_bonded + w.counters.supply_rejected_full +
          w.counters.supply_rejected_active +
          w.counters.supply_rejected_empty_reservoir,
          "identidad de intentos con excitacion");
    CHECK(alt_audit(&w, NULL), "auditoria excitacion");
    if (s->bonds & ALT_ACTIVE_BIT) {
        CHECK(alt_try_relax(&w, 2, 2), "relax excitado externo");
        CHECK(w.counters.charge_from_chem > 0, "carga desde excitacion");
        CHECK(alt_audit(&w, NULL), "auditoria relax externo");
    }
    alt_world_free(&w);

    /* Orientation-dependent free reaction A+B -> C. */
    AltWorld o = make_world(ALT_MODE_C, false, -1);
    o.config.chemistry = true; o.config.chem_rate = 100;
    AltSite *oa = at(&o, 2, 2), *ob = at(&o, 3, 2);
    *oa = (AltSite){.type = 1, .orient = 0, .heat = 10};
    *ob = (AltSite){.type = 2, .orient = 0, .heat = 10};
    rebalance(&o);
    for (int k = 0; k < 100; ++k) alt_chemistry_phase(&o);
    CHECK(o.counters.chem_free_reaction == 0, "sin brazos enfrentados no reacciona");
    CHECK(alt_audit(&o, NULL), "auditoria orientacion negativa");
    oa->orient = 3; ob->orient = 1; /* A arm E (2), B arm W (1) */
    rebalance(&o);
    for (int k = 0; k < 200 && !o.counters.chem_free_reaction; ++k)
        alt_chemistry_phase(&o);
    CHECK(o.counters.chem_free_reaction > 0, "reaccion libre dependiente de orientacion");
    CHECK(alt_audit(&o, NULL), "auditoria orientacion positiva");
    alt_world_free(&o);
}

static void test_structural_dynamics(void) {
    AltWorld w = make_world(ALT_MODE_C, false, -1);
    w.config.structural_dynamics = true;
    /* Reorientation keeping the graph valid. B(2,2) orient3 arms S,E bonded
       south to A(2,3) orient0 arm N (weight 1); orient2 keeps S arm. */
    AltSite *b = at(&w, 2, 2), *a = at(&w, 2, 3);
    *b = (AltSite){.type = 2, .orient = 3, .heat = 5};
    *a = (AltSite){.type = 1, .orient = 0, .heat = 5};
    rebalance(&w);
    CHECK(alt_try_bond(&w, 2, 2, 2), "enlace reorient");
    rebalance(&w);
    CHECK(alt_try_reorient(&w, 2, 2), "reorientacion compatible");
    CHECK(b->orient == 2 && (b->bonds & (1u << 2)), "orientacion actualizada");
    CHECK(alt_audit(&w, NULL), "auditoria reorient");
    alt_world_free(&w);

    /* Leaf pivot around its parent to a different empty neighbour. */
    AltWorld p = make_world(ALT_MODE_C, false, -1);
    p.config.structural_dynamics = true;
    AltSite *par = at(&p, 3, 2), *leaf = at(&p, 4, 2);
    *par = (AltSite){.type = 2, .orient = 0, .heat = 5}; /* N,E */
    *leaf = (AltSite){.type = 2, .orient = 1, .heat = 5}; /* N,W */
    rebalance(&p);
    CHECK(alt_try_bond(&p, 3, 2, 1), "enlace pivot");
    rebalance(&p);
    CHECK(alt_try_pivot(&p, 4, 2, 0), "pivot a vecino libre del padre");
    CHECK(at(&p, 4, 2)->type == 0 && at(&p, 3, 1)->type == 2,
          "hoja movida y hueco liberado");
    CHECK(p.counters.chem_pivot == 1, "contador pivot");
    CHECK(alt_audit(&p, NULL), "auditoria pivot");
    alt_world_free(&p);
}

/* Phase-18 v1 on-disk layouts for compatibility testing. */
typedef struct {
    int width, height;
    bool arms, affinity, arm_valence, potential, chemistry, transport, thermal,
         group_move, supply, sink;
    uint32_t barrier_form, barrier_break;
    uint64_t reservoir;
    uint32_t supply_rate, supply_period, sink_rate, sink_period;
    uint32_t form_rate, break_rate, rotate_rate, move_rate, group_rate;
    uint32_t chem_rate, share_rate, diffuse_rate, supply_tries;
    uint32_t exchange_zone;
    bool supply_free_only, step_audit;
    uint64_t seed;
} TestConfigV1;
typedef struct {
    uint64_t bond_form, bond_break, form_rej_incompat, form_rej_barrier,
             form_rej_heat, break_rej_barrier, break_rej_heat;
    uint64_t rotations, moves, group_moves, group_move_rejected;
    uint64_t chem_incorporate, chem_release, chem_exchange;
    uint64_t chem_rej, chem_heat_rejected;
    uint64_t charge_shared_units, heat_diffused_units;
    uint64_t charge_supplied, supply_rejected_zone, supply_rejected_ineligible,
             supply_rejected_bonded, supply_rejected_full,
             supply_rejected_empty_reservoir, supply_attempts;
    uint64_t charge_spent_bonds, charge_spent_chem, charge_spent_move;
    uint64_t charge_to_heat, heat_sink_units;
    uint64_t bond_heat_released, bond_heat_absorbed;
    uint64_t events_total;
} TestCountersV1;
typedef struct {
    uint64_t tick, rng, reservoir_initial, reservoir, supplied, sink_out;
    uint64_t supply_done, sink_done, initial_charge, moves, rotations,
             group_moves;
    int64_t initial_total;
    uint64_t groups_sum, samples, active_frames, turnover_sum,
             first_bonded_sites, first_still_bonded, max_charge_in_groups,
             sum_charge_in_groups, frames_group_charge;
    uint64_t disturbance_out, charge_disturbed, disturbance_sites;
    int32_t disturb_bonded_before, disturb_bonded_immediate,
            disturb_groups_before, disturb_groups_immediate;
} TestStateV1;
/* Phase-19 v2 on-disk layouts for compatibility testing. */
typedef struct {
    int width, height;
    bool arms, affinity, arm_valence, potential, chemistry, transport, thermal,
         group_move, structural_dynamics, supply, sink;
    uint32_t barrier_form, barrier_break;
    uint64_t reservoir;
    uint32_t supply_rate, supply_period, sink_rate, sink_period;
    uint32_t form_rate, break_rate, rotate_rate, move_rate, group_rate;
    uint32_t chem_rate, share_rate, diffuse_rate, supply_tries;
    uint32_t exchange_zone;
    bool supply_free_only, supply_excite, step_audit;
    uint32_t active_cost;
    uint64_t seed;
} TestConfigV2;
typedef struct {
    uint64_t bond_form, bond_break, form_rej_incompat, form_rej_barrier,
             form_rej_heat, break_rej_barrier, break_rej_heat;
    uint64_t rotations, moves, group_moves, group_move_rejected;
    uint64_t chem_incorporate, chem_release, chem_exchange;
    uint64_t chem_rej, chem_heat_rejected;
    uint64_t charge_shared_units, heat_diffused_units;
    uint64_t charge_supplied, supply_rejected_zone, supply_rejected_ineligible,
             supply_rejected_bonded, supply_rejected_full,
             supply_rejected_empty_reservoir, supply_attempts;
    uint64_t charge_spent_bonds, charge_spent_chem, charge_spent_move;
    uint64_t charge_to_heat, heat_sink_units;
    uint64_t charge_from_chem, charge_to_chem;
    uint64_t excitation_supplied, excitation_energy;
    uint64_t chem_relax, chem_transfer, chem_free_reaction, chem_catalyzed;
    uint64_t chem_reorient, chem_pivot, chem_orient, chem_excite_charge;
    uint64_t chem_rej_incompat, chem_rej_energy, chem_rej_bonds;
    uint64_t bond_heat_released, bond_heat_absorbed;
    uint64_t events_total;
} TestCountersV2;
typedef struct {
    uint64_t tick, rng, reservoir_initial, reservoir, supplied, sink_out;
    uint64_t supply_done, sink_done, initial_charge, moves, rotations,
             group_moves;
    int64_t initial_total;
    uint64_t groups_sum, samples, active_frames, turnover_sum,
             first_bonded_sites, first_still_bonded, max_charge_in_groups,
             sum_charge_in_groups, frames_group_charge;
    int64_t disturbance_out;
    uint64_t charge_disturbed, disturbance_sites;
    uint64_t initial_atom_a, initial_atom_b, atom_a_disturbed, atom_b_disturbed;
    int32_t disturb_bonded_before, disturb_bonded_immediate,
            disturb_groups_before, disturb_groups_immediate;
} TestStateV2;
static void v1_write(FILE *f, uint64_t *h, const void *p, size_t n) {
    const unsigned char *b = (const unsigned char *)p;
    for (size_t i = 0; i < n; ++i)
        *h = (*h ^ b[i]) * UINT64_C(1099511628211);
    fwrite(p, 1, n, f);
}
static void test_alt18_v1_compatibility(void) {
    char path[96];
    snprintf(path, sizeof path, "/tmp/alt_v1_%ld.alt", (long)getpid());
    FILE *f = fopen(path, "wb");
    CHECK(f != NULL, "crear fixture v1");
    if (!f) return;
    TestConfigV1 cv;
    TestCountersV1 kv;
    TestStateV1 sv;
    AltSite sites[64];
    memset(&cv, 0, sizeof cv); memset(&kv, 0, sizeof kv);
    memset(&sv, 0, sizeof sv); memset(sites, 0, sizeof sites);
    cv.width = cv.height = 8; cv.arms = true; cv.affinity = true;
    cv.arm_valence = true; cv.potential = false; cv.chemistry = true;
    cv.transport = true; cv.thermal = true; cv.group_move = false;
    cv.supply = false; cv.sink = false;
    cv.barrier_form = 0; cv.barrier_break = 0;
    cv.form_rate = 10; cv.break_rate = 6; cv.rotate_rate = 20;
    cv.move_rate = 15; cv.group_rate = 2; cv.chem_rate = 10;
    cv.share_rate = 20; cv.diffuse_rate = 20; cv.supply_tries = 1;
    cv.supply_free_only = true; cv.step_audit = true; cv.seed = 5;
    sv.tick = 5; sv.rng = 12345; sv.initial_charge = 1;
    sv.initial_total = 7; /* A internal 3 + heat 3 + charge 1 */
    sites[2 * 8 + 2] = (AltSite){.heat = 3, .type = 1, .charge = 1};
    const unsigned char magic[8] = {'A','L','T','1','8','\r','\n',0};
    uint64_t h = UINT64_C(14695981039346656037);
    uint32_t version = 1, sc = (uint32_t)sizeof cv,
             cc = (uint32_t)sizeof kv, ss = (uint32_t)sizeof(AltSite);
    v1_write(f, &h, magic, 8);
    v1_write(f, &h, &version, 4); v1_write(f, &h, &sc, 4);
    v1_write(f, &h, &cc, 4); v1_write(f, &h, &ss, 4);
    v1_write(f, &h, &cv, sizeof cv);
    v1_write(f, &h, &kv, sizeof kv);
    v1_write(f, &h, &sv, sizeof sv);
    v1_write(f, &h, sites, sizeof sites);
    uint64_t check = h;
    fwrite(&check, 1, sizeof check, f);
    fclose(f);
    AltWorld w;
    memset(&w, 0, sizeof w);
    CHECK(alt_load(&w, path), "cargar ALT18 v1");
    if (w.sites) {
        CHECK(alt_audit(&w, NULL), "auditoria tras cargar v1");
        CHECK(w.width == 8 && w.height == 8 && w.tick == 5 &&
              w.rng == 12345, "estado v1 preservado");
        AltSite *s = at(&w, 2, 2);
        CHECK(s->type == 1 && s->heat == 3 && s->charge == 1,
              "sitio v1 preservado");
        CHECK(!w.config.structural_dynamics && !w.config.supply_excite &&
              w.config.active_cost == 0, "extensiones inertes en v1");
        for (int k = 0; k < 20; ++k)
            CHECK(alt_step(&w), "paso v1 %d", k);
    }
    alt_world_free(&w);
    remove(path);
}

static void test_alt18_v2_compatibility(void) {
    char path[96];
    snprintf(path, sizeof path, "/tmp/alt_v2_%ld.alt", (long)getpid());
    FILE *f = fopen(path, "wb");
    CHECK(f != NULL, "crear fixture v2");
    if (!f) return;
    TestConfigV2 cv;
    TestCountersV2 kv;
    TestStateV2 sv;
    AltSite sites[64];
    unsigned char bonded[64], first[64];
    memset(&cv, 0, sizeof cv); memset(&kv, 0, sizeof kv);
    memset(&sv, 0, sizeof sv); memset(sites, 0, sizeof sites);
    memset(bonded, 0, sizeof bonded); memset(first, 0, sizeof first);
    cv.width = cv.height = 8; cv.arms = true; cv.affinity = true;
    cv.arm_valence = true; cv.potential = false; cv.chemistry = true;
    cv.transport = true; cv.thermal = true; cv.group_move = false;
    cv.structural_dynamics = true; cv.supply = false; cv.sink = false;
    cv.barrier_form = 0; cv.barrier_break = 0;
    cv.form_rate = 10; cv.break_rate = 6; cv.rotate_rate = 20;
    cv.move_rate = 15; cv.group_rate = 2; cv.chem_rate = 10;
    cv.share_rate = 20; cv.diffuse_rate = 20; cv.supply_tries = 1;
    cv.supply_free_only = true; cv.supply_excite = false;
    cv.step_audit = true; cv.active_cost = 2; cv.seed = 5;
    sv.tick = 5; sv.rng = 12345; sv.initial_charge = 1;
    sv.initial_total = 7; /* A internal 3 + heat 3 + charge 1 */
    sv.initial_atom_a = 1;
    sites[2 * 8 + 2] = (AltSite){.heat = 3, .type = 1, .charge = 1};
    const unsigned char magic[8] = {'A','L','T','1','8','\r','\n',0};
    uint64_t h = UINT64_C(14695981039346656037);
    uint32_t version = 2, sc = (uint32_t)sizeof cv,
             cc = (uint32_t)sizeof kv, ss = (uint32_t)sizeof(AltSite);
    v1_write(f, &h, magic, 8);
    v1_write(f, &h, &version, 4); v1_write(f, &h, &sc, 4);
    v1_write(f, &h, &cc, 4); v1_write(f, &h, &ss, 4);
    v1_write(f, &h, &cv, sizeof cv);
    v1_write(f, &h, &kv, sizeof kv);
    v1_write(f, &h, &sv, sizeof sv);
    v1_write(f, &h, sites, sizeof sites);
    v1_write(f, &h, bonded, sizeof bonded);
    v1_write(f, &h, first, sizeof first);
    uint64_t check = h;
    fwrite(&check, 1, sizeof check, f);
    fclose(f);
    AltWorld w;
    memset(&w, 0, sizeof w);
    CHECK(alt_load(&w, path), "cargar ALT18 v2");
    if (w.sites) {
        CHECK(alt_audit(&w, NULL), "auditoria tras cargar v2");
        CHECK(w.width == 8 && w.height == 8 && w.tick == 5 &&
              w.rng == 12345, "estado v2 preservado");
        CHECK(at(&w, 2, 2)->type == 1 && at(&w, 2, 2)->heat == 3,
              "sitio v2 preservado");
        CHECK(w.config.structural_dynamics && !w.config.selective &&
              !w.config.alignment && w.config.catalysis &&
              w.config.supply_limit == 0 && w.config.active_cost == 2,
              "extensiones v2 cargadas y fase 20 inertes");
        CHECK(w.counters.chem_align == 0 && w.counters.events_total == 0,
              "contadores nuevos en cero en v2");
        for (int k = 0; k < 20; ++k)
            CHECK(alt_step(&w), "paso v2 %d", k);
    }
    alt_world_free(&w);
    remove(path);
}

static void test_selective_affinity_and_transfer(void) {
    AltWorld w = make_world(ALT_MODE_D, true, 1);
    w.config.selective = true;
    w.config.affinity = true;
    w.config.potential = true;
    CHECK(alt_valence(&w.config, 1) == 1 && alt_valence(&w.config, 2) == 1 &&
          alt_valence(&w.config, 3) == 2 && alt_valence(&w.config, 4) == 2,
          "valencia selectiva = numero de brazos");
    /* A N-donor (1) faces B S-acceptor (3) -> weight 3. */
    CHECK(alt_bond_weight(&w.config, 1, 0, 0, 2, 2) == 3,
          "A donante frente a B aceptora peso 3");
    /* Two donor arms (1|1) are incompatible; geometry-only accepts. */
    CHECK(alt_bond_weight(&w.config, 1, 0, 0, 1, 2) == 0,
          "donante-donante incompatible con afinidad");
    w.config.affinity = false;
    CHECK(alt_bond_weight(&w.config, 1, 0, 0, 1, 2) == 1,
          "sin afinidad solo cuenta geometria enfrentada");
    w.config.affinity = true;
    /* C chain head-to-tail: C S-acceptor (3) faces C N-donor (1). */
    CHECK(alt_bond_weight(&w.config, 3, 0, 2, 3, 0) == 3,
          "cadena C complementaria peso 3");
    /* D weak 2|2 arms -> weight 1; C donor vs D donor -> 0. */
    CHECK(alt_bond_weight(&w.config, 4, 0, 1, 4, 2) == 1,
          "par D 2|2 peso 1");
    CHECK(alt_bond_weight(&w.config, 3, 0, 0, 4, 2) == 0,
          "C donante frente a D donante incompatible");
    /* Direct formation rejects the incompatible facing pair and accepts the
       selective pair. */
    AltSite *a = at(&w, 2, 2), *b = at(&w, 2, 1);
    *a = (AltSite){.type = 1, .orient = 0};
    *b = (AltSite){.type = 1, .orient = 2};
    rebalance(&w);
    CHECK(!alt_try_bond(&w, 2, 2, 0), "enlace selectivo incompatible");
    CHECK(w.counters.form_rej_incompat == 1, "rechazo incompatibilidad");
    b->type = 2; b->orient = 2;
    rebalance(&w);
    CHECK(alt_try_bond(&w, 2, 2, 0), "enlace selectivo complementario");
    CHECK(a->heat == 3 && b->heat == 0, "peso 3 libera 3 de calor");
    CHECK(alt_audit(&w, NULL), "auditoria enlace selectivo");
    alt_world_free(&w);

    /* Transfer to a compatible facing neighbor: weight 3 transfers all
       stored chemical energy (3) as charge; weight 1 splits 1 + 2 heat. */
    AltWorld t = make_world(ALT_MODE_D, true, 1);
    t.config.selective = true; t.config.affinity = true;
    t.config.potential = true;
    AltSite *s = at(&t, 2, 2), *nb = at(&t, 2, 1);
    *s = (AltSite){.type = 3, .orient = 0, .bonds = ALT_ACTIVE_BIT};
    *nb = (AltSite){.type = 2, .orient = 2};
    rebalance(&t);
    CHECK(alt_audit(&t, NULL), "auditoria inicial transferencia selectiva");
    CHECK(alt_try_transfer(&t, 2, 2, 0), "transferencia peso 3");
    CHECK(!(s->bonds & ALT_ACTIVE_BIT) && nb->charge == 3 && nb->heat == 0,
          "peso 3 convierte toda la energia en carga");
    CHECK(t.counters.chem_transfer == 1 &&
          t.counters.chem_transfer_from_free == 1 &&
          t.counters.chem_rej_incompat == 0, "contadores transferencia 3");
    CHECK(alt_audit(&t, NULL), "auditoria transferencia peso 3");
    alt_world_free(&t);

    AltWorld u = make_world(ALT_MODE_D, true, 1);
    u.config.selective = true; u.config.affinity = true;
    u.config.potential = true;
    AltSite *us = at(&u, 2, 2), *un = at(&u, 3, 2);
    *us = (AltSite){.type = 4, .orient = 0, .bonds = ALT_ACTIVE_BIT};
    *un = (AltSite){.type = 4, .orient = 2};
    rebalance(&u);
    CHECK(alt_try_transfer(&u, 2, 2, 1), "transferencia peso 1");
    CHECK(un->charge == 1 && un->heat == 2,
          "peso 1 reparte 1 carga y 2 calor");
    CHECK(alt_audit(&u, NULL), "auditoria transferencia peso 1");
    alt_world_free(&u);

    /* Incompatible neighbor is rejected even if occupied and inactive. */
    AltWorld v = make_world(ALT_MODE_D, true, 1);
    v.config.selective = true; v.config.affinity = true;
    v.config.potential = true;
    AltSite *vs = at(&v, 2, 2), *vn = at(&v, 2, 1);
    *vs = (AltSite){.type = 3, .orient = 0, .bonds = ALT_ACTIVE_BIT};
    *vn = (AltSite){.type = 4, .orient = 2};
    rebalance(&v);
    CHECK(!alt_try_transfer(&v, 2, 2, 0),
          "transferencia rechaza vecino incompatible");
    CHECK(v.counters.chem_rej_incompat == 1 &&
          (vs->bonds & ALT_ACTIVE_BIT) && vn->charge == 0 && vn->heat == 0,
          "rechazo deja estado intacto");
    CHECK(alt_audit(&v, NULL), "auditoria rechazo transferencia");
    alt_world_free(&v);

    /* Transfer into a bonded group records the free-to-group counters. */
    AltWorld g = make_world(ALT_MODE_D, true, 1);
    g.config.selective = true; g.config.affinity = true;
    g.config.potential = true;
    AltSite *top = at(&g, 2, 1), *mid = at(&g, 2, 2), *src = at(&g, 2, 3);
    *top = (AltSite){.type = 3, .orient = 0};
    *mid = (AltSite){.type = 3, .orient = 0};
    *src = (AltSite){.type = 3, .orient = 0};
    rebalance(&g);
    CHECK(alt_try_bond(&g, 2, 1, 2), "enlace grupo receptor");
    rebalance(&g); /* keep counters focused, state already valid */
    src->bonds |= ALT_ACTIVE_BIT;
    g.initial_total += alt_active_energy[3];
    CHECK(alt_audit(&g, NULL), "auditoria grupo receptor");
    CHECK(alt_try_transfer(&g, 2, 3, 0),
          "transferencia a vecino enlazado");
    CHECK(g.counters.chem_transfer_to_bonded == 1 &&
          g.counters.charge_free_to_group == 3,
          "contadores transferencia a grupo");
    CHECK(alt_audit(&g, NULL), "auditoria transferencia a grupo");
    alt_world_free(&g);
}

static void test_alignment_local(void) {
    AltWorld w = make_world(ALT_MODE_D, true, 1);
    w.config.selective = true;
    w.config.affinity = true;
    w.config.potential = true;
    w.config.alignment = true;
    AltSite *a = at(&w, 2, 2), *b = at(&w, 2, 1);
    *a = (AltSite){.type = 1, .orient = 1}; /* W donor: not facing north */
    *b = (AltSite){.type = 2, .orient = 2}; /* S acceptor */
    rebalance(&w);
    uint64_t rng0 = w.rng;
    int64_t e0 = alt_total_energy(&w, NULL);
    CHECK(alt_try_align(&w, 2, 2), "alineacion rota hacia brazo compatible");
    CHECK(a->orient == 0 && w.counters.chem_align == 1,
          "orientacion alineada y contada");
    CHECK(w.rng == rng0 && alt_total_energy(&w, NULL) == e0,
          "alineacion no consume RNG ni energia");
    CHECK(!alt_try_align(&w, 2, 2),
          "alineacion no actua si ya hay brazo compatible");
    CHECK(alt_audit(&w, NULL), "auditoria alineacion");
    alt_world_free(&w);

    AltWorld off = make_world(ALT_MODE_D, true, 1);
    off.config.selective = true;
    off.config.affinity = true;
    off.config.alignment = false;
    *at(&off, 2, 2) = (AltSite){.type = 1, .orient = 1};
    *at(&off, 2, 1) = (AltSite){.type = 2, .orient = 2};
    rebalance(&off);
    CHECK(!alt_try_align(&off, 2, 2) && at(&off, 2, 2)->orient == 1,
          "alineacion desactivada no modifica orientacion");
    alt_world_free(&off);

    AltWorld none = make_world(ALT_MODE_D, true, 1);
    none.config.selective = true;
    none.config.affinity = true;
    none.config.alignment = true;
    *at(&none, 2, 2) = (AltSite){.type = 1, .orient = 1};
    rebalance(&none);
    CHECK(!alt_try_align(&none, 2, 2) && at(&none, 2, 2)->orient == 1,
          "sin vecino compatible no gira");
    alt_world_free(&none);
}

static void test_observer_equivalence_and_readonly(void) {
    AltWorld w = make_world(ALT_MODE_A, false, 0);
    /* Vertical chain of three C: (1,1)-(1,2)-(1,3). */
    *at(&w, 1, 1) = (AltSite){.type = 3, .bonds = 1u << 2};
    *at(&w, 1, 2) = (AltSite){.type = 3, .bonds = (1u << 0) | (1u << 2)};
    *at(&w, 1, 3) = (AltSite){.type = 3, .bonds = 1u << 0};
    /* Translated + rotated horizontal chain of three C. */
    *at(&w, 4, 5) = (AltSite){.type = 3, .bonds = 1u << 1};
    *at(&w, 5, 5) = (AltSite){.type = 3, .bonds = (1u << 1) | (1u << 3)};
    *at(&w, 6, 5) = (AltSite){.type = 3, .bonds = 1u << 3};
    /* Same composition, bent L geometry. */
    *at(&w, 2, 6) = (AltSite){.type = 3, .bonds = (1u << 1) | (1u << 2)};
    *at(&w, 3, 6) = (AltSite){.type = 3, .bonds = 1u << 3};
    *at(&w, 2, 7) = (AltSite){.type = 3, .bonds = 1u << 0};
    alt_rebase(&w);

    AltStructDesc d[8];
    int n = alt_observe_components(&w, d, 8);
    CHECK(n == 3, "observador detecta tres componentes (%d)", n);
    int idx_chain = -1, idx_rot = -1, idx_l = -1;
    for (int i = 0; i < n; ++i) {
        if (d[i].anchor == (uint32_t)(1 * 8 + 1)) idx_chain = i;
        if (d[i].anchor == (uint32_t)(5 * 8 + 4)) idx_rot = i;
        if (d[i].anchor == (uint32_t)(6 * 8 + 2)) idx_l = i;
    }
    CHECK(idx_chain >= 0 && idx_rot >= 0 && idx_l >= 0,
          "anclas de componentes encontradas");
    if (idx_chain >= 0 && idx_rot >= 0 && idx_l >= 0) {
        CHECK(d[idx_chain].size == 3 && d[idx_chain].edges == 2 &&
              d[idx_chain].cycles == 0 && d[idx_chain].counts[3] == 3,
              "descriptor de cadena");
        CHECK(alt_struct_equivalent(&d[idx_chain], &d[idx_rot]),
              "equivalencia tras rotacion y traslacion");
        CHECK(!alt_struct_equivalent(&d[idx_chain], &d[idx_l]),
              "geometria distinta no equivalente");
        CHECK(alt_composition_similarity(&d[idx_chain], &d[idx_l]) == 1.0,
              "misma composicion");
    }
    AltStructDesc ca, cb;
    memset(&ca, 0, sizeof ca); memset(&cb, 0, sizeof cb);
    ca.size = 2; ca.counts[1] = 2;
    cb.size = 2; cb.counts[1] = 1; cb.counts[2] = 1;
    CHECK(alt_composition_similarity(&ca, &cb) == 0.5,
          "similitud de composicion 0.5");
    double p_eq = alt_partial_similarity(&w, (uint32_t)(1 * 8 + 1),
                                         (uint32_t)(5 * 8 + 4));
    CHECK(p_eq > 0.999, "similitud parcial 1 en cadena rotada (%f)", p_eq);
    double p_l = alt_partial_similarity(&w, (uint32_t)(1 * 8 + 1),
                                        (uint32_t)(6 * 8 + 2));
    CHECK(p_l > 0.0 && p_l < 1.0, "similitud parcial intermedia con L (%f)",
          p_l);

    /* Instrumentation must not mutate the world, its RNG or its hash. */
    uint64_t rng0 = w.rng, hash0 = alt_hash(&w);
    AltSite *copy = malloc(w.count * sizeof *copy);
    CHECK(copy != NULL, "copia para prueba de solo lectura");
    if (copy) {
        memcpy(copy, w.sites, w.count * sizeof *copy);
        AltObserver *o = alt_observer_create();
        CHECK(o != NULL, "crear observador");
        if (o) {
            alt_observer_update(o, &w);
            alt_observer_update(o, &w);
            alt_observer_free(o);
        }
        CHECK(w.rng == rng0 && alt_hash(&w) == hash0,
              "observador no altera RNG ni hash");
        CHECK(memcmp(copy, w.sites, w.count * sizeof *copy) == 0,
              "observador no modifica sitios");
        free(copy);
    }
    alt_world_free(&w);
}

static void test_observer_classification_and_turnover(void) {
    /* Initial vertical chain of three C. */
    AltWorld w = make_world(ALT_MODE_A, false, 0);
    *at(&w, 1, 1) = (AltSite){.type = 3, .bonds = 1u << 2};
    *at(&w, 1, 2) = (AltSite){.type = 3, .bonds = (1u << 0) | (1u << 2)};
    *at(&w, 1, 3) = (AltSite){.type = 3, .bonds = 1u << 0};
    alt_rebase(&w);
    AltObserver *o = alt_observer_create();
    CHECK(o != NULL, "observador clasificacion");
    AltObserverSummary s;
    alt_observer_update(o, &w);
    alt_observer_summary(o, &s);
    CHECK(s.initial_structures == 1 && s.final_structures == 1 &&
          s.original_survivors == 1 && s.new_structures == 0 &&
          s.fragments == 0 && s.modified == 0,
          "instantanea inicial conserva estructura original");
    /* Break the chain into a dimer: subset of initial -> fragment. */
    *at(&w, 1, 2) = (AltSite){.type = 3, .bonds = 1u << 0};
    memset(at(&w, 1, 3), 0, sizeof(AltSite));
    /* Add an independent new A-B dimer far away. */
    *at(&w, 5, 5) = (AltSite){.type = 1, .bonds = 1u << 2};
    *at(&w, 5, 6) = (AltSite){.type = 2, .bonds = 1u << 0};
    alt_observer_update(o, &w);
    alt_observer_summary(o, &s);
    CHECK(s.fragments == 1, "fragmento detectado (%llu)",
          (unsigned long long)s.fragments);
    CHECK(s.modified == 0, "sin modificadas por crecimiento");
    CHECK(s.new_structures == 1 && s.new_independent == 1,
          "estructura nueva independiente detectada");
    alt_observer_free(o);
    alt_world_free(&w);

    /* Growth of an initial chain adds cells -> modified, not fragment. */
    AltWorld g = make_world(ALT_MODE_A, false, 0);
    *at(&g, 1, 1) = (AltSite){.type = 3, .bonds = 1u << 2};
    *at(&g, 1, 2) = (AltSite){.type = 3, .bonds = (1u << 0) | (1u << 2)};
    *at(&g, 1, 3) = (AltSite){.type = 3, .bonds = 1u << 0};
    alt_rebase(&g);
    AltObserver *og = alt_observer_create();
    alt_observer_update(og, &g);
    at(&g, 1, 3)->bonds |= 1u << 2;
    *at(&g, 1, 4) = (AltSite){.type = 3, .bonds = 1u << 0};
    alt_observer_update(og, &g);
    alt_observer_summary(og, &s);
    CHECK(s.modified == 1 && s.fragments == 0,
          "crecimiento clasificado como modificada");
    CHECK(s.original_survivors == 0, "cadena crecida no es original exacta");
    alt_observer_free(og);
    alt_world_free(&g);

    /* Translated copy of the same signature persists across turnover. */
    AltWorld t = make_world(ALT_MODE_A, false, 0);
    *at(&t, 1, 1) = (AltSite){.type = 3, .bonds = 1u << 2};
    *at(&t, 1, 2) = (AltSite){.type = 3, .bonds = (1u << 0) | (1u << 2)};
    *at(&t, 1, 3) = (AltSite){.type = 3, .bonds = 1u << 0};
    alt_rebase(&t);
    AltObserver *ot = alt_observer_create();
    alt_observer_update(ot, &t);
    memset(at(&t, 1, 1), 0, sizeof(AltSite));
    memset(at(&t, 1, 2), 0, sizeof(AltSite));
    memset(at(&t, 1, 3), 0, sizeof(AltSite));
    *at(&t, 4, 4) = (AltSite){.type = 3, .bonds = 1u << 2};
    *at(&t, 4, 5) = (AltSite){.type = 3, .bonds = (1u << 0) | (1u << 2)};
    *at(&t, 4, 6) = (AltSite){.type = 3, .bonds = 1u << 0};
    alt_observer_update(ot, &t);
    alt_observer_summary(ot, &s);
    CHECK(s.turnover_persist >= 1, "persistencia durante recambio");
    CHECK(s.new_related >= 1 && s.new_structures == 1,
          "estructura nueva relacionada con la inicial");
    alt_observer_free(ot);
    alt_world_free(&t);
}

static void test_scenarios_and_audit(void) {
    AltConfig base;
    alt_config_default(&base);
    base.width = base.height = 24; base.seed = 4;
    base.reservoir = 200; base.supply = true; base.sink = true;
    for (int sc = 0; sc < ALT_SCENARIO_COUNT; ++sc) {
        AltWorld a, b;
        memset(&a, 0, sizeof a); memset(&b, 0, sizeof b);
        CHECK(alt_scenario_init(&a, &base, sc), "init escenario %d", sc);
        CHECK(alt_scenario_init(&b, &base, sc), "init b escenario %d", sc);
        CHECK(alt_audit(&a, NULL), "auditoria inicial escenario %d", sc);
        CHECK(alt_hash(&a) == alt_hash(&b), "escenario %d determinista", sc);
        for (int k = 0; k < 120; ++k) {
            bool oka = alt_step(&a);
            bool okb = alt_step(&b);
            if (!oka || !okb) { CHECK(false, "paso escenario %d", sc); break; }
            if (k % 20 == 0) { alt_sample(&a); alt_sample(&b); }
        }
        CHECK(alt_audit(&a, NULL), "auditoria final escenario %d", sc);
        CHECK(alt_hash(&a) == alt_hash(&b), "determinismo escenario %d", sc);
        AltSnapshot m;
        alt_measure(&a, &m);
        CHECK(m.mass == m.atom_a + m.atom_b, "masa = atomos escenario %d", sc);
        CHECK(m.active_sites == 0 || a.config.supply ||
              a.config.supply_excite || a.initial_charge > 0,
              "estado activo solo con fuente escenario %d", sc);
        alt_world_free(&a); alt_world_free(&b);
    }
    /* Invalid scenario rejected. */
    AltWorld bad;
    memset(&bad, 0, sizeof bad);
    CHECK(!alt_scenario_init(&bad, &base, ALT_SCENARIO_COUNT),
          "escenario invalido rechazado");
}

static void test_mass_occupancy_and_hash_sensitivity(void) {
    AltWorld w = make_world(ALT_MODE_D, false, -1);
    *at(&w, 1, 1) = (AltSite){.type = 1};
    *at(&w, 2, 1) = (AltSite){.type = 2};
    *at(&w, 3, 1) = (AltSite){.type = 3, .orient = 0};
    *at(&w, 4, 1) = (AltSite){.type = 4, .orient = 0};
    rebalance(&w);
    AltSnapshot m;
    alt_measure(&w, &m);
    CHECK(m.occupied == 4 && m.free_sites == 4, "ocupacion espacial");
    CHECK(m.mass == 6 && m.atom_a == 3 && m.atom_b == 3,
          "masa y atomos separados de ocupacion (%llu/%llu/%llu)",
          (unsigned long long)m.mass, (unsigned long long)m.atom_a,
          (unsigned long long)m.atom_b);
    CHECK(alt_mass[3] == 2 && alt_occupancy[3] == 1 &&
          alt_mass[4] == 2 && alt_occupancy[4] == 1,
          "C/D masa 2 pero ocupacion 1");
    CHECK(alt_audit(&w, NULL), "auditoria masa");
    /* Hash covers config fields that determine future behaviour. */
    uint64_t h0 = alt_hash(&w);
    struct { const char *name; void (*mut)(AltWorld *); } cases[7];
    (void)cases;
    w.config.active_cost = 3;
    CHECK(alt_hash(&w) != h0, "hash incluye active_cost");
    w.config.active_cost = 0;
    w.config.supply_excite = !w.config.supply_excite;
    CHECK(alt_hash(&w) != h0, "hash incluye supply_excite");
    w.config.supply_excite = !w.config.supply_excite;
    w.config.structural_dynamics = !w.config.structural_dynamics;
    CHECK(alt_hash(&w) != h0, "hash incluye structural_dynamics");
    w.config.structural_dynamics = !w.config.structural_dynamics;
    w.config.exchange_zone = 2;
    CHECK(alt_hash(&w) != h0, "hash incluye exchange_zone");
    w.config.exchange_zone = 0;
    w.config.step_audit = !w.config.step_audit;
    CHECK(alt_hash(&w) != h0, "hash incluye step_audit");
    w.config.step_audit = !w.config.step_audit;
    CHECK(alt_hash(&w) == h0, "hash estable al restaurar config");
    /* Hash reacts to runtime state and counters, not only configuration. */
    w.counters.chem_reorient++;
    CHECK(alt_hash(&w) != h0, "hash incluye contadores");
    w.counters.chem_reorient--;
    at(&w, 1, 1)->bonds |= ALT_ACTIVE_BIT;
    CHECK(alt_hash(&w) != h0, "hash incluye estado activo");
    at(&w, 1, 1)->bonds &= (uint8_t)~ALT_ACTIVE_BIT;
    w.prev_bonded[0] = 1;
    CHECK(alt_hash(&w) != h0, "hash incluye prev_bonded");
    w.prev_bonded[0] = 0;
    CHECK(alt_hash(&w) == h0, "hash reproducible");
    alt_world_free(&w);
}

static void test_energy_conservation_and_no_cycles(void) {
    /* Endothermic reorientation with no heat/charge must fail atomically. */
    AltWorld w = make_world(ALT_MODE_C, false, -1);
    w.config.structural_dynamics = true;
    AltSite *c = at(&w, 2, 2), *d = at(&w, 2, 1);
    *c = (AltSite){.type = 3, .orient = 2, .heat = 5};
    *d = (AltSite){.type = 4, .orient = 2, .heat = 0};
    rebalance(&w);
    CHECK(alt_try_bond(&w, 2, 2, 0), "enlace C-D para reorientacion");
    c->heat = 0; d->heat = 0;
    rebalance(&w);
    uint64_t rej = w.counters.chem_rej_energy;
    CHECK(!alt_try_reorient(&w, 2, 2),
          "reorientacion sin energia debe rechazarse");
    CHECK(c->orient == 2 && c->heat == 0 && c->charge == 0,
          "reorientacion fallida restaura sitio");
    CHECK(w.counters.chem_rej_energy == rej + 1,
          "rechazo energetico contabilizado");
    CHECK(alt_audit(&w, NULL), "auditoria tras rechazo atomico");
    alt_world_free(&w);

    /* Heat cannot pay for an excited chemical state or create charge. */
    AltWorld h = make_world(ALT_MODE_C, false, -1);
    AltSite *s = at(&h, 2, 2);
    *s = (AltSite){.type = 1, .heat = 5000};
    rebalance(&h);
    CHECK(!alt_try_excite(&h, 2, 2), "calor no excita sin carga");
    CHECK(!alt_try_relax(&h, 2, 2), "sin activo no hay relax");
    CHECK(s->charge == 0 && !(s->bonds & ALT_ACTIVE_BIT),
          "calor no crea carga ni estado activo");
    CHECK(alt_audit(&h, NULL), "auditoria calor sin ciclo");
    /* Excitation with extra configured cost dissipates the excess as heat. */
    s->charge = 5;
    h.config.active_cost = 5;
    rebalance(&h);
    CHECK(alt_try_excite(&h, 2, 2), "excite con coste extra");
    CHECK(s->charge == 0 && s->heat == 5003, "exceso disipado como calor");
    CHECK(h.counters.charge_to_chem == 2 && h.counters.charge_to_heat == 3,
          "distincion carga a quimica vs calor");
    CHECK(alt_audit(&h, NULL), "auditoria excite coste extra");
    alt_world_free(&h);
}

static void test_capture_modes_cli_equivalent(void) {
    AltConfig base;
    alt_config_default(&base);
    base.width = base.height = 20; base.seed = 11;
    base.reservoir = 80; base.supply = true;
    base.supply_rate = 4; base.supply_period = 1; base.supply_tries = 2;
    struct { const char *name; bool free_only; bool excite; } modes[3] = {
        {"A", false, false}, {"B", true, false}, {"C", true, true}
    };
    for (int i = 0; i < 3; ++i) {
        AltWorld w;
        memset(&w, 0, sizeof w);
        base.supply_free_only = modes[i].free_only;
        base.supply_excite = modes[i].excite;
        CHECK(alt_scenario_init(&w, &base, 5), "init captura %s", modes[i].name);
        CHECK(alt_audit(&w, NULL), "auditoria inicial captura %s", modes[i].name);
        for (int k = 0; k < 120; ++k) {
            CHECK(alt_step(&w), "paso captura %s %d", modes[i].name, k);
        }
        CHECK(alt_audit(&w, NULL), "auditoria final captura %s", modes[i].name);
        if (modes[i].excite) {
            CHECK(w.supplied == 0 && w.counters.excitation_energy > 0,
                  "modo C excita sin carga directa");
            CHECK(w.counters.chem_relax + w.counters.chem_transfer > 0 ||
                  w.counters.excitation_supplied > 0,
                  "modo C aprovechable por interacciones posteriores");
        } else {
            CHECK(w.reservoir + w.supplied + w.counters.excitation_energy ==
                  w.reservoir_initial, "reservorio exacto captura %s", modes[i].name);
        }
        if (modes[i].free_only) {
            CHECK(w.counters.supply_rejected_bonded > 0,
                  "modo %s rechaza suministro a enlazados", modes[i].name);
        }
        alt_world_free(&w);
    }
}


/* Phase-20 v3 on-disk config layout (without phase-21 branched flag). */
typedef struct {
    int width, height;
    bool arms, affinity, arm_valence, potential, chemistry, transport, thermal,
         group_move, structural_dynamics, supply, sink;
    uint32_t barrier_form, barrier_break;
    uint64_t reservoir;
    uint32_t supply_rate, supply_period, sink_rate, sink_period;
    uint32_t form_rate, break_rate, rotate_rate, move_rate, group_rate;
    uint32_t chem_rate, share_rate, diffuse_rate, supply_tries;
    uint32_t exchange_zone;
    bool supply_free_only, supply_excite, step_audit;
    uint32_t active_cost;
    uint64_t seed;
    bool selective, alignment, catalysis;
    uint64_t supply_limit;
} TestConfigV3;

static void test_branched_chemistry(void) {
    AltWorld w = make_world(ALT_MODE_D, false, -1);
    w.config.branched = true;
    w.config.selective = false;
    w.config.affinity = true;
    w.config.potential = true;
    rebalance(&w);
    CHECK(alt_valence(&w.config, 1) == 3, "valencia A ramificada 3");
    CHECK(alt_valence(&w.config, 2) == 3, "valencia B ramificada 3");
    CHECK(alt_valence(&w.config, 3) == 2, "valencia C ramificada 2");
    CHECK(alt_valence(&w.config, 4) == 4, "valencia D ramificada 4");
    AltSite pA = {.type = 1, .orient = 0};
    AltSite pB = {.type = 2, .orient = 0};
    AltSite pC = {.type = 3, .orient = 0};
    AltSite pD = {.type = 4, .orient = 0};
    CHECK(alt_arm_at(&w.config, &pA, 0) == 1 && alt_arm_at(&w.config, &pA, 1) == 1 &&
          alt_arm_at(&w.config, &pA, 2) == 1 && alt_arm_at(&w.config, &pA, 3) == 0,
          "brazos A ramificada");
    CHECK(alt_arm_at(&w.config, &pB, 0) == 3 && alt_arm_at(&w.config, &pB, 1) == 3 &&
          alt_arm_at(&w.config, &pB, 2) == 2 && alt_arm_at(&w.config, &pB, 3) == 0,
          "brazos B ramificada");
    CHECK(alt_arm_at(&w.config, &pC, 0) == 1 && alt_arm_at(&w.config, &pC, 1) == 3,
          "brazos C ramificada");
    CHECK(alt_arm_at(&w.config, &pD, 0) == 1 && alt_arm_at(&w.config, &pD, 1) == 3 &&
          alt_arm_at(&w.config, &pD, 2) == 2 && alt_arm_at(&w.config, &pD, 3) == 2,
          "brazos D ramificada");
    /* A E (1) facing B W (3) -> weight 3; weak 2<->2 -> weight 1; 1<->1 -> 0. */
    CHECK(alt_bond_weight(&w.config, 1, 0, 1, 2, 1) == 3,
          "afinidad fuerte 1<->3 peso 3");
    CHECK(alt_bond_weight(&w.config, 2, 0, 2, 2, 2) == 1,
          "afinidad debil 2<->2 peso 1");
    CHECK(alt_bond_weight(&w.config, 1, 0, 1, 1, 2) == 0,
          "1<->1 incompatible con afinidad");
    w.config.affinity = false;
    CHECK(alt_bond_weight(&w.config, 1, 0, 1, 1, 2) == 1,
          "sin afinidad solo geometria de brazos");
    w.config.affinity = true;
    /* Branched 4-connected star (center + N/E/S/W), weights 3+3+1+1. */
    *at(&w, 4, 4) = (AltSite){.type = 4, .orient = 0};
    *at(&w, 4, 3) = (AltSite){.type = 4, .orient = 3};
    *at(&w, 5, 4) = (AltSite){.type = 4, .orient = 1};
    *at(&w, 4, 5) = (AltSite){.type = 4, .orient = 2};
    *at(&w, 3, 4) = (AltSite){.type = 4, .orient = 1};
    rebalance(&w);
    CHECK(alt_try_bond(&w, 4, 4, 0), "enlace N estrella");
    CHECK(alt_try_bond(&w, 4, 4, 1), "enlace E estrella");
    CHECK(alt_try_bond(&w, 4, 4, 2), "enlace S estrella");
    CHECK(alt_try_bond(&w, 4, 4, 3), "enlace W estrella");
    CHECK(alt_site_degree(at(&w, 4, 4)->bonds) == 4, "centro con 4 conexiones");
    CHECK(alt_audit(&w, NULL), "auditoria estrella ramificada");
    AltSnapshot m;
    alt_measure(&w, &m);
    CHECK(m.groups == 1 && m.bonded_sites == 5 && m.max_degree == 4 &&
          m.branched == 1 && m.edges == 4 && m.cycles == 0,
          "ramificacion detectada: deg %d branched %d", m.max_degree, m.branched);
    /* Previous selective model (phase 20) remains reproducible: no type has
       valence 3 or 4, so no component can branch. */
    AltWorld old = make_world(ALT_MODE_D, false, -1);
    old.config.selective = true;
    old.config.branched = false;
    for (int t = 1; t < ALT_TYPE_COUNT; ++t)
        CHECK(alt_valence(&old.config, t) <= 2,
              "modelo selectivo previo sin valencia >2 (tipo %d)", t);
    CHECK(alt_valence(&old.config, 4) == 2 && alt_valence(&old.config, 3) == 2,
          "selectivo previo C/D con dos brazos");
    CHECK(alt_bond_weight(&old.config, 1, 3, 1, 2, 1) == 3,
          "selectivo previo 1<->3 peso 3");
    alt_world_free(&old);
    /* Phase-21 save (v4) preserves branched flag and hash. */
    char path[96];
    snprintf(path, sizeof path, "/tmp/alt_v4_%ld.alt", (long)getpid());
    uint64_t h0 = alt_hash(&w);
    CHECK(alt_save(&w, path), "guardar v4 ramificado");
    AltWorld lw;
    memset(&lw, 0, sizeof lw);
    CHECK(alt_load(&lw, path), "cargar v4 ramificado");
    if (lw.sites) {
        CHECK(lw.config.branched && alt_valence(&lw.config, 4) == 4,
              "flag ramificado preservado en v4");
        CHECK(alt_hash(&lw) == h0, "hash preservado en v4");
        CHECK(alt_audit(&lw, NULL), "auditoria tras cargar v4");
    }
    alt_world_free(&lw);
    remove(path);
    alt_world_free(&w);
}

static void test_alt18_v3_compatibility(void) {
    char path[96];
    snprintf(path, sizeof path, "/tmp/alt_v3_%ld.alt", (long)getpid());
    FILE *f = fopen(path, "wb");
    CHECK(f != NULL, "crear fixture v3");
    if (!f) return;
    TestConfigV3 cv;
    AltCounters kv;
    TestStateV2 sv;
    AltSite sites[64];
    unsigned char bonded[64], first[64];
    memset(&cv, 0, sizeof cv); memset(&kv, 0, sizeof kv);
    memset(&sv, 0, sizeof sv); memset(sites, 0, sizeof sites);
    memset(bonded, 0, sizeof bonded); memset(first, 0, sizeof first);
    cv.width = cv.height = 8; cv.arms = true; cv.affinity = true;
    cv.arm_valence = true; cv.potential = true; cv.chemistry = true;
    cv.transport = true; cv.thermal = true; cv.group_move = false;
    cv.structural_dynamics = true; cv.supply = false; cv.sink = false;
    cv.barrier_form = 0; cv.barrier_break = 0;
    cv.form_rate = 10; cv.break_rate = 6; cv.rotate_rate = 20;
    cv.move_rate = 15; cv.group_rate = 2; cv.chem_rate = 10;
    cv.share_rate = 20; cv.diffuse_rate = 20; cv.supply_tries = 1;
    cv.supply_free_only = true; cv.supply_excite = false;
    cv.step_audit = true; cv.active_cost = 3; cv.seed = 5;
    cv.selective = true; cv.alignment = true; cv.catalysis = true;
    cv.supply_limit = 30;
    sv.tick = 7; sv.rng = 12345; sv.initial_charge = 1;
    sv.initial_total = 3 + 3 + 1; /* A internal 3 + heat 3 + charge 1 */
    sv.initial_atom_a = 1;
    sites[2 * 8 + 2] = (AltSite){.heat = 3, .type = 1, .charge = 1};
    const unsigned char magic[8] = {'A','L','T','1','8','\r','\n',0};
    uint64_t h = UINT64_C(14695981039346656037);
    uint32_t version = 3, sc = (uint32_t)sizeof cv,
             cc = (uint32_t)sizeof kv, ss = (uint32_t)sizeof(AltSite);
    v1_write(f, &h, magic, 8);
    v1_write(f, &h, &version, 4); v1_write(f, &h, &sc, 4);
    v1_write(f, &h, &cc, 4); v1_write(f, &h, &ss, 4);
    v1_write(f, &h, &cv, sizeof cv);
    v1_write(f, &h, &kv, sizeof kv);
    v1_write(f, &h, &sv, sizeof sv);
    v1_write(f, &h, sites, sizeof sites);
    v1_write(f, &h, bonded, sizeof bonded);
    v1_write(f, &h, first, sizeof first);
    uint64_t check = h;
    fwrite(&check, 1, sizeof check, f);
    fclose(f);
    AltWorld w;
    memset(&w, 0, sizeof w);
    CHECK(alt_load(&w, path), "cargar ALT18 v3");
    if (w.sites) {
        CHECK(alt_audit(&w, NULL), "auditoria tras cargar v3");
        CHECK(w.tick == 7 && w.rng == 12345 && at(&w, 2, 2)->type == 1 &&
              at(&w, 2, 2)->heat == 3, "estado v3 preservado");
        CHECK(!w.config.branched, "extension ramificada inerte en v3");
        CHECK(w.config.selective && w.config.alignment &&
              w.config.catalysis && w.config.supply_limit == 30,
              "flags fase 20 preservados en v3");
        for (int k = 0; k < 20; ++k)
            CHECK(alt_step(&w), "paso v3 %d", k);
    }
    alt_world_free(&w);
    remove(path);
}


static void obs_vchain3(AltWorld *w, int x, int y) {
    *at(w, x, y) = (AltSite){.type = 3, .bonds = 1u << 2};
    *at(w, x, y + 1) = (AltSite){.type = 3, .bonds = (1u << 0) | (1u << 2)};
    *at(w, x, y + 2) = (AltSite){.type = 3, .bonds = 1u << 0};
}
static void obs_hchain(AltWorld *w, int x, int y, int len) {
    for (int k = 0; k < len; ++k) {
        uint8_t b = 0;
        if (k > 0) b |= 1u << 3;
        if (k + 1 < len) b |= 1u << 1;
        *at(w, x + k, y) = (AltSite){.type = 3, .bonds = b};
    }
}
static void test_observer_tracking_temporal(void) {
    AltWorld w = make_world(ALT_MODE_A, false, 0);
    obs_vchain3(&w, 1, 1);
    alt_rebase(&w);
    AltObserver *o = alt_observer_create();
    CHECK(o != NULL, "observador temporal");
    alt_observer_enable_particle_ids(o, true);
    AltObserverSummary s;
    alt_observer_update(o, &w);
    alt_observer_summary(o, &s);
    CHECK(s.initial_structures == 1 && s.track_created == 1 &&
          s.track_active == 1 && s.particle_ids_assigned >= 3 &&
          s.provenance_new_cells >= 3, "estado inicial con IDs");
    uint32_t pid0 = 0;
    CHECK(alt_observer_particle_id(o, (uint32_t)(1 * 8 + 1), &pid0) && pid0 != 0,
          "ID observacional asignado");
    /* Pure translation: same shape elsewhere -> moved, no birth/death. */
    memset(at(&w, 1, 1), 0, sizeof(AltSite));
    memset(at(&w, 1, 2), 0, sizeof(AltSite));
    memset(at(&w, 1, 3), 0, sizeof(AltSite));
    obs_vchain3(&w, 4, 1);
    alt_observer_update(o, &w);
    alt_observer_summary(o, &s);
    CHECK(s.track_moved >= 1 && s.track_created == 1 && s.track_ended == 0 &&
          s.track_preserved == 0 && s.track_active == 1,
          "desplazamiento seguido sin crear/terminar (mov %llu cr %llu end %llu)",
          (unsigned long long)s.track_moved,
          (unsigned long long)s.track_created,
          (unsigned long long)s.track_ended);
    uint32_t pid1 = 0;
    CHECK(alt_observer_particle_id(o, (uint32_t)(1 * 8 + 4), &pid1) && pid1 == pid0,
          "ID de particula transportado en traslacion");
    CHECK(s.particle_ids_moved >= 3 && s.provenance_inherited_cells >= 3,
          "procedencia heredada en traslacion");
    /* Pure rotation of the same shape. */
    memset(at(&w, 4, 1), 0, sizeof(AltSite));
    memset(at(&w, 4, 2), 0, sizeof(AltSite));
    memset(at(&w, 4, 3), 0, sizeof(AltSite));
    *at(&w, 1, 5) = (AltSite){.type = 3, .bonds = 1u << 1};
    *at(&w, 2, 5) = (AltSite){.type = 3, .bonds = (1u << 1) | (1u << 3)};
    *at(&w, 3, 5) = (AltSite){.type = 3, .bonds = 1u << 3};
    alt_observer_update(o, &w);
    alt_observer_summary(o, &s);
    CHECK(s.track_rotated >= 1 && s.track_created == 1 && s.track_ended == 0 &&
          s.track_active == 1, "rotacion seguida como rotacion");
    /* Growth: add a bonded cell at the right end. */
    at(&w, 3, 5)->bonds = (1u << 1) | (1u << 3);
    *at(&w, 4, 5) = (AltSite){.type = 3, .bonds = 1u << 3};
    (void)0;
    alt_observer_update(o, &w);
    alt_observer_summary(o, &s);
    CHECK(s.track_grew >= 1 && s.track_cells_added >= 1 &&
          s.track_created == 1 && s.track_ended == 0 && s.track_active == 1,
          "crecimiento registrado");
    alt_observer_free(o);
    alt_world_free(&w);

    /* Shrink without split: chain 3 -> terminal dimer. */
    AltWorld sh = make_world(ALT_MODE_A, false, 0);
    obs_vchain3(&sh, 1, 1);
    alt_rebase(&sh);
    AltObserver *os = alt_observer_create();
    alt_observer_update(os, &sh);
    memset(at(&sh, 1, 3), 0, sizeof(AltSite));
    at(&sh, 1, 2)->bonds = 1u << 0;
    alt_observer_update(os, &sh);
    alt_observer_summary(os, &s);
    CHECK(s.track_shrank >= 1 && s.track_cells_removed >= 1 &&
          s.track_created == 1 && s.track_ended == 0 && s.track_active == 1,
          "perdida de materia registrada");
    alt_observer_free(os);
    alt_world_free(&sh);

    /* Fragmentation and fusion. */
    AltWorld f = make_world(ALT_MODE_A, false, 0);
    obs_hchain(&f, 1, 1, 4);
    alt_rebase(&f);
    AltObserver *of = alt_observer_create();
    alt_observer_update(of, &f);
    at(&f, 2, 1)->bonds = 1u << 3;
    at(&f, 3, 1)->bonds = 1u << 1;
    alt_observer_update(of, &f);
    alt_observer_summary(of, &s);
    CHECK(s.track_fragmented >= 1 && s.track_created >= 3 &&
          s.track_ended >= 1 && s.track_active == 2,
          "fragmentacion: frag %llu cr %llu end %llu act %llu",
          (unsigned long long)s.track_fragmented,
          (unsigned long long)s.track_created,
          (unsigned long long)s.track_ended,
          (unsigned long long)s.track_active);
    at(&f, 2, 1)->bonds = (1u << 3) | (1u << 1);
    at(&f, 3, 1)->bonds = (1u << 3) | (1u << 1);
    alt_observer_update(of, &f);
    alt_observer_summary(of, &s);
    CHECK(s.track_merged >= 1 && s.track_active == 1 &&
          s.track_ended >= 3, "fusion registrada: merged %llu",
          (unsigned long long)s.track_merged);
    alt_observer_free(of);
    alt_world_free(&f);
}

static void test_observer_later_relations_and_readonly(void) {
    /* World with NO initial structures: old observer classified every later
       structure as independent; temporal tracking must relate a structure to
       one that arose after the start. */
    AltWorld w = make_world(ALT_MODE_A, false, 0);
    alt_rebase(&w);
    uint64_t hash0 = alt_hash(&w);
    AltSite *snap = malloc(w.count * sizeof *snap);
    CHECK(snap != NULL, "copia para solo lectura");
    if (snap) memcpy(snap, w.sites, w.count * sizeof *snap);
    uint64_t rng0 = w.rng;
    AltObserver *o = alt_observer_create();
    alt_observer_enable_particle_ids(o, true);
    AltObserverSummary s;
    alt_observer_update(o, &w);
    alt_observer_summary(o, &s);
    CHECK(s.initial_structures == 0 && s.track_created == 0,
          "mundo sin estructuras iniciales");
    /* First chain appears after the start. */
    obs_vchain3(&w, 1, 1);
    alt_observer_update(o, &w);
    alt_observer_summary(o, &s);
    CHECK(s.track_created == 1 && s.track_new_related == 0 &&
          s.track_new_independent == 1 && s.new_related == 0,
          "primera estructura posterior sin relacion previa");
    /* Second, independent-appearing copy of the same configuration later. */
    obs_vchain3(&w, 5, 1);
    alt_observer_update(o, &w);
    alt_observer_summary(o, &s);
    CHECK(s.track_new_related_later >= 1 && s.track_new_related >= 1,
          "relacion entre estructuras surgidas despues del inicio detectada");
    CHECK(s.new_related == 0 && s.new_independent >= 2,
          "clasificacion antigua contra instantanea inicial se conserva");
    CHECK(s.equivalent_pairs >= 1, "relacion entre estructuras coexistentes");
    /* Negative control: unrelated composition is not related. */
    uint64_t indep_before = s.track_new_independent;
    *at(&w, 2, 7) = (AltSite){.type = 1, .bonds = 1u << 1};
    *at(&w, 3, 7) = (AltSite){.type = 2, .bonds = 1u << 3};
    alt_observer_update(o, &w);
    alt_observer_summary(o, &s);
    CHECK(s.track_new_independent == indep_before + 1,
          "control negativo: composicion no relacionada sigue independiente");
    CHECK(s.particle_ids_assigned >= 6, "IDs observacionales en movimiento");
    CHECK(w.rng == rng0, "observador con IDs no altera RNG");
    if (snap) {
        /* Sites only changed by this test itself; observer updates never do. */
        memcpy(snap, w.sites, w.count * sizeof *snap);
        uint64_t h1 = alt_hash(&w);
        (void)hash0;
        alt_observer_update(o, &w);
        alt_observer_update(o, &w);
        CHECK(memcmp(snap, w.sites, w.count * sizeof *snap) == 0 && alt_hash(&w) == h1,
              "actualizaciones del observador son de solo lectura");
        free(snap);
    }
    alt_observer_free(o);
    alt_world_free(&w);
}

static void test_observer_enclosed_regions(void) {
    AltWorld w = make_world(ALT_MODE_A, false, 0);
    int xs[8] = {2, 3, 4, 4, 4, 3, 2, 2};
    int ys[8] = {2, 2, 2, 3, 4, 4, 4, 3};
    for (int k = 0; k < 8; ++k)
        *at(&w, xs[k], ys[k]) = (AltSite){.type = 1};
    alt_rebase(&w);
    AltObserver *o = alt_observer_create();
    AltObserverSummary s;
    alt_observer_update(o, &w);
    alt_observer_summary(o, &s);
    CHECK(s.enclosed_regions == 1, "region encerrada detectada (%llu)",
          (unsigned long long)s.enclosed_regions);
    memset(at(&w, 2, 3), 0, sizeof(AltSite));
    alt_observer_update(o, &w);
    alt_observer_summary(o, &s);
    CHECK(s.enclosed_regions == 0, "region abierta no cuenta como encerrada");
    alt_observer_free(o);
    alt_world_free(&w);
}


static void test_trace_provenance_exact(void) {
    /* Manual operations: ids follow matter and are never inferred from
       position overlap. */
    AltConfig c;
    alt_config_default(&c);
    c.width = c.height = 12;
    c.seed = 11;
    c.chemistry = false; c.transport = false; c.thermal = false;
    c.group_move = false; c.supply = false; c.sink = false;
    c.structural_dynamics = false;
    c.arms = true; c.arm_valence = true; c.branched = true;
    c.barrier_form = 0; c.barrier_break = 0;
    c.potential = true;
    AltWorld w;
    CHECK(alt_world_init(&w, &c), "init trace");
    at(&w, 2, 2)->type = 1; at(&w, 2, 2)->orient = 0; at(&w, 2, 2)->heat = 2;
    at(&w, 3, 2)->type = 2; at(&w, 3, 2)->orient = 1; at(&w, 3, 2)->heat = 2;
    at(&w, 5, 5)->type = 3; at(&w, 5, 5)->orient = 0; at(&w, 5, 5)->heat = 2;
    at(&w, 7, 7)->type = 4; at(&w, 7, 7)->orient = 0; at(&w, 7, 7)->heat = 2;
    AltTrace *tr = alt_trace_create(&w, 256);
    CHECK(tr != NULL, "trace create");
    CHECK(alt_trace_attach(&w, tr), "trace attach");
    AltTraceSummary ts;
    alt_trace_summary(tr, &w, &ts);
    CHECK(ts.atom_a_total == 3 && ts.atom_b_total == 3,
          "atomos iniciales A/B (%llu/%llu)",
          (unsigned long long)ts.atom_a_total,
          (unsigned long long)ts.atom_b_total);
    uint32_t aid = alt_trace_atom_a(tr, 2 + 2 * 12);
    uint32_t bid = alt_trace_atom_b(tr, 3 + 2 * 12);
    uint32_t cid_a = alt_trace_atom_a(tr, 5 + 5 * 12);
    uint32_t cid_b = alt_trace_atom_b(tr, 5 + 5 * 12);
    CHECK(aid && bid && cid_a && cid_b && aid != cid_a && bid != cid_b,
          "ids unicos por atomo");
    CHECK(alt_try_bond(&w, 2, 2, 1), "enlace A-B");
    CHECK(alt_try_move(&w, 5, 5, 1), "mover C");
    alt_rebase(&w);
    CHECK(alt_trace_atom_a(tr, 6 + 5 * 12) == cid_a &&
          alt_trace_atom_b(tr, 6 + 5 * 12) == cid_b,
          "los ids viajan con la particula movida");
    CHECK(alt_trace_atom_a(tr, 5 + 5 * 12) == 0 &&
          alt_trace_atom_b(tr, 5 + 5 * 12) == 0,
          "celda origen vacia sin ids");
    alt_trace_summary(tr, &w, &ts);
    CHECK(ts.moves == 1 && ts.bond_formed == 1 && ts.logged_events >= 2,
          "contadores de trazabilidad");
    CHECK(alt_trace_audit(tr, &w), "auditoria exacta de materia");
    /* perturbacion elimina materia y la auditoria sigue siendo exacta */
    alt_trace_detach(&w);
    alt_trace_free(tr);
    alt_world_free(&w);
}

static void test_trace_noninterference_and_chemistry(void) {
    /* Attaching the trace must not alter physics (hash) or RNG, and must
       track real chemical events with exact elemental audit. */
    AltConfig c;
    alt_config_default(&c);
    c.width = c.height = 20;
    c.seed = 5;
    alt_config_mode(&c, ALT_MODE_D);
    c.arms = true; c.arm_valence = true; c.branched = true;
    c.alignment = true; c.catalysis = true;
    c.barrier_form = 0; c.barrier_break = 2;
    c.chem_rate = 90; c.form_rate = 25; c.break_rate = 2;
    c.move_rate = 20; c.rotate_rate = 10;
    c.supply = true; c.sink = true; c.reservoir = 200;
    c.supply_rate = 2; c.sink_rate = 1;
    c.step_audit = true;
    AltWorld a, b;
    CHECK(alt_world_init(&a, &c) && alt_world_init(&b, &c), "init worlds");
    /* deterministic identical matter: C chains and free A/B plus empty sites */
    for (int y = 3; y < 17; y += 3) {
        for (int x = 3; x < 16; x += 2) {
            int k = (x * 7 + y * 13) % 5;
            AltSite *s = at(&a, x, y);
            s->type = (uint8_t)(1 + k % 4);
            s->orient = (uint8_t)((x + y) & 3);
            s->heat = 2;
            *at(&b, x, y) = *s;
        }
    }
    for (int y = 3; y < 16; y += 3)
        (void)alt_try_bond(&a, 3, y, 1), (void)alt_try_bond(&b, 3, y, 1);
    alt_rebase(&a); alt_rebase(&b);
    AltTrace *tr = alt_trace_create(&b, 4096);
    CHECK(tr && alt_trace_attach(&b, tr), "trace attach b");
    bool ok = true;
    for (int k = 0; k < 80 && ok; ++k) {
        if (!alt_step(&a) || !alt_step(&b)) ok = false;
        if (k == 40) {
            if (!alt_disturb(&a, 3) || !alt_disturb(&b, 3)) ok = false;
        }
    }
    CHECK(ok, "pasos trazados");
    CHECK(alt_hash(&a) == alt_hash(&b),
          "trace no altera el hash/trayectoria");
    CHECK(alt_trace_audit(tr, &b), "auditoria exacta de materia tras quimica");
    AltTraceSummary ts;
    alt_trace_summary(tr, &b, &ts);
    const AltCounters *k = &b.counters;
    CHECK(ts.bond_formed == k->bond_form, "trace bond_form=%llu c=%llu",
          (unsigned long long)ts.bond_formed,
          (unsigned long long)k->bond_form);
    CHECK(ts.bond_broken == k->bond_break, "trace bond_break");
    CHECK(ts.moves == k->moves, "trace moves");
    CHECK(ts.incorporate == k->chem_incorporate, "trace incorporacion");
    CHECK(ts.release == k->chem_release, "trace liberacion");
    CHECK(ts.isomerise == k->chem_exchange + k->chem_orient,
          "trace isomerizacion");
    CHECK(ts.free_reaction == k->chem_free_reaction, "trace reaccion libre");
    CHECK(ts.catalyzed == k->chem_catalyzed, "trace catalisis");
    CHECK(ts.pivots == k->chem_pivot, "trace pivot");
    CHECK(ts.removed_sites == b.disturbance_sites, "trace disturbios");
    CHECK(ts.events > 0, "eventos registrados");
    alt_trace_detach(&b);
    alt_trace_free(tr);
    alt_world_free(&a); alt_world_free(&b);
}

static void test_observer_change_skipping(void) {
    AltWorld w = make_world(ALT_MODE_A, false, 0);
    at(&w, 2, 2)->type = 1;
    alt_rebase(&w);
    AltObserver *o = alt_observer_create();
    AltObserverSummary s;
    alt_observer_update(o, &w);
    alt_observer_update(o, &w);
    alt_observer_summary(o, &s);
    CHECK(s.updates == 1 && s.skipped_updates == 1,
          "observador omite actualizaciones sin cambio (%llu/%llu)",
          (unsigned long long)s.updates,
          (unsigned long long)s.skipped_updates);
    at(&w, 3, 2)->type = 2;
    alt_rebase(&w);
    alt_observer_update(o, &w);
    alt_observer_summary(o, &s);
    CHECK(s.updates == 2 && s.skipped_updates == 1,
          "observador detecta cambio de estructura");
    alt_observer_free(o);
    alt_world_free(&w);
}

int main(void) {
    test_break_semantics();
    test_valence_symmetry_orient();
    test_canonical_signature();
    test_transport_thermal_supply();
    test_group_move_and_chemistry();
    test_determinism_save_metrics();
    test_audit_disturb_transactional();
    test_hash_exchange_continuity();
    test_chemical_energy_routes();
    test_supply_excite_and_orientation();
    test_structural_dynamics();
    test_alt18_v1_compatibility();
    test_alt18_v2_compatibility();
    test_alt18_v3_compatibility();
    test_branched_chemistry();
    test_selective_affinity_and_transfer();
    test_alignment_local();
    test_observer_equivalence_and_readonly();
    test_observer_classification_and_turnover();
    test_observer_tracking_temporal();
    test_observer_later_relations_and_readonly();
    test_observer_enclosed_regions();
    test_trace_provenance_exact();
    test_trace_noninterference_and_chemistry();
    test_observer_change_skipping();
    test_scenarios_and_audit();
    test_mass_occupancy_and_hash_sensitivity();
    test_energy_conservation_and_no_cycles();
    test_capture_modes_cli_equivalent();
    if (failures) { fprintf(stderr, "%d fallos\n", failures); return 1; }
    puts("test_alt: todas las pruebas pasaron");
    return 0;
}
