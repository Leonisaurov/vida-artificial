#include "life.h"
#include "life_scenario.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdio.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"%s:%d %s (%s)\n",__FILE__,__LINE__,#x,SDL_GetError()); return 1; } } while (0)
static bool key(SDL_Keycode code) {
    SDL_Event e;
    SDL_zero(e);
    e.type=SDL_EVENT_KEY_DOWN;
    e.key.key=code;
    return SDL_PushEvent(&e);
}
static bool quit_event(void) {
    SDL_Event e;
    SDL_zero(e);
    e.type=SDL_EVENT_QUIT;
    return SDL_PushEvent(&e);
}
static bool motion_event(float x, float y) {
    SDL_Event e;
    SDL_zero(e);
    e.type=SDL_EVENT_MOUSE_MOTION;
    e.motion.x=x; e.motion.y=y;
    return SDL_PushEvent(&e);
}
extern int life_ui_test_state(void);
static bool button_event(SDL_EventType type, float x, float y) {
    SDL_Event e;
    SDL_zero(e);
    e.type=type;
    e.button.button=SDL_BUTTON_LEFT;
    e.button.down=(type==SDL_EVENT_MOUSE_BUTTON_DOWN);
    e.button.x=x; e.button.y=y;
    return SDL_PushEvent(&e);
}
int main(int argc, char **argv) {
    (void)argc; (void)argv;
    LifeConfig c=life_default_config();
    c.width=16; c.height=16;
    LifeWorld a={0},b={0};
    CHECK(life_world_create(&a,&c,42));
    CHECK(life_world_create(&b,&c,42));
    CHECK(SDL_Init(SDL_INIT_VIDEO));
    CHECK(key(SDLK_SPACE));
    CHECK(key(SDLK_RIGHT));
    CHECK(key(SDLK_2));
    CHECK(key(SDLK_3));
    CHECK(key(SDLK_4));
    LifeUiOptions options={0};
    options.fps=60; options.software=true; options.frame_limit=2;
    CHECK(life_ui(&a,&options)==0);
    CHECK(life_step(&b,NULL));
    CHECK(a.history.tick==1 && life_hash(&a)==life_hash(&b));
    life_world_destroy(&a); life_world_destroy(&b);

    /* Paused UI interactions (hover, zoom, views, fit) do not mutate the world. */
    CHECK(life_world_create(&a,&c,42));
    CHECK(life_world_create(&b,&c,42));
    CHECK(SDL_Init(SDL_INIT_VIDEO));
    CHECK(key(SDLK_SPACE)); /* pause from the running start */
    CHECK(motion_event(200.0f,200.0f));
    CHECK(key(SDLK_1)); CHECK(key(SDLK_2)); CHECK(key(SDLK_3)); CHECK(key(SDLK_4));
    CHECK(key(SDLK_5));
    CHECK(key(SDLK_M)); CHECK(key(SDLK_M));
    CHECK(key(SDLK_F));
    CHECK(key(SDLK_EQUALS)); CHECK(key(SDLK_MINUS));
    SDL_Event wheel;
    SDL_zero(wheel);
    wheel.type=SDL_EVENT_MOUSE_WHEEL;
    wheel.wheel.y=1.0f; wheel.wheel.mouse_x=220.0f; wheel.wheel.mouse_y=220.0f;
    CHECK(SDL_PushEvent(&wheel));
    options.frame_limit=3;
    CHECK(life_ui(&a,&options)==0);
    CHECK(a.history.tick==0 && life_hash(&a)==life_hash(&b) &&
          life_validate(&a) && life_balanced(&a));
    life_world_destroy(&a); life_world_destroy(&b);

    /* Scenario picker replaces the world deterministically and closes on quit. */
    CHECK(life_world_create(&a,&c,42));
    CHECK(SDL_Init(SDL_INIT_VIDEO));
    CHECK(key(SDLK_2)); /* segundo escenario: reacción */
    CHECK(quit_event());
    LifeUiOptions picker={0};
    picker.fps=60; picker.software=true; picker.frame_limit=0;
    CHECK(life_ui(&a,&picker)==0);
    CHECK(a.config.width==24 && a.config.height==16 && a.history.seed==11);
    CHECK(a.history.tick==0 && a.config.mode==LIFE_DISPERSED);
    CHECK(life_validate(&a) && life_balanced(&a));
    life_world_destroy(&a);

    /* Keyboard focus: Tab selects the first picker card, Enter opens it. */
    CHECK(life_world_create(&a,&c,42));
    CHECK(SDL_Init(SDL_INIT_VIDEO));
    CHECK(key(SDLK_TAB));
    CHECK(key(SDLK_RETURN));
    CHECK(quit_event());
    LifeUiOptions keyboard={0};
    keyboard.fps=60; keyboard.software=true; keyboard.frame_limit=0;
    CHECK(life_ui(&a,&keyboard)==0);
    CHECK(a.config.width==28 && a.config.height==20 && a.history.seed==7);
    CHECK(a.history.tick==0 && life_validate(&a) && life_balanced(&a));
    life_world_destroy(&a);

    /* Simulated mouse click on picker card 1 must really select scenario 0. */
    CHECK(life_world_create(&a,&c,42));
    CHECK(SDL_Init(SDL_INIT_VIDEO));
    CHECK(button_event(SDL_EVENT_MOUSE_BUTTON_DOWN, 300.0f, 180.0f));
    CHECK(button_event(SDL_EVENT_MOUSE_BUTTON_UP, 300.0f, 180.0f));
    CHECK(quit_event());
    LifeUiOptions click_picker={0};
    click_picker.fps=60; click_picker.software=true; click_picker.frame_limit=0;
    CHECK(life_ui(&a,&click_picker)==0);
    CHECK(a.config.width==28 && a.config.height==20 && a.history.seed==7);
    CHECK(a.history.tick==0 && life_validate(&a) && life_balanced(&a));
    life_world_destroy(&a);

    /* Simulated mouse click on the Paso button advances exactly one step. */
    LifeWorld clicked={0}, click_ref={0};
    CHECK(life_scenario_create(&clicked,1));
    CHECK(life_scenario_create(&click_ref,1));
    CHECK(SDL_Init(SDL_INIT_VIDEO));
    CHECK(button_event(SDL_EVENT_MOUSE_BUTTON_DOWN, 128.0f, 74.0f));
    CHECK(button_event(SDL_EVENT_MOUSE_BUTTON_UP, 128.0f, 74.0f));
    CHECK(quit_event());
    LifeUiOptions click_step={0};
    click_step.fps=60; click_step.software=true; click_step.frame_limit=0;
    click_step.scenario_id="reaccion";
    CHECK(life_ui(&clicked,&click_step)==0);
    CHECK(life_step(&click_ref,NULL));
    CHECK(clicked.history.tick==1 && life_hash(&clicked)==life_hash(&click_ref) &&
          life_validate(&clicked) && life_balanced(&clicked));
    life_world_destroy(&clicked); life_world_destroy(&click_ref);

    /* Tab x5 reaches Paso in the scenario; Enter advances exactly one step. */
    LifeWorld sc={0}, ref={0};
    CHECK(life_scenario_create(&sc,1));
    CHECK(life_scenario_create(&ref,1));
    CHECK(SDL_Init(SDL_INIT_VIDEO));
    for (int i=0;i<5;++i) CHECK(key(SDLK_TAB));
    CHECK(key(SDLK_RETURN));
    CHECK(quit_event());
    keyboard.scenario_id="reaccion";
    CHECK(life_ui(&sc,&keyboard)==0);
    CHECK(life_step(&ref,NULL));
    CHECK(sc.history.tick==1 && life_hash(&sc)==life_hash(&ref) &&
          life_validate(&sc) && life_balanced(&sc));
    life_world_destroy(&sc); life_world_destroy(&ref);

    /* Keyboard path to the experimental universe: Right switches tab, Tab
       reaches the chemistry toggle and "Crear universo", Enter activates. */
    CHECK(life_world_create(&a,&c,42));
    CHECK(SDL_Init(SDL_INIT_VIDEO));
    CHECK(key(SDLK_RIGHT));
    for (int i=0;i<5;++i) CHECK(key(SDLK_TAB));
    CHECK(key(SDLK_RETURN)); /* Química: Base -> Extendida */
    for (int i=0;i<3;++i) CHECK(key(SDLK_TAB));
    CHECK(key(SDLK_RETURN)); /* Crear universo */
    CHECK(quit_event());
    LifeUiOptions lab={0};
    lab.fps=60; lab.software=true; lab.frame_limit=0;
    CHECK(life_ui(&a,&lab)==0);
    CHECK(a.config.width==64 && a.config.height==64 && a.config.density==450 &&
          a.config.heat==12 && a.config.mode==LIFE_DISPERSED &&
          (a.config.phases & LIFE_EXTENDED) && (a.config.phases & LIFE_ALL)==LIFE_ALL);
    CHECK(a.history.seed==20260000 && a.history.tick==0 &&
          life_validate(&a) && life_balanced(&a) && life_totals(&a).d==0);
    life_world_destroy(&a);

    /* Pestaña Estructura: seleccionar un grupo enlazado, activar el
       seguimiento y avanzar un paso sin alterar el mundo ni la semilla.
       El panel lateral queda a la derecha; el centro del mapa corresponde al
       centro del mundo 16x16. */
    {
        LifeConfig tc = life_default_config();
        tc.width = 16; tc.height = 16; tc.density = 0; tc.heat = 0;
        tc.mutation = 0;
        LifeWorld u = {0}, ref = {0};
        CHECK(life_world_create(&u, &tc, 77));
        CHECK(life_world_create(&ref, &tc, 77));
        for (int j = 0; j < 2; ++j) {
            LifeWorld *w = j ? &ref : &u;
            size_t i0 = 8u * tc.width + 8u, i1 = 8u * tc.width + 9u;
            w->sites[i0].type = LIFE_A; w->sites[i0].heat = 1;
            w->sites[i1].type = LIFE_B;
            CHECK(life_try_bond(w, i0, LIFE_E));
            LifeTotals t = life_totals(w);
            w->history.initial_energy = t.energy;
            w->history.initial_mass = t.mass;
            w->history.initial_a = t.a;
            w->history.initial_b = t.b;
            CHECK(life_validate(w) && life_balanced(w));
        }
        CHECK(SDL_Init(SDL_INIT_VIDEO));
        CHECK(key(SDLK_SPACE)); /* pausa */
        CHECK(button_event(SDL_EVENT_MOUSE_BUTTON_DOWN, 520.0f, 475.0f));
        CHECK(button_event(SDL_EVENT_MOUSE_BUTTON_UP, 520.0f, 475.0f));
        CHECK(key(SDLK_G)); /* seleccionar grupo enlazado y seguirlo */
        CHECK(key(SDLK_T)); /* abrir pestaña Estructura */
        CHECK(key(SDLK_RIGHT)); /* un paso con seguimiento activo */
        CHECK(quit_event());
        LifeUiOptions track_opt = {0};
        track_opt.fps = 60; track_opt.software = true; track_opt.frame_limit = 4;
        CHECK(life_ui(&u, &track_opt) == 0);
        int state = life_ui_test_state();
        CHECK((state & 1) && (state & 2) && (state & 4) && (state & 8));
        CHECK(life_step(&ref, NULL));
        CHECK(u.history.tick == 1 && life_hash(&u) == life_hash(&ref) &&
              life_validate(&u) && life_balanced(&u));
        life_world_destroy(&u); life_world_destroy(&ref);
    }
    puts("SDL input, step, pause-read-only, picker and keyboard focus tests passed");
    return 0;
}
