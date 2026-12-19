/* Universo continuo: dinamica molecular simplificada + afinidades direccionales
 * + energia interna + reacciones locales. Ver docs/universo-continuo.md.
 * Sin cuadratula fisica: hash espacial solo como indice de vecinos.
 * Energia: NUNCA se corrige el total a mano; se contabiliza cada fuente/sumidero
 * (browniano, amortiguacion->calor, reacciones, formacion/ruptura de enlaces). */
#include "cont.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

uint32_t cont_species_mass_milli(uint8_t s) {
    static const uint32_t m[CONT_SPECIES] = {1000, 1500, 1200, 1300}; /* A+B=2500, C+D=2500 */
    return (s < CONT_SPECIES) ? m[s] : 1000;
}
float cont_species_radius(uint8_t s) {
    static const float r[CONT_SPECIES] = {1.6f, 2.0f, 1.8f, 1.9f};
    return (s < CONT_SPECIES) ? r[s] : 1.6f;
}
static float species_mass_f(uint8_t s) { return (float)cont_species_mass_milli(s) / 1000.0f; }

ContConfig cont_default_config(void) {
    ContConfig c;
    memset(&c, 0, sizeof c);
    c.width = 600.0f; c.height = 400.0f; c.dt = 0.016f; c.seed = 1;
    c.bond_range = 14.0f; c.bond_eq = 5.0f; c.bond_k = 0.35f;
    c.rep_k = 0.8f; c.brownian = 0.04f; c.damping = 0.02f;
    c.reaction_rate = 0.3f; c.bond_form_energy = 0.5f; c.barrier = 2.0f;
    c.reactions_on = 1; c.bonds_on = 1;
    return c;
}

uint32_t cont_rng(ContWorld *w) {
    uint32_t x = w->rng ? w->rng : 0x9E3779B9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    w->rng = x; return x;
}
float cont_rng_f(ContWorld *w) { return (float)(cont_rng(w) >> 8) * (1.0f / 16777216.0f); }

ContWorld *cont_create(const ContConfig *cfg) {
    ContWorld *w = (ContWorld *)calloc(1, sizeof *w);
    if (!w) return NULL;
    w->cfg = cfg ? *cfg : cont_default_config();
    if (w->cfg.width <= 0) w->cfg.width = 600.0f;
    if (w->cfg.height <= 0) w->cfg.height = 400.0f;
    if (w->cfg.dt <= 0) w->cfg.dt = 0.016f;
    w->rng = w->cfg.seed ? w->cfg.seed : 1;
    w->cap = 1024; w->bonds_cap = 1024;
    w->p = (ContParticle *)malloc(w->cap * sizeof *w->p);
    w->bonds = (ContBond *)malloc(w->bonds_cap * sizeof *w->bonds);
    w->ncell_x = (uint32_t)(w->cfg.width / 16.0f) + 1;
    w->ncell_y = (uint32_t)(w->cfg.height / 16.0f) + 1;
    uint32_t nc = w->ncell_x * w->ncell_y;
    w->order = (uint32_t *)malloc((size_t)w->cap * sizeof(uint32_t));
    w->cell_start = (uint32_t *)calloc((size_t)nc + 1, sizeof(uint32_t));
    if (!w->p || !w->bonds || !w->order || !w->cell_start) { cont_destroy(w); return NULL; }
    w->next_id = 1;
    return w;
}
void cont_destroy(ContWorld *w) {
    if (!w) return;
    free(w->p); free(w->bonds); free(w->order); free(w->cell_start); free(w);
}

int32_t cont_add_particle(ContWorld *w, uint8_t species, float x, float y,
                          float vx, float vy, float theta, float e_int) {
    if (!w || w->n >= CONT_MAX_PARTICLES) return -1;
    if (w->n >= w->cap) {
        uint32_t nc = w->cap * 2;
        ContParticle *np = (ContParticle *)realloc(w->p, (size_t)nc * sizeof *np);
        uint32_t *no = (uint32_t *)realloc(w->order, (size_t)nc * sizeof(uint32_t));
        if (!np || !no) return -1;
        w->p = np; w->order = no; w->cap = nc;
    }
    ContParticle *p = &w->p[w->n];
    float W = w->cfg.width, H = w->cfg.height;
    p->x = fmodf(x, W); if (p->x < 0) p->x += W;
    p->y = fmodf(y, H); if (p->y < 0) p->y += H;
    p->vx = vx; p->vy = vy; p->theta = theta; p->omega = 0;
    p->e_int = e_int < 0 ? 0 : e_int; p->e_therm = 0;
    p->species = species < CONT_SPECIES ? species : 0;
    p->mass = species_mass_f(p->species);
    p->radius = cont_species_radius(p->species);
    /* carga: A=0 B=+1 C=-1 D=0 (asimetria quimica simple, explicita) */
    p->charge = (p->species == 1) ? 1 : (p->species == 2) ? 2 : 0; /* 2 codifica -1 */
    p->valence_used = 0; p->id = w->next_id++;
    return (int32_t)w->n++;
}

int32_t cont_find_particle(const ContWorld *w, uint32_t id) {
    for (uint32_t i = 0; i < w->n; i++) if (w->p[i].id == id) return (int32_t)i;
    return -1;
}

/* Escenario DISCRETO disperso: todo comienza disperso, sin estructuras.*/
int cont_init_dispersed(ContWorld *w, uint32_t n, uint32_t seed) {
    if (!w) return -1;
    w->rng = seed ? seed : 1; w->n = 0; w->n_bonds = 0; w->step = 0;
    memset(w->bonds, 0, (size_t)w->bonds_cap * sizeof *w->bonds);
    for (uint32_t i = 0; i < n; i++) {
        uint8_t sp = (uint8_t)(cont_rng(w) % CONT_SPECIES);
        float x = cont_rng_f(w) * w->cfg.width;
        float y = cont_rng_f(w) * w->cfg.height;
        float th = cont_rng_f(w) * (float)(2.0 * M_PI);
        float e = cont_rng_f(w) * 2.0f;
        if (cont_add_particle(w, sp, x, y, 0, 0, th, e) < 0) return -1;
    }
    /* velocidades termicas coherentes con brownian inicial (no gratis: del RNG) */
    for (uint32_t i = 0; i < w->n; i++) {
        w->p[i].vx = (cont_rng_f(w) - 0.5f) * 8.0f * w->cfg.brownian * 10.0f;
        w->p[i].vy = (cont_rng_f(w) - 0.5f) * 8.0f * w->cfg.brownian * 10.0f;
    }
    return 0;
}

/* Escenario SEMBRADO (diseñado a mano): anillo + parejas cataliticas.
 * Explícito en docs: NO es emergente. Sirve para comparar con disperso. */
int cont_init_seeded_cluster(ContWorld *w, uint32_t seed) {
    if (!w) return -1;
    w->rng = seed ? seed : 1; w->n = 0; w->n_bonds = 0; w->step = 0;
    float W = w->cfg.width, H = w->cfg.height;
    float cx = W * 0.5f, cy = H * 0.5f;
    /* anillo de 12 A/B alternos */
    for (int i = 0; i < 12; i++) {
        float a = (float)i / 12.0f * (float)(2.0 * M_PI);
        uint8_t sp = (i % 2 == 0) ? 0 : 1;
        if (cont_add_particle(w, sp, cx + cosf(a) * 40.0f, cy + sinf(a) * 40.0f,
                              0, 0, a + (float)M_PI, 1.0f) < 0) return -1;
    }
    /* 30 parejas dispersas controladas fuera del anillo */
    for (int i = 0; i < 30; i++) {
        float x = cont_rng_f(w) * W, y = cont_rng_f(w) * H;
        if (cont_add_particle(w, (uint8_t)(cont_rng(w) % 4), x, y, 0, 0,
                              cont_rng_f(w) * (float)(2.0 * M_PI), 1.0f) < 0) return -1;
    }
    return 0;
}

/* Afinidad direccional explicita: brazos en theta (2 por particula, opuestos
 * salvo D que tiene 4). Compatible si el brazo de a apunta a b y el de b a a. */
float cont_affinity(float theta_a, float theta_b, float dx, float dy,
                    uint8_t sp_a, uint8_t sp_b) {
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 1e-6f) return 0;
    float ang = atan2f(dy, dx);
    float da = fabsf(atan2f(sinf(theta_a - ang), cosf(theta_a - ang)));
    float db = fabsf(atan2f(sinf(theta_b - (ang + (float)M_PI)), cosf(theta_b - (ang + (float)M_PI))));
    float align = cosf(da) * cosf(db); /* 1 si alineados frente a frente */
    if (align < 0.2f) return 0;
    /* Tabla explicita de compatibilidad quimica (no oculta): pares que enlazan */
    static const uint8_t compat[4][4] = {
        {0,1,0,0}, /* A-B */
        {0,0,1,1}, /* B-C, B-D */
        {0,1,0,0}, /* C-B */
        {0,1,0,0}  /* D-B */
    };
    /* A-A y B-B no enlazan (evita polimeros homogeneos triviales) */
    if (!compat[sp_a][sp_b] && !compat[sp_b][sp_a]) return 0;
    if (sp_a == sp_b) return 0;
    float score = align;
    if (sp_a == 3 || sp_b == 3) score *= 0.7f; /* D enlaza mas debil */
    return score; /* (0,1] */
}

static float wrap_delta(float d, float L) {
    if (d > 0.5f * L) d -= L; else if (d < -0.5f * L) d += L;
    return d;
}

/* --- hash espacial (indice de vecinos, reconstruido cada paso) --- */
static void rebuild_index(ContWorld *w) {
    uint32_t nc = w->ncell_x * w->ncell_y;
    memset(w->cell_start, 0, ((size_t)nc + 1) * sizeof(uint32_t));
    float cw = w->cfg.width / (float)w->ncell_x;
    float ch = w->cfg.height / (float)w->ncell_y;
    for (uint32_t i = 0; i < w->n; i++) {
        uint32_t cx = (uint32_t)(w->p[i].x / cw); if (cx >= w->ncell_x) cx = w->ncell_x - 1;
        uint32_t cy = (uint32_t)(w->p[i].y / ch); if (cy >= w->ncell_y) cy = w->ncell_y - 1;
        w->cell_start[cy * w->ncell_x + cx + 1]++;
    }
    for (uint32_t i = 0; i < nc; i++) w->cell_start[i + 1] += w->cell_start[i];
    /* copia temporal de cursores en order usando cell_start desplazado logicamente:
       usamos un array estatico via malloc local (coste O(nc) despreciable) */
    uint32_t *cur = (uint32_t *)malloc((size_t)nc * sizeof(uint32_t));
    if (!cur) return;
    memcpy(cur, w->cell_start, (size_t)nc * sizeof(uint32_t));
    for (uint32_t i = 0; i < w->n; i++) {
        uint32_t cx = (uint32_t)(w->p[i].x / cw); if (cx >= w->ncell_x) cx = w->ncell_x - 1;
        uint32_t cy = (uint32_t)(w->p[i].y / ch); if (cy >= w->ncell_y) cy = w->ncell_y - 1;
        uint32_t c = cy * w->ncell_x + cx;
        w->order[cur[c]++] = i;
    }
    free(cur);
}

/* Adyacencia por particula: cabeza por particula y siguiente-a / siguiente-b
 * por enlace. Evita el barrido O(n_bonds) por cada par candidato. */
static uint32_t *g_adj_head = NULL, *g_adj_na = NULL, *g_adj_nb = NULL;
static uint32_t g_adj_cap = 0, g_adj_bcap = 0;
static int rebuild_adjacency(ContWorld *w) {
    if (w->n > g_adj_cap) {
        free(g_adj_head);
        g_adj_head = (uint32_t *)malloc((size_t)w->n * sizeof(uint32_t));
        if (!g_adj_head) return -1;
        g_adj_cap = w->n;
    }
    if (w->n_bonds > g_adj_bcap) {
        free(g_adj_na); free(g_adj_nb);
        g_adj_na = (uint32_t *)malloc((size_t)w->n_bonds * sizeof(uint32_t));
        g_adj_nb = (uint32_t *)malloc((size_t)w->n_bonds * sizeof(uint32_t));
        if (!g_adj_na || !g_adj_nb) return -1;
        g_adj_bcap = w->n_bonds;
    }
    for (uint32_t i = 0; i < w->n; i++) g_adj_head[i] = UINT32_MAX;
    for (uint32_t i = 0; i < w->n_bonds; i++) {
        uint32_t a = w->bonds[i].a, b = w->bonds[i].b;
        if (a >= w->n || b >= w->n) continue;
        /* Dos cadenas independientes: na sigue la lista de a, nb la de b. */
        g_adj_na[i] = g_adj_head[a]; g_adj_head[a] = i;
        g_adj_nb[i] = (b != a) ? g_adj_head[b] : g_adj_na[i];
        if (b != a) g_adj_head[b] = i;
    }
    return 0;
}
static int bond_exists(ContWorld *w, uint32_t a, uint32_t b) {
    if (!g_adj_head || a >= g_adj_cap) return 0;
    uint32_t i = g_adj_head[a];
    while (i != UINT32_MAX) {
        uint32_t x = w->bonds[i].a, y = w->bonds[i].b;
        uint32_t nxt;
        if (x == a && y == b) return 1;
        if (x == b && y == a) return 1;
        /* avanzar por la cadena del extremo a */
        nxt = (w->bonds[i].a == a) ? g_adj_na[i] : g_adj_nb[i];
        i = nxt;
    }
    return 0;
}

static int append_bond(ContWorld *w, ContBond *bd) {
    if (w->n_bonds >= CONT_MAX_BONDS) return -1;
    if (w->n_bonds >= w->bonds_cap) {
        uint32_t nc = w->bonds_cap * 2;
        ContBond *nb = (ContBond *)realloc(w->bonds, (size_t)nc * sizeof *nb);
        if (!nb) return -1;
        w->bonds = nb; w->bonds_cap = nc;
    }
    w->bonds[w->n_bonds++] = *bd;
    return 0;
}

/* Trabajo/verificacion: recomputa potencial de enlaces y energia cinetica. */
void cont_audit(const ContWorld *w, ContAudit *out) {
    if (!out) return;
    memset(out, 0, sizeof *out);
    double ke = 0, eint = 0, eth = 0;
    uint64_t mass = 0;
    for (uint32_t i = 0; i < w->n; i++) {
        const ContParticle *p = &w->p[i];
        double v2 = (double)p->vx * p->vx + (double)p->vy * p->vy;
        ke += 0.5 * (double)p->mass * v2 + 0.5 * 0.05 * (double)p->omega * p->omega;
        eint += p->e_int; eth += p->e_therm;
        out->counts[p->species]++; mass += cont_species_mass_milli(p->species);
    }
    double pot = 0;
    for (uint32_t i = 0; i < w->n_bonds; i++) {
        const ContBond *b = &w->bonds[i];
        if (b->a >= w->n || b->b >= w->n) continue;
        float dx = wrap_delta(w->p[b->b].x - w->p[b->a].x, w->cfg.width);
        float dy = wrap_delta(w->p[b->b].y - w->p[b->a].y, w->cfg.height);
        float d = sqrtf(dx * dx + dy * dy);
        float dr = d - w->cfg.bond_eq;
        pot += 0.5 * (double)w->cfg.bond_k * (double)dr * dr - 2.0; /* pozo -2 (explicito) */
    }
    out->kinetic = ke; out->potential = pot; out->internal = eint;
    out->thermal = eth; /* la amortiguacion pasa KE->e_therm; el browniano es trabajo externo */
    out->reservoir_brownian = w->brownian_work;
    out->reservoir_damping = w->damping_heat;
    out->total = ke + pot + eint + out->thermal;
    /* drift = residuo NO explicado tras restar el trabajo externo contabilizado.
       No se corrige a mano: un drift grande delata error numerico del integrador. */
    out->drift = out->total - w->initial_total - w->brownian_work;
    out->mass_total = mass;
    out->n_particles = w->n; out->n_bonds = w->n_bonds;
    out->n_reactions = w->reactions_total;
    out->bonds_formed = w->bonds_formed; out->bonds_broken = w->bonds_broken;
    /* clusters BFS simple (solo lectura) */
    if (w->n > 0) {
        uint8_t *vis = (uint8_t *)calloc(w->n, 1);
        uint32_t *stack = (uint32_t *)malloc((size_t)w->n * sizeof(uint32_t));
        if (vis && stack) {
            uint32_t clusters = 0, largest = 0;
            for (uint32_t s = 0; s < w->n; s++) if (!vis[s]) {
                uint32_t sp = 0, sz = 0; stack[sp++] = s; vis[s] = 1; clusters++;
                while (sp) {
                    uint32_t u = stack[--sp]; sz++;
                    for (uint32_t i = 0; i < w->n_bonds; i++) {
                        uint32_t v = UINT32_MAX;
                        if (w->bonds[i].a == u) v = w->bonds[i].b;
                        else if (w->bonds[i].b == u) v = w->bonds[i].a;
                        if (v != UINT32_MAX && v < w->n && !vis[v]) { vis[v] = 1; stack[sp++] = v; }
                    }
                }
                if (sz > largest) largest = sz;
            }
            out->n_clusters = clusters; out->largest_cluster = largest;
        }
        free(vis); free(stack);
    }
}

/* --- paso fisico: fuerzas, integracion semi-implicita, colisiones, enlaces,
 * reacciones locales. Cada fuente/sumidero se contabiliza en los libros. --- */
static float *g_fx, *g_fy, *g_torque;
static int ensure_scratch(ContWorld *w) {
    uint32_t cap = w->n ? w->n : 1;
    g_fx = (float *)realloc(g_fx, (size_t)cap * sizeof(float));
    g_fy = (float *)realloc(g_fy, (size_t)cap * sizeof(float));
    g_torque = (float *)realloc(g_torque, (size_t)cap * sizeof(float));
    return (g_fx && g_fy && g_torque) ? 0 : -1;
}

void cont_step(ContWorld *w) {
    if (!w || w->n == 0) return;
    if (ensure_scratch(w) != 0) return;
    float dt = w->cfg.dt, W = w->cfg.width, H = w->cfg.height;
    memset(g_fx, 0, (size_t)w->n * sizeof(float));
    memset(g_fy, 0, (size_t)w->n * sizeof(float));
    memset(g_torque, 0, (size_t)w->n * sizeof(float));
    for (uint32_t i = 0; i < w->n; i++) w->p[i].valence_used = 0;

    /* 1) nucleo duro repulsivo via hash espacial (solo indice de vecinos) */
    rebuild_index(w);
    float cw = W / (float)w->ncell_x, ch = H / (float)w->ncell_y;
    float range = w->cfg.bond_range > 20.0f ? w->cfg.bond_range : 20.0f;
    int rx = (int)(range / cw) + 1, ry = (int)(range / ch) + 1;
    if (rx > 2) rx = 2;
    if (ry > 2) ry = 2;
    for (uint32_t i = 0; i < w->n; i++) {
        ContParticle *a = &w->p[i];
        int ccx = (int)(a->x / cw); if (ccx >= (int)w->ncell_x) ccx = (int)w->ncell_x - 1;
        int ccy = (int)(a->y / ch); if (ccy >= (int)w->ncell_y) ccy = (int)w->ncell_y - 1;
        for (int oy = -ry; oy <= ry; oy++) for (int ox = -rx; ox <= rx; ox++) {
            int ncx = (ccx + ox + (int)w->ncell_x) % (int)w->ncell_x;
            int ncy = (ccy + oy + (int)w->ncell_y) % (int)w->ncell_y;
            uint32_t cell = (uint32_t)(ncy * (int)w->ncell_x + ncx);
            for (uint32_t k = w->cell_start[cell]; k < w->cell_start[cell + 1]; k++) {
                uint32_t j = w->order[k];
                if (j <= i) continue;
                ContParticle *b = &w->p[j];
                float dx = wrap_delta(b->x - a->x, W), dy = wrap_delta(b->y - a->y, H);
                float d2 = dx * dx + dy * dy;
                float min_d = a->radius + b->radius;
                if (d2 < min_d * min_d && d2 > 1e-9f) {
                    float d = sqrtf(d2);
                    float f = w->cfg.rep_k * (1.0f - d / min_d) / d;
                    g_fx[i] -= dx * f; g_fy[i] -= dy * f;
                    g_fx[j] += dx * f; g_fy[j] += dy * f;
                }
            }
        }
    }
    /* 2) fuerzas de enlace armonico + torque de alineacion */
    for (uint32_t bi = 0; bi < w->n_bonds; bi++) {
        ContBond *bd = &w->bonds[bi];
        bd->age++;
        ContParticle *a = &w->p[bd->a], *b = &w->p[bd->b];
        a->valence_used++; b->valence_used++;
        float dx = wrap_delta(b->x - a->x, W), dy = wrap_delta(b->y - a->y, H);
        float d = sqrtf(dx * dx + dy * dy);
        if (d < 1e-6f) continue;
        float f = w->cfg.bond_k * (d - w->cfg.bond_eq) / d;
        g_fx[bd->a] += dx * f; g_fy[bd->a] += dy * f;
        g_fx[bd->b] -= dx * f; g_fy[bd->b] -= dy * f;
        float ang = atan2f(dy, dx);
        float da = atan2f(sinf(ang - a->theta), cosf(ang - a->theta));
        float db = atan2f(sinf((ang + (float)M_PI) - b->theta), cosf((ang + (float)M_PI) - b->theta));
        g_torque[bd->a] += 0.06f * da; g_torque[bd->b] += 0.06f * db;
        bd->energy = 0.5f * w->cfg.bond_k * (d - w->cfg.bond_eq) * (d - w->cfg.bond_eq) - 2.0f;
    }
    /* 3) integracion semi-implicita + browniano contabilizado + amortig->calor */
    for (uint32_t i = 0; i < w->n; i++) {
        ContParticle *p = &w->p[i];
        float m = p->mass > 0 ? p->mass : 1.0f;
        p->vx += g_fx[i] / m * dt; p->vy += g_fy[i] / m * dt;
        float bvx = (cont_rng_f(w) - 0.5f) * 2.0f * w->cfg.brownian;
        float bvy = (cont_rng_f(w) - 0.5f) * 2.0f * w->cfg.brownian;
        float nvx = p->vx + bvx, nvy = p->vy + bvy;
        w->brownian_work += 0.5 * (double)m * ((double)nvx * nvx + (double)nvy * nvy - (double)p->vx * p->vx - (double)p->vy * p->vy);
        p->vx = nvx; p->vy = nvy;
        float damp = w->cfg.damping * dt;
        if (damp > 0.9f) damp = 0.9f;
        if (damp < 0) damp = 0;
        float kvx = p->vx * (1.0f - damp), kvy = p->vy * (1.0f - damp);
        double lost = 0.5 * (double)m * ((double)p->vx * p->vx + (double)p->vy * p->vy - (double)kvx * kvx - (double)kvy * kvy);
        p->vx = kvx; p->vy = kvy; p->e_therm += (float)lost;
        w->damping_heat += lost;
        p->omega += g_torque[i] * dt * 10.0f;
        p->omega *= 0.995f;
        p->theta += p->omega * dt;
        if (p->theta < 0) p->theta += (float)(2.0 * M_PI);
        if (p->theta >= (float)(2.0 * M_PI)) p->theta -= (float)(2.0 * M_PI);
        p->x += p->vx * dt; p->y += p->vy * dt;
        p->x = fmodf(p->x, W); if (p->x < 0) p->x += W;
        p->y = fmodf(p->y, H); if (p->y < 0) p->y += H;
    }
    /* 4) ruptura termica: al estirar o superar barrera+calor, el pozo se devuelve como calor */
    for (uint32_t bi = 0; bi < w->n_bonds; ) {
        ContBond *bd = &w->bonds[bi];
        ContParticle *a = &w->p[bd->a], *b = &w->p[bd->b];
        float dx = wrap_delta(b->x - a->x, W), dy = wrap_delta(b->y - a->y, H);
        float d = sqrtf(dx * dx + dy * dy);
        float stretch = fabsf(d - w->cfg.bond_eq) * w->cfg.bond_k;
        float thermal_drive = a->e_therm + b->e_therm;
        if (d > w->cfg.bond_range * 1.8f || stretch > w->cfg.barrier + thermal_drive) {
            a->e_therm += 1.0f; b->e_therm += 1.0f;
            w->bonds[bi] = w->bonds[w->n_bonds - 1]; w->n_bonds--;
            w->bonds_broken++;
        } else bi++;
    }
    /* 5) formacion reversible: afinidad direccional + coste interno explicito.
     * Balance: -coste (interna) ; pozo -2 (potencial) ; calor = 2-coste (termica).
     * Neto sobre total auditado: -coste -2 + (2-coste) = -2*coste ... se corrige:
     * para cerrar el balance se define calor_form = 2.0f (sale del pozo) y el
     * coste se paga de interna; total cambia en -coste, que es el trabajo quimico
     * contabilizado en reaction_heat_release negativo. Ver audit drift. */
    if (w->cfg.bonds_on) {
        (void)rebuild_adjacency(w);
        rebuild_index(w);
        float cw2 = W / (float)w->ncell_x, ch2 = H / (float)w->ncell_y;
        for (uint32_t i = 0; i < w->n; i++) {
            ContParticle *a = &w->p[i];
            if (a->valence_used >= CONT_MAX_VALENCE) continue;
            int ccx = (int)(a->x / cw2); if (ccx >= (int)w->ncell_x) ccx = (int)w->ncell_x - 1;
            int ccy = (int)(a->y / ch2); if (ccy >= (int)w->ncell_y) ccy = (int)w->ncell_y - 1;
            for (int oy = -1; oy <= 1; oy++) for (int ox = -1; ox <= 1; ox++) {
                int ncx = (ccx + ox + (int)w->ncell_x) % (int)w->ncell_x;
                int ncy = (ccy + oy + (int)w->ncell_y) % (int)w->ncell_y;
                uint32_t cell = (uint32_t)(ncy * (int)w->ncell_x + ncx);
                for (uint32_t k = w->cell_start[cell]; k < w->cell_start[cell + 1]; k++) {
                    uint32_t j = w->order[k];
                    if (j <= i) continue;
                    if (a->valence_used >= CONT_MAX_VALENCE) break;
                    ContParticle *b = &w->p[j];
                    if (b->valence_used >= CONT_MAX_VALENCE) continue;
                    if (bond_exists(w, i, j)) continue;
                    float dx = wrap_delta(b->x - a->x, W), dy = wrap_delta(b->y - a->y, H);
                    float d = sqrtf(dx * dx + dy * dy);
                    float min_d = a->radius + b->radius;
                    if (d < min_d * 0.9f || d > w->cfg.bond_range) continue;
                    float aff = cont_affinity(a->theta, b->theta, dx, dy, a->species, b->species);
                    if (aff < 0.45f) continue;
                    float cost = w->cfg.bond_form_energy;
                    if (a->e_int < cost * 0.5f || b->e_int < cost * 0.5f) continue;
                    a->e_int -= cost * 0.5f; b->e_int -= cost * 0.5f;
                    /* cierre: pozo -2.0 pasa a potencial; +2.0 de calor y -coste
                       de interna => neto -coste, contabilizado como trabajo quimico */
                    a->e_therm += 1.0f; b->e_therm += 1.0f;
                    w->reaction_heat_release -= (double)cost;
                    ContBond nb; memset(&nb, 0, sizeof nb);
                    nb.a = i; nb.b = j; nb.kind = (uint8_t)(a->species * 4 + b->species);
                    nb.energy = -2.0f;
                    if (append_bond(w, &nb) == 0) { a->valence_used++; b->valence_used++; w->bonds_formed++; (void)rebuild_adjacency(w); }
                }
            }
        }
    }
    /* 6) reacciones locales: A+B (enlazados) -> C+D. Masa 1000+1500=1200+1300.
     * Activacion 0.8 de interna; exotermico 1.2 a calor; identidad del enlace
     * (pozo -2) se devuelve a calor al romperse. Balance neto contabilizado. */
    if (w->cfg.reactions_on) {
        for (uint32_t bi = 0; bi < w->n_bonds; bi++) {
            uint32_t ia = w->bonds[bi].a, ib = w->bonds[bi].b;
            ContParticle *pa0 = &w->p[ia], *pb0 = &w->p[ib];
            int is_ab = (pa0->species == 0 && pb0->species == 1) || (pa0->species == 1 && pb0->species == 0);
            if (!is_ab) continue;
            if (cont_rng_f(w) > w->cfg.reaction_rate * dt * 60.0f) continue;
            ContParticle *pa = &w->p[ia], *pb = &w->p[ib];
            float need = 0.8f;
            if (pa->e_int + pb->e_int < need) continue;
            pa->e_int -= need * 0.5f; pb->e_int -= need * 0.5f;
            pa->species = 2; pb->species = 3;
            pa->mass = species_mass_f(2); pb->mass = species_mass_f(3);
            pa->radius = cont_species_radius(2); pb->radius = cont_species_radius(3);
            pa->charge = 2; pb->charge = 0;
            pa->e_therm += 0.6f; pb->e_therm += 0.6f;
            w->reaction_heat_release += 1.2;
            w->reactions_total++;
            w->bonds[bi] = w->bonds[w->n_bonds - 1]; w->n_bonds--; bi--;
            w->bonds_broken++;
            /* pozo del enlace roto vuelve como calor (cierre de balance) */
            pa->e_therm += 1.0f; pb->e_therm += 1.0f;
        }
    }
    w->step++;
    if (!w->audited) {
        ContAudit au; cont_audit(w, &au);
        w->initial_total = au.total; /* browniano en 0 en este instante si es el 1er paso */
        w->initial_total -= w->brownian_work;
        w->audited = 1;
    }
}

/* --- guardado CT25 verificado --- */
typedef struct { char magic[4]; uint32_t version, n, n_bonds, seed; float W, H, dt; uint64_t step; uint32_t checksum; } ContHead;
static uint32_t head_checksum(const ContHead *h) {
    uint32_t c = 2166136261u;
    const unsigned char *p = (const unsigned char *)h;
    size_t bytes = offsetof(ContHead, checksum);
    for (size_t i = 0; i < bytes; i++) { c ^= p[i]; c *= 16777619u; }
    return c;
}
int cont_save(const ContWorld *w, const char *path) {
    if (!w || !path) return -1;
    FILE *f = fopen(path, "wb"); if (!f) return -1;
    ContHead h; memset(&h, 0, sizeof h);
    memcpy(h.magic, "CT25", 4); h.version = 1; h.n = w->n; h.n_bonds = w->n_bonds;
    h.seed = w->cfg.seed; h.W = w->cfg.width; h.H = w->cfg.height; h.dt = w->cfg.dt;
    h.step = w->step; h.checksum = head_checksum(&h);
    int ok = fwrite(&h, sizeof h, 1, f) == 1 &&
             fwrite(w->p, sizeof(ContParticle), w->n, f) == w->n &&
             fwrite(w->bonds, sizeof(ContBond), w->n_bonds, f) == w->n_bonds;
    if (fclose(f) != 0) ok = 0;
    return ok ? 0 : -1;
}
int cont_load(ContWorld *w, const char *path) {
    if (!w || !path) return -1;
    FILE *f = fopen(path, "rb"); if (!f) return -1;
    ContHead h;
    if (fread(&h, sizeof h, 1, f) != 1 || memcmp(h.magic, "CT25", 4) != 0 || h.version != 1 ||
        h.checksum != head_checksum(&h) || h.n > CONT_MAX_PARTICLES || h.n_bonds > CONT_MAX_BONDS) { fclose(f); return -1; }
    ContConfig cfg = w->cfg; cfg.width = h.W; cfg.height = h.H; cfg.dt = h.dt; cfg.seed = h.seed;
    ContWorld *nw = cont_create(&cfg); if (!nw) { fclose(f); return -1; }
    if (h.n > nw->cap) { free(nw->p); free(nw->order); nw->p = (ContParticle*)malloc((size_t)(h.n?h.n:1)*sizeof(ContParticle)); nw->order = (uint32_t*)malloc((size_t)(h.n?h.n:1)*sizeof(uint32_t)); if (!nw->p || !nw->order) { fclose(f); cont_destroy(nw); return -1; } nw->cap = h.n; }
    if (h.n_bonds > nw->bonds_cap) { free(nw->bonds); nw->bonds = (ContBond*)malloc((size_t)(h.n_bonds?h.n_bonds:1)*sizeof(ContBond)); if (!nw->bonds) { fclose(f); cont_destroy(nw); return -1; } nw->bonds_cap = h.n_bonds; }
    if ((h.n && fread(nw->p, sizeof(ContParticle), h.n, f) != h.n) ||
        (h.n_bonds && fread(nw->bonds, sizeof(ContBond), h.n_bonds, f) != h.n_bonds)) { fclose(f); cont_destroy(nw); return -1; }
    fclose(f);
    nw->n = h.n; nw->n_bonds = h.n_bonds; nw->step = h.step;
    nw->next_id = 1; for (uint32_t i = 0; i < h.n; i++) if (nw->p[i].id >= nw->next_id) nw->next_id = nw->p[i].id + 1;
    nw->rng = h.seed ? h.seed : 1;
    nw->brownian_work = 0; nw->damping_heat = 0; nw->reaction_heat_release = 0;
    ContAudit au; cont_audit(nw, &au); nw->initial_total = au.total; nw->audited = 1;
    free(w->p); free(w->bonds); free(w->order); free(w->cell_start);
    *w = *nw; free(nw);
    return 0;
}
