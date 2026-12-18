#ifndef LIFE_TRACK_H
#define LIFE_TRACK_H

#include "life.h"

/* Observational structural tracking (instrumentation only).
   It reads the world after each step and never writes to it, consumes no
   RNG and is not part of the saved/hashed state. Identity criteria are
   explicit and deliberately conservative:
     - a current bonded component that contains the main part (maximum site
       overlap, ties broken by lower previous id) of a previous tracked
       component inherits that identity;
     - additional components made from a split inherit a new child identity
       with parent_id set to the split component;
     - when the main parts of several tracked components unite, the largest
       overlap keeps the identity and the others are recorded as merged and
       become inactive;
     - a component with no site overlap can only keep an identity when it is
       the unique match of an unmatched previous component with the same
       size, bond count, cycle count and type composition (rigid translation
       heuristic for group movement); ambiguous matches are not attributed;
     - a component whose main part is no longer present is marked lost.
   Composition changes and growth/shrinkage keep the identity because the
   sites persist; splits, merges, moves and losses are recorded in the log. */
#define LIFE_TRACK_SAMPLE_MAX 256u
#define LIFE_TRACK_LOG_MAX 256u

typedef enum {
    LIFE_TRACK_START = 1, LIFE_TRACK_GROW, LIFE_TRACK_SHRINK,
    LIFE_TRACK_CHANGE, LIFE_TRACK_SPLIT, LIFE_TRACK_MERGE,
    LIFE_TRACK_MOVE, LIFE_TRACK_LOST
} LifeTrackKind;

typedef struct {
    uint64_t tick;
    uint32_t id, size, bonds, cycles;
    uint32_t counts[LIFE_TYPE_COUNT];
    uint64_t charge, heat, internal, energy, bond_energy;
} LifeTrackSample;

typedef struct {
    uint64_t tick;
    uint8_t kind;
    uint32_t id;      /* identity after the transition (or lost id) */
    uint32_t other;   /* merged identity, split fragment or parent */
    uint32_t from_size, to_size;
    uint32_t site;    /* representative site at the observed transition */
} LifeTrackLog;

typedef struct {
    uint32_t id, root_id, parent_id;
    uint32_t birth_tick, end_tick;
    bool active, focal, family;
    uint32_t size, bonds, cycles;
    uint32_t counts[LIFE_TYPE_COUNT];
    uint64_t charge, heat, internal, energy, bond_energy;
    uint32_t splits, merges, moves;
} LifeTrackInfo;

typedef struct {
    uint32_t id;
    uint32_t size;
    uint32_t *sites;
    uint8_t *types;
    uint8_t *bonds;
    uint8_t *charges;
} LifeTrackComp;

typedef struct {
    bool active, has_focus;
    uint32_t primary_id, root_id, next_id;
    size_t world_count;
    size_t prev_count;
    LifeTrackComp *prev;
    uint8_t *prev_focus_site;
    size_t info_count, info_cap;
    LifeTrackInfo *infos;
    LifeTrackSample samples[LIFE_TRACK_SAMPLE_MAX];
    uint32_t sample_head, sample_count;
    LifeTrackLog logs[LIFE_TRACK_LOG_MAX];
    uint32_t log_head, log_count;
    uint64_t splits_total, merges_total, moves_total, losses_total;
    uint64_t last_tick;
    /* Last tick at which any member of the family was active. Origin
       identity (root_id / id 1) and family persistence are distinct: a
       fragment can keep the family alive after the origin is lost. */
    uint64_t last_active_tick;
} LifeTracker;

void life_tracker_init(LifeTracker *tracker);
void life_tracker_free(LifeTracker *tracker);
bool life_tracker_begin(LifeTracker *tracker, const LifeWorld *world, size_t site);
bool life_tracker_advance(LifeTracker *tracker, const LifeWorld *world);
const LifeTrackInfo *life_tracker_current(const LifeTracker *tracker);
const LifeTrackInfo *life_tracker_info(const LifeTracker *tracker, uint32_t id);
const LifeTrackInfo *life_tracker_at_site(const LifeTracker *tracker, size_t site);
bool life_tracker_primary_site(const LifeTracker *tracker, size_t *site);
size_t life_tracker_log_recent(const LifeTracker *tracker, LifeTrackLog *out, size_t max);
size_t life_tracker_samples(const LifeTracker *tracker, LifeTrackSample *out, size_t max);

#endif
