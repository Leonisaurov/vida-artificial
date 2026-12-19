#include "alt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(FILE *f) {
    fputs("alt-sim: segundo motor fisico-quimico experimental (fase 18)\n"
          "Uso: alt-sim [--mode A|B|C|D] [--size N] [--steps N] [--seed N]\n"
          "  [--density 0..1000] [--heat N] [--charge N] [--every N]\n"
          "  [--budget N] [--supply-rate N] [--supply-period N]\n"
          "  [--sink-rate N] [--sink-period N] [--barrier-form N]\n"
          "  [--barrier-break N] [--form N] [--break N] [--rotate N]\n"
          "  [--move N] [--group N] [--chem N] [--share N] [--diffuse N]\n"
          "  [--no-arms] [--no-affinity] [--legacy-valence] [--no-chem]\n"
          "  [--no-transport] [--no-thermal] [--no-group-move]\n"
          "  [--allow-bonded-supply] [--supply-excite] [--no-struct]\n"
          "  [--active-cost N]\n"
          "  [--supply-zone all|left|right]\n"
          "  [--no-step-audit] [--no-sample] [--observe-ids]\n"
          "  [--disturb-at N --disturb-count K]\n"
          "  [--selective] [--no-selective] [--alignment] [--no-alignment]\n"
          "  [--catalysis] [--no-catalysis] [--no-supply] [--no-sink]\n"
          "  [--supply-limit N] [--observe] [--observe-ids]\n"
          "  [--branched] [--no-branched] [--recommended]\n"
          "  [--observe-every N] [--trace] [--trace-log FILE]\n"
          "  [--scenario 0..16] [--list-scenarios]\n"
          "  [--load FILE] [--save FILE] [--csv FILE] [--check]\n", f);
}
static bool num(const char *s, long long min, long long max, long long *out) {
    char *end = NULL;
    if (!s || !*s) return false;
    long long v = strtoll(s, &end, 10);
    if (!end || *end || v < min || v > max) return false;
    *out = v;
    return true;
}
static void put_csv_header(FILE *f) {
    fputs("mode,arms,affinity,arm_valence,potential,size,steps,seed,density,"
          "occupied,groups,largest,bonded_sites,free_sites,edges,cycles,"
          "branched,ring_groups,max_degree,distinct_sigs,charge_in_groups,"
          "charge_in_free,potential_energy,internal,heat,charge,reservoir_initial,"
          "reservoir_final,supplied,sink_out,energy_total,audit_ok,"
          "bond_form,bond_break,form_rej_incompat,form_rej_barrier,"
          "form_rej_heat,break_rej_barrier,break_rej_heat,rotations,moves,"
          "group_moves,group_move_rejected,chem_incorporate,chem_release,"
          "chem_exchange,chem_rej,charge_spent_bonds,charge_spent_chem,"
          "charge_spent_move,charge_to_heat,charge_shared_units,"
          "heat_diffused_units,supply_attempts,supply_rejected_zone,"
          "supply_rejected_ineligible,supply_rejected_bonded,"
          "supply_rejected_full,supply_rejected_empty_reservoir,"
          "bond_heat_released,bond_heat_absorbed,heat_sink_units,"
          "samples,active_frames,mean_groups_x100,turnover_sum,"
          "first_bonded_sites,persistence_x1000,max_charge_in_groups,"
          "sum_charge_in_groups,frames_group_charge,memory_bytes,"
          "workspace_bytes,disturbance_out,charge_disturbed,disturbance_sites,"
          "disturb_bonded_before,disturb_bonded_immediate,disturb_groups_before,"
          "disturb_groups_immediate,active_sites,chem_energy,atom_a,atom_b,mass,"
          "charge_from_chem,charge_to_chem,excitation_supplied,excitation_energy,"
          "chem_relax,chem_transfer,chem_free_reaction,chem_catalyzed,"
          "chem_reorient,chem_pivot,chem_orient,chem_excite_charge,"
          "chem_rej_incompat,chem_rej_energy,chem_rej_bonds,"
          "supply_rejected_active,chem_relax_free,chem_relax_bonded,"
          "chem_transfer_from_free,chem_transfer_to_bonded,"
          "charge_free_to_group,chem_align,supply_rejected_limit,"
          "obs_updates,obs_initial,obs_final,obs_sig_classes,"
          "obs_composition_classes,obs_equiv_pairs,obs_related_pairs,"
          "obs_new_related,obs_fragments,obs_modified,obs_original_survivors,"
          "obs_turnover,obs_max_partial_x100,obs_new_structures,"
          "obs_new_independent,obs_track_created,obs_track_ended,"
          "obs_track_active,obs_track_preserved,obs_track_moved,"
          "obs_track_rotated,obs_track_grew,obs_track_shrank,"
          "obs_track_fragmented,obs_track_merged,obs_track_reconfigured,"
          "obs_track_cells_added,obs_track_cells_removed,"
          "obs_track_new_related,obs_track_new_related_later,"
          "obs_track_new_independent,obs_track_mean_life_x100,"
          "obs_track_max_age,obs_history_classes,obs_sig_comparisons,"
          "obs_geom_comparisons,obs_enclosed_regions,obs_mem_bytes,obs_pid_assigned,"
          "obs_pid_carried,obs_pid_moved,obs_prov_inherited,obs_prov_new,"
          "branched,selective,alignment,catalysis,supply_limit,"
          "trace_events,trace_moves,trace_group_moves,trace_group_move_cells,"
          "trace_bond_formed,trace_bond_broken,trace_fusions,"
          "trace_cycles_formed,trace_fragmentations,trace_attachments,"
          "trace_detachments,trace_incorporate,trace_release,"
          "trace_isomerise,trace_free_reaction,trace_catalyzed,trace_pivots,"
          "trace_orientations,trace_relax,trace_transfer,trace_excite,"
          "trace_align,trace_removed_sites,trace_removed_atom_a,"
          "trace_removed_atom_b,trace_atom_a_total,trace_atom_b_total,"
          "trace_live_atom_a,trace_live_atom_b,trace_logged_events,"
          "trace_events_truncated,trace_audit_ok,"
          "obs_skipped_updates,"
          "hash\n", f);
}
static void print_row(FILE *f, AltWorld *w, uint64_t seed, int density,
                      bool audit, uint64_t hash, size_t mem, size_t ws,
                      const AltObserverSummary *os, size_t obs_mem,
                      const AltTraceSummary *ts) {
    AltSnapshot m;
    alt_measure((AltWorld *)w, &m);
    int64_t total = alt_total_energy(w, NULL);
    const AltConfig *c = &w->config;
    const AltCounters *k = &w->counters;
    uint64_t persist = alt_persistence_permille(w);
    long long values[] = {
        c->arms, c->affinity, c->arm_valence, c->potential,
        w->width, (long long)w->tick, (long long)seed, density,
        (long long)m.occupied, m.groups, m.largest, m.bonded_sites,
        (long long)m.free_sites, m.edges, m.cycles, m.branched,
        m.ring_groups, m.max_degree, m.distinct_sigs,
        (long long)m.charge_in_groups, (long long)m.charge_in_free,
        (long long)m.potential, (long long)m.internal, (long long)m.heat,
        (long long)m.charge, (long long)w->reservoir_initial,
        (long long)w->reservoir, (long long)w->supplied,
        (long long)w->sink_out, (long long)total, audit,
        (long long)k->bond_form, (long long)k->bond_break,
        (long long)k->form_rej_incompat, (long long)k->form_rej_barrier,
        (long long)k->form_rej_heat, (long long)k->break_rej_barrier,
        (long long)k->break_rej_heat, (long long)k->rotations,
        (long long)k->moves, (long long)k->group_moves,
        (long long)k->group_move_rejected, (long long)k->chem_incorporate,
        (long long)k->chem_release, (long long)k->chem_exchange,
        (long long)k->chem_rej, (long long)k->charge_spent_bonds,
        (long long)k->charge_spent_chem, (long long)k->charge_spent_move,
        (long long)k->charge_to_heat, (long long)k->charge_shared_units,
        (long long)k->heat_diffused_units, (long long)k->supply_attempts,
        (long long)k->supply_rejected_zone,
        (long long)k->supply_rejected_ineligible,
        (long long)k->supply_rejected_bonded, (long long)k->supply_rejected_full,
        (long long)k->supply_rejected_empty_reservoir,
        (long long)k->bond_heat_released, (long long)k->bond_heat_absorbed,
        (long long)k->heat_sink_units, (long long)w->samples,
        (long long)w->active_frames,
        (long long)(w->samples ? (w->groups_sum * 100u) / w->samples : 0),
        (long long)w->turnover_sum, (long long)w->first_bonded_sites,
        (long long)persist, (long long)w->max_charge_in_groups,
        (long long)w->sum_charge_in_groups,
        (long long)w->frames_group_charge, (long long)mem, (long long)ws,
        (long long)w->disturbance_out, (long long)w->charge_disturbed,
        (long long)w->disturbance_sites, w->disturb_bonded_before,
        w->disturb_bonded_immediate, w->disturb_groups_before,
        w->disturb_groups_immediate, (long long)m.active_sites,
        (long long)m.chem_energy, (long long)m.atom_a,
        (long long)m.atom_b, (long long)m.mass,
        (long long)k->charge_from_chem, (long long)k->charge_to_chem,
        (long long)k->excitation_supplied, (long long)k->excitation_energy,
        (long long)k->chem_relax, (long long)k->chem_transfer,
        (long long)k->chem_free_reaction, (long long)k->chem_catalyzed,
        (long long)k->chem_reorient, (long long)k->chem_pivot,
        (long long)k->chem_orient, (long long)k->chem_excite_charge,
        (long long)k->chem_rej_incompat, (long long)k->chem_rej_energy,
        (long long)k->chem_rej_bonds, (long long)k->supply_rejected_active,
        (long long)k->chem_relax_free, (long long)k->chem_relax_bonded,
        (long long)k->chem_transfer_from_free,
        (long long)k->chem_transfer_to_bonded,
        (long long)k->charge_free_to_group, (long long)k->chem_align,
        (long long)k->supply_rejected_limit,
        (long long)os->updates, (long long)os->initial_structures,
        (long long)os->final_structures, (long long)os->sig_classes,
        (long long)os->composition_classes, (long long)os->equivalent_pairs,
        (long long)os->related_pairs, (long long)os->new_related,
        (long long)os->fragments, (long long)os->modified,
        (long long)os->original_survivors,
        (long long)os->turnover_persist, (long long)os->max_partial_x100,
        (long long)os->new_structures, (long long)os->new_independent,
        (long long)os->track_created, (long long)os->track_ended,
        (long long)os->track_active, (long long)os->track_preserved,
        (long long)os->track_moved, (long long)os->track_rotated,
        (long long)os->track_grew, (long long)os->track_shrank,
        (long long)os->track_fragmented, (long long)os->track_merged,
        (long long)os->track_reconfigured, (long long)os->track_cells_added,
        (long long)os->track_cells_removed,
        (long long)os->track_new_related,
        (long long)os->track_new_related_later,
        (long long)os->track_new_independent,
        (long long)os->track_mean_life_x100, (long long)os->track_max_age,
        (long long)os->history_classes, (long long)os->sig_comparisons,
        (long long)os->geom_comparisons, (long long)os->enclosed_regions,
        (long long)obs_mem,
        (long long)os->particle_ids_assigned,
        (long long)os->particle_ids_carried,
        (long long)os->particle_ids_moved,
        (long long)os->provenance_inherited_cells,
        (long long)os->provenance_new_cells,
        c->branched, c->selective, c->alignment, c->catalysis,
        (long long)c->supply_limit,
        (long long)ts->events, (long long)ts->moves,
        (long long)ts->group_moves, (long long)ts->group_move_cells,
        (long long)ts->bond_formed, (long long)ts->bond_broken,
        (long long)ts->fusions, (long long)ts->cycles_formed,
        (long long)ts->fragmentations, (long long)ts->attachments,
        (long long)ts->detachments, (long long)ts->incorporate,
        (long long)ts->release, (long long)ts->isomerise,
        (long long)ts->free_reaction, (long long)ts->catalyzed,
        (long long)ts->pivots, (long long)ts->orientations,
        (long long)ts->relax, (long long)ts->transfer,
        (long long)ts->excite, (long long)ts->align,
        (long long)ts->removed_sites, (long long)ts->removed_atom_a,
        (long long)ts->removed_atom_b, (long long)ts->atom_a_total,
        (long long)ts->atom_b_total, (long long)ts->live_atom_a,
        (long long)ts->live_atom_b, (long long)ts->logged_events,
        (long long)ts->events_truncated, ts->audit_ok,
        (long long)os->skipped_updates,
    };
    fprintf(f, "%c", 'A' + (int)(c->potential ? (c->arms ? 3 : 1)
                                             : (c->arms ? 2 : 0)));
    for (size_t i = 0; i < sizeof values / sizeof values[0]; ++i)
        fprintf(f, ",%lld", values[i]);
    fprintf(f, ",%llu\n", (unsigned long long)hash);
}

int main(int argc, char **argv) {
    AltConfig c;
    alt_config_default(&c);
    uint64_t seed = 1, steps = 200, every = 50;
    int density = 300, heat = 4, charge = 0;
    const char *load = NULL, *save = NULL, *csv = NULL;
    bool check = false, sampling = true, observe = false, observe_ids = false;
    bool want_trace = false;
    const char *trace_log = NULL;
    uint64_t observe_every = 1;
    int scenario = -1;
    uint64_t disturb_at = 0, disturb_count = 0;
    for (int i = 1; i < argc; ++i) {
        const char *a = argv[i];
        if (!strcmp(a, "--help") || !strcmp(a, "-h")) { usage(stdout); return 0; }
        if (!strcmp(a, "--no-arms")) { c.arms = false; continue; }
        if (!strcmp(a, "--no-affinity")) { c.affinity = false; continue; }
        if (!strcmp(a, "--legacy-valence")) { c.arm_valence = false; continue; }
        if (!strcmp(a, "--potential")) { c.potential = true; continue; }
        if (!strcmp(a, "--no-potential")) { c.potential = false; continue; }
        if (!strcmp(a, "--no-chem")) { c.chemistry = false; continue; }
        if (!strcmp(a, "--no-transport")) { c.transport = false; continue; }
        if (!strcmp(a, "--no-thermal")) { c.thermal = false; continue; }
        if (!strcmp(a, "--no-group-move")) { c.group_move = false; continue; }
        if (!strcmp(a, "--no-struct")) { c.structural_dynamics = false; continue; }
        if (!strcmp(a, "--struct")) { c.structural_dynamics = true; continue; }
        if (!strcmp(a, "--allow-bonded-supply")) { c.supply_free_only = false; continue; }
        if (!strcmp(a, "--supply-excite")) { c.supply_excite = true; continue; }
        if (!strcmp(a, "--no-supply-excite")) { c.supply_excite = false; continue; }
        if (!strcmp(a, "--selective")) { c.selective = true; c.arms = true; continue; }
        if (!strcmp(a, "--no-selective")) { c.selective = false; continue; }
        if (!strcmp(a, "--alignment")) { c.alignment = true; continue; }
        if (!strcmp(a, "--no-alignment")) { c.alignment = false; continue; }
        if (!strcmp(a, "--catalysis")) { c.catalysis = true; continue; }
        if (!strcmp(a, "--no-catalysis")) { c.catalysis = false; continue; }
        if (!strcmp(a, "--no-supply")) { c.supply = false; continue; }
        if (!strcmp(a, "--no-sink")) { c.sink = false; continue; }
        if (!strcmp(a, "--observe")) { observe = true; continue; }
        if (!strcmp(a, "--observe-ids")) { observe = true; observe_ids = true; continue; }
        if (!strcmp(a, "--trace")) { want_trace = true; continue; }
        if (!strcmp(a, "--branched")) { c.branched = true; c.arms = true; continue; }
        if (!strcmp(a, "--no-branched")) { c.branched = false; continue; }
        if (!strcmp(a, "--recommended")) {
            uint64_t seed_save = c.seed;
            alt_config_recommended(&c);
            c.seed = seed_save;
            continue;
        }
        if (!strcmp(a, "--check")) { check = true; continue; }
        if (!strcmp(a, "--no-step-audit")) { c.step_audit = false; continue; }
        if (!strcmp(a, "--no-sample")) { sampling = false; continue; }
        if (!strcmp(a, "--list-scenarios")) {
            for (int k = 0; k < ALT_SCENARIO_COUNT; ++k)
                printf("%d %s\n", k, alt_scenario_name(k));
            return 0;
        }
        if (i + 1 >= argc) { fprintf(stderr, "Falta valor para %s\n", a); return 2; }
        const char *v = argv[++i];
        long long n = 0;
        if (!strcmp(a, "--mode")) {
            if (v[0] < 'A' || v[0] > 'D' || v[1]) return 2;
            alt_config_mode(&c, v[0] - 'A');
        } else if (!strcmp(a, "--load")) load = v;
        else if (!strcmp(a, "--save")) save = v;
        else if (!strcmp(a, "--csv")) csv = v;
        else if (!strcmp(a, "--trace-log")) { trace_log = v; want_trace = true; }
        else if (!strcmp(a, "--supply-mode")) {
            if (!strcmp(v, "excite")) c.supply_excite = true;
            else if (!strcmp(v, "charge")) c.supply_excite = false;
            else return 2;
        } else if (!strcmp(a, "--supply-zone")) {
            if (!strcmp(v, "all")) c.exchange_zone = 0;
            else if (!strcmp(v, "left")) c.exchange_zone = 1;
            else if (!strcmp(v, "right")) c.exchange_zone = 2;
            else return 2;
        } else {
            if (!num(v, 0, 1000000000LL, &n)) return 2;
            if (!strcmp(a, "--size")) { c.width = c.height = (int)n; }
            else if (!strcmp(a, "--steps")) steps = (uint64_t)n;
            else if (!strcmp(a, "--seed")) { seed = (uint64_t)n; c.seed = seed; }
            else if (!strcmp(a, "--density")) density = (int)n;
            else if (!strcmp(a, "--heat")) heat = (int)n;
            else if (!strcmp(a, "--charge")) charge = (int)n;
            else if (!strcmp(a, "--every")) every = (uint64_t)(n ? n : 1);
            else if (!strcmp(a, "--budget")) { c.reservoir = (uint64_t)n; c.supply = n > 0; }
            else if (!strcmp(a, "--supply-rate")) { c.supply_rate = (uint32_t)n; c.supply = n > 0 || c.supply; }
            else if (!strcmp(a, "--supply-period")) c.supply_period = (uint32_t)(n ? n : 1);
            else if (!strcmp(a, "--sink-rate")) { c.sink_rate = (uint32_t)n; c.sink = n > 0; }
            else if (!strcmp(a, "--sink-period")) c.sink_period = (uint32_t)(n ? n : 1);
            else if (!strcmp(a, "--barrier-form")) c.barrier_form = (uint32_t)n;
            else if (!strcmp(a, "--barrier-break")) c.barrier_break = (uint32_t)n;
            else if (!strcmp(a, "--form")) c.form_rate = (uint32_t)n;
            else if (!strcmp(a, "--break")) c.break_rate = (uint32_t)n;
            else if (!strcmp(a, "--rotate")) c.rotate_rate = (uint32_t)n;
            else if (!strcmp(a, "--move")) c.move_rate = (uint32_t)n;
            else if (!strcmp(a, "--group")) c.group_rate = (uint32_t)n;
            else if (!strcmp(a, "--chem")) c.chem_rate = (uint32_t)n;
            else if (!strcmp(a, "--share")) c.share_rate = (uint32_t)n;
            else if (!strcmp(a, "--diffuse")) c.diffuse_rate = (uint32_t)n;
            else if (!strcmp(a, "--active-cost")) c.active_cost = (uint32_t)n;
            else if (!strcmp(a, "--supply-limit")) c.supply_limit = (uint64_t)n;
            else if (!strcmp(a, "--scenario")) {
                if (n < 0 || n >= ALT_SCENARIO_COUNT) return 2;
                scenario = (int)n;
            }
            else if (!strcmp(a, "--disturb-at")) disturb_at = (uint64_t)n;
            else if (!strcmp(a, "--disturb-count")) disturb_count = (uint64_t)n;
            else if (!strcmp(a, "--supply-tries")) c.supply_tries = (uint32_t)(n ? n : 1);
            else if (!strcmp(a, "--observe-every"))
                observe_every = (uint64_t)(n ? n : 1);
            else return 2;
        }
    }
    if (c.width < 4 || c.width > 512 || density < 0 || density > 1000 ||
        heat < 0 || heat > 1000 || charge < 0 || (uint32_t)charge > ALT_CHARGE_MAX)
        return 2;
    AltWorld w;
    if (load) {
        if (!alt_load(&w, load)) { fprintf(stderr, "No se pudo cargar %s\n", load); return 1; }
        if (!alt_audit(&w, NULL)) { fprintf(stderr, "Auditoria fallida tras carga\n"); alt_world_free(&w); return 1; }
    } else if (scenario >= 0) {
        if (!alt_scenario_init(&w, &c, scenario)) return 1;
        alt_sample(&w);
    } else {
        if (!alt_world_init(&w, &c)) return 1;
        for (int y = 0; y < w.height; ++y) {
            for (int x = 0; x < w.width; ++x) {
                if ((int)alt_rand(&w, 1000) >= density) continue;
                AltSite *s = &w.sites[(size_t)y * w.width + x];
                s->type = (uint8_t)(1 + alt_rand(&w, 4));
                s->heat = alt_rand(&w, (uint32_t)heat + 1);
                s->charge = (uint8_t)(charge ? alt_rand(&w, (uint32_t)charge + 1) : 0);
                s->orient = c.arms ? (uint8_t)alt_rand(&w, 4) : 0;
            }
        }
        alt_rebase(&w);
        alt_sample(&w);
    }
    AltObserver *obs = observe ? alt_observer_create() : NULL;
    if (observe && !obs) { alt_world_free(&w); return 2; }
    if (obs && observe_ids) alt_observer_enable_particle_ids(obs, true);
    if (obs) alt_observer_update(obs, &w);
    AltTrace *tr = NULL;
    if (want_trace) {
        tr = alt_trace_create(&w, trace_log ? 200000 : 0);
        if (!tr || !alt_trace_attach(&w, tr)) {
            alt_trace_free(tr);
            alt_observer_free(obs);
            alt_world_free(&w);
            return 2;
        }
    }
    bool audit = true;
    for (uint64_t step = 0; step < steps; ++step) {
        if (disturb_at && disturb_count && w.tick + 1 == disturb_at) {
            if (!alt_disturb(&w, (uint32_t)disturb_count)) { audit = false; break; }
        }
        if (!alt_step(&w)) { audit = false; break; }
        if (sampling && (w.tick % every == 0 || step + 1 == steps)) alt_sample(&w);
        if (obs && ((step + 1) % observe_every == 0 || step + 1 == steps))
            alt_observer_update(obs, &w);
    }
    if (check && !alt_audit(&w, NULL)) audit = false;
    bool saved = true;
    if (save) saved = alt_save(&w, save);
    FILE *f = stdout;
    if (csv) { f = fopen(csv, "w"); if (!f) {
        alt_observer_free(obs); alt_world_free(&w); return 2; } }
    size_t ws = 0, mem = alt_memory_bytes(&w, &ws);
    uint64_t hash = alt_hash(&w);
    AltObserverSummary os;
    memset(&os, 0, sizeof os);
    if (obs) alt_observer_summary(obs, &os);
    AltTraceSummary ts;
    memset(&ts, 0, sizeof ts);
    bool trace_ok = true;
    if (tr) {
        alt_trace_summary(tr, &w, &ts);
        ts.audit_ok = alt_trace_audit(tr, &w) ? 1 : 0;
        trace_ok = ts.audit_ok != 0;
        if (trace_log) {
            FILE *lf = fopen(trace_log, "w");
            if (!lf) trace_ok = false;
            else {
                fputs("kind,dir,flags,cell_a,cell_b,atom_a1,atom_b1,"
                      "atom_a2,atom_b2\n", lf);
                int ne = alt_trace_event_count(tr);
                for (int k = 0; k < ne; ++k) {
                    AltTraceEvent ev;
                    if (!alt_trace_event(tr, k, &ev)) break;
                    fprintf(lf, "%u,%u,%u,%u,%u,%u,%u,%u,%u\n",
                            ev.kind, ev.dir, ev.flags, ev.cell_a, ev.cell_b,
                            ev.atom_a1, ev.atom_b1, ev.atom_a2, ev.atom_b2);
                }
                fclose(lf);
            }
        }
    }
    put_csv_header(f);
    print_row(f, &w, seed, density, audit, hash, mem, ws, &os,
              obs ? alt_observer_memory_bytes(obs) : 0, &ts);
    if (csv) fclose(f);
    if (tr) { alt_trace_detach(&w); alt_trace_free(tr); }
    alt_observer_free(obs);
    alt_world_free(&w);
    if (!audit || !saved || !trace_ok) return 1;
    return 0;
}
