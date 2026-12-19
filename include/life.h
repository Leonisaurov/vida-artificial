#ifndef LIFE_H
#define LIFE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LIFE_MAX_DIM 2048u
#define LIFE_MAX_HEAT UINT32_MAX
#define LIFE_RULE_VERSION 1u

typedef enum { LIFE_EMPTY, LIFE_A, LIFE_B, LIFE_C, LIFE_R, LIFE_D, LIFE_TYPE_COUNT } LifeType;
/* Maximum usable energy (charge) stored at one site in extended chemistry. */
#define LIFE_CHARGE_MAX 15u
typedef enum { LIFE_DISPERSED, LIFE_CONTROL } LifeMode;
typedef enum { LIFE_PERIODIC, LIFE_CLOSED } LifeBoundary;
enum { LIFE_N = 1, LIFE_E = 2, LIFE_S = 4, LIFE_W = 8 };
enum { LIFE_TRANSPORT = 1, LIFE_DIFFUSION = 2, LIFE_REACTIONS = 4,
       LIFE_BONDS = 8, LIFE_ALL = 15,
       /* Experimental optional phase: rigid movement of bonded groups with
          collision rejection. Stored in the existing phases mask. */
       LIFE_COLLECTIVE = 16,
       /* Experimental optional phase: template-directed structural copying of
          bonded groups from free components, with bond-loss mutation. */
       LIFE_STRUCT_COPY = 32,
       /* Optional extended chemistry (phase 8): trivalent branching component
          D and an explicit usable-energy store (charge) at each site. */
       LIFE_EXTENDED = 64,
       /* Optional: usable charge travels together with matter when a free
          component or a bonded group moves (requires extended chemistry to
          have a non-zero reserve). */
       LIFE_CARRIED = 128,
       /* Optional: general bond rewiring/migration preserving bond count and
          energy, allowing structures to reorganize their topology. */
       LIFE_REORGANIZE = 256,
       /* Optional open universe: an external reservoir of usable energy can
          supply charge (never heat) to components. Implies LIFE_EXTENDED. */
       LIFE_OPEN_ENERGY = 512,
       /* Optional: bonded groups act as thermal walls. Diffusion across an
          edge that is not a bond and has at least one bonded endpoint is
          blocked, creating compartments with observable heat retention. */
       LIFE_COMPARTMENTS = 1024,
       /* Optional spatial energy environment (requires LIFE_OPEN_ENERGY):
          restrict reservoir supply to a spatial zone and remove accounted
          heat through a delimited heat-sink zone. */
       LIFE_SPATIAL_ENERGY = 2048,
       /* Optional structural chemistry: local rules let bonded sites
          incorporate, release and exchange composition with free neighbours,
          conserving mass, atoms, energy and bond-valence limits. Implies
          LIFE_EXTENDED. */
       LIFE_STRUCT_CHEM = 4096,
       /* Optional supply selection inside a spatial environment: the external
          transfer budget counts accepted transfers drawn uniformly from
          eligible sites inside the supply zone instead of raw random attempts
          that may fall outside the zone. Requires LIFE_SPATIAL_ENERGY. */
       LIFE_SUPPLY_TARGETED = 8192,
       /* Optional bond properties (phase 14): bonds between participating
          site types have compatibility, order/energy weight (1 or 2), a
          stability that depends on local coordination, and connected
          structures exchange usable charge along bonds losslessly. Implies
          LIFE_EXTENDED. */
       LIFE_BOND_PROPS = 16384,
       /* Optional exact bond-energy accounting for structural chemistry
          (phase 15): when a bonded site changes type, the change in incident
          bond energy is booked exactly against local heat instead of
          rejecting the transformation whenever bond energy would differ.
          Requires LIFE_BOND_PROPS and LIFE_STRUCT_CHEM. */
       LIFE_BOND_ACCOUNTING = 32768,
       /* Optional supply control (phase 17): external usable energy may only
          be delivered to free (unbonded) chemical sites, never directly to
          sites already in a bonded group. Requires LIFE_OPEN_ENERGY. */
       LIFE_SUPPLY_FREE_ONLY = 65536 };
enum { LIFE_EXT_FINITE = 0, LIFE_EXT_CONSTANT = 1, LIFE_EXT_VARIABLE = 2 };
/* Spatial zones for experimental energy availability and accounted heat sinks. */
enum { LIFE_ZONE_ALL = 0, LIFE_ZONE_LEFT = 1, LIFE_ZONE_RIGHT = 2,
       LIFE_ZONE_CENTER = 3, LIFE_ZONE_BORDER = 4,
       LIFE_SINK_NONE = 0, LIFE_SINK_RIGHT = LIFE_ZONE_RIGHT,
       LIFE_SINK_CENTER = LIFE_ZONE_CENTER, LIFE_SINK_BORDER = LIFE_ZONE_BORDER };
/* Region classification filled by life_groups() for inspection/visualisation. */
enum { LIFE_REGION_NONE = 0, LIFE_REGION_EXTERIOR = 1, LIFE_REGION_INTERIOR = 2,
       LIFE_REGION_WALL = 3, LIFE_REGION_PERIODIC = 4 };

/* Instrumentation only: event log is never saved, hashed or used by rules. */
#define LIFE_EVENT_CAPACITY 2048u
typedef enum {
    LIFE_EVENT_MOVE = 1,             /* index -> other; aux = moved type */
    LIFE_EVENT_REACTION_FORWARD,     /* A + B -> C at index; other = consumed; heat +1 */
    LIFE_EVENT_REACTION_REVERSE,     /* C -> A + B at index; other = new B; heat -1 */
    LIFE_EVENT_BOND_FORM,            /* index-other linked; heat -1 at index */
    LIFE_EVENT_BOND_BREAK,           /* index-other unlinked; heat +1 at lower site */
    LIFE_EVENT_BIRTH,                /* index = child, other = parent; aux = gene; heat -1 */
    LIFE_EVENT_DEATH,                /* index = old R now A, other = new B; heat +1 */
    LIFE_EVENT_DIFFUSION,            /* amount heat units index -> other */
    LIFE_EVENT_EXCHANGE_IN,          /* amount heat entered at index */
    LIFE_EVENT_EXCHANGE_OUT,         /* amount heat left at index */
    LIFE_EVENT_GROUP_MOVE,           /* index = origin, other = destination; amount = sites */
    LIFE_EVENT_STRUCT_COPY,          /* index = template anchor, other = copy anchor;
                                        amount = copied sites, aux = direction */
    LIFE_EVENT_BRANCH,               /* extended: A + B -> D next to a bond; no heat change */
    LIFE_EVENT_CHARGE,               /* extended: D -> C; charge +1 (usable energy) */
    LIFE_EVENT_DISCHARGE,            /* extended: charge -1 -> heat +1 (dissipation) */
    LIFE_EVENT_RELAX,                /* extended: D -> C with heat +1 (charge full) */
    LIFE_EVENT_REWIRE,               /* optional: bond i-j replaced by i-k; amount = k, aux = new dir */
    LIFE_EVENT_CARRY,                /* optional: charge amount moved with a component i -> other */
    LIFE_EVENT_SUPPLY,               /* optional open: reservoir -> charge at index; amount units */
    LIFE_EVENT_RESERVOIR_INFLOW,     /* optional open: amount usable units entered reservoir */
    LIFE_EVENT_HEAT_SINK,            /* optional spatial: amount heat removed by a sink */
    LIFE_EVENT_INCORPORATE,          /* structural chemistry: bonded site incorporates free matter;
                                        aux = old bonded type, amount = free consumed type, other = consumed site */
    LIFE_EVENT_RELEASE,              /* structural chemistry: bonded C releases free matter using charge;
                                        aux = old type C, amount = free released type, other = new free site */
    LIFE_EVENT_TRANSMUTE,            /* structural chemistry: bonded site swaps composition with a free
                                        neighbour; aux = old site type, amount = new site type */
    LIFE_EVENT_ENERGY_SHARE,         /* bond properties: charge unit moved along a bond i -> other */
    LIFE_EVENT_TYPE_MAX = 32
} LifeEventType;
enum {
    LIFE_EMASK_MOVE = 1u << 0, LIFE_EMASK_REACTION = 1u << 1,
    LIFE_EMASK_BOND = 1u << 2, LIFE_EMASK_CONTROL = 1u << 3,
    LIFE_EMASK_DIFFUSION = 1u << 4, LIFE_EMASK_EXCHANGE = 1u << 5,
    LIFE_EMASK_COLLECTIVE = 1u << 6, LIFE_EMASK_STRUCT = 1u << 7,
    LIFE_EMASK_EXTENDED = 1u << 8, LIFE_EMASK_REORG = 1u << 9,
    LIFE_EMASK_CARRY = 1u << 10, LIFE_EMASK_EXTERNAL = 1u << 11,
    LIFE_EMASK_SPATIAL = 1u << 12,
    LIFE_EMASK_STRUCTCHEM = 1u << 13,
    LIFE_EMASK_BONDPROPS = 1u << 14,
    LIFE_EMASK_ALL = 0x7FFFu
};
typedef struct {
    uint64_t seq, tick;
    uint32_t index, other;
    int64_t heat_delta;   /* change of total heat in the system */
    int64_t energy_delta; /* change of total energy in the system */
    uint32_t amount;      /* transferred units or moved sites */
    uint8_t type, aux;
    uint16_t reserved;
} LifeEvent;

typedef struct {
    uint8_t mass, a, b, internal, valence;
} LifeTypeInfo;
extern const LifeTypeInfo life_types[LIFE_TYPE_COUNT];

typedef struct {
    uint32_t heat;
    uint8_t type, bonds, gene, charge; /* charge: usable energy (extended only) */
} LifeSite;

typedef struct {
    uint32_t width, height, density, heat, mutation, phases, flux, substeps;
    LifeMode mode;
    LifeBoundary boundary;
    /* Open universes (LIFE_OPEN_ENERGY): external usable-energy reservoir.
       ext_mode selects finite (no inflow), constant (ext_rate per tick) or
       variable (ext_rate during on blocks of ext_period ticks, alternating
       with off blocks). ext_stock is the initial reservoir. ext_rate, ext_xfer
       and sink_rate are per virtual-time unit and are distributed across
       substeps with quotient and remainder; ext_period is measured in virtual
       time units (ext_period * substeps ticks per block). */
    uint32_t ext_mode, ext_stock, ext_rate, ext_period, ext_xfer;
    /* Spatial energy environment (LIFE_SPATIAL_ENERGY only): supply is only
       delivered inside supply_zone; up to sink_rate heat units per virtual
       time unit are removed in sink_zone and accounted as energy_out. */
    uint32_t supply_zone, sink_zone, sink_rate;
} LifeConfig;
/* External usable-energy ledger (runtime and saved for open worlds). */
typedef struct {
    uint64_t initial_reservoir, reservoir, inflow, supplied;
} LifeExternal;

typedef struct { uint64_t state, inc; } LifeRng;
typedef struct { uint64_t mass, a, b, energy, heat, bonds, replicators, charge, d;
                 uint64_t bond_energy;
                 uint64_t type_count[LIFE_TYPE_COUNT]; } LifeTotals;
/* Scientific counters updated on every accepted operation. They are runtime
   instrumentation: independent of the visual event ring and its mask, never
   saved, hashed or used by rules. */
typedef struct {
    uint64_t events[LIFE_EVENT_TYPE_MAX]; /* accepted operations by event type */
    uint64_t total;                       /* all accepted operations counted */
    /* Energy conversion ledger, in energy units. */
    uint64_t heat_to_bond, charge_to_bond;       /* bond formation */
    uint64_t bond_to_heat;                       /* bond breakage */
    uint64_t heat_to_internal, charge_to_internal; /* reverse reaction / birth */
    uint64_t internal_to_heat, internal_to_charge; /* exothermic decay / D->C */
    uint64_t charge_to_heat;                     /* discharge and paid work */
    uint64_t heat_to_structure, charge_to_structure; /* structural copy bonds */
    uint64_t carried_charge_units;               /* moved with matter */
    uint64_t rewires;                            /* accepted bond migrations */
    uint64_t paid_group_moves, paid_group_sites; /* collective work with charge */
    uint64_t reverse_charge_events, reverse_heat_events;
    uint64_t external_inflow_units, external_supply_units; /* open energy ledger */
    uint64_t heat_sink_units; /* heat removed by accounted spatial sinks */
    /* Supply selection accounting: raw attempts and rejected reasons. */
    uint64_t supply_attempts, supply_rejected_zone, supply_rejected_full;
    uint64_t supply_rejected_ineligible, supply_rejected_bonded;
    /* Structural chemistry accepted operations. */
    uint64_t struct_incorporations, struct_releases, struct_transmutes;
    /* Bond-property phase accepted operations. */
    uint64_t bond_props_formations, bond_props_breaks, energy_shares;
} LifeCounters;
typedef struct {
    uint64_t tick, births, mutations, deaths, next_id;
    uint64_t initial_energy, initial_mass, initial_a, initial_b;
    uint64_t energy_in, energy_out;
    uint64_t exposure[4], offspring[4];
    uint64_t seed;
} LifeHistory;
typedef struct { double transport, diffusion, chemistry, bonds, control;
                 double extended, reorganization, collective, structural_copy;
                 double external, spatial, structural_chem, bond_props; } LifeProfile;

typedef struct {
    LifeConfig config;
    size_t count;
    LifeSite *sites;
    LifeRng rng;
    LifeHistory history;
    /* Instrumentation, allocated only in control mode. */
    uint64_t *lineage, *parent, *born;
    uint8_t *snapshot;
    /* Reusable inspection workspace. */
    uint8_t *visited;
    uint32_t *queue;
    uint8_t *region_class; /* filled by life_groups(), instrumentation only */
    /* Optional event ring (instrumentation, allocated only when enabled). */
    LifeEvent *events;
    uint32_t event_head, event_count, event_mask;
    uint64_t event_total;
    bool events_on, in_step;
    LifeCounters counters; /* scientific instrumentation, independent of ring */
    LifeExternal external; /* open-energy reservoir ledger */
} LifeWorld;

typedef struct {
    uint64_t groups, largest, bonded_sites;
    uint64_t cycles;    /* graph cycle rank: bonds - bonded sites + groups */
    uint64_t branched;  /* bonded sites with degree >= 3 */
    uint64_t ring_groups;      /* groups with at least one cycle */
    uint64_t tree_groups;      /* groups with no cycles */
    uint64_t branched_groups;  /* groups containing a site of degree >= 3 */
    uint64_t max_degree;       /* largest site degree observed */
    uint64_t size_hist[8];     /* sizes 2, 3, 4, 5, 6..10, 11..20, 21..50, 51+ */
    uint64_t diverse_signatures; /* unique coarse (type, degree, bond-pair) signatures */
    uint64_t boundary_edges;   /* edges that are not bonds with a bonded endpoint */
    /* Spatial region analysis under the compartments wall rule. Regions are
       connected components of grid sites; bonded wall components are reported
       separately. In closed worlds exterior components touch the border and
       enclosed ones are interior. In periodic worlds a non-wall component that
       crosses a periodic seam is LIFE_REGION_PERIODIC (it traverses the torus);
       a component that does not wrap is a delimited interior. */
    uint64_t wall_blocked_edges;      /* boundary_edges actually blocking diffusion */
    uint64_t permeable_boundary_edges;/* boundary_edges left permeable by the phase */
    uint64_t interior_regions, exterior_regions;
    uint64_t periodic_regions;       /* periodic components wrapping across a seam */
    uint64_t interior_sites, exterior_sites, periodic_sites;
    uint64_t interior_heat, exterior_heat, periodic_heat;
    uint64_t largest_interior;
} LifeGroups;

uint32_t life_rng_next(LifeRng *rng);
void life_rng_seed(LifeRng *rng, uint64_t seed, uint64_t stream);
uint32_t life_rng_bounded(LifeRng *rng, uint32_t bound);
LifeConfig life_default_config(void);
bool life_world_create(LifeWorld *world, const LifeConfig *config, uint64_t seed);
bool life_world_clone(LifeWorld *destination, const LifeWorld *source);
void life_world_destroy(LifeWorld *world);
bool life_neighbor(const LifeWorld *world, size_t index, unsigned direction, size_t *out);
bool life_zone_contains(uint32_t zone, uint32_t x, uint32_t y, uint32_t width, uint32_t height);
bool life_try_bond(LifeWorld *world, size_t index, unsigned direction);
bool life_break_bond(LifeWorld *world, size_t index, unsigned direction);
/* Bond properties are deterministic functions of the participating types and
   local coordination when LIFE_BOND_PROPS is active; in legacy worlds the
   weight is uniformly 1 and stability 1. */
unsigned life_bond_weight(const LifeWorld *world, size_t i, size_t j);
unsigned life_bond_stability(const LifeWorld *world, size_t index, unsigned direction);
bool life_try_reaction(LifeWorld *world, size_t index, unsigned direction);
bool life_try_structural(LifeWorld *world, size_t index, unsigned direction);
bool life_exchange(LifeWorld *world, size_t index, int64_t amount);
bool life_step(LifeWorld *world, LifeProfile *profile);
LifeTotals life_totals(const LifeWorld *world);
bool life_validate(const LifeWorld *world);
bool life_balanced(const LifeWorld *world);
bool life_groups(LifeWorld *world, LifeGroups *groups);
uint64_t life_hash(const LifeWorld *world);
bool life_events_enable(LifeWorld *world, uint32_t mask);
void life_events_set_mask(LifeWorld *world, uint32_t mask);
void life_events_disable(LifeWorld *world);
uint64_t life_events_total(const LifeWorld *world);
size_t life_events_poll(const LifeWorld *world, uint64_t after_seq,
                        LifeEvent *out, size_t max, uint64_t *next_seq);
size_t life_events_recent(const LifeWorld *world, LifeEvent *out, size_t max);
void life_counters_get(const LifeWorld *world, LifeCounters *out);
bool life_save(const LifeWorld *world, const char *path);
bool life_load(LifeWorld *world, const char *path);
#ifdef LIFE_SDL
typedef struct {
    const char *video_driver;
    unsigned fps;
    bool software;
    uint64_t frame_limit;
    const char *scenario_id; /* NULL: show selector or keep current world */
    const char *load_path;   /* optional path for exact restart after load */
    bool skip_picker;        /* use the current world instead of the initial selector */
} LifeUiOptions;
int life_graphics_info(void);
int life_ui(LifeWorld *world, const LifeUiOptions *options);
#endif
#endif
