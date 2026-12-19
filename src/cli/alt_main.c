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
          "  [--allow-bonded-supply] [--supply-zone all|left|right]\n"
          "  [--no-step-audit] [--no-sample]\n"
          "  [--disturb-at N --disturb-count K]\n"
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
          "disturb_groups_immediate,hash\n", f);
}
static void print_row(FILE *f, AltWorld *w, uint64_t seed, int density,
                      bool audit, uint64_t hash, size_t mem, size_t ws) {
    AltSnapshot m;
    alt_measure((AltWorld *)w, &m);
    int64_t total = alt_total_energy(w, NULL);
    const AltConfig *c = &w->config;
    const AltCounters *k = &w->counters;
    uint64_t persist = alt_persistence_permille(w);
    fprintf(f, "%c,%d,%d,%d,%d,%d,%llu,%llu,%d,%llu,%d,%d,%d,%llu,%d,%d,%d,%d,%d,"
               "%d,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%lld,%d,"
               "%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,"
               "%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,"
               "%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,"
               "%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%zu,%zu,"
               "%llu,%llu,%llu,%d,%d,%d,%d,%llu\n",
            'A' + (int)(c->potential ? (c->arms ? 3 : 1) : (c->arms ? 2 : 0)),
            (int)c->arms, (int)c->affinity, (int)c->arm_valence,
            (int)c->potential, w->width, (unsigned long long)w->tick,
            (unsigned long long)seed, density,
            (unsigned long long)m.occupied, m.groups, m.largest,
            m.bonded_sites, (unsigned long long)m.free_sites, m.edges, m.cycles,
            m.branched, m.ring_groups, m.max_degree, m.distinct_sigs,
            (unsigned long long)m.charge_in_groups,
            (unsigned long long)m.charge_in_free,
            (unsigned long long)m.potential, (unsigned long long)m.internal,
            (unsigned long long)m.heat, (unsigned long long)m.charge,
            (unsigned long long)w->reservoir_initial,
            (unsigned long long)w->reservoir, (unsigned long long)w->supplied,
            (unsigned long long)w->sink_out, (long long)total, (int)audit,
            (unsigned long long)k->bond_form,
            (unsigned long long)k->bond_break,
            (unsigned long long)k->form_rej_incompat,
            (unsigned long long)k->form_rej_barrier,
            (unsigned long long)k->form_rej_heat,
            (unsigned long long)k->break_rej_barrier,
            (unsigned long long)k->break_rej_heat,
            (unsigned long long)k->rotations,
            (unsigned long long)k->moves,
            (unsigned long long)k->group_moves,
            (unsigned long long)k->group_move_rejected,
            (unsigned long long)k->chem_incorporate,
            (unsigned long long)k->chem_release,
            (unsigned long long)k->chem_exchange,
            (unsigned long long)k->chem_rej,
            (unsigned long long)k->charge_spent_bonds,
            (unsigned long long)k->charge_spent_chem,
            (unsigned long long)k->charge_spent_move,
            (unsigned long long)k->charge_to_heat,
            (unsigned long long)k->charge_shared_units,
            (unsigned long long)k->heat_diffused_units,
            (unsigned long long)k->supply_attempts,
            (unsigned long long)k->supply_rejected_zone,
            (unsigned long long)k->supply_rejected_ineligible,
            (unsigned long long)k->supply_rejected_bonded,
            (unsigned long long)k->supply_rejected_full,
            (unsigned long long)k->supply_rejected_empty_reservoir,
            (unsigned long long)k->bond_heat_released,
            (unsigned long long)k->bond_heat_absorbed,
            (unsigned long long)k->heat_sink_units,
            (unsigned long long)w->samples,
            (unsigned long long)w->active_frames,
            (unsigned long long)(w->samples ?
                (w->groups_sum * 100u) / w->samples : 0),
            (unsigned long long)w->turnover_sum,
            (unsigned long long)w->first_bonded_sites,
            (unsigned long long)persist,
            (unsigned long long)w->max_charge_in_groups,
            (unsigned long long)w->sum_charge_in_groups,
            (unsigned long long)w->frames_group_charge,
            mem, ws, (unsigned long long)w->disturbance_out,
            (unsigned long long)w->charge_disturbed,
            (unsigned long long)w->disturbance_sites,
            w->disturb_bonded_before, w->disturb_bonded_immediate,
            w->disturb_groups_before, w->disturb_groups_immediate,
            (unsigned long long)hash);
}
int main(int argc, char **argv) {
    AltConfig c;
    alt_config_default(&c);
    uint64_t seed = 1, steps = 200, every = 50;
    int density = 300, heat = 4, charge = 0;
    const char *load = NULL, *save = NULL, *csv = NULL;
    bool check = false, sampling = true;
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
        if (!strcmp(a, "--allow-bonded-supply")) { c.supply_free_only = false; continue; }
        if (!strcmp(a, "--check")) { check = true; continue; }
        if (!strcmp(a, "--no-step-audit")) { c.step_audit = false; continue; }
        if (!strcmp(a, "--no-sample")) { sampling = false; continue; }
        if (i + 1 >= argc) { fprintf(stderr, "Falta valor para %s\n", a); return 2; }
        const char *v = argv[++i];
        long long n = 0;
        if (!strcmp(a, "--mode")) {
            if (v[0] < 'A' || v[0] > 'D' || v[1]) return 2;
            alt_config_mode(&c, v[0] - 'A');
        } else if (!strcmp(a, "--load")) load = v;
        else if (!strcmp(a, "--save")) save = v;
        else if (!strcmp(a, "--csv")) csv = v;
        else if (!strcmp(a, "--supply-zone")) {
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
            else if (!strcmp(a, "--disturb-at")) disturb_at = (uint64_t)n;
            else if (!strcmp(a, "--disturb-count")) disturb_count = (uint64_t)n;
            else if (!strcmp(a, "--supply-tries")) c.supply_tries = (uint32_t)(n ? n : 1);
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
        alt_sample(&w);
    } else {
        if (!alt_world_init(&w, &c)) return 1;
        uint64_t init_charge = 0;
        for (int y = 0; y < w.height; ++y) {
            for (int x = 0; x < w.width; ++x) {
                if ((int)alt_rand(&w, 1000) >= density) continue;
                AltSite *s = &w.sites[(size_t)y * w.width + x];
                s->type = (uint8_t)(1 + alt_rand(&w, 4));
                s->heat = alt_rand(&w, (uint32_t)heat + 1);
                s->charge = (uint8_t)(charge ? alt_rand(&w, (uint32_t)charge + 1) : 0);
                s->orient = c.arms ? (uint8_t)alt_rand(&w, 4) : 0;
                init_charge += s->charge;
            }
        }
        w.initial_charge = init_charge;
        w.initial_total = alt_total_energy(&w, NULL);
        alt_sample(&w);
    }
    bool audit = true;
    for (uint64_t step = 0; step < steps; ++step) {
        if (disturb_at && disturb_count && w.tick + 1 == disturb_at) {
            if (!alt_disturb(&w, (uint32_t)disturb_count)) { audit = false; break; }
        }
        if (!alt_step(&w)) { audit = false; break; }
        if (sampling && (w.tick % every == 0 || step + 1 == steps)) alt_sample(&w);
    }
    if (check && !alt_audit(&w, NULL)) audit = false;
    bool saved = true;
    if (save) saved = alt_save(&w, save);
    FILE *f = stdout;
    if (csv) { f = fopen(csv, "w"); if (!f) { alt_world_free(&w); return 2; } }
    size_t ws = 0, mem = alt_memory_bytes(&w, &ws);
    uint64_t hash = alt_hash(&w);
    put_csv_header(f);
    print_row(f, &w, seed, density, audit, hash, mem, ws);
    if (csv) fclose(f);
    alt_world_free(&w);
    if (!audit || !saved) return 1;
    return 0;
}
