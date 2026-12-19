/* Universo fisicoquímico continuo (fase 25): partículas libres en R^2 periódico.
 * No es una cuadrícula: el hash espacial es solo un indice de vecinos.
 * Conservacion: masa por especie se cuenta; la energia total se audita SIN
 * corregirla a mano (se reportan cinetica, potencial, interna y termica del
 * reservorio, y el error de cierre). Este modulo no declara vida ni replicacion. */
#ifndef VIDA_CONT_H
#define VIDA_CONT_H

#include <stddef.h>
#include <stdint.h>

enum {
    CONT_SPECIES = 4,          /* 0=A 1=B 2=C 3=D (reactivos/productos) */
    CONT_MAX_PARTICLES = 200000,
    CONT_MAX_BONDS = 400000,
    CONT_MAX_VALENCE = 4,
    CONT_PORTS = 4             /* puertos direccionales por particula (cada 90 deg desde theta) */
};

/* Enlace reversible entre dos particulas por afinidad direccional. */
typedef struct {
    uint32_t a, b;      /* indices de particula (a<b en creacion, no garantizado tras_swap) */
    uint8_t arm_a, arm_b; /* brazo de cada extremo en el momento de formacion */
    uint8_t kind;       /* especie de potencial cacheada (par) */
    float energy;       /* energia potencial del enlace (negativa = ligado) */
    uint32_t age;       /* pasos desde la formacion */
} ContBond;

/* Particula compacta (48 B). Estado interno = energia quimica almacenada. */
typedef struct {
    float x, y;         /* posicion continua en [0,W)x[0,H) */
    float vx, vy;       /* velocidad */
    float theta;        /* orientacion de brazos [0,2pi) */
    float omega;        /* velocidad angular */
    float e_int;        /* energia interna quimica (>=0) */
    float e_therm;      /* calor local (>=0, parte de la cuenta termica) */
    float radius;       /* radio de nucleo duro */
    float mass;         /* masa por especie (invariante tras reaccion: A+B==C+D en masa) */
    uint8_t species;    /* 0..3 */
    uint8_t charge;     /* carga quimica -2..2 codificada; afinidad coulomb simplificada */
    uint16_t valence_used;
    uint8_t port_used;         /* mascara de puertos ocupados (1 bit/puerto, ocupacion unica) */
    uint32_t id;        /* id estable para trazabilidad (nunca reutilizado) */
} ContParticle; /* 44->48B aprox */

typedef struct {
    float width, height;     /* caja periodica */
    float dt;                /* paso temporal (s) */
    uint32_t seed;
    float bond_range;        /* distancia maxima de formacion de enlace */
    float bond_eq;           /* longitud de equilibrio del enlace */
    float bond_k;            /* rigidez armonica del enlace */
    float rep_k;             /* repulsion de nucleo duro */
    float brownian;          /* difusion termica (reservorio externo contabilizado) */
    float damping;           /* amortiguacion viscosa -> calor (contabilizada) */
    float reaction_rate;     /* probabilidad/paso de reaccion catalitica en contacto */
    float bond_form_energy;  /* coste interno al formar enlace (reserva) */
    float barrier;           /* barrera termica para romper enlace (activa termicamente) */
    float coop_bonus;          /* calor extra desde e_int al enlazar junto a un enlace existente (cooperativo) */
    float pair_depth;        /* profundidad W del potencial de atraccion entre compatibles no enlazados (0 = desactivado) */
    uint8_t reactions_on;    /* A+B -> C+D catalizada localmente */
    uint8_t bonds_on;
} ContConfig;

typedef struct {
    double kinetic;          /* suma 1/2 m v^2 */
    double potential;        /* enlaces armonicos */
    double internal;         /* suma e_int */
    double thermal;          /* suma e_therm + reservorio browniano neto */
    double reservoir_brownian; /* trabajo neto inyectado por el reservorio */
    double reservoir_damping;  /* energia pasada a calor por amortiguacion */
    double total;            /* kinetic+potential+internal+thermal (auditoria) */
    double drift;            /* total - total_inicial (sin correcciones) */
    uint64_t counts[CONT_SPECIES];
    uint64_t mass_total;     /* en unidades enteras de masa x1000 */
    uint32_t n_particles;
    uint32_t n_bonds;
    uint32_t n_clusters;     /* componentes conexas via enlaces (BFS, solo lectura) */
    uint32_t largest_cluster;
    uint32_t n_reactions;
    uint32_t bonds_formed, bonds_broken;
} ContAudit;

typedef struct {
    ContConfig cfg;
    ContParticle *p;
    uint32_t n, cap;
    ContBond *bonds;
    uint32_t n_bonds, bonds_cap;
    uint32_t *order;         /* hash espacial: indices ordenados por celda */
    uint32_t *cell_start;
    uint32_t ncell_x, ncell_y;
    uint64_t step;
    uint32_t rng;
    uint32_t next_id;
    /* libros de energia (sin correccion arbitraria del total) */
    double brownian_work;
    double damping_heat;
    double reaction_heat_release; /* calor liberado por reacciones exotermicas */
    double initial_total;
    uint8_t audited;         /* initial_total fijado */
    uint32_t reactions_total;
    uint32_t bonds_formed, bonds_broken;
} ContWorld;

ContConfig cont_default_config(void);
ContWorld *cont_create(const ContConfig *cfg);
void cont_destroy(ContWorld *w);
/* RNG determinista propio (xorshift32) — no comparte estado con otros motores. */
uint32_t cont_rng(ContWorld *w);
float cont_rng_f(ContWorld *w); /* [0,1) */
/* Escenarios */
int cont_init_dispersed(ContWorld *w, uint32_t n, uint32_t seed);
int cont_init_seeded_cluster(ContWorld *w, uint32_t seed); /* estructura inicial DISEÑADA, separada */
/* Reclutamiento SIN precolocacion: misma cadena, pero N monomeros LIBRES
 * uniformes en toda la caja (sin colocar junto a puertos). Prueba pre-registrada:
 * si los puertos laterales reclutan complementarios desde el fondo comun,
 * largest debe superar claramente al control con fondo de especies aleatorias
 * (mismo n, mismas posiciones/semilla; solo cambia la identidad de especie).
 * El control usa el mismo RNG: posiciones/theta/e_int identicos, especie = RNG%4. */
int cont_init_recruit(ContWorld *w, uint32_t seed, uint32_t npool, int control_random_species);
/* Particula manual (fixtures/tests/UI) */
int32_t cont_add_particle(ContWorld *w, uint8_t species, float x, float y, float vx, float vy, float theta, float e_int);
/* Fisica */
void cont_step(ContWorld *w);
void cont_audit(const ContWorld *w, ContAudit *out);
/* Consultas (solo lectura) */
int32_t cont_find_particle(const ContWorld *w, uint32_t id);
/* Guardado binario verificado (magic CT25). Devuelve 0 ok. */
int cont_save(const ContWorld *w, const char *path);
int cont_load(ContWorld *w, const char *path);
/* Masa por especie (unidades enteras): A=1000,B=1500,C=1200,D=1300 (A+B=C+D? no: se conserva masa total via reaccion balanceada) */
uint32_t cont_species_mass_milli(uint8_t species);
float cont_species_radius(uint8_t species);
/* Afinidad por PUERTOS: 4 puertos a theta+k*90deg; mejor par puerto-puerto frente a frente;
 * compatibilidad de la tabla de especies; devuelve [0,1] (0 = incompatible). */
float cont_affinity(float theta_a, float theta_b, float dx, float dy, uint8_t sp_a, uint8_t sp_b);

#endif
