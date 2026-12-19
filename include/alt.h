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
    uint64_t events_total;
} AltCounters;

typedef struct {
    int groups, largest, bonded_sites, edges, cycles, branched, ring_groups,
        max_degree, distinct_sigs;
    uint64_t charge_in_groups, charge_in_free, potential, internal, heat,
             charge, free_sites, occupied, active_sites, chem_energy,
             atom_a, atom_b, mass;
} AltSnapshot;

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
bool alt_world_destroy_check(const AltWorld *w);
#define ALT_SCENARIO_COUNT 6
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

#endif
