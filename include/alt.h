#ifndef ALT_H
#define ALT_H
/* Second experimental engine (phase 18): directional-affinity universe with a
   potential-energy ledger.  Independent of the original life engine: its own
   state, rules, accounting, transport, instrumentation, serialization, CLI
   and SDL3 view.  The original engine and its save formats v1-v5 are untouched. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ALT_CHARGE_MAX 15u
#define ALT_MAX_HEAT 1000000000u
#define ALT_TYPE_COUNT 5
#define ALT_ACTIVE_BIT 0x80u   /* energetic (excited) chemical state in bonds */
#define ALT_BONDS_MASK 0x0Fu   /* N,E,S,W bond bits */

typedef struct {
    uint32_t heat;
    uint8_t type;   /* 0 empty, 1 A, 2 B, 3 C, 4 D */
    uint8_t bonds;  /* N=1,E=2,S=4,W=8 */
    uint8_t orient; /* 0..3 discrete rotation of the arm pattern */
    uint8_t charge; /* 0..15 usable charge */
} AltSite;          /* 8 bytes; arms are derived from type+orient */

enum {
    ALT_MODE_A = 0, /* legacy-like: type compatibility, heat-paid bonds */
    ALT_MODE_B = 1, /* potential bonds, no directional arms */
    ALT_MODE_C = 2, /* directional arms + affinity/valence, heat-paid */
    ALT_MODE_D = 3  /* directional arms + affinity/valence + potential */
};

typedef struct {
    int width, height;
    bool arms;        /* directional arm compatibility (geometry presence) */
    bool affinity;    /* arm values must match (diff <= 1), weight=min */
    bool arm_valence; /* valence cap equals number of arms (else legacy) */
    bool potential;   /* potential ledger: formation releases, break costs */
    bool chemistry;   /* local composition transformations */
    bool transport;   /* free particle movement and free rotations */
    bool thermal;     /* local heat diffusion and bond charge sharing */
    bool group_move;  /* paid rigid translation of bonded groups */
    bool structural_dynamics; /* graph-compatible reorientation and leaf pivot */
    bool supply;      /* finite reservoir delivers charge to free sites */
    bool sink;        /* accounted heat sink on the right half */
    uint32_t barrier_form, barrier_break;
    uint64_t reservoir;
    uint32_t supply_rate, supply_period; /* per virtual unit (ticks) */
    uint32_t sink_rate, sink_period;
    uint32_t form_rate, break_rate, rotate_rate, move_rate, group_rate;
    uint32_t chem_rate, share_rate, diffuse_rate, supply_tries;
    uint32_t exchange_zone; /* 0 all, 1 left, 2 right */
    bool supply_free_only; /* only free (unbonded) sites receive charge */
    bool supply_excite;    /* external supply activates free particles' chemical
                              state (reservoir energy -> chemical energy) */
    bool step_audit;       /* per-step exact audit (instrumentation switch) */
    uint32_t active_cost;  /* energy to externally excite a free particle */
    uint64_t seed;
    bool selective;        /* phase-20 compact complementary affinity table */
    bool alignment;        /* local free-particle alignment to facing arms */
    bool catalysis;        /* abstract catalyst neighbour rule (on by default) */
    uint64_t supply_limit; /* 0 = none; cap on total reservoir energy drawn */
    bool branched;         /* phase-21 compact branched chemistry table */
} AltConfig;

typedef struct {
    uint64_t bond_form, bond_break, form_rej_incompat, form_rej_barrier,
             form_rej_heat, break_rej_barrier, break_rej_heat;
    uint64_t rotations, moves, group_moves, group_move_rejected;
    uint64_t chem_incorporate, chem_release, chem_exchange;
    uint64_t chem_rej, chem_heat_rejected;
    uint64_t charge_shared_units, heat_diffused_units;
    uint64_t charge_supplied, supply_rejected_zone, supply_rejected_ineligible,
             supply_rejected_bonded, supply_rejected_full,
             supply_rejected_active, supply_rejected_empty_reservoir,
             supply_attempts;
    uint64_t charge_spent_bonds, charge_spent_chem, charge_spent_move;
    uint64_t charge_to_heat, heat_sink_units;
    uint64_t charge_from_chem, charge_to_chem;
    uint64_t excitation_supplied, excitation_energy;
    uint64_t chem_relax, chem_transfer, chem_free_reaction, chem_catalyzed;
    uint64_t chem_reorient, chem_pivot, chem_orient, chem_excite_charge;
    uint64_t chem_rej_incompat, chem_rej_energy, chem_rej_bonds;
    uint64_t bond_heat_released, bond_heat_absorbed;
    /* phase 20: energetic attribution and selective local rules */
    uint64_t chem_relax_free, chem_relax_bonded;
    uint64_t chem_transfer_from_free, chem_transfer_to_bonded;
    uint64_t charge_free_to_group;
    uint64_t chem_align;
    uint64_t supply_rejected_limit;
    uint64_t events_total;
} AltCounters;

typedef struct {
    int groups, largest, bonded_sites, edges, cycles, branched, ring_groups,
        max_degree, distinct_sigs;
    uint64_t charge_in_groups, charge_in_free, potential, internal, heat,
             charge, free_sites, occupied, active_sites, chem_energy,
             atom_a, atom_b, mass;
} AltSnapshot;

typedef struct AltTrace AltTrace;

typedef struct {
    int width, height;
    size_t count;
    AltSite *sites;
    AltConfig config;
    uint64_t tick;
    uint64_t rng;
    uint64_t reservoir_initial, reservoir, supplied;
    uint64_t initial_charge;
    uint64_t initial_atom_a, initial_atom_b, atom_a_disturbed, atom_b_disturbed;
    int64_t disturbance_out; /* signed net energy exported (negative = work in) */
    uint64_t charge_disturbed, disturbance_sites;
    int disturb_bonded_before, disturb_bonded_immediate;
    int disturb_groups_before, disturb_groups_immediate;
    uint64_t supply_done, sink_done;
    uint64_t sink_out;
    uint64_t group_moves, moves, rotations;
    AltCounters counters;
    int64_t initial_total; /* ledger reference for audit */
    /* preallocated observation workspace (no per-step allocation) */
    uint8_t *seen;
    uint32_t *queue;
    uint32_t *group_id;
    int32_t *canon_buf;
    size_t canon_cap;
    /* instrumentation: sampled history and canonical signature list */
    uint64_t *sig_hashes;
    size_t sig_count, sig_cap;
    uint64_t groups_sum, samples, active_frames;
    int64_t turnover_sum;
    uint8_t *prev_bonded, *first_bonded;
    uint64_t first_bonded_sites, first_still_bonded;
    uint64_t max_charge_in_groups, sum_charge_in_groups, frames_group_charge;
    uint64_t canonical_cmp_ops;
    /* Optional phase-22 exact instrumentation.  Never saved, hashed or part
       of the physical state; NULL disables all hooks. */
    AltTrace *trace;
} AltWorld;

/* energy accounting (alt_energy.c) */
unsigned alt_bond_weight(const AltConfig *c, uint8_t type_a, uint8_t orient_a,
                         int dir, uint8_t type_b, uint8_t orient_b);
unsigned alt_valence(const AltConfig *c, uint8_t type);
uint8_t alt_arms(const AltConfig *c, uint8_t type, uint8_t orient);
uint8_t alt_arm_at(const AltConfig *c, const AltSite *s, int d);
int64_t alt_total_energy(const AltWorld *w, int64_t *bond_energy_out);
bool alt_audit(const AltWorld *w, int64_t *bond_energy_out);
uint64_t alt_charge_sum(const AltWorld *w);
int64_t alt_potential_energy(const AltWorld *w);
int64_t alt_chemical_energy(const AltWorld *w);
int alt_site_mass(uint8_t type);
unsigned alt_site_degree(uint8_t bonds);
bool alt_site_active(const AltSite *s);

/* world lifecycle and stepping (alt.c) */
bool alt_world_init(AltWorld *w, const AltConfig *c);
void alt_world_free(AltWorld *w);
void alt_config_default(AltConfig *c);
void alt_config_mode(AltConfig *c, int mode);
/* Phase-21 recommended experimental preset (branched chemistry, alignment,
   catalysis, mode D).  Previous defaults remain unchanged for compatibility. */
void alt_config_recommended(AltConfig *c);
bool alt_world_destroy_check(const AltWorld *w);
#define ALT_SCENARIO_COUNT 17
const char *alt_scenario_name(int scenario);
bool alt_scenario_init(AltWorld *w, const AltConfig *base, int scenario);
void alt_rebase(AltWorld *w);
bool alt_disturb(AltWorld *w, uint32_t count);
bool alt_step(AltWorld *w);
uint32_t alt_rand(AltWorld *w, uint32_t n);
bool alt_chance(AltWorld *w, uint32_t percent);
uint64_t alt_hash(const AltWorld *w);

/* rules (alt_rules.c) */
bool alt_try_bond(AltWorld *w, int x, int y, int d);
bool alt_try_break(AltWorld *w, int x, int y, int d);
bool alt_try_rotate(AltWorld *w, int x, int y);
bool alt_try_exchange(AltWorld *w, int x, int y, int d);
bool alt_try_relax(AltWorld *w, int x, int y);
bool alt_try_transfer(AltWorld *w, int x, int y, int d);
bool alt_try_excite(AltWorld *w, int x, int y);
bool alt_try_reorient(AltWorld *w, int x, int y);
bool alt_try_pivot(AltWorld *w, int x, int y, int d);
bool alt_try_align(AltWorld *w, int x, int y);
void alt_rules_phase(AltWorld *w);
void alt_chemistry_phase(AltWorld *w);

/* transport / thermal (alt_transport.c) */
bool alt_try_move(AltWorld *w, int x, int y, int d);
bool alt_try_group_move(AltWorld *w, int x, int y, int d);
void alt_transport_phase(AltWorld *w);
void alt_thermal_phase(AltWorld *w);
void alt_supply_sink_phase(AltWorld *w);

/* instrumentation (alt_metrics.c) */
void alt_measure(AltWorld *w, AltSnapshot *out);
void alt_sample(AltWorld *w);
uint64_t alt_canonical_sig(const AltWorld *w, const uint32_t *cells, int n,
                           int32_t *buf, size_t cap);
uint64_t alt_persistence_permille(AltWorld *w);
size_t alt_memory_bytes(const AltWorld *w, size_t *workspace_out);
bool alt_signature_validate(const AltConfig *c, uint8_t type, uint8_t orient,
                            uint8_t bonds);

/* Observational structural metrics (phase 20, alt_observe.c).  These routines
   are strictly read-only: they never modify the world, never consume the
   simulation RNG and are not part of the saved state or world hash. */
typedef struct {
    int size;
    int edges, cycles, max_degree, branched;
    uint32_t counts[ALT_TYPE_COUNT];
    uint32_t anchor;
    uint64_t sig; /* canonical signature under translation/rotation */
} AltStructDesc;
/* Fill descriptors of bonded components (returned count, capped at cap). */
int alt_observe_components(const AltWorld *w, AltStructDesc *out, int cap);
/* Exact equivalent under translation/rotation (requires same composition). */
bool alt_struct_equivalent(const AltStructDesc *a, const AltStructDesc *b);
/* Composition-pattern similarity in [0,1] between two descriptors. */
double alt_composition_similarity(const AltStructDesc *a,
                                  const AltStructDesc *b);
/* Best partial structural similarity in [0,1] under 4 rotations and
   translation, comparing types and relative bond patterns of anchored cells. */
double alt_partial_similarity(const AltWorld *w, uint32_t seed_a,
                              uint32_t seed_b);
typedef struct AltObserver AltObserver;
typedef struct {
    uint64_t updates;
    uint64_t initial_structures, final_structures;
    uint64_t sig_classes, composition_classes;
    uint64_t equivalent_pairs, related_pairs;
    uint64_t new_structures, new_related, new_independent;
    uint64_t fragments, modified, original_survivors;
    uint64_t turnover_persist;
    uint64_t max_partial_x100;
    /* Phase-21 temporal tracking of structures across the whole run. */
    uint64_t track_created, track_ended, track_active;
    uint64_t track_preserved, track_moved, track_rotated;
    uint64_t track_grew, track_shrank;
    uint64_t track_fragmented, track_merged, track_reconfigured;
    uint64_t track_cells_added, track_cells_removed;
    uint64_t track_new_related, track_new_related_later, track_new_independent;
    uint64_t track_mean_life_x100, track_max_age;
    uint64_t history_classes;
    /* Phase-21 observer cost counters and compartment metric. */
    uint64_t sig_comparisons, geom_comparisons;
    uint64_t enclosed_regions;
    /* Optional observational particle identifiers (provenance only). */
    uint64_t particle_ids_assigned, particle_ids_carried,
             particle_ids_moved;
    uint64_t provenance_inherited_cells, provenance_new_cells;
    /* Phase-22 observer change tracking. */
    uint64_t skipped_updates;
} AltObserverSummary;
AltObserver *alt_observer_create(void);
void alt_observer_free(AltObserver *obs);
void alt_observer_update(AltObserver *obs, const AltWorld *w);
void alt_observer_summary(const AltObserver *obs, AltObserverSummary *out);
/* Optional observational particle IDs (phase 21).  They are maintained only
   inside the observer, never in the world, RNG or hash. */
void alt_observer_enable_particle_ids(AltObserver *obs, bool enabled);
bool alt_observer_particle_id(const AltObserver *obs, uint32_t cell,
                              uint32_t *pid_out);
size_t alt_observer_memory_bytes(const AltObserver *obs);

/* ---- Phase-22 exact matter trace (alt_trace.c) ----
   Optional instrumentation driven by the operations actually performed by
   the engine.  Every initial A and B atom receives a unique id; a cell of
   type C/D carries one A atom and one B atom.  Operations move, merge or
   split those atom ids and record classified events.  The trace lives
   outside AltWorld state: it is not serialized, hashed, does not consume
   RNG and never writes to the world, so enabling it cannot alter
   trajectories. */
enum {
    ALT_TRACE_MOVE = 1,
    ALT_TRACE_GROUP_MOVE,
    ALT_TRACE_BOND_FORM,
    ALT_TRACE_BOND_BREAK,
    ALT_TRACE_FUSION,
    ALT_TRACE_FRAGMENTATION,
    ALT_TRACE_ATTACH,
    ALT_TRACE_DETACH,
    ALT_TRACE_INCORPORATE,
    ALT_TRACE_RELEASE,
    ALT_TRACE_ISOMERISE,
    ALT_TRACE_FREE_REACTION,
    ALT_TRACE_CATALYZED,
    ALT_TRACE_PIVOT,
    ALT_TRACE_ORIENT,
    ALT_TRACE_REMOVE,
    ALT_TRACE_RELAX,
    ALT_TRACE_TRANSFER,
    ALT_TRACE_EXCITE,
    ALT_TRACE_ALIGN
};
typedef struct {
    uint8_t kind;
    uint8_t dir;
    uint16_t flags;
    uint32_t cell_a, cell_b;
    uint32_t atom_a1, atom_b1, atom_a2, atom_b2;
} AltTraceEvent;
typedef struct {
    uint64_t events;
    uint64_t moves, group_moves, group_move_cells;
    uint64_t bond_formed, bond_broken, fusions, cycles_formed,
             fragmentations, attachments, detachments;
    uint64_t incorporate, release, isomerise, free_reaction, catalyzed,
             pivots, orientations;
    uint64_t relax, transfer, excite, align;
    uint64_t removed_sites, removed_atom_a, removed_atom_b;
    uint64_t atom_a_total, atom_b_total, live_atom_a, live_atom_b;
    uint64_t logged_events, events_truncated;
    int audit_ok;
} AltTraceSummary;
AltTrace *alt_trace_create(const AltWorld *w, size_t max_events);
void alt_trace_free(AltTrace *t);
bool alt_trace_attach(AltWorld *w, AltTrace *t);
void alt_trace_detach(AltWorld *w);
void alt_trace_summary(const AltTrace *t, const AltWorld *w,
                       AltTraceSummary *out);
bool alt_trace_audit(const AltTrace *t, const AltWorld *w);
uint32_t alt_trace_atom_a(const AltTrace *t, uint32_t cell);
uint32_t alt_trace_atom_b(const AltTrace *t, uint32_t cell);
int alt_trace_event_count(const AltTrace *t);
bool alt_trace_event(const AltTrace *t, int idx, AltTraceEvent *out);
/* Engine instrumentation hooks (called only when w->trace != NULL). */
void alt_trace_on_move(AltWorld *w, size_t from, size_t to);
void alt_trace_on_group_move(AltWorld *w, const uint32_t *origins,
                             uint32_t n, int dir);
void alt_trace_on_bond(AltWorld *w, size_t a, int dir, size_t b);
void alt_trace_on_break(AltWorld *w, size_t a, int dir, size_t b);
void alt_trace_on_merge(AltWorld *w, size_t keep, size_t gone, int kind);
void alt_trace_on_split(AltWorld *w, size_t keep, size_t gone, int kind);
void alt_trace_on_transform(AltWorld *w, size_t cell, int kind);
void alt_trace_on_pivot(AltWorld *w, size_t from, size_t to);
void alt_trace_on_orient(AltWorld *w, size_t cell);
void alt_trace_on_remove(AltWorld *w, size_t cell);

/* serialization (alt_save.c) */
bool alt_save(const AltWorld *w, const char *path);
bool alt_load(AltWorld *w, const char *path);

/* reference tables */
extern const uint16_t alt_internal[ALT_TYPE_COUNT];
extern const uint8_t alt_active_energy[ALT_TYPE_COUNT];
extern const uint8_t alt_mass[ALT_TYPE_COUNT];      /* elemental mass/composition */
extern const uint8_t alt_occupancy[ALT_TYPE_COUNT]; /* spatial occupancy 0/1 */
extern const uint8_t alt_atom_a[ALT_TYPE_COUNT];
extern const uint8_t alt_atom_b[ALT_TYPE_COUNT];
extern const uint8_t alt_legacy_valence[ALT_TYPE_COUNT];
extern const uint8_t alt_base_arms[ALT_TYPE_COUNT][4];
/* Phase-20 compact selective affinity table: value 1 (donor) faces 3
   (acceptor) with weight 3; 2 faces 2 with weight 1; no other pair is
   compatible while affinity is enabled.  Zeros mean no arm (A={N:1},
   B={N:3}, C={N:1,S:3}, D={N:1,E:2}).  With selective=true and affinity=false only the
   presence of facing nonzero arms matters (weight 1), separating geometry
   from chemical selectivity. */
extern const uint8_t alt_select_arms[ALT_TYPE_COUNT][4];
/* Phase-21 compact branched chemistry table (used only when
   config.branched=true).  Arm geometry, affinity class and energetic weight
   remain separate: arm values 1 (donor), 3 (acceptor) and 2 (weak) are read
   from this geometry table, while alt_bond_weight derives the energetic
   weight from the affinity class pair.  A={N,E,S:1}, B={N,E:3,S:2},
   C={N:1,E:3}, D={N:1,E:3,S:2,W:2}: 3- and 4-connected sites, differentiated
   surfaces and two complementary affinity classes (1<->3 weight 3,
   2<->2 weight 1).  With affinity=false only facing nonzero arms matter. */
extern const uint8_t alt_branch_arms[ALT_TYPE_COUNT][4];
unsigned alt_branch_affinity_weight(uint8_t arm_a, uint8_t arm_b);

#endif
