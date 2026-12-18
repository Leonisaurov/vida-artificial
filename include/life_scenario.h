#ifndef LIFE_SCENARIO_H
#define LIFE_SCENARIO_H

#include "life.h"

/* Reproducible prepared worlds for guided observation. They are teaching
   configurations, not evidence of spontaneous emergence. */
typedef enum { LIFE_SCENARIO_GUIDED, LIFE_SCENARIO_EXPERIMENTAL } LifeScenarioCategory;
typedef struct {
    const char *id;
    const char *name;
    const char *summary;
    const char *objective;
    const char *hint;
    uint64_t seed;
    unsigned suggested_view; /* 0 matter, 1 heat, 2 energy, 3 structure, 4 charge */
    bool start_paused;
    LifeScenarioCategory category;
} LifeScenarioInfo;

int life_scenario_count(void);
const LifeScenarioInfo *life_scenario_info(int index);
int life_scenario_find(const char *id);
LifeConfig life_scenario_config(int index);
bool life_scenario_create(LifeWorld *world, int index);

#endif
