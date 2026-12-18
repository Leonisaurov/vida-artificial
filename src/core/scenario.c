#include "life_scenario.h"
#include "internal.h"

#include <string.h>

static const LifeScenarioInfo infos[] = {
    {
        "primeros-pasos",
        "Primeros componentes y movimiento",
        "Mundo pequeño con componentes A, B y C libres. Solo está activo el transporte: cada componente intenta desplazarse a un sitio vacío vecino en cada paso.",
        "Sigue un componente con un clic y observa cómo cambia de posición. El número total de componentes y la masa se conservan.",
        "Usa Paso (→) para avanzar de uno en uno y pulsa un sitio para inspeccionarlo.",
        7u, 0u, true
    },
    {
        "reaccion",
        "Reacción A + B → C con liberación de calor",
        "Parejas vecinas de A y B libres. Cuando el motor acepta la reacción, A y B se transforman en C y liberan una unidad de calor. La reacción inversa puede devolver C a A + B consumiendo calor.",
        "Avanza paso a paso y busca el aviso «A + B → C». Comprueba que la masa y la energía total no cambian.",
        "Cambia a la vista Calor (2) para ver dónde se acumula el calor liberado.",
        11u, 0u, true
    },
    {
        "enlaces",
        "Formación y ruptura de enlaces",
        "Componentes con calor disponible y algunos enlaces ya formados. Formar un enlace consume una unidad de calor; romperlo la devuelve. Los sitios enlazados no se desplazan.",
        "Cambia a la vista Estructuras (4) para ver los enlaces y los grupos conectados. Distingue la formación de la ruptura por su aviso y su efecto térmico.",
        "Los grupos enlazados son agrupaciones de componentes, no organismos.",
        17u, 3u, true
    },
    {
        "difusion",
        "Difusión térmica",
        "Solo está activa la difusión: el calor pasa de sitios calientes a fríos en cantidades enteras, con corrección por redondeo. No se mueve materia.",
        "Observa la escala de calor y avanza varios pasos: los extremos se suavizan y el calor total permanece constante.",
        "La vista Calor (2) muestra los intercambios aceptados con flechas discretas.",
        23u, 1u, true
    },
    {
        "copia",
        "Copia programada con herencia y mutación",
        "Control explícito: un replicante R rodeado de recursos A (calientes) y B (fríos). Cada R busca un A con gradiente local y un B vecino, consume calor y produce un descendiente con un gen de dos bits que puede mutar.",
        "Avanza paso a paso y observa los nacimientos, la línea de descendencia y las mutaciones. Es un mecanismo diseñado, no replicación espontánea.",
        "Selecciona un R para ver su identificador, progenitor y gen.",
        31u, 0u, true
    },
    {
        "disperso",
        "Mundo disperso para estudiar organización",
        "Mundo grande sin replicantes R ni regla de copia. Transporte, difusión, reacciones y enlaces pueden formar grupos enlazados locales.",
        "Activa la vista Estructuras (4) tras unos pasos y compara los grupos. Los grupos enlazados no demuestran replicación espontánea.",
        "Sin R ni copia programada no hay nacimientos en este escenario.",
        42u, 0u, true
    }
};

int life_scenario_count(void) {
    return (int)(sizeof infos / sizeof *infos);
}
const LifeScenarioInfo *life_scenario_info(int index) {
    if (index < 0 || index >= life_scenario_count()) return NULL;
    return &infos[index];
}
int life_scenario_find(const char *id) {
    if (!id) return -1;
    for (int i = 0; i < life_scenario_count(); ++i)
        if (!strcmp(infos[i].id, id)) return i;
    return -1;
}
static LifeConfig scenario_config(int index) {
    LifeConfig c = life_default_config();
    c.substeps = 1;
    c.flux = 0;
    c.boundary = LIFE_CLOSED;
    switch (index) {
    case 0:
        c.width = 28; c.height = 20; c.density = 180; c.heat = 0;
        c.mutation = 0; c.phases = LIFE_TRANSPORT; c.boundary = LIFE_PERIODIC;
        break;
    case 1:
        c.width = 24; c.height = 16; c.density = 0; c.heat = 0;
        c.mutation = 0; c.phases = LIFE_REACTIONS;
        break;
    case 2:
        c.width = 20; c.height = 14; c.density = 0; c.heat = 6;
        c.mutation = 0; c.phases = LIFE_BONDS;
        break;
    case 3:
        c.width = 24; c.height = 14; c.density = 0; c.heat = 60;
        c.mutation = 0; c.phases = LIFE_DIFFUSION;
        break;
    case 4:
        c.width = 28; c.height = 18; c.density = 0; c.heat = 0;
        c.mutation = 500; c.phases = 0; c.mode = LIFE_CONTROL;
        break;
    case 5:
        c.width = 48; c.height = 48; c.density = 450; c.heat = 12;
        c.mutation = 25; c.phases = LIFE_ALL; c.boundary = LIFE_PERIODIC;
        break;
    default: break;
    }
    return c;
}
LifeConfig life_scenario_config(int index) {
    if (index < 0 || index >= life_scenario_count()) return life_default_config();
    return scenario_config(index);
}
static void set_cell(LifeWorld *w, uint32_t x, uint32_t y, LifeType type, uint32_t heat) {
    LifeSite *s = &w->sites[(size_t)y * w->config.width + x];
    s->type = (uint8_t)type;
    s->heat = heat;
    s->bonds = 0;
    s->gene = 0;
}
static bool begin_empty(LifeWorld *w, const LifeConfig *c, uint64_t seed) {
    if (!life_allocate(w, c)) return false;
    life_rng_seed(&w->rng, seed, 54);
    w->history.seed = seed;
    w->history.next_id = 1;
    return true;
}
static void finish_totals(LifeWorld *w) {
    LifeTotals t = life_totals(w);
    w->history.initial_energy = t.energy;
    w->history.initial_mass = t.mass;
    w->history.initial_a = t.a;
    w->history.initial_b = t.b;
}
bool life_scenario_create(LifeWorld *w, int index) {
    if (!w || index < 0 || index >= life_scenario_count()) return false;
    LifeConfig c = scenario_config(index);
    const LifeScenarioInfo *info = &infos[index];
    if (index == 0 || index == 5)
        return life_world_create(w, &c, info->seed);
    if (!begin_empty(w, &c, info->seed)) return false;
    if (index == 1) {
        for (uint32_t y = 1; y + 1 < c.height; y += 2) {
            for (uint32_t x = 1; x + 2 < c.width; x += 3) {
                set_cell(w, x, y, LIFE_A, 0);
                set_cell(w, x + 1, y, LIFE_B, 0);
            }
        }
    } else if (index == 2) {
        for (uint32_t y = 1; y + 1 < c.height; ++y) {
            for (uint32_t x = 1; x + 1 < c.width; ++x) {
                LifeType t = (LifeType)(LIFE_A + (x + y) % 3);
                set_cell(w, x, y, t, 6);
            }
        }
        for (uint32_t y = 1; y + 1 < c.height; ++y) {
            for (uint32_t x = 1; x + 1 < c.width; x += 4) {
                size_t i = (size_t)y * c.width + x;
                (void)life_try_bond(w, i, LIFE_E);
            }
        }
    } else if (index == 3) {
        for (uint32_t y = 0; y < c.height; ++y) {
            for (uint32_t x = 0; x < c.width; ++x) {
                uint32_t heat = ((c.width - 1 - x) / 6u) * 20u;
                set_cell(w, x, y, LIFE_EMPTY, heat);
            }
        }
    } else if (index == 4) {
        uint32_t cx = c.width / 2, cy = c.height / 2;
        for (uint32_t dy = 0; dy < 5; ++dy) {
            for (uint32_t dx = 0; dx < 5; ++dx) {
                uint32_t x = cx - 2 + dx, y = cy - 2 + dy;
                bool cardinal = (dx == 2) != (dy == 2);
                LifeType t = (dx == 2 && dy == 2) ? LIFE_R : cardinal ? LIFE_A : LIFE_B;
                set_cell(w, x, y, t, t == LIFE_A ? 6 : 0);
            }
        }
        size_t r = (size_t)cy * c.width + cx;
        w->sites[r].gene = 1;
        w->lineage[r] = 1;
        w->parent[r] = 0;
        w->born[r] = 0;
        w->history.next_id = 2;
    }
    finish_totals(w);
    return w->config.mode != LIFE_CONTROL || life_validate(w);
}
