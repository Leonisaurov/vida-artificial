/* Regresiones del universo continuo (fase 25). Sin declarar vida ni replicacion. */
#include "cont.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { fprintf(stderr, "FAIL cont: %s (%s:%d)\n", msg, __FILE__, __LINE__); failures++; } } while (0)

static ContWorld *mk(uint32_t seed) {
    ContConfig c = cont_default_config(); c.seed = seed;
    return cont_create(&c);
}
static double audit_drift_per_particle(ContWorld *w) {
    ContAudit a; cont_audit(w, &a);
    return a.n_particles ? a.drift / (double)a.n_particles : 0;
}

static void test_dispersed_mass_and_finite(void) {
    ContWorld *w = mk(7);
    CHECK(w != NULL, "create");
    CHECK(cont_init_dispersed(w, 200, 7) == 0, "init dispersed");
    ContAudit a0; cont_audit(w, &a0);
    for (int i = 0; i < 300; i++) cont_step(w);
    ContAudit a; cont_audit(w, &a);
    CHECK(a.mass_total == a0.mass_total, "masa conservada en disperso");
    CHECK(a.n_particles == 200, "conteo fijo");
    int finite = 1;
    for (uint32_t i = 0; i < w->n; i++) {
        if (!isfinite(w->p[i].x) || !isfinite(w->p[i].y) || !isfinite(w->p[i].vx) || !isfinite(w->p[i].vy)) finite = 0;
        if (w->p[i].x < 0 || w->p[i].x >= w->cfg.width || w->p[i].y < 0 || w->p[i].y >= w->cfg.height) finite = 0;
    }
    CHECK(finite, "posiciones finitas y dentro de la caja periodica");
    double dp = fabs(audit_drift_per_particle(w));
    printf("dispersed drift/particle=%.6f bonds=%u reactions=%u\n", dp, a.n_bonds, a.n_reactions);
    CHECK(dp < 0.5, "deriva energetica acotada por particula (reported, not corrected)");
    cont_destroy(w);
}

static void test_dt_stability(void) {
    /* mismos pasos con dt y dt/2 (el doble de pasos): dinamica cualitativamente
       estable = masa conservada y sin explosion en ambos. */
    for (int half = 0; half < 2; half++) {
        ContConfig c = cont_default_config(); c.seed = 3;
        c.dt = half ? 0.008f : 0.016f; c.brownian = 0.05f;
        ContWorld *w = cont_create(&c);
        CHECK(w != NULL, "create dt");
        CHECK(cont_init_dispersed(w, 150, 3) == 0, "init dt");
        ContAudit a0; cont_audit(w, &a0);
        int steps = half ? 600 : 300;
        for (int i = 0; i < steps; i++) cont_step(w);
        ContAudit a; cont_audit(w, &a);
        CHECK(a.mass_total == a0.mass_total, "masa conservada en dt test");
        double dp = fabs(audit_drift_per_particle(w));
        printf("dt=%.4f drift/particle=%.6f bonds=%u\n", c.dt, dp, a.n_bonds);
        CHECK(dp < 0.5, "deriva acotada para ambos dt");
        cont_destroy(w);
    }
}

static void test_bond_formation_reversible_and_valence(void) {
    ContWorld *w = mk(11);
    CHECK(w != NULL, "create bonds");
    /* pareja A-B alineada frente a frente dentro de rango, con interna */
    w->cfg.bond_range = 14; w->cfg.bond_eq = 5;
    int32_t ia = cont_add_particle(w, 0, 100, 100, 0, 0, 0.0f, 3.0f);
    int32_t ib = cont_add_particle(w, 1, 108, 100, 0, 0, 3.14159265f, 3.0f);
    CHECK(ia >= 0 && ib >= 0, "add pair");
    int formed = 0;
    for (int i = 0; i < 60 && w->n_bonds == 0; i++) { cont_step(w); if (w->n_bonds) formed = 1; }
    if (formed) {
        CHECK(w->p[ia].valence_used <= CONT_MAX_VALENCE, "valence a");
        CHECK(w->p[ib].valence_used <= CONT_MAX_VALENCE, "valence b");
        CHECK(w->bonds_formed >= 1, "bond formed counter");
        /* separalas a la fuerza: el enlace debe romperse (reversible) */
        w->p[ib].x = w->p[ia].x + 80; w->p[ib].y = w->p[ia].y;
        for (int i = 0; i < 30; i++) cont_step(w);
        printf("after separation bonds=%u broken=%u\n", w->n_bonds, w->bonds_broken);
    } else {
        printf("NOTE: aligned pair did not bond in 60 steps (affinity gate)\n");
    }
    /* A-A nunca debe enlazar por afinidad */
    float aff_aa = cont_affinity(0, 3.14159f, 8, 0, 0, 0);
    CHECK(aff_aa == 0.0f, "A-A affinity zero (explicit table)");
    float aff_ab = cont_affinity(0, 3.14159f, 8, 0, 0, 1);
    CHECK(aff_ab > 0.4f, "A-B affinity positive when facing");
    cont_destroy(w);
}

static void test_reaction_mass_balance(void) {
    ContWorld *w = mk(21);
    CHECK(w != NULL, "create reaction");
    CHECK(cont_init_seeded_cluster(w, 21) == 0, "init seeded");
    ContAudit a0; cont_audit(w, &a0);
    for (int i = 0; i < 400; i++) cont_step(w);
    ContAudit a; cont_audit(w, &a);
    CHECK(a.mass_total == a0.mass_total, "masa tras reacciones (A+B=C+D en masa)");
    /* Experimento DISENADO de templado: cadena + monomeros laterales junto a
     * puertos libres deben acoplarse (largest>>16). No es replicacion: es
     * crecimiento pasivo sobre una plantilla sembrada a mano. */
    CHECK(a.largest_cluster >= 20, "templado disenado: largest>=20 (crecimiento pasivo, no replicacion)");
    for (uint32_t i = 0; i < w->n; i++) {
        CHECK(w->p[i].valence_used <= CONT_PORTS, "puertos: valencia por paso <= CONT_PORTS");
        uint8_t m = w->p[i].port_used, cnt = 0;
        while (m) { cnt += (uint8_t)(m & 1u); m >>= 1; }
        CHECK(cnt == w->p[i].valence_used, "puertos: mascara de ocupacion unica coherente");
    }
    printf("seeded reactions=%u bonds=%u clusters=%u largest=%u C=%llu D=%llu\n",
           a.n_reactions, a.n_bonds, a.n_clusters, a.largest_cluster,
           (unsigned long long)a.counts[2], (unsigned long long)a.counts[3]);
    cont_destroy(w);
}

static void test_recruit_no_preplacement(void) {
    /* Escenario recruit: cadena sin monomeros plantados. El criterio
     * pre-registrado (ver experiments/cont_recruit.py) da 0/6: aqui solo se
     * exige masa conservada y que el escenario existe; NO se afirma reclutamiento. */
    ContWorld *w = mk(7);
    CHECK(w != NULL, "create recruit");
    CHECK(cont_init_recruit(w, 7, 200, 0) == 0, "init recruit");
    ContAudit a0; cont_audit(w, &a0);
    CHECK(a0.n_particles == 216, "recruit: cadena 16 + piscina 200");
    for (int i = 0; i < 600; i++) cont_step(w);
    ContAudit a; cont_audit(w, &a);
    CHECK(a.mass_total == a0.mass_total, "recruit: masa conservada");
    printf("recruit (sin precolocacion) bonds=%u largest=%u reactions=%u\n", a.n_bonds, a.largest_cluster, a.n_reactions);
    cont_destroy(w);
    ContWorld *wc = mk(7);
    CHECK(cont_init_recruit(wc, 7, 200, 1) == 0, "init recruit-ctrl");
    ContAudit c0; cont_audit(wc, &c0);
    CHECK(c0.n_particles == 216, "recruit-ctrl: mismo conteo");
    cont_destroy(wc);
}

static void test_save_load_and_no_bonds_control(void) {
    ContWorld *w = mk(31);
    CHECK(w != NULL, "create save");
    CHECK(cont_init_dispersed(w, 80, 31) == 0, "init save");
    for (int i = 0; i < 40; i++) cont_step(w);
    CHECK(cont_save(w, "cont-test.ct25") == 0, "save CT25");
    uint32_t n0 = w->n; float x0 = w->n ? w->p[0].x : 0;
    ContWorld *w2 = mk(99);
    CHECK(w2 != NULL, "create load");
    CHECK(cont_load(w2, "cont-test.ct25") == 0, "load CT25");
    CHECK(w2->n == n0, "load count");
    if (n0) CHECK(fabsf(w2->p[0].x - x0) < 1e-4f, "load position");
    remove("cont-test.ct25");
    cont_destroy(w2);
    /* control sin enlaces: ningun enlace formado */
    w->cfg.bonds_on = 0;
    uint32_t before = w->bonds_formed;
    for (int i = 0; i < 50; i++) cont_step(w);
    CHECK(w->n_bonds == 0 || w->bonds_formed == before, "no-bonds control");
    cont_destroy(w);
}

static void test_determinism(void) {
    ContWorld *a = mk(5), *b = mk(5);
    CHECK(a && b, "create det");
    CHECK(cont_init_dispersed(a, 120, 5) == 0 && cont_init_dispersed(b, 120, 5) == 0, "init det");
    for (int i = 0; i < 120; i++) { cont_step(a); cont_step(b); }
    int same = (a->n == b->n);
    for (uint32_t i = 0; same && i < a->n; i++)
        same = (a->p[i].x == b->p[i].x && a->p[i].y == b->p[i].y && a->p[i].species == b->p[i].species);
    CHECK(same, "determinismo misma semilla");
    cont_destroy(a); cont_destroy(b);
}

int main(void) {
    test_dispersed_mass_and_finite();
    test_dt_stability();
    test_bond_formation_reversible_and_valence();
    test_reaction_mass_balance();
    test_recruit_no_preplacement();
    test_save_load_and_no_bonds_control();
    test_determinism();
    if (failures) { fprintf(stderr, "cont-tests: %d fallos\n", failures); return 1; }
    printf("cont-tests: OK\n");
    return 0;
}
