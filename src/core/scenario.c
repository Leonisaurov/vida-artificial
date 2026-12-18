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
        7u, 0u, true, LIFE_SCENARIO_GUIDED
    },
    {
        "reaccion",
        "Reacción A + B → C con liberación de calor",
        "Parejas vecinas de A y B libres. Cuando el motor acepta la reacción, A y B se transforman en C y liberan una unidad de calor. La reacción inversa puede devolver C a A + B consumiendo calor.",
        "Avanza paso a paso y busca el aviso «A + B → C». Comprueba que la masa y la energía total no cambian.",
        "Cambia a la vista Calor (2) para ver dónde se acumula el calor liberado.",
        11u, 0u, true, LIFE_SCENARIO_GUIDED
    },
    {
        "enlaces",
        "Formación y ruptura de enlaces",
        "Componentes con calor disponible y algunos enlaces ya formados. Formar un enlace consume una unidad de calor; romperlo la devuelve. Los sitios enlazados no se desplazan.",
        "Cambia a la vista Estructuras (4) para ver los enlaces y los grupos conectados. Distingue la formación de la ruptura por su aviso y su efecto térmico.",
        "Los grupos enlazados son agrupaciones de componentes, no organismos.",
        17u, 3u, true, LIFE_SCENARIO_GUIDED
    },
    {
        "difusion",
        "Difusión térmica",
        "Solo está activa la difusión: el calor pasa de sitios calientes a fríos en cantidades enteras, con corrección por redondeo. No se mueve materia.",
        "Observa la escala de calor y avanza varios pasos: los extremos se suavizan y el calor total permanece constante.",
        "La vista Calor (2) muestra los intercambios aceptados con flechas discretas.",
        23u, 1u, true, LIFE_SCENARIO_GUIDED
    },
    {
        "copia",
        "Copia programada con herencia y mutación",
        "Control explícito: un replicante R rodeado de recursos A (calientes) y B (fríos). Cada R busca un A con gradiente local y un B vecino, consume calor y produce un descendiente con un gen de dos bits que puede mutar.",
        "Avanza paso a paso y observa los nacimientos, la línea de descendencia y las mutaciones. Es un mecanismo diseñado, no replicación espontánea.",
        "Selecciona un R para ver su identificador, progenitor y gen.",
        31u, 0u, true, LIFE_SCENARIO_GUIDED
    },
    {
        "disperso",
        "Mundo disperso para estudiar organización",
        "Mundo grande sin replicantes R ni regla de copia. Transporte, difusión, reacciones y enlaces pueden formar grupos enlazados locales.",
        "Activa la vista Estructuras (4) tras unos pasos y compara los grupos. Los grupos enlazados no demuestran replicación espontánea.",
        "Sin R ni copia programada no hay nacimientos en este escenario.",
        42u, 0u, true, LIFE_SCENARIO_GUIDED
    },
    {
        "ramificacion",
        "Química extendida: ramificación con D trivalente",
        "Junto a un enlace existente, A + B pueden formar D, un isómero trivalente que no libera calor y puede cerrar hasta tres enlaces. El racimo de la derecha ya muestra un sitio D con tres enlaces.",
        "Avanza paso a paso: busca «A + B → D» junto al enlace y observa el racimo ramificado. Si D pierde enlaces (grado ≤ 2) se relajará a C y almacenará carga útil o liberará calor si está llena.",
        "Vista Materia (1): C es rombo verde y D es triángulo violeta. En Estructuras (4) se ve el grado de cada sitio; la vista Carga (5) muestra la carga útil.",
        53u, 0u, true, LIFE_SCENARIO_GUIDED
    },
    {
        "carga",
        "Química extendida: carga útil y trabajo",
        "D se relaja a C y almacena una unidad de carga aprovechable. La carga financia la formación de enlaces y el movimiento activo de grupos; al usarse se disipa en calor, y nunca se convierte calor disperso en carga.",
        "Cambia a la vista Carga (5) y avanza: observa cómo el grupo enlazado gasta su carga al moverse, cómo D → C carga un sitio y cómo un enlace puede pagarse con carga.",
        "La carga no se difunde como el calor: es un depósito local que se degrada a calor con el tiempo.",
        59u, 4u, true, LIFE_SCENARIO_GUIDED
    },
    {
        "experimental-base",
        "Universo experimental · química base",
        "Materia dispersa en un mundo 64×64 con las reglas completas de A, B, C, enlaces, difusión, reacciones y borde periódico. Sin estructuras diseñadas ni replicantes R.",
        "Explora libremente, cambia de vista, inspecciona grupos y guarda el resultado. Compara su evolución con la química extendida usando la misma semilla.",
        "Puedes crear condiciones iniciales propias en la pestaña Universo experimental del selector.",
        20260001u, 0u, true, LIFE_SCENARIO_EXPERIMENTAL
    },
    {
        "experimental-extendido",
        "Universo experimental · química extendida",
        "Materia dispersa 64×64 con las reglas completas más la química extendida: componente D trivalente, carga útil local y su gasto en enlaces y movimiento colectivo.",
        "Explora la formación de ramas y ciclos, observa la carga en la vista Carga (5) y compara con la química base usando la misma semilla y condiciones.",
        "La química extendida es un modelo diseñado y opcional: no demuestra evolución ni vida por sí sola.",
        20260002u, 0u, true, LIFE_SCENARIO_EXPERIMENTAL
    },
    {
        "frontera",
        "Frontera térmica: compartimentos enlazados",
        "Un anillo de componentes C enlazados rodea un interior caliente. Con la fase de compartimentos, las aristas que no son enlace y tocan un sitio enlazado bloquean la difusión: el anillo actúa como pared térmica.",
        "Avanza unos pasos y observa que el calor del interior permanece retenido. Compara con el mismo mundo sin compartimentos (difusión libre) para ver escapar el calor.",
        "Vista Estructuras (4): las líneas turquesa marcan las aristas bloqueadas de la frontera. El calor se conserva dentro del compartimento.",
        61u, 1u, true, LIFE_SCENARIO_GUIDED
    },
    {
        "reservorio",
        "Reservorio externo de energía útil",
        "Universo abierto con un reservorio finito de 200 unidades de energía útil. El reservorio transfiere carga a componentes químicos (nunca calor); la carga financia enlaces, reacciones y movimiento, y el reservorio se agota.",
        "Avanza y abre Detalles: observa cómo disminuyen el reservorio y las unidades transferidas mientras la energía total del mundo más el reservorio se conserva. Cambia a la vista Carga (5).",
        "La energía entra solo como carga útil desde el reservorio; el calor disperso nunca se convierte de vuelta en carga. Prueba --supply-mode constant o variable en la CLI para comparar.",
        67u, 4u, true, LIFE_SCENARIO_GUIDED
    },
    {
        "experimental-integrado",
        "Universo experimental · mecanismos integrados",
        "Mundo 64×64 cerrado con materia dispersa y las extensiones compatibles activas: química extendida, carga transportada, colectivo, reorganización, compartimentos, reservorio externo y entorno espacial (suministro a la izquierda, sumidero térmico contable a la derecha).",
        "Observa en Estructuras (4) las paredes enlazadas, las regiones interiores delimitadas y las zonas energéticas. La cobertura, la permeabilidad y el calor exterior se contabilizan en Detalles. La copia estructural programada no está activa por defecto para separar autoorganización de copia diseñada.",
        "Puedes activarla y ajustar densidad, calor, semilla, suministro y mecanismos en el laboratorio experimental. La conservación incluye el reservorio y el calor retirado por el sumidero.",
        20260003u, 0u, true, LIFE_SCENARIO_EXPERIMENTAL
    },
    {
        "quimica-estructural",
        "Química estructural en sitios enlazados",
        "Tres estructuras controladas: un dímero con un componente libre que puede incorporarse (A o B + libre → C, calor +1), un dímero C con carga que puede liberar A + B a un hueco vecino, y un C enlazado que puede intercambiar tipo con un vecino libre.",
        "Avanza paso a paso y observa los avisos de incorporación, liberación y transmutación. Los enlaces de la estructura se conservan y la masa, los átomos y la energía total no cambian.",
        "Vista Estructuras (4) y vista Carga (5): la química estructural es una regla local diseñada y opcional, no un organismo ni replicación.",
        71u, 0u, true, LIFE_SCENARIO_GUIDED
    },
    {
        "topologia-periodica",
        "Compartimentos: bandas periódicas y región delimitada",
        "Mundo periódico con dos paredes verticales enlazadas que atraviesan todo el alto (se cierran por el borde periódico), más un anillo enlazado cerrado dentro de una banda que encierra un interior caliente.",
        "Cambia a la vista Estructuras (4): las dos bandas que recorren el mundo son regiones periódicas, mientras que el centro del anillo es una región interior delimitada.",
        "La clasificación distingue regiones que atraviesan el espacio periódico de regiones encerradas; usa Detalles para ver regiones y sitios periódicos/interiores.",
        73u, 3u, true, LIFE_SCENARIO_GUIDED
    },
    {
        "experimental-integrado-estructural",
        "Universo experimental · integrado con química estructural",
        "Extiende el universo integrado con química estructural en sitios enlazados y suministro dirigido uniforme dentro de la zona izquierda: las estructuras pueden incorporar, liberar e intercambiar composición sin romper sus enlaces.",
        "Observa en Estructuras (4) las regiones periódicas e interiores, y en Actividad los sucesos de incorporación, liberación y transmutación. El suministro dirigido contabiliza intentos aceptados y rechazos dentro de la zona.",
        "La conservación incluye el reservorio y el sumidero; la copia estructural programada sigue separada y desactivada por defecto.",
        20260004u, 0u, true, LIFE_SCENARIO_EXPERIMENTAL
    },
    {
        "propiedades-enlace",
        "Enlaces dependientes de los componentes",
        "Un dímero A-B forma un enlace fuerte (peso 2); dos A vecinos con calor no pueden enlazarse porque son incompatibles. Una cadena C-D-C-D-C transporta carga útil por sus enlaces y un racimo con D de grado 3 muestra enlaces tensos (estabilidad 1) frente a los estables (estabilidad 2).",
        "Avanza paso a paso y observa en Estructuras (4) el grosor de los enlaces (fuerte/doble = peso 2, simple = peso 1). En Carga (5) los intercambios mueven carga de un sitio rico a uno pobre sin crearla ni destruirla.",
        "La energía del enlace depende de los tipos participantes (A-B y C-D pesan 2), el coste de formarlo es ese peso y la coordinación local excesiva lo tensa. Los enlaces A-A, B-B y D-D son incompatibles.",
        79u, 4u, true, LIFE_SCENARIO_GUIDED
    },
    {
        "seguimiento-fragmentos",
        "Seguimiento: pérdida frente a fragmento",
        "Un anillo enlazado de C con calor y componentes libres alrededor puede romperse, dividirse y reformarse. Al seleccionarlo con G, el seguimiento observacional distingue la identidad original de la familia que continúa en un fragmento.",
        "Selecciona un sitio del anillo y pulsa G. Avanza y revisa la pestaña Estructura: si la identidad original se pierde pero queda un fragmento activo, el panel lo indica; si toda la familia desaparece, muestra el último estado activo y la extinción.",
        "El seguimiento es instrumentación de solo lectura: no modifica el mundo ni sus hashes. Las líneas de enlace también pueden romperse y rehacerse con el calor disponible.",
        83u, 3u, true, LIFE_SCENARIO_GUIDED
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
    case 6:
        c.width = 24; c.height = 14; c.density = 0; c.heat = 0;
        c.mutation = 0; c.phases = LIFE_REACTIONS | LIFE_BONDS | LIFE_EXTENDED;
        break;
    case 7:
        c.width = 26; c.height = 16; c.density = 0; c.heat = 0;
        c.mutation = 0; c.phases = LIFE_EXTENDED | LIFE_COLLECTIVE | LIFE_BONDS;
        break;
    case 8:
        c.width = 64; c.height = 64; c.density = 450; c.heat = 12;
        c.mutation = 25; c.phases = LIFE_ALL; c.boundary = LIFE_PERIODIC;
        break;
    case 9:
        c.width = 64; c.height = 64; c.density = 450; c.heat = 12;
        c.mutation = 25; c.phases = LIFE_ALL | LIFE_EXTENDED; c.boundary = LIFE_PERIODIC;
        break;
    case 10:
        c.width = 26; c.height = 16; c.density = 0; c.heat = 0;
        c.mutation = 0; c.boundary = LIFE_CLOSED;
        c.phases = LIFE_DIFFUSION | LIFE_COMPARTMENTS;
        break;
    case 11:
        c.width = 26; c.height = 16; c.density = 450; c.heat = 6;
        c.mutation = 25; c.boundary = LIFE_CLOSED;
        c.phases = LIFE_ALL | LIFE_EXTENDED | LIFE_OPEN_ENERGY |
                   LIFE_CARRIED | LIFE_COLLECTIVE | LIFE_REORGANIZE;
        c.ext_mode = LIFE_EXT_FINITE; c.ext_stock = 200; c.ext_rate = 0;
        c.ext_period = 100; c.ext_xfer = 4;
        break;
    case 12:
        c.width = 64; c.height = 64; c.density = 450; c.heat = 12;
        c.mutation = 25; c.boundary = LIFE_CLOSED;
        c.phases = LIFE_ALL | LIFE_EXTENDED | LIFE_CARRIED | LIFE_COLLECTIVE |
                   LIFE_REORGANIZE | LIFE_COMPARTMENTS | LIFE_OPEN_ENERGY |
                   LIFE_SPATIAL_ENERGY;
        c.ext_mode = LIFE_EXT_CONSTANT; c.ext_stock = 300; c.ext_rate = 1;
        c.ext_period = 100; c.ext_xfer = 4;
        c.supply_zone = LIFE_ZONE_LEFT; c.sink_zone = LIFE_SINK_RIGHT;
        c.sink_rate = 1;
        break;
    case 13:
        c.width = 26; c.height = 16; c.density = 0; c.heat = 0;
        c.mutation = 0; c.boundary = LIFE_CLOSED;
        c.phases = LIFE_REACTIONS | LIFE_BONDS | LIFE_EXTENDED | LIFE_STRUCT_CHEM;
        break;
    case 14:
        c.width = 16; c.height = 10; c.density = 0; c.heat = 0;
        c.mutation = 0; c.boundary = LIFE_PERIODIC;
        c.phases = LIFE_DIFFUSION | LIFE_BONDS | LIFE_COMPARTMENTS;
        break;
    case 15:
        c.width = 64; c.height = 64; c.density = 450; c.heat = 12;
        c.mutation = 25; c.boundary = LIFE_CLOSED;
        c.phases = LIFE_ALL | LIFE_EXTENDED | LIFE_CARRIED | LIFE_COLLECTIVE |
                   LIFE_REORGANIZE | LIFE_COMPARTMENTS | LIFE_OPEN_ENERGY |
                   LIFE_SPATIAL_ENERGY | LIFE_STRUCT_CHEM | LIFE_SUPPLY_TARGETED;
        c.ext_mode = LIFE_EXT_CONSTANT; c.ext_stock = 300; c.ext_rate = 1;
        c.ext_period = 100; c.ext_xfer = 4;
        c.supply_zone = LIFE_ZONE_LEFT; c.sink_zone = LIFE_SINK_RIGHT;
        c.sink_rate = 1;
        break;
    case 16:
        c.width = 26; c.height = 16; c.density = 0; c.heat = 0;
        c.mutation = 0; c.boundary = LIFE_CLOSED;
        c.phases = LIFE_REACTIONS | LIFE_BONDS | LIFE_EXTENDED | LIFE_BOND_PROPS;
        break;
    case 17:
        c.width = 24; c.height = 16; c.density = 0; c.heat = 0;
        c.mutation = 0; c.boundary = LIFE_CLOSED;
        c.phases = LIFE_BONDS;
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
    if (index == 0 || index == 5 || index == 8 || index == 9 || index == 11 || index == 12 || index == 15)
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
    } else if (index == 6) {
        /* Left: bonded dimer catalyses A+B -> D when the free pair next to it
           reacts. Right: an already branched group with trivalent D (degree
           3) and a free neighbour pair to keep observing reactions/bonds. */
        set_cell(w, 6, 8, LIFE_A, 4);
        set_cell(w, 7, 8, LIFE_B, 4);
        (void)life_try_bond(w, 8u * c.width + 6, LIFE_E);
        set_cell(w, 6, 7, LIFE_A, 6);
        set_cell(w, 7, 7, LIFE_B, 6);
        set_cell(w, 6, 6, LIFE_C, 5);
        set_cell(w, 5, 7, LIFE_B, 4);
        set_cell(w, 8, 7, LIFE_A, 4);
        /* Branched D group: D bonded west, east and north. */
        set_cell(w, 15, 8, LIFE_D, 6);
        set_cell(w, 14, 8, LIFE_A, 2);
        set_cell(w, 16, 8, LIFE_B, 2);
        set_cell(w, 15, 7, LIFE_C, 3);
        size_t dc = (size_t)8 * c.width + 15;
        (void)life_try_bond(w, dc, LIFE_W);
        (void)life_try_bond(w, dc, LIFE_E);
        (void)life_try_bond(w, dc, LIFE_N);
        set_cell(w, 15, 9, LIFE_A, 5);
        set_cell(w, 16, 9, LIFE_B, 5);
        set_cell(w, 14, 9, LIFE_C, 5);
    } else if (index == 10) {
        /* Bonded C ring (7x7 perimeter) enclosing a hot 5x5 interior. */
        uint32_t cx = c.width / 2, cy = c.height / 2;
        for (int dy = -3; dy <= 3; ++dy) for (int dx = -3; dx <= 3; ++dx) {
            if (dx != -3 && dx != 3 && dy != -3 && dy != 3) continue;
            set_cell(w, (uint32_t)((int)cx + dx), (uint32_t)((int)cy + dy), LIFE_C, 8);
        }
        for (int dy = -3; dy <= 3; ++dy) for (int dx = -3; dx <= 3; ++dx) {
            if (dx != -3 && dx != 3 && dy != -3 && dy != 3) continue;
            uint32_t x = (uint32_t)((int)cx + dx), y = (uint32_t)((int)cy + dy);
            size_t i = (size_t)y * c.width + x;
            if (dx < 3) (void)life_try_bond(w, i, LIFE_E);
            if (dy < 3) (void)life_try_bond(w, i, LIFE_S);
        }
        /* Keep wall heat low after paying for bonds; interior stores heat. */
        for (int dy = -3; dy <= 3; ++dy) for (int dx = -3; dx <= 3; ++dx) {
            if (dx != -3 && dx != 3 && dy != -3 && dy != 3) continue;
            w->sites[(size_t)((int)cy + dy) * c.width + (uint32_t)((int)cx + dx)].heat = 1;
        }
        for (int dy = -2; dy <= 2; ++dy) for (int dx = -2; dx <= 2; ++dx)
            set_cell(w, (uint32_t)((int)cx + dx), (uint32_t)((int)cy + dy), LIFE_EMPTY, 80);
    } else if (index == 7) {
        /* Charged A-B dimer (moves paying charge), plus D that relaxes to C
           and stores charge next to free components with no heat. */
        uint32_t ax = 5, ay = 8, bx = 6;
        set_cell(w, ax, ay, LIFE_A, 2);
        set_cell(w, bx, ay, LIFE_B, 2);
        (void)life_try_bond(w, (size_t)ay * c.width + ax, LIFE_E);
        w->sites[(size_t)ay * c.width + ax].charge = 2;
        w->sites[(size_t)ay * c.width + bx].charge = 2;
        /* Second charged dimer near the centre. */
        set_cell(w, 12, 8, LIFE_A, 2);
        set_cell(w, 13, 8, LIFE_B, 2);
        (void)life_try_bond(w, 8u * c.width + 12, LIFE_E);
        w->sites[8u * c.width + 12].charge = 2;
        w->sites[8u * c.width + 13].charge = 2;
        /* D with no bonds next to free C and A with zero heat. */
        set_cell(w, 19, 8, LIFE_D, 1);
        set_cell(w, 19, 7, LIFE_C, 0);
        set_cell(w, 20, 8, LIFE_A, 0);
    } else if (index == 13) {
        /* Incorporated, release and transmutation targets. */
        set_cell(w, 5, 8, LIFE_A, 1);
        set_cell(w, 6, 8, LIFE_B, 2);
        (void)life_try_bond(w, (size_t)8 * c.width + 5, LIFE_E);
        set_cell(w, 4, 8, LIFE_B, 3); /* free B next to bonded A */
        set_cell(w, 5, 7, LIFE_B, 2); /* free B next to bonded B? free? */
        /* Bonded C dimer with charge and a free empty slot for release. */
        set_cell(w, 15, 8, LIFE_C, 2);
        set_cell(w, 16, 8, LIFE_C, 2);
        (void)life_try_bond(w, (size_t)8 * c.width + 15, LIFE_E);
        w->sites[(size_t)8 * c.width + 15].charge = 1;
        /* Bonded C with a free A neighbour for composition exchange. */
        set_cell(w, 21, 8, LIFE_C, 2);
        set_cell(w, 22, 8, LIFE_C, 2);
        (void)life_try_bond(w, (size_t)8 * c.width + 21, LIFE_E);
        set_cell(w, 21, 7, LIFE_A, 0);
    } else if (index == 14) {
        /* Two periodic vertical walls (columns 4 and 12) spanning all rows,
           plus a closed 3x3 C ring enclosing a hot centre in one band. */
        uint32_t ww = c.width, wh = c.height;
        for (uint32_t y = 0; y < wh; ++y) {
            set_cell(w, 4, y, LIFE_C, 2);
            set_cell(w, 12, y, LIFE_C, 2);
        }
        for (uint32_t y = 0; y < wh; ++y) {
            (void)life_try_bond(w, (size_t)y * ww + 4, LIFE_S);
            (void)life_try_bond(w, (size_t)y * ww + 12, LIFE_S);
        }
        for (uint32_t y = 4; y <= 6; ++y) for (uint32_t x = 7; x <= 9; ++x) {
            if (x != 7 && x != 9 && y != 4 && y != 6) continue;
            set_cell(w, x, y, LIFE_C, 2);
        }
        for (uint32_t y = 4; y <= 6; ++y) for (uint32_t x = 7; x <= 9; ++x) {
            if (x != 7 && x != 9 && y != 4 && y != 6) continue;
            size_t i = (size_t)y * ww + x;
            if (x < 9 && (y == 4 || y == 6)) (void)life_try_bond(w, i, LIFE_E);
            if (y < 6 && (x == 7 || x == 9)) (void)life_try_bond(w, i, LIFE_S);
        }
        for (uint32_t y = 4; y <= 6; ++y) for (uint32_t x = 7; x <= 9; ++x) {
            if (x == 7 || x == 9 || y == 4 || y == 6)
                w->sites[(size_t)y * ww + x].heat = 0;
        }
        w->sites[(size_t)5 * ww + 8].heat = 60;
    } else if (index == 16) {
        /* Strong A-B dimer (weight 2) plus incompatible A-A neighbours. */
        set_cell(w, 4, 6, LIFE_A, 2);
        set_cell(w, 5, 6, LIFE_B, 0);
        (void)life_try_bond(w, (size_t)6 * c.width + 4, LIFE_E);
        w->sites[(size_t)6 * c.width + 4].heat = 0;
        set_cell(w, 4, 8, LIFE_A, 2);
        set_cell(w, 5, 8, LIFE_A, 2);
        set_cell(w, 4, 9, LIFE_B, 2);
        set_cell(w, 6, 9, LIFE_C, 2);
        /* Charge-gradient C-D chain: lossless sharing along strong bonds. */
        const LifeType chain_types[5] = {LIFE_C, LIFE_D, LIFE_C, LIFE_D, LIFE_C};
        for (int k = 0; k < 5; ++k)
            set_cell(w, (uint32_t)(9 + k), 3, chain_types[k], 2);
        for (int k = 0; k < 4; ++k)
            (void)life_try_bond(w, (size_t)3 * c.width + 9 + k, LIFE_E);
        for (int k = 0; k < 5; ++k)
            w->sites[(size_t)3 * c.width + 9 + k].heat = 0;
        w->sites[(size_t)3 * c.width + 9].charge = 8;
        /* Crowded D (degree 3) with strained strong bonds. */
        set_cell(w, 19, 6, LIFE_D, 6);
        set_cell(w, 18, 6, LIFE_C, 0);
        set_cell(w, 20, 6, LIFE_C, 0);
        set_cell(w, 19, 5, LIFE_C, 0);
        (void)life_try_bond(w, (size_t)6 * c.width + 19, LIFE_W);
        (void)life_try_bond(w, (size_t)6 * c.width + 19, LIFE_E);
        (void)life_try_bond(w, (size_t)6 * c.width + 19, LIFE_N);
        w->sites[(size_t)6 * c.width + 19].heat = 0;
        set_cell(w, 11, 10, LIFE_A, 4);
        set_cell(w, 12, 10, LIFE_B, 4);
        set_cell(w, 13, 10, LIFE_C, 4);
        set_cell(w, 14, 10, LIFE_D, 4);
    } else if (index == 17) {
        /* Bonded C ring with heat and free components; it can break, split,
           reform and be followed to distinguish identity loss from fragments. */
        uint32_t cx = c.width / 2, cy = c.height / 2, N = 9;
        uint32_t x0 = cx - N / 2, y0 = cy - N / 2;
        for (uint32_t dy = 0; dy < N; ++dy) for (uint32_t dx = 0; dx < N; ++dx) {
            if (dx != 0 && dx != N - 1 && dy != 0 && dy != N - 1) continue;
            set_cell(w, x0 + dx, y0 + dy, LIFE_C, 1);
        }
        for (uint32_t dy = 0; dy < N; ++dy) for (uint32_t dx = 0; dx < N; ++dx) {
            if (dx != 0 && dx != N - 1 && dy != 0 && dy != N - 1) continue;
            size_t i = (size_t)(y0 + dy) * c.width + x0 + dx;
            if ((dy == 0 || dy == N - 1) && dx + 1 < N) {
                w->sites[i].bonds |= LIFE_E;
                w->sites[i + 1].bonds |= LIFE_W;
            }
            if ((dx == 0 || dx == N - 1) && dy + 1 < N) {
                w->sites[i].bonds |= LIFE_S;
                w->sites[i + c.width].bonds |= LIFE_N;
            }
        }
        for (uint32_t k = 0; k < 6; ++k) {
            LifeType t = (LifeType)(LIFE_A + (k % 3));
            set_cell(w, x0 - 2 + k, y0 - 2, t, 3);
            set_cell(w, x0 + 2 + k, y0 + N + 1, t, 3);
        }
    }
    finish_totals(w);
    return w->config.mode != LIFE_CONTROL || life_validate(w);
}
