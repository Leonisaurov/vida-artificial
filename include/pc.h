#ifndef PC_H
#define PC_H
/* Third experimental engine (phase 23): abstract protocell-like matter.
   Completely separate from life and alt engines.  Every component is matter;
   boundaries, energy cycles and hereditary patterns are configurations of
   those components, never privileged agents.  All arithmetic is integer and
   every operation preserves the exact ledger:

     internal(type) + potential + heat + charge + reservoir + flow_out
     - flow_in == constant initial total

   Reservoir energy enters only as accounted charge ("flow_in"); sink removes
   heat only into "flow_out".  No rule turns dispersed heat into charge. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PC_CHARGE_MAX 15u
#define PC_MAX_HEAT 1000000000u
#define PC_TYPE_COUNT 7
#define PC_ACTIVE_BIT 0x80u
#define PC_BONDS_MASK 0x0Fu

/* Component types.  0 empty.  X/Y are membrane units, Z/W are chemical
   energy-store isomers, P is a template monomer and Q its complement. */
enum {
    PC_EMPTY = 0, PC_X = 1, PC_Y = 2, PC_Z = 3, PC_W = 4,
    PC_P = 5, PC_Q = 6
};

/* Arms: 4 directions N,E,S,W (bits 0..3), each an arm class 0..3. */
typedef struct {
    uint32_t heat;
    uint8_t type;   /* 0..7 */
    uint8_t bonds;  /* N=1,E=2,S=4,W=8 + PC_ACTIVE_BIT energetic state */
    uint8_t orient; /* 0..3 discrete rotation */
    uint8_t charge; /* 0..15 usable chemical energy */
} PcSite;           /* 8 bytes */

typedef struct {
    int width, height;
    bool periodic;         /* wrap-around edges (default false) */
    bool membrane_bonds;   /* X/Y/Z can form selective bonds into chains */
    bool selective_flux;   /* membrane bonds attenuate heat/charge transfer */
    bool cycle_enabled;    /* Z <-> W chemical cycle with local charge */
    bool template_bonds;   /* P/Q complementary bonding */
    bool template_copy;    /* local monomer incorporation along template */
    bool thermal;          /* heat diffusion and allowed sharing */
    bool transport;        /* free site movement and rotations */
    bool supply;           /* accounted external reservoir delivery */
    bool sink;             /* accounted heat removal */
    uint32_t barrier_form, barrier_break;
    uint32_t form_rate, break_rate, move_rate, rotate_rate;
    uint32_t cycle_rate, share_rate, diffuse_rate;
    uint32_t supply_rate, supply_period, supply_tries;
    uint32_t sink_rate, sink_period;
    uint32_t copy_rate;
    uint64_t reservoir;       /* initial external reservoir */
    uint64_t supply_limit;    /* cap on delivered energy, 0 = none */
    uint64_t seed;
    bool step_audit;
} PcConfig;

typedef struct {
    uint64_t bond_form, bond_break, form_rej_incompat, form_rej_barrier,
             form_rej_heat, break_rej_barrier, break_rej_heat;
    uint64_t moves, rotations;
    uint64_t cycle_zw, cycle_wz, cycle_rej, cycle_spent_charge;
    uint64_t charge_spent_bonds, charge_to_heat;
    uint64_t charge_shared, heat_diffused, heat_blocked, charge_blocked;
    uint64_t supply_attempts, supply_delivered, supply_rejected_full,
             supply_rejected_reservoir, supply_rejected_ineligible,
             supply_rejected_limit;
    uint64_t sink_units;
    uint64_t copy_attempts, copy_success, copy_rej_template, copy_rej_energy,
             copy_rej_site;
    uint64_t template_bond_form, template_bond_break;
    uint64_t events_total;
} PcCounters;

typedef struct {
    int groups, largest, bonded_sites, edges, cycles, max_degree,
        distinct_sigs, membranes, closed_membranes, templates;
    uint64_t occupied, free_sites, internal, potential, heat, charge,
             active_sites, atom_x, atom_y, atom_z, atom_w, atom_p, atom_q,
             mass, charge_in_groups, charge_in_free;
} PcSnapshot;

typedef struct {
    int width, height;
    size_t count;
    PcSite *sites;
    PcConfig config;
    uint64_t tick;
    uint64_t rng;
    uint64_t reservoir_initial, reservoir, supplied;
    uint64_t flow_in, flow_out;
    uint64_t initial_charge;
    uint64_t counters_rebase_tick;
    PcCounters counters;
    int64_t initial_total;
    /* instrumentation workspace, allocated once, never saved */
    uint8_t *seen;
    uint32_t *queue;
    uint32_t *group_id;
    int32_t *canon_buf;
    size_t canon_cap;
} PcWorld;

/* tables and accounting (pc_energy.c) */
unsigned pc_internal(uint8_t type);
unsigned pc_mass(uint8_t type);
uint8_t pc_arms(uint8_t type, uint8_t orient, int dir);
unsigned pc_valence(const PcConfig *c, uint8_t type);
unsigned pc_bond_class(const PcConfig *c, uint8_t ta, uint8_t oa, int d,
                       uint8_t tb, uint8_t ob);
int64_t pc_potential_energy(const PcWorld *w);
int64_t pc_total_energy(const PcWorld *w);
bool pc_audit(const PcWorld *w);
uint64_t pc_charge_sum(const PcWorld *w);

/* lifecycle and stepping (pc.c) */
void pc_config_default(PcConfig *c);
bool pc_fixture(PcWorld *w, const char *name);
bool pc_world_init(PcWorld *w, const PcConfig *c);
void pc_world_free(PcWorld *w);
bool pc_step(PcWorld *w);
uint32_t pc_rand(PcWorld *w, uint32_t n);
bool pc_chance(PcWorld *w, uint32_t percent);
uint64_t pc_hash(const PcWorld *w);

/* local rules (pc_rules.c) */
bool pc_try_bond(PcWorld *w, int x, int y, int d);
bool pc_try_break(PcWorld *w, int x, int y, int d);
bool pc_try_cycle(PcWorld *w, int x, int y);
bool pc_try_copy(PcWorld *w, int x, int y, int d);
void pc_rules_phase(PcWorld *w);
void pc_cycle_phase(PcWorld *w);
void pc_copy_phase(PcWorld *w);

/* transport, thermal and flux (pc_transport.c) */
bool pc_try_move(PcWorld *w, int x, int y, int d);
bool pc_try_rotate(PcWorld *w, int x, int y);
void pc_transport_phase(PcWorld *w);
void pc_thermal_phase(PcWorld *w);
void pc_share_phase(PcWorld *w);
void pc_supply_sink_phase(PcWorld *w);

/* instrumentation (pc_metrics.c) */
void pc_measure(PcWorld *w, PcSnapshot *out);
uint64_t pc_canonical_sig(const PcWorld *w, const uint32_t *cells, int n,
                          int32_t *buf, size_t cap);
size_t pc_memory_bytes(const PcWorld *w, size_t *workspace_out);

/* save (pc_save.c) */
bool pc_save(const PcWorld *w, const char *path);
bool pc_load(PcWorld *w, const char *path);

#endif
