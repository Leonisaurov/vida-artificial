#include "life.h"
#include "life_track.h"
#include "life_scenario.h"

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef LIFE_SDL
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#endif

static void usage(FILE *f) {
    fputs("life-sim [--headless] [--width N --height N --seed N]\n"
          "  --steps N             pasos adicionales en modo sin ventana\n"
          "  --density N           ocupación inicial, 0..1000\n"
          "  --heat N              calor inicial máximo, 0..1000000\n"
          "  --mode dispersed|control  --boundary periodic|closed\n"
          "  --mutation N          probabilidad por mil en control\n"
          "  --substeps 1|2|4       pasos por unidad de tiempo virtual\n"
          "  --flux N              calor máximo añadido y retirado por unidad virtual\n"
          "  --no-transport --no-diffusion --no-reactions --no-bonds\n"
          "  --collective          añade movimiento rígido de grupos enlazados (experimental)\n"
          "  --structural-copy     añade copia estructural por plantilla (experimental)\n"
          "  --extended            química extendida: componente D trivalente y carga útil\n"
          "  --carried             la carga útil viaja con la materia (implica --extended)\n"
          "  --reorganize          reorganización de enlaces: migración local conservando energía\n"
          "  --compartments        los grupos enlazados actúan como paredes térmicas (experimental)\n"
          "  --open-energy         añade un reservorio externo de energía útil (implica --extended)\n"
          "  --supply-mode finite|constant|variable  entrada del reservorio (por defecto finite)\n"
          "  --reservoir N         reservorio inicial (unidades de energía útil)\n"
          "  --supply-rate N       unidades por unidad de tiempo virtual en constant/variable\n"
          "  --supply-period N     unidades virtuales por bloque en modo variable (por defecto 100)\n"
          "  --supply-xfer N       intentos de transferencia por unidad virtual (por defecto 1)\n"
          "  --spatial-energy      suministro restringido a una zona y sumidero térmico contable\n"
          "  --supply-targeted     suministro muestreado dentro de la zona (requiere --spatial-energy)\n"
          "  --supply-free-only    suministra solo a materia libre (sin enlaces)\n"
          "  --structural-chem     química estructural en sitios enlazados (implica --extended)\n"
          "  --bond-props          enlaces dependientes de componentes: compatibilidad,\n"
          "                        estabilidad local, coste y reparto de carga (implica --extended)\n"
          "  --bond-accounting     contabilidad exacta de energía de enlace en química\n"
          "                        estructural (implica --bond-props y --structural-chem)\n"
          "  --supply-zone all|left|right|center|border  zona que recibe carga del reservorio\n"
          "  --sink-zone none|right|center|border  zona del sumidero térmico (por defecto none)\n"
          "  --sink-rate N         calor máximo retirado por unidad virtual (por defecto 0)\n"
          "  --load FILE --save FILE  guardar/cargar trayectoria\n"
          "  --scenario ID         escenario guiado o experimental (ver --help o docs)\n"
          "  --csv FILE --every N   métricas periódicas (también inicial/final)\n"
          "  --snapshots DIR       guardar muestras .life en un directorio existente\n"
          "  --disturb N --disturb-at T  romper hasta N enlaces antes del tick T\n"
          "  --seed-structure NAME --structure-size N  estructura inicial controlada: ring o chain\n"
          "  --track-csv FILE      seguimiento observacional de una estructura por muestra\n"
          "  --track-site X,Y      sitio enlazado inicial para el seguimiento (si no hay estructura sembrada)\n"
          "  --check               validar balance en cada paso\n"
          "  --profile             tiempos CPU por fase\n"
          "  --graphics-info        listar controladores SDL compilados\n"
          "  --video-driver auto|wayland|x11  elegir sistema de ventanas\n"
          "  --renderer auto|software         elegir renderizador\n"
          "  --fps N                límite de pantalla, 15..240 (60)\n"
          "  --ui-frames N          cerrar la ventana tras N fotogramas (pruebas)\n",f);
}
static bool number(const char *s, uint64_t max, uint64_t *out) {
    if (!s || !*s || *s=='-' || *s=='+') return false;
    for (const char *p=s;*p;++p) if (*p<'0' || *p>'9') return false;
    errno=0;
    char *end=NULL;
    uintmax_t v=strtoumax(s,&end,10);
    if (errno || *end || v>max) return false;
    *out=(uint64_t)v; return true;
}
static void csv_header(FILE *f) {
    fputs("tick,mass,composition_a,composition_b,energy,heat,bonds,replicators,groups,largest,bonded_sites,births,mutations,deaths,energy_in,energy_out,hash,exposure_0,offspring_0,exposure_1,offspring_1,exposure_2,offspring_2,exposure_3,offspring_3,structural_copies,d_sites,charge,cycles,branched,branch_events,charge_events,discharge_events,relax_events,charge_bonds,paid_moves,paid_move_sites,ring_groups,tree_groups,branched_groups,max_degree,diverse_signatures,groups_size2,groups_size3,groups_size4,groups_size5,groups_size6_10,groups_size11_20,groups_size21_50,groups_size51plus,type_changes,bond_changes,charge_reverse,charge_structural,charge_to_internal,heat_to_internal,internal_to_charge,internal_to_heat,charge_to_heat,heat_to_bonds,charge_to_bonds,bond_to_heat,heat_to_structure,charge_to_structure,rewire_events,carry_events,carried_charge_units,engine_events_total,usable_chemical,boundary_edges,reservoir,reservoir_initial,reservoir_inflow,reservoir_supplied,external_inflow_units,external_supply_units,supply_events,heat_max,diffusion_events,wall_blocked_edges,permeable_boundary_edges,interior_regions,exterior_regions,interior_sites,exterior_sites,interior_heat,exterior_heat,largest_interior,heat_sink_events,heat_sink_units,periodic_regions,periodic_sites,periodic_heat,supply_attempts,supply_rejected_zone,supply_rejected_full,supply_rejected_ineligible,struct_incorporations,struct_releases,struct_transmutes,struct_events,bond_energy,bond_prop_formations,bond_prop_breaks,energy_shares,supply_rejected_bonded\n",f);
}
static uint64_t usable_chemical(const LifeWorld *w) {
    uint64_t sum = 0;
    for (size_t i = 0; i < w->count; ++i) {
        const LifeSite *s = &w->sites[i];
        if (s->type < LIFE_TYPE_COUNT) {
            sum += life_types[s->type].internal;
            sum += s->charge;
        }
    }
    return sum;
}
static bool sample(FILE *f, LifeWorld *w, uint8_t *prev_type, uint8_t *prev_bonds,
                   bool *have_prev) {
    LifeTotals t=life_totals(w);
    LifeGroups g;
    if (!life_groups(w,&g)) return false;
    LifeCounters c;
    life_counters_get(w, &c);
    uint32_t heat_max = 0;
    for (size_t i = 0; i < w->count; ++i)
        if (w->sites[i].heat > heat_max) heat_max = w->sites[i].heat;
    const LifeHistory *h=&w->history;
    uint64_t type_changes = 0, bond_changes = 0;
    if (*have_prev) {
        for (size_t i = 0; i < w->count; ++i) {
            type_changes += w->sites[i].type != prev_type[i];
            bond_changes += w->sites[i].bonds != prev_bonds[i];
        }
    }
    for (size_t i = 0; i < w->count; ++i) {
        prev_type[i] = w->sites[i].type;
        prev_bonds[i] = w->sites[i].bonds;
    }
    *have_prev = true;
    int written=fprintf(f,"%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64
        ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64
        ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%016" PRIx64 ,
        h->tick,t.mass,t.a,t.b,t.energy,t.heat,t.bonds,t.replicators,g.groups,g.largest,
        g.bonded_sites,h->births,h->mutations,h->deaths,h->energy_in,h->energy_out,life_hash(w));
    if (written<0) return false;
    for (unsigned g=0;g<4;++g)
        if (fprintf(f,",%" PRIu64 ",%" PRIu64,h->exposure[g],h->offspring[g])<0) return false;
    if (fprintf(f,",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64
                ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64
                ",%" PRIu64 ",%" PRIu64,
                c.events[LIFE_EVENT_STRUCT_COPY], t.d, t.charge, g.cycles, g.branched,
                c.events[LIFE_EVENT_BRANCH], c.events[LIFE_EVENT_CHARGE],
                c.events[LIFE_EVENT_DISCHARGE], c.events[LIFE_EVENT_RELAX],
                c.charge_to_bond, c.paid_group_moves, c.paid_group_sites)<0) return false;
    if (fprintf(f,",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64
                ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64
                ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64,
                g.ring_groups, g.tree_groups, g.branched_groups, g.max_degree,
                g.diverse_signatures,
                g.size_hist[0], g.size_hist[1], g.size_hist[2], g.size_hist[3],
                g.size_hist[4], g.size_hist[5], g.size_hist[6], g.size_hist[7],
                type_changes, bond_changes)<0) return false;
    if (fprintf(f,",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64
                ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64
                ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64
                ",%" PRIu64 ",%" PRIu64,
                c.reverse_charge_events, c.charge_to_structure, c.charge_to_internal,
                c.heat_to_internal, c.internal_to_charge, c.internal_to_heat,
                c.charge_to_heat, c.heat_to_bond, c.charge_to_bond, c.bond_to_heat,
                c.heat_to_structure, c.charge_to_structure,
                c.events[LIFE_EVENT_REWIRE], c.events[LIFE_EVENT_CARRY],
                c.carried_charge_units, c.total, usable_chemical(w)) < 0) return false;
    if (fprintf(f,",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64
                ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu32 ",%" PRIu64,
                g.boundary_edges, w->external.reservoir,
                w->external.initial_reservoir, w->external.inflow,
                w->external.supplied, c.external_inflow_units,
                c.external_supply_units,
                c.events[LIFE_EVENT_SUPPLY], heat_max,
                c.events[LIFE_EVENT_DIFFUSION]) < 0) return false;
    if (fprintf(f,",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64
                ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64
                ",%" PRIu64,
                g.wall_blocked_edges, g.permeable_boundary_edges,
                g.interior_regions, g.exterior_regions,
                g.interior_sites, g.exterior_sites,
                g.interior_heat, g.exterior_heat, g.largest_interior,
                c.events[LIFE_EVENT_HEAT_SINK], c.heat_sink_units) < 0) return false;
    if (fprintf(f,",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64
                ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64
                ",%" PRIu64,
                g.periodic_regions, g.periodic_sites, g.periodic_heat,
                c.supply_attempts, c.supply_rejected_zone, c.supply_rejected_full,
                c.supply_rejected_ineligible, c.struct_incorporations,
                c.struct_releases, c.struct_transmutes,
                c.events[LIFE_EVENT_INCORPORATE] + c.events[LIFE_EVENT_RELEASE] +
                c.events[LIFE_EVENT_TRANSMUTE]) < 0) return false;
    if (fprintf(f,",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64,
                t.bond_energy, c.bond_props_formations, c.bond_props_breaks,
                c.energy_shares, c.supply_rejected_bonded) < 0) return false;
    return fputc('\n',f)!=EOF;
}
static bool snapshot(const char *dir, const LifeWorld *w) {
    if (!dir) return true;
    char path[4096];
    int n=snprintf(path,sizeof path,"%s/%020" PRIu64 ".life",dir,w->history.tick);
    return n>0 && (size_t)n<sizeof path && life_save(w,path);
}
/* Place a controlled, bonded initial structure in an otherwise empty world.
   Used by maintenance experiments; bonds and types are set directly so the
   initial ledger reflects a designed condition, not an accumulated process. */
static bool seed_structure(LifeWorld *w, const char *kind, uint64_t size) {
    uint32_t N = (uint32_t)size;
    uint32_t width = w->config.width, height = w->config.height;
    if (!kind || N < 2 || N > width || N > height) return false;
    /* World creation has no bonds, so overwriting the target cells is safe;
       the initial ledger is recomputed after seeding. */
    if (!strcmp(kind, "ring")) {
        if (N < 3) return false;
        uint32_t x0 = (width - N) / 2u, y0 = (height - N) / 2u;
        for (uint32_t dy = 0; dy < N; ++dy) for (uint32_t dx = 0; dx < N; ++dx) {
            if (dx != 0 && dx != N - 1 && dy != 0 && dy != N - 1) continue;
            w->sites[(size_t)(y0 + dy) * width + x0 + dx] =
                (LifeSite){.type = LIFE_C, .heat = 0};
        }
        for (uint32_t dy = 0; dy < N; ++dy) for (uint32_t dx = 0; dx < N; ++dx) {
            if (dx != 0 && dx != N - 1 && dy != 0 && dy != N - 1) continue;
            size_t i = (size_t)(y0 + dy) * width + x0 + dx;
            if (dy == 0 || dy == N - 1) {
                if (dx + 1 < N) {
                    w->sites[i].bonds |= LIFE_E;
                    w->sites[i + 1].bonds |= LIFE_W;
                }
            }
            if (dx == 0 || dx == N - 1) {
                if (dy + 1 < N) {
                    w->sites[i].bonds |= LIFE_S;
                    w->sites[i + width].bonds |= LIFE_N;
                }
            }
        }
    } else if (!strcmp(kind, "chain")) {
        uint32_t x0 = (width - N) / 2u, y = height / 2u;
        for (uint32_t dx = 0; dx < N; ++dx)
            w->sites[(size_t)y * width + x0 + dx] =
                (LifeSite){.type = LIFE_C, .heat = 0};
        for (uint32_t dx = 0; dx < N; ++dx) {
            LifeSite *s = &w->sites[(size_t)y * width + x0 + dx];
            if (dx + 1 < N) s->bonds |= LIFE_E;
            if (dx > 0) s->bonds |= LIFE_W;
        }
    } else {
        return false;
    }
    return true;
}
static void disturb(LifeWorld *w, uint64_t limit) {
    uint64_t broken=0;
    size_t start=(size_t)(w->history.tick % w->count);
    for (size_t k=0;k<w->count && broken<limit;++k) {
        size_t i=(start+k)%w->count;
        if ((w->sites[i].bonds & LIFE_E) && life_break_bond(w,i,LIFE_E)) ++broken;
        if (broken<limit && (w->sites[i].bonds & LIFE_S) && life_break_bond(w,i,LIFE_S)) ++broken;
    }
    fprintf(stderr,"disturb tick=%" PRIu64 " broken=%" PRIu64 "\n",w->history.tick,broken);
}
static double seconds(void) {
    struct timespec t;
    if (timespec_get(&t,TIME_UTC)!=TIME_UTC) return 0;
    return (double)t.tv_sec+(double)t.tv_nsec/1e9;
}
static uint64_t world_heap_bytes(const LifeWorld *w) {
    uint64_t bytes=(uint64_t)w->count*sizeof *w->sites;
    if (w->lineage) bytes+=(uint64_t)w->count*sizeof *w->lineage;
    if (w->parent) bytes+=(uint64_t)w->count*sizeof *w->parent;
    if (w->born) bytes+=(uint64_t)w->count*sizeof *w->born;
    if (w->snapshot) bytes+=w->count;
    if (w->visited) bytes+=w->count;
    if (w->queue) bytes+=(uint64_t)w->count*sizeof *w->queue;
    if (w->region_class) bytes+=w->count;
    return bytes;
}
static unsigned long peak_rss_kib(void) {
#ifdef __linux__
    FILE *f=fopen("/proc/self/status","r");
    if (f) {
        char line[256]; unsigned long value=0;
        while (fgets(line,sizeof line,f)) {
            if (sscanf(line,"VmHWM: %lu kB",&value)==1) { fclose(f); return value; }
        }
        fclose(f);
    }
#endif
    return 0;
}
static void track_header(FILE *f) {
    fputs("tick,track_id,active,size,bonds,cycles,a,b,c,d,charge,heat,internal,energy,bond_energy,splits,merges,moves,family_active,primary_active,root_active,family_size,last_active_tick,family_bonds,family_a,family_b,family_c,family_d,family_charge,family_heat,family_internal,family_energy,family_bond_energy,"
          "root_size,root_bonds,root_cycles,root_a,root_b,root_c,root_d,root_charge,root_heat,root_internal,root_energy,root_bond_energy,"
          "descendant_active,descendant_size,descendant_bonds,descendant_a,descendant_b,descendant_c,descendant_d,descendant_charge,descendant_heat,descendant_internal,descendant_energy,descendant_bond_energy\n", f);
}
static bool track_sample(FILE *f, const LifeTracker *tr, const LifeWorld *w) {
    const LifeTrackInfo *cur = life_tracker_current(tr);
    const LifeTrackInfo *prim = tr->primary_id ? life_tracker_info(tr, tr->primary_id) : NULL;
    const LifeTrackInfo *root = life_tracker_info(tr, tr->root_id);
    bool root_active = root && root->active;
    unsigned family_active = 0;
    uint64_t family_size = 0, family_bonds = 0;
    uint64_t family_counts[LIFE_TYPE_COUNT] = {0};
    uint64_t family_charge = 0, family_heat = 0, family_internal = 0;
    uint64_t family_energy = 0, family_bond_energy = 0;
    unsigned desc_active = 0;
    uint64_t desc_size = 0, desc_bonds = 0;
    uint64_t desc_counts[LIFE_TYPE_COUNT] = {0};
    uint64_t desc_charge = 0, desc_heat = 0, desc_internal = 0;
    uint64_t desc_energy = 0, desc_bond_energy = 0;
    for (size_t k = 0; k < tr->info_count; ++k) {
        const LifeTrackInfo *info = &tr->infos[k];
        if (!info->active || !info->family) continue;
        ++family_active;
        family_size += info->size;
        family_bonds += info->bonds;
        for (unsigned t = 0; t < LIFE_TYPE_COUNT; ++t)
            family_counts[t] += info->counts[t];
        family_charge += info->charge;
        family_heat += info->heat;
        family_internal += info->internal;
        family_energy += info->energy;
        family_bond_energy += info->bond_energy;
        if (info->id != tr->root_id) {
            ++desc_active;
            desc_size += info->size;
            desc_bonds += info->bonds;
            for (unsigned t = 0; t < LIFE_TYPE_COUNT; ++t)
                desc_counts[t] += info->counts[t];
            desc_charge += info->charge;
            desc_heat += info->heat;
            desc_internal += info->internal;
            desc_energy += info->energy;
            desc_bond_energy += info->bond_energy;
        }
    }
    uint32_t root_size = 0, root_bonds = 0, root_cycles = 0;
    uint32_t root_counts[LIFE_TYPE_COUNT] = {0};
    uint64_t root_charge = 0, root_heat = 0, root_internal = 0;
    uint64_t root_energy = 0, root_bond_energy = 0;
    if (root_active) {
        root_size = root->size; root_bonds = root->bonds; root_cycles = root->cycles;
        for (unsigned t = 0; t < LIFE_TYPE_COUNT; ++t)
            root_counts[t] = root->counts[t];
        root_charge = root->charge; root_heat = root->heat;
        root_internal = root->internal; root_energy = root->energy;
        root_bond_energy = root->bond_energy;
    }
    int root_flag = root_active ? 1 : 0;
    if (cur) {
        return fprintf(f, "%" PRIu64 ",%u,%d,%u,%u,%u,%u,%u,%u,%u,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%u,%u,%u,%u,%d,%d,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ","
            "%u,%u,%u,%u,%u,%u,%u,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ","
            "%u,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 "\n",
            w->history.tick, cur->id, cur->active, cur->size, cur->bonds, cur->cycles,
            cur->counts[LIFE_A], cur->counts[LIFE_B], cur->counts[LIFE_C], cur->counts[LIFE_D],
            cur->charge, cur->heat, cur->internal, cur->energy, cur->bond_energy,
            cur->splits, cur->merges, cur->moves, family_active,
            prim && prim->active, root_flag, family_size,
            tr->last_active_tick,
            family_bonds, family_counts[LIFE_A], family_counts[LIFE_B],
            family_counts[LIFE_C], family_counts[LIFE_D], family_charge,
            family_heat, family_internal, family_energy, family_bond_energy,
            root_size, root_bonds, root_cycles, root_counts[LIFE_A], root_counts[LIFE_B],
            root_counts[LIFE_C], root_counts[LIFE_D], root_charge, root_heat,
            root_internal, root_energy, root_bond_energy,
            desc_active, desc_size, desc_bonds, desc_counts[LIFE_A], desc_counts[LIFE_B],
            desc_counts[LIFE_C], desc_counts[LIFE_D], desc_charge, desc_heat,
            desc_internal, desc_energy, desc_bond_energy) >= 0;
    }
    return fprintf(f, "%" PRIu64 ",0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,%u,0,%d,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ","
                   "%u,%u,%u,%u,%u,%u,%u,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ","
                   "%u,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 "\n",
                   w->history.tick, family_active, root_flag, family_size,
                   tr->last_active_tick,
                   family_bonds, family_counts[LIFE_A], family_counts[LIFE_B],
                   family_counts[LIFE_C], family_counts[LIFE_D], family_charge,
                   family_heat, family_internal, family_energy, family_bond_energy,
                   root_size, root_bonds, root_cycles, root_counts[LIFE_A], root_counts[LIFE_B],
                   root_counts[LIFE_C], root_counts[LIFE_D], root_charge, root_heat,
                   root_internal, root_energy, root_bond_energy,
                   desc_active, desc_size, desc_bonds, desc_counts[LIFE_A], desc_counts[LIFE_B],
                   desc_counts[LIFE_C], desc_counts[LIFE_D], desc_charge, desc_heat,
                   desc_internal, desc_energy, desc_bond_energy) >= 0;
}
int main(int argc, char **argv) {
    LifeConfig c=life_default_config();
    uint64_t seed=42, steps=1000, every=100, ui_frames=0;
    const char *load=NULL,*save=NULL,*csv=NULL,*snapshots=NULL,*scenario=NULL;
    int scenario_index=-1;
    uint64_t disturb_count=0, disturb_at=0;
    bool has_disturb=false, has_disturb_at=false;
    const char *seed_struct=NULL; uint64_t seed_size=0;
    const char *track_csv=NULL; bool has_track_site=false; uint64_t track_x=0, track_y=0;
    bool headless=false, check=false, profile=false, config_changed=false;
    bool open_energy=false, xfer_set=false, period_set=false, sink_zone_set=false;
    bool graphics_info=false, ui_options_set=false;
    const char *video_driver=NULL;
    unsigned fps=60;
    bool software=false;
    uint8_t *prev_type = NULL, *prev_bonds = NULL;
    bool have_prev = false;
    FILE *f = NULL, *tf = NULL;
    for (int i=1;i<argc;++i) {
        const char *a=argv[i];
        if (!strcmp(a,"--help") || !strcmp(a,"-h")) { usage(stdout); return 0; }
        if (!strcmp(a,"--graphics-info")) { graphics_info=true; continue; }
        if (!strcmp(a,"--headless")) { headless=true; continue; }
        if (!strcmp(a,"--check")) { check=true; continue; }
        if (!strcmp(a,"--profile")) { profile=true; continue; }
        if (!strcmp(a,"--collective")) {
            c.phases |= LIFE_COLLECTIVE; config_changed=true; continue;
        }
        if (!strcmp(a,"--structural-copy")) {
            c.phases |= LIFE_STRUCT_COPY; config_changed=true; continue;
        }
        if (!strcmp(a,"--extended")) {
            c.phases |= LIFE_EXTENDED; config_changed=true; continue;
        }
        if (!strcmp(a,"--carried")) {
            c.phases |= LIFE_EXTENDED | LIFE_CARRIED; config_changed=true; continue;
        }
        if (!strcmp(a,"--reorganize")) {
            c.phases |= LIFE_REORGANIZE; config_changed=true; continue;
        }
        if (!strcmp(a,"--compartments")) {
            c.phases |= LIFE_COMPARTMENTS; config_changed=true; continue;
        }
        if (!strcmp(a,"--open-energy")) {
            c.phases |= LIFE_EXTENDED | LIFE_OPEN_ENERGY;
            open_energy=true; config_changed=true; continue;
        }
        if (!strcmp(a,"--spatial-energy")) {
            c.phases |= LIFE_EXTENDED | LIFE_OPEN_ENERGY | LIFE_SPATIAL_ENERGY;
            open_energy=true; config_changed=true; continue;
        }
        if (!strcmp(a,"--supply-targeted")) {
            c.phases |= LIFE_EXTENDED | LIFE_OPEN_ENERGY | LIFE_SPATIAL_ENERGY |
                        LIFE_SUPPLY_TARGETED;
            open_energy=true; config_changed=true; continue;
        }
        if (!strcmp(a,"--supply-free-only")) {
            c.phases |= LIFE_EXTENDED | LIFE_OPEN_ENERGY | LIFE_SUPPLY_FREE_ONLY;
            open_energy=true; config_changed=true; continue;
        }
        if (!strcmp(a,"--structural-chem")) {
            c.phases |= LIFE_EXTENDED | LIFE_STRUCT_CHEM;
            config_changed=true; continue;
        }
        if (!strcmp(a,"--bond-props")) {
            c.phases |= LIFE_EXTENDED | LIFE_BOND_PROPS;
            config_changed=true; continue;
        }
        if (!strcmp(a,"--bond-accounting")) {
            c.phases |= LIFE_EXTENDED | LIFE_BOND_PROPS | LIFE_STRUCT_CHEM |
                        LIFE_BOND_ACCOUNTING;
            config_changed=true; continue;
        }
        if (!strcmp(a,"--no-transport") || !strcmp(a,"--no-diffusion") ||
            !strcmp(a,"--no-reactions") || !strcmp(a,"--no-bonds")) {
            unsigned bit=!strcmp(a,"--no-transport")?LIFE_TRANSPORT:
                !strcmp(a,"--no-diffusion")?LIFE_DIFFUSION:
                !strcmp(a,"--no-reactions")?LIFE_REACTIONS:LIFE_BONDS;
            c.phases &= ~bit; config_changed=true; continue;
        }
        if (i+1>=argc) { fprintf(stderr,"Falta valor para %s\n",a); return 2; }
        const char *v=argv[++i]; uint64_t n=0;
        if (!strcmp(a,"--load")) load=v;
        else if (!strcmp(a,"--save")) save=v;
        else if (!strcmp(a,"--csv")) csv=v;
        else if (!strcmp(a,"--snapshots")) snapshots=v;
        else if (!strcmp(a,"--scenario")) {
            scenario=v;
            scenario_index=life_scenario_find(v);
            if (scenario_index<0) goto bad;
        }
        else if (!strcmp(a,"--seed-structure")) {
            if (strcmp(v,"ring") && strcmp(v,"chain")) goto bad;
            seed_struct=v; config_changed=true;
        }
        else if (!strcmp(a,"--track-csv")) {
            track_csv=v; config_changed=true;
        }
        else if (!strcmp(a,"--track-site")) {
            unsigned tx=0, ty=0; char extra=0;
            if (sscanf(v,"%u,%u%c",&tx,&ty,&extra)!=2) goto bad;
            has_track_site=true; track_x=tx; track_y=ty;
        }
        else if (!strcmp(a,"--video-driver")) {
            if (!strcmp(v,"auto")) video_driver=NULL;
            else if (!strcmp(v,"wayland") || !strcmp(v,"x11")) video_driver=v;
            else goto bad;
            ui_options_set=true;
        } else if (!strcmp(a,"--renderer")) {
            if (!strcmp(v,"auto")) software=false;
            else if (!strcmp(v,"software")) software=true;
            else goto bad;
            ui_options_set=true;
        }
        else if (!strcmp(a,"--mode")) {
            if (!strcmp(v,"dispersed")) c.mode=LIFE_DISPERSED;
            else if (!strcmp(v,"control")) c.mode=LIFE_CONTROL;
            else goto bad;
            config_changed=true;
        } else if (!strcmp(a,"--boundary")) {
            if (!strcmp(v,"periodic")) c.boundary=LIFE_PERIODIC;
            else if (!strcmp(v,"closed")) c.boundary=LIFE_CLOSED;
            else goto bad;
            config_changed=true;
        } else if (!strcmp(a,"--supply-mode")) {
            if (!strcmp(v,"finite")) c.ext_mode=LIFE_EXT_FINITE;
            else if (!strcmp(v,"constant")) c.ext_mode=LIFE_EXT_CONSTANT;
            else if (!strcmp(v,"variable")) c.ext_mode=LIFE_EXT_VARIABLE;
            else goto bad;
            c.phases |= LIFE_EXTENDED | LIFE_OPEN_ENERGY;
            open_energy=true; config_changed=true;
        } else if (!strcmp(a,"--supply-zone")) {
            if (!strcmp(v,"all")) c.supply_zone=LIFE_ZONE_ALL;
            else if (!strcmp(v,"left")) c.supply_zone=LIFE_ZONE_LEFT;
            else if (!strcmp(v,"right")) c.supply_zone=LIFE_ZONE_RIGHT;
            else if (!strcmp(v,"center")) c.supply_zone=LIFE_ZONE_CENTER;
            else if (!strcmp(v,"border")) c.supply_zone=LIFE_ZONE_BORDER;
            else goto bad;
            c.phases |= LIFE_EXTENDED | LIFE_OPEN_ENERGY | LIFE_SPATIAL_ENERGY;
            open_energy=true; config_changed=true;
        } else if (!strcmp(a,"--sink-zone")) {
            if (!strcmp(v,"none")) c.sink_zone=LIFE_SINK_NONE;
            else if (!strcmp(v,"right")) c.sink_zone=LIFE_SINK_RIGHT;
            else if (!strcmp(v,"center")) c.sink_zone=LIFE_SINK_CENTER;
            else if (!strcmp(v,"border")) c.sink_zone=LIFE_SINK_BORDER;
            else goto bad;
            sink_zone_set=true;
            if (c.sink_zone != LIFE_SINK_NONE) {
                c.phases |= LIFE_EXTENDED | LIFE_OPEN_ENERGY | LIFE_SPATIAL_ENERGY;
                open_energy=true;
            }
            config_changed=true;
        } else {
            if (!number(v,UINT64_MAX,&n)) goto bad;
            if (!strcmp(a,"--steps")) steps=n;
            else if (!strcmp(a,"--structure-size") && n>=2 && n<=LIFE_MAX_DIM) {
                seed_size=n; config_changed=true;
            }
            else if (!strcmp(a,"--disturb")) { disturb_count=n; has_disturb=true; }
            else if (!strcmp(a,"--disturb-at")) { disturb_at=n; has_disturb_at=true; }
            else if (!strcmp(a,"--every") && n) every=n;
            else if (!strcmp(a,"--ui-frames") && n) ui_frames=n;
            else if (!strcmp(a,"--fps") && n>=15 && n<=240) { fps=(unsigned)n; ui_options_set=true; }
            else if (!strcmp(a,"--seed")) { seed=n; config_changed=true; }
            else if (!strcmp(a,"--width") && n<=LIFE_MAX_DIM) { c.width=(uint32_t)n; config_changed=true; }
            else if (!strcmp(a,"--height") && n<=LIFE_MAX_DIM) { c.height=(uint32_t)n; config_changed=true; }
            else if (!strcmp(a,"--density") && n<=1000) { c.density=(uint32_t)n; config_changed=true; }
            else if (!strcmp(a,"--heat") && n<=1000000) { c.heat=(uint32_t)n; config_changed=true; }
            else if (!strcmp(a,"--mutation") && n<=1000) { c.mutation=(uint32_t)n; config_changed=true; }
            else if (!strcmp(a,"--substeps") && (n==1 || n==2 || n==4)) { c.substeps=(uint32_t)n; config_changed=true; }
            else if (!strcmp(a,"--flux") && n<=1000000) { c.flux=(uint32_t)n; config_changed=true; }
            else if (!strcmp(a,"--reservoir") && n<=UINT32_MAX) {
                c.ext_stock=(uint32_t)n; c.phases|=LIFE_EXTENDED|LIFE_OPEN_ENERGY;
                open_energy=true; config_changed=true;
            }
            else if (!strcmp(a,"--supply-rate") && n<=1000000) {
                c.ext_rate=(uint32_t)n; c.phases|=LIFE_EXTENDED|LIFE_OPEN_ENERGY;
                open_energy=true; config_changed=true;
            }
            else if (!strcmp(a,"--supply-period") && n>=1 && n<=1000000) {
                c.ext_period=(uint32_t)n; period_set=true;
                c.phases|=LIFE_EXTENDED|LIFE_OPEN_ENERGY;
                open_energy=true; config_changed=true;
            }
            else if (!strcmp(a,"--supply-xfer") && n<=4096) {
                c.ext_xfer=(uint32_t)n; xfer_set=true;
                c.phases|=LIFE_EXTENDED|LIFE_OPEN_ENERGY;
                open_energy=true; config_changed=true;
            }
            else if (!strcmp(a,"--sink-rate") && n<=1000000) {
                c.sink_rate=(uint32_t)n;
                c.phases|=LIFE_EXTENDED|LIFE_OPEN_ENERGY|LIFE_SPATIAL_ENERGY;
                open_energy=true; config_changed=true;
            }
            else goto bad;
        }
        continue;
bad:    fprintf(stderr,"Argumento inválido: %s %s\n",a,v); return 2;
    }
    if (graphics_info) {
#ifdef LIFE_SDL
        return life_graphics_info();
#else
        fputs("Este ejecutable se compiló sin SDL3. Recompile con -DLIFE_REQUIRE_SDL=ON.\n",stderr);
        return 1;
#endif
    }
    if (open_energy) {
        if (!xfer_set && c.ext_xfer == 0) c.ext_xfer = 1;
        if (!period_set && c.ext_period == 0) c.ext_period = 100;
    }
    if ((c.phases & LIFE_SPATIAL_ENERGY) && c.sink_rate &&
        !sink_zone_set && c.sink_zone == LIFE_SINK_NONE)
        c.sink_zone = LIFE_SINK_RIGHT;
    if (has_disturb != has_disturb_at) {
        fputs("--disturb requiere --disturb-at y viceversa\n",stderr); return 2;
    }
    if (!!seed_struct != (seed_size != 0)) {
        fputs("--seed-structure requiere --structure-size y viceversa\n",stderr); return 2;
    }
    if (seed_struct && c.mode == LIFE_CONTROL) {
        fputs("--seed-structure requiere modo disperso\n",stderr); return 2;
    }
    if (track_csv && !headless) {
        fputs("--track-csv requiere --headless\n",stderr); return 2;
    }
    if (has_track_site && !track_csv) {
        fputs("--track-site requiere --track-csv\n",stderr); return 2;
    }
    if (track_csv && seed_struct && has_track_site) {
        fputs("--track-site no se combina con --seed-structure\n",stderr); return 2;
    }
    if (track_csv && !seed_struct && !has_track_site) {
        fputs("--track-csv requiere --seed-structure o --track-site\n",stderr); return 2;
    }
    if (load && config_changed) {
        fputs("--load no admite cambios de configuración o semilla\n",stderr); return 2;
    }
    if (scenario && (load || config_changed)) {
        fputs("--scenario no admite --load ni cambios de configuración o semilla\n",stderr); return 2;
    }
    LifeWorld w={0};
    bool created=scenario_index>=0 ? life_scenario_create(&w,scenario_index)
        : load ? life_load(&w,load) : life_world_create(&w,&c,seed);
    if (!created) {
        fputs("No se pudo crear o cargar el mundo\n",stderr); return 1;
    }
    if (seed_struct) {
        if (!seed_structure(&w, seed_struct, seed_size)) {
            fputs("No se pudo sembrar la estructura inicial\n",stderr); return 1;
        }
        LifeTotals t = life_totals(&w);
        w.history.initial_energy = t.energy;
        w.history.initial_mass = t.mass;
        w.history.initial_a = t.a;
        w.history.initial_b = t.b;
        if (!life_validate(&w) || !life_balanced(&w)) {
            fputs("Estructura inicial inválida\n",stderr); return 1;
        }
    }
    LifeTracker tracker;
    life_tracker_init(&tracker);
    bool tracker_on = false;
    if (track_csv) {
        size_t target = SIZE_MAX;
        if (seed_struct) {
            for (size_t k = 0; k < w.count; ++k)
                if (w.sites[k].bonds) { target = k; break; }
        } else if (has_track_site && track_x < w.config.width &&
                   track_y < w.config.height) {
            target = (size_t)track_y * w.config.width + track_x;
        }
        if (target == SIZE_MAX || target >= w.count ||
            !life_tracker_begin(&tracker, &w, target)) {
            fputs("No se pudo iniciar el seguimiento estructural\n",stderr);
            life_tracker_free(&tracker);
            life_world_destroy(&w);
            return 1;
        }
        tracker_on = true;
    }
    int result=0;
    if ((ui_frames || ui_options_set) && headless) {
        fputs("Las opciones gráficas requieren la interfaz SDL3 y una ventana.\n",stderr);
        result=2; goto finish;
    }
#ifndef LIFE_SDL
    if (ui_frames || ui_options_set) {
        fputs("Este ejecutable no incluye SDL3\n",stderr);
        result=2; goto finish;
    }
#endif
#ifdef LIFE_SDL
    if (!headless) {
        if (csv || profile || check || snapshots || has_disturb) {
            fputs("Use --headless con --csv, --profile o --check\n",stderr); result=2;
        } else {
            LifeUiOptions options={video_driver,fps,software,ui_frames,scenario,load,
                                   !scenario && (config_changed || load!=NULL)};
            result=life_ui(&w,&options);
        }
        goto finish;
    }
#else
    (void)headless; (void)video_driver; (void)fps; (void)software;
#endif
    if (track_csv) {
        tf=fopen(track_csv,"w");
        if (!tf) { perror(track_csv); result=1; life_tracker_free(&tracker); goto finish; }
        track_header(tf);
        if (!track_sample(tf,&tracker,&w)) { result=1; life_tracker_free(&tracker); fclose(tf); goto finish; }
    }
    if (!snapshot(snapshots,&w)) { fputs("No se pudo guardar la muestra inicial\n",stderr); result=1; goto finish; }
    if (csv) {
        prev_type = calloc(w.count, 1);
        prev_bonds = calloc(w.count, 1);
        if (!prev_type || !prev_bonds) {
            fputs("Sin memoria para las métricas estructurales\n", stderr);
            result = 1; goto finish;
        }
        f=fopen(csv,"w");
        if (!f) { perror(csv); result=1; goto finish; }
        csv_header(f);
        if (!sample(f,&w,prev_type,prev_bonds,&have_prev)) { result=1; goto close_csv; }
    }
    LifeProfile p={0};
    double start=seconds(), tracker_seconds=0;
    uint64_t done=0;
    for (;done<steps;) {
        if (has_disturb && w.history.tick==disturb_at) disturb(&w,disturb_count);
        if (!life_step(&w,profile?&p:NULL)) { result=1; break; }
        ++done;
        if (check && (!life_validate(&w) || !life_balanced(&w))) {
            fprintf(stderr,"Balance inválido en tick %" PRIu64 "\n",w.history.tick);
            result=1; break;
        }
        if (tracker_on) {
            double t0=seconds();
            life_tracker_advance(&tracker,&w);
            tracker_seconds += seconds()-t0;
        }
        if (done%every==0 || done==steps) {
            if ((tf && !track_sample(tf,&tracker,&w)) ||
                (f && !sample(f,&w,prev_type,prev_bonds,&have_prev)) ||
                !snapshot(snapshots,&w)) {
                fputs("No se pudo escribir la muestra\n",stderr); result=1; break;
            }
        }
    }
    double elapsed=seconds()-start;
    if (!life_validate(&w) || !life_balanced(&w)) result=1;
    LifeTotals t=life_totals(&w);
    printf("tick=%" PRIu64 " mass=%" PRIu64 " energy=%" PRIu64
        " replicators=%" PRIu64 " births=%" PRIu64 " hash=%016" PRIx64
        " balanced=%s seconds=%.6f steps_per_second=%.2f\n",
        w.history.tick,t.mass,t.energy,t.replicators,w.history.births,life_hash(&w),
        life_balanced(&w)?"yes":"no",elapsed,elapsed>0?(double)done/elapsed:0);
    if (profile) printf("cpu_seconds transport=%.6f diffusion=%.6f chemistry=%.6f bonds=%.6f control=%.6f extended=%.6f reorganization=%.6f collective=%.6f structural_copy=%.6f external=%.6f spatial=%.6f structural_chem=%.6f bond_props=%.6f\n",
        p.transport,p.diffusion,p.chemistry,p.bonds,p.control,p.extended,
        p.reorganization,p.collective,p.structural_copy,p.external,p.spatial,
        p.structural_chem, p.bond_props);
    if (profile && tracker_on)
        printf("tracker_seconds=%.6f\n", tracker_seconds);
    if (profile) printf("heap_world_bytes=%" PRIu64 " rss_hwm_kib=%lu\n",
        world_heap_bytes(&w),peak_rss_kib());
close_csv:
    if (f && fclose(f)!=0) { perror("CSV"); result=1; }
finish:
    if (tf && fclose(tf)!=0) { perror("track CSV"); result=1; }
    life_tracker_free(&tracker);
    free(prev_type); free(prev_bonds);
    if (!result && save && !life_save(&w,save)) { fprintf(stderr,"No se pudo guardar %s\n",save); result=1; }
    life_world_destroy(&w);
    return result;
}
