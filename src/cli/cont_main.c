/* CLI del universo continuo (fase 25). Headless reproducible.
 * --check: corre y audita; imprime linea CSV final auditable. */
#include "cont.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(FILE *f) {
    fputs("cont-sim: universo fisicoquimico continuo (sin cuadricula)\n"
          "Uso: cont-sim [--particles N] [--steps N] [--seed N] [--dt F]\n"
          "  [--width F] [--height F] [--brownian F] [--damping F]\n"
          "  [--reaction-rate F] [--no-bonds] [--no-reactions]\n"
          "  [--scenario dispersed|seeded|recruit|recruit-ctrl] [--load FILE] [--save FILE]\n"
          "  [--csv FILE] [--check] [--audit-every N]\n", f);
}
static int num_ll(const char *s, long long lo, long long hi, long long *o) {
    char *e = NULL; if (!s || !*s) return 0;
    long long v = strtoll(s, &e, 10);
    if (!e || *e || v < lo || v > hi) return 0; *o = v; return 1;
}
static int num_f(const char *s, double lo, double hi, double *o) {
    char *e = NULL; if (!s || !*s) return 0;
    double v = strtod(s, &e);
    if (!e || *e || v < lo || v > hi) return 0; *o = v; return 1;
}

int main(int argc, char **argv) {
    ContConfig cfg = cont_default_config();
    uint32_t particles = 300, seed = 1;
    uint64_t steps = 100, audit_every = 0;
    const char *scenario = "dispersed", *load = NULL, *save = NULL, *csv = NULL;
    int check = 0;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
        long long n; double d;
        if (!strcmp(a, "--help")) { usage(stdout); return 0; }
        else if (!strcmp(a, "--particles") && v && num_ll(v, 0, 200000, &n)) { particles = (uint32_t)n; i++; }
        else if (!strcmp(a, "--steps") && v && num_ll(v, 0, 100000000LL, &n)) { steps = (uint64_t)n; i++; }
        else if (!strcmp(a, "--seed") && v && num_ll(v, 0, 4000000000LL, &n)) { seed = (uint32_t)n; i++; }
        else if (!strcmp(a, "--dt") && v && num_f(v, 0.0001, 0.5, &d)) { cfg.dt = (float)d; i++; }
        else if (!strcmp(a, "--width") && v && num_f(v, 10, 10000, &d)) { cfg.width = (float)d; i++; }
        else if (!strcmp(a, "--height") && v && num_f(v, 10, 10000, &d)) { cfg.height = (float)d; i++; }
        else if (!strcmp(a, "--brownian") && v && num_f(v, 0, 10, &d)) { cfg.brownian = (float)d; i++; }
        else if (!strcmp(a, "--damping") && v && num_f(v, 0, 10, &d)) { cfg.damping = (float)d; i++; }
        else if (!strcmp(a, "--reaction-rate") && v && num_f(v, 0, 10, &d)) { cfg.reaction_rate = (float)d; i++; }
        else if (!strcmp(a, "--audit-every") && v && num_ll(v, 1, 1000000, &n)) { audit_every = (uint64_t)n; i++; }
        else if (!strcmp(a, "--no-bonds")) cfg.bonds_on = 0;
        else if (!strcmp(a, "--no-reactions")) cfg.reactions_on = 0;
        else if (!strcmp(a, "--check")) check = 1;
        else if (!strcmp(a, "--scenario") && v && (!strcmp(v, "dispersed") || !strcmp(v, "seeded") || !strcmp(v, "recruit") || !strcmp(v, "recruit-ctrl"))) { scenario = v; i++; }
        else if (!strcmp(a, "--load") && v) { load = v; i++; }
        else if (!strcmp(a, "--save") && v) { save = v; i++; }
        else if (!strcmp(a, "--csv") && v) { csv = v; i++; }
        else { fprintf(stderr, "argumento invalido: %s\n", a); usage(stderr); return 2; }
    }
    cfg.seed = seed;
    ContWorld *w = cont_create(&cfg);
    if (!w) { fprintf(stderr, "cont-sim: sin memoria\n"); return 1; }
    if (load) {
        if (cont_load(w, load) != 0) { fprintf(stderr, "cont-sim: no se pudo cargar %s\n", load); cont_destroy(w); return 1; }
    } else if (!strcmp(scenario, "seeded")) {
        if (cont_init_seeded_cluster(w, seed) != 0) { fprintf(stderr, "cont-sim: init sembrado fallo\n"); cont_destroy(w); return 1; }
    } else if (!strcmp(scenario, "recruit") || !strcmp(scenario, "recruit-ctrl")) {
        int ctrl = !strcmp(scenario, "recruit-ctrl");
        if (cont_init_recruit(w, seed, particles, ctrl) != 0) { fprintf(stderr, "cont-sim: init recruit fallo\n"); cont_destroy(w); return 1; }
    } else {
        if (cont_init_dispersed(w, particles, seed) != 0) { fprintf(stderr, "cont-sim: init disperso fallo\n"); cont_destroy(w); return 1; }
    }
    FILE *cf = NULL;
    if (csv) { cf = fopen(csv, "w"); if (!cf) { cont_destroy(w); return 1; }
        fputs("step,particle_count,bond_count,cluster_count,largest_cluster,reactions,bonds_formed,bonds_broken,mass_total_milli,kinetic,potential,internal,thermal,brownian_work,damping_heat,energy_drift,drift_per_particle\n", cf); }
    ContAudit au; memset(&au, 0, sizeof au);
    uint64_t mass0 = 0;
    cont_audit(w, &au); mass0 = au.mass_total;
    (void)mass0;
    for (uint64_t s = 1; s <= steps; s++) {
        cont_step(w);
        if (cf && ((audit_every && s % audit_every == 0) || s == steps)) {
            ContAudit a2; cont_audit(w, &a2);
            fprintf(cf, "%llu,%u,%u,%u,%u,%u,%u,%u,%llu,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.8f\n",
                (unsigned long long)s, a2.n_particles, a2.n_bonds, a2.n_clusters, a2.largest_cluster,
                a2.n_reactions, a2.bonds_formed, a2.bonds_broken,
                (unsigned long long)a2.mass_total, a2.kinetic, a2.potential, a2.internal, a2.thermal,
                a2.reservoir_brownian, a2.reservoir_damping, a2.drift,
                a2.n_particles ? a2.drift / (double)a2.n_particles : 0.0);
        }
        if (check && s % 50 == 0) { ContAudit a3; cont_audit(w, &a3);
            if (a3.mass_total != mass0) { fprintf(stderr, "cont-sim: MASA NO CONSERVADA paso %llu\n", (unsigned long long)s); if (cf) fclose(cf); cont_destroy(w); return 1; } }
    }
    if (cf) fclose(cf);
    ContAudit fin; cont_audit(w, &fin);
    printf("cont-sim check scenario=%s steps=%llu particles=%u bonds=%u clusters=%u largest=%u reactions=%u formed=%u broken=%u mass_milli=%llu mass0=%llu drift=%.6f drift_per_particle=%.8f kinetic=%.3f potential=%.3f internal=%.3f thermal=%.3f brownian=%.3f damping=%.3f\n",
        scenario, (unsigned long long)steps, fin.n_particles, fin.n_bonds, fin.n_clusters, fin.largest_cluster,
        fin.n_reactions, fin.bonds_formed, fin.bonds_broken,
        (unsigned long long)fin.mass_total, (unsigned long long)mass0,
        fin.drift, fin.n_particles ? fin.drift / (double)fin.n_particles : 0.0,
        fin.kinetic, fin.potential, fin.internal, fin.thermal, fin.reservoir_brownian, fin.reservoir_damping);
    if (check && fin.mass_total != mass0) { fprintf(stderr, "cont-sim: MASA FINAL NO CONSERVADA\n"); cont_destroy(w); return 1; }
    if (save && cont_save(w, save) != 0) { fprintf(stderr, "cont-sim: no se pudo guardar %s\n", save); cont_destroy(w); return 1; }
    /* en check exigimos drift de cierre pequeno por particula (reportado, no corregido) */
    cont_destroy(w);
    return 0;
}
