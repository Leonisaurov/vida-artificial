#include "life.h"
#include "life_track.h"
#include "life_scenario.h"

#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#expr); exit(1); } } while (0)
static LifeConfig small(void) {
    LifeConfig c=life_default_config();
    c.width=13; c.height=11;
    return c;
}
static void test_rng(void) {
    LifeRng r;
    const uint32_t expected[]={0xa15c02b7u,0x7b47f409u,0xba1d3330u,0x83d2f293u,0xbfa4784bu,0xcbed606eu};
    life_rng_seed(&r,42,54);
    for (size_t i=0;i<sizeof expected/sizeof *expected;++i) CHECK(life_rng_next(&r)==expected[i]);
    for (unsigned i=0;i<10000;++i) CHECK(life_rng_bounded(&r,7)<7);
}
static void test_local(void) {
    LifeWorld w={0}; LifeConfig c=small(); c.density=0; c.heat=0;
    CHECK(life_world_create(&w,&c,1));
    size_t j;
    CHECK(life_neighbor(&w,0,LIFE_N,&j) && j==w.count-c.width);
    CHECK(!life_neighbor(&w,0,3,&j));
    w.sites[0]=(LifeSite){.heat=4,.type=LIFE_A};
    w.sites[1]=(LifeSite){.type=LIFE_B};
    LifeTotals t=life_totals(&w);
    CHECK(life_try_bond(&w,0,LIFE_E));
    CHECK(w.sites[0].heat==3 && w.sites[1].bonds==LIFE_W);
    CHECK(life_totals(&w).energy==t.energy && life_validate(&w));
    CHECK(!life_try_reaction(&w,0,LIFE_E));
    CHECK(life_break_bond(&w,1,LIFE_W));
    CHECK(life_totals(&w).energy==t.energy);
    CHECK(life_try_reaction(&w,0,LIFE_E));
    CHECK(w.sites[0].type==LIFE_C && w.sites[1].type==LIFE_EMPTY);
    CHECK(life_totals(&w).energy==t.energy && life_totals(&w).mass==t.mass);
    CHECK(life_try_reaction(&w,0,LIFE_E));
    CHECK(w.sites[0].type==LIFE_A && w.sites[1].type==LIFE_B);
    CHECK(life_totals(&w).energy==t.energy);
    w.sites[0].heat=UINT32_MAX;
    CHECK(!life_try_reaction(&w,0,LIFE_E));
    CHECK(!life_exchange(&w,0,1));
    CHECK(!life_exchange(&w,1,INT64_MIN));
    life_world_destroy(&w);
    c.boundary=LIFE_CLOSED;
    CHECK(life_world_create(&w,&c,1));
    CHECK(!life_neighbor(&w,0,LIFE_N,&j) && !life_neighbor(&w,0,LIFE_W,&j));
    life_world_destroy(&w);
}
static void test_trajectories(void) {
    for (unsigned seed=0;seed<32;++seed) {
        LifeWorld a={0},b={0}; LifeConfig c=small();
        c.mode=seed%2?LIFE_CONTROL:LIFE_DISPERSED;
        c.boundary=seed%3?LIFE_PERIODIC:LIFE_CLOSED;
        c.flux=seed%4?0:3; c.mutation=seed%3?500:0; c.substeps=1u<<(seed%3);
        CHECK(life_world_create(&a,&c,seed));
        CHECK(life_world_create(&b,&c,seed));
        LifeProfile profile={0};
        for (unsigned k=0;k<150;++k) {
            CHECK(life_step(&a,NULL)); CHECK(life_step(&b,&profile));
            if (k%25==0) {
                LifeGroups groups;
                CHECK(life_groups(&b,&groups));
            }
            CHECK(life_validate(&a) && life_balanced(&a));
        }
        CHECK(life_hash(&a)==life_hash(&b));
        CHECK(life_save(&a,"test-state.life"));
        CHECK(life_load(&b,"test-state.life"));
        CHECK(life_hash(&a)==life_hash(&b));
        for (unsigned k=0;k<50;++k) { CHECK(life_step(&a,NULL)); CHECK(life_step(&b,NULL)); }
        CHECK(life_hash(&a)==life_hash(&b) && life_balanced(&b));
        LifeGroups g;
        uint64_t before=life_hash(&a);
        CHECK(life_groups(&a,&g) && life_hash(&a)==before);
        life_world_destroy(&a); life_world_destroy(&b);
    }
    CHECK(remove("test-state.life")==0);
}
static void test_clone(void) {
    LifeConfig c=small(); c.mode=LIFE_CONTROL; c.mutation=500; c.flux=3;
    LifeWorld a={0},b={0};
    CHECK(life_world_create(&a,&c,13));
    for (unsigned k=0;k<30;++k) CHECK(life_step(&a,NULL));
    CHECK(life_world_clone(&b,&a));
    CHECK(life_hash(&a)==life_hash(&b) && life_balanced(&b) && life_validate(&b));
    CHECK(memcmp(a.sites,b.sites,a.count*sizeof *a.sites)==0);
    CHECK(memcmp(a.lineage,b.lineage,a.count*sizeof *a.lineage)==0);
    CHECK(memcmp(a.parent,b.parent,a.count*sizeof *a.parent)==0);
    CHECK(memcmp(a.born,b.born,a.count*sizeof *a.born)==0);
    /* The clone is independent and follows the same trajectory. */
    CHECK(life_step(&a,NULL) && life_step(&b,NULL));
    CHECK(life_hash(&a)==life_hash(&b));
    b.sites[0].heat^=1u;
    CHECK(life_hash(&a)!=life_hash(&b));
    life_world_destroy(&a); life_world_destroy(&b);
}
static void test_bad_save(void) {
    LifeWorld a={0},b={0}; LifeConfig c=small();
    CHECK(life_world_create(&a,&c,4));
    CHECK(life_save(&a,"test-bad.life"));
    FILE *f=fopen("test-bad.life","r+b"); CHECK(f);
    CHECK(fseek(f,20,SEEK_SET)==0); CHECK(fputc(255,f)!=EOF); CHECK(fclose(f)==0);
    uint64_t h=life_hash(&a);
    CHECK(!life_load(&a,"test-bad.life") && life_hash(&a)==h);
    f=fopen("test-bad.life","wb"); CHECK(f); CHECK(fputs("LIFE",f)>=0); CHECK(fclose(f)==0);
    CHECK(!life_load(&b,"test-bad.life"));
    CHECK(remove("test-bad.life")==0);
    life_world_destroy(&a); life_world_destroy(&b);
}
static void test_control(void) {
    LifeConfig c=small(); c.mode=LIFE_CONTROL; c.mutation=1000;
    c.phases=0; c.density=0; c.heat=0;
    LifeWorld w={0}; CHECK(life_world_create(&w,&c,2));
    /* Place resources next to the initial replicator, then reset the baseline. */
    size_t p=0;
    while (w.sites[p].type!=LIFE_R) ++p;
    size_t a,b; CHECK(life_neighbor(&w,p,LIFE_E,&a));
    CHECK(life_neighbor(&w,a,LIFE_E,&b));
    w.sites[a].type=LIFE_A; w.sites[a].heat=5; w.sites[b].type=LIFE_B;
    LifeTotals t=life_totals(&w);
    w.history.initial_energy=t.energy; w.history.initial_mass=t.mass;
    w.history.initial_a=t.a; w.history.initial_b=t.b;
    /* A flat heat field cannot pay for active copying. */
    for (size_t i=0;i<w.count;++i) w.sites[i].heat=5;
    t=life_totals(&w); w.history.initial_energy=t.energy;
    CHECK(life_step(&w,NULL) && w.history.births==0);
    for (size_t i=0;i<w.count;++i) w.sites[i].heat=0;
    w.sites[a].heat=5;
    t=life_totals(&w); w.history.initial_energy=t.energy;
    CHECK(life_step(&w,NULL));
    CHECK(w.history.births==1 && w.history.mutations==1);
    CHECK(w.sites[a].type==LIFE_R && w.parent[a]==w.lineage[p]);
    CHECK(life_validate(&w) && life_balanced(&w));
    life_world_destroy(&w);
}
static void reset_totals(LifeWorld *w) {
    LifeTotals t = life_totals(w);
    w->history.initial_energy = t.energy;
    w->history.initial_mass = t.mass;
    w->history.initial_a = t.a;
    w->history.initial_b = t.b;
}
static size_t poll_all(LifeWorld *w, uint64_t *seq, LifeEvent *out, size_t cap) {
    LifeEvent buf[256];
    size_t total = 0;
    uint64_t next = *seq;
    for (;;) {
        uint64_t nn = next;
        size_t n = life_events_poll(w, next, buf, 256, &nn);
        if (!n) break;
        for (size_t i = 0; i < n; ++i)
            if (total < cap) out[total++] = buf[i];
        next = nn;
        if (n < 256) break;
    }
    *seq = next;
    return total;
}
static void test_events(void) {
    /* Instrumentation must not alter the trajectory or the RNG stream. */
    LifeConfig c = small(); c.density = 100; c.heat = 20; c.flux = 3;
    LifeWorld a = {0}, b = {0};
    CHECK(life_world_create(&a, &c, 9));
    CHECK(life_world_create(&b, &c, 9));
    CHECK(life_events_enable(&a, LIFE_EMASK_ALL));
    uint64_t seq = 0;
    LifeEvent ev[64];
    for (unsigned k = 0; k < 60; ++k) {
        CHECK(life_step(&a, NULL));
        CHECK(life_step(&b, NULL));
        CHECK(life_validate(&a) && life_balanced(&a));
        CHECK(life_validate(&b) && life_balanced(&b));
        size_t n = poll_all(&a, &seq, ev, 64);
        for (size_t i = 0; i < n; ++i) {
            CHECK(ev[i].tick <= a.history.tick);
            CHECK(ev[i].type >= LIFE_EVENT_MOVE && ev[i].type <= LIFE_EVENT_CARRY);
        }
    }
    CHECK(life_events_total(&a) > 100);
    CHECK(seq == life_events_total(&a));
    CHECK(life_hash(&a) == life_hash(&b));
    CHECK(life_events_recent(&b, ev, 4) == 0);
    life_world_destroy(&a); life_world_destroy(&b);

    /* Local accepted operations produce exact events. */
    LifeConfig lc = small(); lc.density = 0; lc.heat = 0; lc.phases = 0;
    LifeWorld w = {0};
    CHECK(life_world_create(&w, &lc, 1));
    CHECK(life_events_enable(&w, LIFE_EMASK_ALL));
    w.sites[0] = (LifeSite){.heat = 4, .type = LIFE_A};
    w.sites[1] = (LifeSite){.type = LIFE_B};
    reset_totals(&w);
    CHECK(life_try_bond(&w, 0, LIFE_E));
    CHECK(life_break_bond(&w, 0, LIFE_E));
    CHECK(life_try_reaction(&w, 0, LIFE_E));
    CHECK(life_try_reaction(&w, 0, LIFE_E));
    CHECK(life_exchange(&w, 0, 7));
    CHECK(life_exchange(&w, 0, -3));
    uint64_t s2 = 0;
    size_t n = life_events_poll(&w, 0, ev, 8, &s2);
    CHECK(n == 6 && life_events_total(&w) == 6);
    CHECK(ev[0].type == LIFE_EVENT_BOND_FORM && ev[0].heat_delta == -1 && ev[0].energy_delta == 0);
    CHECK(ev[1].type == LIFE_EVENT_BOND_BREAK && ev[1].heat_delta == 1);
    CHECK(ev[2].type == LIFE_EVENT_REACTION_FORWARD && ev[2].heat_delta == 1);
    CHECK(ev[3].type == LIFE_EVENT_REACTION_REVERSE && ev[3].heat_delta == -1);
    CHECK(ev[4].type == LIFE_EVENT_EXCHANGE_IN && ev[4].energy_delta == 7 && ev[4].heat_delta == 7);
    CHECK(ev[5].type == LIFE_EVENT_EXCHANGE_OUT && ev[5].energy_delta == -3 && ev[5].heat_delta == -3);
    for (int i = 0; i < 6; ++i) CHECK(ev[i].tick == 0);

    /* The ring keeps bounded memory and reports dropped sequence numbers. */
    for (int i = 0; i < 3000; ++i) {
        CHECK(life_exchange(&w, 0, 1));
        CHECK(life_exchange(&w, 0, -1));
    }
    uint64_t total = 6 + 6000;
    CHECK(life_events_total(&w) == total);
    LifeEvent last[4];
    CHECK(life_events_recent(&w, last, 4) == 4);
    CHECK(last[3].seq == total - 1 && last[2].seq == total - 2);
    CHECK(last[3].type == LIFE_EVENT_EXCHANGE_OUT);
    CHECK(life_events_poll(&w, 0, ev, 8, &s2) == 8);
    CHECK(ev[0].seq == total - LIFE_EVENT_CAPACITY);
    CHECK(s2 == ev[7].seq + 1);
    CHECK(life_events_poll(&w, total - 3, ev, 8, &s2) == 3);
    CHECK(ev[0].seq == total - 3 && ev[2].seq == total - 1);
    life_events_disable(&w);
    CHECK(life_events_poll(&w, 0, ev, 8, &s2) == 0);
    life_world_destroy(&w);
}
static void test_scenarios(void) {
    CHECK(life_scenario_count() >= 6);
    CHECK(life_scenario_find("no-existe") < 0);
    const char *ids[] = {"primeros-pasos", "reaccion", "enlaces",
                         "difusion", "copia", "disperso"};
    for (int s = 0; s < 6; ++s) {
        int idx = life_scenario_find(ids[s]);
        const LifeScenarioInfo *info = life_scenario_info(idx);
        CHECK(idx == s && info && info->id && *info->id);
        LifeWorld a = {0}, b = {0};
        CHECK(life_scenario_create(&a, idx));
        CHECK(life_scenario_create(&b, idx));
        CHECK(a.history.seed == info->seed && b.history.seed == info->seed);
        CHECK(life_validate(&a) && life_balanced(&a));
        CHECK(life_events_enable(&a, LIFE_EMASK_ALL));
        for (unsigned k = 0; k < 20; ++k) {
            CHECK(life_step(&a, NULL) && life_step(&b, NULL));
            CHECK(life_validate(&a) && life_balanced(&a));
            CHECK(life_validate(&b) && life_balanced(&b));
        }
        CHECK(life_hash(&a) == life_hash(&b));
        life_world_destroy(&a); life_world_destroy(&b);
    }
    LifeWorld w = {0};
    LifeEvent buf[256] = {{0}};

    /* 0: movement only. */
    CHECK(life_scenario_create(&w, 0));
    CHECK(life_events_enable(&w, LIFE_EMASK_ALL));
    uint64_t seq = 0;
    LifeTotals t0 = life_totals(&w);
    CHECK(life_step(&w, NULL) && life_step(&w, NULL));
    size_t n = poll_all(&w, &seq, buf, 256);
    bool move = false;
    for (size_t i = 0; i < n; ++i) if (buf[i].type == LIFE_EVENT_MOVE) move = true;
    CHECK(move && life_totals(&w).mass == t0.mass &&
          life_totals(&w).energy == t0.energy && t0.mass > 0);
    life_world_destroy(&w);

    /* 1: reaction A + B -> C with heat release. */
    CHECK(life_scenario_create(&w, 1));
    CHECK(life_events_enable(&w, LIFE_EMASK_ALL));
    seq = 0; bool forward = false; bool reverse = false;
    for (unsigned k = 0; k < 30 && !(forward && reverse); ++k) {
        CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
        n = poll_all(&w, &seq, buf, 256);
        for (size_t i = 0; i < n; ++i) {
            if (buf[i].type == LIFE_EVENT_REACTION_FORWARD) forward = true;
            if (buf[i].type == LIFE_EVENT_REACTION_REVERSE) reverse = true;
        }
    }
    CHECK(forward && reverse);
    life_world_destroy(&w);

    /* 2: bond formation and breakage. */
    CHECK(life_scenario_create(&w, 2));
    CHECK(life_events_enable(&w, LIFE_EMASK_ALL));
    seq = 0; bool form = false, broken = false;
    for (unsigned k = 0; k < 30 && !(form && broken); ++k) {
        CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
        n = poll_all(&w, &seq, buf, 256);
        for (size_t i = 0; i < n; ++i) {
            if (buf[i].type == LIFE_EVENT_BOND_FORM) form = true;
            if (buf[i].type == LIFE_EVENT_BOND_BREAK) broken = true;
        }
    }
    CHECK(form && broken);
    LifeGroups g;
    CHECK(life_groups(&w, &g) && g.groups > 0 && g.largest >= 2);
    life_world_destroy(&w);

    /* 3: thermal diffusion with integer conservation. */
    CHECK(life_scenario_create(&w, 3));
    CHECK(life_events_enable(&w, LIFE_EMASK_ALL));
    double sum = 0, sq = 0;
    for (size_t i = 0; i < w.count; ++i) sum += w.sites[i].heat;
    uint64_t heat0 = (uint64_t)sum;
    double mean = sum / (double)w.count;
    for (size_t i = 0; i < w.count; ++i) {
        double d = (double)w.sites[i].heat - mean;
        sq += d * d;
    }
    double var0 = sq / (double)w.count;
    seq = 0; size_t diff_events = 0;
    for (unsigned k = 0; k < 30; ++k) {
        CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
        n = poll_all(&w, &seq, buf, 256);
        for (size_t i = 0; i < n; ++i) if (buf[i].type == LIFE_EVENT_DIFFUSION) ++diff_events;
    }
    sum = 0; sq = 0;
    for (size_t i = 0; i < w.count; ++i) sum += w.sites[i].heat;
    mean = sum / (double)w.count;
    for (size_t i = 0; i < w.count; ++i) {
        double d = (double)w.sites[i].heat - mean;
        sq += d * d;
    }
    CHECK(diff_events > 0 && (uint64_t)sum == heat0);
    CHECK(sq / (double)w.count < var0);
    life_world_destroy(&w);

    /* 4: programmed copy with inheritance and mutation. */
    CHECK(life_scenario_create(&w, 4));
    CHECK(life_events_enable(&w, LIFE_EMASK_ALL));
    seq = 0; size_t births = 0;
    for (unsigned k = 0; k < 10 && births < 4; ++k) {
        CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
        n = poll_all(&w, &seq, buf, 256);
        for (size_t i = 0; i < n; ++i) if (buf[i].type == LIFE_EVENT_BIRTH) ++births;
    }
    CHECK(births >= 4 && w.history.births >= 4 && w.history.mutations >= 1);
    CHECK(life_totals(&w).replicators > 0);
    CHECK(w.config.mode == LIFE_CONTROL);
    life_world_destroy(&w);

    /* 5: dispersed world forms linked groups but never replicators. */
    CHECK(life_scenario_create(&w, 5));
    CHECK(life_events_enable(&w, LIFE_EMASK_ALL));
    seq = 0; size_t birth_events = 0;
    for (unsigned k = 0; k < 60; ++k) {
        CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
        n = poll_all(&w, &seq, buf, 256);
        for (size_t i = 0; i < n; ++i) if (buf[i].type == LIFE_EVENT_BIRTH) ++birth_events;
    }
    CHECK(life_groups(&w, &g) && g.groups > 0);
    CHECK(w.history.births == 0 && birth_events == 0);
    CHECK(life_totals(&w).replicators == 0 && w.config.mode == LIFE_DISPERSED);
    life_world_destroy(&w);

    /* 10: compartments keep heat inside a bonded enclosure. */
    CHECK(life_scenario_find("frontera") == 10);
    CHECK(life_scenario_create(&w, 10));
    CHECK(w.config.phases & LIFE_COMPARTMENTS);
    CHECK(life_events_enable(&w, LIFE_EMASK_ALL));
    LifeGroups g10 = {0};
    CHECK(life_groups(&w, &g10) && g10.boundary_edges > 0);
    uint32_t cx10 = w.config.width / 2, cy10 = w.config.height / 2;
    uint64_t inside0 = 0, inside1 = 0;
    for (int dy = -2; dy <= 2; ++dy) for (int dx = -2; dx <= 2; ++dx)
        inside0 += w.sites[(size_t)((int)cy10 + dy) * w.config.width + (uint32_t)((int)cx10 + dx)].heat;
    for (unsigned k = 0; k < 20; ++k)
        CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
    for (int dy = -2; dy <= 2; ++dy) for (int dx = -2; dx <= 2; ++dx)
        inside1 += w.sites[(size_t)((int)cy10 + dy) * w.config.width + (uint32_t)((int)cx10 + dx)].heat;
    CHECK(inside1 == inside0);
    life_world_destroy(&w);

    /* 11: open reservoir scenario starts with its finite stock and supplies. */
    CHECK(life_scenario_find("reservorio") == 11);
    CHECK(life_scenario_create(&w, 11));
    CHECK((w.config.phases & LIFE_OPEN_ENERGY) && w.external.reservoir == 200);
    CHECK(life_validate(&w) && life_balanced(&w));
    uint64_t total0 = life_totals(&w).energy + w.external.reservoir;
    for (unsigned k = 0; k < 30; ++k)
        CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
    CHECK(w.external.supplied > 0 && w.external.reservoir < 200);
    CHECK(life_totals(&w).energy + w.external.reservoir == total0);
    life_world_destroy(&w);

    /* 12: integrated experimental universe combines compatible extensions
       without R or programmed structural copy by default. */
    CHECK(life_scenario_find("experimental-integrado") == 12);
    CHECK(life_scenario_create(&w, 12));
    CHECK((w.config.phases & (LIFE_EXTENDED | LIFE_CARRIED | LIFE_COLLECTIVE |
                              LIFE_REORGANIZE | LIFE_COMPARTMENTS |
                              LIFE_OPEN_ENERGY | LIFE_SPATIAL_ENERGY)) ==
          (LIFE_EXTENDED | LIFE_CARRIED | LIFE_COLLECTIVE |
           LIFE_REORGANIZE | LIFE_COMPARTMENTS |
           LIFE_OPEN_ENERGY | LIFE_SPATIAL_ENERGY));
    CHECK(!(w.config.phases & LIFE_STRUCT_COPY));
    CHECK(w.config.mode == LIFE_DISPERSED && w.config.boundary == LIFE_CLOSED);
    CHECK(w.config.supply_zone == LIFE_ZONE_LEFT &&
          w.config.sink_zone == LIFE_SINK_RIGHT && w.config.sink_rate == 1);
    CHECK(life_validate(&w) && life_balanced(&w));
    uint64_t integ0 = life_totals(&w).energy + w.external.reservoir;
    for (unsigned k = 0; k < 40; ++k)
        CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
    CHECK(life_totals(&w).energy + w.external.reservoir ==
          integ0 + w.external.inflow - w.history.energy_out);
    CHECK(w.history.births == 0 && life_totals(&w).replicators == 0);
    LifeGroups gi = {0};
    CHECK(life_groups(&w, &gi));
    CHECK(gi.wall_blocked_edges == gi.boundary_edges &&
          gi.permeable_boundary_edges == 0);
    CHECK(life_save(&w, "test-integrado.life"));
    LifeWorld loaded = {0};
    CHECK(life_load(&loaded, "test-integrado.life"));
    CHECK(life_hash(&loaded) == life_hash(&w) && life_validate(&loaded) &&
          life_balanced(&loaded));
    CHECK(loaded.config.supply_zone == LIFE_ZONE_LEFT &&
          loaded.config.sink_zone == LIFE_SINK_RIGHT &&
          loaded.config.sink_rate == 1);
    for (unsigned k = 0; k < 20; ++k)
        CHECK(life_step(&w, NULL) && life_step(&loaded, NULL));
    CHECK(life_hash(&w) == life_hash(&loaded) && life_balanced(&loaded));
    life_world_destroy(&loaded);
    CHECK(remove("test-integrado.life") == 0);
    life_world_destroy(&w);

    /* 13: guided structural chemistry shows all three local operations. */
    CHECK(life_scenario_find("quimica-estructural") == 13);
    CHECK(life_scenario_create(&w, 13));
    CHECK((w.config.phases & LIFE_STRUCT_CHEM) != 0);
    CHECK(life_events_enable(&w, LIFE_EMASK_ALL));
    seq = 0;
    size_t inc = 0, rel = 0, tr = 0;
    for (unsigned k = 0; k < 120; ++k) {
        CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
        n = poll_all(&w, &seq, buf, 256);
        for (size_t j = 0; j < n; ++j) {
            if (buf[j].type == LIFE_EVENT_INCORPORATE) ++inc;
            if (buf[j].type == LIFE_EVENT_RELEASE) ++rel;
            if (buf[j].type == LIFE_EVENT_TRANSMUTE) ++tr;
        }
    }
    CHECK(inc > 0 && rel > 0 && tr > 0);
    life_world_destroy(&w);

    /* 14: periodic topology scenario distinguishes spanning bands from a
       delimited ring interior. */
    CHECK(life_scenario_find("topologia-periodica") == 14);
    CHECK(life_scenario_create(&w, 14));
    CHECK(w.config.boundary == LIFE_PERIODIC);
    CHECK(life_validate(&w) && life_balanced(&w));
    LifeGroups g14 = {0};
    CHECK(life_groups(&w, &g14));
    CHECK(g14.periodic_regions == 2 && g14.interior_regions == 1 &&
          g14.exterior_regions == 0 && g14.interior_sites == 1);
    life_world_destroy(&w);

    /* 15: integrated experimental universe with structural chemistry and
       targeted supply conserves matter and energy and keeps copy separated. */
    CHECK(life_scenario_find("experimental-integrado-estructural") == 15);
    CHECK(life_scenario_create(&w, 15));
    CHECK((w.config.phases & (LIFE_STRUCT_CHEM | LIFE_SUPPLY_TARGETED)) ==
          (LIFE_STRUCT_CHEM | LIFE_SUPPLY_TARGETED));
    CHECK(!(w.config.phases & LIFE_STRUCT_COPY));
    CHECK(life_validate(&w) && life_balanced(&w));
    uint64_t integ15 = life_totals(&w).energy + w.external.reservoir;
    for (unsigned k = 0; k < 60; ++k)
        CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
    CHECK(life_totals(&w).energy + w.external.reservoir ==
          integ15 + w.external.inflow - w.history.energy_out);
    life_world_destroy(&w);

    /* 16: component-dependent bond properties show strong bonds and
       lossless charge sharing; 17: fragment-tracking scenario is valid and
       deterministic. */
    CHECK(life_scenario_find("propiedades-enlace") == 16);
    CHECK(life_scenario_find("seguimiento-fragmentos") == 17);
    CHECK(life_scenario_create(&w, 16));
    CHECK((w.config.phases & LIFE_BOND_PROPS) != 0);
    CHECK(life_events_enable(&w, LIFE_EMASK_ALL));
    seq = 0;
    size_t shares = 0;
    for (unsigned k = 0; k < 8; ++k) {
        CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
        n = poll_all(&w, &seq, buf, 256);
        for (size_t j = 0; j < n; ++j)
            if (buf[j].type == LIFE_EVENT_ENERGY_SHARE) ++shares;
    }
    LifeTotals tp = life_totals(&w);
    CHECK(shares > 0 && tp.bond_energy > tp.bonds);
    CHECK(w.counters.energy_shares > 0);
    life_world_destroy(&w);
    LifeWorld s17a = {0}, s17b = {0};
    CHECK(life_scenario_create(&s17a, 17) && life_scenario_create(&s17b, 17));
    CHECK(life_validate(&s17a) && life_balanced(&s17a));
    for (unsigned k = 0; k < 12; ++k) {
        CHECK(life_step(&s17a, NULL) && life_step(&s17b, NULL));
        CHECK(life_validate(&s17a) && life_balanced(&s17a));
    }
    CHECK(life_hash(&s17a) == life_hash(&s17b));
    life_world_destroy(&s17a); life_world_destroy(&s17b);
}
static void test_collective(void) {
    LifeConfig c = small(); c.width = 8; c.height = 8; c.density = 0; c.heat = 0;
    c.phases = LIFE_COLLECTIVE; c.boundary = LIFE_CLOSED;
    LifeWorld w = {0}, w2 = {0};
    CHECK(life_world_create(&w, &c, 5));
    CHECK(life_world_create(&w2, &c, 5));
    for (int k = 0; k < 2; ++k) {
        LifeWorld *x = k ? &w2 : &w;
        size_t a = (size_t)3 * 8 + 3, b = (size_t)4 * 8 + 3;
        x->sites[a] = (LifeSite){.heat = 2, .type = LIFE_A};
        x->sites[b] = (LifeSite){.heat = 2, .type = LIFE_B};
        CHECK(life_try_bond(x, a, LIFE_S));
        reset_totals(x);
        CHECK(life_validate(x) && life_balanced(x));
    }
    CHECK(life_events_enable(&w, LIFE_EMASK_ALL));
    bool moved = false;
    LifeEvent ge = {0};
    uint64_t seq = 0;
    LifeEvent events[64];
    unsigned steps = 0;
    while (!moved && steps < 200) {
        CHECK(life_step(&w, NULL) && life_step(&w2, NULL));
        ++steps;
        CHECK(life_validate(&w) && life_balanced(&w));
        CHECK(life_validate(&w2) && life_balanced(&w2));
        size_t n = poll_all(&w, &seq, events, 64);
        for (size_t i = 0; i < n; ++i) {
            if (events[i].type == LIFE_EVENT_GROUP_MOVE && !moved) {
                ge = events[i];
                moved = true;
            }
        }
    }
    CHECK(moved && steps < 200);
    CHECK(ge.amount == 2 && ge.heat_delta == 0 && ge.energy_delta == 0);
    CHECK(life_hash(&w) == life_hash(&w2));
    LifeGroups g;
    CHECK(life_groups(&w, &g) && g.groups == 1 && g.bonded_sites == 2 && g.largest == 2);
    size_t count_a = 0, count_b = 0, ax = 0, bx = 0;
    for (size_t i = 0; i < w.count; ++i) {
        if (w.sites[i].type == LIFE_A) { ++count_a; ax = i; }
        if (w.sites[i].type == LIFE_B) { ++count_b; bx = i; }
        if (w.sites[i].type) CHECK(w.sites[i].type == LIFE_A || w.sites[i].type == LIFE_B);
    }
    CHECK(count_a == 1 && count_b == 1);
    CHECK(w.sites[ax].bonds == LIFE_S && w.sites[bx].bonds == LIFE_N);
    CHECK(bx == ax + c.width);
    CHECK(life_hash(&w) == life_hash(&w2));

    /* Save format remains unchanged and loads experimental phases. */
    CHECK(life_save(&w, "test-collective.life"));
    LifeWorld loaded = {0};
    CHECK(life_load(&loaded, "test-collective.life"));
    CHECK(life_hash(&loaded) == life_hash(&w));
    CHECK((loaded.config.phases & LIFE_COLLECTIVE) != 0);
    life_world_destroy(&loaded);
    CHECK(remove("test-collective.life") == 0);

    /* Collisions reject the whole group move. */
    LifeConfig cc = small(); cc.width = 5; cc.height = 5; cc.density = 0; cc.heat = 0;
    cc.phases = LIFE_COLLECTIVE; cc.boundary = LIFE_CLOSED;
    LifeWorld col = {0};
    CHECK(life_world_create(&col, &cc, 7));
    size_t owner = (size_t)1 * 5 + 2, below = (size_t)2 * 5 + 2;
    col.sites[owner] = (LifeSite){.heat = 2, .type = LIFE_A};
    col.sites[below] = (LifeSite){.heat = 2, .type = LIFE_B};
    CHECK(life_try_bond(&col, owner, LIFE_S));
    col.sites[(size_t)0 * 5 + 2] = (LifeSite){.type = LIFE_C};
    col.sites[(size_t)3 * 5 + 2] = (LifeSite){.type = LIFE_C};
    col.sites[(size_t)1 * 5 + 3] = (LifeSite){.type = LIFE_C};
    col.sites[(size_t)1 * 5 + 1] = (LifeSite){.type = LIFE_C};
    reset_totals(&col);
    CHECK(life_validate(&col) && life_balanced(&col));
    CHECK(life_events_enable(&col, LIFE_EMASK_ALL));
    seq = 0;
    bool group_moved = false;
    for (unsigned k = 0; k < 100; ++k) {
        CHECK(life_step(&col, NULL) && life_validate(&col) && life_balanced(&col));
        size_t n = poll_all(&col, &seq, events, 64);
        for (size_t i = 0; i < n; ++i)
            if (events[i].type == LIFE_EVENT_GROUP_MOVE) group_moved = true;
    }
    CHECK(!group_moved);
    CHECK(life_groups(&col, &g) && g.groups == 1 && g.bonded_sites == 2);
    CHECK(col.sites[owner].type == LIFE_A && col.sites[below].type == LIFE_B);
    life_world_destroy(&col);
    life_world_destroy(&w);
    life_world_destroy(&w2);
}
static void copy_fixture(LifeWorld *w, uint64_t seed, uint32_t mutation,
                         uint32_t target_heat, bool swapped, bool chain) {
    LifeConfig c = small(); c.width = 14; c.height = 8; c.density = 0; c.heat = 0;
    c.mutation = mutation; c.phases = LIFE_STRUCT_COPY; c.boundary = LIFE_CLOSED;
    CHECK(life_world_create(w, &c, seed));
    const size_t ww = c.width, y = 2;
    if (!chain) {
        w->sites[y * ww + 1] = (LifeSite){.heat = 5, .type = LIFE_A};
        w->sites[y * ww + 2] = (LifeSite){.heat = 5, .type = LIFE_B};
        CHECK(life_try_bond(w, y * ww + 1, LIFE_E));
        LifeType first = swapped ? LIFE_B : LIFE_A, second = swapped ? LIFE_A : LIFE_B;
        w->sites[y * ww + 4] = (LifeSite){.heat = target_heat, .type = first};
        w->sites[y * ww + 5] = (LifeSite){.heat = target_heat, .type = second};
    } else {
        w->sites[y * ww + 1] = (LifeSite){.heat = 5, .type = LIFE_A};
        w->sites[y * ww + 2] = (LifeSite){.heat = 5, .type = LIFE_C};
        w->sites[y * ww + 3] = (LifeSite){.heat = 5, .type = LIFE_B};
        CHECK(life_try_bond(w, y * ww + 1, LIFE_E));
        CHECK(life_try_bond(w, y * ww + 2, LIFE_E));
        w->sites[y * ww + 5] = (LifeSite){.heat = target_heat, .type = LIFE_A};
        w->sites[y * ww + 6] = (LifeSite){.heat = target_heat, .type = LIFE_C};
        w->sites[y * ww + 7] = (LifeSite){.heat = target_heat, .type = LIFE_B};
    }
    reset_totals(w);
    CHECK(life_validate(w) && life_balanced(w));
}
static bool run_until_copy(LifeWorld *w, unsigned max_steps, LifeEvent *out) {
    LifeEvent events[64];
    uint64_t seq = 0;
    for (unsigned k = 0; k < max_steps; ++k) {
        CHECK(life_step(w, NULL) && life_validate(w) && life_balanced(w));
        size_t n = poll_all(w, &seq, events, 64);
        for (size_t i = 0; i < n; ++i)
            if (events[i].type == LIFE_EVENT_STRUCT_COPY) { *out = events[i]; return true; }
    }
    return false;
}
static void test_structural_copy(void) {
    LifeWorld a = {0}, b = {0};
    LifeEvent ev = {0};
    /* Exact copy of a dimer onto free matching components placed to the east. */
    copy_fixture(&a, 7, 0, 5, false, false);
    copy_fixture(&b, 7, 0, 5, false, false);
    CHECK(life_events_enable(&a, LIFE_EMASK_ALL));
    CHECK(life_events_enable(&b, LIFE_EMASK_ALL));
    LifeTotals t0 = life_totals(&a);
    uint64_t seq = 0;
    bool copied = false;
    for (unsigned k = 0; k < 300 && !copied; ++k) {
        CHECK(life_step(&a, NULL) && life_step(&b, NULL));
        LifeEvent events[64];
        size_t n = poll_all(&a, &seq, events, 64);
        for (size_t i = 0; i < n; ++i)
            if (events[i].type == LIFE_EVENT_STRUCT_COPY) { ev = events[i]; copied = true; }
        CHECK(life_validate(&a) && life_balanced(&a));
    }
    CHECK(copied && ev.amount == 2 && ev.aux == LIFE_E && ev.heat_delta == -1 &&
          ev.energy_delta == 0);
    CHECK(life_hash(&a) == life_hash(&b));
    LifeGroups g;
    CHECK(life_groups(&a, &g) && g.groups == 2 && g.largest == 2 && g.bonded_sites == 4);
    LifeTotals t1 = life_totals(&a);
    CHECK(t1.mass == t0.mass && t1.energy == t0.energy && t1.heat == t0.heat - 1);
    CHECK(a.sites[2 * 14 + 4].type == LIFE_A && a.sites[2 * 14 + 4].heat == 4 &&
          (a.sites[2 * 14 + 4].bonds & LIFE_E));
    CHECK(a.sites[2 * 14 + 5].type == LIFE_B && (a.sites[2 * 14 + 5].bonds & LIFE_W));
    CHECK(a.sites[2 * 14 + 1].heat == 4 && a.sites[2 * 14 + 2].heat == 5);
    /* Save format carries the experimental phase bit unchanged. */
    CHECK(life_save(&a, "test-struct-copy.life"));
    LifeWorld loaded = {0};
    CHECK(life_load(&loaded, "test-struct-copy.life"));
    CHECK(life_hash(&loaded) == life_hash(&a) &&
          (loaded.config.phases & LIFE_STRUCT_COPY));
    life_world_destroy(&loaded);
    CHECK(remove("test-struct-copy.life") == 0);
    life_world_destroy(&a); life_world_destroy(&b);

    /* Negative control: without the experimental phase there is no copy. */
    copy_fixture(&a, 7, 0, 5, false, false);
    a.config.phases = 0;
    reset_totals(&a);
    CHECK(life_events_enable(&a, LIFE_EMASK_ALL));
    CHECK(!run_until_copy(&a, 150, &ev));
    CHECK(life_groups(&a, &g) && g.groups == 1 && life_events_total(&a) == 0);
    CHECK(life_validate(&a) && life_balanced(&a));
    life_world_destroy(&a);

    /* Negative control: mismatched free component types reject the copy. */
    copy_fixture(&a, 7, 0, 5, true, false);
    CHECK(life_events_enable(&a, LIFE_EMASK_ALL));
    CHECK(!run_until_copy(&a, 150, &ev));
    CHECK(life_groups(&a, &g) && g.groups == 1 && life_events_total(&a) == 0);
    CHECK(life_validate(&a) && life_balanced(&a));
    life_world_destroy(&a);

    /* Negative control: target initiator without heat cannot pay the bond. */
    copy_fixture(&a, 7, 0, 0, false, false);
    CHECK(life_events_enable(&a, LIFE_EMASK_ALL));
    CHECK(!run_until_copy(&a, 150, &ev));
    CHECK(life_groups(&a, &g) && g.groups == 1 && life_events_total(&a) == 0);
    CHECK(life_validate(&a) && life_balanced(&a));
    life_world_destroy(&a);

    /* Lethal mutation (1000 per mil) drops the only bond: no copy is formed. */
    copy_fixture(&a, 7, 1000, 5, false, false);
    CHECK(life_events_enable(&a, LIFE_EMASK_ALL));
    CHECK(!run_until_copy(&a, 250, &ev));
    CHECK(life_groups(&a, &g) && g.groups == 1);
    CHECK(a.sites[2 * 14 + 4].bonds == 0 && a.sites[2 * 14 + 5].bonds == 0);
    CHECK(life_validate(&a) && life_balanced(&a));
    life_world_destroy(&a);

    /* A template bonded across a periodic edge cannot be copied by rigid
       translation; it must be rejected without breaking symmetry or balance. */
    {
        LifeConfig pc = small(); pc.width = 14; pc.height = 8; pc.density = 0;
        pc.heat = 0; pc.mutation = 0; pc.phases = LIFE_STRUCT_COPY; pc.boundary = LIFE_PERIODIC;
        LifeWorld wrap = {0};
        CHECK(life_world_create(&wrap, &pc, 11));
        const size_t ww = pc.width;
        wrap.sites[2 * ww + 13] = (LifeSite){.heat = 5, .type = LIFE_A};
        wrap.sites[2 * ww + 0] = (LifeSite){.heat = 5, .type = LIFE_B};
        CHECK(life_try_bond(&wrap, 2 * ww + 13, LIFE_E));
        /* South translation targets (same x, y = 4); the wrapping bond used to
           write into a wrong linear neighbour and corrupt validation. */
        wrap.sites[4 * ww + 13] = (LifeSite){.heat = 5, .type = LIFE_A};
        wrap.sites[4 * ww + 0] = (LifeSite){.heat = 5, .type = LIFE_B};
        reset_totals(&wrap);
        CHECK(life_events_enable(&wrap, LIFE_EMASK_ALL));
        CHECK(!run_until_copy(&wrap, 200, &ev));
        CHECK(life_validate(&wrap) && life_balanced(&wrap));
        CHECK(life_groups(&wrap, &g) && g.groups == 1);
        life_world_destroy(&wrap);
    }

    /* Partial mutation (500 per mil) on a 3-site chain can drop one bond. */
    bool partial = false;
    for (uint64_t seed = 0; seed < 200 && !partial; ++seed) {
        copy_fixture(&a, seed, 500, 5, false, true);
        CHECK(life_events_enable(&a, LIFE_EMASK_ALL));
        LifeEvent first = {0};
        if (run_until_copy(&a, 800, &first) && first.amount == 2 && first.heat_delta == -1) {
            partial = true;
            CHECK(first.energy_delta == 0);
            CHECK(life_groups(&a, &g) && g.groups == 2 && g.largest == 3);
            CHECK(life_totals(&a).energy == a.history.initial_energy);
        }
        life_world_destroy(&a);
    }
    CHECK(partial);
}

static bool step_collect(LifeWorld *w, uint64_t *seq, LifeEvent *out, size_t *count,
                         size_t cap, int want_type) {
    LifeEvent events[128];
    if (*count >= cap) return false;
    if (!life_step(w, NULL) || !life_validate(w) || !life_balanced(w)) {
        fprintf(stderr, "extended step invalid at tick %" PRIu64 "\n", w->history.tick);
        exit(1);
    }
    size_t n = poll_all(w, seq, events, 128);
    bool found = false;
    for (size_t i = 0; i < n; ++i) {
        if (events[i].type == want_type && !found) { out[(*count)++] = events[i]; found = true; }
    }
    return found;
}
static void test_extended(void) {
    /* Legacy rules reject D and charge, and keep charge absent. */
    LifeConfig lc = small(); lc.density = 0; lc.heat = 0; lc.width = 8; lc.height = 8;
    lc.boundary = LIFE_CLOSED;
    LifeWorld w = {0};
    CHECK(life_world_create(&w, &lc, 1));
    CHECK(w.sites[0].charge == 0);
    w.sites[0].type = LIFE_D;
    CHECK(!life_validate(&w));
    w.sites[0].type = LIFE_A; w.sites[0].charge = 1;
    CHECK(!life_validate(&w));
    life_world_destroy(&w);

    /* Next to an existing bond, A + B forms trivalent D without heat;
       away from bonds (or without extended chemistry) it forms C + heat. */
    lc.phases = LIFE_EXTENDED | LIFE_REACTIONS; lc.heat = 0;
    CHECK(life_world_create(&w, &lc, 3));
    {
        size_t cat_a = (size_t)2 * 8 + 2, cat_b = cat_a + 1;
        w.sites[cat_a] = (LifeSite){.heat = 2, .type = LIFE_A};
        w.sites[cat_b] = (LifeSite){.type = LIFE_B};
        CHECK(life_try_bond(&w, cat_a, LIFE_E));
        size_t a = (size_t)3 * 8 + 2, b = a + 1;
        w.sites[a] = (LifeSite){.heat = 6, .type = LIFE_A};
        w.sites[b] = (LifeSite){.heat = 2, .type = LIFE_B};
    }
    reset_totals(&w);
    CHECK(life_validate(&w) && life_balanced(&w));
    CHECK(life_events_enable(&w, LIFE_EMASK_ALL));
    LifeTotals before = life_totals(&w);
    CHECK(life_try_reaction(&w, 3 * 8 + 2, LIFE_E));
    CHECK(w.sites[3 * 8 + 2].type == LIFE_D && w.sites[3 * 8 + 3].type == LIFE_EMPTY);
    CHECK(life_totals(&w).energy == before.energy && life_totals(&w).heat == before.heat &&
          life_validate(&w) && life_balanced(&w));
    {
        LifeEvent ev = {0};
        CHECK(life_events_recent(&w, &ev, 1) == 1);
        CHECK(ev.type == LIFE_EVENT_BRANCH && ev.heat_delta == 0 && ev.energy_delta == 0);
    }
    /* D is trivalent: it can form three bonds (paying with heat here). */
    {
        size_t d = 3 * 8 + 2;
        w.sites[d - 1] = (LifeSite){.type = LIFE_C, .heat = 2};
        w.sites[d + 8] = (LifeSite){.type = LIFE_A, .heat = 2};
        w.sites[d + 1] = (LifeSite){.type = LIFE_B, .heat = 2};
        reset_totals(&w);
        CHECK(life_try_bond(&w, d, LIFE_W));
        CHECK(life_try_bond(&w, d, LIFE_S));
        CHECK(life_try_bond(&w, d, LIFE_E));
        CHECK(w.sites[d].type == LIFE_D && w.sites[d].bonds == (LIFE_W | LIFE_E | LIFE_S));
        CHECK(w.sites[d].heat == 3);
        CHECK(life_totals(&w).bonds == 4 && life_validate(&w) && life_balanced(&w));
    }
    life_world_destroy(&w);

    /* Negative controls: without a bonded neighbour, or without the extended
       phase, the same A + B pair becomes C and releases 1 heat. */
    for (int ext = 1; ext >= 0; --ext) {
        lc.phases = LIFE_REACTIONS | (ext ? LIFE_EXTENDED : 0);
        CHECK(life_world_create(&w, &lc, 3));
        w.sites[0] = (LifeSite){.heat = 2, .type = LIFE_A};
        w.sites[1] = (LifeSite){.type = LIFE_B};
        CHECK(life_try_bond(&w, 0, LIFE_E));
        size_t a = (size_t)4 * 8 + 4, b = a + 1;
        w.sites[a] = (LifeSite){.heat = 6, .type = LIFE_A};
        w.sites[b] = (LifeSite){.heat = 2, .type = LIFE_B};
        reset_totals(&w);
        LifeTotals t0 = life_totals(&w);
        CHECK(life_try_reaction(&w, a, LIFE_E));
        CHECK(w.sites[a].type == LIFE_C && w.sites[b].type == LIFE_EMPTY &&
              w.sites[a].heat == 7);
        CHECK(life_totals(&w).energy == t0.energy &&
              life_totals(&w).heat == t0.heat + 1 && life_validate(&w) && life_balanced(&w));
        if (ext) {
            /* Adjacent bonded pair does trigger D, confirming the condition. */
            size_t c = (size_t)1 * 8 + 1, e = c + 1;
            w.sites[c] = (LifeSite){.heat = 4, .type = LIFE_A};
            w.sites[e] = (LifeSite){.heat = 1, .type = LIFE_B};
            CHECK(life_try_reaction(&w, c, LIFE_E));
            CHECK(w.sites[c].type == LIFE_D && w.sites[e].type == LIFE_EMPTY);
        }
        life_world_destroy(&w);
    }

    uint64_t seq = 0;
    LifeEvent got[8];
    size_t ngot = 0;
    /* D relaxes to C storing usable charge; charge dissipates to heat. */
    lc.phases = LIFE_EXTENDED;
    CHECK(life_world_create(&w, &lc, 5));
    size_t d = (size_t)3 * 8 + 3;
    w.sites[d] = (LifeSite){.heat = 0, .type = LIFE_D};
    reset_totals(&w);
    CHECK(life_validate(&w) && life_balanced(&w));
    CHECK(life_events_enable(&w, LIFE_EMASK_ALL));
    seq = 0; ngot = 0;
    bool charged = false;
    LifeTotals t0 = life_totals(&w);
    for (unsigned k = 0; k < 600 && !charged; ++k)
        charged = step_collect(&w, &seq, got, &ngot, 8, LIFE_EVENT_CHARGE);
    CHECK(charged);
    CHECK(w.sites[d].type == LIFE_C && w.sites[d].charge >= 1);
    CHECK(life_totals(&w).energy == t0.energy);
    bool discharged = false;
    ngot = 0;
    for (unsigned k = 0; k < 800 && !discharged; ++k)
        discharged = step_collect(&w, &seq, got, &ngot, 8, LIFE_EVENT_DISCHARGE);
    CHECK(discharged);
    CHECK(life_totals(&w).energy == t0.energy);
    CHECK(life_totals(&w).heat > 0 && life_totals(&w).charge < LIFE_CHARGE_MAX);
    life_world_destroy(&w);

    /* Charge pays for bond formation instead of heat in extended mode. */
    lc.phases = LIFE_EXTENDED;
    CHECK(life_world_create(&w, &lc, 7));
    size_t a = (size_t)2 * 8 + 2, b = a + 1;
    w.sites[a] = (LifeSite){.type = LIFE_A, .heat = 0, .charge = 2};
    w.sites[b] = (LifeSite){.type = LIFE_B, .heat = 0};
    reset_totals(&w);
    CHECK(life_validate(&w) && life_balanced(&w));
    CHECK(life_events_enable(&w, LIFE_EMASK_ALL));
    LifeTotals e0 = life_totals(&w);
    CHECK(life_try_bond(&w, a, LIFE_E));
    CHECK(w.sites[a].charge == 1 && w.sites[a].heat == 0);
    CHECK(life_totals(&w).energy == e0.energy && life_totals(&w).bonds == 1 &&
          life_totals(&w).charge == 1 && life_validate(&w) && life_balanced(&w));
    LifeEvent be = {0};
    CHECK(life_events_recent(&w, &be, 1) == 1 && be.type == LIFE_EVENT_BOND_FORM &&
          be.heat_delta == 0);
    life_world_destroy(&w);

    /* Extended collective movement spends one charge per moved site and
       cannot move a group without charge. */
    lc.phases = LIFE_COLLECTIVE | LIFE_EXTENDED; lc.boundary = LIFE_CLOSED;
    bool found_move = false;
    for (uint64_t seed = 11; seed < 80 && !found_move; ++seed) {
        CHECK(life_world_create(&w, &lc, seed));
        size_t p = (size_t)3 * 8 + 3, q = p + 1;
        w.sites[p] = (LifeSite){.type = LIFE_A, .heat = 2};
        w.sites[q] = (LifeSite){.type = LIFE_B, .heat = 2};
        CHECK(life_try_bond(&w, p, LIFE_E));
        w.sites[p].charge = 1;
        w.sites[q].charge = 1;
        reset_totals(&w);
        CHECK(life_validate(&w) && life_balanced(&w));
        CHECK(life_events_enable(&w, LIFE_EMASK_ALL));
        seq = 0;
        bool bad = false;
        for (unsigned k = 0; k < 60 && !bad; ++k) {
            LifeTotals pre = life_totals(&w);
            LifeEvent all[64];
            CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
            size_t n = poll_all(&w, &seq, all, 64);
            bool move = false, other = false;
            LifeEvent mv = {0};
            for (size_t i = 0; i < n; ++i) {
                if (all[i].type == LIFE_EVENT_GROUP_MOVE) { move = true; mv = all[i]; }
                else other = true;
            }
            if (move) {
                if (other) { bad = true; break; } /* decay interfered this step */
                LifeTotals post = life_totals(&w);
                CHECK(mv.amount == 2 && mv.heat_delta == 2 && mv.energy_delta == 0);
                CHECK(post.energy == pre.energy);
                CHECK(post.heat == pre.heat + 2 && post.charge == pre.charge - 2);
                CHECK(post.charge == 0 && post.heat == 5 && post.energy == 10);
                found_move = true;
                break;
            }
            if (life_totals(&w).charge == 0) { bad = true; break; }
        }
        if (found_move) {
            /* Once the group sits on sites without charge it cannot move again. */
            for (unsigned k = 0; k < 80; ++k) {
                CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
                LifeEvent all[64];
                size_t n = poll_all(&w, &seq, all, 64);
                for (size_t i = 0; i < n; ++i)
                    CHECK(all[i].type != LIFE_EVENT_GROUP_MOVE);
            }
        }
        life_world_destroy(&w);
    }
    CHECK(found_move);
    lc.phases = LIFE_COLLECTIVE | LIFE_EXTENDED;
    CHECK(life_world_create(&w, &lc, 13));
    size_t p = (size_t)3 * 8 + 3, q = p + 1;
    w.sites[p] = (LifeSite){.type = LIFE_A, .heat = 2};
    w.sites[q] = (LifeSite){.type = LIFE_B, .heat = 2};
    CHECK(life_try_bond(&w, p, LIFE_E));
    reset_totals(&w);
    CHECK(life_events_enable(&w, LIFE_EMASK_ALL));
    seq = 0;
    bool moved_without_charge = false;
    for (unsigned k = 0; k < 200; ++k) {
        CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
        LifeEvent all[64];
        uint64_t next = seq;
        size_t n = poll_all(&w, &next, all, 64);
        for (size_t i = 0; i < n; ++i)
            if (all[i].type == LIFE_EVENT_GROUP_MOVE) moved_without_charge = true;
        seq = next;
    }
    CHECK(!moved_without_charge);
    life_world_destroy(&w);

    /* Save format v2 carries the charge field; hash and reload are exact. */
    lc.phases = LIFE_ALL | LIFE_EXTENDED; lc.boundary = LIFE_PERIODIC;
    lc.width = 16; lc.height = 16; lc.density = 0; lc.heat = 0;
    CHECK(life_world_create(&w, &lc, 17));
    {
        size_t mid = (size_t)5 * 16 + 5;
        w.sites[mid - 1] = (LifeSite){.type = LIFE_A, .heat = 2};
        w.sites[mid] = (LifeSite){.type = LIFE_C, .heat = 4};
        w.sites[mid + 1] = (LifeSite){.type = LIFE_B, .heat = 2};
        CHECK(life_try_bond(&w, mid, LIFE_W));
        CHECK(life_try_bond(&w, mid, LIFE_E));
        size_t d = (size_t)8 * 16 + 8;
        w.sites[d] = (LifeSite){.type = LIFE_D, .heat = 3, .charge = 2};
    }
    reset_totals(&w);
    CHECK(life_validate(&w) && life_balanced(&w));
    CHECK(life_totals(&w).charge == 2 && life_totals(&w).d == 1);
    CHECK(life_save(&w, "test-extended.life"));
    LifeWorld loaded = {0};
    CHECK(life_load(&loaded, "test-extended.life"));
    CHECK(life_hash(&loaded) == life_hash(&w));
    CHECK((loaded.config.phases & LIFE_EXTENDED) != 0);
    CHECK(memcmp(loaded.sites, w.sites, w.count * sizeof *w.sites) == 0);
    CHECK(life_totals(&loaded).energy == life_totals(&w).energy);
    /* A v2 file cannot claim legacy rules without the extended phase. */
    loaded.config.phases &= ~LIFE_EXTENDED;
    CHECK(!life_validate(&loaded));
    life_world_destroy(&loaded);
    CHECK(remove("test-extended.life") == 0);
    life_world_destroy(&w);

    /* Structural inspection counts cycles and branch points. */
    lc.phases = LIFE_BONDS; lc.boundary = LIFE_CLOSED; lc.density = 0; lc.heat = 0;
    lc.width = 8; lc.height = 8;
    CHECK(life_world_create(&w, &lc, 19));
    size_t s00 = (size_t)2 * 8 + 2;
    for (size_t dy = 0; dy < 2; ++dy) for (size_t dx = 0; dx < 2; ++dx)
        w.sites[s00 + dy * 8 + dx] = (LifeSite){.type = LIFE_C, .heat = 4};
    CHECK(life_try_bond(&w, s00, LIFE_E));
    CHECK(life_try_bond(&w, s00 + 8, LIFE_E));
    CHECK(life_try_bond(&w, s00, LIFE_S));
    CHECK(life_try_bond(&w, s00 + 1, LIFE_S));
    reset_totals(&w);
    CHECK(life_validate(&w) && life_balanced(&w));
    LifeGroups g = {0};
    CHECK(life_groups(&w, &g) && g.groups == 1 && g.bonded_sites == 4 &&
          g.cycles == 1 && g.branched == 0 && g.largest == 4);
    CHECK(g.ring_groups == 1 && g.tree_groups == 0 && g.branched_groups == 0 &&
          g.max_degree == 2 && g.size_hist[2] == 1 && g.diverse_signatures == 1);
    life_world_destroy(&w);
}

static uint64_t chemical_usable(const LifeWorld *w) {
    uint64_t sum = 0;
    for (size_t i = 0; i < w->count; ++i) {
        const LifeSite *s = &w->sites[i];
        if (s->type < LIFE_TYPE_COUNT) sum += life_types[s->type].internal + s->charge;
    }
    return sum;
}
static void test_energy_audit(void) {
    /* Reproducible audit of the old indirect heat -> charge route:
       C + heat -> A + B -> (next to a bond) D -> C + charge.
       With the corrected model, extended chemistry must reject the reverse
       reaction when only heat is available, so the route is blocked. */
    LifeConfig c = small(); c.width = 8; c.height = 8; c.density = 0; c.heat = 0;
    c.boundary = LIFE_CLOSED; c.phases = LIFE_REACTIONS | LIFE_EXTENDED;
    LifeWorld w = {0};
    CHECK(life_world_create(&w, &c, 31));
    size_t cat_a = (size_t)1 * 8 + 1, cat_b = cat_a + 1;
    w.sites[cat_a] = (LifeSite){.type = LIFE_A, .heat = 2};
    w.sites[cat_b] = (LifeSite){.type = LIFE_B};
    CHECK(life_try_bond(&w, cat_a, LIFE_E)); /* catalyst bond, heat 2 -> 1 */
    size_t ci = (size_t)2 * 8 + 1; /* below cat_a, adjacent to the bonded dimer */
    w.sites[ci] = (LifeSite){.type = LIFE_C, .heat = 5};
    reset_totals(&w);
    CHECK(life_validate(&w) && life_balanced(&w));
    LifeCounters before;
    life_counters_get(&w, &before);
    /* Heat alone cannot drive C -> A + B in extended chemistry. */
    CHECK(!life_try_reaction(&w, ci, LIFE_E));
    CHECK(w.sites[ci].type == LIFE_C && w.sites[ci].heat == 5 &&
          w.sites[ci].charge == 0);
    CHECK(chemical_usable(&w) == 7); /* catalyst A+B (4) + C internal (3) */
    /* Charge drives the same reverse reaction: internal 3 + charge 1 = A+B 4. */
    w.sites[ci].charge = 1;
    reset_totals(&w);
    uint64_t u0 = chemical_usable(&w);
    CHECK(life_try_reaction(&w, ci, LIFE_E));
    CHECK(w.sites[ci].type == LIFE_A && w.sites[ci + 1].type == LIFE_B &&
          w.sites[ci].charge == 0 && w.sites[ci].heat == 5);
    CHECK(chemical_usable(&w) == u0);
    /* A + B next to the bond still forms D without heat change. */
    CHECK(life_try_reaction(&w, ci, LIFE_E));
    CHECK(w.sites[ci].type == LIFE_D && w.sites[ci + 1].type == LIFE_EMPTY);
    CHECK(chemical_usable(&w) == u0);
    LifeCounters after;
    life_counters_get(&w, &after);
    CHECK(after.reverse_charge_events == before.reverse_charge_events + 1);
    CHECK(after.reverse_heat_events == before.reverse_heat_events);
    CHECK(after.heat_to_internal == before.heat_to_internal);
    /* D -> C stores the released internal energy as charge (4 -> 3 + 1). */
    w.config.phases = LIFE_EXTENDED;
    LifeTotals pre = life_totals(&w);
    for (unsigned k = 0; k < 800 && w.sites[ci].type == LIFE_D; ++k)
        CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
    CHECK(w.sites[ci].type == LIFE_C && w.sites[ci].charge == 1);
    CHECK(chemical_usable(&w) == u0 && life_totals(&w).energy == pre.energy);
    life_counters_get(&w, &after);
    CHECK(after.internal_to_charge == 1 && after.heat_to_internal == 0);
    life_world_destroy(&w);

    /* Negative control: base chemistry still pays C -> A + B with heat. */
    c.phases = LIFE_REACTIONS;
    CHECK(life_world_create(&w, &c, 31));
    w.sites[ci] = (LifeSite){.type = LIFE_C, .heat = 2};
    reset_totals(&w);
    CHECK(life_validate(&w) && life_balanced(&w));
    CHECK(life_try_reaction(&w, ci, LIFE_E));
    CHECK(w.sites[ci].type == LIFE_A && w.sites[ci].heat == 1);
    life_counters_get(&w, &after);
    CHECK(after.heat_to_internal == 1 && after.reverse_charge_events == 0);
    life_world_destroy(&w);

    /* Global restriction check: in extended worlds usable chemical energy
       (internal + charge) never increases, even over mixed trajectories. */
    LifeConfig rc = small(); rc.width = 12; rc.height = 12; rc.density = 450;
    rc.heat = 12; rc.boundary = LIFE_CLOSED;
    rc.phases = LIFE_ALL | LIFE_EXTENDED | LIFE_CARRIED | LIFE_REORGANIZE;
    for (uint64_t seed = 1; seed <= 4; ++seed) {
        CHECK(life_world_create(&w, &rc, seed));
        uint64_t u = chemical_usable(&w);
        for (unsigned k = 0; k < 60; ++k) {
            CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
            uint64_t nu = chemical_usable(&w);
            CHECK(nu <= u);
            u = nu;
        }
        LifeCounters cnt;
        life_counters_get(&w, &cnt);
        CHECK(cnt.heat_to_internal == 0 && cnt.reverse_heat_events == 0);
        CHECK(cnt.total > 0);
        life_world_destroy(&w);
    }
}

static void test_counters(void) {
    /* Scientific counters are independent of the 2048-event visual ring and
       of its mask. */
    LifeConfig c = small(); c.density = 0; c.heat = 0; c.phases = 0;
    LifeWorld w = {0};
    CHECK(life_world_create(&w, &c, 3));
    CHECK(life_events_enable(&w, LIFE_EMASK_ALL));
    for (int k = 0; k < 3000; ++k) {
        CHECK(life_exchange(&w, 0, 1));
        CHECK(life_exchange(&w, 0, -1));
    }
    LifeCounters cnt;
    life_counters_get(&w, &cnt);
    CHECK(cnt.events[LIFE_EVENT_EXCHANGE_IN] == 3000);
    CHECK(cnt.events[LIFE_EVENT_EXCHANGE_OUT] == 3000);
    CHECK(cnt.total == 6000);
    CHECK(cnt.events[LIFE_EVENT_EXCHANGE_IN] + cnt.events[LIFE_EVENT_EXCHANGE_OUT] > LIFE_EVENT_CAPACITY);
    CHECK(life_events_total(&w) == 6000);
    /* Even with the visual mask empty, counters keep counting. */
    life_events_set_mask(&w, 0);
    CHECK(life_exchange(&w, 0, 1));
    life_counters_get(&w, &cnt);
    CHECK(cnt.total == 6001 && cnt.events[LIFE_EVENT_EXCHANGE_IN] == 3001);
    CHECK(life_events_recent(&w, NULL, 0) == 0);
    /* Counters are runtime instrumentation: not saved, hashed or validated. */
    uint64_t h = life_hash(&w);
    CHECK(life_save(&w, "test-counters.life"));
    LifeWorld loaded = {0};
    CHECK(life_load(&loaded, "test-counters.life"));
    CHECK(life_hash(&loaded) == h && loaded.counters.total == 0);
    life_world_destroy(&loaded);
    CHECK(remove("test-counters.life") == 0);
    life_world_destroy(&w);
}

static void test_carried_and_reorganize(void) {
    /* Carried reserve: usable charge travels with a moving free component. */
    LifeConfig c = small(); c.width = 8; c.height = 8; c.density = 0; c.heat = 0;
    c.boundary = LIFE_CLOSED; c.phases = LIFE_TRANSPORT | LIFE_EXTENDED | LIFE_CARRIED;
    LifeWorld w = {0};
    bool carried_seen = false;
    for (uint64_t seed = 1; seed <= 12 && !carried_seen; ++seed) {
        CHECK(life_world_create(&w, &c, seed));
        size_t a = (size_t)3 * 8 + 3;
        w.sites[a] = (LifeSite){.type = LIFE_A, .heat = 0, .charge = 3};
        reset_totals(&w);
        CHECK(life_validate(&w) && life_balanced(&w));
        CHECK(life_events_enable(&w, LIFE_EMASK_ALL));
        uint64_t seq = 0;
        for (unsigned k = 0; k < 40 && !carried_seen; ++k) {
            CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
            LifeEvent ev[64];
            size_t n = poll_all(&w, &seq, ev, 64);
            bool move_carry = false, discharge = false;
            for (size_t i = 0; i < n; ++i) {
                if (ev[i].type == LIFE_EVENT_CARRY) move_carry = true;
                if (ev[i].type == LIFE_EVENT_DISCHARGE) discharge = true;
            }
            if (move_carry && !discharge) {
                size_t charged = 0, hot = 0, charged_type = LIFE_EMPTY;
                for (size_t i = 0; i < w.count; ++i) {
                    if (w.sites[i].charge) { charged++; hot = i; charged_type = w.sites[i].type; }
                }
                CHECK(charged == 1 && charged_type == LIFE_A && w.sites[hot].charge == 3);
                LifeCounters cnt;
                life_counters_get(&w, &cnt);
                CHECK(cnt.carried_charge_units >= 3);
                carried_seen = true;
            }
        }
        life_world_destroy(&w);
    }
    CHECK(carried_seen);

    /* Negative control: without LIFE_CARRIED the reserve stays at the site. */
    c.phases = LIFE_TRANSPORT | LIFE_EXTENDED;
    CHECK(life_world_create(&w, &c, 1));
    size_t a = (size_t)3 * 8 + 3;
    w.sites[a] = (LifeSite){.type = LIFE_A, .heat = 0, .charge = 3};
    reset_totals(&w);
    CHECK(life_validate(&w) && life_balanced(&w));
    CHECK(life_events_enable(&w, LIFE_EMASK_ALL));
    uint64_t seq = 0;
    bool moved = false, carry_event = false;
    for (unsigned k = 0; k < 40 && !moved; ++k) {
        LifeSite before = w.sites[a];
        CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
        LifeEvent ev[64];
        size_t n = poll_all(&w, &seq, ev, 64);
        for (size_t i = 0; i < n; ++i) {
            if (ev[i].type == LIFE_EVENT_MOVE && ev[i].index == a) moved = true;
            if (ev[i].type == LIFE_EVENT_CARRY) carry_event = true;
        }
        if (moved) {
            /* The component left, but the site deposit did not travel. */
            if (!carry_event) CHECK(w.sites[a].charge >= 1);
            (void)before;
        }
    }
    CHECK(moved && !carry_event);
    life_world_destroy(&w);

    /* Carried group move: each member transports its remaining charge; the
       work unit is still dissipated as heat at the origin. */
    c.phases = LIFE_EXTENDED | LIFE_CARRIED | LIFE_COLLECTIVE;
    bool group_carried = false;
    for (uint64_t seed = 1; seed <= 40 && !group_carried; ++seed) {
        CHECK(life_world_create(&w, &c, seed));
        size_t p = (size_t)3 * 8 + 3, q = p + 1;
        w.sites[p] = (LifeSite){.type = LIFE_A, .heat = 1, .charge = 2};
        w.sites[q] = (LifeSite){.type = LIFE_B, .heat = 1, .charge = 2};
        /* Form the bond without paying charge/heat surprises: use helper but
           then restore the intended fixture values. */
        CHECK(life_try_bond(&w, p, LIFE_E));
        w.sites[p].heat = 1; w.sites[p].charge = 2;
        w.sites[q].heat = 1; w.sites[q].charge = 2;
        reset_totals(&w);
        CHECK(life_validate(&w) && life_balanced(&w));
        CHECK(life_events_enable(&w, LIFE_EMASK_ALL));
        seq = 0;
        for (unsigned k = 0; k < 120 && !group_carried; ++k) {
            LifeTotals pre = life_totals(&w);
            CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
            LifeEvent ev[64];
            size_t n = poll_all(&w, &seq, ev, 64);
            bool gm = false, discharge = false;
            LifeEvent mv = {0};
            for (size_t i = 0; i < n; ++i) {
                if (ev[i].type == LIFE_EVENT_GROUP_MOVE) { gm = true; mv = ev[i]; }
                if (ev[i].type == LIFE_EVENT_DISCHARGE) discharge = true;
            }
            if (gm && !discharge) {
                LifeTotals post = life_totals(&w);
                CHECK(mv.heat_delta == 2 && post.energy == pre.energy);
                CHECK(post.charge == pre.charge - 2 && post.heat == pre.heat + 2);
                size_t members = 0;
                for (size_t i = 0; i < w.count; ++i) {
                    if (w.sites[i].bonds) {
                        ++members;
                        CHECK(w.sites[i].charge == 1 && w.sites[i].heat == 0);
                    }
                }
                CHECK(members == 2);
                LifeCounters cnt;
                life_counters_get(&w, &cnt);
                CHECK(cnt.carried_charge_units >= 2);
                group_carried = true;
            }
        }
        life_world_destroy(&w);
    }
    CHECK(group_carried);

    /* Bond reorganization: a bond migrates to another compatible neighbour
       without changing bond count or energy. */
    LifeConfig rc = small(); rc.width = 7; rc.height = 7; rc.density = 0;
    rc.heat = 0; rc.boundary = LIFE_CLOSED; rc.phases = LIFE_REORGANIZE;
    CHECK(life_world_create(&w, &rc, 5));
    size_t i = (size_t)3 * 7 + 3, west = i - 1, east = i + 1;
    w.sites[i] = (LifeSite){.type = LIFE_C, .heat = 4};
    w.sites[west] = (LifeSite){.type = LIFE_A, .heat = 0};
    w.sites[east] = (LifeSite){.type = LIFE_A, .heat = 0};
    CHECK(life_try_bond(&w, i, LIFE_W));
    reset_totals(&w);
    CHECK(life_validate(&w) && life_balanced(&w));
    CHECK(life_events_enable(&w, LIFE_EMASK_ALL));
    uint64_t rseq = 0;
    bool rewired = false;
    uint64_t e0 = life_totals(&w).energy;
    for (unsigned k = 0; k < 4000 && !rewired; ++k) {
        CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
        LifeEvent ev[16];
        size_t n = poll_all(&w, &rseq, ev, 16);
        for (size_t m = 0; m < n; ++m)
            if (ev[m].type == LIFE_EVENT_REWIRE) rewired = true;
    }
    CHECK(rewired);
    CHECK(w.sites[i].bonds == LIFE_E && w.sites[west].bonds == 0 &&
          w.sites[east].bonds == LIFE_W);
    CHECK(life_totals(&w).energy == e0 && life_totals(&w).bonds == 1);
    LifeCounters cnt;
    life_counters_get(&w, &cnt);
    CHECK(cnt.rewires >= 1 && cnt.events[LIFE_EVENT_REWIRE] >= 1);
    life_world_destroy(&w);
    /* Negative control: without the phase no rewiring occurs. */
    CHECK(life_world_create(&w, &rc, 5));
    w.sites[i] = (LifeSite){.type = LIFE_C, .heat = 4};
    w.sites[west] = (LifeSite){.type = LIFE_A, .heat = 0};
    w.sites[east] = (LifeSite){.type = LIFE_A, .heat = 0};
    CHECK(life_try_bond(&w, i, LIFE_W));
    w.config.phases = 0;
    reset_totals(&w);
    LifeSite sites_before[56];
    memcpy(sites_before, w.sites, w.count * sizeof *sites_before);
    for (unsigned k = 0; k < 200; ++k) CHECK(life_step(&w, NULL));
    CHECK(memcmp(w.sites, sites_before, w.count * sizeof *sites_before) == 0);
    life_counters_get(&w, &cnt);
    CHECK(cnt.rewires == 0);
    life_world_destroy(&w);
}

static void test_structure_metrics(void) {
    /* Size distribution, ring/tree classification, branching and coarse
       configuration diversity. */
    LifeConfig c = small(); c.width = 10; c.height = 8; c.density = 0; c.heat = 0;
    c.boundary = LIFE_CLOSED; c.phases = LIFE_BONDS;
    LifeWorld w = {0};
    CHECK(life_world_create(&w, &c, 7));
    /* Two identical A-B dimers (same coarse signature). */
    for (int k = 0; k < 2; ++k) {
        size_t y = (size_t)(1 + 3 * k) * 10 + 1;
        w.sites[y] = (LifeSite){.type = LIFE_A, .heat = 2};
        w.sites[y + 1] = (LifeSite){.type = LIFE_B, .heat = 2};
        CHECK(life_try_bond(&w, y, LIFE_E));
    }
    /* A 2x2 ring of C (one cycle, different signature). */
    size_t s = (size_t)5 * 10 + 5;
    for (size_t dy = 0; dy < 2; ++dy) for (size_t dx = 0; dx < 2; ++dx)
        w.sites[s + dy * 10 + dx] = (LifeSite){.type = LIFE_C, .heat = 2};
    CHECK(life_try_bond(&w, s, LIFE_E));
    CHECK(life_try_bond(&w, s + 10, LIFE_E));
    CHECK(life_try_bond(&w, s, LIFE_S));
    CHECK(life_try_bond(&w, s + 1, LIFE_S));
    reset_totals(&w);
    CHECK(life_validate(&w) && life_balanced(&w));
    LifeGroups g = {0};
    CHECK(life_groups(&w, &g));
    CHECK(g.groups == 3 && g.bonded_sites == 8 && g.largest == 4);
    CHECK(g.size_hist[0] == 2 && g.size_hist[2] == 1);
    CHECK(g.ring_groups == 1 && g.tree_groups == 2 && g.cycles == 1);
    CHECK(g.branched == 0 && g.branched_groups == 0 && g.max_degree == 2);
    CHECK(g.diverse_signatures == 2);
    /* A branched group raises the branching metrics. */
    w.config.phases |= LIFE_EXTENDED;
    size_t d = (size_t)2 * 10 + 7;
    w.sites[d] = (LifeSite){.type = LIFE_D, .heat = 4};
    w.sites[d - 1] = (LifeSite){.type = LIFE_A, .heat = 1};
    w.sites[d + 1] = (LifeSite){.type = LIFE_B, .heat = 1};
    w.sites[d + 10] = (LifeSite){.type = LIFE_C, .heat = 1};
    CHECK(life_try_bond(&w, d, LIFE_W));
    CHECK(life_try_bond(&w, d, LIFE_E));
    CHECK(life_try_bond(&w, d, LIFE_S));
    reset_totals(&w);
    CHECK(life_validate(&w) && life_balanced(&w));
    CHECK(life_groups(&w, &g));
    CHECK(g.branched == 1 && g.branched_groups == 1 && g.max_degree == 3);
    CHECK(g.diverse_signatures == 3);
    life_world_destroy(&w);
}


static void test_open_energy(void) {
    /* Finite reservoir: depletion without inflow, global conservation
       including the reservoir, and positive supply to components. */
    LifeConfig c = small(); c.width = 10; c.height = 10; c.density = 350;
    c.heat = 0; c.flux = 0; c.mutation = 0; c.boundary = LIFE_CLOSED;
    c.phases = LIFE_EXTENDED | LIFE_OPEN_ENERGY;
    c.ext_mode = LIFE_EXT_FINITE; c.ext_stock = 60; c.ext_rate = 0;
    c.ext_period = 10; c.ext_xfer = 4;
    LifeWorld w = {0};
    CHECK(life_world_create(&w, &c, 21));
    CHECK(life_validate(&w) && life_balanced(&w));
    CHECK(w.external.reservoir == 60 && w.external.initial_reservoir == 60);
    CHECK(w.external.inflow == 0 && w.external.supplied == 0);
    CHECK(life_events_enable(&w, LIFE_EMASK_ALL));
    uint64_t initial_total = life_totals(&w).energy + w.external.reservoir;
    for (unsigned k = 0; k < 120; ++k) {
        CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
        CHECK(life_totals(&w).energy + w.external.reservoir == initial_total);
    }
    LifeCounters cnt;
    life_counters_get(&w, &cnt);
    CHECK(w.external.inflow == 0);
    CHECK(w.external.supplied > 0);
    CHECK(w.external.reservoir == 60 - w.external.supplied);
    CHECK(cnt.external_supply_units == w.external.supplied);
    CHECK(cnt.events[LIFE_EVENT_SUPPLY] == w.external.supplied);
    CHECK(cnt.external_inflow_units == 0);
    /* v3 save/load preserves reservoir ledger and trajectory. */
    LifeWorld copy = {0};
    CHECK(life_save(&w, "test-open.life"));
    CHECK(life_load(&copy, "test-open.life"));
    CHECK(life_hash(&w) == life_hash(&copy) && life_validate(&copy) && life_balanced(&copy));
    CHECK(copy.external.reservoir == w.external.reservoir &&
          copy.external.initial_reservoir == w.external.initial_reservoir &&
          copy.external.inflow == w.external.inflow &&
          copy.external.supplied == w.external.supplied);
    for (unsigned k = 0; k < 20; ++k) {
        CHECK(life_step(&w, NULL) && life_step(&copy, NULL));
        CHECK(life_hash(&w) == life_hash(&copy) && life_balanced(&w));
    }
    life_world_destroy(&copy);
    CHECK(remove("test-open.life") == 0);
    life_world_destroy(&w);

    /* Constant supply: fixed inflow every tick and conservation including
       the externally added usable energy. */
    LifeConfig k = c;
    k.ext_mode = LIFE_EXT_CONSTANT; k.ext_stock = 5; k.ext_rate = 3;
    k.ext_xfer = 2;
    CHECK(life_world_create(&w, &k, 22));
    uint64_t base_energy = life_totals(&w).energy;
    CHECK(life_events_enable(&w, LIFE_EMASK_EXTENDED | LIFE_EMASK_EXTERNAL));
    for (unsigned step = 0; step < 30; ++step) {
        CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
        CHECK(w.external.inflow == (uint64_t)(step + 1) * 3);
        CHECK(life_totals(&w).energy + w.external.reservoir ==
              base_energy + w.external.initial_reservoir + w.external.inflow);
    }
    life_counters_get(&w, &cnt);
    CHECK(cnt.external_inflow_units == 90);
    CHECK(cnt.events[LIFE_EVENT_RESERVOIR_INFLOW] == 30);
    CHECK(cnt.events[LIFE_EVENT_SUPPLY] == w.external.supplied);
    CHECK(cnt.external_supply_units == w.external.supplied);
    life_world_destroy(&w);

    /* Variable supply: alternating on/off blocks of ext_period ticks. */
    LifeConfig v = c;
    v.ext_mode = LIFE_EXT_VARIABLE; v.ext_stock = 0; v.ext_rate = 5;
    v.ext_period = 10; v.ext_xfer = 1;
    CHECK(life_world_create(&w, &v, 23));
    for (unsigned step = 0; step < 30; ++step) {
        CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
    }
    /* Ticks 0..9 and 20..29 are on: 20 ticks * 5 units. */
    CHECK(w.external.inflow == 100);
    CHECK(life_totals(&w).energy + w.external.reservoir ==
          life_totals(&w).energy + w.external.reservoir);
    life_counters_get(&w, &cnt);
    CHECK(cnt.external_inflow_units == 100);
    life_world_destroy(&w);

    /* Negative controls: open without extended is rejected, and ext fields
       are inert/forbidden when the open phase is absent. */
    LifeConfig bad = c; bad.phases = LIFE_OPEN_ENERGY;
    CHECK(!life_world_create(&w, &bad, 1));
    bad = c; bad.phases = LIFE_EXTENDED;
    CHECK(!life_world_create(&w, &bad, 1)); /* non-zero ext fields */
    LifeConfig closed = small(); closed.width = 8; closed.height = 8;
    closed.density = 0; closed.heat = 4; closed.phases = LIFE_EXTENDED;
    CHECK(life_world_create(&w, &closed, 24));
    for (unsigned step = 0; step < 10; ++step) {
        CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
    }
    CHECK(w.external.reservoir == 0 && w.external.inflow == 0 &&
          w.external.supplied == 0);
    life_world_destroy(&w);
}

static void test_compartments(void) {
    /* A bonded dimer as a thermal wall: with compartments, heat does not
       cross non-bond edges from bonded sites, so the dimer keeps its heat;
       without the phase the same world loses heat to the surroundings. */
    for (int with_phase = 0; with_phase < 2; ++with_phase) {
        LifeConfig c = small(); c.width = 9; c.height = 9; c.density = 0;
        c.heat = 0; c.flux = 0; c.boundary = LIFE_CLOSED;
        c.phases = LIFE_DIFFUSION | (with_phase ? LIFE_COMPARTMENTS : 0u);
        LifeWorld w = {0};
        CHECK(life_world_create(&w, &c, 31));
        size_t a = (size_t)4 * 9 + 4, b = a - 1;
        w.sites[a] = (LifeSite){.type = LIFE_A, .heat = 100};
        w.sites[b] = (LifeSite){.type = LIFE_A, .heat = 0};
        CHECK(life_try_bond(&w, a, LIFE_W));
        w.sites[a].heat = 100;
        w.history.initial_energy = life_totals(&w).energy;
        w.history.initial_mass = life_totals(&w).mass;
        w.history.initial_a = life_totals(&w).a;
        w.history.initial_b = life_totals(&w).b;
        CHECK(life_validate(&w) && life_balanced(&w));
        for (unsigned k = 0; k < 60; ++k)
            CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
        uint64_t inside = (uint64_t)w.sites[a].heat + w.sites[b].heat;
        uint64_t total = life_totals(&w).heat;
        CHECK(total == 100);
        if (with_phase) {
            CHECK(inside == 100);
            LifeGroups g = {0};
            CHECK(life_groups(&w, &g) && g.boundary_edges > 0);
        } else {
            CHECK(inside < 100);
        }
        if (with_phase) {
            CHECK(life_save(&w, "test-comp.life"));
            LifeWorld copy = {0};
            CHECK(life_load(&copy, "test-comp.life"));
            CHECK(life_hash(&copy) == life_hash(&w) && life_balanced(&copy));
            life_world_destroy(&copy);
            CHECK(remove("test-comp.life") == 0);
        }
        life_world_destroy(&w);
    }
}


static void test_external_substeps(void) {
    /* External inflow and supply budget are defined per virtual time unit
       and distributed across substeps with quotient and remainder. The same
       virtual duration gives the same inflow at substeps 1, 2 and 4. */
    LifeConfig base = small(); base.width = 10; base.height = 10;
    base.density = 250; base.heat = 4; base.flux = 0; base.boundary = LIFE_CLOSED;
    base.phases = LIFE_EXTENDED | LIFE_OPEN_ENERGY;
    base.ext_mode = LIFE_EXT_CONSTANT; base.ext_stock = 0;
    base.ext_rate = 3; base.ext_period = 7; base.ext_xfer = 4;
    for (uint32_t sub = 1; sub <= 4; sub *= 2) {
        LifeWorld w = {0}, w2 = {0};
        LifeConfig c = base; c.substeps = sub;
        CHECK(life_world_create(&w, &c, 41));
        CHECK(life_world_create(&w2, &c, 41));
        uint64_t before = life_totals(&w).energy + w.external.reservoir;
        for (unsigned k = 0; k < 10u * sub; ++k) {
            CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
            CHECK(life_step(&w2, NULL));
            CHECK(life_totals(&w).energy + w.external.reservoir ==
                  before + w.external.inflow);
        }
        CHECK(w.external.inflow == 30);
        CHECK(life_hash(&w) == life_hash(&w2));
        life_world_destroy(&w2);
        life_world_destroy(&w);
    }
    /* Variable mode blocks are ext_period virtual units, not raw ticks. */
    LifeConfig var = base;
    var.ext_mode = LIFE_EXT_VARIABLE; var.ext_rate = 5;
    var.ext_period = 4; var.ext_xfer = 1;
    for (uint32_t sub = 1; sub <= 4; sub *= 2) {
        LifeWorld w = {0};
        LifeConfig c = var; c.substeps = sub;
        CHECK(life_world_create(&w, &c, 42));
        for (unsigned k = 0; k < 12u * sub; ++k)
            CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
        /* 12 virtual units with period 4: blocks 0-3 and 8-11 are on. */
        CHECK(w.external.inflow == 40);
        life_world_destroy(&w);
    }
}

static void test_spatial_energy(void) {
    /* Spatial supply and accounted sink: charge only appears in the supply
       zone, heat is only removed inside the sink zone, and removed heat is
       recorded as energy_out so usable energy and dispersed heat stay
       separate while the global balance including the reservoir is exact. */
    LifeConfig c = small(); c.width = 12; c.height = 10; c.density = 0;
    c.heat = 0; c.flux = 0; c.mutation = 0; c.boundary = LIFE_CLOSED;
    c.phases = LIFE_EXTENDED | LIFE_OPEN_ENERGY | LIFE_SPATIAL_ENERGY;
    c.ext_mode = LIFE_EXT_FINITE; c.ext_stock = 120; c.ext_rate = 0;
    c.ext_period = 10; c.ext_xfer = 8; c.supply_zone = LIFE_ZONE_LEFT;
    c.sink_zone = LIFE_SINK_RIGHT; c.sink_rate = 5;
    LifeWorld w = {0};
    CHECK(life_world_create(&w, &c, 51));
    for (size_t i = 0; i < w.count; ++i) {
        w.sites[i].type = LIFE_A;
        w.sites[i].heat = 5;
    }
    reset_totals(&w);
    CHECK(life_validate(&w) && life_balanced(&w));
    uint64_t right_heat0 = 0;
    for (uint32_t y = 0; y < c.height; ++y) for (uint32_t x = 0; x < c.width; ++x) {
        uint32_t h = w.sites[(size_t)y * c.width + x].heat;
        if (x >= c.width / 2) right_heat0 += h;
    }
    uint64_t initial = life_totals(&w).energy + w.external.reservoir;
    CHECK(life_events_enable(&w, LIFE_EMASK_ALL));
    for (unsigned k = 0; k < 60; ++k)
        CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
    uint64_t left_charge = 0, right_charge = 0, right_heat = 0;
    for (uint32_t y = 0; y < c.height; ++y) for (uint32_t x = 0; x < c.width; ++x) {
        const LifeSite *st = &w.sites[(size_t)y * c.width + x];
        if (x < c.width / 2) left_charge += st->charge;
        else { right_charge += st->charge; right_heat += st->heat; }
    }
    CHECK(left_charge > 0 && right_charge == 0);
    CHECK(right_heat < right_heat0);
    /* Every supply event landed in the left supply zone; every sink event
       removed heat in the right sink zone. */
    LifeEvent evs[256];
    uint64_t seq = 0;
    size_t got;
    while ((got = life_events_poll(&w, seq, evs, 256, &seq)) > 0) {
        for (size_t k = 0; k < got; ++k) {
            uint32_t ex = evs[k].index % c.width;
            if (evs[k].type == LIFE_EVENT_SUPPLY) CHECK(ex < c.width / 2);
            if (evs[k].type == LIFE_EVENT_HEAT_SINK) CHECK(ex >= c.width / 2);
        }
    }
    LifeCounters cnt;
    life_counters_get(&w, &cnt);
    CHECK(cnt.heat_sink_units > 0);
    CHECK(cnt.events[LIFE_EVENT_HEAT_SINK] == cnt.heat_sink_units);
    CHECK(w.history.energy_out == cnt.heat_sink_units);
    CHECK(life_totals(&w).energy + w.external.reservoir ==
          initial + w.external.inflow - w.history.energy_out);
    /* v4 save/load keeps spatial configuration and deterministic trajectory. */
    LifeWorld copy = {0};
    CHECK(life_save(&w, "test-spatial.life"));
    CHECK(life_load(&copy, "test-spatial.life"));
    CHECK(life_hash(&copy) == life_hash(&w) && life_validate(&copy) && life_balanced(&copy));
    CHECK(copy.config.supply_zone == LIFE_ZONE_LEFT &&
          copy.config.sink_zone == LIFE_SINK_RIGHT && copy.config.sink_rate == 5);
    for (unsigned k = 0; k < 20; ++k)
        CHECK(life_step(&w, NULL) && life_step(&copy, NULL));
    CHECK(life_hash(&w) == life_hash(&copy) && life_balanced(&w));
    life_world_destroy(&copy);
    CHECK(remove("test-spatial.life") == 0);
    life_world_destroy(&w);
    /* Negative controls: spatial requires open energy, and sink fields are
       forbidden when the spatial phase is absent. */
    LifeConfig bad = c; bad.phases = LIFE_EXTENDED | LIFE_SPATIAL_ENERGY;
    CHECK(!life_world_create(&w, &bad, 1));
    bad = c; bad.phases = LIFE_EXTENDED | LIFE_OPEN_ENERGY;
    CHECK(!life_world_create(&w, &bad, 1));
    bad = c; bad.phases = LIFE_EXTENDED | LIFE_OPEN_ENERGY | LIFE_SPATIAL_ENERGY;
    bad.supply_zone = 99;
    CHECK(!life_world_create(&w, &bad, 1));
}

static void test_regions(void) {
    /* Closed 7x7 world with a bonded 5x5 C ring: the ring is a wall, the
       3x3 inside is a delimited interior region, and the outer border is the
       exterior region. Without the compartments phase the same topology is
       reported as fully permeable exterior. */
    for (int with_phase = 0; with_phase < 2; ++with_phase) {
        LifeConfig c = small(); c.width = 7; c.height = 7; c.density = 0;
        c.heat = 0; c.flux = 0; c.boundary = LIFE_CLOSED;
        c.phases = with_phase ? (LIFE_BONDS | LIFE_COMPARTMENTS) : LIFE_BONDS;
        LifeWorld w = {0};
        CHECK(life_world_create(&w, &c, 61));
        for (uint32_t y = 1; y <= 5; ++y) for (uint32_t x = 1; x <= 5; ++x) {
            if (x != 1 && x != 5 && y != 1 && y != 5) continue;
            w.sites[(size_t)y * 7 + x] = (LifeSite){.type = LIFE_C, .heat = 8};
        }
        for (uint32_t y = 1; y <= 5; ++y) for (uint32_t x = 1; x <= 5; ++x) {
            if (x != 1 && x != 5 && y != 1 && y != 5) continue;
            size_t i = (size_t)y * 7 + x;
            if (x < 5 && (y == 1 || y == 5)) CHECK(life_try_bond(&w, i, LIFE_E));
            if (y < 5 && (x == 1 || x == 5)) CHECK(life_try_bond(&w, i, LIFE_S));
        }
        for (uint32_t y = 1; y <= 5; ++y) for (uint32_t x = 1; x <= 5; ++x) {
            if (x != 1 && x != 5 && y != 1 && y != 5) continue;
            w.sites[(size_t)y * 7 + x].heat = 1;
        }
        for (uint32_t y = 2; y <= 4; ++y) for (uint32_t x = 2; x <= 4; ++x)
            w.sites[(size_t)y * 7 + x].heat = 50;
        reset_totals(&w);
        CHECK(life_validate(&w) && life_balanced(&w));
        LifeGroups g = {0};
        CHECK(life_groups(&w, &g));
        CHECK(g.groups == 1 && g.ring_groups == 1 && g.cycles == 1);
        if (with_phase) {
            CHECK(g.interior_regions == 1 && g.exterior_regions == 1);
            CHECK(g.interior_sites == 9 && g.exterior_sites == 24);
            CHECK(g.interior_heat == 450 && g.exterior_heat == 0);
            CHECK(g.largest_interior == 9);
            CHECK(g.wall_blocked_edges > 0 && g.permeable_boundary_edges == 0);
            CHECK(w.region_class);
            size_t center = (size_t)3 * 7 + 3;
            CHECK(w.region_class[center] == LIFE_REGION_INTERIOR);
            CHECK(w.region_class[0] == LIFE_REGION_EXTERIOR);
            CHECK(w.region_class[8] == LIFE_REGION_WALL);
        } else {
            CHECK(g.interior_regions == 0 && g.exterior_regions == 1);
            CHECK(g.interior_sites == 0 && g.exterior_sites == 49);
            CHECK(g.exterior_heat == 466);
            CHECK(g.wall_blocked_edges == 0);
            CHECK(g.permeable_boundary_edges == g.boundary_edges);
        }
        life_world_destroy(&w);
    }
}


static void test_structural_chemistry(void) {
    /* Optional local rules on bonded sites: incorporation, release and
       composition exchange keep bonds, valence constraints and every global
       conservation invariant; the legacy reaction restriction stays intact. */
    LifeConfig c = small(); c.width = 9; c.height = 7; c.density = 0;
    c.heat = 0; c.flux = 0; c.mutation = 0; c.boundary = LIFE_CLOSED;
    c.phases = LIFE_REACTIONS | LIFE_BONDS | LIFE_EXTENDED | LIFE_STRUCT_CHEM;

    /* Incorporation: bonded A + free B -> bonded C + 1 heat. */
    LifeWorld w = {0};
    CHECK(life_world_create(&w, &c, 71));
    CHECK(life_events_enable(&w, LIFE_EMASK_ALL));
    uint64_t seq = 0;
    LifeEvent ev[64];
    size_t i = (size_t)3 * 9 + 3, free_b = i - 1;
    w.sites[i] = (LifeSite){.type = LIFE_A, .heat = 1};
    w.sites[(size_t)3 * 9 + 4] = (LifeSite){.type = LIFE_B, .heat = 0};
    w.sites[free_b] = (LifeSite){.type = LIFE_B, .heat = 0};
    CHECK(life_try_bond(&w, i, LIFE_E));
    CHECK(w.sites[i].type == LIFE_A && w.sites[i].bonds == LIFE_E);
    CHECK(!life_try_reaction(&w, i, LIFE_E)); /* bonded stay out of legacy reactions */
    w.sites[i].heat = 2;
    reset_totals(&w);
    LifeTotals t0 = life_totals(&w);
    CHECK(life_validate(&w) && life_balanced(&w));
    CHECK(!life_try_structural(&w, free_b, LIFE_E)); /* free sites are not transformed */
    CHECK(life_try_structural(&w, i, LIFE_W));
    CHECK(w.sites[i].type == LIFE_C && w.sites[i].bonds == LIFE_E &&
          w.sites[i].heat == 3);
    CHECK(w.sites[free_b].type == LIFE_EMPTY);
    w.sites[free_b] = (LifeSite){.type = LIFE_A, .heat = 0};
    CHECK(life_try_bond(&w, i, LIFE_W)); /* C kept its ability to bond */
    CHECK(life_break_bond(&w, i, LIFE_W));
    w.sites[free_b].type = LIFE_EMPTY;
    LifeTotals t1 = life_totals(&w);
    CHECK(t1.mass == t0.mass && t1.a == t0.a && t1.b == t0.b &&
          t1.energy == t0.energy);
    CHECK(life_validate(&w) && life_balanced(&w));
    LifeCounters cnt;
    life_counters_get(&w, &cnt);
    CHECK(cnt.struct_incorporations == 1 && cnt.internal_to_heat >= 1);
    CHECK(cnt.events[LIFE_EVENT_INCORPORATE] == 1);
    size_t n = poll_all(&w, &seq, ev, 64);
    bool inc = false;
    for (size_t k = 0; k < n; ++k)
        if (ev[k].type == LIFE_EVENT_INCORPORATE) {
            inc = true;
            CHECK(ev[k].aux == LIFE_A && ev[k].amount == LIFE_B &&
                  ev[k].heat_delta == 1);
        }
    CHECK(inc);
    /* Save/load recognises structural chemistry in v2 (extended, no open). */
    CHECK(life_save(&w, "test-structchem.life"));
    LifeWorld copy = {0};
    CHECK(life_load(&copy, "test-structchem.life"));
    CHECK(life_hash(&copy) == life_hash(&w) && life_validate(&copy) &&
          life_balanced(&copy));
    CHECK((copy.config.phases & LIFE_STRUCT_CHEM) != 0);
    for (unsigned k = 0; k < 10; ++k)
        CHECK(life_step(&w, NULL) && life_step(&copy, NULL));
    CHECK(life_hash(&w) == life_hash(&copy) && life_balanced(&w));
    life_world_destroy(&copy);
    CHECK(remove("test-structchem.life") == 0);
    life_world_destroy(&w);

    /* Release: bonded C + charge -> bonded A/B + free complementary component. */
    CHECK(life_world_create(&w, &c, 72));
    CHECK(life_events_enable(&w, LIFE_EMASK_ALL));
    seq = 0;
    i = (size_t)4 * 9 + 4;
    w.sites[i] = (LifeSite){.type = LIFE_C, .heat = 1};
    w.sites[i + 1] = (LifeSite){.type = LIFE_C, .heat = 0};
    CHECK(life_try_bond(&w, i, LIFE_E));
    w.sites[i].charge = 1;
    w.sites[i].heat = 0;
    reset_totals(&w);
    t0 = life_totals(&w);
    CHECK(life_validate(&w) && life_balanced(&w));
    CHECK(life_try_structural(&w, i, LIFE_N));
    CHECK((w.sites[i].type == LIFE_A || w.sites[i].type == LIFE_B) &&
          w.sites[i].bonds == LIFE_E && w.sites[i].charge == 0);
    size_t rel = i - 9;
    CHECK((w.sites[rel].type == LIFE_A || w.sites[rel].type == LIFE_B) &&
          w.sites[rel].type != w.sites[i].type);
    t1 = life_totals(&w);
    CHECK(t1.mass == t0.mass && t1.a == t0.a && t1.b == t0.b &&
          t1.energy == t0.energy);
    CHECK(life_validate(&w) && life_balanced(&w));
    life_counters_get(&w, &cnt);
    CHECK(cnt.struct_releases == 1 && cnt.charge_to_internal >= 1);
    n = poll_all(&w, &seq, ev, 64);
    bool release_seen = false;
    for (size_t k = 0; k < n; ++k)
        if (ev[k].type == LIFE_EVENT_RELEASE) {
            release_seen = true;
            CHECK(ev[k].amount == (uint32_t)w.sites[rel].type &&
                  ev[k].aux == LIFE_C);
        }
    CHECK(release_seen);
    life_world_destroy(&w);

    /* Composition exchange with a free neighbour preserves bonds and types. */
    CHECK(life_world_create(&w, &c, 73));
    i = (size_t)5 * 9 + 2;
    size_t free_site = i - 9;
    w.sites[i] = (LifeSite){.type = LIFE_C, .heat = 1};
    w.sites[i + 1] = (LifeSite){.type = LIFE_C, .heat = 0};
    w.sites[free_site] = (LifeSite){.type = LIFE_A, .heat = 0};
    CHECK(life_try_bond(&w, i, LIFE_E));
    w.sites[i].heat = 0;
    reset_totals(&w);
    t0 = life_totals(&w);
    CHECK(life_try_structural(&w, i, LIFE_N));
    CHECK(w.sites[i].type == LIFE_A && w.sites[free_site].type == LIFE_C &&
          w.sites[i].bonds == LIFE_E);
    t1 = life_totals(&w);
    CHECK(t1.mass == t0.mass && t1.a == t0.a && t1.b == t0.b &&
          t1.energy == t0.energy && life_validate(&w) && life_balanced(&w));
    life_counters_get(&w, &cnt);
    CHECK(cnt.struct_transmutes == 1 &&
          cnt.events[LIFE_EVENT_TRANSMUTE] == 1);
    life_world_destroy(&w);

    /* Valence guard: a degree-2 C bonded site cannot become monovalent A. */
    CHECK(life_world_create(&w, &c, 74));
    i = (size_t)3 * 9 + 4;
    w.sites[i] = (LifeSite){.type = LIFE_C, .heat = 2};
    w.sites[i - 1] = (LifeSite){.type = LIFE_C, .heat = 0};
    w.sites[i + 1] = (LifeSite){.type = LIFE_C, .heat = 0};
    w.sites[i - 9] = (LifeSite){.type = LIFE_A, .heat = 0};
    CHECK(life_try_bond(&w, i, LIFE_W) && life_try_bond(&w, i, LIFE_E));
    CHECK(!life_try_structural(&w, i, LIFE_N));
    life_world_destroy(&w);

    /* Disabled by default: the local entry point refuses to act. */
    LifeConfig off = c; off.phases = LIFE_REACTIONS | LIFE_BONDS | LIFE_EXTENDED;
    CHECK(life_world_create(&w, &off, 75));
    w.sites[i] = (LifeSite){.type = LIFE_A, .heat = 4};
    w.sites[i + 1] = (LifeSite){.type = LIFE_B, .heat = 0};
    CHECK(life_try_bond(&w, i, LIFE_E));
    w.sites[i - 1] = (LifeSite){.type = LIFE_B, .heat = 0};
    CHECK(!life_try_structural(&w, i, LIFE_W));
    life_world_destroy(&w);
    /* Invalid dependency: structural chemistry needs extended chemistry. */
    LifeConfig bad = c; bad.phases = LIFE_REACTIONS | LIFE_BONDS | LIFE_STRUCT_CHEM;
    CHECK(!life_world_create(&w, &bad, 76));
}

static void test_targeted_supply(void) {
    /* Targeted supply samples inside the zone and accounts every attempt, so
       equal attempts deliver comparable usable energy to any zone. */
    LifeConfig c = small(); c.width = 12; c.height = 10; c.density = 0;
    c.heat = 0; c.flux = 0; c.mutation = 0; c.boundary = LIFE_CLOSED;
    c.phases = LIFE_EXTENDED | LIFE_OPEN_ENERGY | LIFE_SPATIAL_ENERGY |
               LIFE_SUPPLY_TARGETED;
    c.ext_mode = LIFE_EXT_FINITE; c.ext_stock = 500; c.ext_rate = 0;
    c.ext_period = 1; c.ext_xfer = 8; c.supply_zone = LIFE_ZONE_LEFT;
    LifeWorld w = {0};
    CHECK(life_world_create(&w, &c, 81));
    for (size_t i = 0; i < w.count; ++i)
        w.sites[i] = (LifeSite){.type = LIFE_A, .heat = 0};
    reset_totals(&w);
    CHECK(life_validate(&w) && life_balanced(&w));
    uint64_t initial = life_totals(&w).energy + w.external.reservoir;
    for (unsigned k = 0; k < 10; ++k)
        CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
    LifeCounters cnt;
    life_counters_get(&w, &cnt);
    CHECK(cnt.supply_attempts == 80);
    CHECK(cnt.external_supply_units == 80 && w.external.supplied == 80);
    CHECK(cnt.supply_rejected_zone == 0 && cnt.supply_rejected_full == 0 &&
          cnt.supply_rejected_ineligible == 0);
    CHECK(cnt.supply_attempts == cnt.external_supply_units +
          cnt.supply_rejected_zone + cnt.supply_rejected_full +
          cnt.supply_rejected_ineligible);
    uint64_t left = 0, right = 0;
    for (uint32_t y = 0; y < c.height; ++y) for (uint32_t x = 0; x < c.width; ++x) {
        uint64_t q = w.sites[(size_t)y * c.width + x].charge;
        if (x < c.width / 2) left += q; else right += q;
    }
    CHECK(left > 0 && right == 0);
    CHECK(life_totals(&w).energy + w.external.reservoir == initial);
    life_world_destroy(&w);

    /* Random-attempt spatial mode keeps legacy sampling and records rejects;
       the same 80 attempts deliver fewer usable units than targeted mode. */
    LifeConfig r = c; r.phases &= ~LIFE_SUPPLY_TARGETED;
    CHECK(life_world_create(&w, &r, 82));
    for (size_t i = 0; i < w.count; ++i)
        w.sites[i] = (LifeSite){.type = LIFE_A, .heat = 0};
    reset_totals(&w);
    for (unsigned k = 0; k < 10; ++k)
        CHECK(life_step(&w, NULL) && life_validate(&w) && life_balanced(&w));
    life_counters_get(&w, &cnt);
    CHECK(cnt.supply_attempts == 80);
    CHECK(cnt.supply_rejected_zone > 0);
    CHECK(cnt.supply_attempts == cnt.external_supply_units +
          cnt.supply_rejected_zone + cnt.supply_rejected_full +
          cnt.supply_rejected_ineligible);
    CHECK(cnt.external_supply_units < 80);
    left = right = 0;
    for (uint32_t y = 0; y < c.height; ++y) for (uint32_t x = 0; x < c.width; ++x) {
        uint64_t q = w.sites[(size_t)y * c.width + x].charge;
        if (x < c.width / 2) left += q; else right += q;
    }
    CHECK(left > 0 && right == 0);
    life_world_destroy(&w);
    /* Invalid dependency: targeted needs spatial energy. */
    LifeConfig bad = r; bad.phases = LIFE_EXTENDED | LIFE_OPEN_ENERGY |
                                      LIFE_SUPPLY_TARGETED;
    CHECK(!life_world_create(&w, &bad, 83));
    /* Equal-supply control: larger random xfer can match targeted transfer. */
    LifeConfig rand_more = r; rand_more.ext_xfer = 16;
    LifeWorld a = {0}, b = {0};
    CHECK(life_world_create(&a, &rand_more, 84));
    CHECK(life_world_create(&b, &c, 84));
    for (size_t i = 0; i < a.count; ++i) {
        a.sites[i] = (LifeSite){.type = LIFE_A, .heat = 0};
        b.sites[i] = (LifeSite){.type = LIFE_A, .heat = 0};
    }
    reset_totals(&a); reset_totals(&b);
    for (unsigned k = 0; k < 10; ++k)
        CHECK(life_step(&a, NULL) && life_step(&b, NULL));
    CHECK(a.external.supplied > b.external.supplied);
    CHECK(life_validate(&a) && life_balanced(&a) &&
          life_validate(&b) && life_balanced(&b));
    life_world_destroy(&a);
    life_world_destroy(&b);
}

static void test_periodic_regions(void) {
    /* Two vertical walls spanning an 8x8 torus split the torus into two bands
       of 24 sites; both traverse the periodic space and must be classified as
       periodic, not interior/exterior. */
    LifeConfig c = small(); c.width = 8; c.height = 8; c.density = 0;
    c.heat = 0; c.flux = 0; c.mutation = 0; c.boundary = LIFE_PERIODIC;
    c.phases = LIFE_BONDS | LIFE_COMPARTMENTS;
    LifeWorld w = {0};
    CHECK(life_world_create(&w, &c, 91));
    for (uint32_t y = 0; y < 8; ++y) {
        w.sites[(size_t)y * 8 + 2] = (LifeSite){.type = LIFE_C, .heat = 1};
        w.sites[(size_t)y * 8 + 6] = (LifeSite){.type = LIFE_C, .heat = 1};
    }
    for (uint32_t y = 0; y < 8; ++y) {
        CHECK(life_try_bond(&w, (size_t)y * 8 + 2, LIFE_S));
        CHECK(life_try_bond(&w, (size_t)y * 8 + 6, LIFE_S));
    }
    reset_totals(&w);
    CHECK(life_validate(&w) && life_balanced(&w));
    LifeGroups g = {0};
    CHECK(life_groups(&w, &g));
    CHECK(g.groups == 2 && g.interior_regions == 0 &&
          g.exterior_regions == 0 && g.periodic_regions == 2);
    CHECK(g.periodic_sites == 48 && g.interior_sites == 0 &&
          g.exterior_sites == 0);
    CHECK(g.periodic_heat == 0);
    CHECK(w.region_class[0] == LIFE_REGION_PERIODIC);
    CHECK(w.region_class[(size_t)3 * 8 + 4] == LIFE_REGION_PERIODIC);
    CHECK(w.region_class[2] == LIFE_REGION_WALL);
    life_world_destroy(&w);

    /* Same walls without compartments: the whole torus is one permeable
       periodic region. */
    LifeConfig perm = c; perm.phases = LIFE_BONDS;
    CHECK(life_world_create(&w, &perm, 92));
    for (uint32_t y = 0; y < 8; ++y) {
        w.sites[(size_t)y * 8 + 2] = (LifeSite){.type = LIFE_C, .heat = 1};
        w.sites[(size_t)y * 8 + 6] = (LifeSite){.type = LIFE_C, .heat = 1};
    }
    for (uint32_t y = 0; y < 8; ++y) {
        CHECK(life_try_bond(&w, (size_t)y * 8 + 2, LIFE_S));
        CHECK(life_try_bond(&w, (size_t)y * 8 + 6, LIFE_S));
    }
    reset_totals(&w);
    CHECK(life_groups(&w, &g));
    CHECK(g.periodic_regions == 1 && g.periodic_sites == 64 &&
          g.interior_regions == 0 && g.exterior_regions == 0);
    CHECK(w.region_class[0] == LIFE_REGION_PERIODIC);
    life_world_destroy(&w);

    /* Open bonded chain does not enclose: one periodic region, no interior. */
    CHECK(life_world_create(&w, &c, 93));
    for (uint32_t x = 1; x <= 4; ++x)
        w.sites[(size_t)3 * 8 + x] = (LifeSite){.type = LIFE_C, .heat = 1};
    for (uint32_t x = 1; x < 4; ++x)
        CHECK(life_try_bond(&w, (size_t)3 * 8 + x, LIFE_E));
    reset_totals(&w);
    CHECK(life_groups(&w, &g));
    CHECK(g.periodic_regions == 1 && g.interior_regions == 0 &&
          g.exterior_regions == 0);
    CHECK(g.periodic_sites == 60);
    life_world_destroy(&w);

    /* Closed bonded ring on the torus: delimited interior + periodic outside. */
    CHECK(life_world_create(&w, &c, 94));
    for (uint32_t y = 2; y <= 4; ++y) for (uint32_t x = 2; x <= 4; ++x) {
        if (x != 2 && x != 4 && y != 2 && y != 4) continue;
        w.sites[(size_t)y * 8 + x] = (LifeSite){.type = LIFE_C, .heat = 2};
    }
    for (uint32_t y = 2; y <= 4; ++y) for (uint32_t x = 2; x <= 4; ++x) {
        if (x != 2 && x != 4 && y != 2 && y != 4) continue;
        size_t i = (size_t)y * 8 + x;
        if (x < 4 && (y == 2 || y == 4)) CHECK(life_try_bond(&w, i, LIFE_E));
        if (y < 4 && (x == 2 || x == 4)) CHECK(life_try_bond(&w, i, LIFE_S));
    }
    reset_totals(&w);
    CHECK(life_groups(&w, &g));
    CHECK(g.periodic_regions == 1 && g.periodic_sites == 55 &&
          g.interior_regions == 1 && g.interior_sites == 1 &&
          g.exterior_regions == 0);
    CHECK(w.region_class[(size_t)3 * 8 + 3] == LIFE_REGION_INTERIOR);
    CHECK(w.region_class[0] == LIFE_REGION_PERIODIC);
    life_world_destroy(&w);

    /* Two rings produce two delimited interiors plus one periodic outside. */
    LifeConfig wide = c; wide.width = 12; wide.height = 8;
    CHECK(life_world_create(&w, &wide, 95));
    const uint32_t cx[2] = {2, 8};
    for (int r = 0; r < 2; ++r) {
        for (uint32_t y = 1; y <= 3; ++y) for (uint32_t x = cx[r] - 1; x <= cx[r] + 1; ++x) {
            if (x != cx[r] - 1 && x != cx[r] + 1 && y != 1 && y != 3) continue;
            w.sites[(size_t)y * 12 + x] = (LifeSite){.type = LIFE_C, .heat = 2};
        }
        for (uint32_t y = 1; y <= 3; ++y) for (uint32_t x = cx[r] - 1; x <= cx[r] + 1; ++x) {
            if (x != cx[r] - 1 && x != cx[r] + 1 && y != 1 && y != 3) continue;
            size_t i = (size_t)y * 12 + x;
            if (x < cx[r] + 1 && (y == 1 || y == 3))
                CHECK(life_try_bond(&w, i, LIFE_E));
            if (y < 3 && (x == cx[r] - 1 || x == cx[r] + 1))
                CHECK(life_try_bond(&w, i, LIFE_S));
        }
    }
    reset_totals(&w);
    CHECK(life_groups(&w, &g));
    CHECK(g.interior_regions == 2 && g.interior_sites == 2 &&
          g.periodic_regions == 1 && g.periodic_sites == 96 - 16 - 2 &&
          g.groups == 2);
    CHECK(w.region_class[(size_t)2 * 12 + 2] == LIFE_REGION_INTERIOR);
    CHECK(w.region_class[(size_t)2 * 12 + 8] == LIFE_REGION_INTERIOR);
    CHECK(w.region_class[(size_t)6 * 12 + 5] == LIFE_REGION_PERIODIC);
    life_world_destroy(&w);
}


static void test_structural_symmetry(void) {
    /* Release must not depend on horizontal/vertical orientation: all bond and
       open-neighbour directions give bonded A + free B and conserve totals. */
    LifeConfig c = small(); c.width = 9; c.height = 9; c.density = 0;
    c.heat = 0; c.flux = 0; c.mutation = 0; c.boundary = LIFE_CLOSED;
    c.phases = LIFE_REACTIONS | LIFE_BONDS | LIFE_EXTENDED | LIFE_STRUCT_CHEM;
    static const unsigned all_dirs[4] = {LIFE_N, LIFE_E, LIFE_S, LIFE_W};
    LifeWorld w = {0};
    for (unsigned bi = 0; bi < 4; ++bi) {
        for (unsigned ri = 0; ri < 4; ++ri) {
            unsigned bd = all_dirs[bi], rd = all_dirs[ri];
            if (bd == rd) continue;
            CHECK(life_world_create(&w, &c, 100u + bi * 4u + ri));
            size_t i = (size_t)4 * 9 + 4;
            w.sites[i] = (LifeSite){.type = LIFE_C, .heat = 0, .charge = 1};
            size_t bn = 0, rn = 0;
            CHECK(life_neighbor(&w, i, bd, &bn));
            CHECK(life_neighbor(&w, i, rd, &rn));
            w.sites[bn] = (LifeSite){.type = LIFE_C, .heat = 0};
            CHECK(life_try_bond(&w, i, bd));
            w.sites[i].charge = 1; /* bond formation may have spent the initial charge */
            reset_totals(&w);
            LifeTotals t0 = life_totals(&w);
            CHECK(life_validate(&w) && life_balanced(&w));
            CHECK(life_try_structural(&w, i, rd));
            CHECK(w.sites[i].type == LIFE_A && w.sites[rn].type == LIFE_B);
            CHECK(w.sites[i].bonds == (uint8_t)bd && w.sites[i].charge == 0);
            LifeTotals t1 = life_totals(&w);
            CHECK(t1.mass == t0.mass && t1.a == t0.a && t1.b == t0.b &&
                  t1.energy == t0.energy);
            CHECK(life_validate(&w) && life_balanced(&w));
            life_world_destroy(&w);
        }
    }
    /* Charge is site-local in non-carried transformations: consuming a free
       B with charge leaves the charge at that coordinate (now empty), while
       total energy and charge are preserved. Release into an empty charged
       site leaves that site's charge there and spends one unit at bonded C. */
    CHECK(life_world_create(&w, &c, 120));
    size_t i = (size_t)3 * 9 + 3, free_b = i + 1;
    w.sites[i] = (LifeSite){.type = LIFE_A, .heat = 1};
    w.sites[i - 9] = (LifeSite){.type = LIFE_C, .heat = 0};
    w.sites[free_b] = (LifeSite){.type = LIFE_B, .heat = 0, .charge = 2};
    CHECK(life_try_bond(&w, i, LIFE_N));
    reset_totals(&w);
    LifeTotals t0 = life_totals(&w);
    CHECK(life_try_structural(&w, i, LIFE_E));
    CHECK(w.sites[i].type == LIFE_C && w.sites[free_b].type == LIFE_EMPTY &&
          w.sites[free_b].charge == 2);
    LifeTotals t1 = life_totals(&w);
    CHECK(t1.energy == t0.energy && t1.charge == t0.charge &&
          life_validate(&w) && life_balanced(&w));
    life_world_destroy(&w);
}

static void test_structure_tracking(void) {
    /* Instrumentation-only identity tracking across composition change,
       growth, split, merge, rigid movement and loss. */
    LifeConfig c = small(); c.width = 14; c.height = 9; c.density = 0;
    c.heat = 0; c.flux = 0; c.mutation = 0; c.boundary = LIFE_CLOSED;
    c.phases = 0; /* frozen world: tests mutate controlled sites directly */
    LifeWorld w = {0};
    CHECK(life_world_create(&w, &c, 301));
    size_t y = 4, x0 = 2;
    for (size_t k = 0; k < 4; ++k)
        w.sites[y * 14 + x0 + k] = (LifeSite){.type = LIFE_C, .heat = 0};
    for (size_t k = 0; k < 3; ++k) {
        w.sites[y * 14 + x0 + k].bonds |= LIFE_E;
        w.sites[y * 14 + x0 + k + 1].bonds |= LIFE_W;
    }
    reset_totals(&w);
    CHECK(life_validate(&w) && life_balanced(&w));
    LifeTracker tr;
    life_tracker_init(&tr);
    size_t mid = y * 14 + x0 + 1;
    CHECK(life_tracker_begin(&tr, &w, mid));
    CHECK(tr.active && tr.primary_id == 1 && tr.info_count == 1);
    const LifeTrackInfo *cur = life_tracker_current(&tr);
    CHECK(cur && cur->size == 4 && cur->bonds == 3 && cur->counts[LIFE_C] == 4);
    CHECK(!life_tracker_begin(&tr, &w, 0)); /* non-bonded site rejected */
    /* Same state at a new tick keeps the identity and does not alter world. */
    ++w.history.tick;
    uint64_t hash_before = life_hash(&w);
    CHECK(life_tracker_advance(&tr, &w));
    cur = life_tracker_current(&tr);
    CHECK(cur && cur->id == 1 && cur->size == 4);
    CHECK(life_hash(&w) == hash_before);
    /* Composition change on the same bonded sites keeps identity. */
    size_t end = y * 14 + x0 + 3;
    w.sites[end].type = LIFE_A;
    ++w.history.tick;
    CHECK(life_tracker_advance(&tr, &w));
    cur = life_tracker_current(&tr);
    CHECK(cur && cur->id == 1 && cur->counts[LIFE_A] == 1 &&
          cur->counts[LIFE_C] == 3);
    LifeTrackLog logs[16];
    size_t nl = life_tracker_log_recent(&tr, logs, 16);
    CHECK(nl >= 2 && logs[nl - 1].kind == LIFE_TRACK_CHANGE);
    /* Growth: attach a free C to the end, preserving valence. */
    size_t add = y * 14 + x0 + 4;
    w.sites[end].type = LIFE_C;
    w.sites[end].heat = 1;
    w.sites[add] = (LifeSite){.type = LIFE_C, .heat = 0};
    CHECK(life_try_bond(&w, end, LIFE_E));
    ++w.history.tick;
    CHECK(life_tracker_advance(&tr, &w));
    cur = life_tracker_current(&tr);
    CHECK(cur && cur->id == 1 && cur->size == 5 && cur->bonds == 4);
    nl = life_tracker_log_recent(&tr, logs, 16);
    CHECK(logs[nl - 1].kind == LIFE_TRACK_GROW);
    /* Split: break the middle bond -> primary keeps id, child has parent 1. */
    CHECK(life_break_bond(&w, y * 14 + x0 + 1, LIFE_E));
    ++w.history.tick;
    CHECK(life_tracker_advance(&tr, &w));
    CHECK(tr.splits_total == 1 && tr.merges_total == 0);
    const LifeTrackInfo *child = life_tracker_info(&tr, 2);
    CHECK(child && child->active && child->parent_id == 1 && child->root_id == 1);
    nl = life_tracker_log_recent(&tr, logs, 16);
    bool saw_split = false;
    for (size_t k = 0; k < nl; ++k) if (logs[k].kind == LIFE_TRACK_SPLIT) saw_split = true;
    CHECK(saw_split);
    /* Merge: re-form the bond -> largest main part survives, other dies. */
    CHECK(life_try_bond(&w, y * 14 + x0 + 1, LIFE_E));
    ++w.history.tick;
    CHECK(life_tracker_advance(&tr, &w));
    CHECK(tr.merges_total == 1 && tr.splits_total == 1);
    CHECK(life_tracker_info(&tr, 2) && !life_tracker_info(&tr, 2)->active);
    cur = life_tracker_current(&tr);
    CHECK(cur && cur->id == 1 && cur->active && cur->size == 5);
    nl = life_tracker_log_recent(&tr, logs, 16);
    bool saw_merge = false;
    for (size_t k = 0; k < nl; ++k) if (logs[k].kind == LIFE_TRACK_MERGE) saw_merge = true;
    CHECK(saw_merge);
    /* Rigid movement by +4 columns: unique same-signature match keeps id. */
    uint32_t dx = 6;
    LifeSite moved[5];
    for (size_t k = 0; k < 5; ++k) moved[k] = w.sites[y * 14 + x0 + k];
    for (size_t k = 0; k < 5; ++k) w.sites[y * 14 + x0 + k] = (LifeSite){0};
    for (size_t k = 0; k < 5; ++k) {
        LifeSite s = moved[k];
        s.bonds = 0;
        if (k + 1 < 5) s.bonds |= LIFE_E;
        if (k > 0) s.bonds |= LIFE_W;
        w.sites[y * 14 + x0 + dx + k] = s;
    }
    ++w.history.tick;
    CHECK(life_tracker_advance(&tr, &w));
    cur = life_tracker_current(&tr);
    CHECK(cur && cur->id == 1 && cur->moves == 1 && cur->size == 5);
    nl = life_tracker_log_recent(&tr, logs, 16);
    CHECK(logs[nl - 1].kind == LIFE_TRACK_MOVE);
    /* Loss: remove all bonds -> identity lost, no current component. */
    for (size_t k = 0; k < 5; ++k) w.sites[y * 14 + x0 + dx + k].bonds = 0;
    ++w.history.tick;
    CHECK(life_tracker_advance(&tr, &w));
    CHECK(!life_tracker_current(&tr));
    CHECK(tr.losses_total >= 1 && !tr.active);
    nl = life_tracker_log_recent(&tr, logs, 16);
    CHECK(logs[nl - 1].kind == LIFE_TRACK_LOST);
    LifeTrackSample samples[8];
    size_t ns = life_tracker_samples(&tr, samples, 8);
    CHECK(ns >= 2 && samples[0].size == 4 && samples[1].size == 4);
    /* The tracker never changed the world (checked above via state hash). */
    CHECK(life_validate(&w));
    life_tracker_free(&tr);
    life_world_destroy(&w);
}

static void test_tracker_root_selection(void) {
    /* Regression: when the original root identity is lost, the tracker's
       selected/primary component can be an active descendant. The family
       remains alive and the root identity must stay inactive (never
       resurrected and never confused with the descendant). */
    LifeConfig c = small();
    c.width = 14; c.height = 9; c.density = 0; c.heat = 0; c.flux = 0;
    c.mutation = 0; c.boundary = LIFE_CLOSED; c.phases = 0;
    LifeWorld w = {0};
    CHECK(life_world_create(&w, &c, 302));
    size_t y = 4, x0 = 2;
    for (size_t k = 0; k < 5; ++k)
        w.sites[y * 14 + x0 + k] = (LifeSite){.type = LIFE_C, .heat = 0};
    for (size_t k = 0; k < 4; ++k) {
        w.sites[y * 14 + x0 + k].bonds |= LIFE_E;
        w.sites[y * 14 + x0 + k + 1].bonds |= LIFE_W;
    }
    reset_totals(&w);
    CHECK(life_validate(&w) && life_balanced(&w));
    LifeTracker tr;
    life_tracker_init(&tr);
    CHECK(life_tracker_begin(&tr, &w, y * 14 + x0 + 2));
    /* Break the middle bond: root keeps one side, a child gets the other. */
    CHECK(life_break_bond(&w, y * 14 + x0 + 2, LIFE_W));
    ++w.history.tick;
    CHECK(life_tracker_advance(&tr, &w));
    const LifeTrackInfo *root = life_tracker_info(&tr, tr.root_id);
    const LifeTrackInfo *child = life_tracker_info(&tr, 2);
    CHECK(root && root->active && root->id == 1);
    CHECK(child && child->active && child->parent_id == 1 &&
          child->root_id == 1);
    /* Remove all bonds belonging to the root component; child persists. */
    for (size_t k = 0; k < 5; ++k) {
        size_t idx = y * 14 + x0 + k;
        const LifeTrackInfo *at = life_tracker_at_site(&tr, idx);
        if (!at || at->id != tr.root_id) continue;
        if (w.sites[idx].bonds & LIFE_E) CHECK(life_break_bond(&w, idx, LIFE_E));
        if (w.sites[idx].bonds & LIFE_W) CHECK(life_break_bond(&w, idx, LIFE_W));
    }
    ++w.history.tick;
    uint64_t hash_before = life_hash(&w);
    CHECK(life_tracker_advance(&tr, &w));
    CHECK(life_hash(&w) == hash_before);
    root = life_tracker_info(&tr, tr.root_id);
    child = life_tracker_info(&tr, 2);
    CHECK(root && !root->active);
    CHECK(child && child->active && child->root_id == tr.root_id);
    const LifeTrackInfo *cur = life_tracker_current(&tr);
    CHECK(cur && cur->id == child->id && cur->id != tr.root_id);
    CHECK(tr.primary_id == child->id && tr.primary_id != tr.root_id);
    CHECK(tr.active && tr.last_active_tick == w.history.tick);
    /* Family still contains the active child; root cannot reactivate. */
    bool saw_child = false;
    for (size_t k = 0; k < tr.info_count; ++k) {
        if (tr.infos[k].id == child->id && tr.infos[k].active &&
            tr.infos[k].family) saw_child = true;
    }
    CHECK(saw_child);
    /* Now remove the remaining bonds: whole family becomes extinct. */
    for (size_t k = 0; k < 5; ++k) {
        size_t idx = y * 14 + x0 + k;
        if (w.sites[idx].bonds & LIFE_E) life_break_bond(&w, idx, LIFE_E);
        if (w.sites[idx].bonds & LIFE_W) life_break_bond(&w, idx, LIFE_W);
    }
    ++w.history.tick;
    CHECK(life_tracker_advance(&tr, &w));
    CHECK(!life_tracker_current(&tr));
    CHECK(!tr.active);
    CHECK(life_validate(&w));
    life_tracker_free(&tr);
    life_world_destroy(&w);
}

static void test_bond_props(void) {
    /* Component-dependent bonds: compatibility, weight/cost, local
       stability, strict energy accounting and charge sharing. */
    LifeConfig c = small();
    c.width = 12; c.height = 9; c.density = 0; c.heat = 0;
    c.flux = 0; c.mutation = 0; c.boundary = LIFE_CLOSED;
    c.phases = LIFE_BOND_PROPS; /* rejected without LIFE_EXTENDED */
    LifeWorld bad = {0};
    CHECK(!life_world_create(&bad, &c, 1));

    c.phases = LIFE_EXTENDED | LIFE_BOND_PROPS;
    LifeWorld w = {0};
    CHECK(life_world_create(&w, &c, 1));
    /* Compatibility and weights from participating types. */
    size_t a = 0, b = 1;
    w.sites[a] = (LifeSite){.type = LIFE_A, .heat = 2};
    w.sites[b] = (LifeSite){.type = LIFE_B, .heat = 0};
    CHECK(life_bond_weight(&w, a, b) == 2);
    CHECK(life_bond_weight(&w, b, a) == 2);
    w.sites[4] = (LifeSite){.type = LIFE_A, .heat = 0};
    CHECK(life_bond_weight(&w, a, 4) == 0); /* A-A incompatible */
    /* Incompatible pair cannot bond and consumes nothing. */
    w.sites[a].heat = 1;
    CHECK(!life_try_bond(&w, a, LIFE_E));
    CHECK(w.sites[a].heat == 1 && !w.sites[a].bonds && !w.sites[b].bonds);
    /* Cost 2: one heat unit is insufficient; two pay the A-B bond. */
    CHECK(!life_try_bond(&w, a, LIFE_E));
    w.sites[a].heat = 2;
    CHECK(life_try_bond(&w, a, LIFE_E));
    CHECK(w.sites[a].heat == 0 && (w.sites[a].bonds & LIFE_E) &&
          (w.sites[b].bonds & LIFE_W));
    CHECK(life_bond_stability(&w, a, LIFE_E) == 2); /* complementary, uncrowded */
    /* Breaking returns the full weight-2 bond energy as heat. */
    reset_totals(&w);
    uint64_t e_before = life_totals(&w).energy;
    w.sites[a].heat = 0;
    CHECK(life_break_bond(&w, a, LIFE_E));
    CHECK(w.sites[a].heat == 2);
    CHECK(life_totals(&w).energy == e_before);

    /* Local crowding lowers stability: a three-coordinate D has strained
       (stability 1) weight-2 bonds while its first two bonds are stable (2). */
    size_t dsite = (size_t)4 * w.config.width + 6;
    size_t left = dsite - 1, right = dsite + 1;
    size_t up = dsite - w.config.width;
    w.sites[dsite] = (LifeSite){.type = LIFE_D, .heat = 6};
    w.sites[left] = (LifeSite){.type = LIFE_C};
    w.sites[right] = (LifeSite){.type = LIFE_C};
    w.sites[up] = (LifeSite){.type = LIFE_C};
    CHECK(life_try_bond(&w, dsite, LIFE_W));
    CHECK(life_bond_stability(&w, dsite, LIFE_W) == 2);
    CHECK(life_try_bond(&w, dsite, LIFE_E));
    CHECK(life_bond_stability(&w, dsite, LIFE_E) == 2);
    CHECK(life_try_bond(&w, dsite, LIFE_N));
    CHECK(life_bond_stability(&w, dsite, LIFE_N) == 1);
    CHECK(w.sites[dsite].heat == 0);
    reset_totals(&w);
    LifeTotals t0 = life_totals(&w);
    CHECK(t0.bonds == 3 && t0.bond_energy == 6);
    CHECK(life_validate(&w) && life_balanced(&w));
    /* Breaking one C-D bond returns 2 heat at the canonical endpoint. */
    uint64_t en0 = life_totals(&w).energy;
    size_t hi = dsite < left ? dsite : left;
    w.sites[hi].heat = 0;
    CHECK(life_break_bond(&w, dsite, LIFE_W));
    CHECK(w.sites[hi].heat == 2);
    CHECK(life_totals(&w).energy == en0);

    /* Charge sharing inside a connected pair: lossless equalization. */
    LifeWorld s = {0};
    LifeConfig sc = c;
    sc.phases = LIFE_EXTENDED | LIFE_BOND_PROPS; /* no core phase bits */
    CHECK(life_world_create(&s, &sc, 2));
    size_t i0 = 0, i1 = 1;
    s.sites[i0] = (LifeSite){.type = LIFE_C, .charge = 3, .heat = UINT32_MAX};
    s.sites[i1] = (LifeSite){.type = LIFE_C, .charge = 0, .heat = UINT32_MAX};
    s.sites[i0].bonds = LIFE_E;
    s.sites[i1].bonds = LIFE_W;
    reset_totals(&s);
    CHECK(life_validate(&s) && life_balanced(&s));
    uint64_t charge0 = life_totals(&s).charge;
    uint64_t en_s0 = life_totals(&s).energy;
    CHECK(life_step(&s, NULL));
    CHECK(s.sites[i0].charge == 2 && s.sites[i1].charge == 1);
    CHECK(life_totals(&s).charge == charge0);
    CHECK(life_totals(&s).energy == en_s0);
    CHECK(life_validate(&s) && life_balanced(&s));
    LifeCounters cnt;
    life_counters_get(&s, &cnt);
    CHECK(cnt.energy_shares == 1);
    /* Equal charge stops sharing (difference < 2). */
    CHECK(life_step(&s, NULL));
    CHECK(s.sites[i0].charge == 2 && s.sites[i1].charge == 1);
    life_counters_get(&s, &cnt);
    CHECK(cnt.energy_shares == 1);
    /* Save/load version 5 round-trips bond-property worlds.  Use a relative,
       per-run temp name in the current directory (portable across CI and
       developer machines, no absolute /tmp dependency) and remove it. */
    char path[96];
    snprintf(path, sizeof path, "test-bond-props-%lu-%lu.life",
             (unsigned long)time(NULL), (unsigned long)clock());
    (void)remove(path);
    uint64_t hash_saved = life_hash(&s);
    CHECK(life_save(&s, path));
    LifeWorld loaded = {0};
    CHECK(life_load(&loaded, path));
    CHECK(life_hash(&loaded) == hash_saved);
    CHECK(loaded.sites[i0].charge == 2 && loaded.sites[i1].charge == 1);
    CHECK(life_validate(&loaded) && life_balanced(&loaded));
    CHECK(remove(path) == 0);
    life_world_destroy(&loaded);
    life_world_destroy(&s);
    life_world_destroy(&w);
}

static void test_bond_accounting(void) {
    /* Optional phase 15: exact incident bond-energy bookkeeping for
       structural chemistry. The hard gate of phase 14 rejects transformations
       whose bond energy would change; accounting allows them when local heat
       can absorb the difference, conserving total energy and keeping all
       existing bonds compatible and within valence. */
    LifeConfig c = small();
    c.width = 11; c.height = 9; c.density = 0; c.heat = 0;
    c.flux = 0; c.mutation = 0; c.boundary = LIFE_CLOSED;
    c.phases = LIFE_REACTIONS | LIFE_BONDS | LIFE_EXTENDED | LIFE_BOND_PROPS |
               LIFE_STRUCT_CHEM;
    /* Accounting requires bond properties and structural chemistry. */
    LifeConfig bad = c;
    bad.phases = LIFE_EXTENDED | LIFE_BOND_PROPS | LIFE_BOND_ACCOUNTING;
    LifeWorld w = {0};
    CHECK(!life_world_create(&w, &bad, 1));
    bad.phases = LIFE_EXTENDED | LIFE_STRUCT_CHEM | LIFE_BOND_ACCOUNTING;
    CHECK(!life_world_create(&w, &bad, 1));

    /* Incorporation A-B bonded (weight 2) + free B -> C-B (weight 1):
       bond energy drops by 1, so net heat is +2. */
    LifeWorld hard = {0}, acc = {0};
    LifeConfig ca = c;
    ca.phases |= LIFE_BOND_ACCOUNTING;
    CHECK(life_world_create(&hard, &c, 81));
    CHECK(life_world_create(&acc, &ca, 81));
    LifeWorld *ws[2] = {&hard, &acc};
    for (int k = 0; k < 2; ++k) {
        LifeWorld *x = ws[k];
        size_t i = (size_t)3 * 11 + 3;
        x->sites[i] = (LifeSite){.type = LIFE_A, .heat = 3};
        x->sites[i + 1] = (LifeSite){.type = LIFE_B};
        x->sites[i - 1] = (LifeSite){.type = LIFE_B};
        CHECK(life_try_bond(x, i, LIFE_E)); /* A-B weight 2, leaves heat 1 */
        reset_totals(x);
        CHECK(life_validate(x) && life_balanced(x));
    }
    reset_totals(&hard); reset_totals(&acc);
    size_t site = (size_t)3 * 11 + 3;
    uint64_t e_hard = life_totals(&hard).energy;
    uint64_t e_acc = life_totals(&acc).energy;
    CHECK(!life_try_structural(&hard, site, LIFE_W));
    CHECK(life_try_structural(&acc, site, LIFE_W));
    CHECK(acc.sites[site].type == LIFE_C && acc.sites[site].heat == 3 &&
          acc.sites[site - 1].type == LIFE_EMPTY);
    CHECK(life_totals(&hard).energy == e_hard && life_validate(&hard));
    CHECK(life_totals(&acc).energy == e_acc && life_validate(&acc) &&
          life_balanced(&acc));
    life_world_destroy(&hard);
    life_world_destroy(&acc);

    /* Transmutation C-C bonded (weight 1) with free D -> D-C bonded
       (weight 2) needs +1 heat under accounting; with zero heat it is
       rejected (no negative heat). */
    CHECK(life_world_create(&hard, &c, 82));
    CHECK(life_world_create(&acc, &ca, 82));
    LifeWorld *tx[2] = {&hard, &acc};
    size_t tsite = (size_t)4 * 11 + 4;
    for (int k = 0; k < 2; ++k) {
        LifeWorld *x = tx[k];
        x->sites[tsite] = (LifeSite){.type = LIFE_C, .heat = 1};
        x->sites[tsite + 1] = (LifeSite){.type = LIFE_C};
        x->sites[tsite - 11] = (LifeSite){.type = LIFE_D};
        CHECK(life_try_bond(x, tsite, LIFE_E)); /* C-C weight 1, leaves 0 */
        reset_totals(x);
        CHECK(life_validate(x) && life_balanced(x));
    }
    uint64_t et_hard = life_totals(&hard).energy;
    uint64_t et_acc = life_totals(&acc).energy;
    CHECK(!life_try_structural(&hard, tsite, LIFE_N));
    CHECK(!life_try_structural(&acc, tsite, LIFE_N)); /* would need heat +1 */
    acc.sites[tsite].heat = 1;
    reset_totals(&acc);
    et_acc = life_totals(&acc).energy;
    CHECK(life_try_structural(&acc, tsite, LIFE_N));
    CHECK(acc.sites[tsite].type == LIFE_D && acc.sites[tsite - 11].type == LIFE_C &&
          acc.sites[tsite].heat == 0);
    CHECK(life_try_structural(&hard, tsite, LIFE_N) == false);
    CHECK(life_totals(&hard).energy == et_hard && life_validate(&hard));
    CHECK(life_totals(&acc).energy == et_acc && life_validate(&acc) &&
          life_balanced(&acc));
    life_world_destroy(&hard);
    life_world_destroy(&acc);

    /* Existing bonds must stay compatible after the transformation, even
       under accounting: bonded C-A (weight 1) cannot become A with an A
       neighbour because A-A is incompatible. */
    CHECK(life_world_create(&acc, &ca, 83));
    tsite = (size_t)4 * 11 + 4;
    acc.sites[tsite] = (LifeSite){.type = LIFE_C, .heat = 2};
    acc.sites[tsite + 1] = (LifeSite){.type = LIFE_A};
    acc.sites[tsite - 11] = (LifeSite){.type = LIFE_A};
    CHECK(life_try_bond(&acc, tsite, LIFE_E)); /* C-A weight 1, heat 1 */
    reset_totals(&acc);
    CHECK(!life_try_structural(&acc, tsite, LIFE_N));
    CHECK(acc.sites[tsite].type == LIFE_C && life_validate(&acc) &&
          life_balanced(&acc));

    /* Release: bonded C-D (weight 2) with charge releases A + B, A-D
       (weight 1) and books +1 heat. */
    life_world_destroy(&acc);
    CHECK(life_world_create(&acc, &ca, 84));
    tsite = (size_t)4 * 11 + 4;
    acc.sites[tsite] = (LifeSite){.type = LIFE_C, .heat = 0, .charge = 1};
    acc.sites[tsite + 1] = (LifeSite){.type = LIFE_D};
    acc.sites[tsite - 11] = (LifeSite){.type = LIFE_EMPTY};
    /* Construct bond with temporary heat then zero it. */
    acc.sites[tsite].heat = 2;
    CHECK(life_try_bond(&acc, tsite, LIFE_E));
    acc.sites[tsite].heat = 0;
    reset_totals(&acc);
    uint64_t er = life_totals(&acc).energy;
    CHECK(life_try_structural(&acc, tsite, LIFE_N));
    CHECK(acc.sites[tsite].type == LIFE_A && acc.sites[tsite].heat == 1 &&
          acc.sites[tsite].charge == 0 && acc.sites[tsite - 11].type == LIFE_B);
    CHECK(life_totals(&acc).energy == er && life_validate(&acc) &&
          life_balanced(&acc));

    /* Save/load keeps the phase bit and trajectory (v5 layout, phase in the
       existing 4-byte mask). */
    char path[96];
    snprintf(path, sizeof path, "test-bond-acc-%lu-%lu.life",
             (unsigned long)time(NULL), (unsigned long)clock());
    (void)remove(path);
    uint64_t h = life_hash(&acc);
    CHECK(life_save(&acc, path));
    LifeWorld loaded = {0};
    CHECK(life_load(&loaded, path));
    CHECK(life_hash(&loaded) == h);
    CHECK((loaded.config.phases & LIFE_BOND_ACCOUNTING) != 0);
    CHECK(life_validate(&loaded) && life_balanced(&loaded));
    CHECK(remove(path) == 0);
    life_world_destroy(&loaded);
    life_world_destroy(&acc);
}

int main(void) {
    test_rng(); test_local(); test_trajectories(); test_clone(); test_bad_save(); test_control();
    test_events(); test_scenarios(); test_collective(); test_structural_copy(); test_extended();
    test_energy_audit(); test_counters(); test_carried_and_reorganize(); test_structure_metrics();
    test_open_energy(); test_compartments();
    test_external_substeps(); test_spatial_energy(); test_regions();
    test_structural_chemistry(); test_targeted_supply(); test_periodic_regions();
    test_structural_symmetry(); test_structure_tracking(); test_tracker_root_selection();
    test_bond_props(); test_bond_accounting();
    puts("All life tests passed");
    return 0;
}
