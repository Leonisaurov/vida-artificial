#include "pc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(FILE *f) {
    fputs("pc-sim: tercer motor experimental de proto-celulas abstractas\n"
          "Uso: pc-sim [--size N] [--steps N] [--seed N] [--density 0..1000]\n"
          "  [--heat N] [--charge N] [--budget N] [--composition XYZPQW]\n"
          "  [--supply-rate N] [--supply-period N] [--sink-rate N]\n"
          "  [--sink-period N] [--form N] [--break N] [--move N] [--rotate N]\n"
          "  [--cycle-rate N] [--copy N] [--share N] [--diffuse N]\n"
          "  [--barrier-form N] [--barrier-break N] [--supply-limit N]\n"
          "  [--no-membrane] [--no-flux] [--no-cycle] [--no-template]\n"
          "  [--no-copy] [--no-thermal] [--no-transport] [--no-supply]\n"
          "  [--no-sink] [--periodic] [--no-audit]\n"
          "  [--fixture none|ring|template|cycle]\n"
          "  [--load FILE] [--save FILE] [--csv FILE] [--audit-out FILE] [--check]\n", f);
}
static bool num(const char *s, long long min, long long max, long long *out) {
    char *end = NULL;
    if (!s || !*s) return false;
    long long v = strtoll(s, &end, 10);
    if (!end || *end || v < min || v > max) return false;
    *out = v;
    return true;
}
static uint8_t type_from_char(char c) {
    switch (c) {
        case 'X': case 'x': return PC_X;
        case 'Y': case 'y': return PC_Y;
        case 'Z': case 'z': return PC_Z;
        case 'W': case 'w': return PC_W;
        case 'P': case 'p': return PC_P;
        case 'Q': case 'q': return PC_Q;
        default: return PC_EMPTY;
    }
}
static void place_random(PcWorld *w, int density, const char *composition,
                         uint32_t heat, uint8_t charge, bool fixture_used) {
    uint8_t choices[8];
    int nc = 0;
    for (const char *p = composition; p && *p && nc < 8; ++p) {
        uint8_t t = type_from_char(*p);
        if (t) choices[nc++] = t;
    }
    if (!nc) return;
    for (int y = 0; y < w->height; ++y) {
        for (int x = 0; x < w->width; ++x) {
            if (pc_rand(w, 1000) >= (uint32_t)density) continue;
            PcSite *s = &w->sites[(size_t)y * (size_t)w->width + (size_t)x];
            if (fixture_used && s->type) continue;
            s->type = choices[pc_rand(w, (uint32_t)nc)];
            s->orient = (uint8_t)pc_rand(w, 4);
            s->heat = heat;
            s->charge = charge;
        }
    }
    w->initial_total = pc_total_energy(w);
}
int main(int argc, char **argv) {
    PcConfig c;
    pc_config_default(&c);
    uint64_t seed = 1, steps = 100, every = 50;
    int density = 250, heat = 0, charge = 0;
    const char *composition = "XYZPQ";
    const char *fixture = "none";
    const char *load = NULL, *save = NULL, *csv = NULL, *audit_out = NULL;
    bool check = false, post_no_supply = false, post_no_sink = false;
    for (int i = 1; i < argc; ++i) {
        const char *a = argv[i];
        const char *v = i + 1 < argc ? argv[i + 1] : NULL;
        long long n = 0;
        if (strcmp(a, "--help") == 0 || strcmp(a, "-h") == 0) { usage(stdout); return 0; }
        else if (strcmp(a, "--size") == 0 && v && num(v, 4, 512, &n)) { c.width = c.height = (int)n; ++i; }
        else if (strcmp(a, "--steps") == 0 && v && num(v, 0, 100000000, &n)) { steps = (uint64_t)n; ++i; }
        else if (strcmp(a, "--seed") == 0 && v && num(v, 0, 1000000000LL, &n)) { seed = (uint64_t)n; ++i; }
        else if (strcmp(a, "--density") == 0 && v && num(v, 0, 1000, &n)) { density = (int)n; ++i; }
        else if (strcmp(a, "--heat") == 0 && v && num(v, 0, 1000000, &n)) { heat = (int)n; ++i; }
        else if (strcmp(a, "--charge") == 0 && v && num(v, 0, 15, &n)) { charge = (int)n; ++i; }
        else if (strcmp(a, "--budget") == 0 && v && num(v, 0, 1000000000LL, &n)) { c.reservoir = (uint64_t)n; ++i; }
        else if (strcmp(a, "--supply-limit") == 0 && v && num(v, 0, 1000000000LL, &n)) { c.supply_limit = (uint64_t)n; ++i; }
        else if (strcmp(a, "--supply-rate") == 0 && v && num(v, 0, 1000000, &n)) { c.supply_rate = (uint32_t)n; ++i; }
        else if (strcmp(a, "--supply-period") == 0 && v && num(v, 1, 1000000, &n)) { c.supply_period = (uint32_t)n; ++i; }
        else if (strcmp(a, "--sink-rate") == 0 && v && num(v, 0, 1000000, &n)) { c.sink_rate = (uint32_t)n; ++i; }
        else if (strcmp(a, "--sink-period") == 0 && v && num(v, 1, 1000000, &n)) { c.sink_period = (uint32_t)n; ++i; }
        else if (strcmp(a, "--form") == 0 && v && num(v, 0, 100, &n)) { c.form_rate = (uint32_t)n; ++i; }
        else if (strcmp(a, "--break") == 0 && v && num(v, 0, 100, &n)) { c.break_rate = (uint32_t)n; ++i; }
        else if (strcmp(a, "--move") == 0 && v && num(v, 0, 100, &n)) { c.move_rate = (uint32_t)n; ++i; }
        else if (strcmp(a, "--rotate") == 0 && v && num(v, 0, 100, &n)) { c.rotate_rate = (uint32_t)n; ++i; }
        else if (strcmp(a, "--cycle-rate") == 0 && v && num(v, 0, 100, &n)) { c.cycle_rate = (uint32_t)n; ++i; }
        else if (strcmp(a, "--copy") == 0 && v && num(v, 0, 100, &n)) { c.copy_rate = (uint32_t)n; ++i; }
        else if (strcmp(a, "--share") == 0 && v && num(v, 0, 100, &n)) { c.share_rate = (uint32_t)n; ++i; }
        else if (strcmp(a, "--diffuse") == 0 && v && num(v, 0, 100, &n)) { c.diffuse_rate = (uint32_t)n; ++i; }
        else if (strcmp(a, "--barrier-form") == 0 && v && num(v, 0, 1000, &n)) { c.barrier_form = (uint32_t)n; ++i; }
        else if (strcmp(a, "--barrier-break") == 0 && v && num(v, 0, 1000, &n)) { c.barrier_break = (uint32_t)n; ++i; }
        else if (strcmp(a, "--composition") == 0 && v) { composition = v; ++i; }
        else if (strcmp(a, "--fixture") == 0 && v) { fixture = v; ++i; }
        else if (strcmp(a, "--no-membrane") == 0) c.membrane_bonds = false;
        else if (strcmp(a, "--no-flux") == 0) c.selective_flux = false;
        else if (strcmp(a, "--no-cycle") == 0) c.cycle_enabled = false;
        else if (strcmp(a, "--no-template") == 0) c.template_bonds = false;
        else if (strcmp(a, "--no-copy") == 0) c.template_copy = false;
        else if (strcmp(a, "--no-thermal") == 0) c.thermal = false;
        else if (strcmp(a, "--no-transport") == 0) c.transport = false;
        else if (strcmp(a, "--no-supply") == 0) { c.supply = false; post_no_supply = true; }
        else if (strcmp(a, "--no-sink") == 0) { c.sink = false; post_no_sink = true; }
        else if (strcmp(a, "--periodic") == 0) c.periodic = true;
        else if (strcmp(a, "--no-audit") == 0) c.step_audit = false;
        else if (strcmp(a, "--load") == 0 && v) { load = v; ++i; }
        else if (strcmp(a, "--save") == 0 && v) { save = v; ++i; }
        else if (strcmp(a, "--csv") == 0 && v) { csv = v; ++i; }
        else if (strcmp(a, "--audit-out") == 0 && v) { audit_out = v; ++i; }
        else if (strcmp(a, "--check") == 0) check = true;
        else { fprintf(stderr, "pc-sim: opcion no reconocida: %s\n", a); return 2; }
    }
    c.seed = seed;
    if (c.reservoir) c.supply = true;
    if (strcmp(fixture, "none") != 0 && strcmp(fixture, "ring") != 0 &&
        strcmp(fixture, "template") != 0 && strcmp(fixture, "cycle") != 0) {
        fprintf(stderr, "pc-sim: fixture desconocido: %s\n", fixture);
        return 2;
    }
    PcWorld w;
    if (load) {
        if (!pc_load(&w, load)) {
            fprintf(stderr, "pc-sim: no se pudo cargar %s\n", load);
            return 1;
        }
        if (post_no_supply) w.config.supply = false;
        if (post_no_sink) w.config.sink = false;
    } else {
        if (!pc_world_init(&w, &c)) {
            fprintf(stderr, "pc-sim: no se pudo inicializar el mundo\n");
            return 1;
        }
        bool fx = strcmp(fixture, "none") != 0;
        if (fx && !pc_fixture(&w, fixture)) {
            fprintf(stderr, "pc-sim: fixture invalido para este tamano\n");
            pc_world_free(&w);
            return 1;
        }
        if (density > 0)
            place_random(&w, density, composition, (uint32_t)heat,
                         (uint8_t)charge, fx);
        w.initial_total = pc_total_energy(&w);
        w.initial_charge = pc_charge_sum(&w);
    }
    bool audit_ok = true;
    PcFluxAudit flux = {0};
    for (uint64_t t = 0; t < steps; ++t) {
        if (!(audit_out ? pc_step_audited(&w, &flux) : pc_step(&w))) {
            audit_ok = false; break;
        }
        if (every && (w.tick % every) == 0) { /* reserved for sampling */ }
    }
    audit_ok = audit_ok && pc_audit(&w);
    if (audit_out) {
        PcRegionSummary reg;
        pc_classify_regions(&w, &reg, NULL);
        pc_audit_assembly_topology(&w, &flux);
        FILE *af = fopen(audit_out, "w");
        if (!af) {
            fprintf(stderr, "pc-sim: no se pudo abrir %s\n", audit_out);
            pc_world_free(&w);
            return 1;
        }
        fputs("cycle_membranes,enclosing_membranes,interior_regions,"
              "exterior_regions,periodic_regions,wall_sites,interior_sites,"
              "exterior_sites,periodic_sites,interior_heat,exterior_heat,"
              "periodic_heat,along_membrane_edges,interior_boundary_edges,"
              "exterior_boundary_edges,heat_along_membrane,heat_blocked_along,"
              "heat_across_wall_in,heat_across_wall_out,heat_blocked_across,"
              "heat_other,charge_along_membrane,charge_blocked_along,"
              "charge_across_wall,charge_other,qq_bond_ordinary,"
              "qq_bond_template_copy,pq_bond_ordinary,"
              "ordinary_qq_eligible_pairs,template_qq_eligible_pairs,"
              "hash,audit_ok\n", af);
        fprintf(af, "%d,%d,%d,%d,%d,%llu,%llu,%llu,%llu,%llu,%llu,%llu,"
                "%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,"
                "%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%d\n",
                reg.cycle_membranes, reg.enclosing_membranes,
                reg.interior_regions, reg.exterior_regions,
                reg.periodic_regions,
                (unsigned long long)reg.wall_sites,
                (unsigned long long)reg.interior_sites,
                (unsigned long long)reg.exterior_sites,
                (unsigned long long)reg.periodic_sites,
                (unsigned long long)reg.interior_heat,
                (unsigned long long)reg.exterior_heat,
                (unsigned long long)reg.periodic_heat,
                (unsigned long long)reg.along_membrane_edges,
                (unsigned long long)reg.interior_boundary_edges,
                (unsigned long long)reg.exterior_boundary_edges,
                (unsigned long long)flux.heat_along_membrane,
                (unsigned long long)flux.heat_blocked_along,
                (unsigned long long)flux.heat_across_wall_in,
                (unsigned long long)flux.heat_across_wall_out,
                (unsigned long long)flux.heat_blocked_across,
                (unsigned long long)flux.heat_other,
                (unsigned long long)flux.charge_along_membrane,
                (unsigned long long)flux.charge_blocked_along,
                (unsigned long long)flux.charge_across_wall,
                (unsigned long long)flux.charge_other,
                (unsigned long long)flux.qq_bond_ordinary,
                (unsigned long long)flux.qq_bond_template_copy,
                (unsigned long long)flux.pq_bond_ordinary,
                (unsigned long long)flux.ordinary_qq_eligible_pairs,
                (unsigned long long)flux.template_qq_eligible_pairs,
                (unsigned long long)pc_hash(&w), audit_ok ? 1 : 0);
        fclose(af);
    }
    PcSnapshot m;
    pc_measure(&w, &m);
    size_t ws = 0;
    size_t mem = pc_memory_bytes(&w, &ws);
    int64_t total = pc_total_energy(&w);
    if (save && !pc_save(&w, save)) {
        fprintf(stderr, "pc-sim: no se pudo guardar %s\n", save);
        pc_world_free(&w);
        return 1;
    }
    FILE *out = stdout;
    if (csv) {
        out = fopen(csv, "w");
        if (!out) { fprintf(stderr, "pc-sim: no se pudo abrir %s\n", csv); pc_world_free(&w); return 1; }
    }
    fputs("size,steps,seed,density,occupied,free_sites,groups,largest,"
          "bonded_sites,edges,cycles,max_degree,distinct_sigs,membranes,"
          "closed_membranes,templates,internal,potential,heat,charge,active_sites,"
          "charge_in_groups,charge_in_free,atom_x,atom_y,atom_z,atom_p,atom_q,"
          "mass,reservoir_initial,reservoir_final,supplied,flow_in,flow_out,"
          "energy_total,audit_ok,bond_form,bond_break,form_rej_incompat,"
          "form_rej_barrier,form_rej_heat,break_rej_barrier,break_rej_heat,"
          "moves,rotations,cycle_zw,cycle_wz,cycle_rej,cycle_spent_charge,"
          "charge_spent_bonds,charge_to_heat,charge_shared,heat_diffused,"
          "heat_blocked,charge_blocked,supply_attempts,supply_delivered,"
          "supply_rejected_full,supply_rejected_reservoir,"
          "supply_rejected_ineligible,supply_rejected_limit,sink_units,"
          "copy_attempts,copy_success,copy_rej_template,copy_rej_energy,"
          "copy_rej_site,template_bond_form,template_bond_break,events_total,"
          "memory_bytes,workspace_bytes,hash\n", out);
    fprintf(out, "%d,%llu,%llu,%d,%llu,%llu,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,"
            "%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,"
            "%llu,%llu,%llu,%llu,%llu,%llu,%lld,%d,%llu,%llu,%llu,%llu,"
            "%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,"
            "%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,"
            "%llu,%llu,%llu,%llu,%llu,%llu,%zu,%zu,%llu\n",
            w.width, (unsigned long long)steps, (unsigned long long)seed,
            density, (unsigned long long)m.occupied,
            (unsigned long long)m.free_sites, m.groups, m.largest,
            m.bonded_sites, m.edges, m.cycles, m.max_degree, m.distinct_sigs,
            m.membranes, m.closed_membranes, m.templates,
            (unsigned long long)m.internal,
            (unsigned long long)m.potential, (unsigned long long)m.heat,
            (unsigned long long)m.charge, (unsigned long long)m.active_sites,
            (unsigned long long)m.charge_in_groups,
            (unsigned long long)m.charge_in_free,
            (unsigned long long)m.atom_x, (unsigned long long)m.atom_y,
            (unsigned long long)m.atom_z, (unsigned long long)m.atom_p,
            (unsigned long long)m.atom_q, (unsigned long long)m.mass,
            (unsigned long long)w.reservoir_initial,
            (unsigned long long)w.reservoir, (unsigned long long)w.supplied,
            (unsigned long long)w.flow_in, (unsigned long long)w.flow_out,
            (long long)total, audit_ok ? 1 : 0,
            (unsigned long long)w.counters.bond_form,
            (unsigned long long)w.counters.bond_break,
            (unsigned long long)w.counters.form_rej_incompat,
            (unsigned long long)w.counters.form_rej_barrier,
            (unsigned long long)w.counters.form_rej_heat,
            (unsigned long long)w.counters.break_rej_barrier,
            (unsigned long long)w.counters.break_rej_heat,
            (unsigned long long)w.counters.moves,
            (unsigned long long)w.counters.rotations,
            (unsigned long long)w.counters.cycle_zw,
            (unsigned long long)w.counters.cycle_wz,
            (unsigned long long)w.counters.cycle_rej,
            (unsigned long long)w.counters.cycle_spent_charge,
            (unsigned long long)w.counters.charge_spent_bonds,
            (unsigned long long)w.counters.charge_to_heat,
            (unsigned long long)w.counters.charge_shared,
            (unsigned long long)w.counters.heat_diffused,
            (unsigned long long)w.counters.heat_blocked,
            (unsigned long long)w.counters.charge_blocked,
            (unsigned long long)w.counters.supply_attempts,
            (unsigned long long)w.counters.supply_delivered,
            (unsigned long long)w.counters.supply_rejected_full,
            (unsigned long long)w.counters.supply_rejected_reservoir,
            (unsigned long long)w.counters.supply_rejected_ineligible,
            (unsigned long long)w.counters.supply_rejected_limit,
            (unsigned long long)w.counters.sink_units,
            (unsigned long long)w.counters.copy_attempts,
            (unsigned long long)w.counters.copy_success,
            (unsigned long long)w.counters.copy_rej_template,
            (unsigned long long)w.counters.copy_rej_energy,
            (unsigned long long)w.counters.copy_rej_site,
            (unsigned long long)w.counters.template_bond_form,
            (unsigned long long)w.counters.template_bond_break,
            (unsigned long long)w.counters.events_total, mem, ws,
            (unsigned long long)pc_hash(&w));
    if (csv) fclose(out);
    if (check && !audit_ok) {
        fprintf(stderr, "pc-sim: auditoria fallida\n");
        pc_world_free(&w);
        return 1;
    }
    pc_world_free(&w);
    return 0;
}
