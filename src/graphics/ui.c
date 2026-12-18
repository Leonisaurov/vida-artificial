#include "life.h"
#include "life_track.h"
#include "life_view.h"
#include "life_scenario.h"
#include "life_camera.h"

#include <SDL3/SDL.h>
#ifdef LIFE_TTF
#include <SDL3_ttf/SDL_ttf.h>
#endif
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ==========================================================================
 * Constants and small types
 * ========================================================================== */

#define UI_MAX_BUTTONS 40
#define UI_MAX_EFFECTS 160
#define UI_EVENT_BUFFER 32
#define UI_POLL_BATCH 256
#define UI_MAX_EVENTS_SHOWN 24
#define UI_MAX_PICKER_CARDS 24
#define UI_HISTORY_SAMPLES 240
#define UI_PI 3.14159265358979323846

typedef enum {
    BTN_PLAY = 1, BTN_STEP, BTN_RESTART, BTN_SLOW, BTN_FAST,
    BTN_SCENARIOS, BTN_HELP, BTN_PANEL, BTN_SAVE,
    BTN_VIEW0, BTN_VIEW1, BTN_VIEW2, BTN_VIEW3, BTN_VIEW4,
    BTN_TAB_ACT, BTN_TAB_DET, BTN_TAB_GRAPH, BTN_TAB_TRACK, BTN_GRAPH_MODE,
    BTN_GROUP_SELECT, BTN_GROUP_CLEAR,
    BTN_PICKER_CLOSE, BTN_HELP_CLOSE, BTN_GUIDE_HIDE, BTN_GUIDE_SHOW,
    BTN_PICKER_GUIDED, BTN_PICKER_LAB, BTN_LAB_DENSITY, BTN_LAB_HEAT,
    BTN_LAB_CHEM, BTN_LAB_SEED_MINUS, BTN_LAB_SEED_PLUS, BTN_LAB_CREATE,
    BTN_LAB_SUPPLY, BTN_LAB_COLLECTIVE, BTN_LAB_REORG, BTN_LAB_COMPART,
    BTN_LAB_SPATIAL, BTN_LAB_COPY, BTN_LAB_STRUCTCHEM, BTN_LAB_TARGETED
} ButtonId;

typedef struct {
    int id;
    SDL_FRect r;
    const char *label;
    const char *tip;
    const char *key;
    bool active;
    bool disabled;
    bool segment;
} UiButton;

typedef struct {
    SDL_FRect topbar, map, panel, status;
    SDL_FRect btn_play, btn_step, btn_restart, btn_slow, btn_fast, speed_pill;
    SDL_FRect view_btns[5];
    SDL_FRect picker_panel, help_panel, picker_close, help_close;
    SDL_FRect picker_tabs[2];
    SDL_FRect picker_cards[UI_MAX_PICKER_CARDS];
    int picker_scenario[UI_MAX_PICKER_CARDS];
    int picker_card_count;
    SDL_FRect lab_panel, lab_density, lab_heat, lab_chem;
    SDL_FRect lab_seed_minus, lab_seed_plus, lab_seed_display, lab_create;
    SDL_FRect lab_supply, lab_collective, lab_reorg, lab_compart, lab_spatial, lab_copy;
    SDL_FRect lab_structchem, lab_targeted;
    SDL_FRect tab_act, tab_det, tab_graph, tab_track, graph_toggle;
    SDL_FRect events_area, details_area;
    SDL_FRect group_btn, group_clear_btn;
    SDL_FRect guide_card, guide_hide, guide_show;
    float topbar_h, row1_h, row2_h, status_h, panel_w, pad;
    float inspector_h, tabs_y;
    UiButton buttons[UI_MAX_BUTTONS];
    int nbuttons;
    float scale;
} Layout;

typedef struct {
    LifeEvent ev;
    double born;
    double ttl;
} VisualEffect;

typedef struct {
    uint64_t tick;
    uint64_t energy, heat, charge, bonds, groups, cycles, reservoir;
    uint64_t count[LIFE_TYPE_COUNT];
} UiSample;

#define UI_TRACK_MARKS 64
typedef struct {
    uint8_t kind;
    uint32_t id, other, site;
    uint64_t tick;
    double born;
} TrackMark;

static double now_seconds(void) {
    return (double)SDL_GetTicksNS() / 1e9;
}
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float minf(float a, float b) { return a < b ? a : b; }
static float maxf(float a, float b) { return a > b ? a : b; }

static const SDL_Color COL_BG = {8, 12, 18, 255};
static const SDL_Color COL_CANVAS = {10, 15, 22, 255};
static const SDL_Color COL_PANEL = {15, 23, 33, 255};
static const SDL_Color COL_PANEL2 = {21, 32, 46, 255};
static const SDL_Color COL_PANEL3 = {27, 41, 58, 255};
static const SDL_Color COL_BORDER = {39, 55, 74, 255};
static const SDL_Color COL_TEXT = {231, 238, 247, 255};
static const SDL_Color COL_MUTED = {149, 167, 187, 255};
static const SDL_Color COL_DIM = {122, 140, 160, 255};
static const SDL_Color COL_ACCENT = {56, 189, 248, 255};
static const SDL_Color COL_ACCENT_DARK = {17, 62, 88, 255};
static const SDL_Color COL_OK = {52, 211, 153, 255};
static const SDL_Color COL_WARN = {251, 191, 36, 255};
static const SDL_Color COL_PINK = {244, 114, 182, 255};
static const SDL_Color COL_ORANGE = {251, 146, 60, 255};
static const SDL_Color COL_DARKTEXT = {7, 14, 22, 255};

static SDL_Color rgba(unsigned r, unsigned g, unsigned b, unsigned a) {
    SDL_Color c = {(Uint8)r, (Uint8)g, (Uint8)b, (Uint8)a};
    return c;
}
static SDL_Color with_alpha(SDL_Color c, unsigned a) {
    c.a = (Uint8)a; return c;
}
static SDL_Color mix_color(SDL_Color a, SDL_Color b, float t) {
    SDL_Color c = {
        (Uint8)(a.r + (b.r - a.r) * t),
        (Uint8)(a.g + (b.g - a.g) * t),
        (Uint8)(a.b + (b.b - a.b) * t),
        (Uint8)(a.a + (b.a - a.a) * t)
    };
    return c;
}
static SDL_Color palette_color(uint32_t v, unsigned alpha) {
    return rgba((v >> 24u) & 255u, (v >> 16u) & 255u, (v >> 8u) & 255u, alpha);
}

static double speed_multiplier(int speed) {
    return (double)(1u << (unsigned)(speed < 0 ? 0 : speed > 6 ? 6 : speed)) / 4.0;
}
static const char *speed_name(int speed) {
    static const char *names[] = {
        "Muy lenta", "Lenta", "Normal", "Rápida", "Muy rápida", "Intensa", "Máxima"
    };
    if (speed < 0) speed = 0;
    if (speed > 6) speed = 6;
    return names[speed];
}
static const char *lab_density_label(int i) {
    static const char *names[] = {"Densidad: Baja (200)", "Densidad: Media (450)",
                                  "Densidad: Alta (700)"};
    return names[i < 0 ? 0 : i > 2 ? 2 : i];
}
static const char *lab_heat_label(int i) {
    static const char *names[] = {"Calor inicial: 0", "Calor inicial: 12", "Calor inicial: 40"};
    return names[i < 0 ? 0 : i > 2 ? 2 : i];
}
static const char *lab_chem_label(bool extended) {
    return extended ? "Química: Extendida" : "Química: Base";
}
static const char *lab_supply_label(int i) {
    static const char *names[] = {"Reservorio: Ninguno", "Reservorio: Finito",
                                  "Reservorio: Constante", "Reservorio: Variable"};
    return names[i < 0 ? 0 : i > 3 ? 3 : i];
}
static const char *lab_toggle_label(const char *name, bool on) {
    static char bufs[6][64];
    static int slot = 0;
    char *buf = bufs[slot++ % 6];
    snprintf(buf, 64, "%s: %s", name, on ? "Sí" : "No");
    return buf;
}
static unsigned lab_density_value(int i) { return i <= 0 ? 200u : i == 1 ? 450u : 700u; }
static unsigned lab_heat_value(int i) { return i <= 0 ? 0u : i == 1 ? 12u : 40u; }
static uint64_t lab_seed_value(int offset) {
    return (uint64_t)(20260000 + offset);
}
static const char *type_short(unsigned t) {
    static const char *names[] = {"Vacío", "A", "B", "C", "R", "D"};
    return t < LIFE_TYPE_COUNT ? names[t] : "?";
}
static const char *type_name(unsigned t) {
    static const char *names[] = {"Vacío", "Componente A", "Componente B",
                                  "Componente C", "Replicante R",
                                  "Componente D (trivalente)"};
    return t < LIFE_TYPE_COUNT ? names[t] : "Desconocido";
}
static const char *type_desc(unsigned t) {
    switch (t) {
    case LIFE_EMPTY: return "Sitio vacío. Puede recibir calor o un componente.";
    case LIFE_A: return "Componente libre: se mueve si no está enlazado y reacciona con B.";
    case LIFE_B: return "Componente libre: se mueve si no está enlazado y reacciona con A.";
    case LIFE_C: return "Producto de A + B. Puede romperse en A + B consumiendo calor.";
    case LIFE_R: return "Replicante de control: solo existe con copia programada.";
    case LIFE_D: return "Isómero trivalente: A + B lo forman junto a un enlace; puede cerrar 3 enlaces y se relaja a C cargando energía.";
    default: return "";
    }
}
static SDL_Color type_color(unsigned t) {
    switch (t) {
    case LIFE_A: return rgba(79, 195, 247, 255);
    case LIFE_B: return rgba(255, 183, 77, 255);
    case LIFE_C: return rgba(129, 199, 132, 255);
    case LIFE_R: return rgba(229, 115, 204, 255);
    case LIFE_D: return rgba(179, 136, 255, 255);
    default: return rgba(24, 36, 52, 255);
    }
}
static const char *direction_name(unsigned d) {
    switch (d) {
    case 1: return "N";
    case 2: return "E";
    case 4: return "S";
    case 8: return "O";
    default: return "?";
    }
}
static const char *scenario_view_name(unsigned v) {
    static const char *names[] = {"Materia", "Calor", "Energía", "Estructuras", "Carga"};
    return v < 5 ? names[v] : "Materia";
}

/* ==========================================================================
 * Fonts and cached text rendering
 * ========================================================================== */

typedef enum {
    F_SMALL, F_BODY, F_BOLD, F_HEAD, F_HEAD_BOLD, F_TITLE, F_COUNT
} FontId;

typedef struct {
    bool ok;
    double scale;
    char reg_path[1200], bold_path[1200];
    bool paths_ready;
#ifdef LIFE_TTF
    TTF_Font *f[F_COUNT];
#endif
} Fonts;

#define TEXT_CACHE_SIZE 1024
typedef struct {
    bool used;
    uint32_t hash;
    uint8_t font;
    SDL_Color color;
    char text[160];
    SDL_Texture *tex;
    int w, h;
} TextEntry;

typedef struct {
    TextEntry e[TEXT_CACHE_SIZE];
    int count;
    int next_evict; /* clock-hand cursor for bounded replacement */
} TextCache;

typedef struct {
    /* SDL objects */
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Texture *texture;
    int tex_w, tex_h;
    SDL_Texture *sprites[7]; /* circle, square, diamond, hex ring, ring, dot, triangle */
    SDL_Cursor *cursor_default, *cursor_pointer, *cursor_cross, *cursor_move;
    int cursor_kind;
    Fonts fonts;
    TextCache cache;
    double scale;
    int win_w, win_h;
    /* World and presentation state */
    LifeWorld *world;
    const LifeUiOptions *opt;
    LifeCamera cam;
    bool camera_ready;
    bool fit_pending;
    LifeView view;
    LifePalette palette;
    bool palette_valid;
    uint64_t drawn_tick;
    bool texture_dirty;
    bool paused;
    int speed;
    bool panel_open;
    bool guide_open;
    bool show_picker, picker_can_close;
    int picker_tab; /* 0 guided learning, 1 experimental universe */
    SDL_Texture *previews[UI_MAX_PICKER_CARDS];
    int lab_density, lab_heat; /* preset indices */
    bool lab_extended;
    int lab_seed_offset;
    int lab_supply; /* 0 none, 1 finite, 2 constant, 3 variable */
    bool lab_collective, lab_reorg, lab_compartments, lab_spatial, lab_copy;
    bool lab_structchem, lab_targeted;
    bool show_help;
    int sidebar_tab; /* 0 activity, 1 details, 2 graphs, 3 tracked structure */
    UiSample history[UI_HISTORY_SAMPLES];
    int history_count, history_head;
    uint64_t history_last_tick;
    double history_last_time;
    double accumulator;
    uint64_t frame_count;
    /* Origin for restart */
    int origin_scenario;
    LifeConfig origin_config;
    uint64_t origin_seed;
    char origin_load_path[2048];
    LifeWorld origin_world; /* in-memory copy for exact restart after --load */
    bool origin_world_valid;
    /* Selection and hover */
    bool selected, group_mode;
    size_t sel_index;
    uint8_t sel_prev_type;
    uint32_t sel_prev_heat;
    bool sel_prev_valid;
    char sel_notice[320];
    bool sel_has_notice;
    uint32_t *group_label;
    size_t group_label_count;
    uint64_t group_label_tick;
    bool group_label_valid;
    uint32_t *bfs_mark;
    size_t bfs_cap;
    uint32_t bfs_stamp;
    uint32_t sel_group_stamp;
    size_t sel_group_count;
    bool sel_group_valid;
    uint32_t *bfs_queue;
    size_t bfs_queue_cap;
    /* Reliable identity of the selected bonded group: the exact site set and
       whether it has stayed constant; structural changes count separately. */
    bool group_ident_valid, group_ident_stable;
    uint32_t *group_ident_sites;
    size_t group_ident_count;
    uint64_t group_ident_since, group_ident_changes, group_ident_fp;
    /* Observational tracking of the selected grouping (instrumentation only). */
    LifeTracker tracker;
    bool tracker_ready;
    uint64_t tracker_seen_tick;
    TrackMark track_marks[UI_TRACK_MARKS];
    int track_mark_count;
    int track_log_scroll;
    /* Graph scale mode: false = per-series normalized, true = shared absolute. */
    bool graph_absolute;
    bool hover_valid;
    size_t hover_index;
    bool mouse_in_map;
    bool mouse_in_panel;
    double mouse_x, mouse_y;
    /* Events */
    bool events_ready;
    uint64_t last_seq;
    VisualEffect effects[UI_MAX_EFFECTS];
    int effect_count;
    bool has_focus_event;
    LifeEvent focus_event;
    LifeEvent recent[UI_MAX_EVENTS_SHOWN * 2];
    int recent_count;
    uint64_t recent_tick;
    uint64_t recent_total;
    int event_scroll;
    bool sel_event_seen;
    LifeEvent sel_event;
    /* Statistics cache */
    bool stats_valid;
    uint64_t stats_tick;
    LifeTotals totals;
    LifeGroups groups;
    /* Interaction */
    /* Keyboard focus navigation (Tab / Shift+Tab / Enter). */
    bool focus_keyboard;
    int focus_id;
    int focus_card;
    bool dragging;
    bool drag_candidate;
    bool drag_moved;
    double drag_last_x, drag_last_y, drag_start_x, drag_start_y;
    int drag_button;
    double press_x, press_y;
    int hot_button;
    double hot_since;
    float tooltip_x, tooltip_y;
    const char *hot_label, *hot_tip, *hot_key;
    SDL_FRect hot_rect;
    int details_scroll;
    int picker_hover_card;
    char toast[256];
    double toast_until;
    bool has_frame;
    double last_time;
} App;

#ifdef LIFE_TTF
static bool file_exists(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    fclose(f);
    return true;
}
static bool find_font_in_dir(const char *dir, const char *name, char *out, size_t cap) {
    if (!dir || !*dir) return false;
    int n = snprintf(out, cap, "%s/%s", dir, name);
    if (n <= 0 || (size_t)n >= cap) return false;
    return file_exists(out);
}
static bool find_fonts(Fonts *fonts) {
    if (fonts->paths_ready) return true;
    const char *env = getenv("LIFE_FONT_DIR");
    char base_copy[900] = "";
    const char *base = SDL_GetBasePath();
    if (base) {
        snprintf(base_copy, sizeof base_copy, "%s", base);
    }
    char candidates[12][1536];
    int nc = 0;
    if (env && *env) snprintf(candidates[nc++], 1536, "%s", env);
    snprintf(candidates[nc++], 1536, "assets/fonts");
    if (*base_copy) {
        snprintf(candidates[nc++], 1536, "%s../assets/fonts", base_copy);
        snprintf(candidates[nc++], 1536, "%sassets/fonts", base_copy);
        snprintf(candidates[nc++], 1536, "%s../share/vida-artificial/fonts", base_copy);
        snprintf(candidates[nc++], 1536, "%s../share/vida-artificial/assets/fonts", base_copy);
    }
    snprintf(candidates[nc++], 1536, "/usr/share/fonts/liberation");
    snprintf(candidates[nc++], 1536, "/usr/share/fonts/truetype/liberation");
    snprintf(candidates[nc++], 1536, "/usr/share/fonts/TTF");
    for (int i = 0; i < nc; ++i) {
        char reg[1200], bold[1200];
        if (find_font_in_dir(candidates[i], "LiberationSans-Regular.ttf", reg, sizeof reg) &&
            find_font_in_dir(candidates[i], "LiberationSans-Bold.ttf", bold, sizeof bold)) {
            snprintf(fonts->reg_path, sizeof fonts->reg_path, "%s", reg);
            snprintf(fonts->bold_path, sizeof fonts->bold_path, "%s", bold);
            fonts->paths_ready = true;
            return true;
        }
    }
    return false;
}
static void text_cache_clear(TextCache *cache);
static void fonts_close(Fonts *fonts) {
    if (!fonts->ok) return;
    for (int i = 0; i < F_COUNT; ++i) {
        if (fonts->f[i]) { TTF_CloseFont(fonts->f[i]); fonts->f[i] = NULL; }
    }
    fonts->ok = false;
}
static bool fonts_open(Fonts *fonts, double scale, TextCache *cache) {
    if (fonts->ok && fabs(fonts->scale - scale) < 0.015) return true;
    fonts_close(fonts);
    text_cache_clear(cache);
    fonts->scale = scale;
    if (!TTF_WasInit() && !TTF_Init()) return false;
    if (!find_fonts(fonts)) return false;
    const double sizes[F_COUNT] = {12.0, 14.0, 14.0, 17.0, 17.0, 22.0};
    for (int i = 0; i < F_COUNT; ++i) {
        bool bold = (i == F_BOLD || i == F_HEAD_BOLD || i == F_TITLE);
        const char *path = bold ? fonts->bold_path : fonts->reg_path;
        fonts->f[i] = TTF_OpenFont(path, (float)(sizes[i] * scale));
        if (!fonts->f[i]) {
            fonts_close(fonts);
            return false;
        }
    }
    fonts->ok = true;
    return true;
}
#endif

static void text_cache_clear(TextCache *cache) {
    for (int i = 0; i < TEXT_CACHE_SIZE; ++i) {
        if (cache->e[i].used && cache->e[i].tex) SDL_DestroyTexture(cache->e[i].tex);
        cache->e[i].used = false;
        cache->e[i].tex = NULL;
    }
    cache->count = 0;
    cache->next_evict = 0;
}

static uint32_t hash_text(uint8_t font, SDL_Color color, const char *text) {
    uint32_t h = 2166136261u;
    h = (h ^ font) * 16777619u;
    h = (h ^ color.r) * 16777619u;
    h = (h ^ color.g) * 16777619u;
    h = (h ^ color.b) * 16777619u;
    h = (h ^ color.a) * 16777619u;
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p)
        h = (h ^ *p) * 16777619u;
    return h ? h : 1u;
}

static void text_measure(App *app, FontId font, const char *text, int *w, int *h) {
    int mw = 0, mh = 0;
#ifdef LIFE_TTF
    if (app->fonts.ok && font >= 0 && font < F_COUNT) {
        TTF_Font *f = app->fonts.f[font];
        if (TTF_GetStringSize(f, text, strlen(text), &mw, &mh)) {
            if (w) *w = mw;
            if (h) *h = mh;
            return;
        }
    }
#endif
    (void)font;
    if (w) *w = (int)(strlen(text) * 7.0 * app->scale);
    if (h) *h = (int)(11.0 * app->scale);
}
static int text_width(App *app, FontId font, const char *text) {
    int w = 0; text_measure(app, font, text, &w, NULL); return w;
}

static float draw_text(App *app, FontId font, SDL_Color color, float x, float y, const char *text) {
    if (!text || !*text) return 0;
#ifdef LIFE_TTF
    if (app->fonts.ok && font >= 0 && font < F_COUNT) {
        if (strlen(text) >= sizeof app->cache.e[0].text) {
            /* Long strings are rendered directly without caching. */
            SDL_Surface *surf = TTF_RenderText_Blended(app->fonts.f[font], text, strlen(text), color);
            if (!surf) return 0;
            SDL_Texture *tex = SDL_CreateTextureFromSurface(app->renderer, surf);
            int w = surf->w, h = surf->h;
            SDL_DestroySurface(surf);
            if (!tex) return 0;
            SDL_FRect dst = {x, y, (float)w, (float)h};
            SDL_RenderTexture(app->renderer, tex, NULL, &dst);
            SDL_DestroyTexture(tex);
            return (float)w;
        }
        uint32_t key = hash_text((uint8_t)font, color, text);
        uint32_t idx = key % TEXT_CACHE_SIZE;
        TextEntry *slot = NULL;
        for (int probe = 0; probe < TEXT_CACHE_SIZE; ++probe) {
            TextEntry *e = &app->cache.e[(idx + (uint32_t)probe) % TEXT_CACHE_SIZE];
            if (!e->used) { slot = e; break; }
            if (e->hash == key && e->font == (uint8_t)font &&
                e->color.r == color.r && e->color.g == color.g &&
                e->color.b == color.b && e->color.a == color.a &&
                strcmp(e->text, text) == 0) {
                SDL_FRect dst = {x, y, (float)e->w, (float)e->h};
                SDL_RenderTexture(app->renderer, e->tex, NULL, &dst);
                return (float)e->w;
            }
        }
        if (!slot) {
            /* Cache is full: replace one entry with a clock-hand cursor instead
               of discarding every glyph texture and causing a frame spike. */
            slot = &app->cache.e[app->cache.next_evict % TEXT_CACHE_SIZE];
            app->cache.next_evict = (app->cache.next_evict + 1) % TEXT_CACHE_SIZE;
            if (slot->used && slot->tex) SDL_DestroyTexture(slot->tex);
            slot->used = false;
            slot->tex = NULL;
            if (app->cache.count > 0) app->cache.count--;
        }
        SDL_Surface *surf = TTF_RenderText_Blended(app->fonts.f[font], text, strlen(text), color);
        if (!surf) return 0;
        SDL_Texture *tex = SDL_CreateTextureFromSurface(app->renderer, surf);
        int w = surf->w, h = surf->h;
        SDL_DestroySurface(surf);
        if (!tex) return 0;
        SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
        slot->used = true;
        slot->hash = key;
        slot->font = (uint8_t)font;
        slot->color = color;
        snprintf(slot->text, sizeof slot->text, "%s", text);
        slot->tex = tex;
        slot->w = w; slot->h = h;
        app->cache.count++;
        SDL_FRect dst = {x, y, (float)w, (float)h};
        SDL_RenderTexture(app->renderer, tex, NULL, &dst);
        return (float)w;
    }
#endif
    (void)font;
    SDL_SetRenderDrawColor(app->renderer, color.r, color.g, color.b, color.a);
    SDL_RenderDebugText(app->renderer, x, y, text);
    return (float)text_width(app, font, text);
}

/* ==========================================================================
 * Drawing primitives, sprites and wrapped text
 * ========================================================================== */

static void set_color(App *app, SDL_Color c) {
    SDL_SetRenderDrawColor(app->renderer, c.r, c.g, c.b, c.a);
}
static void fill_rect(App *app, float x, float y, float w, float h, SDL_Color c) {
    if (w <= 0 || h <= 0) return;
    set_color(app, c);
    SDL_FRect r = {x, y, w, h};
    SDL_RenderFillRect(app->renderer, &r);
}
static void fill_round_rect(App *app, SDL_FRect r, float rad, SDL_Color c) {
    if (r.w <= 0 || r.h <= 0) return;
    set_color(app, c);
    rad = minf(rad, minf(r.w, r.h) * 0.5f);
    if (rad < 0.5f) { SDL_RenderFillRect(app->renderer, &r); return; }
    int steps = (int)ceilf(rad);
    SDL_FRect body = {r.x, r.y + rad, r.w, r.h - 2.0f * rad};
    SDL_RenderFillRect(app->renderer, &body);
    SDL_FRect mid = {r.x + rad, r.y, r.w - 2.0f * rad, r.h};
    SDL_RenderFillRect(app->renderer, &mid);
    for (int i = 0; i < steps; ++i) {
        float dy = rad - ((float)i + 0.5f);
        float inside = rad * rad - dy * dy;
        float dx = inside > 0 ? rad - sqrtf(inside) : rad;
        SDL_FRect top = {r.x + dx, r.y + (float)i, r.w - 2.0f * dx, 1.0f};
        SDL_FRect bot = {r.x + dx, r.y + r.h - 1.0f - (float)i, r.w - 2.0f * dx, 1.0f};
        SDL_RenderFillRect(app->renderer, &top);
        SDL_RenderFillRect(app->renderer, &bot);
    }
}
static void panel_rect(App *app, SDL_FRect r, float rad, SDL_Color fill, SDL_Color border) {
    fill_round_rect(app, r, rad, border);
    SDL_FRect in = {r.x + 1.0f, r.y + 1.0f, r.w - 2.0f, r.h - 2.0f};
    fill_round_rect(app, in, maxf(rad - 1.0f, 0.0f), fill);
}
static void outline_rect(App *app, SDL_FRect r, SDL_Color c, float t) {
    fill_rect(app, r.x, r.y, r.w, t, c);
    fill_rect(app, r.x, r.y + r.h - t, r.w, t, c);
    fill_rect(app, r.x, r.y, t, r.h, c);
    fill_rect(app, r.x + r.w - t, r.y, t, r.h, c);
}
static void draw_line_thick(App *app, float x1, float y1, float x2, float y2,
                            SDL_Color c, float thickness) {
    set_color(app, c);
    if (thickness <= 1.2f) {
        SDL_RenderLine(app->renderer, x1, y1, x2, y2);
        return;
    }
    float dx = x2 - x1, dy = y2 - y1;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 0.001f) return;
    float nx = -dy / len, ny = dx / len;
    int layers = (int)ceilf(thickness);
    for (int i = 0; i < layers; ++i) {
        float off = (float)i - (float)(layers - 1) * 0.5f;
        SDL_RenderLine(app->renderer, x1 + nx * off, y1 + ny * off,
                       x2 + nx * off, y2 + ny * off);
    }
}
static void draw_arrow(App *app, float x1, float y1, float x2, float y2,
                       SDL_Color c, float thickness, float head) {
    draw_line_thick(app, x1, y1, x2, y2, c, thickness);
    float dx = x2 - x1, dy = y2 - y1;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 0.001f) return;
    float ux = dx / len, uy = dy / len;
    float px = -uy, py = ux;
    set_color(app, c);
    for (int i = 0; i < (int)ceilf(thickness); ++i) {
        float off = (float)i - (float)((int)ceilf(thickness) - 1) * 0.5f;
        SDL_RenderLine(app->renderer, x2 + px * off, y2 + py * off,
                       x2 - ux * head + px * (head * 0.55f) + px * off,
                       y2 - uy * head + py * (head * 0.55f) + py * off);
        SDL_RenderLine(app->renderer, x2 + px * off, y2 + py * off,
                       x2 - ux * head - px * (head * 0.55f) + px * off,
                       y2 - uy * head - py * (head * 0.55f) + py * off);
    }
}

static SDL_Texture *make_sprite(App *app, int kind) {
    const int size = 64;
    SDL_Surface *surf = SDL_CreateSurface(size, size, SDL_PIXELFORMAT_RGBA32);
    if (!surf) return NULL;
    if (!SDL_LockSurface(surf)) { SDL_DestroySurface(surf); return NULL; }
    Uint32 *pixels = (Uint32 *)surf->pixels;
    int pitch = surf->pitch / (int)sizeof(Uint32);
    const float px = 2.0f / (float)size;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            float nx = ((float)x + 0.5f) / (float)size * 2.0f - 1.0f;
            float ny = ((float)y + 0.5f) / (float)size * 2.0f - 1.0f;
            float ax = fabsf(nx), ay = fabsf(ny);
            float cover = 0.0f;
            if (kind == 0) { /* circle */
                float d = 0.88f - sqrtf(nx * nx + ny * ny);
                cover = clampf(d / px + 0.5f, 0.0f, 1.0f);
            } else if (kind == 1) { /* rounded square */
                float mx = ax - 0.72f + 0.18f, my = ay - 0.72f + 0.18f;
                float sd;
                if (mx > 0 && my > 0) sd = sqrtf(mx * mx + my * my) - 0.18f;
                else sd = (mx > my ? mx : my) - 0.18f;
                cover = clampf(-sd / px + 0.5f, 0.0f, 1.0f);
            } else if (kind == 2) { /* diamond */
                float sd = (ax + ay - 0.92f) * 0.7071f;
                cover = clampf(-sd / px + 0.5f, 0.0f, 1.0f);
            } else if (kind == 3) { /* hexagon ring for R */
                float hx = ax * 0.8660254f + ay * 0.5f;
                float hy = ay;
                float dout = 0.86f - (hx > hy ? hx : hy);
                float cx = ax * 0.8660254f + ay * 0.5f;
                float cin = 0.52f - (cx > ay ? cx : ay);
                float co = clampf(dout / px + 0.5f, 0.0f, 1.0f);
                float ci = clampf(cin / px + 0.5f, 0.0f, 1.0f);
                cover = co * (1.0f - ci);
            } else if (kind == 4) { /* generic ring */
                float d = sqrtf(nx * nx + ny * ny);
                float co = clampf((0.94f - d) / px + 0.5f, 0.0f, 1.0f);
                float ci = clampf((0.70f - d) / px + 0.5f, 0.0f, 1.0f);
                cover = co * (1.0f - ci);
            } else if (kind == 5) { /* dot */
                float d = 0.32f - sqrtf(nx * nx + ny * ny);
                cover = clampf(d / px + 0.5f, 0.0f, 1.0f);
            } else { /* upward triangle for D, signed-distance antialiased */
                static const float vx[3] = {0.0f, -0.80f, 0.80f};
                static const float vy[3] = {-0.82f, 0.62f, 0.62f};
                float min_sd = 1e9f;
                for (int e = 0; e < 3; ++e) {
                    int f = (e + 1) % 3;
                    float ex = vx[f] - vx[e], ey = vy[f] - vy[e];
                    float len = sqrtf(ex * ex + ey * ey);
                    float side = (nx - vx[e]) * ey - (ny - vy[e]) * ex;
                    float centre = (0.0f - vx[e]) * ey - (0.0f - vy[e]) * ex;
                    float sd = side * (centre > 0.0f ? 1.0f : -1.0f) / (len > 0.0f ? len : 1.0f);
                    if (sd < min_sd) min_sd = sd;
                }
                cover = clampf(min_sd / px + 0.5f, 0.0f, 1.0f);
            }
            Uint8 a = (Uint8)lroundf(cover * 255.0f);
            pixels[y * pitch + x] = SDL_MapSurfaceRGBA(surf, 255, 255, 255, a);
        }
    }
    SDL_UnlockSurface(surf);
    SDL_Texture *tex = SDL_CreateTextureFromSurface(app->renderer, surf);
    SDL_DestroySurface(surf);
    if (tex) SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
    return tex;
}
static void draw_sprite(App *app, int kind, float cx, float cy, float size,
                        SDL_Color c, unsigned alpha) {
    if (kind < 0 || kind >= 7 || !app->sprites[kind] || size <= 0) return;
    SDL_Texture *t = app->sprites[kind];
    unsigned a = (unsigned)c.a * alpha / 255u;
    if (a > 255) a = 255;
    SDL_SetTextureColorMod(t, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(t, (Uint8)a);
    SDL_FRect dst = {cx - size * 0.5f, cy - size * 0.5f, size, size};
    SDL_RenderTexture(app->renderer, t, NULL, &dst);
}
static int type_shape(unsigned t) {
    switch (t) {
    case LIFE_A: return 0;
    case LIFE_B: return 1;
    case LIFE_C: return 2;
    case LIFE_R: return 3;
    case LIFE_D: return 6;
    default: return 5;
    }
}

/* Draws wrapped text; returns the height consumed. */
static float draw_wrapped(App *app, FontId font, SDL_Color color, float x, float y,
                          float max_w, float line_h, const char *text, int max_lines,
                          bool ellipsis, bool render, int *out_lines) {
    if (!text) { if (out_lines) *out_lines = 0; return 0; }
    if (max_w < 8) max_w = 8;
    if (max_lines < 1) max_lines = 1;
    int lines = 0;
    float cy = y;
    const char *p = text;
    while (*p && lines < max_lines) {
        if (*p == '\n') {
            if (render) draw_text(app, font, color, x, cy, "");
            lines++; cy += line_h; p++;
            if (render) { /* empty line has no glyphs */ }
            continue;
        }
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;
        char line[512];
        line[0] = 0;
        size_t len = 0;
        bool more = false;
        while (*p && *p != '\n') {
            while (*p == ' ') p++;
            if (!*p || *p == '\n') break;
            const char *ws = p;
            while (*p && *p != ' ' && *p != '\n' && *p != '\t') p++;
            size_t wlen = (size_t)(p - ws);
            if (wlen == 0) continue;
            size_t needed = len + (len ? 1u : 0u) + wlen + 1u;
            if (needed < sizeof line) {
                char trial[512];
                size_t tl = len;
                memcpy(trial, line, len);
                if (len) trial[tl++] = ' ';
                memcpy(trial + tl, ws, wlen);
                tl += wlen;
                trial[tl] = 0;
                if (len == 0 || text_width(app, font, trial) <= (int)max_w) {
                    memcpy(line, trial, tl + 1);
                    len = tl;
                    while (*p == ' ') p++;
                    continue;
                }
            }
            more = true;
            p = ws;
            break;
        }
        if (more && ellipsis && lines == max_lines - 1) {
            for (;;) {
                char trial[520];
                snprintf(trial, sizeof trial, "%s...", line);
                if (text_width(app, font, trial) <= (int)max_w || len == 0) {
                    size_t tl = strlen(trial);
                    if (tl >= sizeof line) tl = sizeof line - 1;
                    memcpy(line, trial, tl);
                    line[tl] = 0;
                    len = tl;
                    break;
                }
                char *sp = strrchr(line, ' ');
                if (!sp) { line[0] = 0; len = 0; }
                else { *sp = 0; len = (size_t)(sp - line); }
            }
        }
        if (render) draw_text(app, font, color, x, cy, line);
        lines++;
        cy += line_h;
        if (!more && *p == '\n') p++;
    }
    if (out_lines) *out_lines = lines;
    return cy - y;
}
static float text_block_height(App *app, FontId font, float max_w, float line_h,
                               const char *text, int max_lines, int *out_lines) {
    return draw_wrapped(app, font, COL_TEXT, 0, 0, max_w, line_h, text, max_lines,
                        true, false, out_lines);
}

/* ==========================================================================
 * Event descriptions and selection helpers
 * ========================================================================== */

static void site_xy(const LifeWorld *w, uint32_t index, uint32_t *x, uint32_t *y) {
    if (!w || !w->config.width) { *x = *y = 0; return; }
    *x = index % w->config.width;
    *y = index / w->config.width;
}
static void event_title(const LifeWorld *w, const LifeEvent *e, char *buf, size_t cap) {
    uint32_t x, y, ox, oy;
    site_xy(w, e->index, &x, &y);
    site_xy(w, e->other, &ox, &oy);
    switch (e->type) {
    case LIFE_EVENT_MOVE:
        snprintf(buf, cap, "%s se desplazó a (%u, %u)", type_short(e->aux), ox, oy);
        break;
    case LIFE_EVENT_REACTION_FORWARD:
        snprintf(buf, cap, "A + B → C · liberó 1 de calor");
        break;
    case LIFE_EVENT_REACTION_REVERSE:
        if (w && (w->config.phases & LIFE_EXTENDED))
            snprintf(buf, cap, "C → A + B · consumió 1 de carga útil");
        else
            snprintf(buf, cap, "C → A + B · consumió 1 de calor");
        break;
    case LIFE_EVENT_BOND_FORM: {
        uint32_t x, y;
        site_xy(w, e->index, &x, &y);
        (void)x; (void)y;
        if (e->heat_delta == 0)
            snprintf(buf, cap, "Se formó un enlace con (%u, %u) · carga −%u (peso %u)",
                     ox, oy, e->amount, e->amount);
        else
            snprintf(buf, cap, "Se formó un enlace con (%u, %u) · calor %lld (peso %u)",
                     ox, oy, (long long)e->heat_delta, e->amount);
        break;
    }
    case LIFE_EVENT_BOND_BREAK:
        snprintf(buf, cap, "Se rompió un enlace con (%u, %u) · calor +%u",
                 ox, oy, e->amount ? e->amount : 1u);
        break;
    case LIFE_EVENT_BIRTH: {
        bool mutation = w && e->other < w->count && e->aux < 4 &&
            w->sites[e->other].type == LIFE_R && w->sites[e->other].gene != e->aux;
        snprintf(buf, cap, "Nació un replicante R · gen %u%s", e->aux,
                 mutation ? " (mutación)" : "");
        break;
    }
    case LIFE_EVENT_DEATH:
        snprintf(buf, cap, "Replicante R → A + B · liberó 1 de calor");
        break;
    case LIFE_EVENT_DIFFUSION:
        snprintf(buf, cap, "Difusión térmica: %u de calor hacia (%u, %u)", e->amount, ox, oy);
        break;
    case LIFE_EVENT_EXCHANGE_IN:
        snprintf(buf, cap, "Entró energía: +%u de calor", e->amount);
        break;
    case LIFE_EVENT_EXCHANGE_OUT:
        snprintf(buf, cap, "Salió energía: −%u de calor", e->amount);
        break;
    case LIFE_EVENT_GROUP_MOVE:
        if (e->heat_delta > 0)
            snprintf(buf, cap, "Grupo de %u sitios se desplazó a (%u, %u) · carga −%u, calor +%u",
                     e->amount, ox, oy, e->amount, e->amount);
        else
            snprintf(buf, cap, "Grupo de %u sitios se desplazó a (%u, %u)", e->amount, ox, oy);
        break;
    case LIFE_EVENT_STRUCT_COPY:
        if (e->heat_delta == 0)
            snprintf(buf, cap, "Copia estructural: %u sitios enlazados hacia (%u, %u)",
                     e->amount, ox, oy);
        else
            snprintf(buf, cap, "Copia estructural: %u sitios enlazados hacia (%u, %u) · calor %lld",
                     e->amount, ox, oy, (long long)e->heat_delta);
        break;
    case LIFE_EVENT_BRANCH:
        snprintf(buf, cap, "Ramificación: A + B → D · sin liberar calor (trivalente)");
        break;
    case LIFE_EVENT_CHARGE:
        snprintf(buf, cap, "D → C · cargó 1 de energía aprovechable (carga +1)");
        break;
    case LIFE_EVENT_DISCHARGE:
        snprintf(buf, cap, "Carga útil → calor · 1 unidad disipada");
        break;
    case LIFE_EVENT_RELAX:
        snprintf(buf, cap, "D → C · carga llena, liberó 1 de calor");
        break;
    case LIFE_EVENT_REWIRE: {
        uint32_t mx = 0, my = 0;
        if (w && e->amount < w->count) site_xy(w, e->amount, &mx, &my);
        snprintf(buf, cap, "Reorganización: enlace migró de (%u, %u) a (%u, %u)",
                 ox, oy, mx, my);
        break;
    }
    case LIFE_EVENT_CARRY:
        snprintf(buf, cap, "Carga útil transportada con la materia: %u unidad(es)",
                 e->amount);
        break;
    case LIFE_EVENT_SUPPLY:
        snprintf(buf, cap, "Reservorio → carga útil: +%u en (%u, %u)",
                 e->amount, x, y);
        break;
    case LIFE_EVENT_RESERVOIR_INFLOW:
        snprintf(buf, cap, "Entrada externa al reservorio: +%u de energía útil",
                 e->amount);
        break;
    case LIFE_EVENT_HEAT_SINK:
        snprintf(buf, cap, "Sumidero térmico: −%u de calor en (%u, %u)",
                 e->amount, x, y);
        break;
    case LIFE_EVENT_INCORPORATE:
        snprintf(buf, cap, "Incorporación: %s enlazado + %s libre → C · calor %+lld",
                 type_short(e->aux), type_short(e->amount),
                 (long long)e->heat_delta);
        break;
    case LIFE_EVENT_RELEASE: {
        uint8_t free_type = (uint8_t)e->amount;
        uint8_t bonded = free_type == LIFE_A ? LIFE_B : LIFE_A;
        if (e->heat_delta != 0)
            snprintf(buf, cap, "Liberación: C enlazado → %s + %s libre · carga −1 · calor %+lld",
                     type_short(bonded), type_short(free_type),
                     (long long)e->heat_delta);
        else
            snprintf(buf, cap, "Liberación: C enlazado → %s + %s libre · carga −1",
                     type_short(bonded), type_short(free_type));
        break;
    }
    case LIFE_EVENT_TRANSMUTE:
        if (e->heat_delta != 0)
            snprintf(buf, cap, "Transmutación: %s enlazado ↔ %s libre · calor %+lld",
                     type_short(e->aux), type_short(e->amount),
                     (long long)e->heat_delta);
        else
            snprintf(buf, cap, "Transmutación: %s enlazado ↔ %s libre (intercambio de composición)",
                     type_short(e->aux), type_short(e->amount));
        break;
    case LIFE_EVENT_ENERGY_SHARE:
        snprintf(buf, cap, "Intercambio por enlace: carga −1 en (%u, %u) → +1 en (%u, %u)",
                 x, y, ox, oy);
        break;
    default:
        snprintf(buf, cap, "Suceso del motor");
        break;
    }
}
static void event_balance(const LifeEvent *e, char *buf, size_t cap) {
    if (e->type == LIFE_EVENT_HEAT_SINK)
        snprintf(buf, cap, "Calor −1 → salida contabilizada (sumidero)");
    else if (e->type == LIFE_EVENT_SUPPLY)
        snprintf(buf, cap, "Reservorio −1 → carga +1 en el sitio · conservada");
    else if (e->type == LIFE_EVENT_RESERVOIR_INFLOW)
        snprintf(buf, cap, "ΔE = +%lld · entra energía útil desde fuera", (long long)e->energy_delta);
    else if (e->energy_delta > 0) snprintf(buf, cap, "ΔE = +%lld · entra energía", (long long)e->energy_delta);
    else if (e->energy_delta < 0) snprintf(buf, cap, "ΔE = %lld · sale energía", (long long)e->energy_delta);
    else if (e->type == LIFE_EVENT_BOND_FORM && e->heat_delta == 0)
        snprintf(buf, cap, "Carga −%u → enlace +%u · energía conservada",
                 e->amount ? e->amount : 1u, e->amount ? e->amount : 1u);
    else if (e->type == LIFE_EVENT_BOND_BREAK)
        snprintf(buf, cap, "Enlace −%u → calor +%u · energía conservada",
                 e->amount ? e->amount : 1u, e->amount ? e->amount : 1u);
    else if (e->type == LIFE_EVENT_ENERGY_SHARE)
        snprintf(buf, cap, "Carga conservada entre sitios enlazados · ΔE = 0");
    else if (e->type == LIFE_EVENT_BRANCH)
        snprintf(buf, cap, "A + B → D · energía conservada (sin calor)");
    else if (e->type == LIFE_EVENT_CHARGE)
        snprintf(buf, cap, "Energía interna −1 → carga +1 · conservada");
    else if (e->type == LIFE_EVENT_DISCHARGE || e->type == LIFE_EVENT_RELAX)
        snprintf(buf, cap, "Carga/util interna → calor +1 · conservada");
    else if (e->type == LIFE_EVENT_REACTION_REVERSE && e->heat_delta == 0)
        snprintf(buf, cap, "Carga −1 → energía interna +1 · conservada");
    else if (e->type == LIFE_EVENT_REWIRE)
        snprintf(buf, cap, "Enlace migrado · mismo número de enlaces y energía");
    else if (e->type == LIFE_EVENT_CARRY)
        snprintf(buf, cap, "Carga conservada al viajar con la materia");
    else if (e->type == LIFE_EVENT_INCORPORATE)
        snprintf(buf, cap, "Masa y átomos conservados · interna −1 → calor +1");
    else if (e->type == LIFE_EVENT_RELEASE)
        snprintf(buf, cap, "Carga −1 → energía interna +1 · conservada");
    else if (e->type == LIFE_EVENT_TRANSMUTE)
        snprintf(buf, cap, "Mismo inventario de tipos, masa y energía");
    else if (e->heat_delta > 0) snprintf(buf, cap, "Calor %+lld · energía total conservada", (long long)e->heat_delta);
    else if (e->heat_delta < 0) snprintf(buf, cap, "Calor %lld · energía total conservada", (long long)e->heat_delta);
    else if (e->type == LIFE_EVENT_DIFFUSION) snprintf(buf, cap, "Transferencia interna · calor conservado");
    else snprintf(buf, cap, "Masa y energía conservadas");
}
static SDL_Color event_color(const LifeEvent *e) {
    switch (e->type) {
    case LIFE_EVENT_REACTION_FORWARD: return COL_WARN;
    case LIFE_EVENT_REACTION_REVERSE: return COL_ACCENT;
    case LIFE_EVENT_BOND_FORM: return COL_ACCENT;
    case LIFE_EVENT_BOND_BREAK: return COL_ORANGE;
    case LIFE_EVENT_BIRTH: return COL_PINK;
    case LIFE_EVENT_DEATH: return COL_ORANGE;
    case LIFE_EVENT_DIFFUSION: return rgba(255, 170, 80, 255);
    case LIFE_EVENT_EXCHANGE_IN: return COL_OK;
    case LIFE_EVENT_EXCHANGE_OUT: return COL_ACCENT;
    case LIFE_EVENT_GROUP_MOVE: return COL_PINK;
    case LIFE_EVENT_STRUCT_COPY: return COL_OK;
    case LIFE_EVENT_BRANCH: return rgba(179, 136, 255, 255);
    case LIFE_EVENT_CHARGE: return rgba(94, 234, 212, 255);
    case LIFE_EVENT_DISCHARGE: return COL_ORANGE;
    case LIFE_EVENT_RELAX: return COL_WARN;
    case LIFE_EVENT_REWIRE: return rgba(179, 136, 255, 255);
    case LIFE_EVENT_CARRY: return rgba(94, 234, 212, 255);
    case LIFE_EVENT_SUPPLY: return rgba(250, 204, 21, 255);
    case LIFE_EVENT_RESERVOIR_INFLOW: return COL_OK;
    case LIFE_EVENT_HEAT_SINK: return rgba(45, 212, 191, 255);
    case LIFE_EVENT_INCORPORATE: return COL_WARN;
    case LIFE_EVENT_RELEASE: return rgba(94, 234, 212, 255);
    case LIFE_EVENT_TRANSMUTE: return rgba(179, 136, 255, 255);
    case LIFE_EVENT_ENERGY_SHARE: return rgba(94, 234, 212, 255);
    case LIFE_EVENT_MOVE: return type_color(e->aux);
    default: return COL_TEXT;
    }
}
static double event_ttl(const LifeEvent *e) {
    switch (e->type) {
    case LIFE_EVENT_MOVE: return 1.1;
    case LIFE_EVENT_DIFFUSION: return 0.9;
    case LIFE_EVENT_BIRTH: return 2.1;
    case LIFE_EVENT_STRUCT_COPY: return 2.2;
    case LIFE_EVENT_BRANCH: case LIFE_EVENT_CHARGE:
    case LIFE_EVENT_DISCHARGE: case LIFE_EVENT_RELAX:
    case LIFE_EVENT_REWIRE: case LIFE_EVENT_CARRY: return 1.9;
    case LIFE_EVENT_SUPPLY: return 1.6;
    case LIFE_EVENT_RESERVOIR_INFLOW: return 1.4;
    case LIFE_EVENT_HEAT_SINK: return 1.8;
    case LIFE_EVENT_INCORPORATE: case LIFE_EVENT_RELEASE:
    case LIFE_EVENT_TRANSMUTE: return 2.0;
    case LIFE_EVENT_ENERGY_SHARE: return 1.3;
    case LIFE_EVENT_REACTION_FORWARD:
    case LIFE_EVENT_REACTION_REVERSE: return 1.9;
    default: return 1.5;
    }
}

static void ensure_bfs(App *app) {
    size_t n = app->world->count;
    if (app->bfs_cap != n || !app->bfs_mark) {
        free(app->bfs_mark);
        app->bfs_mark = n ? calloc(n, sizeof *app->bfs_mark) : NULL;
        app->bfs_cap = app->bfs_mark ? n : 0;
        app->bfs_stamp = 0;
    }
    if (app->bfs_queue_cap != n || !app->bfs_queue) {
        free(app->bfs_queue);
        app->bfs_queue = n ? calloc(n, sizeof *app->bfs_queue) : NULL;
        app->bfs_queue_cap = app->bfs_queue ? n : 0;
    }
}
static size_t mark_connected_group(App *app, size_t start, uint32_t *out_stamp) {
    ensure_bfs(app);
    if (!app->bfs_mark || !app->bfs_queue || start >= app->world->count) {
        if (out_stamp) *out_stamp = 0;
        return 0;
    }
    if (++app->bfs_stamp == 0) {
        memset(app->bfs_mark, 0, app->bfs_cap * sizeof *app->bfs_mark);
        app->bfs_stamp = 1;
    }
    uint32_t stamp = app->bfs_stamp;
    const LifeWorld *w = app->world;
    size_t head = 0, tail = 0;
    app->bfs_queue[tail++] = (uint32_t)start;
    app->bfs_mark[start] = stamp;
    static const unsigned dirs[4] = {LIFE_N, LIFE_E, LIFE_S, LIFE_W};
    while (head < tail) {
        size_t a = app->bfs_queue[head++];
        for (unsigned k = 0; k < 4; ++k) {
            unsigned d = dirs[k];
            if (!(w->sites[a].bonds & d)) continue;
            size_t b;
            if (life_neighbor(w, a, d, &b) && app->bfs_mark[b] != stamp) {
                app->bfs_mark[b] = stamp;
                app->bfs_queue[tail++] = (uint32_t)b;
            }
        }
    }
    if (out_stamp) *out_stamp = stamp;
    return tail;
}
static size_t group_size_at(App *app, size_t start) {
    if (start >= app->world->count || !app->world->sites[start].bonds) return 1;
    return mark_connected_group(app, start, NULL);
}
static void ensure_group_labels(App *app) {
    const LifeWorld *w = app->world;
    size_t n = w->count;
    if (!app->group_label || app->group_label_count != n) {
        free(app->group_label);
        app->group_label = n ? malloc(n * sizeof *app->group_label) : NULL;
        app->group_label_count = app->group_label ? n : 0;
        app->group_label_valid = false;
    }
    if (!app->group_label) return;
    if (app->group_label_valid && app->group_label_tick == w->history.tick) return;
    ensure_bfs(app);
    if (!app->bfs_queue) { app->group_label_valid = false; return; }
    for (size_t i = 0; i < n; ++i) app->group_label[i] = UINT32_MAX;
    uint32_t next = 0;
    static const unsigned dirs[4] = {LIFE_N, LIFE_E, LIFE_S, LIFE_W};
    for (size_t i = 0; i < n; ++i) {
        if (!w->sites[i].bonds || app->group_label[i] != UINT32_MAX) continue;
        size_t head = 0, tail = 0;
        app->bfs_queue[tail++] = (uint32_t)i;
        app->group_label[i] = next;
        while (head < tail) {
            size_t a = app->bfs_queue[head++];
            for (unsigned k = 0; k < 4; ++k) {
                unsigned d = dirs[k];
                if (!(w->sites[a].bonds & d)) continue;
                size_t b;
                if (life_neighbor(w, a, d, &b) && app->group_label[b] == UINT32_MAX) {
                    app->group_label[b] = next;
                    app->bfs_queue[tail++] = (uint32_t)b;
                }
            }
        }
        ++next;
    }
    app->group_label_tick = w->history.tick;
    app->group_label_valid = true;
}
static SDL_Color group_color(uint32_t gid) {
    static const SDL_Color palette[10] = {
        {56, 189, 248, 255}, {251, 146, 60, 255}, {52, 211, 153, 255},
        {192, 132, 252, 255}, {250, 204, 21, 255}, {244, 114, 182, 255},
        {45, 212, 191, 255}, {248, 113, 113, 255}, {163, 230, 53, 255},
        {129, 140, 248, 255}
    };
    return palette[gid % 10u];
}

static void set_notice(App *app, const char *msg) {
    if (msg && *msg) {
        snprintf(app->sel_notice, sizeof app->sel_notice, "%s", msg);
        app->sel_has_notice = true;
    } else {
        app->sel_notice[0] = 0;
        app->sel_has_notice = false;
    }
}
static void selection_click(App *app, size_t index) {
    const LifeWorld *w = app->world;
    app->selected = true;
    app->group_mode = false;
    app->sel_index = index;
    app->sel_prev_type = w->sites[index].type;
    app->sel_prev_heat = w->sites[index].heat;
    app->sel_prev_valid = true;
    app->sel_group_valid = false;
    app->sel_event_seen = false;
    set_notice(app, "");
    app->has_focus_event = false;
    life_tracker_free(&app->tracker);
    life_tracker_init(&app->tracker);
    app->tracker_ready = false;
    app->track_mark_count = 0;
    app->track_log_scroll = 0;
}
static uint64_t group_fp_for_sites(const App *app, const uint32_t *sites, size_t n) {
    uint64_t h = UINT64_C(14695981039346656037);
    if (!app->world) return h;
    for (size_t k = 0; k < n; ++k) {
        uint32_t idx = sites[k];
        if (idx >= app->world->count) continue;
        const LifeSite *s = &app->world->sites[idx];
        uint64_t v = ((uint64_t)idx << 16) ^ ((uint64_t)s->type << 8) ^ (uint64_t)s->bonds;
        h ^= v + UINT64_C(0x9e3779b97f4a7c15) + (h << 6) + (h >> 2);
    }
    return h;
}
/* Snapshot the exact set of sites of the current selected group. Identity is
   considered reliable only while this exact connected set persists; type or
   bond changes inside it are counted as structural changes. */
static void snapshot_group_identity(App *app) {
    const LifeWorld *w = app->world;
    free(app->group_ident_sites);
    app->group_ident_sites = NULL;
    app->group_ident_count = 0;
    app->group_ident_valid = false;
    app->group_ident_stable = false;
    app->group_ident_changes = 0;
    if (!w || !app->group_mode || !app->bfs_mark || !app->sel_group_stamp) return;
    size_t n = 0;
    for (size_t i = 0; i < w->count; ++i)
        if (app->bfs_mark[i] == app->sel_group_stamp) ++n;
    if (!n) return;
    app->group_ident_sites = malloc(n * sizeof *app->group_ident_sites);
    if (!app->group_ident_sites) return;
    size_t k = 0;
    for (size_t i = 0; i < w->count; ++i)
        if (app->bfs_mark[i] == app->sel_group_stamp)
            app->group_ident_sites[k++] = (uint32_t)i;
    app->group_ident_count = k;
    app->group_ident_valid = true;
    app->group_ident_stable = true;
    app->group_ident_since = w->history.tick;
    app->group_ident_fp = group_fp_for_sites(app, app->group_ident_sites, k);
}
static void enter_group_selection(App *app) {
    if (!app->selected || app->sel_index >= app->world->count) return;
    if (!app->world->sites[app->sel_index].bonds) return;
    app->group_mode = true;
    uint32_t stamp = 0;
    size_t count = mark_connected_group(app, app->sel_index, &stamp);
    app->sel_group_stamp = stamp;
    app->sel_group_count = count;
    app->sel_group_valid = true;
    app->sel_event_seen = false;
    set_notice(app, "");
    snapshot_group_identity(app);
    life_tracker_free(&app->tracker);
    life_tracker_init(&app->tracker);
    app->tracker_ready = life_tracker_begin(&app->tracker, app->world, app->sel_index);
    app->tracker_seen_tick = app->world->history.tick;
    app->track_mark_count = 0;
    app->track_log_scroll = 0;
}

static void group_event_message(const LifeWorld *w, const LifeEvent *e,
                                char *buf, size_t cap) {
    uint32_t x, y, ox, oy;
    site_xy(w, e->index, &x, &y);
    site_xy(w, e->other, &ox, &oy);
    switch (e->type) {
    case LIFE_EVENT_INCORPORATE:
        snprintf(buf, cap, "Cambio real del grupo en (%u, %u): incorporó %s libre de (%u, %u) y pasó a C (calor %+lld).",
                 x, y, type_short(e->amount), ox, oy, (long long)e->heat_delta);
        break;
    case LIFE_EVENT_RELEASE: {
        uint8_t free_type = (uint8_t)e->amount;
        uint8_t bonded = free_type == LIFE_A ? LIFE_B : LIFE_A;
        if (e->heat_delta != 0)
            snprintf(buf, cap, "Cambio real del grupo en (%u, %u): liberó %s libre hacia (%u, %u), quedó como %s (carga −1, calor %+lld).",
                     x, y, type_short(free_type), ox, oy, type_short(bonded),
                     (long long)e->heat_delta);
        else
            snprintf(buf, cap, "Cambio real del grupo en (%u, %u): liberó %s libre hacia (%u, %u) y quedó como %s (carga −1).",
                     x, y, type_short(free_type), ox, oy, type_short(bonded));
        break;
    }
    case LIFE_EVENT_TRANSMUTE:
        if (e->heat_delta != 0)
            snprintf(buf, cap, "Cambio real del grupo en (%u, %u): intercambió tipo con el libre de (%u, %u), %s → %s (calor %+lld).",
                     x, y, ox, oy, type_short(e->aux), type_short(e->amount),
                     (long long)e->heat_delta);
        else
            snprintf(buf, cap, "Cambio real del grupo en (%u, %u): intercambió tipo con el libre de (%u, %u), %s → %s.",
                     x, y, ox, oy, type_short(e->aux), type_short(e->amount));
        break;
    case LIFE_EVENT_ENERGY_SHARE:
        snprintf(buf, cap, "Intercambio real del grupo: un sitio en (%u, %u) cedió 1 de carga útil a (%u, %u) por un enlace, conservando la carga total.",
                 x, y, ox, oy);
        break;
    case LIFE_EVENT_BOND_FORM:
        snprintf(buf, cap, "El grupo formó un enlace con (%u, %u) (%s).", ox, oy,
                 e->heat_delta == 0 ? "carga −1" : "calor −1");
        break;
    case LIFE_EVENT_BOND_BREAK:
        snprintf(buf, cap, "El grupo perdió el enlace con (%u, %u) (calor +1).", ox, oy);
        break;
    case LIFE_EVENT_REWIRE: {
        uint32_t ww = w->config.width ? w->config.width : 1u;
        snprintf(buf, cap, "Reorganización en el grupo: un enlace se movió hacia (%u, %u), conservando enlaces y energía.",
                 (uint32_t)(e->amount % ww), (uint32_t)(e->amount / ww));
        break;
    }
    case LIFE_EVENT_GROUP_MOVE:
        snprintf(buf, cap, "El grupo se desplazó a (%u, %u)%s.", ox, oy,
                 e->heat_delta > 0 ? " gastando carga útil (→ calor)" : "");
        break;
    case LIFE_EVENT_CHARGE:
        snprintf(buf, cap, "Un sitio del grupo almacenó carga útil (D → C).");
        break;
    case LIFE_EVENT_DISCHARGE:
        snprintf(buf, cap, "Un sitio del grupo disipó carga útil como calor (+1).");
        break;
    case LIFE_EVENT_SUPPLY:
        snprintf(buf, cap, "El reservorio suministró 1 de carga útil a un sitio del grupo.");
        break;
    case LIFE_EVENT_HEAT_SINK:
        snprintf(buf, cap, "El sumidero retiró 1 de calor de un sitio del grupo.");
        break;
    default: {
        char title[200];
        event_title(w, e, title, sizeof title);
        snprintf(buf, cap, "Suceso real en el grupo: %s.", title);
        break;
    }
    }
}
static void refresh_selection_state(App *app, bool stepped) {
    if (!app->selected || app->sel_index >= app->world->count) return;
    const LifeWorld *w = app->world;
    if (app->group_mode) {
        if (!w->sites[app->sel_index].bonds && app->tracker_ready) {
            size_t next_site = 0;
            if (life_tracker_primary_site(&app->tracker, &next_site) &&
                next_site < w->count && w->sites[next_site].bonds) {
                app->sel_index = next_site;
                const LifeTrackInfo *root =
                    life_tracker_info(&app->tracker, app->tracker.root_id);
                const LifeTrackInfo *ti = life_tracker_current(&app->tracker);
                if (root && !root->active && ti && ti->active)
                    snprintf(app->sel_notice, sizeof app->sel_notice,
                             "La estructura original se perdió; continúa un fragmento activo (ID #%u).", ti->id);
                else
                    set_notice(app, "El grupo se desplazó o cambió de sitio: el seguimiento observacional continúa con su identidad.");
            }
        }
        uint32_t stamp = 0;
        size_t count = mark_connected_group(app, app->sel_index, &stamp);
        if (!w->sites[app->sel_index].bonds) {
            app->group_mode = false;
            app->sel_group_valid = false;
            set_notice(app, "La estructura seguida ya no está activa: revisa su historial en la pestaña Estructura.");
        } else {
            if (app->sel_group_valid && count != app->sel_group_count) {
                snprintf(app->sel_notice, sizeof app->sel_notice,
                         "El grupo enlazado cambió: ahora tiene %zu sitios.", count);
                app->sel_has_notice = true;
            }
            app->sel_group_stamp = stamp;
            app->sel_group_count = count;
            app->sel_group_valid = true;
            if (app->group_ident_valid && app->group_ident_stable) {
                bool same = count == app->group_ident_count;
                for (size_t k = 0; same && k < app->group_ident_count; ++k) {
                    uint32_t idx = app->group_ident_sites[k];
                    if (idx >= w->count || !w->sites[idx].bonds ||
                        app->bfs_mark[idx] != stamp)
                        same = false;
                }
                if (!same) {
                    app->group_ident_stable = false;
                    if (app->tracker_ready) {
                        const LifeTrackInfo *ti = life_tracker_current(&app->tracker);
                        snprintf(app->sel_notice, sizeof app->sel_notice,
                                 "El conjunto de sitios cambió; el seguimiento observacional continúa (ID #%u).",
                                 ti ? ti->id : app->tracker.primary_id);
                    } else {
                        snprintf(app->sel_notice, sizeof app->sel_notice,
                                 "El conjunto de sitios del grupo cambió: identidad no rastreable.");
                    }
                    app->sel_has_notice = true;
                } else {
                    uint64_t fp = group_fp_for_sites(app, app->group_ident_sites,
                                                     app->group_ident_count);
                    if (fp != app->group_ident_fp) {
                        ++app->group_ident_changes;
                        app->group_ident_fp = fp;
                    }
                }
            }
        }
        if (app->sel_event_seen) {
            char msg[320];
            group_event_message(w, &app->sel_event, msg, sizeof msg);
            set_notice(app, msg);
        }
        app->sel_prev_type = w->sites[app->sel_index].type;
        app->sel_prev_heat = w->sites[app->sel_index].heat;
        app->sel_prev_valid = true;
        app->sel_event_seen = false;
        return;
    }
    const LifeSite s = w->sites[app->sel_index];
    if (app->sel_event_seen) {
        const LifeEvent *e = &app->sel_event;
        uint32_t x, y, ox, oy;
        site_xy(w, e->index, &x, &y);
        site_xy(w, e->other, &ox, &oy);
        (void)x; (void)y;
        char msg[320] = "";
        switch (e->type) {
        case LIFE_EVENT_MOVE:
            if (e->index == app->sel_index)
                snprintf(msg, sizeof msg, "El componente %s se desplazó a (%u, %u). Este sitio quedó %s.",
                         type_short(e->aux), ox, oy, s.type == LIFE_EMPTY ? "vacío" : "ocupado");
            else
                snprintf(msg, sizeof msg, "Llegó un componente %s desde (%u, %u).",
                         type_short(e->aux), ox, oy);
            break;
        case LIFE_EVENT_REACTION_FORWARD:
            if (e->index == app->sel_index)
                snprintf(msg, sizeof msg, "Reacción aceptada: A + B → C (calor +1).");
            else
                snprintf(msg, sizeof msg, "El componente de este sitio se consumió en una reacción con (%u, %u).", ox, oy);
            break;
        case LIFE_EVENT_REACTION_REVERSE:
            if (e->index == app->sel_index) {
                if (w->config.phases & LIFE_EXTENDED)
                    snprintf(msg, sizeof msg, "Reacción inversa: C → A + B (carga útil −1).");
                else
                    snprintf(msg, sizeof msg, "Reacción inversa: C → A + B (calor −1).");
            } else
                snprintf(msg, sizeof msg, "Se creó un componente B en este sitio por reacción inversa.");
            break;
        case LIFE_EVENT_BOND_FORM:
            if (e->heat_delta == 0)
                snprintf(msg, sizeof msg, "Se formó un enlace con (%u, %u) usando 1 de carga útil.", ox, oy);
            else
                snprintf(msg, sizeof msg, "Se formó un enlace con (%u, %u) (calor −1).", ox, oy);
            break;
        case LIFE_EVENT_BOND_BREAK:
            snprintf(msg, sizeof msg, "Se rompió un enlace con (%u, %u) (calor +1).", ox, oy);
            break;
        case LIFE_EVENT_BIRTH:
            if (e->index == app->sel_index)
                snprintf(msg, sizeof msg, "Nació un replicante R (gen %u) en este sitio.", e->aux);
            else
                snprintf(msg, sizeof msg, "Un replicante R se copió desde este sitio.");
            break;
        case LIFE_EVENT_DEATH:
            if (e->index == app->sel_index)
                snprintf(msg, sizeof msg, "El replicante R se degradó en A + B (calor +1).");
            else
                snprintf(msg, sizeof msg, "Se creó un componente B al degradarse el R de (%u, %u).", ox, oy);
            break;
        case LIFE_EVENT_DIFFUSION:
            if (e->index == app->sel_index)
                snprintf(msg, sizeof msg, "El calor cedió %u unidades hacia (%u, %u).", e->amount, ox, oy);
            else
                snprintf(msg, sizeof msg, "Este sitio recibió %u unidades de calor desde (%u, %u).", e->amount, ox, oy);
            break;
        case LIFE_EVENT_EXCHANGE_IN:
            snprintf(msg, sizeof msg, "Entró energía: +%u de calor.", e->amount);
            break;
        case LIFE_EVENT_EXCHANGE_OUT:
            snprintf(msg, sizeof msg, "Salió energía: −%u de calor.", e->amount);
            break;
        case LIFE_EVENT_GROUP_MOVE:
            if (e->heat_delta > 0)
                snprintf(msg, sizeof msg, "Un grupo enlazado se desplazó gastando %u de carga útil (→ calor).", e->amount);
            else
                snprintf(msg, sizeof msg, "Un grupo enlazado se desplazó cerca de este sitio.");
            break;
        case LIFE_EVENT_STRUCT_COPY:
            snprintf(msg, sizeof msg, "Copia estructural: se formó un grupo de %u sitios a partir de una plantilla.",
                     e->amount);
            break;
        case LIFE_EVENT_BRANCH:
            snprintf(msg, sizeof msg, "Ramificación aceptada: A + B → D junto a un enlace (sin liberar calor; D es trivalente).");
            break;
        case LIFE_EVENT_CHARGE:
            snprintf(msg, sizeof msg, "D → C: el sitio almacenó 1 unidad de carga útil.");
            break;
        case LIFE_EVENT_DISCHARGE:
            snprintf(msg, sizeof msg, "La carga útil del sitio se disipó como calor (+1).");
            break;
        case LIFE_EVENT_RELAX:
            snprintf(msg, sizeof msg, "D → C con la carga llena: liberó 1 unidad de calor.");
            break;
        case LIFE_EVENT_REWIRE:
            snprintf(msg, sizeof msg, "Un enlace se reorganizó hacia otro vecino compatible (energía conservada).");
            break;
        case LIFE_EVENT_CARRY:
            snprintf(msg, sizeof msg, "La carga útil se desplazó junto con la materia (%u unidad(es)).",
                     e->amount);
            break;
        case LIFE_EVENT_ENERGY_SHARE:
            if (e->index == app->sel_index)
                snprintf(msg, sizeof msg, "El sitio cedió 1 de carga útil a (%u, %u) a través de un enlace.", ox, oy);
            else
                snprintf(msg, sizeof msg, "El sitio recibió 1 de carga útil desde (%u, %u) a través de un enlace.", ox, oy);
            break;
        case LIFE_EVENT_SUPPLY:
            snprintf(msg, sizeof msg, "El reservorio externo aportó 1 unidad de carga útil a este sitio.");
            break;
        case LIFE_EVENT_RESERVOIR_INFLOW:
            snprintf(msg, sizeof msg, "Entró energía útil externa al reservorio (+%u).", e->amount);
            break;
        case LIFE_EVENT_HEAT_SINK:
            snprintf(msg, sizeof msg, "El sumidero térmico retiró 1 unidad de calor (salida contabilizada).");
            break;
        case LIFE_EVENT_INCORPORATE:
            if (e->index == app->sel_index)
                snprintf(msg, sizeof msg, "Incorporación: el sitio enlazado pasó de %s a C usando el libre %s de (%u, %u) (calor %+lld).",
                         type_short(e->aux), type_short(e->amount), ox, oy,
                         (long long)e->heat_delta);
            else
                snprintf(msg, sizeof msg, "Un sitio enlazado de (%u, %u) incorporó el componente libre %s de este sitio (calor %+lld).",
                         x, y, type_short(e->aux), (long long)e->heat_delta);
            break;
        case LIFE_EVENT_RELEASE:
            if (e->index == app->sel_index)
                snprintf(msg, sizeof msg, "Liberación: el C enlazado consumió 1 de carga y creó %s libre en (%u, %u).",
                         type_short(e->amount), ox, oy);
            else
                snprintf(msg, sizeof msg, "Este sitio recibió un componente libre %s liberado por el C enlazado de (%u, %u).",
                         type_short(e->amount), x, y);
            break;
        case LIFE_EVENT_TRANSMUTE:
            if (e->index == app->sel_index)
                snprintf(msg, sizeof msg, "Transmutación: el sitio enlazado cambió %s → %s intercambiando con (%u, %u).",
                         type_short(e->aux), type_short(e->amount), ox, oy);
            else
                snprintf(msg, sizeof msg, "Transmutación: este sitio libre pasó a %s al intercambiar con el enlazado de (%u, %u).",
                         type_short(e->aux), x, y);
            break;
        default: break;
        }
        set_notice(app, msg);
    } else if (stepped && app->sel_prev_valid) {
        if (s.type != app->sel_prev_type) {
            char msg[256];
            if (app->sel_prev_type != LIFE_EMPTY && s.type == LIFE_EMPTY)
                snprintf(msg, sizeof msg, "El componente %s que estaba aquí ya no está (el sitio está vacío).",
                         type_short(app->sel_prev_type));
            else if (app->sel_prev_type == LIFE_EMPTY)
                snprintf(msg, sizeof msg, "Ahora hay un componente %s en este sitio.", type_short(s.type));
            else
                snprintf(msg, sizeof msg, "Cambio en el sitio: %s → %s.",
                         type_short(app->sel_prev_type), type_short(s.type));
            set_notice(app, msg);
        } else if (s.heat != app->sel_prev_heat && app->view == LIFE_VIEW_HEAT) {
            char msg[160];
            snprintf(msg, sizeof msg, "Calor del sitio: %u → %u.", app->sel_prev_heat, s.heat);
            set_notice(app, msg);
        }
    }
    app->sel_prev_type = s.type;
    app->sel_prev_heat = s.heat;
    app->sel_prev_valid = true;
    app->sel_event_seen = false;
}

/* ==========================================================================
 * Layout
 * ========================================================================== */

static void layout_button(App *app, Layout *L, int id, SDL_FRect r, const char *label,
                          const char *tip, const char *key, bool active, bool disabled,
                          bool segment) {
    (void)app;
    if (L->nbuttons >= UI_MAX_BUTTONS) return;
    UiButton *b = &L->buttons[L->nbuttons++];
    b->id = id;
    b->r = r;
    b->label = label;
    b->tip = tip;
    b->key = key;
    b->active = active;
    b->disabled = disabled;
    b->segment = segment;
}
static float button_text_width(App *app, const char *label) {
    return (float)text_width(app, F_BOLD, label);
}
static float notice_box_height(App *app, float width) {
    float s = (float)app->scale;
    int lines = 0;
    text_block_height(app, F_SMALL, width - 16.0f * s, 14.0f * s, app->sel_notice, 4, &lines);
    if (lines < 1) lines = 1;
    return (float)lines * 14.0f * s + 14.0f * s;
}
static int site_desc_lines(App *app, float width, unsigned type) {
    int lines = 0;
    text_block_height(app, F_SMALL, width, 16.0f * (float)app->scale,
                      type_desc(type), 3, &lines);
    return lines < 1 ? 1 : lines;
}
static float inspector_button_y(App *app, Layout *L, float iy, float inner_w) {
    (void)L;
    float s = (float)app->scale;
    float y = iy + 26.0f * s + 34.0f * s;
    const LifeWorld *w = app->world;
    if (app->group_mode) {
        y += 2.0f * 16.0f * s + 6.0f * s; /* group description */
        if (app->sel_has_notice) y += notice_box_height(app, inner_w) + 6.0f * s;
        /* La pestaña Estructura usa un inspector compacto para dejar espacio
           a las gráficas individuales y al historial observado. */
        y += (app->sidebar_tab == 3 ? 3.0f : 11.0f) * 19.0f * s + 8.0f * s;
        return y;
    }
    unsigned t = app->sel_index < w->count ? w->sites[app->sel_index].type : 0;
    y += (float)site_desc_lines(app, inner_w, t) * 16.0f * s + 6.0f * s;
    if (app->sel_has_notice) y += notice_box_height(app, inner_w) + 6.0f * s;
    y += 7.0f * 19.0f * s + 8.0f * s;
    if (t == LIFE_R) y += 3.0f * 16.0f * s + 6.0f * s;
    return y;
}
static float inspector_needed_height(App *app, float inner_w) {
    float s = (float)app->scale;
    if (!app->selected) return 138.0f * s;
    const LifeWorld *w = app->world;
    if (app->sel_index >= w->count) return 138.0f * s;
    float y = 26.0f * s + 34.0f * s;
    if (app->group_mode) {
        y += 2.0f * 16.0f * s + 6.0f * s;
        if (app->sel_has_notice) y += notice_box_height(app, inner_w) + 6.0f * s;
        if (app->sidebar_tab == 3) {
            y += 3.0f * 19.0f * s + 8.0f * s + 26.0f * s + 8.0f * s;
            return y + 4.0f * s;
        }
        y += 11.0f * 19.0f * s + 8.0f * s + 26.0f * s + 8.0f * s;
        y += 2.0f * 13.5f * s + 4.0f * s;
        return y + 4.0f * s;
    }
    unsigned t = w->sites[app->sel_index].type;
    y += (float)site_desc_lines(app, inner_w, t) * 16.0f * s + 6.0f * s;
    if (app->sel_has_notice) y += notice_box_height(app, inner_w) + 6.0f * s;
    y += 9.0f * 19.0f * s + 8.0f * s;
    if (t == LIFE_R) y += 3.0f * 16.0f * s + 6.0f * s;
    if (w->sites[app->sel_index].bonds) y += 26.0f * s + 8.0f * s;
    y += 2.0f * 13.5f * s + 4.0f * s;
    return y + 4.0f * s;
}
static void compute_layout(App *app, Layout *L) {
    memset(L, 0, sizeof *L);
    float s = (float)app->scale;
    float W = (float)app->win_w, H = (float)app->win_h;
    L->scale = s;
    L->pad = 14.0f * s;
    L->topbar_h = 96.0f * s;
    L->row1_h = 52.0f * s;
    L->row2_h = 44.0f * s;
    L->status_h = 42.0f * s;
    float padx = 10.0f * s;
    float btn_h = 28.0f * s;
    bool compact = W < 1020.0f * s;
    float gap = compact ? 6.0f * s : 8.0f * s;

    L->panel_w = app->panel_open ? clampf(W * 0.27f, 292.0f * s, 372.0f * s) : 0.0f;
    if (L->panel_w > W * 0.46f) L->panel_w = W * 0.46f;
    L->topbar = (SDL_FRect){0, 0, W, L->topbar_h};
    L->status = (SDL_FRect){0, H - L->status_h, W, L->status_h};
    L->panel = (SDL_FRect){W - L->panel_w, L->topbar_h, L->panel_w,
                           H - L->topbar_h - L->status_h};
    L->map = (SDL_FRect){0, L->topbar_h, W - L->panel_w,
                         H - L->topbar_h - L->status_h};

    /* Row 1: right-side buttons, from right to left. */
    float bx = W - 12.0f * s;
    float by = (L->row1_h - btn_h) * 0.5f;
    {
        const char *labels[3] = {"Inspector", "Ayuda", "Escenarios"};
        const char *tips[3] = {"Mostrar u ocultar el panel lateral de inspección",
                               "Abrir la ayuda, los atajos y los límites del modelo",
                               "Elegir un escenario guiado reproducible"};
        const char *keys[3] = {"", "F1", ""};
        int ids[3] = {BTN_PANEL, BTN_HELP, BTN_SCENARIOS};
        for (int i = 0; i < 3; ++i) {
            float w = button_text_width(app, labels[i]) + 2.0f * padx;
            bx -= w;
            SDL_FRect r = {bx, by, w, btn_h};
            layout_button(app, L, ids[i], r, labels[i], tips[i], keys[i],
                          ids[i] == BTN_PANEL && app->panel_open, false, false);
            bx -= 7.0f * s;
        }
    }

    /* Row 2: playback and speed on the left, views and save on the right. */
    float y2 = L->row1_h + (L->row2_h - btn_h) * 0.5f;
    float x = 12.0f * s;
    {
        const char *play = app->paused ? "Continuar" : "Pausar";
        float wc = button_text_width(app, "Continuar");
        float wp = button_text_width(app, "Pausar");
        float w = maxf(wc, wp) + 2.0f * padx;
        L->btn_play = (SDL_FRect){x, y2, w, btn_h};
        layout_button(app, L, BTN_PLAY, L->btn_play, play,
                      app->paused ? "Reanudar la simulación" : "Pausar la simulación",
                      "Espacio", !app->paused, false, false);
        x += w + gap;
        const char *step = "Paso";
        w = button_text_width(app, step) + 2.0f * padx;
        L->btn_step = (SDL_FRect){x, y2, w, btn_h};
        layout_button(app, L, BTN_STEP, L->btn_step, step,
                      "Avanzar exactamente un paso (solo en pausa)",
                      "→", false, !app->paused, false);
        x += w + gap;
        const char *restart = "Reiniciar";
        w = button_text_width(app, restart) + 2.0f * padx;
        L->btn_restart = (SDL_FRect){x, y2, w, btn_h};
        layout_button(app, L, BTN_RESTART, L->btn_restart, restart,
                      "Reiniciar el escenario o mundo inicial con la misma semilla",
                      "", false, false, false);
        x += w + (compact ? 10.0f * s : 14.0f * s);
        float speed_btn_w = 28.0f * s;
        L->btn_slow = (SDL_FRect){x, y2, speed_btn_w, btn_h};
        layout_button(app, L, BTN_SLOW, L->btn_slow, "−",
                      "Reducir la velocidad de simulación", "−", false, app->speed <= 0, false);
        x += speed_btn_w + 4.0f * s;
        const char *sp = speed_name(app->speed);
        float spw_max = 0.0f;
        for (int i = 0; i < 7; ++i) {
            float sw = button_text_width(app, speed_name(i));
            if (sw > spw_max) spw_max = sw;
        }
        w = spw_max + 2.0f * 9.0f * s;
        L->speed_pill = (SDL_FRect){x, y2, w, btn_h};
        (void)sp;
        x += w + 4.0f * s;
        L->btn_fast = (SDL_FRect){x, y2, speed_btn_w, btn_h};
        layout_button(app, L, BTN_FAST, L->btn_fast, "+",
                      "Aumentar la velocidad de simulación", "+", false, app->speed >= 6, false);
    }
    {
        const char *save = "Guardar";
        float w = button_text_width(app, save) + 2.0f * padx;
        float sx = W - 12.0f * s - w;
        SDL_FRect r = {sx, y2, w, btn_h};
        layout_button(app, L, BTN_SAVE, r, save, "Guardar el estado actual en world.life",
                      "F5", false, false, false);
        const char *views[5] = {"Materia", "Calor", "Energía", "Estructuras", "Carga"};
        const char *vtips[5] = {
            "Vista de materia: componentes A, B, C, D, R y enlaces",
            "Vista de calor: mapa térmico y escala de unidades",
            "Vista de energía: calor más energía interna, enlaces y carga",
            "Vista de estructuras: enlaces y grupos conectados",
            "Vista de carga útil: depósito local de energía aprovechable (0–15)"
        };
        float vpad = (compact ? 5.5f : 8.0f) * s, vgap = (compact ? 2.0f : 3.0f) * s;
        float vw[5], total = 0;
        for (int i = 0; i < 5; ++i) {
            vw[i] = button_text_width(app, views[i]) + 2.0f * vpad;
            total += vw[i] + (i ? vgap : 0.0f);
        }
        float vx = sx - 12.0f * s - total;
        for (int i = 0; i < 5; ++i) {
            SDL_FRect vr = {vx, y2, vw[i], btn_h};
            L->view_btns[i] = vr;
            const char *keys[5] = {"1", "2", "3", "4", "5"};
            layout_button(app, L, BTN_VIEW0 + i, vr, views[i], vtips[i], keys[i],
                          (int)app->view == i, false, true);
            vx += vw[i] + vgap;
        }
    }

    /* Sidebar content areas. */
    if (app->panel_open) {
        float xpad = L->panel.x + L->pad;
        float y = L->panel.y + L->pad;
        float inner_w = L->panel.w - 2.0f * L->pad;
        float title_h = 30.0f * s;
        float oc_w = button_text_width(app, "Ocultar") + 2.0f * 8.0f * s;
        SDL_FRect oc = {L->panel.x + L->panel.w - L->pad - oc_w,
                        y + 2.0f * s, oc_w, 24.0f * s};
        layout_button(app, L, BTN_PANEL, oc, "Ocultar",
                      "Plegar el panel lateral", "", false, false, false);
        float iy = y + title_h + 6.0f * s;
        float max_h = (L->panel.h - 2.0f * L->pad) *
                      (app->sidebar_tab == 3 ? 0.32f : 0.60f);
        float need = inspector_needed_height(app, inner_w);
        L->inspector_h = minf(need, max_h);
        if (L->inspector_h < 80.0f * s) L->inspector_h = 80.0f * s;
        float tabs_y = iy + L->inspector_h + 8.0f * s;
        L->tabs_y = tabs_y;
        float tab_h = 28.0f * s;
        float tgap = 3.0f * s;
        float tab_w = (inner_w - 3.0f * tgap) / 4.0f;
        L->tab_act = (SDL_FRect){xpad, tabs_y, tab_w, tab_h};
        L->tab_det = (SDL_FRect){xpad + tab_w + tgap, tabs_y, tab_w, tab_h};
        L->tab_graph = (SDL_FRect){xpad + 2.0f * (tab_w + tgap), tabs_y, tab_w, tab_h};
        L->tab_track = (SDL_FRect){xpad + 3.0f * (tab_w + tgap), tabs_y, tab_w, tab_h};
        layout_button(app, L, BTN_TAB_ACT, L->tab_act, "Actividad",
                      "Historial reciente de sucesos aceptados por el motor", "", app->sidebar_tab == 0, false, true);
        layout_button(app, L, BTN_TAB_DET, L->tab_det, "Detalles",
                      "Valores técnicos del estado simulado", "", app->sidebar_tab == 1, false, true);
        layout_button(app, L, BTN_TAB_GRAPH, L->tab_graph, "Serie",
                      "Gráficas de poblaciones, organización y energía a lo largo del tiempo", "", app->sidebar_tab == 2, false, true);
        layout_button(app, L, BTN_TAB_TRACK, L->tab_track, "Estructura",
                      "Seguimiento observacional de la estructura seleccionada: tamaño, composición, energía y transiciones", "", app->sidebar_tab == 3, false, true);
        float cy = tabs_y + tab_h + 8.0f * s;
        float ch = L->panel.y + L->panel.h - L->pad - cy;
        if (ch < 10.0f * s) ch = 10.0f * s;
        L->events_area = (SDL_FRect){xpad, cy, inner_w, ch};
        L->details_area = L->events_area;
        if (app->sidebar_tab == 2) {
            float bw = 156.0f * s, bh = 21.0f * s;
            L->graph_toggle = (SDL_FRect){L->events_area.x + L->events_area.w - bw,
                                          L->events_area.y + L->events_area.h - bh - 1.0f * s,
                                          bw, bh};
            layout_button(app, L, BTN_GRAPH_MODE, L->graph_toggle,
                          app->graph_absolute ? "Escala: absoluta" : "Escala: normalizada",
                          "Alternar entre escala absoluta (compartida) y normalizada (cada serie a su máximo)",
                          "M", app->graph_absolute, false, false);
        }
        float max_x = L->panel.x + L->panel.w - L->pad;
        float iby = inspector_button_y(app, L, iy, inner_w);
        if (app->selected && !app->group_mode && app->sel_index < app->world->count &&
            app->world->sites[app->sel_index].bonds) {
            const char *bl = "Seleccionar grupo enlazado";
            float bw = minf(button_text_width(app, bl) + 2.0f * 9.0f * s, inner_w);
            L->group_btn = (SDL_FRect){xpad, iby, bw, 26.0f * s};
            layout_button(app, L, BTN_GROUP_SELECT, L->group_btn, bl,
                          "Resaltar todos los sitios conectados por enlaces",
                          "G", false, false, false);
        }
        if (app->group_mode) {
            L->group_clear_btn = (SDL_FRect){xpad, iby, inner_w, 26.0f * s};
            layout_button(app, L, BTN_GROUP_CLEAR, L->group_clear_btn, "Volver al sitio seleccionado",
                          "Dejar de seleccionar el grupo y mantener el sitio",
                          "", false, false, false);
        }
        (void)max_x;
    }

    /* Guide card over the map. */
    if (app->origin_scenario >= 0 && L->map.w > 0) {
        float gw = minf(430.0f * s, L->map.w - 24.0f * s);
        float gh = 190.0f * s;
        if (gw < 220.0f * s) gw = maxf(120.0f * s, L->map.w - 24.0f * s);
        L->guide_card = (SDL_FRect){L->map.x + 12.0f * s, L->map.y + 12.0f * s, gw, gh};
        if (app->guide_open) {
            float hw = button_text_width(app, "Ocultar") + 2.0f * 8.0f * s;
            L->guide_hide = (SDL_FRect){L->guide_card.x + gw - hw - 10.0f * s,
                                        L->guide_card.y + 9.0f * s, hw, 23.0f * s};
            layout_button(app, L, BTN_GUIDE_HIDE, L->guide_hide, "Ocultar",
                          "Ocultar la guía de este escenario", "", false, false, false);
        } else {
            L->guide_show = (SDL_FRect){L->map.x + 12.0f * s, L->map.y + 12.0f * s,
                                        160.0f * s, 27.0f * s};
            layout_button(app, L, BTN_GUIDE_SHOW, L->guide_show, "Guía del escenario",
                          "Mostrar la explicación y los objetivos del escenario", "", false, false, false);
        }
    }

    /* Modals. */
    if (app->show_picker) {
        float pw = minf(W - 28.0f * s, 1160.0f * s);
        float ph = minf(H - 20.0f * s, 820.0f * s);
        L->picker_panel = (SDL_FRect){(W - pw) * 0.5f, (H - ph) * 0.5f, pw, ph};
        float pad = 18.0f * s;
        float pleft = L->picker_panel.x + pad;
        float pright = L->picker_panel.x + L->picker_panel.w - pad;
        float ptop = L->picker_panel.y + pad;
        float pbottom = L->picker_panel.y + L->picker_panel.h - pad;
        /* Category tabs in the header, right aligned. */
        float tab_h = 27.0f * s;
        float tab_pad = 9.0f * s;
        const char *tab_labels[2] = {"Aprendizaje guiado", "Universo experimental"};
        const char *tab_tips[2] = {
            "Escenarios pequeños para observar una regla concreta paso a paso",
            "Mundos libres de materia dispersa y creación de condiciones iniciales"
        };
        float tw[2];
        tw[0] = button_text_width(app, tab_labels[0]) + 2.0f * tab_pad;
        tw[1] = button_text_width(app, tab_labels[1]) + 2.0f * tab_pad;
        float tab_total = tw[0] + tw[1] + 3.0f * s;
        float tab_x = pright - tab_total;
        L->picker_tabs[0] = (SDL_FRect){tab_x, ptop - 2.0f * s, tw[0], tab_h};
        L->picker_tabs[1] = (SDL_FRect){tab_x + tw[0] + 3.0f * s, ptop - 2.0f * s, tw[1], tab_h};
        if (tab_x < pleft + 150.0f * s) {
            /* Narrow windows: place tabs on their own row under the description. */
            L->picker_tabs[0].x = pleft;
            L->picker_tabs[1].x = pleft + tw[0] + 3.0f * s;
            L->picker_tabs[0].y = ptop + 62.0f * s;
            L->picker_tabs[1].y = ptop + 62.0f * s;
        }
        bool tabs_below = L->picker_tabs[0].y > ptop + 10.0f * s;
        layout_button(app, L, BTN_PICKER_GUIDED, L->picker_tabs[0], tab_labels[0],
                      tab_tips[0], "", app->picker_tab == 0, false, true);
        layout_button(app, L, BTN_PICKER_LAB, L->picker_tabs[1], tab_labels[1],
                      tab_tips[1], "", app->picker_tab == 1, false, true);
        float top = ptop + 68.0f * s + (tabs_below ? 34.0f * s : 0.0f);
        float bottom = pbottom - (app->picker_can_close ? 34.0f * s : 18.0f * s);
        float gap = 9.0f * s;
        float cw = (L->picker_panel.w - 2.0f * pad - gap) * 0.5f;
        int n = 0;
        if (app->picker_tab == 0) {
            for (int i = 0; i < life_scenario_count() && n < UI_MAX_PICKER_CARDS; ++i) {
                const LifeScenarioInfo *info = life_scenario_info(i);
                if (info && info->category == LIFE_SCENARIO_GUIDED) L->picker_scenario[n++] = i;
            }
            L->picker_card_count = n;
            int rows = (n + 1) / 2;
            if (rows < 1) rows = 1;
            float ch = (bottom - top - (float)(rows - 1) * gap) / (float)rows;
            for (int i = 0; i < n; ++i) {
                int col = i % 2, row = i / 2;
                L->picker_cards[i] = (SDL_FRect){
                    pleft + (float)col * (cw + gap),
                    top + (float)row * (ch + gap), cw, ch
                };
            }
        } else {
            for (int i = 0; i < life_scenario_count() && n < UI_MAX_PICKER_CARDS; ++i) {
                const LifeScenarioInfo *info = life_scenario_info(i);
                if (info && info->category == LIFE_SCENARIO_EXPERIMENTAL) L->picker_scenario[n++] = i;
            }
            L->picker_card_count = n;
            float ch = minf(180.0f * s, (bottom - top) * 0.30f);
            if (ch < 96.0f * s) ch = 96.0f * s;
            float card_w = n > 2 ? (L->picker_panel.w - 2.0f * pad -
                                    (float)(n - 1) * gap) / (float)n : cw;
            for (int i = 0; i < n; ++i) {
                L->picker_cards[i] = (SDL_FRect){
                    pleft + (float)i * (card_w + gap), top, card_w, ch
                };
            }
            float ly = top + ch + 12.0f * s;
            float lh = minf(296.0f * s, bottom - ly);
            if (lh < 92.0f * s) lh = 92.0f * s;
            L->lab_panel = (SDL_FRect){pleft, ly, L->picker_panel.w - 2.0f * pad, lh};
            float lp = 14.0f * s;
            float lx = L->lab_panel.x + lp;
            float lw = L->lab_panel.w - 2.0f * lp;
            float ly0 = L->lab_panel.y + lp + 24.0f * s;
            float bh = 28.0f * s;
            float bgap = 6.0f * s;
            float bw = (lw - 2.0f * bgap) / 3.0f;
            L->lab_density = (SDL_FRect){lx, ly0, bw, bh};
            L->lab_heat = (SDL_FRect){lx + bw + bgap, ly0, bw, bh};
            L->lab_chem = (SDL_FRect){lx + 2.0f * (bw + bgap), ly0, bw, bh};
            layout_button(app, L, BTN_LAB_DENSITY, L->lab_density, lab_density_label(app->lab_density),
                          "Cambiar la densidad inicial de materia (200, 450 o 700 por mil)",
                          "", false, false, false);
            layout_button(app, L, BTN_LAB_HEAT, L->lab_heat, lab_heat_label(app->lab_heat),
                          "Cambiar el calor inicial máximo por sitio (0, 12 o 40)",
                          "", false, false, false);
            layout_button(app, L, BTN_LAB_CHEM, L->lab_chem, lab_chem_label(app->lab_extended),
                          "Alternar entre química base (A, B, C) y química extendida (añade D y carga útil)",
                          "", app->lab_extended, false, false);
            float row2 = ly0 + bh + 10.0f * s;
            float create_w = minf(lw * 0.36f, button_text_width(app, "Crear universo") + 2.0f * 12.0f * s);
            float sw = 30.0f * s;
            L->lab_seed_minus = (SDL_FRect){lx, row2, sw, bh};
            L->lab_seed_display = (SDL_FRect){lx + sw + 4.0f * s, row2,
                                              maxf(120.0f * s, lw - create_w - 2.0f * sw - 20.0f * s), bh};
            L->lab_seed_plus = (SDL_FRect){L->lab_seed_display.x + L->lab_seed_display.w + 4.0f * s,
                                           row2, sw, bh};
            L->lab_create = (SDL_FRect){lx + lw - create_w, row2, create_w, bh};
            layout_button(app, L, BTN_LAB_SEED_MINUS, L->lab_seed_minus, "−",
                          "Semilla anterior para el nuevo universo", "", false, false, false);
            layout_button(app, L, BTN_LAB_SEED_PLUS, L->lab_seed_plus, "+",
                          "Semilla siguiente para el nuevo universo", "", false, false, false);
            layout_button(app, L, BTN_LAB_CREATE, L->lab_create, "Crear universo",
                          "Crear un mundo disperso 64×64 con estas condiciones iniciales",
                          "", false, false, false);
            float row3 = row2 + bh + 8.0f * s;
            L->lab_supply = (SDL_FRect){lx, row3, bw, bh};
            L->lab_collective = (SDL_FRect){lx + bw + bgap, row3, bw, bh};
            L->lab_reorg = (SDL_FRect){lx + 2.0f * (bw + bgap), row3, bw, bh};
            layout_button(app, L, BTN_LAB_SUPPLY, L->lab_supply,
                          lab_supply_label(app->lab_supply),
                          "Reservorio externo: ninguno, finito, constante o variable (la tasa es por unidad virtual)",
                          "", app->lab_supply > 0, false, false);
            layout_button(app, L, BTN_LAB_COLLECTIVE, L->lab_collective,
                          lab_toggle_label("Colectivo", app->lab_collective),
                          "Activar movimiento rígido de grupos enlazados pagado con carga",
                          "", app->lab_collective, false, false);
            layout_button(app, L, BTN_LAB_REORG, L->lab_reorg,
                          lab_toggle_label("Reorg.", app->lab_reorg),
                          "Activar reorganización local de enlaces conservando energía",
                          "", app->lab_reorg, false, false);
            float row4 = row3 + bh + 8.0f * s;
            L->lab_compart = (SDL_FRect){lx, row4, bw, bh};
            L->lab_spatial = (SDL_FRect){lx + bw + bgap, row4, bw, bh};
            L->lab_copy = (SDL_FRect){lx + 2.0f * (bw + bgap), row4, bw, bh};
            layout_button(app, L, BTN_LAB_COMPART, L->lab_compart,
                          lab_toggle_label("Paredes", app->lab_compartments),
                          "Activar compartimentos: los grupos enlazados bloquean la difusión en sus aristas",
                          "", app->lab_compartments, false, false);
            layout_button(app, L, BTN_LAB_SPATIAL, L->lab_spatial,
                          lab_toggle_label("Entorno esp.", app->lab_spatial),
                          "Restringir el suministro a la mitad izquierda y añadir un sumidero térmico contable a la derecha",
                          "", app->lab_spatial, false, false);
            layout_button(app, L, BTN_LAB_COPY, L->lab_copy,
                          lab_toggle_label("Copia estructural", app->lab_copy),
                          "Activar la copia estructural programada por plantilla (mecanismo diseñado, no autoorganización)",
                          "", app->lab_copy, false, false);
            float row5 = row4 + bh + 8.0f * s;
            L->lab_structchem = (SDL_FRect){lx, row5, bw, bh};
            L->lab_targeted = (SDL_FRect){lx + bw + bgap, row5, bw, bh};
            layout_button(app, L, BTN_LAB_STRUCTCHEM, L->lab_structchem,
                          lab_toggle_label("Quím. estructural", app->lab_structchem),
                          "Activar química estructural: incorporación, liberación y transmutación en sitios enlazados",
                          "", app->lab_structchem, false, false);
            layout_button(app, L, BTN_LAB_TARGETED, L->lab_targeted,
                          lab_toggle_label("Suministro dirigido", app->lab_targeted),
                          "Muestrear el suministro dentro de la zona en lugar de descartar intentos fuera de ella",
                          "", app->lab_targeted, false, false);
        }
        if (app->picker_can_close) {
            float bw = button_text_width(app, "Volver") + 2.0f * 10.0f * s;
            L->picker_close = (SDL_FRect){
                pright - bw, pbottom - 26.0f * s, bw, 26.0f * s
            };
            layout_button(app, L, BTN_PICKER_CLOSE, L->picker_close, "Volver",
                          "Cerrar el selector y volver al mundo actual", "Esc", false, false, false);
        }
    }
    if (app->show_help) {
        float pw = minf(W - 32.0f * s, 960.0f * s);
        float ph = minf(H - 24.0f * s, 730.0f * s);
        L->help_panel = (SDL_FRect){(W - pw) * 0.5f, (H - ph) * 0.5f, pw, ph};
        float pad = 18.0f * s;
        float bw = button_text_width(app, "Cerrar") + 2.0f * 10.0f * s;
        L->help_close = (SDL_FRect){
            L->help_panel.x + L->help_panel.w - pad - bw,
            L->help_panel.y + pad - 2.0f * s, bw, 26.0f * s
        };
        layout_button(app, L, BTN_HELP_CLOSE, L->help_close, "Cerrar",
                      "Cerrar la ayuda", "Esc", false, false, false);
    }
}

static bool rect_contains(SDL_FRect r, float x, float y) {
    return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

/* ==========================================================================
 * World lifecycle, event polling and stepping
 * ========================================================================== */

static void toast(App *app, const char *msg) {
    snprintf(app->toast, sizeof app->toast, "%s", msg);
    app->toast_until = now_seconds() + 3.2;
}
static void update_event_mask(App *app) {
    uint32_t mask = LIFE_EMASK_MOVE | LIFE_EMASK_REACTION | LIFE_EMASK_BOND |
                    LIFE_EMASK_CONTROL | LIFE_EMASK_EXCHANGE | LIFE_EMASK_COLLECTIVE |
                    LIFE_EMASK_STRUCT | LIFE_EMASK_EXTENDED | LIFE_EMASK_REORG |
                    LIFE_EMASK_CARRY | LIFE_EMASK_STRUCTCHEM |
                    LIFE_EMASK_BONDPROPS;
    if (app->view == LIFE_VIEW_HEAT || app->view == LIFE_VIEW_ENERGY)
        mask |= LIFE_EMASK_DIFFUSION;
    life_events_set_mask(app->world, mask);
}
static void update_event_mask(App *app);
static void history_record(App *app);
static void reset_after_world_change(App *app, bool fit) {
    app->selected = false;
    app->group_mode = false;
    app->sel_prev_valid = false;
    app->sel_event_seen = false;
    app->sel_group_valid = false;
    app->sel_has_notice = false;
    app->sel_notice[0] = 0;
    app->has_focus_event = false;
    app->effect_count = 0;
    app->recent_count = 0;
    app->recent_total = UINT64_MAX;
    app->recent_tick = UINT64_MAX;
    app->event_scroll = 0;
    app->stats_valid = false;
    app->group_label_valid = false;
    app->group_ident_valid = false;
    app->group_ident_stable = false;
    app->group_ident_since = 0;
    app->group_ident_changes = 0;
    life_tracker_free(&app->tracker);
    life_tracker_init(&app->tracker);
    app->tracker_ready = false;
    app->tracker_seen_tick = 0;
    app->track_mark_count = 0;
    app->track_log_scroll = 0;
    app->drawn_tick = UINT64_MAX;
    app->palette_valid = false;
    app->texture_dirty = true;
    app->accumulator = 0.0;
    app->dragging = false;
    app->drag_candidate = false;
    app->drag_moved = false;
    app->sel_event_seen = false;
    app->focus_keyboard = false;
    app->focus_id = 0;
    app->focus_card = -1;
    app->sidebar_tab = 0;
    app->history_count = 0;
    app->history_head = 0;
    app->history_last_tick = UINT64_MAX;
    app->details_scroll = 0;
    if (app->world && app->world->sites) {
        (void)life_events_enable(app->world, LIFE_EMASK_ALL);
        app->events_ready = true;
        app->last_seq = 0;
        update_event_mask(app);
        app->history_last_tick = UINT64_MAX;
        history_record(app);
    }
    if (fit) app->fit_pending = true;
}
static bool choose_scenario(App *app, int idx) {
    const LifeScenarioInfo *info = life_scenario_info(idx);
    if (!info) return false;
    LifeWorld nw = {0};
    if (!life_scenario_create(&nw, idx)) return false;
    life_world_destroy(app->world);
    *app->world = nw;
    app->origin_scenario = idx;
    app->origin_config = app->world->config;
    app->origin_seed = app->world->history.seed;
    app->origin_load_path[0] = 0;
    if (app->origin_world_valid) {
        life_world_destroy(&app->origin_world);
        app->origin_world_valid = false;
    }
    app->view = (LifeView)info->suggested_view;
    app->paused = info->start_paused;
    app->guide_open = true;
    app->sidebar_tab = 0;
    app->show_picker = false;
    app->show_help = false;
    reset_after_world_change(app, true);
    char msg[160];
    snprintf(msg, sizeof msg, "Escenario abierto: %s", info->name);
    toast(app, msg);
    return true;
}
static bool create_lab_world(App *app) {
    LifeConfig c = life_default_config();
    c.width = 64; c.height = 64;
    c.density = lab_density_value(app->lab_density);
    c.heat = lab_heat_value(app->lab_heat);
    c.mutation = 25; c.substeps = 1; c.flux = 0;
    bool need_energy = app->lab_supply > 0 || app->lab_spatial;
    bool extended = app->lab_extended || app->lab_spatial || app->lab_structchem;
    if (app->lab_targeted) need_energy = true;
    c.phases = LIFE_ALL;
    if (extended) c.phases |= LIFE_EXTENDED;
    if (app->lab_collective) c.phases |= LIFE_COLLECTIVE;
    if (app->lab_reorg) c.phases |= LIFE_REORGANIZE;
    if (app->lab_compartments) c.phases |= LIFE_COMPARTMENTS;
    if (app->lab_copy) c.phases |= LIFE_STRUCT_COPY;
    if (app->lab_structchem) c.phases |= LIFE_STRUCT_CHEM;
    if (need_energy) c.phases |= LIFE_OPEN_ENERGY;
    if (app->lab_spatial || app->lab_targeted) c.phases |= LIFE_SPATIAL_ENERGY;
    if (app->lab_targeted) c.phases |= LIFE_SUPPLY_TARGETED;
    if (need_energy) {
        int mode = app->lab_supply;
        if (app->lab_spatial && mode == 0) mode = 1;
        c.ext_mode = mode == 3 ? LIFE_EXT_VARIABLE :
                     mode == 2 ? LIFE_EXT_CONSTANT : LIFE_EXT_FINITE;
        c.ext_stock = 200;
        c.ext_rate = mode >= 2 ? 2 : 0;
        c.ext_period = 20; c.ext_xfer = 4;
        if (app->lab_spatial || app->lab_targeted) {
            c.supply_zone = LIFE_ZONE_LEFT;
            c.sink_zone = LIFE_SINK_RIGHT;
            c.sink_rate = 1;
        }
    }
    c.boundary = LIFE_PERIODIC; c.mode = LIFE_DISPERSED;
    uint64_t seed = lab_seed_value(app->lab_seed_offset);
    LifeWorld nw = {0};
    if (!life_world_create(&nw, &c, seed)) return false;
    life_world_destroy(app->world);
    *app->world = nw;
    app->origin_scenario = -1;
    app->origin_config = app->world->config;
    app->origin_seed = seed;
    app->origin_load_path[0] = 0;
    if (app->origin_world_valid) {
        life_world_destroy(&app->origin_world);
        app->origin_world_valid = false;
    }
    app->view = LIFE_VIEW_MATTER;
    app->paused = true;
    app->guide_open = false;
    app->sidebar_tab = 0;
    app->show_picker = false;
    app->show_help = false;
    reset_after_world_change(app, true);
    char msg[256];
    snprintf(msg, sizeof msg,
             "Universo experimental creado: 64×64, densidad %u, calor %u, %s, %s, semilla %" PRIu64,
             c.density, c.heat, extended ? "química extendida" : "química base",
             c.phases & LIFE_OPEN_ENERGY ? lab_supply_label(app->lab_supply) : "sin reservorio",
             seed);
    toast(app, msg);
    return true;
}
static bool restart_world(App *app) {
    LifeWorld nw = {0};
    bool ok = false;
    if (app->origin_scenario >= 0)
        ok = life_scenario_create(&nw, app->origin_scenario);
    else if (app->origin_world_valid)
        ok = life_world_clone(&nw, &app->origin_world);
    else if (app->origin_load_path[0])
        ok = life_load(&nw, app->origin_load_path);
    else
        ok = life_world_create(&nw, &app->origin_config, app->origin_seed);
    if (!ok) return false;
    life_world_destroy(app->world);
    *app->world = nw;
    app->paused = true;
    if (app->origin_scenario >= 0) app->guide_open = true;
    reset_after_world_change(app, true);
    toast(app, "Estado inicial restaurado con la misma semilla");
    return true;
}
static void effect_push(App *app, const LifeEvent *ev, double now) {
    if (app->effect_count >= UI_MAX_EFFECTS) {
        memmove(&app->effects[0], &app->effects[1],
                (size_t)(UI_MAX_EFFECTS - 1) * sizeof app->effects[0]);
        app->effect_count = UI_MAX_EFFECTS - 1;
    }
    VisualEffect *fx = &app->effects[app->effect_count++];
    fx->ev = *ev;
    fx->born = now;
    fx->ttl = event_ttl(ev);
}
static void poll_events(App *app, bool replace_effects) {
    if (!app->world) return;
    if (replace_effects) app->effect_count = 0;
    LifeEvent buf[UI_POLL_BATCH];
    uint64_t after = app->last_seq;
    double now = now_seconds();
    for (int batch = 0; batch < 128; ++batch) {
        uint64_t next = after;
        size_t n = life_events_poll(app->world, after, buf, UI_POLL_BATCH, &next);
        if (n == 0) { after = next > after ? next : after; break; }
        for (size_t i = 0; i < n; ++i) {
            effect_push(app, &buf[i], now);
            bool involves_sel = buf[i].index == app->sel_index ||
                                buf[i].other == app->sel_index;
            if (app->selected && app->group_mode && app->bfs_mark &&
                app->sel_group_stamp) {
                size_t count = app->world->count;
                bool in_idx = buf[i].index < count &&
                    app->bfs_mark[buf[i].index] == app->sel_group_stamp;
                bool in_other = buf[i].other < count &&
                    app->bfs_mark[buf[i].other] == app->sel_group_stamp;
                involves_sel = in_idx || in_other;
            }
            if (app->selected && involves_sel) {
                app->sel_event = buf[i];
                app->sel_event_seen = true;
            }
        }
        after = next;
    }
    app->last_seq = after;
}
static void expire_effects(App *app, double now) {
    if (app->paused || app->effect_count == 0) return;
    int w = 0;
    for (int i = 0; i < app->effect_count; ++i) {
        if (now - app->effects[i].born < app->effects[i].ttl)
            app->effects[w++] = app->effects[i];
    }
    app->effect_count = w;
}
static bool set_view(App *app, LifeView view) {
    if (view < LIFE_VIEW_MATTER || view > LIFE_VIEW_CHARGE) return false;
    if (app->view != view) {
        app->view = view;
        app->texture_dirty = true;
        app->palette_valid = false;
        update_event_mask(app);
    }
    return true;
}
static void tracker_mark_push(App *app, const LifeTrackLog *lg, double now) {
    if (lg->kind != LIFE_TRACK_SPLIT && lg->kind != LIFE_TRACK_MERGE) return;
    if (app->track_mark_count >= UI_TRACK_MARKS) {
        memmove(&app->track_marks[0], &app->track_marks[1],
                (size_t)(UI_TRACK_MARKS - 1) * sizeof app->track_marks[0]);
        app->track_mark_count = UI_TRACK_MARKS - 1;
    }
    TrackMark *m = &app->track_marks[app->track_mark_count++];
    m->kind = lg->kind;
    m->id = lg->id;
    m->other = lg->other;
    m->site = lg->site;
    m->tick = lg->tick;
    m->born = now;
}
static void tracker_advance_ui(App *app) {
    if (!app->tracker_ready || !app->world) return;
    uint64_t tick = app->world->history.tick;
    if (!life_tracker_advance(&app->tracker, app->world)) return;
    LifeTrackLog logs[LIFE_TRACK_LOG_MAX];
    size_t n = life_tracker_log_recent(&app->tracker, logs, LIFE_TRACK_LOG_MAX);
    double now = now_seconds();
    for (size_t k = 0; k < n; ++k) {
        if (logs[k].tick <= app->tracker_seen_tick || logs[k].tick > tick) continue;
        tracker_mark_push(app, &logs[k], now);
    }
    app->tracker_seen_tick = tick;
}
static void step_single(App *app) {
    app->sel_event_seen = false;
    if (!life_step(app->world, NULL)) {
        toast(app, "No se pudo avanzar: límite de tiempo simulado alcanzado");
        app->paused = true;
        return;
    }
    tracker_advance_ui(app);
    poll_events(app, true);
    refresh_selection_state(app, true);
    history_record(app);
    app->texture_dirty = true;
}
static void run_steps(App *app, unsigned *done) {
    app->sel_event_seen = false;
    unsigned steps = 0;
    while (app->accumulator >= 1.0 && steps < 128) {
        if (!life_step(app->world, NULL)) {
            toast(app, "No se pudo avanzar: límite de tiempo simulado alcanzado");
            app->paused = true;
            app->accumulator = 0;
            break;
        }
        tracker_advance_ui(app);
        app->accumulator -= 1.0;
        ++steps;
    }
    if (steps > 0) {
        if (app->accumulator >= 1.0) app->accumulator = 0;
        poll_events(app, false);
        refresh_selection_state(app, true);
        app->texture_dirty = true;
    }
    if (done) *done = steps;
}
static void refresh_stats(App *app) {
    if (!app->world) return;
    if (app->stats_valid && app->stats_tick == app->world->history.tick) return;
    app->totals = life_totals(app->world);
    if (!life_groups(app->world, &app->groups)) {
        app->groups = (LifeGroups){0};
    }
    app->stats_tick = app->world->history.tick;
    app->stats_valid = true;
}
static void refresh_recent(App *app) {
    if (!app->world) return;
    uint64_t total = life_events_total(app->world);
    uint64_t tick = app->world->history.tick;
    if (app->recent_total == total && app->recent_tick == tick) return;
    app->recent_count = (int)life_events_recent(app->world, app->recent, UI_MAX_EVENTS_SHOWN * 2);
    app->recent_total = total;
    app->recent_tick = tick;
}
static void history_record(App *app) {
    if (!app->world) return;
    refresh_stats(app);
    uint64_t tick = app->world->history.tick;
    if (app->history_count > 0 && app->history_last_tick == tick) return;
    UiSample *sm = &app->history[app->history_head];
    memset(sm, 0, sizeof *sm);
    sm->tick = tick;
    sm->energy = app->totals.energy;
    sm->heat = app->totals.heat;
    sm->charge = app->totals.charge;
    sm->reservoir = app->world->external.reservoir;
    sm->bonds = app->totals.bonds;
    sm->groups = app->groups.groups;
    sm->cycles = app->groups.cycles;
    for (unsigned t = 0; t < LIFE_TYPE_COUNT; ++t) sm->count[t] = app->totals.type_count[t];
    app->history_head = (app->history_head + 1) % UI_HISTORY_SAMPLES;
    if (app->history_count < UI_HISTORY_SAMPLES) ++app->history_count;
    app->history_last_tick = tick;
}
static const UiSample *history_at(const App *app, int k) {
    int idx = (app->history_head - app->history_count + k) % UI_HISTORY_SAMPLES;
    if (idx < 0) idx += UI_HISTORY_SAMPLES;
    return &app->history[idx];
}
static double sample_field(const UiSample *sm, int field) {
    switch (field) {
    case 0: return (double)sm->count[LIFE_A];
    case 1: return (double)sm->count[LIFE_B];
    case 2: return (double)sm->count[LIFE_C];
    case 3: return (double)sm->count[LIFE_D];
    case 4: return (double)sm->count[LIFE_R];
    case 5: return (double)sm->bonds;
    case 6: return (double)sm->groups;
    case 7: return (double)sm->cycles;
    case 8: return (double)sm->heat;
    case 9: return (double)sm->charge;
    case 10: return (double)sm->reservoir;
    default: return 0.0;
    }
}
static void graph_panel(App *app, SDL_FRect r, const char *title, const char *summary,
                        const int *fields, const SDL_Color *colors, int nseries, float s,
                        bool absolute) {
    panel_rect(app, r, 6.0f * s, rgba(17, 26, 38, 255), rgba(33, 48, 66, 255));
    float lh = 15.0f * s;
    draw_text(app, F_SMALL, COL_MUTED, r.x + 7.0f * s, r.y + 4.0f * s, title);
    if (summary && *summary) {
        float sw = (float)text_width(app, F_SMALL, summary);
        float sx = r.x + r.w - 7.0f * s - sw;
        if (sx > r.x + 7.0f * s + (float)text_width(app, F_SMALL, title) + 8.0f * s)
            draw_text(app, F_SMALL, COL_ACCENT, sx, r.y + 4.0f * s, summary);
    }
    SDL_FRect plot = {r.x + 7.0f * s, r.y + lh + 5.0f * s,
                      r.w - 14.0f * s, r.h - lh - 12.0f * s};
    if (plot.w < 8.0f || plot.h < 6.0f) return;
    fill_rect(app, plot.x, plot.y, plot.w, plot.h, rgba(11, 18, 27, 255));
    fill_rect(app, plot.x, plot.y + plot.h - 1.0f, plot.w, 1.0f, with_alpha(COL_BORDER, 140));
    int n = app->history_count;
    if (n < 1) return;
    int start = n > 200 ? n - 200 : 0;
    int m = n - start;
    double shared_max = 0.0;
    if (absolute) {
        for (int si = 0; si < nseries; ++si)
            for (int k = start; k < n; ++k) {
                double v = sample_field(history_at(app, k), fields[si]);
                if (v > shared_max) shared_max = v;
            }
    }
    double shown_max = 0.0;
    for (int si = 0; si < nseries; ++si) {
        double maxv = 0.0;
        if (absolute) maxv = shared_max;
        else {
            for (int k = start; k < n; ++k) {
                double v = sample_field(history_at(app, k), fields[si]);
                if (v > maxv) maxv = v;
            }
        }
        if (maxv > shown_max) shown_max = maxv;
        if (maxv <= 0.0) continue;
        SDL_Color c = colors[si];
        set_color(app, c);
        int px = 0, py = 0;
        bool have = false;
        for (int j = 0; j < m; ++j) {
            double v = sample_field(history_at(app, start + j), fields[si]);
            float x = m > 1 ? plot.x + (float)j * plot.w / (float)(m - 1) : plot.x + plot.w * 0.5f;
            float y = plot.y + plot.h - 1.0f - (float)(v / maxv) * (plot.h - 2.0f);
            int ix = (int)lroundf(x), iy = (int)lroundf(y);
            if (have) SDL_RenderLine(app->renderer, (float)px, (float)py, (float)ix, (float)iy);
            px = ix; py = iy; have = true;
        }
    }
    if (shown_max > 0.0) {
        char scale_lbl[96];
        snprintf(scale_lbl, sizeof scale_lbl, "máx %.0f u. (%s)",
                 shown_max, absolute ? "escala común" : "por serie");
        draw_text(app, F_SMALL, COL_DIM, plot.x + 4.0f * s,
                  plot.y + plot.h - 15.0f * s, scale_lbl);
    }
}
static void draw_history_graph(App *app, Layout *L) {
    float s = L->scale;
    SDL_FRect area = L->events_area;
    if (area.h < 30.0f * s) return;
    history_record(app);
    if (app->history_count == 0) return;
    const UiSample *last = history_at(app, app->history_count - 1);
    const UiSample *first = history_at(app, 0);
    bool absolute = app->graph_absolute;
    char sm[160];
    float gap = 6.0f * s;
    float plots_h = area.h - 24.0f * s;
    if (plots_h < 24.0f * s) plots_h = area.h;
    float ph = (plots_h - 2.0f * gap) / 3.0f;
    float y = area.y;
    snprintf(sm, sizeof sm, "A %llu · B %llu · C %llu · D %llu u.",
             (unsigned long long)last->count[LIFE_A], (unsigned long long)last->count[LIFE_B],
             (unsigned long long)last->count[LIFE_C], (unsigned long long)last->count[LIFE_D]);
    int f1[4] = {0, 1, 2, 3};
    SDL_Color c1[4] = {type_color(LIFE_A), type_color(LIFE_B), type_color(LIFE_C), type_color(LIFE_D)};
    graph_panel(app, (SDL_FRect){area.x, y, area.w, ph},
                absolute ? "Población (escala absoluta)" : "Población (normalizada por serie)",
                sm, f1, c1, 4, s, absolute);
    y += ph + gap;
    snprintf(sm, sizeof sm, "enlaces %llu · grupos %llu · ciclos %llu",
             (unsigned long long)last->bonds, (unsigned long long)last->groups,
             (unsigned long long)last->cycles);
    int f2[3] = {5, 6, 7};
    SDL_Color c2[3] = {COL_ACCENT, COL_OK, rgba(179, 136, 255, 255)};
    graph_panel(app, (SDL_FRect){area.x, y, area.w, ph},
                absolute ? "Organización (escala absoluta)" : "Organización (normalizada)",
                sm, f2, c2, 3, s, absolute);
    y += ph + gap;
    bool open_energy = (app->world->config.phases & LIFE_OPEN_ENERGY) != 0;
    if (open_energy)
        snprintf(sm, sizeof sm, "calor %llu · carga %llu · reservorio %llu u.",
                 (unsigned long long)last->heat, (unsigned long long)last->charge,
                 (unsigned long long)last->reservoir);
    else
        snprintf(sm, sizeof sm, "calor %llu · carga %llu u.",
                 (unsigned long long)last->heat, (unsigned long long)last->charge);
    int f3[3] = {8, 9, 10};
    SDL_Color c3[3] = {COL_WARN, rgba(94, 234, 212, 255), rgba(250, 204, 21, 255)};
    graph_panel(app, (SDL_FRect){area.x, y, area.w, ph},
                absolute ? "Energía (escala absoluta, u.)" : "Energía (normalizada)",
                sm, f3, c3, open_energy ? 3 : 2, s, absolute);
    char foot[160];
    if (app->history_count == 1) snprintf(foot, sizeof foot, "t=%" PRIu64 " · 1 muestra", first->tick);
    else snprintf(foot, sizeof foot, "t=%" PRIu64 " → %" PRIu64 " · %d muestras",
                  first->tick, last->tick, app->history_count);
    draw_text(app, F_SMALL, COL_DIM, area.x + 2.0f * s, area.y + area.h - 12.0f * s, foot);
}

/* ==========================================================================
 * World rendering (read-only)
 * ========================================================================== */

static void world_screen_rect(App *app, float *x, float *y, float *w, float *h) {
    double sx0, sy0, sx1, sy1;
    life_camera_world_to_screen(&app->cam, 0.0, 0.0, &sx0, &sy0);
    life_camera_world_to_screen(&app->cam, (double)app->world->config.width,
                                (double)app->world->config.height, &sx1, &sy1);
    if (x) *x = (float)sx0;
    if (y) *y = (float)sy0;
    if (w) *w = (float)(sx1 - sx0);
    if (h) *h = (float)(sy1 - sy0);
}
static void site_center(App *app, uint32_t idx, float *cx, float *cy) {
    uint32_t w = app->world->config.width;
    if (!w) { *cx = *cy = 0; return; }
    double sx, sy;
    life_camera_world_to_screen(&app->cam, (double)(idx % w) + 0.5,
                                (double)(idx / w) + 0.5, &sx, &sy);
    *cx = (float)sx; *cy = (float)sy;
}
static void site_cell_rect(App *app, uint32_t idx, SDL_FRect *r) {
    double x, y, w, h;
    if (!life_camera_site_rect(&app->cam, app->world->config.width,
                               app->world->config.height, idx, &x, &y, &w, &h)) {
        *r = (SDL_FRect){0, 0, 0, 0};
        return;
    }
    *r = (SDL_FRect){(float)x, (float)y, (float)w, (float)h};
}
static bool ensure_texture(App *app) {
    int ww = (int)app->world->config.width, wh = (int)app->world->config.height;
    if (app->texture && app->tex_w == ww && app->tex_h == wh) return true;
    if (app->texture) { SDL_DestroyTexture(app->texture); app->texture = NULL; }
    app->texture = SDL_CreateTexture(app->renderer, SDL_PIXELFORMAT_RGBA8888,
                                     SDL_TEXTUREACCESS_STREAMING, ww, wh);
    if (!app->texture) return false;
    SDL_SetTextureScaleMode(app->texture, SDL_SCALEMODE_NEAREST);
    app->tex_w = ww;
    app->tex_h = wh;
    app->texture_dirty = true;
    return true;
}
static bool update_world_texture(App *app) {
    if (!ensure_texture(app)) return false;
    uint64_t tick = app->world->history.tick;
    if (!app->texture_dirty && app->palette_valid && app->palette.view == app->view &&
        app->drawn_tick == tick) return true;
    if (!app->palette_valid || app->palette.view != app->view) {
        life_palette_init(&app->palette, app->view, app->world->config.heat);
        app->palette_valid = true;
    }
    void *pixels = NULL;
    int pitch = 0;
    if (!SDL_LockTexture(app->texture, NULL, &pixels, &pitch)) return false;
    bool ok = pitch > 0 && (size_t)pitch <= SIZE_MAX / app->world->config.height &&
        life_view_write(&app->palette, app->world, pixels, (size_t)pitch,
                        (size_t)pitch * app->world->config.height);
    SDL_UnlockTexture(app->texture);
    if (!ok) return false;
    app->drawn_tick = tick;
    app->texture_dirty = false;
    return true;
}
static void visible_range(App *app, Layout *L, uint32_t *x0, uint32_t *y0,
                          uint32_t *x1, uint32_t *y1) {
    double wx0, wy0, wx1, wy1;
    life_camera_screen_to_world(&app->cam, L->map.x, L->map.y, &wx0, &wy0);
    life_camera_screen_to_world(&app->cam, L->map.x + L->map.w, L->map.y + L->map.h, &wx1, &wy1);
    double fx0 = floor(wx0), fy0 = floor(wy0), fx1 = ceil(wx1), fy1 = ceil(wy1);
    if (fx0 < 0) fx0 = 0;
    if (fy0 < 0) fy0 = 0;
    double mw = (double)app->world->config.width, mh = (double)app->world->config.height;
    if (fx1 > mw) fx1 = mw;
    if (fy1 > mh) fy1 = mh;
    if (fx1 <= fx0) fx1 = fx0 + 1;
    if (fy1 <= fy0) fy1 = fy0 + 1;
    if (fx0 > mw - 1) fx0 = mw > 0 ? mw - 1 : 0;
    if (fy0 > mh - 1) fy0 = mh > 0 ? mh - 1 : 0;
    *x0 = (uint32_t)fx0; *y0 = (uint32_t)fy0;
    *x1 = (uint32_t)fx1; *y1 = (uint32_t)fy1;
}
static void draw_world_grid(App *app, Layout *L, uint32_t x0, uint32_t y0,
                            uint32_t x1, uint32_t y1, float side) {
    if (side < 10.0f) return;
    float s = (float)app->scale;
    SDL_Color grid = rgba(30, 46, 64, 150);
    double lx0, ly0, lx1, ly1;
    life_camera_world_to_screen(&app->cam, 0.0, 0.0, &lx0, &ly0);
    life_camera_world_to_screen(&app->cam, (double)app->world->config.width,
                                (double)app->world->config.height, &lx1, &ly1);
    float top = maxf((float)ly0, L->map.y);
    float bot = minf((float)ly1, L->map.y + L->map.h);
    float lef = maxf((float)lx0, L->map.x);
    float rig = minf((float)lx1, L->map.x + L->map.w);
    if (bot <= top || rig <= lef) return;
    set_color(app, grid);
    for (uint32_t x = x0; x <= x1 && x <= app->world->config.width; ++x) {
        double sx, sy;
        life_camera_world_to_screen(&app->cam, (double)x, 0.0, &sx, &sy);
        if ((float)sx >= lef && (float)sx <= rig)
            SDL_RenderLine(app->renderer, (float)sx, top, (float)sx, bot);
    }
    for (uint32_t y = y0; y <= y1 && y <= app->world->config.height; ++y) {
        double sx, sy;
        life_camera_world_to_screen(&app->cam, 0.0, (double)y, &sx, &sy);
        if ((float)sy >= top && (float)sy <= bot)
            SDL_RenderLine(app->renderer, lef, (float)sy, rig, (float)sy);
    }
    (void)s;
}
static void draw_world_links(App *app, Layout *L, uint32_t x0, uint32_t y0,
                             uint32_t x1, uint32_t y1) {
    (void)L;
    const LifeWorld *w = app->world;
    uint32_t ww = w->config.width, wh = w->config.height;
    float side = (float)app->cam.scale;
    bool structure = app->view == LIFE_VIEW_STRUCTURE;
    if (structure) {
        if (side < 2.0f) return;
        ensure_group_labels(app);
    } else if (app->view == LIFE_VIEW_MATTER) {
        if (side < 7.0f) return;
    } else return;
    bool has_group_mark = app->group_mode && app->bfs_mark && app->sel_group_stamp != 0;
    for (uint32_t y = y0; y < y1 && y < wh; ++y) {
        for (uint32_t x = x0; x < x1 && x < ww; ++x) {
            size_t i = (size_t)y * ww + x;
            uint8_t bonds = w->sites[i].bonds;
            if (!bonds) continue;
            bool selected_member = has_group_mark && i < app->bfs_cap &&
                                   app->bfs_mark[i] == app->sel_group_stamp;
            SDL_Color base = COL_BORDER;
            if (structure) {
                if (app->group_label && i < app->group_label_count &&
                    app->group_label[i] != UINT32_MAX)
                    base = group_color(app->group_label[i]);
                else base = COL_ACCENT;
            } else {
                base = rgba(180, 205, 230, 130);
            }
            float thick = structure ? maxf(1.2f, side * 0.16f) : maxf(1.0f, side * 0.07f);
            if (selected_member) { base = rgba(255, 255, 255, 255); thick = maxf(2.0f, side * 0.20f); }
            else if (structure) base.a = 215;
            bool props = (w->config.phases & LIFE_BOND_PROPS) != 0;
            float cx, cy;
            site_center(app, (uint32_t)i, &cx, &cy);
            float half = side * 0.5f;
            /* Under bond properties, structure view encodes bond weight and
               local stability: strong/stiff = thick gold, strained strong =
               yellow, weak stable = blue, weak unstable = orange. */
            unsigned edge_dirs[2], nedge = 0;
            size_t edge_js[2];
            bool edge_wrap[2];
            if (bonds & LIFE_E) {
                edge_dirs[nedge] = LIFE_E;
                edge_js[nedge] = x + 1 < ww ? i + 1 : (size_t)y * ww;
                edge_wrap[nedge] = x + 1 >= ww;
                ++nedge;
            }
            if (bonds & LIFE_S) {
                edge_dirs[nedge] = LIFE_S;
                edge_js[nedge] = y + 1 < wh ? i + ww : (size_t)x;
                edge_wrap[nedge] = y + 1 >= wh;
                ++nedge;
            }
            for (unsigned ei = 0; ei < nedge; ++ei) {
                unsigned d = edge_dirs[ei];
                size_t j = edge_js[ei];
                SDL_Color ec = base;
                float et = thick;
                if (props && structure && !selected_member &&
                    w->sites[j].type && w->sites[i].type) {
                    unsigned wt = life_bond_weight(w, i, j);
                    unsigned st = life_bond_stability(w, i, d);
                    if (wt >= 2u && st >= 2u) { ec = rgba(250, 204, 21, 235); et = thick * 1.75f; }
                    else if (wt >= 2u) { ec = rgba(251, 146, 60, 235); et = thick * 1.55f; }
                    else if (st >= 1u) { ec = rgba(96, 165, 250, 225); et = thick * 1.05f; }
                    else { ec = rgba(248, 113, 113, 235); et = thick * 0.85f; }
                }
                if (d == LIFE_E && !edge_wrap[ei]) {
                    float nx, ny;
                    site_center(app, (uint32_t)j, &nx, &ny);
                    draw_line_thick(app, cx, cy, nx, ny, ec, et);
                } else if (d == LIFE_E) {
                    float nx, ny;
                    site_center(app, (uint32_t)j, &nx, &ny);
                    draw_line_thick(app, cx, cy, cx + half, cy, ec, et);
                    draw_line_thick(app, nx - half, ny, nx, ny, ec, et);
                } else if (d == LIFE_S && !edge_wrap[ei]) {
                    float nx, ny;
                    site_center(app, (uint32_t)j, &nx, &ny);
                    draw_line_thick(app, cx, cy, nx, ny, ec, et);
                } else if (d == LIFE_S) {
                    float nx, ny;
                    site_center(app, (uint32_t)j, &nx, &ny);
                    draw_line_thick(app, cx, cy, cx, cy + half, ec, et);
                    draw_line_thick(app, nx, ny - half, nx, ny, ec, et);
                }
            }
            /* Compartment walls: every non-bond side of a bonded site is a
               blocked thermal edge. Drawn on cell borders in Structure view. */
            if (structure && (w->config.phases & LIFE_COMPARTMENTS)) {
                SDL_Color wall = rgba(94, 234, 212, 185);
                float wt = maxf(1.4f, side * 0.11f);
                if (!(bonds & LIFE_N))
                    draw_line_thick(app, cx - half, cy - half, cx + half, cy - half, wall, wt);
                if (!(bonds & LIFE_E))
                    draw_line_thick(app, cx + half, cy - half, cx + half, cy + half, wall, wt);
                if (!(bonds & LIFE_S))
                    draw_line_thick(app, cx - half, cy + half, cx + half, cy + half, wall, wt);
                if (!(bonds & LIFE_W))
                    draw_line_thick(app, cx - half, cy - half, cx - half, cy + half, wall, wt);
            }
        }
    }
}
static void draw_letter_centered(App *app, FontId font, SDL_Color color,
                                 float cx, float cy, float side, char ch) {
    char str[2] = {ch, 0};
    int tw = 0, th = 0;
    text_measure(app, font, str, &tw, &th);
    float tx = cx - (float)tw * 0.5f;
    float ty = cy - (float)th * 0.5f - side * 0.03f;
    draw_text(app, font, color, tx, ty, str);
}
static void world_zone_screen_rect(App *app, uint32_t zone, float *x, float *y,
                                   float *w, float *h) {
    const LifeConfig *c = &app->world->config;
    double x0 = 0.0, y0 = 0.0, x1 = (double)c->width, y1 = (double)c->height;
    switch (zone) {
    case LIFE_ZONE_LEFT: x1 = (double)(c->width / 2u); break;
    case LIFE_ZONE_RIGHT: x0 = (double)(c->width / 2u); break;
    case LIFE_ZONE_CENTER:
        x0 = (double)(c->width / 3u); x1 = (double)(c->width - c->width / 3u);
        y0 = (double)(c->height / 3u); y1 = (double)(c->height - c->height / 3u);
        break;
    case LIFE_ZONE_BORDER: break;
    default: break;
    }
    double sx0, sy0, sx1, sy1;
    life_camera_world_to_screen(&app->cam, x0, y0, &sx0, &sy0);
    life_camera_world_to_screen(&app->cam, x1, y1, &sx1, &sy1);
    *x = (float)sx0; *y = (float)sy0;
    *w = (float)(sx1 - sx0); *h = (float)(sy1 - sy0);
}
static void draw_energy_zone(App *app, Layout *L, uint32_t zone, SDL_Color tint,
                             SDL_Color edge, const char *label, float s) {
    if (zone == LIFE_ZONE_ALL) return;
    float x, y, w, h;
    world_zone_screen_rect(app, zone, &x, &y, &w, &h);
    if (w <= 0 || h <= 0) return;
    if (zone == LIFE_ZONE_BORDER) {
        float side = (float)app->cam.scale;
        outline_rect(app, (SDL_FRect){x, y, w, h}, edge, maxf(2.0f, side * 0.35f));
        outline_rect(app, (SDL_FRect){x + side, y + side, w - 2.0f * side, h - 2.0f * side},
                     with_alpha(tint, 70), 1.0f);
    } else {
        fill_rect(app, x, y, w, h, tint);
        outline_rect(app, (SDL_FRect){x, y, w, h}, edge, maxf(1.0f, 1.2f * s));
    }
    if (label && w > 60.0f * s && h > 24.0f * s) {
        float lx = maxf(x + 6.0f * s, L->map.x + 6.0f * s);
        float ly = maxf(y + 5.0f * s, L->map.y + 5.0f * s);
        if (ly + 14.0f * s < L->map.y + L->map.h && lx < L->map.x + L->map.w - 60.0f * s)
            draw_text(app, F_SMALL, edge, lx, ly, label);
    }
}
static void draw_region_overlay(App *app, Layout *L, uint32_t x0, uint32_t y0,
                                uint32_t x1, uint32_t y1, float side) {
    const LifeWorld *w = app->world;
    float s = (float)app->scale;
    /* Persistent spatial energy environment: supply left/zone, accounted sink. */
    if (w->config.phases & LIFE_SPATIAL_ENERGY) {
        SDL_Color sy = rgba(250, 204, 21, 255);
        SDL_Color sc = rgba(45, 212, 191, 255);
        draw_energy_zone(app, L, w->config.supply_zone, with_alpha(sy, 16),
                         with_alpha(sy, 150), "Suministro de carga", s);
        draw_energy_zone(app, L, w->config.sink_zone, with_alpha(sc, 16),
                         with_alpha(sc, 170), "Sumidero térmico", s);
    }
    if (app->view != LIFE_VIEW_STRUCTURE || !w->region_class ||
        !(w->config.phases & LIFE_COMPARTMENTS)) return;
    SDL_Color interior_tint = rgba(167, 139, 250, 24);
    SDL_Color interior_edge = rgba(196, 181, 253, 210);
    float thick = maxf(1.0f, 1.4f * s);
    for (uint32_t y = y0; y < y1 && y < w->config.height; ++y) {
        for (uint32_t x = x0; x < x1 && x < w->config.width; ++x) {
            size_t i = (size_t)y * w->config.width + x;
            if (w->region_class[i] != LIFE_REGION_INTERIOR) continue;
            SDL_FRect cell;
            site_cell_rect(app, (uint32_t)i, &cell);
            fill_rect(app, cell.x, cell.y, cell.w, cell.h, interior_tint);
            static const unsigned dirs[4] = {LIFE_N, LIFE_E, LIFE_S, LIFE_W};
            for (int k = 0; k < 4; ++k) {
                size_t j;
                bool same = life_neighbor(w, i, dirs[k], &j) &&
                            w->region_class[j] == LIFE_REGION_INTERIOR;
                if (same) continue;
                if (k == 0) draw_line_thick(app, cell.x, cell.y, cell.x + cell.w, cell.y, interior_edge, thick);
                else if (k == 1) draw_line_thick(app, cell.x + cell.w, cell.y, cell.x + cell.w, cell.y + cell.h, interior_edge, thick);
                else if (k == 2) draw_line_thick(app, cell.x, cell.y + cell.h, cell.x + cell.w, cell.y + cell.h, interior_edge, thick);
                else draw_line_thick(app, cell.x, cell.y, cell.x, cell.y + cell.h, interior_edge, thick);
            }
            (void)side;
        }
    }
}
static void draw_world_shapes(App *app, Layout *L, uint32_t x0, uint32_t y0,
                              uint32_t x1, uint32_t y1, float side) {
    (void)L;
    const LifeWorld *w = app->world;
    uint32_t ww = w->config.width, wh = w->config.height;
    bool matter = app->view == LIFE_VIEW_MATTER || app->view == LIFE_VIEW_STRUCTURE;
    if (matter && side < 5.0f) return;
    bool structure = app->view == LIFE_VIEW_STRUCTURE;
    bool show_halo = structure;
    if (structure) ensure_group_labels(app);
    for (uint32_t y = y0; y < y1 && y < wh; ++y) {
        for (uint32_t x = x0; x < x1 && x < ww; ++x) {
            size_t i = (size_t)y * ww + x;
            LifeSite s = w->sites[i];
            SDL_FRect cell;
            site_cell_rect(app, (uint32_t)i, &cell);
            if (cell.w <= 0) continue;
            if (!s.type) continue;
            float cx = cell.x + cell.w * 0.5f, cy = cell.y + cell.h * 0.5f;
            SDL_Color tc = type_color(s.type);
            if (matter) {
                float shape_size = side * (structure ? 0.62f : 0.84f);
                if (show_halo && s.bonds) {
                    SDL_Color gc = COL_ACCENT;
                    if (app->group_label && i < app->group_label_count &&
                        app->group_label[i] != UINT32_MAX)
                        gc = group_color(app->group_label[i]);
                    draw_sprite(app, 4, cx, cy, side * 1.22f, gc, 215);
                }
                unsigned alpha = (!structure || s.bonds) ? 255u : 70u;
                draw_sprite(app, type_shape(s.type), cx, cy, shape_size, tc, alpha);
                if (s.type == LIFE_R) {
                    draw_sprite(app, 5, cx, cy, shape_size * 0.34f, tc,
                                (!structure || s.bonds) ? 240u : 80u);
                }
                float letter_min = structure ? 19.0f : 15.0f;
                if (side >= letter_min && (!structure || s.bonds)) {
                    char ch = type_short(s.type)[0];
                    FontId f = side >= 26.0f ? F_HEAD_BOLD : F_BOLD;
                    draw_letter_centered(app, f, with_alpha(COL_DARKTEXT, 235), cx, cy, side, ch);
                }
            } else if (side >= 7.0f) {
                draw_sprite(app, 4, cx, cy, side * 0.78f, rgba(255, 255, 255, 255), 125);
            }
        }
    }
}
static void draw_selection_overlays(App *app, Layout *L, float side) {
    const LifeWorld *w = app->world;
    float s = (float)app->scale;
    if (app->hover_valid && app->hover_index < w->count && !app->dragging) {
        SDL_FRect cell;
        site_cell_rect(app, (uint32_t)app->hover_index, &cell);
        float cx = cell.x + cell.w * 0.5f, cy = cell.y + cell.h * 0.5f;
        if (side >= 7.0f)
            draw_sprite(app, 4, cx, cy, side * 1.08f, COL_ACCENT, 220);
        else
            outline_rect(app, cell, with_alpha(COL_ACCENT, 200), 2.0f);
    }
    if (!app->selected || app->sel_index >= w->count) return;
    if (app->group_mode && app->bfs_mark && app->sel_group_stamp) {
        uint32_t x0, y0, x1, y1;
        visible_range(app, L, &x0, &y0, &x1, &y1);
        for (uint32_t y = y0; y < y1 && y < w->config.height; ++y) {
            for (uint32_t x = x0; x < x1 && x < w->config.width; ++x) {
                size_t i = (size_t)y * w->config.width + x;
                if (i >= app->bfs_cap || app->bfs_mark[i] != app->sel_group_stamp) continue;
                SDL_FRect cell;
                site_cell_rect(app, (uint32_t)i, &cell);
                outline_rect(app, cell, rgba(255, 255, 255, 235), 2.0f);
                float cx = cell.x + cell.w * 0.5f, cy = cell.y + cell.h * 0.5f;
                if (side >= 8.0f)
                    draw_sprite(app, 4, cx, cy, side * 1.32f, rgba(255, 255, 255, 255), 170);
            }
        }
        SDL_FRect cell;
        site_cell_rect(app, (uint32_t)app->sel_index, &cell);
        outline_rect(app, cell, COL_ACCENT, maxf(2.0f, 2.0f * s));
    } else {
        SDL_FRect cell;
        site_cell_rect(app, (uint32_t)app->sel_index, &cell);
        outline_rect(app, cell, rgba(255, 255, 255, 245), maxf(2.0f, 2.2f * s));
        float cx = cell.x + cell.w * 0.5f, cy = cell.y + cell.h * 0.5f;
        if (side >= 7.0f)
            draw_sprite(app, 4, cx, cy, side * 1.30f, COL_ACCENT, 230);
        /* Corner brackets make the picked cell clear even at low zoom. */
        {
            float arm = maxf(4.0f, side * 0.28f);
            float t = maxf(2.0f, 2.0f * s);
            draw_line_thick(app, cell.x, cell.y, cell.x + arm, cell.y, COL_ACCENT, t);
            draw_line_thick(app, cell.x, cell.y, cell.x, cell.y + arm, COL_ACCENT, t);
            draw_line_thick(app, cell.x + cell.w, cell.y, cell.x + cell.w - arm, cell.y, COL_ACCENT, t);
            draw_line_thick(app, cell.x + cell.w, cell.y, cell.x + cell.w, cell.y + arm, COL_ACCENT, t);
            draw_line_thick(app, cell.x, cell.y + cell.h, cell.x + arm, cell.y + cell.h, COL_ACCENT, t);
            draw_line_thick(app, cell.x, cell.y + cell.h, cell.x, cell.y + cell.h - arm, COL_ACCENT, t);
            draw_line_thick(app, cell.x + cell.w, cell.y + cell.h, cell.x + cell.w - arm, cell.y + cell.h, COL_ACCENT, t);
            draw_line_thick(app, cell.x + cell.w, cell.y + cell.h, cell.x + cell.w, cell.y + cell.h - arm, COL_ACCENT, t);
        }
    }
}

static void draw_event_tag(App *app, Layout *L, float ax, float ay,
                           const LifeEvent *ev, SDL_Color color, float alpha, bool focused) {
    char title[256], bal[160];
    event_title(app->world, ev, title, sizeof title);
    event_balance(ev, bal, sizeof bal);
    float s = (float)app->scale;
    float pad = 8.0f * s;
    float max_w = minf(320.0f * s, L->map.w - 16.0f * s);
    if (max_w < 80.0f * s) max_w = maxf(60.0f * s, L->map.w - 16.0f * s);
    float inner = max_w - 2.0f * pad;
    int l1 = 0, l2 = 0;
    float h1 = text_block_height(app, F_SMALL, inner, 14.0f * s, title, focused ? 2 : 1, &l1);
    float h2 = 0;
    if (focused) h2 = text_block_height(app, F_SMALL, inner, 14.0f * s, bal, 1, &l2);
    float tw = (float)text_width(app, F_SMALL, title);
    if (focused) {
        int bw = text_width(app, F_SMALL, bal);
        if ((float)bw > tw) tw = (float)bw;
    }
    float box_w = minf(tw + 2.0f * pad, max_w);
    if (box_w < 60.0f * s) box_w = 60.0f * s;
    float box_h = h1 + h2 + 2.0f * pad + 2.0f * s;
    float side = (float)app->cam.scale;
    float x = ax - box_w * 0.5f;
    float y = ay - side * 0.65f - box_h - 4.0f * s;
    x = clampf(x, L->map.x + 6.0f * s, L->map.x + L->map.w - box_w - 6.0f * s);
    if (y < L->map.y + 6.0f * s) y = ay + side * 0.65f + 4.0f * s;
    y = clampf(y, L->map.y + 6.0f * s, L->map.y + L->map.h - box_h - 6.0f * s);
    SDL_FRect r = {x, y, box_w, box_h};
    fill_round_rect(app, r, 7.0f * s, with_alpha(rgba(8, 14, 22, 255), (unsigned)(alpha * 235.0f)));
    outline_rect(app, r, with_alpha(color, (unsigned)(alpha * 210.0f)), focused ? 2.0f : 1.0f);
    SDL_Color tc = with_alpha(COL_TEXT, (unsigned)(alpha * 255.0f));
    draw_wrapped(app, F_SMALL, tc, x + pad, y + pad, inner, 14.0f * s, title,
                 focused ? 2 : 1, true, true, NULL);
    if (focused) {
        SDL_Color bc = with_alpha(COL_MUTED, (unsigned)(alpha * 255.0f));
        draw_wrapped(app, F_SMALL, bc, x + pad, y + pad + h1, inner, 14.0f * s, bal,
                     1, true, true, NULL);
    }
}
static bool event_sites_wrap(const LifeWorld *w, const LifeEvent *ev) {
    if (!w || ev->index >= w->count || ev->other >= w->count) return false;
    int ww = (int)w->config.width, wh = (int)w->config.height;
    if (ww <= 0 || wh <= 0) return false;
    int ax = (int)(ev->index % (uint32_t)ww), ay = (int)(ev->index / (uint32_t)ww);
    int bx = (int)(ev->other % (uint32_t)ww), by = (int)(ev->other / (uint32_t)ww);
    int dx = bx - ax, dy = by - ay;
    return dx > 1 || dx < -1 || dy > 1 || dy < -1;
}
static void draw_event_connector(App *app, uint32_t from, uint32_t to, SDL_Color col,
                                 float thickness, bool arrow, float head) {
    const LifeWorld *w = app->world;
    if (from >= w->count || to >= w->count) return;
    int ww = (int)w->config.width, wh = (int)w->config.height;
    int ax = (int)(from % (uint32_t)ww), ay = (int)(from / (uint32_t)ww);
    int bx = (int)(to % (uint32_t)ww), by = (int)(to / (uint32_t)ww);
    float x1, y1, x2, y2;
    site_center(app, from, &x1, &y1);
    site_center(app, to, &x2, &y2);
    float half = (float)app->cam.scale * 0.5f;
    int dx = bx - ax, dy = by - ay;
    if (dx >= -1 && dx <= 1 && dy >= -1 && dy <= 1) {
        if (arrow) draw_arrow(app, x1, y1, x2, y2, col, thickness, head);
        else draw_line_thick(app, x1, y1, x2, y2, col, thickness);
        return;
    }
    if (dx > 1 || dx < -1) {
        float dir = dx < 0 ? 1.0f : -1.0f; /* wrap move direction in world x */
        if (arrow) {
            draw_arrow(app, x1, y1, x1 + dir * half, y1, col, thickness, head);
            draw_arrow(app, x2 - dir * half, y2, x2, y2, col, thickness, head);
        } else {
            draw_line_thick(app, x1, y1, x1 + dir * half, y1, col, thickness);
            draw_line_thick(app, x2 - dir * half, y2, x2, y2, col, thickness);
        }
    } else {
        float dir = dy < 0 ? 1.0f : -1.0f;
        if (arrow) {
            draw_arrow(app, x1, y1, x1, y1 + dir * half, col, thickness, head);
            draw_arrow(app, x2, y2 - dir * half, x2, y2, col, thickness, head);
        } else {
            draw_line_thick(app, x1, y1, x1, y1 + dir * half, col, thickness);
            draw_line_thick(app, x2, y2 - dir * half, x2, y2, col, thickness);
        }
    }
    (void)wh;
}
static void draw_event_effect(App *app, Layout *L, const LifeEvent *ev,
                              float alpha, bool focused, bool allow_tag) {
    const LifeWorld *w = app->world;
    if (!w || ev->index >= w->count) return;
    float side = (float)app->cam.scale;
    SDL_Color col = event_color(ev);
    col = with_alpha(col, (unsigned)(255.0f * alpha));
    float x1, y1, x2, y2;
    site_center(app, ev->index, &x1, &y1);
    if (ev->other < w->count) site_center(app, ev->other, &x2, &y2);
    else { x2 = x1; y2 = y1; }
    float lw = focused ? maxf(2.6f, side * 0.16f) : maxf(1.5f, side * 0.08f);
    bool show_tag = focused;
    switch (ev->type) {
    case LIFE_EVENT_MOVE:
        draw_event_connector(app, ev->index, ev->other, col, lw * 0.8f, true,
                             maxf(5.0f, side * 0.26f));
        if (focused) draw_sprite(app, 4, x1, y1, side * 0.95f, col, (unsigned)(alpha * 160.0f));
        break;
    case LIFE_EVENT_REACTION_FORWARD:
    case LIFE_EVENT_REACTION_REVERSE:
        draw_event_connector(app, ev->index, ev->other,
                             with_alpha(col, (unsigned)(alpha * 170.0f)), lw * 0.6f, false, 0);
        draw_sprite(app, 4, x1, y1, side * (focused ? 1.55f : 1.42f), col, (unsigned)(alpha * 235.0f));
        draw_sprite(app, 5, x1, y1, side * 0.34f, col, (unsigned)(alpha * 255.0f));
        show_tag = focused || (allow_tag && side >= 10.0f);
        break;
    case LIFE_EVENT_BOND_FORM:
        draw_event_connector(app, ev->index, ev->other, col, lw * 1.2f, false, 0);
        draw_sprite(app, 4, (x1 + x2) * 0.5f, (y1 + y2) * 0.5f, side * 0.55f, col,
                    (unsigned)(alpha * 235.0f));
        show_tag = focused || (allow_tag && side >= 10.0f);
        break;
    case LIFE_EVENT_BOND_BREAK: {
        if (event_sites_wrap(w, ev)) {
            draw_event_connector(app, ev->index, ev->other, col, lw * 1.1f, false, 0);
        } else {
            float dx = x2 - x1, dy = y2 - y1;
            float a = 0.30f, b = 0.70f;
            draw_line_thick(app, x1, y1, x1 + dx * a, y1 + dy * a, col, lw * 1.1f);
            draw_line_thick(app, x1 + dx * b, y1 + dy * b, x2, y2, col, lw * 1.1f);
            float mx = (x1 + x2) * 0.5f, my = (y1 + y2) * 0.5f;
            float q = side * 0.16f;
            draw_line_thick(app, mx - q, my - q, mx + q, my + q, col, lw);
            draw_line_thick(app, mx - q, my + q, mx + q, my - q, col, lw);
        }
        show_tag = focused || (allow_tag && side >= 10.0f);
        break;
    }
    case LIFE_EVENT_BIRTH:
        draw_event_connector(app, ev->other, ev->index, col, lw, true,
                             maxf(6.0f, side * 0.34f));
        draw_sprite(app, 4, x1, y1, side * (focused ? 1.75f : 1.6f), col, (unsigned)(alpha * 235.0f));
        draw_sprite(app, 3, x1, y1, side * 0.78f, col, (unsigned)(alpha * 255.0f));
        show_tag = focused || (allow_tag && side >= 10.0f);
        break;
    case LIFE_EVENT_DEATH:
        draw_event_connector(app, ev->index, ev->other, col, lw * 0.7f, false, 0);
        draw_sprite(app, 4, x1, y1, side * 1.35f, col, (unsigned)(alpha * 230.0f));
        show_tag = focused || (allow_tag && side >= 10.0f);
        break;
    case LIFE_EVENT_DIFFUSION:
        draw_event_connector(app, ev->index, ev->other, col, maxf(1.4f, lw * 0.65f), true,
                             maxf(4.0f, side * 0.22f));
        break;
    case LIFE_EVENT_EXCHANGE_IN:
    case LIFE_EVENT_EXCHANGE_OUT: {
        draw_sprite(app, 4, x1, y1, side * 1.5f, col, (unsigned)(alpha * 235.0f));
        float dir = ev->type == LIFE_EVENT_EXCHANGE_IN ? -1.0f : 1.0f;
        float ax = x1, ay = y1 + dir * side * 1.5f;
        float bx = x1, by = y1 + dir * side * 0.55f;
        draw_arrow(app, ax, ay, bx, by, col, lw, maxf(5.0f, side * 0.28f));
        show_tag = focused || (allow_tag && side >= 10.0f);
        break;
    }
    case LIFE_EVENT_GROUP_MOVE:
        draw_event_connector(app, ev->index, ev->other, col, lw, true, maxf(6.0f, side * 0.3f));
        show_tag = focused || (allow_tag && side >= 10.0f);
        break;
    case LIFE_EVENT_STRUCT_COPY:
        draw_event_connector(app, ev->index, ev->other, col, lw, true, maxf(6.0f, side * 0.3f));
        draw_sprite(app, 4, x1, y1, side * 1.35f, col, (unsigned)(alpha * 190.0f));
        draw_sprite(app, 4, x2, y2, side * (focused ? 1.75f : 1.60f), col,
                    (unsigned)(alpha * 235.0f));
        show_tag = focused || (allow_tag && side >= 10.0f);
        break;
    case LIFE_EVENT_BRANCH:
        draw_event_connector(app, ev->index, ev->other, col, lw * 0.7f, false, 0);
        draw_sprite(app, 4, x1, y1, side * (focused ? 1.75f : 1.60f), col,
                    (unsigned)(alpha * 225.0f));
        draw_sprite(app, 6, x1, y1, side * (focused ? 1.15f : 1.02f), col,
                    (unsigned)(alpha * 245.0f));
        draw_sprite(app, 4, x2, y2, side * 1.15f, col, (unsigned)(alpha * 160.0f));
        show_tag = focused || (allow_tag && side >= 10.0f);
        break;
    case LIFE_EVENT_CHARGE:
        draw_sprite(app, 4, x1, y1, side * (focused ? 1.70f : 1.55f), col,
                    (unsigned)(alpha * 235.0f));
        draw_sprite(app, 5, x1, y1, side * 0.58f, col, (unsigned)(alpha * 255.0f));
        show_tag = focused || (allow_tag && side >= 10.0f);
        break;
    case LIFE_EVENT_DISCHARGE:
        draw_sprite(app, 4, x1, y1, side * 1.45f, col, (unsigned)(alpha * 220.0f));
        draw_arrow(app, x1, y1 - side * 0.2f, x1, y1 - side * 1.15f, col, lw,
                   maxf(5.0f, side * 0.28f));
        show_tag = focused || (allow_tag && side >= 10.0f);
        break;
    case LIFE_EVENT_RELAX:
        draw_sprite(app, 4, x1, y1, side * 1.50f, col, (unsigned)(alpha * 225.0f));
        draw_sprite(app, 6, x1, y1, side * 0.95f, col, (unsigned)(alpha * 210.0f));
        show_tag = focused || (allow_tag && side >= 10.0f);
        break;
    case LIFE_EVENT_SUPPLY:
        draw_arrow(app, x1, y1 + side * 1.45f, x1, y1 + side * 0.55f, col, lw,
                   maxf(5.0f, side * 0.28f));
        draw_sprite(app, 5, x1, y1, side * 0.42f, col, (unsigned)(alpha * 240.0f));
        show_tag = focused || (allow_tag && side >= 10.0f);
        break;
    case LIFE_EVENT_RESERVOIR_INFLOW:
        /* Reservoir inflow has no single world location; keep it in the feed. */
        return;
    case LIFE_EVENT_HEAT_SINK:
        draw_sprite(app, 4, x1, y1, side * 1.45f, col, (unsigned)(alpha * 225.0f));
        draw_arrow(app, x1, y1 - side * 0.25f, x1, y1 - side * 1.25f, col, lw * 1.1f,
                   maxf(5.0f, side * 0.28f));
        show_tag = focused || (allow_tag && side >= 10.0f);
        break;
    case LIFE_EVENT_INCORPORATE:
        draw_arrow(app, x2, y2, x1, y1, col, lw,
                   maxf(5.0f, side * 0.28f));
        draw_sprite(app, 2, x1, y1, side * 1.25f, col, (unsigned)(alpha * 235.0f));
        show_tag = focused || (allow_tag && side >= 10.0f);
        break;
    case LIFE_EVENT_RELEASE:
        draw_arrow(app, x1, y1, x2, y2, col, lw,
                   maxf(5.0f, side * 0.28f));
        draw_sprite(app, 1, x2, y2, side * 0.85f, col, (unsigned)(alpha * 230.0f));
        show_tag = focused || (allow_tag && side >= 10.0f);
        break;
    case LIFE_EVENT_TRANSMUTE:
        draw_arrow(app, x2, y2, x1, y1, col, lw,
                   maxf(5.0f, side * 0.28f));
        draw_arrow(app, x1, y1, x2, y2, col, lw,
                   maxf(5.0f, side * 0.28f));
        draw_sprite(app, 3, x1, y1, side * 1.10f, col, (unsigned)(alpha * 235.0f));
        show_tag = focused || (allow_tag && side >= 10.0f);
        break;
    case LIFE_EVENT_ENERGY_SHARE:
        draw_event_connector(app, ev->index, ev->other, col, lw * 0.85f, true,
                             maxf(4.0f, side * 0.22f));
        draw_sprite(app, 5, x1, y1, side * 0.40f, col, (unsigned)(alpha * 235.0f));
        draw_sprite(app, 5, x2, y2, side * 0.28f, col, (unsigned)(alpha * 170.0f));
        show_tag = focused || (allow_tag && side >= 10.0f);
        break;
    default:
        draw_sprite(app, 4, x1, y1, side * 1.3f, col, (unsigned)(alpha * 220.0f));
        show_tag = focused;
        break;
    }
    if (show_tag && alpha > 0.15f) {
        float tx = x1, ty = y1;
        if (ev->type == LIFE_EVENT_DIFFUSION) { tx = (x1 + x2) * 0.5f; ty = (y1 + y2) * 0.5f; }
        draw_event_tag(app, L, tx, ty, ev, col, alpha, focused);
    }
}
static void draw_world_effects(App *app, Layout *L, double now) {
    int start = app->effect_count - 16;
    if (start < 0) start = 0;
    bool allow_tag = (app->effect_count - start) <= 6;
    for (int i = start; i < app->effect_count; ++i) {
        const VisualEffect *fx = &app->effects[i];
        float alpha = 1.0f;
        if (!app->paused) {
            double age = now - fx->born;
            if (age >= fx->ttl) continue;
            alpha = 1.0f - (float)(age / fx->ttl);
            alpha = clampf(alpha, 0.0f, 1.0f);
        }
        draw_event_effect(app, L, &fx->ev, alpha, false, allow_tag);
    }
    if (app->has_focus_event) draw_event_effect(app, L, &app->focus_event, 1.0f, true, true);
}
static void draw_tracker_markers(App *app, Layout *L, double now) {
    (void)L;
    if (app->track_mark_count <= 0 || !app->world) return;
    float s = (float)app->scale;
    float side = (float)app->cam.scale;
    for (int i = 0; i < app->track_mark_count; ++i) {
        const TrackMark *m = &app->track_marks[i];
        if (m->site >= app->world->count) continue;
        float alpha = 1.0f;
        if (!app->paused) {
            double age = now - m->born;
            if (age >= 4.0) continue;
            alpha = clampf(1.0f - (float)(age / 4.0), 0.0f, 1.0f);
        }
        SDL_FRect cell;
        site_cell_rect(app, m->site, &cell);
        float cx = cell.x + cell.w * 0.5f, cy = cell.y + cell.h * 0.5f;
        bool split = m->kind == LIFE_TRACK_SPLIT;
        SDL_Color col = split ? COL_PINK : COL_ORANGE;
        draw_sprite(app, 4, cx, cy, side * 1.65f, col, (unsigned)(alpha * 235.0f));
        if (split)
            draw_line_thick(app, cx - side * 0.55f, cy, cx + side * 0.55f, cy,
                            col, maxf(1.5f, side * 0.12f));
        else
            draw_line_thick(app, cx, cy - side * 0.55f, cx, cy + side * 0.55f,
                            col, maxf(1.5f, side * 0.12f));
        if (side >= 12.0f && alpha > 0.2f) {
            const char *lbl = split ? "división" : "fusión";
            float lw = (float)text_width(app, F_SMALL, lbl);
            draw_text(app, F_SMALL, with_alpha(col, (unsigned)(alpha * 255.0f)),
                      cx - lw * 0.5f, cell.y - 13.0f * s, lbl);
        }
    }
}
static void draw_world(App *app, Layout *L, double now) {
    fill_rect(app, L->map.x, L->map.y, L->map.w, L->map.h, COL_CANVAS);
    SDL_Rect clip = {(int)floorf(L->map.x), (int)floorf(L->map.y),
                     (int)ceilf(L->map.w), (int)ceilf(L->map.h)};
    if (clip.w < 1) clip.w = 1;
    if (clip.h < 1) clip.h = 1;
    SDL_SetRenderClipRect(app->renderer, &clip);
    float side = (float)app->cam.scale;
    bool matter = app->view == LIFE_VIEW_MATTER || app->view == LIFE_VIEW_STRUCTURE;
    if (update_world_texture(app)) {
        float wx, wy, ww, wh;
        world_screen_rect(app, &wx, &wy, &ww, &wh);
        SDL_FRect dst = {wx, wy, ww, wh};
        if (matter && side >= 5.0f) {
            fill_rect(app, wx, wy, ww, wh, rgba(12, 20, 31, 255));
        } else {
            SDL_RenderTexture(app->renderer, app->texture, NULL, &dst);
        }
        uint32_t x0, y0, x1, y1;
        visible_range(app, L, &x0, &y0, &x1, &y1);
        if (matter && side >= 10.0f)
            draw_world_grid(app, L, x0, y0, x1, y1, side);
        draw_region_overlay(app, L, x0, y0, x1, y1, side);
        draw_world_links(app, L, x0, y0, x1, y1);
        draw_world_shapes(app, L, x0, y0, x1, y1, side);
        draw_selection_overlays(app, L, side);
        draw_world_effects(app, L, now);
        draw_tracker_markers(app, L, now);
        if (side >= 2.0f) {
            outline_rect(app, (SDL_FRect){wx, wy, ww, wh}, with_alpha(COL_BORDER, 200), 1.0f);
        }
    }
    SDL_SetRenderClipRect(app->renderer, NULL);
}

/* ==========================================================================
 * Chrome drawing: buttons, top bar, legend, guide
 * ========================================================================== */

static void draw_button(App *app, Layout *L, const UiButton *b, bool hovered) {
    bool focused = app->focus_keyboard && app->focus_id == b->id && !b->disabled;
    float s = L->scale;
    SDL_Color fill, border, textc;
    if (b->disabled) {
        fill = with_alpha(COL_PANEL2, 140);
        border = with_alpha(COL_BORDER, 120);
        textc = with_alpha(COL_DIM, 190);
    } else if (b->segment) {
        if (b->active) {
            fill = hovered ? mix_color(COL_ACCENT_DARK, COL_ACCENT, 0.16f) : COL_ACCENT_DARK;
            border = COL_ACCENT;
            textc = COL_ACCENT;
        } else {
            fill = hovered ? COL_PANEL3 : COL_PANEL2;
            border = hovered ? COL_ACCENT : COL_BORDER;
            textc = hovered ? COL_TEXT : COL_MUTED;
        }
    } else if (b->id == BTN_PLAY) {
        fill = hovered ? rgba(125, 211, 252, 255) : COL_ACCENT;
        border = fill;
        textc = COL_DARKTEXT;
    } else if (b->active) {
        fill = hovered ? mix_color(COL_ACCENT_DARK, COL_ACCENT, 0.18f) : COL_ACCENT_DARK;
        border = COL_ACCENT;
        textc = COL_ACCENT;
    } else {
        fill = hovered ? COL_PANEL3 : COL_PANEL2;
        border = hovered ? COL_ACCENT : COL_BORDER;
        textc = COL_TEXT;
    }
    panel_rect(app, b->r, 7.0f * s, fill, border);
    if (focused) {
        SDL_FRect ring = {b->r.x - 2.0f * s, b->r.y - 2.0f * s,
                          b->r.w + 4.0f * s, b->r.h + 4.0f * s};
        outline_rect(app, ring, COL_TEXT, 2.0f * s);
    }
    int tw = 0, th = 0;
    text_measure(app, F_BOLD, b->label, &tw, &th);
    float tx = b->r.x + (b->r.w - (float)tw) * 0.5f;
    float ty = b->r.y + (b->r.h - (float)th) * 0.5f;
    draw_text(app, F_BOLD, textc, tx, ty, b->label);
}
static void draw_topbar(App *app, Layout *L) {
    float s = L->scale;
    fill_rect(app, L->topbar.x, L->topbar.y, L->topbar.w, L->topbar.h, COL_PANEL);
    fill_rect(app, L->topbar.x, L->topbar.y + L->topbar.h - 1.0f, L->topbar.w, 1.0f, COL_BORDER);
    bool compact = app->win_w < 1020.0 * app->scale;
    int title_w = 0, title_h = 0, sub_w = 0, sub_h = 0;
    text_measure(app, F_TITLE, "Vida artificial", &title_w, &title_h);
    text_measure(app, F_SMALL, "Laboratorio de materia y energía", &sub_w, &sub_h);
    float total_h = compact ? (float)title_h : (float)(title_h + sub_h + 1);
    float ty = (L->row1_h - total_h) * 0.5f;
    if (ty < 2.0f * s) ty = 2.0f * s;
    float bx = 14.0f * s;
    draw_text(app, F_TITLE, COL_TEXT, bx, ty, "Vida artificial");
    if (!compact) {
        draw_text(app, F_SMALL, COL_MUTED, bx + 1.0f * s,
                  ty + (float)title_h, "Laboratorio de materia y energía");
    }
    float brand_w = compact ? (float)title_w
        : (float)(title_w > sub_w ? title_w : sub_w);

    /* Right limit from the top-row buttons. */
    float right_limit = (float)app->win_w - 12.0f * s;
    for (int i = 0; i < L->nbuttons; ++i) {
        const UiButton *b = &L->buttons[i];
        if (b->r.y < L->topbar_h && b->r.x < right_limit &&
            (b->id == BTN_SCENARIOS || b->id == BTN_HELP || b->id == BTN_PANEL))
            right_limit = b->r.x;
    }
    float x = bx + brand_w + 18.0f * s;
    float limit = right_limit - 8.0f * s;
    float pill_h = 27.0f * s;
    float py = (L->row1_h - pill_h) * 0.5f;
    const char *status = app->paused ? "En pausa" : "En ejecución";
    SDL_Color sc = app->paused ? COL_WARN : COL_OK;
    int stw = text_width(app, F_BOLD, "En ejecución");
    int stw2 = text_width(app, F_BOLD, "En pausa");
    if (stw2 > stw) stw = stw2;
    float sw = (float)stw + 30.0f * s;
    if (x + sw <= limit) {
        panel_rect(app, (SDL_FRect){x, py, sw, pill_h}, pill_h * 0.5f,
                   mix_color(COL_PANEL, sc, 0.16f), mix_color(COL_PANEL, sc, 0.55f));
        draw_sprite(app, 5, x + 13.0f * s, py + pill_h * 0.5f, 10.0f * s, sc, 255);
        int th = 0; text_measure(app, F_BOLD, status, NULL, &th);
        draw_text(app, F_BOLD, sc, x + 22.0f * s, py + (pill_h - (float)th) * 0.5f, status);
        x += sw + 9.0f * s;
    }
    char label[64], value[64];
    snprintf(label, sizeof label, "%s", compact ? "Tiempo:" : "Tiempo simulado:");
    snprintf(value, sizeof value, " %" PRIu64 "%s", app->world->history.tick,
             app->world->history.tick == 1 ? " paso" : " pasos");
    int lw = text_width(app, F_BOLD, label), vw = text_width(app, F_BOLD, value);
    if (x + (float)(lw + vw) <= limit) {
        int th = 0; text_measure(app, F_BOLD, label, NULL, &th);
        float tyy = py + (pill_h - (float)th) * 0.5f;
        draw_text(app, F_BOLD, COL_MUTED, x, tyy, label);
        draw_text(app, F_BOLD, COL_TEXT, x + (float)lw, tyy, value);
        x += (float)(lw + vw) + 16.0f * s;
    }
    char sp[64];
    snprintf(sp, sizeof sp, "%s", speed_name(app->speed));
    if (sp[0] >= 'A' && sp[0] <= 'Z') sp[0] = (char)(sp[0] - 'A' + 'a');
    char spd[96];
    snprintf(spd, sizeof spd, "Velocidad %s", sp);
    int spw = text_width(app, F_BOLD, spd);
    if (x + (float)spw <= limit) {
        int th = 0; text_measure(app, F_BOLD, spd, NULL, &th);
        draw_text(app, F_BOLD, COL_MUTED, x, py + (pill_h - (float)th) * 0.5f, spd);
    }
    /* Speed pill in row 2 (the label itself is not a button). */
    {
        SDL_FRect pr = L->speed_pill;
        panel_rect(app, pr, 7.0f * s, COL_PANEL, COL_BORDER);
        int tw = 0, th = 0;
        text_measure(app, F_BOLD, speed_name(app->speed), &tw, &th);
        draw_text(app, F_BOLD, COL_TEXT, pr.x + (pr.w - (float)tw) * 0.5f,
                  pr.y + (pr.h - (float)th) * 0.5f, speed_name(app->speed));
    }
}
static void legend_shape(App *app, float *x, float yc, unsigned type, const char *label,
                         float s, float limit) {
    float tw = (float)text_width(app, F_BODY, label);
    float need = 15.0f * s + 5.0f * s + tw + 12.0f * s;
    if (*x + need > limit) return;
    if (type == LIFE_EMPTY) {
        SDL_FRect r = {*x + 1.0f * s, yc - 6.0f * s, 12.0f * s, 12.0f * s};
        fill_round_rect(app, r, 2.5f * s, rgba(16, 24, 34, 255));
        outline_rect(app, r, COL_BORDER, 1.0f);
    } else {
        draw_sprite(app, type_shape(type), *x + 7.5f * s, yc, 15.0f * s, type_color(type), 255);
        if (type == LIFE_R) draw_sprite(app, 5, *x + 7.5f * s, yc, 4.5f * s, type_color(type), 255);
    }
    int th = 0; text_measure(app, F_BODY, label, NULL, &th);
    draw_text(app, F_BODY, COL_TEXT, *x + 20.0f * s, yc - (float)th * 0.5f, label);
    *x += need;
}
static void draw_statusbar(App *app, Layout *L) {
    float s = L->scale;
    fill_rect(app, L->status.x, L->status.y, L->status.w, L->status.h, COL_PANEL);
    fill_rect(app, L->status.x, L->status.y, L->status.w, 1.0f, COL_BORDER);
    float yc = L->status.y + L->status.h * 0.5f;
    char zoom[80];
    snprintf(zoom, sizeof zoom, "Zoom: %.1f px/sitio", app->cam.scale);
    int zw = text_width(app, F_SMALL, zoom), zh = 0;
    text_measure(app, F_SMALL, zoom, NULL, &zh);
    draw_text(app, F_SMALL, COL_MUTED, (float)app->win_w - 12.0f * s - (float)zw,
              yc - (float)zh * 0.5f, zoom);
    float limit = (float)app->win_w - 24.0f * s - (float)zw - 16.0f * s;
    float x = 12.0f * s;
    if (app->view == LIFE_VIEW_MATTER) {
        legend_shape(app, &x, yc, LIFE_EMPTY, "Vacío", s, limit);
        legend_shape(app, &x, yc, LIFE_A, "A", s, limit);
        legend_shape(app, &x, yc, LIFE_B, "B", s, limit);
        legend_shape(app, &x, yc, LIFE_C, "C", s, limit);
        if (app->world->config.phases & LIFE_EXTENDED)
            legend_shape(app, &x, yc, LIFE_D, "D (extendida)", s, limit);
        legend_shape(app, &x, yc, LIFE_R, "R (control)", s, limit);
        const char *link = "Enlace";
        float need = 22.0f * s + (float)text_width(app, F_BODY, link) + 12.0f * s;
        if (x + need <= limit) {
            draw_line_thick(app, x + 2.0f * s, yc, x + 19.0f * s, yc, rgba(190, 215, 240, 220), 2.0f * s);
            draw_sprite(app, 5, x + 2.0f * s, yc, 7.0f * s, type_color(LIFE_A), 255);
            draw_sprite(app, 5, x + 19.0f * s, yc, 7.0f * s, type_color(LIFE_B), 255);
            int th = 0; text_measure(app, F_BODY, link, NULL, &th);
            draw_text(app, F_BODY, COL_TEXT, x + 24.0f * s, yc - (float)th * 0.5f, link);
            x += need;
        }
    } else if (app->view == LIFE_VIEW_STRUCTURE) {
        unsigned types[5] = {LIFE_A, LIFE_B, LIFE_C, LIFE_R, LIFE_D};
        int ntypes = (app->world->config.phases & LIFE_EXTENDED) ? 5 : 4;
        if ((app->world->config.phases & LIFE_EXTENDED)) types[3] = LIFE_D, types[4] = LIFE_R;
        float need = (float)ntypes * 16.0f * s + 6.0f * s + (float)text_width(app, F_BODY, "Tipo") + 12.0f * s;
        if (x + need <= limit) {
            for (int i = 0; i < ntypes; ++i)
                draw_sprite(app, type_shape(types[i]), x + (8.0f + 16.0f * (float)i) * s,
                            yc, 14.0f * s, type_color(types[i]), 255);
            int th = 0; text_measure(app, F_BODY, "Tipo", NULL, &th);
            draw_text(app, F_BODY, COL_TEXT, x + (float)ntypes * 16.0f * s + 6.0f * s,
                      yc - (float)th * 0.5f, "Tipo");
            x += need;
        }
        const char *lbl = "Enlace";
        need = 22.0f * s + (float)text_width(app, F_BODY, lbl) + 12.0f * s;
        if (x + need <= limit) {
            draw_line_thick(app, x + 2.0f * s, yc, x + 19.0f * s, yc, COL_ACCENT, 2.0f * s);
            int th = 0; text_measure(app, F_BODY, lbl, NULL, &th);
            draw_text(app, F_BODY, COL_TEXT, x + 24.0f * s, yc - (float)th * 0.5f, lbl);
            x += need;
        }
        lbl = "Color = grupo";
        need = 16.0f * s + (float)text_width(app, F_BODY, lbl) + 12.0f * s;
        if (x + need <= limit) {
            draw_sprite(app, 4, x + 7.5f * s, yc, 16.0f * s, group_color(2), 230);
            int th = 0; text_measure(app, F_BODY, lbl, NULL, &th);
            draw_text(app, F_BODY, COL_TEXT, x + 20.0f * s, yc - (float)th * 0.5f, lbl);
            x += need;
        }
    } else {
        bool energy = app->view == LIFE_VIEW_ENERGY;
        bool charge = app->view == LIFE_VIEW_CHARGE;
        const char *title = charge ? "Carga útil por sitio" :
                            energy ? "Energía por sitio" : "Calor por sitio";
        int tw = text_width(app, F_BODY, title);
        float need = (float)tw + 8.0f * s;
        int th = 0; text_measure(app, F_BODY, title, NULL, &th);
        if (x + need <= limit) {
            draw_text(app, F_BODY, COL_TEXT, x, yc - (float)th * 0.5f, title);
            x += need;
        }
        uint32_t scale_max = app->palette_valid ? app->palette.scale : (uint32_t)app->world->config.heat;
        if (charge) scale_max = LIFE_CHARGE_MAX;
        else {
            if (scale_max < 12) scale_max = 12;
            if (energy) scale_max += 7;
        }
        char vmax[32];
        if (charge) snprintf(vmax, sizeof vmax, "%u máx", scale_max);
        else snprintf(vmax, sizeof vmax, "≥ %u", scale_max);
        const char *zero = "0";
        int zw0 = text_width(app, F_SMALL, zero);
        int vw = text_width(app, F_SMALL, vmax);
        float bar_w = 150.0f * s;
        need = (float)zw0 + 5.0f * s + bar_w + 5.0f * s + (float)vw + 12.0f * s;
        if (x + need <= limit) {
            draw_text(app, F_SMALL, COL_MUTED, x, yc - 8.0f * s, zero);
            x += (float)zw0 + 5.0f * s;
            float bh = 11.0f * s, by = yc - bh * 0.5f;
            int segs = 48;
            for (int i = 0; i < segs; ++i) {
                uint32_t idx = 0;
                if (app->palette_valid && app->palette.entries) {
                    idx = (uint32_t)((uint64_t)i * app->palette.entries / (uint64_t)(segs - 1));
                    if (idx > app->palette.entries) idx = app->palette.entries;
                    SDL_Color c = palette_color(app->palette.colors[idx], 255);
                    fill_rect(app, x + bar_w * (float)i / (float)segs, by,
                              bar_w / (float)segs + 1.0f, bh, c);
                }
            }
            outline_rect(app, (SDL_FRect){x, by, bar_w, bh}, with_alpha(COL_BORDER, 180), 1.0f);
            x += bar_w + 5.0f * s;
            draw_text(app, F_SMALL, COL_MUTED, x, yc - 8.0f * s, vmax);
            x += (float)vw + 10.0f * s;
        }
        const char *note = charge ? "depósito local · se disipa a calor" :
                           energy ? "calor + interna + enlace (E/S) + carga" :
                                    "unidades enteras por sitio";
        int nw = text_width(app, F_SMALL, note);
        if (x + (float)nw <= limit) {
            draw_text(app, F_SMALL, COL_DIM, x, yc - 8.0f * s, note);
        }
    }
}
static void draw_guide_card(App *app, Layout *L) {
    if (app->origin_scenario < 0 || !app->guide_open) return;
    const LifeScenarioInfo *info = life_scenario_info(app->origin_scenario);
    if (!info) return;
    float s = L->scale;
    SDL_FRect r = L->guide_card;
    panel_rect(app, r, 10.0f * s, rgba(15, 23, 33, 243), COL_BORDER);
    fill_rect(app, r.x + 1.0f, r.y + 10.0f * s, 3.0f * s, r.h - 20.0f * s, COL_ACCENT);
    SDL_Rect clip = {(int)r.x, (int)r.y, (int)r.w, (int)r.h};
    SDL_SetRenderClipRect(app->renderer, &clip);
    float pad = 12.0f * s;
    float x = r.x + pad, y = r.y + pad;
    float inner = r.w - 2.0f * pad - 74.0f * s;
    if (inner < 80.0f * s) inner = r.w - 2.0f * pad;
    int lines = 0;
    float h = draw_wrapped(app, F_BOLD, COL_TEXT, x, y, inner, 17.0f * s, info->name,
                           2, true, false, &lines);
    draw_wrapped(app, F_BOLD, COL_TEXT, x, y, inner, 17.0f * s, info->name,
                 2, true, true, NULL);
    y += h + 3.0f * s;
    h = draw_wrapped(app, F_SMALL, COL_MUTED, x, y, r.w - 2.0f * pad, 14.0f * s,
                     info->summary, 3, true, true, NULL);
    y += h + 3.0f * s;
    char obj[512];
    snprintf(obj, sizeof obj, "Objetivo: %s", info->objective);
    h = draw_wrapped(app, F_SMALL, COL_TEXT, x, y, r.w - 2.0f * pad, 14.0f * s,
                     obj, 3, true, true, NULL);
    y += h + 3.0f * s;
    char meta[160];
    snprintf(meta, sizeof meta, "Semilla fija %" PRIu64 " · Vista: %s · Empieza en pausa",
             info->seed, scenario_view_name(info->suggested_view));
    draw_wrapped(app, F_SMALL, COL_ACCENT, x, y, r.w - 2.0f * pad, 13.0f * s,
                 meta, 1, true, true, NULL);
    SDL_SetRenderClipRect(app->renderer, NULL);
}

/* ==========================================================================
 * Sidebar: inspector, activity and technical details
 * ========================================================================== */

static void draw_pill_text(App *app, float x, float y, float h, const char *text,
                           SDL_Color fg, SDL_Color bg, SDL_Color border) {
    float s = (float)app->scale;
    int tw = text_width(app, F_SMALL, text), th = 0;
    text_measure(app, F_SMALL, text, NULL, &th);
    float w = (float)tw + 14.0f * s;
    panel_rect(app, (SDL_FRect){x, y, w, h}, h * 0.5f, bg, border);
    draw_text(app, F_SMALL, fg, x + 7.0f * s, y + (h - (float)th) * 0.5f, text);
}
static float pill_text_width(App *app, const char *text, float h) {
    (void)h;
    return (float)text_width(app, F_SMALL, text) + 14.0f * (float)app->scale;
}
static void draw_stat_row(App *app, float x, float y, float w, float h,
                          const char *label, const char *value) {
    float s = (float)app->scale;
    int lh = 0, vh = 0;
    text_measure(app, F_SMALL, label, NULL, &lh);
    text_measure(app, F_BODY, value, NULL, &vh);
    draw_text(app, F_SMALL, COL_MUTED, x, y + (h - (float)lh) * 0.5f, label);
    float vx = x + w * 0.43f;
    float avail = x + w - vx;
    draw_wrapped(app, F_BODY, COL_TEXT, vx, y + (h - (float)vh) * 0.5f, avail,
                 16.0f * s, value, 1, true, true, NULL);
    fill_rect(app, x, y + h - 1.0f, w, 1.0f, with_alpha(COL_BORDER, 70));
}
static void draw_notice_box(App *app, float x, float y, float w) {
    float s = (float)app->scale;
    float nh = notice_box_height(app, w);
    SDL_FRect r = {x, y, w, nh};
    panel_rect(app, r, 6.0f * s, rgba(64, 48, 12, 255), with_alpha(COL_WARN, 170));
    draw_wrapped(app, F_SMALL, rgba(255, 236, 190, 255), x + 8.0f * s, y + 7.0f * s,
                 w - 16.0f * s, 14.0f * s, app->sel_notice, 4, true, true, NULL);
}
static const char *track_kind_label(uint8_t kind) {
    switch (kind) {
    case LIFE_TRACK_START: return "Inicio";
    case LIFE_TRACK_GROW: return "Crecimiento";
    case LIFE_TRACK_SHRINK: return "Reducción";
    case LIFE_TRACK_CHANGE: return "Cambio de composición";
    case LIFE_TRACK_SPLIT: return "División";
    case LIFE_TRACK_MERGE: return "Fusión";
    case LIFE_TRACK_MOVE: return "Desplazamiento";
    case LIFE_TRACK_LOST: return "Pérdida";
    default: return "—";
    }
}
static double track_sample_field(const LifeTrackSample *sm, int field) {
    switch (field) {
    case 0: return (double)sm->size;
    case 1: return (double)sm->bonds;
    case 2: return (double)sm->cycles;
    case 3: return (double)sm->counts[LIFE_A];
    case 4: return (double)sm->counts[LIFE_B];
    case 5: return (double)sm->counts[LIFE_C];
    case 6: return (double)sm->counts[LIFE_D];
    case 7: return (double)sm->counts[LIFE_R];
    case 8: return (double)sm->charge;
    case 9: return (double)sm->heat;
    case 10: return (double)sm->internal;
    case 11: return (double)sm->energy;
    default: return 0.0;
    }
}
static void track_graph_panel(App *app, SDL_FRect r, const char *title, const char *summary,
                              const LifeTrackSample *samples, size_t n,
                              const int *fields, const SDL_Color *colors, int nseries,
                              float s) {
    panel_rect(app, r, 6.0f * s, rgba(17, 26, 38, 255), rgba(33, 48, 66, 255));
    float lh = 15.0f * s;
    draw_text(app, F_SMALL, COL_MUTED, r.x + 7.0f * s, r.y + 4.0f * s, title);
    if (summary && *summary) {
        float sw = (float)text_width(app, F_SMALL, summary);
        float sx = r.x + r.w - 7.0f * s - sw;
        if (sx > r.x + 7.0f * s + (float)text_width(app, F_SMALL, title) + 8.0f * s)
            draw_text(app, F_SMALL, COL_ACCENT, sx, r.y + 4.0f * s, summary);
    }
    SDL_FRect plot = {r.x + 7.0f * s, r.y + lh + 5.0f * s,
                      r.w - 14.0f * s, r.h - lh - 12.0f * s};
    if (plot.w < 8.0f || plot.h < 6.0f) return;
    fill_rect(app, plot.x, plot.y, plot.w, plot.h, rgba(11, 18, 27, 255));
    fill_rect(app, plot.x, plot.y + plot.h - 1.0f, plot.w, 1.0f, with_alpha(COL_BORDER, 140));
    if (n < 1) return;
    size_t start = n > 120 ? n - 120 : 0;
    size_t m = n - start;
    double shared_max = 0.0;
    for (int si = 0; si < nseries; ++si)
        for (size_t k = start; k < n; ++k) {
            double v = track_sample_field(&samples[k], fields[si]);
            if (v > shared_max) shared_max = v;
        }
    for (int si = 0; si < nseries; ++si) {
        if (shared_max <= 0.0) break;
        SDL_Color c = colors[si];
        set_color(app, c);
        int px = 0, py = 0;
        bool have = false;
        for (size_t j = 0; j < m; ++j) {
            double v = track_sample_field(&samples[start + j], fields[si]);
            float x = m > 1 ? plot.x + (float)j * plot.w / (float)(m - 1) : plot.x + plot.w * 0.5f;
            float y = plot.y + plot.h - 1.0f - (float)(v / shared_max) * (plot.h - 2.0f);
            int ix = (int)lroundf(x), iy = (int)lroundf(y);
            if (have) SDL_RenderLine(app->renderer, (float)px, (float)py, (float)ix, (float)iy);
            px = ix; py = iy; have = true;
        }
    }
    if (shared_max > 0.0) {
        char scale_lbl[96];
        snprintf(scale_lbl, sizeof scale_lbl, "máx %.0f u.", shared_max);
        draw_text(app, F_SMALL, COL_DIM, plot.x + 4.0f * s,
                  plot.y + plot.h - 15.0f * s, scale_lbl);
    }
}
/* Observational tracking panel: displays only derived measurements of the
   tracked grouping, its observed transitions and individual charts. It never
   changes the world and labels identity attribution as instrumentation. */
static void draw_tracker_panel(App *app, Layout *L) {
    float s = L->scale;
    SDL_FRect area = L->events_area;
    if (!app->tracker_ready) {
        draw_wrapped(app, F_SMALL, COL_MUTED, area.x, area.y + 4.0f * s, area.w,
                     16.0f * s,
                     "Selecciona un sitio enlazado y pulsa G o «Seleccionar grupo enlazado». La pestaña Estructura seguirá esa agrupación a través de cambios de composición, crecimiento, desplazamiento, división, fusión o pérdida, sin alterar las reglas físicas.",
                     8, true, true, NULL);
        return;
    }
    const LifeTracker *tr = &app->tracker;
    const LifeTrackInfo *cur = life_tracker_current(tr);
    const LifeTrackInfo *prim = tr->primary_id ? life_tracker_info(tr, tr->primary_id) : NULL;
    const LifeTrackInfo *root = life_tracker_info(tr, tr->root_id);
    if (!cur && prim) cur = prim;
    if (!cur) {
        draw_wrapped(app, F_SMALL, COL_MUTED, area.x, area.y + 4.0f * s, area.w,
                     16.0f * s, "El seguimiento no tiene componentes activos.", 2, true, true, NULL);
        return;
    }
    unsigned family_active = 0, desc_active = 0;
    uint64_t family_size = 0, family_bonds = 0, desc_size = 0;
    uint64_t family_counts[LIFE_TYPE_COUNT] = {0};
    uint64_t family_charge = 0, family_heat = 0, family_internal = 0;
    uint64_t family_bond_energy = 0, family_energy = 0;
    for (size_t k = 0; k < tr->info_count; ++k)
        if (tr->infos[k].active && tr->infos[k].family) {
            ++family_active;
            family_size += tr->infos[k].size;
            family_bonds += tr->infos[k].bonds;
            for (unsigned t = 0; t < LIFE_TYPE_COUNT; ++t)
                family_counts[t] += tr->infos[k].counts[t];
            family_charge += tr->infos[k].charge;
            family_heat += tr->infos[k].heat;
            family_internal += tr->infos[k].internal;
            family_bond_energy += tr->infos[k].bond_energy;
            family_energy += tr->infos[k].energy;
            if (tr->infos[k].id != tr->root_id) {
                ++desc_active;
                desc_size += tr->infos[k].size;
            }
        }
    bool root_active = root && root->active;
    float y = area.y;
    char line[220];
    snprintf(line, sizeof line, "Estructura seguida #%u · raíz #%u · padre #%u",
             cur->id, cur->root_id, cur->parent_id);
    draw_text(app, F_BOLD, COL_TEXT, area.x, y, line);
    y += 18.0f * s;
    if (root_active)
        snprintf(line, sizeof line, "Identidad original #%u activa · familia %u componente(s), %" PRIu64 " sitio(s)",
                 tr->root_id, family_active, family_size);
    else if (family_active > 0)
        snprintf(line, sizeof line, "Identidad original #%u PERDIDA · continúa fragmento/familia #%u (%u comp., %" PRIu64 " sitios)",
                 tr->root_id, cur->id, family_active, family_size);
    else
        snprintf(line, sizeof line, "Estructura EXTINGUIDA · último estado activo t=%" PRIu64 " (tamaño %u)",
                 tr->last_active_tick, cur->size);
    draw_wrapped(app, F_SMALL, root_active ? COL_OK : COL_WARN, area.x, y, area.w,
                 13.0f * s, line, 1, true, true, NULL);
    y += 15.0f * s;
    if (cur->active)
        snprintf(line, sizeof line, "%s · nace t=%u · activa en t=%" PRIu64,
                 cur->focal ? "focal" : "emparentada", cur->birth_tick,
                 app->world->history.tick);
    else
        snprintf(line, sizeof line, "inactiva · t=%u→%u · %s",
                 cur->birth_tick, cur->end_tick,
                 cur->merges ? "absorbida en una fusión" : "perdida o disuelta");
    draw_wrapped(app, F_SMALL, cur->active ? COL_OK : COL_WARN, area.x, y, area.w,
                 13.0f * s, line, 1, true, true, NULL);
    y += 15.0f * s;
    char val[220];
    snprintf(val, sizeof val, "%u sitios · %u enlaces · %u ciclos",
             cur->size, cur->bonds, cur->cycles);
    draw_stat_row(app, area.x, y, area.w, 16.0f * s, "Selección", val);
    y += 16.0f * s;
    snprintf(val, sizeof val, "A %u · B %u · C %u · D %u · R %u",
             cur->counts[LIFE_A], cur->counts[LIFE_B], cur->counts[LIFE_C],
             cur->counts[LIFE_D], cur->counts[LIFE_R]);
    draw_stat_row(app, area.x, y, area.w, 16.0f * s, "Composición sel.", val);
    y += 16.0f * s;
    snprintf(val, sizeof val, "int. %" PRIu64 " · cal. %" PRIu64 " · carga %" PRIu64 " · enl. %" PRIu64 " = %" PRIu64 " u.",
             cur->internal, cur->heat, cur->charge, cur->bond_energy,
             cur->energy);
    draw_stat_row(app, area.x, y, area.w, 16.0f * s, "Energía sel.", val);
    y += 16.0f * s;
    snprintf(val, sizeof val, "raíz #%u %s (%u sitios) · descendientes %u comp., %" PRIu64 " sitios",
             tr->root_id, root_active ? "activa" : "perdida",
             root_active ? root->size : 0, desc_active, desc_size);
    draw_stat_row(app, area.x, y, area.w, 16.0f * s, "Raíz / desc.", val);
    y += 16.0f * s;
    snprintf(val, sizeof val, "%u comp. · %" PRIu64 " sitios · %" PRIu64 " enl. (A %" PRIu64 " B %" PRIu64 " C %" PRIu64 " D %" PRIu64 ")",
             family_active, family_size, family_bonds,
             family_counts[LIFE_A], family_counts[LIFE_B],
             family_counts[LIFE_C], family_counts[LIFE_D]);
    draw_stat_row(app, area.x, y, area.w, 16.0f * s, "Familia", val);
    y += 16.0f * s;
    snprintf(val, sizeof val, "int. %" PRIu64 " · cal. %" PRIu64 " · carga %" PRIu64 " · enl. %" PRIu64 " = %" PRIu64 " u.",
             family_internal, family_heat, family_charge,
             family_bond_energy, family_energy);
    draw_stat_row(app, area.x, y, area.w, 16.0f * s, "Energía fam.", val);
    y += 16.0f * s;
    if (app->world->config.phases & LIFE_OPEN_ENERGY) {
        snprintf(val, sizeof val, "%" PRIu64 " u. de %" PRIu64 " · suministrado %" PRIu64 " u.",
                 app->world->external.reservoir,
                 app->world->external.initial_reservoir,
                 app->world->external.supplied);
        draw_stat_row(app, area.x, y, area.w, 16.0f * s, "Reservorio", val);
        y += 16.0f * s;
    }
    snprintf(val, sizeof val, "%u divisiones · %u fusiones · %u desplazamientos",
             cur->splits, cur->merges, cur->moves);
    draw_stat_row(app, area.x, y, area.w, 16.0f * s, "Transiciones", val);
    y += 18.0f * s;
    draw_wrapped(app, F_SMALL, COL_DIM, area.x, y, area.w, 12.0f * s,
                 "Identidad observacional (instrumentación): se atribuye por solapamiento de sitios persistentes; tras un desplazamiento solo se conserva si la coincidencia de firma es única. No concede ventajas ni es una propiedad física. Marcadores: anillo rosa = división, naranja = fusión (derivados de enlaces reales).",
                 3, true, true, NULL);
    y += 36.0f * s;
    float remain = area.y + area.h - y;
    if (remain < 24.0f * s) return;
    float log_h = minf(92.0f * s, remain * 0.34f);
    float charts_h = remain - log_h - 5.0f * s;
    if (charts_h > 42.0f * s) {
        LifeTrackSample smp[LIFE_TRACK_SAMPLE_MAX];
        size_t ns = life_tracker_samples(tr, smp, LIFE_TRACK_SAMPLE_MAX);
        float gap = 4.0f * s;
        float ph = (charts_h - 2.0f * gap) / 3.0f;
        int f1[3] = {0, 1, 2};
        SDL_Color c1[3] = {COL_ACCENT, COL_OK, rgba(179, 136, 255, 255)};
        int f2[4] = {3, 4, 5, 6};
        SDL_Color c2[4] = {type_color(LIFE_A), type_color(LIFE_B), type_color(LIFE_C), type_color(LIFE_D)};
        int f3[4] = {8, 9, 10, 11};
        SDL_Color c3[4] = {rgba(94, 234, 212, 255), COL_WARN, COL_OK, COL_ACCENT};
        char sm[96];
        snprintf(sm, sizeof sm, "tamaño %u · enlaces %u", cur->size, cur->bonds);
        track_graph_panel(app, (SDL_FRect){area.x, y, area.w, ph},
                          "Estructura: tamaño y enlaces", sm, smp, ns, f1, c1, 3, s);
        y += ph + gap;
        snprintf(sm, sizeof sm, "A %u · B %u · C %u · D %u",
                 cur->counts[LIFE_A], cur->counts[LIFE_B],
                 cur->counts[LIFE_C], cur->counts[LIFE_D]);
        track_graph_panel(app, (SDL_FRect){area.x, y, area.w, ph},
                          "Estructura: composición", sm, smp, ns, f2, c2, 4, s);
        y += ph + gap;
        snprintf(sm, sizeof sm, "energía %" PRIu64 " u.", cur->energy);
        track_graph_panel(app, (SDL_FRect){area.x, y, area.w, ph},
                          "Estructura: energía (carga, calor, interna, total)", sm,
                          smp, ns, f3, c3, 4, s);
        y += ph + gap;
    }
    SDL_FRect logr = {area.x, y, area.w, log_h};
    if (logr.h >= 24.0f * s) {
        panel_rect(app, logr, 6.0f * s, rgba(17, 26, 38, 255), rgba(33, 48, 66, 255));
        draw_text(app, F_SMALL, COL_MUTED, logr.x + 7.0f * s, logr.y + 4.0f * s,
                  "Historial observado");
        LifeTrackLog logs[LIFE_TRACK_LOG_MAX];
        size_t nl = life_tracker_log_recent(tr, logs, LIFE_TRACK_LOG_MAX);
        float row_h = 17.0f * s;
        int visible = (int)((logr.h - 20.0f * s) / row_h);
        if (visible < 1) visible = 1;
        int max_scroll = nl > (size_t)visible ? (int)nl - visible : 0;
        if (app->track_log_scroll > max_scroll) app->track_log_scroll = max_scroll;
        if (app->track_log_scroll < 0) app->track_log_scroll = 0;
        float ly = logr.y + 19.0f * s;
        for (int r = 0; r < visible; ++r) {
            int idx = (int)nl - 1 - app->track_log_scroll - r;
            if (idx < 0) break;
            const LifeTrackLog *lg = &logs[idx];
            char msg[220];
            if (lg->kind == LIFE_TRACK_SPLIT)
                snprintf(msg, sizeof msg, "t=%" PRIu64 " División: nuevo #%u (padre #%u) · %u→%u sitios",
                         lg->tick, lg->id, lg->other, lg->from_size, lg->to_size);
            else if (lg->kind == LIFE_TRACK_MERGE)
                snprintf(msg, sizeof msg, "t=%" PRIu64 " Fusión: #%u absorbe a #%u · %u sitios",
                         lg->tick, lg->id, lg->other, lg->from_size);
            else if (lg->kind == LIFE_TRACK_GROW || lg->kind == LIFE_TRACK_SHRINK ||
                     lg->kind == LIFE_TRACK_CHANGE)
                snprintf(msg, sizeof msg, "t=%" PRIu64 " %s: #%u · %u→%u sitios",
                         lg->tick, track_kind_label(lg->kind), lg->id, lg->from_size, lg->to_size);
            else if (lg->kind == LIFE_TRACK_MOVE)
                snprintf(msg, sizeof msg, "t=%" PRIu64 " Desplazamiento: #%u · %u sitios",
                         lg->tick, lg->id, lg->to_size);
            else if (lg->kind == LIFE_TRACK_LOST)
                snprintf(msg, sizeof msg, "t=%" PRIu64 " Pérdida: #%u · %u sitios",
                         lg->tick, lg->id, lg->from_size);
            else
                snprintf(msg, sizeof msg, "t=%" PRIu64 " %s: #%u · %u sitios",
                         lg->tick, track_kind_label(lg->kind), lg->id, lg->to_size);
            SDL_Color col = lg->kind == LIFE_TRACK_SPLIT ? COL_PINK :
                            lg->kind == LIFE_TRACK_MERGE ? COL_ORANGE :
                            lg->kind == LIFE_TRACK_LOST ? COL_WARN : COL_TEXT;
            draw_wrapped(app, F_SMALL, col, logr.x + 7.0f * s, ly, logr.w - 14.0f * s,
                         13.0f * s, msg, 1, true, true, NULL);
            ly += row_h;
        }
    }
}
static void draw_sidebar(App *app, Layout *L) {
    if (!app->panel_open) return;
    float s = L->scale;
    SDL_FRect p = L->panel;
    fill_rect(app, p.x, p.y, p.w, p.h, COL_PANEL);
    fill_rect(app, p.x, p.y, 1.0f, p.h, COL_BORDER);
    float pad = L->pad;
    draw_text(app, F_HEAD_BOLD, COL_TEXT, p.x + pad, p.y + pad - 2.0f * s, "Inspector");
    float x = p.x + pad;
    float inner = p.w - 2.0f * pad;
    float iy = p.y + pad + 36.0f * s;
    /* Inspector block */
    {
        SDL_Rect clip = {(int)x, (int)iy, (int)inner, (int)L->inspector_h};
        SDL_SetRenderClipRect(app->renderer, &clip);
        float y = iy;
        if (!app->selected || app->sel_index >= app->world->count) {
            draw_text(app, F_BOLD, COL_TEXT, x, y, "Nada seleccionado");
            y += 26.0f * s;
            const char *msg = "Haz clic en un sitio del mundo para inspeccionarlo. Arrastra para desplazar y usa la rueda para acercar el zoom.";
            y += draw_wrapped(app, F_SMALL, COL_MUTED, x, y, inner, 16.0f * s, msg, 4, true, true, NULL);
            y += 6.0f * s;
            if (app->hover_valid && app->hover_index < app->world->count) {
                uint32_t hx, hy;
                site_xy(app->world, (uint32_t)app->hover_index, &hx, &hy);
                unsigned t = app->world->sites[app->hover_index].type;
                char buf[160];
                snprintf(buf, sizeof buf, "Bajo el cursor: (%u, %u) · %s", hx, hy, type_name(t));
                draw_wrapped(app, F_SMALL, COL_ACCENT, x, y, inner, 15.0f * s, buf, 2, true, true, NULL);
            } else {
                draw_wrapped(app, F_SMALL, COL_DIM, x, y, inner, 15.0f * s,
                             "Pasa el cursor sobre el mapa para ver coordenadas y una descripción breve.", 2, true, true, NULL);
            }
        } else if (app->group_mode) {
            const LifeWorld *w = app->world;
            char head[80];
            uint32_t sx, sy;
            site_xy(w, (uint32_t)app->sel_index, &sx, &sy);
            snprintf(head, sizeof head, "Grupo enlazado");
            draw_text(app, F_HEAD_BOLD, COL_TEXT, x, y, head);
            char badge[96] = "Selección de grupo";
            float bw = pill_text_width(app, badge, 20.0f * s);
            draw_pill_text(app, x + inner - bw, y + 1.0f * s, 20.0f * s, badge,
                           COL_ACCENT, mix_color(COL_PANEL2, COL_ACCENT, 0.16f),
                           mix_color(COL_PANEL2, COL_ACCENT, 0.50f));
            y += 26.0f * s;
            y += draw_wrapped(app, F_SMALL, COL_MUTED, x, y, inner, 16.0f * s,
                              "Sitios unidos por enlaces. El contorno blanco marca a todos los miembros.", 2, true, true, NULL);
            y += 6.0f * s;
            if (app->sel_has_notice) {
                draw_notice_box(app, x, y, inner);
                y += notice_box_height(app, inner) + 6.0f * s;
            }
            unsigned counts[LIFE_TYPE_COUNT] = {0};
            uint64_t heat = 0, energy = 0, links = 0, charge = 0, internal = 0;
            uint64_t branched = 0, max_deg = 0;
            if (app->bfs_mark) {
                for (size_t i = 0; i < w->count; ++i) {
                    if (app->bfs_mark[i] != app->sel_group_stamp) continue;
                    LifeSite site = w->sites[i];
                    if (site.type < LIFE_TYPE_COUNT) counts[site.type]++;
                    heat += site.heat;
                    charge += site.charge;
                    internal += life_types[site.type].internal;
                    energy += (uint64_t)site.heat + life_types[site.type].internal + site.charge;
                    unsigned deg = !!(site.bonds & LIFE_N) + !!(site.bonds & LIFE_E) +
                                   !!(site.bonds & LIFE_S) + !!(site.bonds & LIFE_W);
                    if (deg >= 3) ++branched;
                    if (deg > max_deg) max_deg = deg;
                    links += !!(site.bonds & LIFE_E) + !!(site.bonds & LIFE_S);
                }
            }
            energy += links;
            uint64_t cycles = links + 1u > app->sel_group_count ?
                              links + 1u - app->sel_group_count : 0;
            bool compact_track = app->sidebar_tab == 3;
            char val[180];
            snprintf(val, sizeof val, "%zu", app->sel_group_count);
            draw_stat_row(app, x, y, inner, 19.0f * s, "Sitios enlazados", val); y += 19.0f * s;
            snprintf(val, sizeof val, "A %u · B %u · C %u · D %u · R %u",
                     counts[LIFE_A], counts[LIFE_B], counts[LIFE_C], counts[LIFE_D], counts[LIFE_R]);
            draw_stat_row(app, x, y, inner, 19.0f * s, "Composición", val); y += 19.0f * s;
            if (compact_track) {
                snprintf(val, sizeof val, "%" PRIu64, links);
                draw_stat_row(app, x, y, inner, 19.0f * s, "Enlaces", val); y += 19.0f * s;
                y += 8.0f * s;
            }
            if (!compact_track) {
            snprintf(val, sizeof val, "%" PRIu64 " u.", heat);
            draw_stat_row(app, x, y, inner, 19.0f * s, "Calor total", val); y += 19.0f * s;
            snprintf(val, sizeof val, "%" PRIu64 " u.", charge);
            draw_stat_row(app, x, y, inner, 19.0f * s, "Carga útil", val); y += 19.0f * s;
            snprintf(val, sizeof val, "%" PRIu64 " u.", internal);
            draw_stat_row(app, x, y, inner, 19.0f * s, "Energía interna", val); y += 19.0f * s;
            snprintf(val, sizeof val, "%" PRIu64, links);
            draw_stat_row(app, x, y, inner, 19.0f * s, "Enlaces", val); y += 19.0f * s;
            snprintf(val, sizeof val, "%" PRIu64 " u. (%" PRIu64 " enlaces)",
                     energy, links);
            draw_stat_row(app, x, y, inner, 19.0f * s, "Energía total", val); y += 19.0f * s;
            snprintf(val, sizeof val, "%" PRIu64 " u.", internal + charge);
            draw_stat_row(app, x, y, inner, 19.0f * s, "Química útil", val); y += 19.0f * s;
            snprintf(val, sizeof val, "%" PRIu64 " ciclos · %" PRIu64 " ramas · grado %" PRIu64,
                     cycles, branched, max_deg);
            draw_stat_row(app, x, y, inner, 19.0f * s, "Topología", val); y += 19.0f * s;
            if (app->group_ident_valid && app->group_ident_stable) {
                snprintf(val, sizeof val, "estable desde t=%" PRIu64 " · %" PRIu64 " cambios estructurales",
                         app->group_ident_since, app->group_ident_changes);
                draw_stat_row(app, x, y, inner, 19.0f * s, "Identidad", val); y += 19.0f * s;
                snprintf(val, sizeof val, "%" PRIu64 " ticks (mismo conjunto de sitios)",
                         w->history.tick - app->group_ident_since);
                draw_stat_row(app, x, y, inner, 19.0f * s, "Estabilidad", val); y += 19.0f * s;
            } else {
                draw_stat_row(app, x, y, inner, 19.0f * s, "Identidad", "no rastrable (cambió el conjunto)"); y += 19.0f * s;
                draw_stat_row(app, x, y, inner, 19.0f * s, "Estabilidad", "—"); y += 19.0f * s;
            }
            if (!compact_track) {
                y += 8.0f * s;
                y += 26.0f * s + 8.0f * s;
                draw_wrapped(app, F_SMALL, COL_DIM, x, y, inner, 13.5f * s,
                             "Selección de grupo: la identidad solo se declara estable mientras persiste exactamente el mismo conjunto de sitios conectados; los cambios de tipo o enlaces se cuentan aparte.", 3, true, true, NULL);
            }
            }
            (void)sx; (void)sy;
        } else {
            const LifeWorld *w = app->world;
            LifeSite site = w->sites[app->sel_index];
            uint32_t sx, sy;
            site_xy(w, (uint32_t)app->sel_index, &sx, &sy);
            char head[96];
            snprintf(head, sizeof head, "Sitio (%u, %u)", sx, sy);
            draw_text(app, F_HEAD_BOLD, COL_TEXT, x, y, head);
            const char *badge = "Posición fija";
            float bw = pill_text_width(app, badge, 20.0f * s);
            draw_pill_text(app, x + inner - bw, y + 1.0f * s, 20.0f * s, badge,
                           COL_ACCENT, mix_color(COL_PANEL2, COL_ACCENT, 0.16f),
                           mix_color(COL_PANEL2, COL_ACCENT, 0.50f));
            y += 26.0f * s;
            draw_sprite(app, type_shape(site.type), x + 13.0f * s, y + 16.0f * s,
                        26.0f * s, type_color(site.type), 255);
            if (site.type == LIFE_R)
                draw_sprite(app, 5, x + 13.0f * s, y + 16.0f * s, 8.0f * s, type_color(site.type), 255);
            int nh = 0; text_measure(app, F_BOLD, type_name(site.type), NULL, &nh);
            draw_text(app, F_BOLD, COL_TEXT, x + 32.0f * s, y + (34.0f * s - (float)nh) * 0.5f,
                      type_name(site.type));
            y += 34.0f * s;
            y += draw_wrapped(app, F_SMALL, COL_MUTED, x, y, inner, 16.0f * s,
                              type_desc(site.type), 3, true, true, NULL);
            y += 6.0f * s;
            if (app->sel_has_notice) {
                draw_notice_box(app, x, y, inner);
                y += notice_box_height(app, inner) + 6.0f * s;
            }
            const LifeTypeInfo *ti = &life_types[site.type];
            char val[160];
            snprintf(val, sizeof val, "%u", ti->mass);
            draw_stat_row(app, x, y, inner, 19.0f * s, "Masa", val); y += 19.0f * s;
            if (site.type == LIFE_EMPTY) snprintf(val, sizeof val, "—");
            else snprintf(val, sizeof val, "A: %u · B: %u", ti->a, ti->b);
            draw_stat_row(app, x, y, inner, 19.0f * s, "Composición", val); y += 19.0f * s;
            snprintf(val, sizeof val, "%u u.", site.heat);
            draw_stat_row(app, x, y, inner, 19.0f * s, "Calor", val); y += 19.0f * s;
            snprintf(val, sizeof val, "%u / %u u.", site.charge, LIFE_CHARGE_MAX);
            draw_stat_row(app, x, y, inner, 19.0f * s, "Carga útil", val); y += 19.0f * s;
            snprintf(val, sizeof val, "%u u.", ti->internal);
            draw_stat_row(app, x, y, inner, 19.0f * s, "Energía interna", val); y += 19.0f * s;
            snprintf(val, sizeof val, "%u u.", ti->internal + site.charge);
            draw_stat_row(app, x, y, inner, 19.0f * s, "Química útil", val); y += 19.0f * s;
            unsigned links_local = !!(site.bonds & LIFE_E) + !!(site.bonds & LIFE_S);
            uint64_t site_energy = (uint64_t)site.heat + ti->internal + links_local + site.charge;
            snprintf(val, sizeof val, "%" PRIu64 " u.", site_energy);
            draw_stat_row(app, x, y, inner, 19.0f * s, "Energía (sitio)", val); y += 19.0f * s;
            if (site.bonds) {
                char dirs[32] = "";
                static const unsigned order[4] = {LIFE_N, LIFE_E, LIFE_S, LIFE_W};
                for (int i = 0; i < 4; ++i) {
                    if (!(site.bonds & order[i])) continue;
                    if (*dirs) strncat(dirs, ", ", sizeof dirs - strlen(dirs) - 1);
                    strncat(dirs, direction_name(order[i]), sizeof dirs - strlen(dirs) - 1);
                }
                snprintf(val, sizeof val, "%u (%s)", (unsigned)(!!(site.bonds & 1) + !!(site.bonds & 2) +
                         !!(site.bonds & 4) + !!(site.bonds & 8)), dirs);
            } else snprintf(val, sizeof val, "Ninguno");
            draw_stat_row(app, x, y, inner, 19.0f * s, "Enlaces", val); y += 19.0f * s;
            if (site.bonds) {
                size_t gs = group_size_at(app, app->sel_index);
                snprintf(val, sizeof val, "%zu sitios", gs);
            } else snprintf(val, sizeof val, "—");
            draw_stat_row(app, x, y, inner, 19.0f * s, "Grupo", val); y += 19.0f * s;
            y += 8.0f * s;
            if (site.type == LIFE_R && w->lineage && w->parent && w->born) {
                char l1[128], l2[160], l3[160];
                snprintf(l1, sizeof l1, "Linaje: ID %" PRIu64, w->lineage[app->sel_index]);
                if (w->born[app->sel_index] == 0)
                    snprintf(l2, sizeof l2, "Progenitor: %" PRIu64 " · inicial", w->parent[app->sel_index]);
                else
                    snprintf(l2, sizeof l2, "Progenitor: %" PRIu64 " · nace t=%" PRIu64,
                             w->parent[app->sel_index], w->born[app->sel_index]);
                snprintf(l3, sizeof l3, "Gen %u · bit 0: %s · bit 1 neutral", site.gene,
                         (site.gene & 1) ? "A caliente (≥4)" : "A frío (<4)");
                draw_wrapped(app, F_SMALL, COL_TEXT, x, y, inner, 16.0f * s, l1, 1, true, true, NULL);
                y += 16.0f * s;
                draw_wrapped(app, F_SMALL, COL_TEXT, x, y, inner, 16.0f * s, l2, 1, true, true, NULL);
                y += 16.0f * s;
                draw_wrapped(app, F_SMALL, COL_MUTED, x, y, inner, 16.0f * s, l3, 1, true, true, NULL);
                y += 16.0f * s + 6.0f * s;
            }
            if (site.bonds) y += 26.0f * s + 8.0f * s;
            draw_wrapped(app, F_SMALL, COL_DIM, x, y, inner, 13.5f * s,
                         "Selección de posición fija: si el componente se mueve o desaparece, el aviso aparece aquí.", 2, true, true, NULL);
        }
        SDL_SetRenderClipRect(app->renderer, NULL);
    }
    /* Tab content */
    SDL_FRect area = L->events_area;
    if (area.h > 4.0f * s) {
        SDL_Rect clip = {(int)area.x, (int)area.y, (int)area.w, (int)area.h};
        SDL_SetRenderClipRect(app->renderer, &clip);
        if (app->sidebar_tab == 0) {
            refresh_recent(app);
            if (app->recent_count == 0) {
                draw_wrapped(app, F_SMALL, COL_MUTED, area.x, area.y + 4.0f * s, area.w, 16.0f * s,
                             "Aún no hay sucesos. Pulsa Continuar o Paso para que el motor registre lo que ocurre.", 4, true, true, NULL);
            } else {
                float row_h = 46.0f * s;
                int visible = (int)(area.h / row_h);
                if (visible < 1) visible = 1;
                int max_scroll = app->recent_count > visible ? app->recent_count - visible : 0;
                if (app->event_scroll > max_scroll) app->event_scroll = max_scroll;
                if (app->event_scroll < 0) app->event_scroll = 0;
                for (int i = 0; i < visible; ++i) {
                    int idx = app->recent_count - 1 - app->event_scroll - i;
                    if (idx < 0) break;
                    LifeEvent ev = app->recent[idx];
                    SDL_FRect row = {area.x, area.y + (float)i * row_h, area.w, row_h - 4.0f * s};
                    if (row.y + row.h > area.y + area.h + 0.5f) break;
                    bool focused = app->has_focus_event && app->focus_event.seq == ev.seq;
                    bool hovered = rect_contains(row, (float)app->mouse_x, (float)app->mouse_y);
                    SDL_Color fill = focused ? COL_ACCENT_DARK : hovered ? COL_PANEL3 : rgba(19, 29, 42, 255);
                    SDL_Color border = focused ? COL_ACCENT : hovered ? COL_BORDER : rgba(33, 48, 66, 255);
                    panel_rect(app, row, 6.0f * s, fill, border);
                    SDL_Color ec = event_color(&ev);
                    fill_round_rect(app, (SDL_FRect){row.x + 5.0f * s, row.y + 8.0f * s,
                                                     3.0f * s, row.h - 16.0f * s}, 1.5f * s, ec);
                    char title[256], meta[192], bal[64];
                    event_title(app->world, &ev, title, sizeof title);
                    uint32_t ex, ey;
                    site_xy(app->world, ev.index, &ex, &ey);
                    if (ev.energy_delta != 0)
                        snprintf(bal, sizeof bal, "ΔE %+lld", (long long)ev.energy_delta);
                    else if (ev.heat_delta != 0)
                        snprintf(bal, sizeof bal, "calor %+lld · E const.", (long long)ev.heat_delta);
                    else if (ev.type == LIFE_EVENT_REACTION_REVERSE && (app->world->config.phases & LIFE_EXTENDED))
                        snprintf(bal, sizeof bal, "carga −1 · E const.");
                    else if (ev.type == LIFE_EVENT_DIFFUSION)
                        snprintf(bal, sizeof bal, "calor conservado");
                    else if (ev.type == LIFE_EVENT_CARRY)
                        snprintf(bal, sizeof bal, "carga conservada");
                    else if (ev.type == LIFE_EVENT_ENERGY_SHARE)
                        snprintf(bal, sizeof bal, "carga conservada");
                    else if (ev.type == LIFE_EVENT_SUPPLY)
                        snprintf(bal, sizeof bal, "reservorio −1 · carga +1");
                    else if (ev.type == LIFE_EVENT_RESERVOIR_INFLOW)
                        snprintf(bal, sizeof bal, "entra energía útil");
                    else if (ev.type == LIFE_EVENT_HEAT_SINK)
                        snprintf(bal, sizeof bal, "calor −1 · salida contabilizada");
                    else
                        snprintf(bal, sizeof bal, "energía conservada");
                    snprintf(meta, sizeof meta, "t=%" PRIu64 " · (%u, %u) · %s",
                             ev.tick, ex, ey, bal);
                    float tx = row.x + 13.0f * s;
                    float tw = row.w - 20.0f * s;
                    draw_wrapped(app, F_SMALL, COL_TEXT, tx, row.y + 5.0f * s, tw,
                                 15.0f * s, title, 1, true, true, NULL);
                    draw_wrapped(app, F_SMALL, COL_MUTED, tx, row.y + 22.0f * s, tw,
                                 14.0f * s, meta, 1, true, true, NULL);
                }
                if (app->recent_count > visible) {
                    float tr_x = area.x + area.w - 4.0f * s;
                    float tr_y = area.y + 4.0f * s;
                    float tr_h = area.h - 8.0f * s;
                    fill_round_rect(app, (SDL_FRect){tr_x, tr_y, 2.5f * s, tr_h}, 1.0f * s,
                                    with_alpha(COL_BORDER, 120));
                    float frac = (float)visible / (float)app->recent_count;
                    float th = maxf(12.0f * s, tr_h * frac);
                    float tpos = max_scroll > 0 ? (float)app->event_scroll / (float)max_scroll : 0;
                    fill_round_rect(app, (SDL_FRect){tr_x, tr_y + (tr_h - th) * tpos, 2.5f * s, th},
                                    1.0f * s, with_alpha(COL_ACCENT, 190));
                }
            }
        } else if (app->sidebar_tab == 1) {
            refresh_stats(app);
            const LifeWorld *w = app->world;
            const LifeHistory *h = &w->history;
            struct { char label[32]; char value[200]; } rows[64];
            int nr = 0;
            LifeCounters cnt;
            life_counters_get(w, &cnt);
            char hashbuf[32] = "";
            uint64_t hv = life_hash(w);
            snprintf(hashbuf, sizeof hashbuf, "%016" PRIx64, hv);
            double vt = (double)h->tick / (double)(w->config.substeps ? w->config.substeps : 1);
            snprintf(rows[nr].label, 32, "Tick exacto"); snprintf(rows[nr].value, 200, "%" PRIu64, h->tick); nr++;
            snprintf(rows[nr].label, 32, "Tiempo virtual"); snprintf(rows[nr].value, 200, "%.2f u.t.", vt); nr++;
            snprintf(rows[nr].label, 32, "Pasos por unidad"); snprintf(rows[nr].value, 200, "%u", w->config.substeps); nr++;
            snprintf(rows[nr].label, 32, "Velocidad exacta"); snprintf(rows[nr].value, 200, "%s (%.2f×)",
                     speed_name(app->speed), speed_multiplier(app->speed)); nr++;
            snprintf(rows[nr].label, 32, "Modo"); snprintf(rows[nr].value, 200, "%s",
                     w->config.mode == LIFE_CONTROL ? "Control de copia" : "Disperso"); nr++;
            snprintf(rows[nr].label, 32, "Borde"); snprintf(rows[nr].value, 200, "%s",
                     w->config.boundary == LIFE_PERIODIC ? "Periódico" : "Cerrado"); nr++;
            {
                char phases[200] = "";
                const struct { unsigned bit; const char *name; } names[] = {
                    {LIFE_TRANSPORT, "transporte"}, {LIFE_DIFFUSION, "difusión"},
                    {LIFE_REACTIONS, "reacciones"}, {LIFE_BONDS, "enlaces"},
                    {LIFE_COLLECTIVE, "colectivo"}, {LIFE_STRUCT_COPY, "copia estructural"},
                    {LIFE_EXTENDED, "química extendida"}, {LIFE_CARRIED, "carga transportada"},
                    {LIFE_REORGANIZE, "reorganización"},
                    {LIFE_OPEN_ENERGY, "energía externa"},
                    {LIFE_COMPARTMENTS, "compartimentos"},
                    {LIFE_SPATIAL_ENERGY, "entorno espacial"},
                    {LIFE_STRUCT_CHEM, "química estructural"},
                    {LIFE_SUPPLY_TARGETED, "suministro dirigido"}
                };
                for (size_t pi = 0; pi < sizeof names / sizeof *names; ++pi) {
                    if (!(w->config.phases & names[pi].bit)) continue;
                    if (*phases) strncat(phases, ", ", sizeof phases - strlen(phases) - 1);
                    strncat(phases, names[pi].name, sizeof phases - strlen(phases) - 1);
                }
                snprintf(rows[nr].label, 32, "Fases");
                snprintf(rows[nr].value, 200, "%s", phases[0] ? phases : "ninguna");
                nr++;
            }
            snprintf(rows[nr].label, 32, "Semilla"); snprintf(rows[nr].value, 200, "%" PRIu64, h->seed); nr++;
            snprintf(rows[nr].label, 32, "Masa total"); snprintf(rows[nr].value, 200, "%" PRIu64, app->totals.mass); nr++;
            snprintf(rows[nr].label, 32, "Energía total"); snprintf(rows[nr].value, 200, "%" PRIu64 " u.", app->totals.energy); nr++;
            snprintf(rows[nr].label, 32, "Calor total"); snprintf(rows[nr].value, 200, "%" PRIu64 " u.", app->totals.heat); nr++;
            snprintf(rows[nr].label, 32, "Carga útil total"); snprintf(rows[nr].value, 200, "%" PRIu64 " u.", app->totals.charge); nr++;
            snprintf(rows[nr].label, 32, "Enlaces"); snprintf(rows[nr].value, 200, "%" PRIu64, app->totals.bonds); nr++;
            {
                uint64_t internal = app->totals.energy >= app->totals.heat + app->totals.charge + app->totals.bonds ?
                    app->totals.energy - app->totals.heat - app->totals.charge - app->totals.bonds : 0;
                snprintf(rows[nr].label, 32, "Energía interna"); snprintf(rows[nr].value, 200, "%" PRIu64 " u.", internal); nr++;
                snprintf(rows[nr].label, 32, "Química útil"); snprintf(rows[nr].value, 200, "%" PRIu64 " u. (interna + carga)", internal + app->totals.charge); nr++;
            }
            snprintf(rows[nr].label, 32, "Grupos enlazados"); snprintf(rows[nr].value, 200, "%" PRIu64 " (mayor %" PRIu64 ")",
                     app->groups.groups, app->groups.largest); nr++;
            snprintf(rows[nr].label, 32, "Ciclos / ramas"); snprintf(rows[nr].value, 200, "%" PRIu64 " / %" PRIu64,
                     app->groups.cycles, app->groups.branched); nr++;
            snprintf(rows[nr].label, 32, "Anillos / árboles"); snprintf(rows[nr].value, 200, "%" PRIu64 " / %" PRIu64,
                     app->groups.ring_groups, app->groups.tree_groups); nr++;
            snprintf(rows[nr].label, 32, "Grupos ramificados"); snprintf(rows[nr].value, 200, "%" PRIu64 " (grado máx. %" PRIu64 ")",
                     app->groups.branched_groups, app->groups.max_degree); nr++;
            snprintf(rows[nr].label, 32, "Tamaños 2/3/4/5"); snprintf(rows[nr].value, 200, "%" PRIu64 "/%" PRIu64 "/%" PRIu64 "/%" PRIu64,
                     app->groups.size_hist[0], app->groups.size_hist[1],
                     app->groups.size_hist[2], app->groups.size_hist[3]); nr++;
            snprintf(rows[nr].label, 32, "Tamaños 6–10/11–20/21+"); snprintf(rows[nr].value, 200, "%" PRIu64 "/%" PRIu64 "/%" PRIu64,
                     app->groups.size_hist[4], app->groups.size_hist[5],
                     app->groups.size_hist[6] + app->groups.size_hist[7]); nr++;
            snprintf(rows[nr].label, 32, "Configuraciones"); snprintf(rows[nr].value, 200, "%" PRIu64 " firmas distintas",
                     app->groups.diverse_signatures); nr++;
            snprintf(rows[nr].label, 32, "Aristas de frontera"); snprintf(rows[nr].value, 200, "%" PRIu64,
                     app->groups.boundary_edges); nr++;
            snprintf(rows[nr].label, 32, "Paredes / permeables"); snprintf(rows[nr].value, 200, "%" PRIu64 " / %" PRIu64,
                     app->groups.wall_blocked_edges, app->groups.permeable_boundary_edges); nr++;
            snprintf(rows[nr].label, 32, "Regiones int./ext./periód."); snprintf(rows[nr].value, 200, "%" PRIu64 " / %" PRIu64 " / %" PRIu64,
                     app->groups.interior_regions, app->groups.exterior_regions,
                     app->groups.periodic_regions); nr++;
            snprintf(rows[nr].label, 32, "Sitios int./ext./periód."); snprintf(rows[nr].value, 200, "%" PRIu64 " / %" PRIu64 " / %" PRIu64,
                     app->groups.interior_sites, app->groups.exterior_sites,
                     app->groups.periodic_sites); nr++;
            snprintf(rows[nr].label, 32, "Calor int./ext./periód."); snprintf(rows[nr].value, 200, "%" PRIu64 " / %" PRIu64 " / %" PRIu64 " u.",
                     app->groups.interior_heat, app->groups.exterior_heat,
                     app->groups.periodic_heat); nr++;
            snprintf(rows[nr].label, 32, "Mayor región interior"); snprintf(rows[nr].value, 200, "%" PRIu64 " sitios",
                     app->groups.largest_interior); nr++;
            snprintf(rows[nr].label, 32, "Componente D"); snprintf(rows[nr].value, 200, "%" PRIu64, app->totals.d); nr++;
            snprintf(rows[nr].label, 32, "Réplicas R"); snprintf(rows[nr].value, 200, "%" PRIu64, app->totals.replicators); nr++;
            snprintf(rows[nr].label, 32, "Energía inicial"); snprintf(rows[nr].value, 200, "%" PRIu64, h->initial_energy); nr++;
            snprintf(rows[nr].label, 32, "Entradas / salidas"); snprintf(rows[nr].value, 200, "+%" PRIu64 " / −%" PRIu64,
                     h->energy_in, h->energy_out); nr++;
            if (w->config.phases & LIFE_OPEN_ENERGY) {
                snprintf(rows[nr].label, 32, "Reservorio externo");
                snprintf(rows[nr].value, 200, "%" PRIu64 " u. (inicial %" PRIu64 ")",
                         w->external.reservoir, w->external.initial_reservoir); nr++;
                snprintf(rows[nr].label, 32, "Reservorio: flujo");
                snprintf(rows[nr].value, 200, "entró +%" PRIu64 " · transfirió %" PRIu64 " u. útil",
                         w->external.inflow, w->external.supplied); nr++;
                snprintf(rows[nr].label, 32, "Reservorio: eventos");
                snprintf(rows[nr].value, 200, "%" PRIu64 " entradas · %" PRIu64 " transferencias",
                         cnt.events[LIFE_EVENT_RESERVOIR_INFLOW],
                         cnt.events[LIFE_EVENT_SUPPLY]); nr++;
            }
            if (w->config.phases & LIFE_SPATIAL_ENERGY) {
                static const char *zones[] = {"todo", "mitad izquierda", "mitad derecha",
                                              "centro", "borde"};
                static const char *sinks[] = {"ninguno", "mitad derecha",
                                              "centro", "borde"};
                unsigned sz = w->config.supply_zone <= LIFE_ZONE_BORDER ? w->config.supply_zone : 0;
                unsigned kz = w->config.sink_zone <= LIFE_SINK_BORDER ? w->config.sink_zone : 0;
                snprintf(rows[nr].label, 32, "Zona de suministro");
                snprintf(rows[nr].value, 200, "%s", zones[sz]); nr++;
                snprintf(rows[nr].label, 32, "Sumidero térmico");
                snprintf(rows[nr].value, 200, "%s · tasa %u/u.t.", sinks[kz], w->config.sink_rate); nr++;
                snprintf(rows[nr].label, 32, "Calor retirado");
                snprintf(rows[nr].value, 200, "%" PRIu64 " u. (%" PRIu64 " eventos)",
                         cnt.heat_sink_units, cnt.events[LIFE_EVENT_HEAT_SINK]); nr++;
                snprintf(rows[nr].label, 32, "Suministro: intentos");
                snprintf(rows[nr].value, 200, "%" PRIu64 " (aceptados %" PRIu64 " · zona %" PRIu64 " · llenos %" PRIu64 " · no elegibles %" PRIu64 ")",
                         cnt.supply_attempts, cnt.external_supply_units,
                         cnt.supply_rejected_zone, cnt.supply_rejected_full,
                         cnt.supply_rejected_ineligible); nr++;
            }
            if (w->config.phases & LIFE_STRUCT_CHEM) {
                snprintf(rows[nr].label, 32, "Química estructural");
                snprintf(rows[nr].value, 200, "%" PRIu64 " incorporaciones · %" PRIu64 " liberaciones · %" PRIu64 " transmutaciones",
                         cnt.struct_incorporations, cnt.struct_releases,
                         cnt.struct_transmutes); nr++;
            }
            snprintf(rows[nr].label, 32, "Eventos del motor"); snprintf(rows[nr].value, 200, "%" PRIu64 " (contador científico)",
                     cnt.total); nr++;
            snprintf(rows[nr].label, 32, "Calor → enlace / carga"); snprintf(rows[nr].value, 200, "%" PRIu64 " / %" PRIu64 " u.",
                     cnt.heat_to_bond, cnt.charge_to_bond); nr++;
            snprintf(rows[nr].label, 32, "Enlace → calor"); snprintf(rows[nr].value, 200, "%" PRIu64 " u.", cnt.bond_to_heat); nr++;
            snprintf(rows[nr].label, 32, "Calor ↔ interna"); snprintf(rows[nr].value, 200, "%" PRIu64 " / %" PRIu64 " u.",
                     cnt.heat_to_internal, cnt.internal_to_heat); nr++;
            snprintf(rows[nr].label, 32, "Carga ↔ interna"); snprintf(rows[nr].value, 200, "%" PRIu64 " / %" PRIu64 " u.",
                     cnt.charge_to_internal, cnt.internal_to_charge); nr++;
            snprintf(rows[nr].label, 32, "Carga → calor"); snprintf(rows[nr].value, 200, "%" PRIu64 " u.", cnt.charge_to_heat); nr++;
            snprintf(rows[nr].label, 32, "Reorganización"); snprintf(rows[nr].value, 200, "%" PRIu64 " enlaces migrados",
                     cnt.rewires); nr++;
            snprintf(rows[nr].label, 32, "Carga transportada"); snprintf(rows[nr].value, 200, "%" PRIu64 " unidades · %" PRIu64 " viajes",
                     cnt.carried_charge_units,
                     cnt.events[LIFE_EVENT_CARRY]); nr++;
            snprintf(rows[nr].label, 32, "Propiedades de enlace");
            snprintf(rows[nr].value, 200, "%" PRIu64 " formados · %" PRIu64 " rotos · %" PRIu64 " intercambios",
                     cnt.bond_props_formations, cnt.bond_props_breaks,
                     cnt.energy_shares); nr++;
            snprintf(rows[nr].label, 32, "Reacción inversa"); snprintf(rows[nr].value, 200, "%" PRIu64 " con carga · %" PRIu64 " con calor",
                     cnt.reverse_charge_events, cnt.reverse_heat_events); nr++;
            snprintf(rows[nr].label, 32, "Hash de estado"); snprintf(rows[nr].value, 200, "%s", hashbuf); nr++;
            float row_h = 18.0f * s;
            int visible = (int)(area.h / row_h);
            if (visible < 1) visible = 1;
            int max_scroll = nr > visible ? nr - visible : 0;
            if (app->details_scroll > max_scroll) app->details_scroll = max_scroll;
            if (app->details_scroll < 0) app->details_scroll = 0;
            for (int i = 0; i < visible; ++i) {
                int idx = app->details_scroll + i;
                if (idx >= nr) break;
                float y = area.y + (float)i * row_h;
                float lw = (float)text_width(app, F_SMALL, rows[idx].label);
                int lh = 0; text_measure(app, F_SMALL, rows[idx].label, NULL, &lh);
                draw_text(app, F_SMALL, COL_MUTED, area.x, y + (row_h - (float)lh) * 0.5f, rows[idx].label);
                float vx = area.x + lw + 8.0f * s;
                float vw = area.x + area.w - vx;
                if (vw < 20.0f * s) vx = area.x, vw = area.w;
                int vh = 0; text_measure(app, F_SMALL, rows[idx].value, NULL, &vh);
                draw_wrapped(app, F_SMALL, COL_TEXT, vx, y + (row_h - (float)vh) * 0.5f,
                             vw, 14.0f * s, rows[idx].value, 1, true, true, NULL);
                fill_rect(app, area.x, y + row_h - 1.0f, area.w, 1.0f, with_alpha(COL_BORDER, 55));
            }
            if (nr > visible) {
                float tr_x = area.x + area.w - 4.0f * s;
                float tr_y = area.y + 4.0f * s;
                float tr_h = area.h - 8.0f * s;
                fill_round_rect(app, (SDL_FRect){tr_x, tr_y, 2.5f * s, tr_h}, 1.0f * s,
                                with_alpha(COL_BORDER, 120));
                float frac = (float)visible / (float)nr;
                float th = maxf(12.0f * s, tr_h * frac);
                float tpos = max_scroll > 0 ? (float)app->details_scroll / (float)max_scroll : 0;
                fill_round_rect(app, (SDL_FRect){tr_x, tr_y + (tr_h - th) * tpos, 2.5f * s, th},
                                1.0f * s, with_alpha(COL_ACCENT, 190));
            }
        } else if (app->sidebar_tab == 2) {
            draw_history_graph(app, L);
        } else {
            draw_tracker_panel(app, L);
        }
        SDL_SetRenderClipRect(app->renderer, NULL);
    }
}

/* ==========================================================================
 * Modals, hover tooltips and toasts
 * ========================================================================== */

static SDL_Texture *picker_preview(App *app, int scenario) {
    if (scenario < 0 || scenario >= life_scenario_count()) return NULL;
    if (app->previews[scenario]) return app->previews[scenario];
    const LifeScenarioInfo *info = life_scenario_info(scenario);
    if (!info) return NULL;
    LifeWorld w = {0};
    if (!life_scenario_create(&w, scenario)) return NULL;
    SDL_Texture *tex = SDL_CreateTexture(app->renderer, SDL_PIXELFORMAT_RGBA8888,
                                         SDL_TEXTUREACCESS_STREAMING,
                                         (int)w.config.width, (int)w.config.height);
    if (tex) {
        LifePalette pal;
        life_palette_init(&pal, (LifeView)info->suggested_view, w.config.heat);
        void *px = NULL;
        int pitch = 0;
        if (SDL_LockTexture(tex, NULL, &px, &pitch)) {
            bool ok = pitch > 0 && life_view_write(&pal, &w, px, (size_t)pitch,
                                                   (size_t)pitch * w.config.height);
            SDL_UnlockTexture(tex);
            if (ok) SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);
            else { SDL_DestroyTexture(tex); tex = NULL; }
        } else { SDL_DestroyTexture(tex); tex = NULL; }
    }
    life_world_destroy(&w);
    if (tex) app->previews[scenario] = tex;
    return tex;
}

static void draw_picker(App *app, Layout *L) {
    float s = L->scale;
    fill_rect(app, 0, 0, (float)app->win_w, (float)app->win_h, rgba(4, 8, 13, 208));
    SDL_FRect p = L->picker_panel;
    panel_rect(app, p, 14.0f * s, COL_PANEL, COL_BORDER);
    float pad = 18.0f * s;
    draw_text(app, F_TITLE, COL_TEXT, p.x + pad, p.y + pad - 4.0f * s, "Elige un escenario");
    bool tabs_below = L->picker_tabs[0].y > p.y + pad + 10.0f * s;
    float desc_w = p.w - 2.0f * pad;
    if (!tabs_below) {
        desc_w = L->picker_tabs[0].x - (p.x + pad) - 12.0f * s;
        if (desc_w < 160.0f * s) desc_w = p.w - 2.0f * pad;
    }
    const char *desc = app->picker_tab == 0
        ? "Escenarios pequeños con semilla fija para observar una regla cada paso. No son organismos ni evidencia de replicación espontánea."
        : "Universos de materia dispersa sin estructuras diseñadas. Elige condiciones iniciales y crea tu propio mundo para explorar, comparar y guardar.";
    draw_wrapped(app, F_SMALL, COL_MUTED, p.x + pad, p.y + pad + 28.0f * s, desc_w,
                 15.0f * s, desc, 2, true, true, NULL);
    app->picker_hover_card = -1;
    for (int i = 0; i < L->picker_card_count; ++i) {
        int sc = L->picker_scenario[i];
        const LifeScenarioInfo *info = life_scenario_info(sc);
        if (!info) continue;
        SDL_FRect c = L->picker_cards[i];
        bool hovered = rect_contains(c, (float)app->mouse_x, (float)app->mouse_y);
        if (hovered) app->picker_hover_card = i;
        bool focused = app->focus_keyboard && app->focus_card == i;
        SDL_Color border = (hovered || focused) ? COL_ACCENT : COL_BORDER;
        SDL_Color fill = hovered ? mix_color(COL_PANEL2, COL_PANEL3, 0.55f) : COL_PANEL2;
        panel_rect(app, c, 10.0f * s, fill, border);
        if (focused) {
            SDL_FRect ring = {c.x - 2.0f * s, c.y - 2.0f * s,
                              c.w + 4.0f * s, c.h + 4.0f * s};
            outline_rect(app, ring, COL_TEXT, 2.0f * s);
        }
        float cpad = minf(10.0f * s, c.h * 0.08f);
        if (cpad < 5.0f * s) cpad = 5.0f * s;
        /* Miniature of the real initial state rendered by the actual palette. */
        float psize = minf(c.h - 2.0f * cpad, minf(132.0f * s, c.w * 0.30f));
        if (psize < 24.0f * s) psize = maxf(16.0f * s, c.h - 2.0f * cpad);
        SDL_FRect pv = {c.x + cpad, c.y + cpad, psize, psize};
        SDL_Texture *tex = picker_preview(app, sc);
        SDL_Color pbg = rgba(11, 18, 27, 255);
        fill_round_rect(app, pv, 5.0f * s, pbg);
        if (tex) {
            SDL_Rect clip = {(int)pv.x, (int)pv.y, (int)pv.w, (int)pv.h};
            SDL_SetRenderClipRect(app->renderer, &clip);
            /* Preserve the world aspect ratio inside the preview box. */
            float tw2 = 0.0f, th2 = 0.0f;
            SDL_FRect dst = pv;
            if (SDL_GetTextureSize(tex, &tw2, &th2) && tw2 > 0 && th2 > 0) {
                float ar = tw2 / th2;
                if (ar >= 1.0f) {
                    dst.h = pv.w / ar;
                    dst.y = pv.y + (pv.h - dst.h) * 0.5f;
                } else {
                    dst.w = pv.h * ar;
                    dst.x = pv.x + (pv.w - dst.w) * 0.5f;
                }
            }
            SDL_RenderTexture(app->renderer, tex, NULL, &dst);
            SDL_SetRenderClipRect(app->renderer, NULL);
        }
        outline_rect(app, pv, with_alpha(COL_BORDER, 220), 1.0f);
        char num[16];
        snprintf(num, sizeof num, "%d", i + 1);
        float nw = (float)text_width(app, F_SMALL, num) + 8.0f * s;
        SDL_FRect nb = {pv.x + 3.0f * s, pv.y + 3.0f * s, nw, 16.0f * s};
        fill_round_rect(app, nb, 4.0f * s, with_alpha(COL_ACCENT_DARK, 235));
        draw_text(app, F_SMALL, COL_ACCENT, nb.x + 4.0f * s, nb.y + 1.0f * s, num);
        float tx = pv.x + pv.w + 10.0f * s;
        float tw = c.x + c.w - cpad - tx;
        if (tw < 40.0f * s) tw = 40.0f * s;
        float y = c.y + cpad;
        int tl = 0;
        float th = text_block_height(app, F_BOLD, tw, 16.0f * s, info->name, 2, &tl);
        SDL_Rect card_clip = {(int)c.x, (int)c.y, (int)c.w, (int)c.h};
        SDL_SetRenderClipRect(app->renderer, &card_clip);
        draw_wrapped(app, F_BOLD, COL_TEXT, tx, y, tw, 16.0f * s, info->name, 2, true, true, NULL);
        y += th + 3.0f * s;
        float meta_y = c.y + c.h - cpad - 14.0f * s;
        char meta[160];
        snprintf(meta, sizeof meta, "Semilla %" PRIu64 " · Vista: %s · En pausa",
                 info->seed, scenario_view_name(info->suggested_view));
        if ((float)text_width(app, F_SMALL, meta) > tw - 48.0f * s) {
            snprintf(meta, sizeof meta, "Semilla %" PRIu64 " · %s", info->seed,
                     scenario_view_name(info->suggested_view));
        }
        draw_text(app, F_SMALL, COL_ACCENT, tx, meta_y, meta);
        const char *open = "Abrir →";
        int ow = text_width(app, F_SMALL, open);
        if (tw > (float)ow + 60.0f * s)
            draw_text(app, F_SMALL, hovered ? COL_TEXT : COL_MUTED,
                      tx + tw - (float)ow, meta_y, open);
        char obj[512];
        snprintf(obj, sizeof obj, "Objetivo: %s", info->objective);
        float line_h = 13.5f * s;
        float obj_h = text_block_height(app, F_SMALL, tw, line_h, obj, 2, NULL);
        float obj_y = meta_y - 4.0f * s - obj_h;
        float sum_avail = obj_y - 4.0f * s - y;
        int sum_lines = (int)(sum_avail / line_h);
        if (sum_lines < 1) sum_lines = 1;
        if (sum_lines > 4) sum_lines = 4;
        if (obj_y > y) {
            draw_wrapped(app, F_SMALL, COL_MUTED, tx, y, tw, line_h,
                         info->summary, sum_lines, true, true, NULL);
            draw_wrapped(app, F_SMALL, rgba(205, 218, 233, 255), tx, obj_y,
                         tw, line_h, obj, 2, true, true, NULL);
        }
        SDL_SetRenderClipRect(app->renderer, NULL);
    }
    if (app->picker_tab == 1) {
        /* Initial-condition lab for the experimental universe. */
        SDL_FRect lp = L->lab_panel;
        float lpad = 14.0f * s;
        panel_rect(app, lp, 9.0f * s, rgba(17, 26, 38, 255), COL_BORDER);
        draw_text(app, F_BOLD, COL_TEXT, lp.x + lpad, lp.y + lpad - 3.0f * s,
                  "Condiciones iniciales de un universo nuevo");
        float note_y = L->lab_targeted.y + L->lab_targeted.h + 8.0f * s;
        const char *note =
            "Mundo 64×64, borde periódico, 25‰ de mutación y semilla fija. Química extendida: D trivalente y carga útil; química estructural: incorporación, liberación y transmutación en sitios enlazados. Las extensiones son mecanismos diseñados y opcionales; con Entorno esp. el reservorio suministra carga solo a la izquierda y un sumidero retira calor contabilizado a la derecha; Suministro dirigido muestrea dentro de la zona y contabiliza intentos/rechazos. La copia estructural se mantiene separada como mecanismo programado.";
        if (note_y < lp.y + lp.h - 4.0f * s)
            draw_wrapped(app, F_SMALL, COL_MUTED, lp.x + lpad, note_y,
                         lp.w - 2.0f * lpad, 12.5f * s, note, 4, true, true, NULL);
        /* Guide to use the experimental universe, filling the remaining panel space. */
        float pbottom = p.y + p.h - pad - (app->picker_can_close ? 34.0f * s : 18.0f * s);
        float ty = lp.y + lp.h + 10.0f * s;
        if (pbottom - ty > 54.0f * s) {
            SDL_FRect tips = {lp.x, ty, lp.w, pbottom - ty};
            panel_rect(app, tips, 9.0f * s, rgba(17, 26, 38, 255), COL_BORDER);
            float tpad = 14.0f * s;
            draw_text(app, F_BOLD, COL_TEXT, tips.x + tpad, tips.y + tpad - 3.0f * s,
                      "Cómo explorar y comparar");
            static const char *lines[] = {
                "1. Compara: usa la misma semilla y condiciones para contrastar química base y extendida.",
                "2. Inspecciona: haz clic en un sitio o grupo para ver composición, carga útil, enlaces y avisos.",
                "3. Serie: la tercera pestaña dibuja poblaciones, organización y energía; M alterna escala absoluta y normalizada.",
                "4. Repite y guarda: F5 escribe world.life; la CLI admite --csv, --check y experimentos reproducibles."
            };
            float ly2 = tips.y + tpad + 20.0f * s;
            float lh2 = 14.0f * s;
            float colw = tips.w - 2.0f * tpad;
            for (size_t i = 0; i < sizeof lines / sizeof *lines; ++i) {
                if (ly2 + lh2 > tips.y + tips.h - 4.0f * s) break;
                draw_wrapped(app, F_SMALL, i == 0 ? COL_MUTED : rgba(190, 205, 222, 255),
                             tips.x + tpad, ly2, colw, lh2,
                             lines[i], 1, true, true, NULL);
                ly2 += lh2 + 2.0f * s;
            }
            /* Quick visual keys for the extended chemistry, bottom aligned. */
            float keyy = tips.y + tips.h - 24.0f * s;
            if (keyy > ly2 + 6.0f * s) {
                fill_rect(app, tips.x + tpad, keyy - 12.0f * s, colw, 1.0f,
                          with_alpha(COL_BORDER, 110));
                float lx2 = tips.x + tpad;
                float lim = tips.x + tips.w - tpad - 190.0f * s;
                legend_shape(app, &lx2, keyy, LIFE_A, "A", s, lim);
                legend_shape(app, &lx2, keyy, LIFE_B, "B", s, lim);
                legend_shape(app, &lx2, keyy, LIFE_C, "C", s, lim);
                legend_shape(app, &lx2, keyy, LIFE_D, "D trivalente", s, lim);
                legend_shape(app, &lx2, keyy, LIFE_R, "R (control)", s, lim);
                if (lx2 + 150.0f * s < tips.x + tips.w - tpad) {
                    draw_text(app, F_SMALL, COL_MUTED, lx2 + 2.0f * s, keyy - 7.0f * s, "Carga útil 0");
                    float bx = lx2 + 78.0f * s, bw = 52.0f * s;
                    for (int k = 0; k < 16; ++k) {
                        double f = sqrt((double)k / (double)LIFE_CHARGE_MAX);
                        SDL_Color c = rgba((unsigned)(12 + 208 * f),
                                           (unsigned)(35 + 210 * f),
                                           (unsigned)(50 + 205 * f), 255);
                        fill_rect(app, bx + bw * (float)k / 16.0f, keyy - 6.0f * s,
                                  bw / 16.0f + 0.5f, 11.0f * s, c);
                    }
                    draw_text(app, F_SMALL, COL_MUTED, bx + bw + 4.0f * s, keyy - 7.0f * s, "15");
                }
            }
        }
        SDL_FRect sd = L->lab_seed_display;
        panel_rect(app, sd, 6.0f * s, COL_PANEL, COL_BORDER);
        char seedtxt[64];
        snprintf(seedtxt, sizeof seedtxt, "Semilla: %" PRIu64, lab_seed_value(app->lab_seed_offset));
        int sw = 0, sh = 0;
        text_measure(app, F_BOLD, seedtxt, &sw, &sh);
        draw_text(app, F_BOLD, COL_TEXT, sd.x + (sd.w - (float)sw) * 0.5f,
                  sd.y + (sd.h - (float)sh) * 0.5f, seedtxt);
        const char *labfoot = "Elige una tarjeta o crea un mundo propio; puedes reiniciarlo con la misma semilla.";
        draw_wrapped(app, F_SMALL, COL_DIM, p.x + pad,
                     p.y + p.h - pad - 14.0f * s,
                     p.w - 2.0f * pad - 80.0f * s, 14.0f * s, labfoot, 1, true, true, NULL);
    }
    if (app->picker_can_close) {
        const char *foot = app->picker_tab == 0
            ? "Cada escenario parte de una semilla fija y puede avanzarse paso a paso. Tab y Enter abren una tarjeta."
            : "Los universos experimentales parten de materia dispersa y no contienen estructuras preparadas.";
        float cw = L->picker_close.w;
        draw_wrapped(app, F_SMALL, COL_DIM, p.x + pad,
                     p.y + p.h - pad - 20.0f * s,
                     p.w - 2.0f * pad - cw - 12.0f * s, 14.0f * s, foot, 1, true, true, NULL);
    } else if (app->picker_tab == 0) {
        const char *foot = "Cada escenario parte de una semilla fija y puede avanzarse paso a paso o reiniciarse exactamente. Tab y Enter también permiten abrir una tarjeta.";
        draw_wrapped(app, F_SMALL, COL_DIM, p.x + pad, p.y + p.h - pad - 14.0f * s,
                     p.w - 2.0f * pad, 14.0f * s, foot, 1, true, true, NULL);
    }
}

static void help_section(App *app, const char *title, const char *body,
                         float x, float *y, float w, float bottom) {
    float s = (float)app->scale;
    if (*y + 18.0f * s > bottom) return;
    draw_text(app, F_BOLD, COL_ACCENT, x, *y, title);
    *y += 19.0f * s;
    int lines = 0;
    float h = text_block_height(app, F_SMALL, w, 14.5f * s, body, 24, &lines);
    if (*y + h > bottom) {
        int fit = (int)((bottom - *y) / (14.5f * s));
        if (fit < 1) fit = 1;
        draw_wrapped(app, F_SMALL, COL_TEXT, x, *y, w, 14.5f * s, body, fit, true, true, NULL);
        *y = bottom;
        return;
    }
    draw_wrapped(app, F_SMALL, COL_TEXT, x, *y, w, 14.5f * s, body, 24, true, true, NULL);
    *y += h + 7.0f * s;
}
static void draw_help(App *app, Layout *L) {
    float s = L->scale;
    fill_rect(app, 0, 0, (float)app->win_w, (float)app->win_h, rgba(4, 8, 13, 208));
    SDL_FRect p = L->help_panel;
    panel_rect(app, p, 14.0f * s, COL_PANEL, COL_BORDER);
    float pad = 18.0f * s;
    draw_text(app, F_TITLE, COL_TEXT, p.x + pad, p.y + pad - 4.0f * s, "Ayuda y guía rápida");
    float top = p.y + pad + 36.0f * s;
    float bottom = p.y + p.h - pad - 16.0f * s;
    float inner_w = p.w - 2.0f * pad;
    float gap = 24.0f * s;
    float col_w = (inner_w - gap) * 0.5f;
    SDL_Rect clip = {(int)p.x, (int)p.y, (int)p.w, (int)p.h};
    SDL_SetRenderClipRect(app->renderer, &clip);
    if (col_w >= 190.0f * s) {
        float y1 = top, y2 = top;
        float x1 = p.x + pad, x2 = p.x + pad + col_w + gap;
        help_section(app, "Qué representa el mundo",
            "Cuadrícula 2D de materia y energía abstractas. Cada sitio guarda como máximo un componente (A, B, C, D o R), una cantidad entera de calor, una carga útil local (0–15) y enlaces ortogonales. Las unidades son ficticias: no es un modelo físico calibrado.",
            x1, &y1, col_w, bottom);
        help_section(app, "Lenguaje visual",
            "Vacío: fondo oscuro.\nA: círculo azul · B: cuadrado ámbar.\nC: rombo verde · R: anillo hexagonal magenta.\nD: triángulo violeta (trivalente, química extendida).\nEnlaces: líneas entre centros. En Estructuras, el color de cada grupo conectado distingue agrupaciones. Las formas y letras permiten reconocer componentes sin depender solo del color.",
            x1, &y1, col_w, bottom);
        help_section(app, "Vistas (teclas 1–5)",
            "1 Materia: componentes y enlaces.\n2 Calor: mapa térmico y escala de unidades.\n3 Energía: calor + energía interna + enlaces (E/S) + carga.\n4 Estructuras: enlaces y grupos conectados.\n5 Carga: depósito local de energía aprovechable (0–15); no se difunde y se degrada a calor.",
            x1, &y1, col_w, bottom);
        help_section(app, "Límites del modelo",
            "Los grupos enlazados son agrupaciones de componentes: no son organismos vivos ni demuestran replicación espontánea. R y la copia con herencia solo existen en el control programado del escenario Copia. La química extendida (--extended) y las fases colectiva, de copia estructural, de reorganización, de compartimentos y de energía externa son mecanismos diseñados y opcionales. Con compartimentos, los sitios enlazados bloquean la difusión en sus aristas que no son enlace (paredes térmicas). Con energía externa, un reservorio transfiere carga útil (nunca calor) y su contabilidad se conserva junto con el mundo; con entorno espacial el suministro se restringe a una zona (amarillo) y un sumidero retira calor contabilizado como salida (turquesa); el suministro dirigido muestrea dentro de la zona y registra intentos y rechazos. La química estructural permite incorporar, liberar y transmutar composición en sitios enlazados conservando masa, átomos, energía y valencia. En Estructuras, las regiones interiores delimitadas se tiñen y contornean en violeta y las regiones que atraviesan el espacio periódico se distinguen en Detalles. La difusión usa enteros y puede congelar gradientes pequeños. La conservación es contable, no equilibrio termodinámico.",
            x1, &y1, col_w, bottom);
        help_section(app, "Controles",
            "Espacio: pausar o continuar.\n→ (derecha): avanzar un paso en pausa.\n1–5: cambiar de vista.\nM: alternar escala absoluta/normalizada de las gráficas.\nT: abrir la pestaña Estructura.\nG: seguir el grupo enlazado seleccionado.\n+ / −: cambiar velocidad.\nRueda: acercar o alejar centrado en el cursor.\nArrastrar en el mapa (cualquier botón): desplazar.\nClic: seleccionar sitio · F: encuadrar.\nF5: guardar world.life · F1: esta ayuda.\nTab / Shift+Tab: recorrer controles.\nEnter o Espacio: activar el control enfocado.\nEsc: cerrar diálogo, soltar foco o salir.",
            x2, &y2, col_w, bottom);
        help_section(app, "Selección e inspector",
            "El clic selecciona una posición fija del mundo, no una entidad móvil. El inspector muestra tipo, masa, composición, calor, energía interna, carga, química útil, enlaces y linaje cuando corresponde. Si el componente se mueve, cambia o desaparece, aparece un aviso. En un sitio enlazado puedes seleccionar todo su grupo conectado: verás composición, energía, topología, ramas y ciclos. La pestaña Estructura (tecla T o G para seguir el grupo) muestra gráficas individuales de tamaño, composición y energía, el historial observado de divisiones, fusiones, crecimiento y pérdida, y marca divisiones (rosa) y fusiones (naranja) sobre el mapa. El seguimiento es instrumentación de solo lectura: atribuye identidad observacional por solapamiento de sitios persistentes (o firma única tras un desplazamiento) y no concede ventajas ni cambia el mundo, el hash ni el guardado; la identidad del grupo del inspector solo se declara estable mientras persiste exactamente el mismo conjunto de sitios y los cambios internos se cuentan aparte.",
            x2, &y2, col_w, bottom);
        help_section(app, "Sucesos e historial",
            "Cada operación aceptada por el motor (desplazamiento, reacción, enlace, nacimiento, difusión, intercambio) se registra en el historial reciente con tiempo, posición y balance. El mapa la resalta brevemente. Haz clic en una fila del historial para pausar y fijar el suceso en el mapa. Los efectos no inventan interacciones.",
            x2, &y2, col_w, bottom);
        help_section(app, "Escenarios y series",
            "El selector separa el Aprendizaje guiado (escenarios pequeños con semilla fija) del Universo experimental (materia dispersa 64×64, sin estructuras preparadas). En la pestaña experimental puedes ajustar densidad, calor, semilla, química, reservorio, mecanismos activos y entorno espacial antes de crear un mundo; la copia estructural se activa aparte como mecanismo programado. La pestaña Serie dibuja poblaciones, organización y energía en escala normalizada por serie o absoluta compartida (tecla M o botón); la pestaña Detalles muestra el balance energético, el reservorio externo cuando existe y los contadores científicos, independientes del historial visual.",
            x2, &y2, col_w, bottom);
    } else {
        float y1 = top;
        help_section(app, "Controles",
            "Espacio: pausar o continuar · →: avanzar un paso · 1–5: vistas · +/-: velocidad · Rueda: zoom · Arrastrar: desplazar · Clic: seleccionar · F: encuadrar · F5: guardar · F1: ayuda · Tab: recorrer controles · Enter/Espacio: activar · Esc: cerrar o soltar foco.",
            p.x + pad, &y1, inner_w, bottom);
        help_section(app, "Modelo y límites",
            "Materia y energía abstractas. A círculo azul, B cuadrado ámbar, C rombo verde, D triángulo violeta (química extendida), R anillo magenta. Los grupos enlazados no son organismos; R solo existe en el control programado. El selector separa aprendizaje guiado y universo experimental. La selección sigue una posición fija y avisa si el componente cambia o se mueve.",
            p.x + pad, &y1, inner_w, bottom);
    }
    draw_wrapped(app, F_SMALL, COL_DIM, p.x + pad, p.y + p.h - pad - 11.0f * s,
                 inner_w, 13.0f * s,
                 "Las flechas y destellos del mapa corresponden a sucesos aceptados por el motor. Pulsa F1 o Esc para cerrar.",
                 1, true, true, NULL);
    SDL_SetRenderClipRect(app->renderer, NULL);
}
static void draw_world_hover_tooltip(App *app, Layout *L) {
    if (!app->hover_valid || app->dragging || app->show_picker || app->show_help) return;
    if (app->hover_index >= app->world->count) return;
    if (app->guide_open && rect_contains(L->guide_card, (float)app->mouse_x, (float)app->mouse_y)) return;
    const LifeWorld *w = app->world;
    LifeSite s = w->sites[app->hover_index];
    uint32_t x, y;
    site_xy(w, (uint32_t)app->hover_index, &x, &y);
    char l1[128], l2[160];
    snprintf(l1, sizeof l1, "(%u, %u) · %s", x, y, type_name(s.type));
    const char *brief = "Sitio vacío";
    switch (s.type) {
    case LIFE_A: brief = "Libre: se mueve y reacciona con B"; break;
    case LIFE_B: brief = "Libre: se mueve y reacciona con A"; break;
    case LIFE_C: brief = "Producto de A + B; reacciona con calor para volver a A + B"; break;
    case LIFE_R: brief = "Replicante de control (copia programada)"; break;
    case LIFE_D: brief = "Isómero trivalente (A + B junto a un enlace): hasta 3 enlaces; se relaja a C con carga"; break;
    default: break;
    }
    if (s.charge) {
        if (s.bonds) snprintf(l2, sizeof l2, "%s · enlazado · carga %u", brief, s.charge);
        else snprintf(l2, sizeof l2, "%s · carga %u", brief, s.charge);
    } else if (s.bonds) snprintf(l2, sizeof l2, "%s · enlazado", brief);
    else snprintf(l2, sizeof l2, "%s", brief);
    if (w->region_class && app->hover_index < w->count) {
        const char *rc = w->region_class[app->hover_index] == LIFE_REGION_INTERIOR ? "interior" :
                         w->region_class[app->hover_index] == LIFE_REGION_WALL ? "pared" : "exterior";
        size_t used = strlen(l2);
        snprintf(l2 + used, sizeof l2 - used, " · región %s", rc);
    }
    float sc = (float)app->scale;
    float pad = 8.0f * sc;
    float max_w = 260.0f * sc;
    int w1 = text_width(app, F_SMALL, l1), w2 = text_width(app, F_SMALL, l2);
    if ((float)w2 > max_w) w2 = (int)max_w;
    float bw = (float)(w1 > w2 ? w1 : w2) + 2.0f * pad;
    if (bw > max_w + 2.0f * pad) bw = max_w + 2.0f * pad;
    float bh = 2.0f * 15.0f * sc + 2.0f * pad;
    float tx = (float)app->mouse_x + 16.0f * sc;
    float ty = (float)app->mouse_y + 18.0f * sc;
    tx = clampf(tx, L->map.x + 4.0f * sc, L->map.x + L->map.w - bw - 4.0f * sc);
    if (ty + bh > L->map.y + L->map.h - 4.0f * sc)
        ty = (float)app->mouse_y - bh - 10.0f * sc;
    ty = clampf(ty, L->map.y + 4.0f * sc, L->map.y + L->map.h - bh - 4.0f * sc);
    SDL_FRect r = {tx, ty, bw, bh};
    panel_rect(app, r, 6.0f * sc, rgba(9, 15, 23, 242), COL_BORDER);
    draw_wrapped(app, F_SMALL, COL_TEXT, tx + pad, ty + pad, bw - 2.0f * pad,
                 15.0f * sc, l1, 1, true, true, NULL);
    draw_wrapped(app, F_SMALL, COL_MUTED, tx + pad, ty + pad + 15.0f * sc,
                 bw - 2.0f * pad, 14.0f * sc, l2, 1, true, true, NULL);
}
static void draw_tooltip(App *app, double now) {
    if (!app->hot_button || !app->hot_tip || now - app->hot_since < 0.35) return;
    float s = (float)app->scale;
    SDL_FRect br = app->hot_rect;
    int tw = 0, th = 0;
    const char *title = app->hot_label ? app->hot_label : "";
    text_measure(app, F_BOLD, title, &tw, &th);
    float pad = 9.0f * s;
    float max_w = 300.0f * s;
    int tip_lines = 0;
    float tip_h = text_block_height(app, F_SMALL, max_w, 14.5f * s, app->hot_tip, 3, &tip_lines);
    float key_h = app->hot_key && *app->hot_key ? 17.0f * s : 0;
    float key_w = app->hot_key && *app->hot_key ? (float)text_width(app, F_SMALL, app->hot_key) + 10.0f * s : 0;
    float body_w = 0;
    if (app->hot_tip) {
        /* Compute the natural width up to max_w using the first lines. */
        body_w = minf((float)text_width(app, F_SMALL, app->hot_tip), max_w);
    }
    if (key_w > body_w) body_w = key_w;
    if ((float)tw > body_w) body_w = (float)tw;
    float bw = body_w + 2.0f * pad;
    if (bw < 90.0f * s) bw = 90.0f * s;
    float bh = (float)th + tip_h + key_h + 2.0f * pad + 3.0f * s;
    float x = clampf(br.x, 6.0f * s, (float)app->win_w - bw - 6.0f * s);
    float y = br.y + br.h + 7.0f * s;
    if (y + bh > (float)app->win_h - 6.0f * s) y = br.y - bh - 7.0f * s;
    if (y < 4.0f * s) y = 4.0f * s;
    SDL_FRect r = {x, y, bw, bh};
    panel_rect(app, r, 7.0f * s, rgba(10, 16, 24, 248), COL_BORDER);
    float cy = y + pad;
    draw_text(app, F_BOLD, COL_TEXT, x + pad, cy, title);
    cy += (float)th + 2.0f * s;
    if (app->hot_tip) {
        draw_wrapped(app, F_SMALL, COL_MUTED, x + pad, cy, max_w, 14.5f * s,
                     app->hot_tip, 3, true, true, NULL);
        cy += tip_h + 2.0f * s;
    }
    if (app->hot_key && *app->hot_key) {
        int kw = text_width(app, F_SMALL, app->hot_key), kh = 0;
        text_measure(app, F_SMALL, app->hot_key, NULL, &kh);
        SDL_FRect kr = {x + pad, cy, (float)kw + 10.0f * s, 17.0f * s};
        panel_rect(app, kr, 4.0f * s, COL_PANEL2, COL_BORDER);
        draw_text(app, F_SMALL, COL_ACCENT, x + pad + 5.0f * s,
                  cy + (17.0f * s - (float)kh) * 0.5f, app->hot_key);
    }
}
static void draw_toast(App *app, Layout *L, double now) {
    if (now >= app->toast_until || !app->toast[0]) return;
    float s = L->scale;
    int tw = text_width(app, F_BODY, app->toast), th = 0;
    text_measure(app, F_BODY, app->toast, NULL, &th);
    float pad = 11.0f * s;
    float bw = (float)tw + 2.0f * pad;
    float bh = (float)th + 2.0f * 8.0f * s;
    float x = L->map.x + L->map.w - bw - 12.0f * s;
    float y = L->map.y + L->map.h - bh - 12.0f * s;
    if (x < L->map.x + 6.0f * s) x = L->map.x + 6.0f * s;
    SDL_FRect r = {x, y, bw, bh};
    panel_rect(app, r, 8.0f * s, rgba(12, 22, 32, 245), with_alpha(COL_ACCENT, 190));
    draw_text(app, F_BODY, COL_TEXT, x + pad, y + 8.0f * s, app->toast);
}

/* ==========================================================================
 * Input handling, hover and main loop
 * ========================================================================== */

static bool is_picker_button_id(int id) {
    switch (id) {
    case BTN_PICKER_CLOSE: case BTN_PICKER_GUIDED: case BTN_PICKER_LAB:
    case BTN_LAB_DENSITY: case BTN_LAB_HEAT: case BTN_LAB_CHEM:
    case BTN_LAB_SEED_MINUS: case BTN_LAB_SEED_PLUS: case BTN_LAB_CREATE:
    case BTN_LAB_SUPPLY: case BTN_LAB_COLLECTIVE: case BTN_LAB_REORG:
    case BTN_LAB_COMPART: case BTN_LAB_SPATIAL: case BTN_LAB_COPY:
    case BTN_LAB_STRUCTCHEM: case BTN_LAB_TARGETED:
        return true;
    default:
        return false;
    }
}
static const UiButton *hit_button_filtered(const Layout *L, float x, float y, int mode) {
    for (int i = L->nbuttons - 1; i >= 0; --i) {
        const UiButton *b = &L->buttons[i];
        bool picker_btn = is_picker_button_id(b->id);
        bool help_btn = b->id == BTN_HELP_CLOSE;
        if (mode == 0 && (picker_btn || help_btn)) continue;
        if (mode == 1 && !picker_btn) continue;
        if (mode == 2 && !help_btn) continue;
        if (rect_contains(b->r, x, y)) return b;
    }
    return NULL;
}
static void apply_cursor(App *app, int kind) {
    if (kind == app->cursor_kind) return;
    SDL_Cursor *c = NULL;
    if (kind == 1) c = app->cursor_pointer;
    else if (kind == 2) c = app->cursor_cross;
    else if (kind == 3) c = app->cursor_move;
    else c = app->cursor_default;
    if (c) SDL_SetCursor(c);
    app->cursor_kind = kind;
}
static void update_hover(App *app, Layout *L, double now) {
    float mx = (float)app->mouse_x, my = (float)app->mouse_y;
    int mode = app->show_picker ? 1 : app->show_help ? 2 : 0;
    const UiButton *hit = hit_button_filtered(L, mx, my, mode);
    const UiButton *prev = NULL;
    int prev_id = app->hot_button;
    SDL_FRect prev_rect = app->hot_rect;
    if (hit) {
        int hot = hit->id;
        bool changed = hot != prev_id ||
            fabsf(hit->r.x - prev_rect.x) > 0.5f || fabsf(hit->r.y - prev_rect.y) > 0.5f ||
            fabsf(hit->r.w - prev_rect.w) > 0.5f || fabsf(hit->r.h - prev_rect.h) > 0.5f;
        if (changed) app->hot_since = now;
        app->hot_button = hot;
        app->hot_label = hit->label;
        app->hot_tip = hit->tip;
        app->hot_key = hit->key;
        app->hot_rect = hit->r;
        (void)prev;
    } else {
        app->hot_button = 0;
        app->hot_label = NULL; app->hot_tip = NULL; app->hot_key = NULL;
    }
    app->hover_valid = false;
    app->mouse_in_map = false;
    app->mouse_in_panel = false;
    bool card_hover = false;
    if (!mode) {
        bool over_guide = app->guide_open && app->origin_scenario >= 0 &&
                          rect_contains(L->guide_card, mx, my);
        if (rect_contains(L->map, mx, my) && !over_guide) {
            app->mouse_in_map = true;
            size_t idx = 0;
            if (life_camera_hit(&app->cam, app->world->config.width,
                                app->world->config.height, mx, my, &idx)) {
                app->hover_valid = true;
                app->hover_index = idx;
            }
        }
        if (app->panel_open && rect_contains(L->panel, mx, my)) app->mouse_in_panel = true;
    } else if (mode == 1) {
        for (int i = 0; i < L->picker_card_count; ++i)
            if (rect_contains(L->picker_cards[i], mx, my)) { card_hover = true; break; }
    }
    int cursor = 0;
    if (app->dragging) cursor = 3;
    else if (hit || card_hover) cursor = 1;
    else if (!mode && app->mouse_in_map) cursor = 2;
    apply_cursor(app, cursor);
}
static void click_event_row(App *app, Layout *L, float x, float y, bool *clock_reset) {
    if (!app->panel_open || app->sidebar_tab != 0) return;
    if (!rect_contains(L->events_area, x, y)) return;
    float s = L->scale;
    float row_h = 46.0f * s;
    int i = (int)((y - L->events_area.y) / row_h);
    if (i < 0) return;
    refresh_recent(app);
    int visible = (int)(L->events_area.h / row_h);
    if (visible < 1) visible = 1;
    int max_scroll = app->recent_count > visible ? app->recent_count - visible : 0;
    if (app->event_scroll > max_scroll) app->event_scroll = max_scroll;
    if (app->event_scroll < 0) app->event_scroll = 0;
    if (i >= visible) return;
    int idx = app->recent_count - 1 - app->event_scroll - i;
    if (idx < 0 || idx >= app->recent_count) return;
    LifeEvent ev = app->recent[idx];
    if (app->has_focus_event && app->focus_event.seq == ev.seq) {
        app->has_focus_event = false;
    } else {
        app->focus_event = ev;
        app->has_focus_event = true;
    }
    app->paused = true;
    app->accumulator = 0;
    if (clock_reset) *clock_reset = true;
}
static void activate_button(App *app, int id, double now, bool *clock_reset) {
    (void)now;
    switch (id) {
    case BTN_PLAY:
        app->paused = !app->paused;
        app->accumulator = 0;
        *clock_reset = true;
        break;
    case BTN_STEP:
        if (app->paused) step_single(app);
        break;
    case BTN_RESTART:
        if (!restart_world(app)) toast(app, "No se pudo reiniciar el estado inicial");
        app->accumulator = 0;
        *clock_reset = true;
        break;
    case BTN_SLOW:
        if (app->speed > 0) app->speed--;
        break;
    case BTN_FAST:
        if (app->speed < 6) app->speed++;
        break;
    case BTN_SCENARIOS:
        app->show_picker = true;
        app->picker_can_close = true;
        app->show_help = false;
        app->paused = true;
        app->accumulator = 0;
        app->focus_keyboard = false;
        app->focus_id = 0;
        app->focus_card = -1;
        *clock_reset = true;
        break;
    case BTN_HELP:
        app->show_help = true;
        app->show_picker = false;
        app->paused = true;
        app->accumulator = 0;
        app->focus_keyboard = false;
        app->focus_id = 0;
        app->focus_card = -1;
        *clock_reset = true;
        break;
    case BTN_PANEL:
        app->panel_open = !app->panel_open;
        break;
    case BTN_SAVE:
        if (life_save(app->world, "world.life")) toast(app, "Guardado en world.life");
        else toast(app, "No se pudo guardar world.life");
        break;
    case BTN_VIEW0: case BTN_VIEW1: case BTN_VIEW2: case BTN_VIEW3: case BTN_VIEW4:
        set_view(app, (LifeView)(id - BTN_VIEW0));
        break;
    case BTN_TAB_ACT:
        app->sidebar_tab = 0;
        app->event_scroll = 0;
        break;
    case BTN_TAB_DET:
        app->sidebar_tab = 1;
        app->details_scroll = 0;
        break;
    case BTN_TAB_GRAPH:
        app->sidebar_tab = 2;
        history_record(app);
        break;
    case BTN_TAB_TRACK:
        app->sidebar_tab = 3;
        app->track_log_scroll = 0;
        break;
    case BTN_PICKER_GUIDED:
        app->picker_tab = 0;
        app->focus_keyboard = false;
        app->focus_card = -1;
        app->focus_id = 0;
        break;
    case BTN_PICKER_LAB:
        app->picker_tab = 1;
        app->focus_keyboard = false;
        app->focus_card = -1;
        app->focus_id = 0;
        break;
    case BTN_LAB_DENSITY:
        app->lab_density = (app->lab_density + 1) % 3;
        break;
    case BTN_LAB_HEAT:
        app->lab_heat = (app->lab_heat + 1) % 3;
        break;
    case BTN_LAB_CHEM:
        app->lab_extended = !app->lab_extended;
        break;
    case BTN_LAB_SEED_MINUS:
        if (app->lab_seed_offset > 0) --app->lab_seed_offset;
        break;
    case BTN_LAB_SEED_PLUS:
        if (app->lab_seed_offset < 9999) ++app->lab_seed_offset;
        break;
    case BTN_LAB_CREATE:
        if (!create_lab_world(app)) toast(app, "No se pudo crear el universo experimental");
        break;
    case BTN_LAB_SUPPLY:
        app->lab_supply = (app->lab_supply + 1) % 4;
        if (app->lab_supply > 0 || app->lab_spatial) app->lab_extended = true;
        break;
    case BTN_LAB_COLLECTIVE:
        app->lab_collective = !app->lab_collective;
        break;
    case BTN_LAB_REORG:
        app->lab_reorg = !app->lab_reorg;
        break;
    case BTN_LAB_COMPART:
        app->lab_compartments = !app->lab_compartments;
        break;
    case BTN_LAB_SPATIAL:
        app->lab_spatial = !app->lab_spatial;
        if (app->lab_spatial) {
            app->lab_extended = true;
            if (app->lab_supply == 0) app->lab_supply = 1;
        }
        break;
    case BTN_LAB_COPY:
        app->lab_copy = !app->lab_copy;
        break;
    case BTN_LAB_STRUCTCHEM:
        app->lab_structchem = !app->lab_structchem;
        if (app->lab_structchem) app->lab_extended = true;
        break;
    case BTN_LAB_TARGETED:
        app->lab_targeted = !app->lab_targeted;
        if (app->lab_targeted) {
            app->lab_extended = true;
            app->lab_spatial = true;
            if (app->lab_supply == 0) app->lab_supply = 1;
        }
        break;
    case BTN_GROUP_SELECT:
        enter_group_selection(app);
        break;
    case BTN_GRAPH_MODE:
        app->graph_absolute = !app->graph_absolute;
        break;
    case BTN_GROUP_CLEAR:
        app->group_mode = false;
        app->sel_group_valid = false;
        app->group_ident_valid = false;
        app->group_ident_stable = false;
        life_tracker_free(&app->tracker);
        life_tracker_init(&app->tracker);
        app->tracker_ready = false;
        app->track_mark_count = 0;
        app->sel_prev_type = app->world->sites[app->sel_index].type;
        app->sel_prev_heat = app->world->sites[app->sel_index].heat;
        app->sel_prev_valid = true;
        set_notice(app, "");
        break;
    case BTN_PICKER_CLOSE:
        if (app->picker_can_close) app->show_picker = false;
        app->focus_keyboard = false;
        app->focus_card = -1;
        break;
    case BTN_HELP_CLOSE:
        app->show_help = false;
        app->focus_keyboard = false;
        app->focus_id = 0;
        break;
    case BTN_GUIDE_HIDE:
        app->guide_open = false;
        break;
    case BTN_GUIDE_SHOW:
        app->guide_open = true;
        break;
    default:
        break;
    }
}
static void pan_camera(App *app, double dx, double dy) {
    life_camera_pan_pixels(&app->cam, dx, dy);
    life_camera_clamp(&app->cam, app->world->config.width, app->world->config.height,
                      &app->cam.center_x, &app->cam.center_y);
}
static void focus_cycle_buttons(App *app, const Layout *L, int delta) {
    int ids[UI_MAX_BUTTONS];
    float xs[UI_MAX_BUTTONS], ys[UI_MAX_BUTTONS];
    int n = 0;
    for (int i = 0; i < L->nbuttons; ++i) {
        const UiButton *b = &L->buttons[i];
        if (b->disabled) continue;
        bool duplicate = false;
        for (int j = 0; j < n; ++j) if (ids[j] == b->id) { duplicate = true; break; }
        if (duplicate) continue;
        ids[n] = b->id; xs[n] = b->r.x; ys[n] = b->r.y; ++n;
    }
    for (int i = 1; i < n; ++i) {
        int id = ids[i];
        float x = xs[i], y = ys[i];
        int j = i - 1;
        while (j >= 0 && (ys[j] > y + 0.5f || (fabsf(ys[j] - y) <= 0.5f && xs[j] > x))) {
            ids[j + 1] = ids[j]; xs[j + 1] = xs[j]; ys[j + 1] = ys[j];
            --j;
        }
        ids[j + 1] = id; xs[j + 1] = x; ys[j + 1] = y;
    }
    if (n == 0) {
        app->focus_keyboard = false;
        app->focus_id = 0;
        return;
    }
    int current = -1;
    if (app->focus_keyboard) {
        for (int i = 0; i < n; ++i) if (ids[i] == app->focus_id) { current = i; break; }
    }
    int next;
    if (current < 0) next = delta > 0 ? 0 : n - 1;
    else next = (current + (delta > 0 ? 1 : -1) + n) % n;
    app->focus_keyboard = true;
    app->focus_id = ids[next];
    app->focus_card = -1;
}
static void focus_picker_buttons(App *app, const Layout *L, int delta) {
    int ids[UI_MAX_BUTTONS];
    float xs[UI_MAX_BUTTONS], ys[UI_MAX_BUTTONS];
    int n = 0;
    for (int i = 0; i < L->nbuttons; ++i) {
        const UiButton *b = &L->buttons[i];
        if (!is_picker_button_id(b->id) || b->disabled || b->r.w <= 0) continue;
        bool duplicate = false;
        for (int j = 0; j < n; ++j) if (ids[j] == b->id) { duplicate = true; break; }
        if (duplicate) continue;
        ids[n] = b->id; xs[n] = b->r.x; ys[n] = b->r.y; ++n;
    }
    for (int i = 1; i < n; ++i) {
        int id = ids[i]; float x = xs[i], y = ys[i]; int j = i - 1;
        while (j >= 0 && (ys[j] > y + 0.5f || (fabsf(ys[j] - y) <= 0.5f && xs[j] > x))) {
            ids[j + 1] = ids[j]; xs[j + 1] = xs[j]; ys[j + 1] = ys[j]; --j;
        }
        ids[j + 1] = id; xs[j + 1] = x; ys[j + 1] = y;
    }
    if (n == 0) { app->focus_keyboard = false; app->focus_id = 0; return; }
    int current = -1;
    if (app->focus_keyboard) {
        for (int i = 0; i < n; ++i) if (ids[i] == app->focus_id) { current = i; break; }
    }
    int next;
    if (current < 0) next = delta > 0 ? 0 : n - 1;
    else next = (current + (delta > 0 ? 1 : -1) + n) % n;
    app->focus_keyboard = true;
    app->focus_id = ids[next];
    app->focus_card = -1;
}
static void process_event(App *app, Layout *L, SDL_Event *e, double now,
                          bool *clock_reset, bool *running) {
    float s = L->scale;
    if (e->type == SDL_EVENT_QUIT || e->type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
        *running = false;
        return;
    }
    if (e->type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        app->dragging = false;
        app->drag_candidate = false;
        return;
    }
    if (e->type == SDL_EVENT_KEY_DOWN && !e->key.repeat) {
        SDL_Keycode key = e->key.key;
        bool shift = (e->key.mod & SDL_KMOD_SHIFT) != 0;
        if (key == SDLK_TAB) {
            if (app->show_picker) {
                if (app->picker_tab == 0) {
                    int count = L->picker_card_count;
                    if (count > 0) {
                        int cur = app->focus_keyboard ? app->focus_card : -1;
                        if (shift) cur = cur <= 0 ? count - 1 : cur - 1;
                        else cur = cur < 0 || cur + 1 >= count ? 0 : cur + 1;
                        app->focus_keyboard = true;
                        app->focus_card = cur;
                        app->focus_id = 0;
                    }
                } else {
                    focus_picker_buttons(app, L, shift ? -1 : 1);
                }
            } else if (app->show_help) {
                app->focus_keyboard = true;
                app->focus_id = BTN_HELP_CLOSE;
                app->focus_card = -1;
            } else {
                focus_cycle_buttons(app, L, shift ? -1 : 1);
            }
            return;
        }
        if (app->show_picker) {
            if (key == SDLK_ESCAPE) {
                if (app->picker_can_close) {
                    app->show_picker = false;
                    app->focus_keyboard = false;
                    app->focus_card = -1;
                    app->focus_id = 0;
                } else {
                    *running = false;
                }
            } else if (key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_SPACE) {
                if (app->focus_keyboard && app->focus_card >= 0 &&
                    app->focus_card < L->picker_card_count) {
                    choose_scenario(app, L->picker_scenario[app->focus_card]);
                } else if (app->focus_keyboard && app->focus_id) {
                    for (int i = 0; i < L->nbuttons; ++i) {
                        const UiButton *b = &L->buttons[i];
                        if (b->id == app->focus_id && is_picker_button_id(b->id) && !b->disabled) {
                            activate_button(app, b->id, now, clock_reset);
                            break;
                        }
                    }
                }
            } else if (key == SDLK_LEFT || key == SDLK_RIGHT) {
                int want = key == SDLK_RIGHT ? 1 : 0;
                if (app->picker_tab != want) {
                    app->picker_tab = want;
                    app->focus_keyboard = false;
                    app->focus_card = -1;
                    app->focus_id = 0;
                }
            } else if (key >= SDLK_1 && key <= SDLK_9) {
                int idx = (int)(key - SDLK_1);
                if (idx < life_scenario_count()) choose_scenario(app, idx);
            }
            return;
        }
        if (app->show_help) {
            if (key == SDLK_ESCAPE || key == SDLK_F1 || key == SDLK_H) {
                app->show_help = false;
                app->focus_keyboard = false;
                app->focus_id = 0;
            } else if ((key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_SPACE) &&
                       app->focus_keyboard && app->focus_id == BTN_HELP_CLOSE) {
                app->show_help = false;
                app->focus_keyboard = false;
                app->focus_id = 0;
            }
            return;
        }
        if (app->focus_keyboard &&
            (key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_SPACE)) {
            bool handled = false;
            for (int i = 0; i < L->nbuttons; ++i) {
                const UiButton *b = &L->buttons[i];
                if (b->id == app->focus_id && !b->disabled) {
                    activate_button(app, b->id, now, clock_reset);
                    handled = true;
                    break;
                }
            }
            if (handled) return;
            app->focus_keyboard = false;
            app->focus_id = 0;
        }
        switch (key) {
        case SDLK_ESCAPE:
            if (app->focus_keyboard) {
                app->focus_keyboard = false;
                app->focus_id = 0;
                app->focus_card = -1;
            } else {
                *running = false;
            }
            break;
        case SDLK_SPACE:
            app->paused = !app->paused;
            app->accumulator = 0;
            *clock_reset = true;
            break;
        case SDLK_RIGHT:
            if (app->paused) step_single(app);
            break;
        case SDLK_1: set_view(app, LIFE_VIEW_MATTER); break;
        case SDLK_2: set_view(app, LIFE_VIEW_HEAT); break;
        case SDLK_3: set_view(app, LIFE_VIEW_ENERGY); break;
        case SDLK_4: set_view(app, LIFE_VIEW_STRUCTURE); break;
        case SDLK_5: set_view(app, LIFE_VIEW_CHARGE); break;
        case SDLK_EQUALS: case SDLK_PLUS: case SDLK_KP_PLUS:
            if (app->speed < 6) app->speed++;
            break;
        case SDLK_MINUS: case SDLK_KP_MINUS:
            if (app->speed > 0) app->speed--;
            break;
        case SDLK_F:
            app->fit_pending = true;
            break;
        case SDLK_F5:
            if (life_save(app->world, "world.life")) toast(app, "Guardado en world.life");
            else toast(app, "No se pudo guardar world.life");
            break;
        case SDLK_F1: case SDLK_H:
            app->show_help = true;
            app->paused = true;
            app->accumulator = 0;
            *clock_reset = true;
            break;
        case SDLK_G:
            if (app->selected && !app->group_mode &&
                app->sel_index < app->world->count &&
                app->world->sites[app->sel_index].bonds)
                enter_group_selection(app);
            break;
        case SDLK_T:
            app->sidebar_tab = 3;
            app->track_log_scroll = 0;
            break;
        case SDLK_M:
            if (app->sidebar_tab != 2) {
                app->sidebar_tab = 2;
                history_record(app);
            } else {
                app->graph_absolute = !app->graph_absolute;
            }
            break;
        default: break;
        }
        return;
    }
    if (e->type != SDL_EVENT_MOUSE_MOTION && e->type != SDL_EVENT_MOUSE_BUTTON_DOWN &&
        e->type != SDL_EVENT_MOUSE_BUTTON_UP && e->type != SDL_EVENT_MOUSE_WHEEL)
        return;
    if (!SDL_ConvertEventToRenderCoordinates(app->renderer, e)) return;
    if (e->type == SDL_EVENT_MOUSE_MOTION) {
        float mx = e->motion.x, my = e->motion.y;
        app->mouse_x = mx; app->mouse_y = my;
        double dx = mx - app->drag_last_x, dy = my - app->drag_last_y;
        if (app->drag_candidate && (e->motion.state & SDL_BUTTON_LMASK)) {
            if (!app->dragging) {
                double tx = mx - app->press_x, ty = my - app->press_y;
                if (tx * tx + ty * ty > (4.0 * s) * (4.0 * s)) {
                    app->dragging = true;
                    app->drag_moved = true;
                }
            }
        }
        if (app->dragging) {
            pan_camera(app, dx, dy);
            app->drag_last_x = mx; app->drag_last_y = my;
        } else {
            app->drag_last_x = mx; app->drag_last_y = my;
        }
        return;
    }
    if (e->type == SDL_EVENT_MOUSE_WHEEL) {
        float mx = e->wheel.mouse_x, my = e->wheel.mouse_y;
        app->mouse_x = mx; app->mouse_y = my;
        if (app->show_picker || app->show_help) return;
        if (app->panel_open && rect_contains(L->events_area, mx, my)) {
            if (app->sidebar_tab == 1) {
                app->details_scroll += e->wheel.y > 0 ? -2 : 2;
                if (app->details_scroll < 0) app->details_scroll = 0;
            } else if (app->sidebar_tab == 0) {
                app->event_scroll += e->wheel.y > 0 ? -1 : 1;
                if (app->event_scroll < 0) app->event_scroll = 0;
            } else if (app->sidebar_tab == 3) {
                app->track_log_scroll += e->wheel.y > 0 ? -1 : 1;
                if (app->track_log_scroll < 0) app->track_log_scroll = 0;
            }
            return;
        }
        bool over_guide = app->guide_open && app->origin_scenario >= 0 &&
                          rect_contains(L->guide_card, mx, my);
        if (rect_contains(L->map, mx, my) && !over_guide) {
            if (e->wheel.y > 0) life_camera_zoom_at(&app->cam, 1.25, mx, my);
            else if (e->wheel.y < 0) life_camera_zoom_at(&app->cam, 0.8, mx, my);
            life_camera_clamp(&app->cam, app->world->config.width, app->world->config.height,
                              &app->cam.center_x, &app->cam.center_y);
        }
        return;
    }
    float mx = e->button.x, my = e->button.y;
    app->mouse_x = mx; app->mouse_y = my;
    if (e->type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        app->focus_keyboard = false;
        app->focus_id = 0;
        app->focus_card = -1;
        int mode = app->show_picker ? 1 : app->show_help ? 2 : 0;
        const UiButton *hit = hit_button_filtered(L, mx, my, mode);
        if (hit) {
            if (!hit->disabled) activate_button(app, hit->id, now, clock_reset);
            return;
        }
        if (mode == 1) {
            for (int i = 0; i < L->picker_card_count; ++i) {
                if (rect_contains(L->picker_cards[i], mx, my)) {
                    choose_scenario(app, L->picker_scenario[i]);
                    return;
                }
            }
            if (app->picker_can_close && !rect_contains(L->picker_panel, mx, my))
                app->show_picker = false;
            return;
        }
        if (mode == 2) {
            if (!rect_contains(L->help_panel, mx, my)) app->show_help = false;
            return;
        }
        if (e->button.button == SDL_BUTTON_LEFT && app->panel_open &&
            app->sidebar_tab == 0 && rect_contains(L->events_area, mx, my)) {
            click_event_row(app, L, mx, my, clock_reset);
            return;
        }
        if (rect_contains(L->map, mx, my)) {
            bool over_guide = app->guide_open && app->origin_scenario >= 0 &&
                              rect_contains(L->guide_card, mx, my);
            if (over_guide) return;
            if (e->button.button == SDL_BUTTON_LEFT) {
                app->drag_candidate = true;
                app->drag_moved = false;
                app->drag_button = SDL_BUTTON_LEFT;
                app->press_x = mx; app->press_y = my;
                app->drag_last_x = mx; app->drag_last_y = my;
            } else if (e->button.button == SDL_BUTTON_MIDDLE ||
                       e->button.button == SDL_BUTTON_RIGHT) {
                app->dragging = true;
                app->drag_button = e->button.button;
                app->drag_last_x = mx; app->drag_last_y = my;
            }
        }
        return;
    }
    if (e->type == SDL_EVENT_MOUSE_BUTTON_UP) {
        if (e->button.button == SDL_BUTTON_LEFT && app->drag_candidate) {
            bool was_click = !app->drag_moved && !app->dragging;
            app->drag_candidate = false;
            app->dragging = false;
            app->drag_button = 0;
            if (was_click) {
                bool over_guide = app->guide_open && app->origin_scenario >= 0 &&
                                  rect_contains(L->guide_card, mx, my);
                size_t idx = 0;
                if (rect_contains(L->map, mx, my) && !over_guide &&
                    life_camera_hit(&app->cam, app->world->config.width,
                                    app->world->config.height, mx, my, &idx)) {
                    selection_click(app, idx);
                } else if (rect_contains(L->map, mx, my) && !over_guide) {
                    app->selected = false;
                    app->group_mode = false;
                    app->has_focus_event = false;
                    app->sel_has_notice = false;
                }
            }
        } else if (app->dragging && e->button.button == app->drag_button) {
            app->dragging = false;
            app->drag_button = 0;
        }
        return;
    }
}

int life_graphics_info(void) {
    int version = SDL_GetVersion();
    printf("SDL %d.%d.%d\nVideo drivers:", SDL_VERSIONNUM_MAJOR(version),
           SDL_VERSIONNUM_MINOR(version), SDL_VERSIONNUM_MICRO(version));
    for (int i = 0; i < SDL_GetNumVideoDrivers(); ++i) printf(" %s", SDL_GetVideoDriver(i));
    printf("\nRender drivers:");
    for (int i = 0; i < SDL_GetNumRenderDrivers(); ++i) printf(" %s", SDL_GetRenderDriver(i));
    puts("");
    return 0;
}

static void app_cleanup(App *app) {
    text_cache_clear(&app->cache);
#ifdef LIFE_TTF
    fonts_close(&app->fonts);
    if (TTF_WasInit()) TTF_Quit();
#endif
    for (int i = 0; i < 7; ++i) if (app->sprites[i]) SDL_DestroyTexture(app->sprites[i]);
    SDL_Cursor *cursors[4] = {app->cursor_default, app->cursor_pointer,
                              app->cursor_cross, app->cursor_move};
    for (int i = 0; i < 4; ++i) if (cursors[i]) SDL_DestroyCursor(cursors[i]);
    if (app->texture) SDL_DestroyTexture(app->texture);
    for (int i = 0; i < UI_MAX_PICKER_CARDS; ++i)
        if (app->previews[i]) SDL_DestroyTexture(app->previews[i]);
    if (app->origin_world_valid) life_world_destroy(&app->origin_world);
    free(app->group_label);
    free(app->bfs_mark);
    free(app->bfs_queue);
    free(app->group_ident_sites);
    life_tracker_free(&app->tracker);
}

/* Read-only snapshot of interactive state for the SDL test harness.  It is
   never used by the simulation rules or presentation; bit 0 selected, bit 1
   group mode, bit 2 tracker ready, bit 3 Estructura tab active. */
static int g_ui_test_state;
int life_ui_test_state(void) { return g_ui_test_state; }
static void ui_test_snapshot(const App *app) {
    int flags = 0;
    if (app->selected) flags |= 1;
    if (app->group_mode) flags |= 2;
    if (app->tracker_ready) flags |= 4;
    if (app->sidebar_tab == 3) flags |= 8;
    g_ui_test_state = flags;
}

int life_ui(LifeWorld *w, const LifeUiOptions *options) {
    (void)SDL_SetAppMetadata("Vida artificial", "0.3.0", "org.lifeartificial.Simulator");
    if (options->video_driver && !SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER,
            options->video_driver, SDL_HINT_OVERRIDE)) {
        fprintf(stderr, "SDL video driver: %s\n", SDL_GetError());
        return 1;
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    fprintf(stderr, "SDL video: %s\n", SDL_GetCurrentVideoDriver());
    App app;
    memset(&app, 0, sizeof app);
    app.world = w;
    app.opt = options;
    app.panel_open = true;
    app.speed = 2;
    app.tooltip_x = app.tooltip_y = 0;
    app.picker_hover_card = -1;
    app.focus_card = -1;
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    int result = 1;
    window = SDL_CreateWindow("Vida artificial — Laboratorio de materia y energía", 1360, 860,
                              SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!window) goto cleanup;
    (void)SDL_SetWindowMinimumSize(window, 820, 560);
    app.window = window;
    renderer = SDL_CreateRenderer(window, options->software ? "software" : NULL);
    if (!renderer && !options->software) renderer = SDL_CreateRenderer(window, "software");
    if (!renderer) goto cleanup;
    app.renderer = renderer;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    const char *renderer_name = SDL_GetRendererName(renderer);
    fprintf(stderr, "SDL renderer: %s\n", renderer_name ? renderer_name : "unknown");
    (void)SDL_SetRenderVSync(renderer, 1);
    if (!SDL_GetCurrentRenderOutputSize(renderer, &app.win_w, &app.win_h)) goto cleanup;
    app.scale = clampf(minf((float)app.win_w / 1360.0f, (float)app.win_h / 860.0f), 0.9f, 1.6f);
    app.scale = roundf(app.scale * 20.0f) / 20.0f;
    if (!fonts_open(&app.fonts, app.scale, &app.cache)) {
        fprintf(stderr, "SDL_ttf: no se pudo cargar Liberation Sans; se usará texto básico\n");
    }
    for (int i = 0; i < 7; ++i) app.sprites[i] = make_sprite(&app, i);
    app.cursor_default = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_DEFAULT);
    app.cursor_pointer = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_POINTER);
    app.cursor_cross = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_CROSSHAIR);
    app.cursor_move = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_MOVE);
    app.cursor_kind = -1;
    apply_cursor(&app, 0);
    life_camera_init(&app.cam, 0, 0, 1, 1, 0.05, 64.0);
    app.camera_ready = false;
    app.origin_scenario = -1;
    app.origin_config = w->config;
    app.origin_seed = w->history.seed;
    app.view = LIFE_VIEW_MATTER;
    app.paused = false;
    app.sidebar_tab = 0;
    app.picker_tab = 0;
    app.lab_density = 1;
    app.lab_heat = 1;
    app.lab_extended = false;
    app.lab_seed_offset = 0;
    app.lab_supply = 0;
    app.lab_collective = false;
    app.lab_reorg = false;
    app.lab_compartments = false;
    app.lab_spatial = false;
    app.lab_copy = false;
    app.lab_structchem = false;
    app.lab_targeted = false;
    app.history_last_tick = UINT64_MAX;
    app.history_last_time = 0.0;
    app.details_scroll = 0;
    if (options->load_path && *options->load_path) {
        snprintf(app.origin_load_path, sizeof app.origin_load_path, "%s", options->load_path);
        if (life_world_clone(&app.origin_world, w)) app.origin_world_valid = true;
    }
    int sc = options->scenario_id ? life_scenario_find(options->scenario_id) : -1;
    if (sc >= 0) {
        const LifeScenarioInfo *info = life_scenario_info(sc);
        app.origin_scenario = sc;
        app.origin_config = w->config;
        app.origin_seed = w->history.seed;
        app.view = info ? (LifeView)info->suggested_view : LIFE_VIEW_MATTER;
        app.paused = info ? info->start_paused : true;
        app.guide_open = true;
        reset_after_world_change(&app, true);
    } else if ((options->load_path && *options->load_path) || options->frame_limit ||
               options->skip_picker) {
        app.guide_open = false;
        reset_after_world_change(&app, true);
    } else {
        app.show_picker = true;
        app.picker_can_close = false;
        app.paused = true;
        app.guide_open = false;
        reset_after_world_change(&app, true);
    }
    Layout L;
    compute_layout(&app, &L);
    life_camera_resize(&app.cam, L.map.x, L.map.y, L.map.w, L.map.h);
    life_camera_fit(&app.cam, w->config.width, w->config.height);
    app.camera_ready = true;
    app.fit_pending = false;
    uint64_t last_ns = SDL_GetTicksNS();
    bool running = true;
    uint64_t frames = 0;
    while (running) {
        double now = now_seconds();
        uint64_t now_ns = SDL_GetTicksNS();
        double dt = (double)(now_ns - last_ns) / 1e9;
        last_ns = now_ns;
        if (dt < 0) dt = 0;
        if (dt > 0.25) dt = 0.25;
        bool saw_event = false;
        bool clock_reset = false;

        int wait_ms = 0;
        if (app.paused && !options->frame_limit) {
            wait_ms = (app.hot_button && now - app.hot_since < 0.4) ? 40 : 90;
            if (now < app.toast_until) wait_ms = 60;
        }
        SDL_Event e;
        if (wait_ms > 0) {
            if (SDL_WaitEventTimeout(&e, wait_ms)) {
                saw_event = true;
                process_event(&app, &L, &e, now, &clock_reset, &running);
                compute_layout(&app, &L);
                while (SDL_PollEvent(&e)) {
                    saw_event = true;
                    process_event(&app, &L, &e, now, &clock_reset, &running);
                    compute_layout(&app, &L);
                }
            }
        } else {
            while (SDL_PollEvent(&e)) {
                saw_event = true;
                process_event(&app, &L, &e, now, &clock_reset, &running);
                compute_layout(&app, &L);
            }
        }
        ui_test_snapshot(&app);
        if (!running) break;

        /* Keep output size, typography, layout and camera viewport in sync. */
        int nw = 0, nh = 0;
        if (!SDL_GetCurrentRenderOutputSize(renderer, &nw, &nh)) break;
        if (nw != app.win_w || nh != app.win_h) {
            app.win_w = nw; app.win_h = nh;
            saw_event = true;
        }
        float new_scale = clampf(minf((float)app.win_w / 1360.0f, (float)app.win_h / 860.0f),
                                 0.9f, 1.6f);
        new_scale = roundf(new_scale * 20.0f) / 20.0f;
        if (fabs(new_scale - app.scale) > 0.01) {
            app.scale = new_scale;
            (void)fonts_open(&app.fonts, app.scale, &app.cache);
            saw_event = true;
        }
        compute_layout(&app, &L);
        life_camera_resize(&app.cam, L.map.x, L.map.y, L.map.w, L.map.h);
        if (!app.camera_ready || app.fit_pending) {
            life_camera_fit(&app.cam, w->config.width, w->config.height);
            app.camera_ready = true;
            app.fit_pending = false;
            saw_event = true;
        } else {
            life_camera_clamp(&app.cam, w->config.width, w->config.height,
                              &app.cam.center_x, &app.cam.center_y);
        }
        update_hover(&app, &L, now);

        if (app.paused) {
            app.accumulator = 0;
        } else if (!app.show_picker && !app.show_help) {
            if (clock_reset) dt = 0;
            app.accumulator += dt * 30.0 * speed_multiplier(app.speed) * w->config.substeps;
            unsigned done = 0;
            run_steps(&app, &done);
            if (done) saw_event = true;
            if (done && now - app.history_last_time >= 0.2 && w->history.tick != app.history_last_tick) {
                app.history_last_time = now;
                history_record(&app);
            }
        }
        expire_effects(&app, now);
        if (app.toast[0] && now >= app.toast_until) {
            app.toast[0] = 0;
            saw_event = true;
        }

        bool need_draw = saw_event || app.texture_dirty || app.drawn_tick != w->history.tick ||
                         !app.paused || options->frame_limit || app.toast[0] != 0 ||
                         (app.hot_button && now - app.hot_since < 0.4) ||
                         app.show_picker || app.show_help || app.dragging;
        if (!need_draw) {
            if (options->frame_limit) { /* fall through and draw */ }
            else continue;
        }

        set_color(&app, COL_BG);
        SDL_RenderClear(renderer);
        draw_world(&app, &L, now);
        draw_guide_card(&app, &L);
        draw_world_hover_tooltip(&app, &L);
        draw_topbar(&app, &L);
        draw_statusbar(&app, &L);
        draw_sidebar(&app, &L);
        bool modal = app.show_picker || app.show_help;
        int mode = app.show_picker ? 1 : app.show_help ? 2 : 0;
        for (int i = 0; i < L.nbuttons; ++i) {
            const UiButton *b = &L.buttons[i];
            if (is_picker_button_id(b->id) || b->id == BTN_HELP_CLOSE) continue;
            bool hovered = rect_contains(b->r, (float)app.mouse_x, (float)app.mouse_y) &&
                           app.hot_button == b->id;
            draw_button(&app, &L, b, hovered);
        }
        if (app.show_picker) draw_picker(&app, &L);
        if (app.show_help) draw_help(&app, &L);
        if (modal) {
            for (int i = 0; i < L.nbuttons; ++i) {
                const UiButton *b = &L.buttons[i];
                bool modal_btn = (mode == 1 && is_picker_button_id(b->id)) ||
                                 (mode == 2 && b->id == BTN_HELP_CLOSE);
                if (!modal_btn) continue;
                bool hovered = rect_contains(b->r, (float)app.mouse_x, (float)app.mouse_y) &&
                               app.hot_button == b->id;
                draw_button(&app, &L, b, hovered);
            }
        }
        draw_toast(&app, &L, now);
        draw_tooltip(&app, now);
        SDL_RenderPresent(renderer);
        if (options->frame_limit && ++frames >= options->frame_limit) running = false;
        if (running && !app.paused) {
            uint64_t frame_ns = UINT64_C(1000000000) / options->fps;
            uint64_t spent = SDL_GetTicksNS() - now_ns;
            if (spent < frame_ns) {
                uint64_t ms = (frame_ns - spent + 999999u) / 1000000u;
                if (ms) SDL_Delay((Uint32)ms);
            }
        }
    }
    result = 0;
cleanup:
    if (result) fprintf(stderr, "SDL: %s\n", SDL_GetError());
    app_cleanup(&app);
    if (renderer) SDL_DestroyRenderer(renderer);
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
    return result;
}
