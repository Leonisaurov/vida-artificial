/* Lightweight SDL3 visualization for PCWorld (phase 24).
   Reuses LifeCamera and LiberationSans typography from the main laboratory.
   Clearly distinguishes guided demonstrations from dispersed experimental
   worlds and presents components strictly as abstract matter, never as
   living organisms. */
#include "pc.h"
#include "life_camera.h"
#include <SDL3/SDL.h>
#ifdef LIFE_TTF
#include <SDL3_ttf/SDL_ttf.h>
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum {
    PC_SC_RING = 0,       /* guided: hollow 5x5 X/Y ring */
    PC_SC_BRIDGE = 1,     /* guided: hot interior touching wall (along vs transversal) */
    PC_SC_TEMPLATE = 2,   /* guided: P-Q template + ordinary vs assisted Q-Q */
    PC_SC_CYCLE = 3,      /* guided: Z <-> W dissipative energy cycle */
    PC_SC_SQUARE2X2 = 4,  /* guided: solid 2x2 cycle with 0 enclosed interior */
    PC_SC_DISPERSED = 5   /* experimental: free dispersed matter */
} PcScenarioId;

typedef struct {
    const char *id;
    const char *title;
    bool guided;
    const char *summary;
} PcScenarioMeta;

static const PcScenarioMeta SCENARIOS[6] = {
    {"anillo", "Anillo hueco (X/Y)", true,
     "Demo guiada: 16 X/Y forman ciclo y encierran 9 sitios interiores."},
    {"puente-termico", "Puente termico", true,
     "Demo guiada: calor interior frente a pared X/Y (flujo tangencial vs transversal)."},
    {"plantilla", "Plantilla P/Q", true,
     "Demo guiada: enlaces Q-Q ordinarios (sin P) frente a asistidos (cuesta 2 carga)."},
    {"ciclo", "Ciclo Z <-> W", true,
     "Demo guiada: almacen disipativo (Z+3c->W+1q; W->Z+2c). Sin ruta calor->carga."},
    {"cuadrado-2x2", "Cuadrado 2x2", true,
     "Control: ciclo de grafo (4 aristas/4 nodos) que NO encierra ningun sitio interior."},
    {"disperso", "Universo experimental", false,
     "Materia dispersa libre sin estructuras disenadas ni plantilla inicial."}
};

typedef struct {
    SDL_Window *window;
    SDL_Renderer *renderer;
    LifeCamera cam;
    PcWorld world;
    PcSnapshot snap;
    PcRegionSummary reg;
    PcFluxAudit flux;
    uint8_t *region_map;
    size_t region_cap;
    PcScenarioId scenario;
    uint64_t seed;
    int view; /* 0 materia, 1 calor, 2 carga, 3 energia, 4 regiones */
    bool paused, should_quit, show_details, show_help;
    bool dragging;
    float drag_x, drag_y, down_x, down_y;
    int speed;
    int selected; /* linear index or -1 */
    int hover;
    SDL_FRect map_rect;
    SDL_FRect btn_pause, btn_step, btn_reset, btn_details, btn_help, btn_save, btn_load;
    SDL_FRect btn_view[5];
    SDL_FRect btn_sc[6];
    char status_msg[128];
    uint64_t status_until;
#ifdef LIFE_TTF
    TTF_Font *font, *bold, *small;
#endif
} PcUi;

static const SDL_Color COL_BG     = {9, 13, 20, 255};
static const SDL_Color COL_PANEL  = {15, 22, 33, 255};
static const SDL_Color COL_CARD   = {21, 30, 44, 255};
static const SDL_Color COL_BORDER = {44, 62, 84, 255};
static const SDL_Color COL_TEXT   = {231, 238, 247, 255};
static const SDL_Color COL_MUTED  = {148, 166, 189, 255};
static const SDL_Color COL_ACCENT = {56, 189, 248, 255};
static const SDL_Color COL_WARN   = {251, 191, 36, 255};
static const SDL_Color COL_INT    = {167, 139, 250, 255};
static const SDL_Color COL_WALL   = {34, 211, 238, 255};

static const SDL_Color TYPE_COL[PC_TYPE_COUNT] = {
    {15, 22, 32, 255},   /* empty */
    {34, 211, 238, 255}, /* X membrane straight */
    {45, 212, 191, 255}, /* Y membrane corner */
    {245, 158, 11, 255}, /* Z low store */
    {251, 113, 133, 255},/* W high store */
    {167, 139, 250, 255},/* P template */
    {232, 121, 249, 255} /* Q complement */
};
static const char *TYPE_LETTER[PC_TYPE_COUNT] = {".", "X", "Y", "Z", "W", "P", "Q"};
static const char *TYPE_DESC[PC_TYPE_COUNT] = {
    "Vacio", "Membrana recta", "Membrana esquina",
    "Almacen baja (Z)", "Almacen alta (W)",
    "Plantilla (P)", "Complemento (Q)"
};
static const char *VIEW_NAME[5] = {"Materia", "Calor", "Carga", "Energia", "Regiones"};

static void set_status(PcUi *ui, const char *msg) {
    snprintf(ui->status_msg, sizeof ui->status_msg, "%s", msg);
    ui->status_until = SDL_GetTicks() + 3000;
}

static void open_fonts(PcUi *ui) {
#ifdef LIFE_TTF
    if (!TTF_WasInit()) TTF_Init();
    const char *reg[] = {
        "assets/fonts/LiberationSans-Regular.ttf",
        "../assets/fonts/LiberationSans-Regular.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        "/usr/share/fonts/TTF/LiberationSans-Regular.ttf"
    };
    const char *bld[] = {
        "assets/fonts/LiberationSans-Bold.ttf",
        "../assets/fonts/LiberationSans-Bold.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
        "/usr/share/fonts/TTF/LiberationSans-Bold.ttf"
    };
    for (size_t i = 0; i < 4 && !ui->font; ++i)
        ui->font = TTF_OpenFont(reg[i], 13.0f);
    for (size_t i = 0; i < 4 && !ui->small; ++i)
        ui->small = TTF_OpenFont(reg[i], 11.5f);
    for (size_t i = 0; i < 4 && !ui->bold; ++i)
        ui->bold = TTF_OpenFont(bld[i], 15.0f);
    if (!ui->font) ui->font = ui->bold;
    if (!ui->bold) ui->bold = ui->font;
    if (!ui->small) ui->small = ui->font;
#else
    (void)ui;
#endif
}

static void close_fonts(PcUi *ui) {
#ifdef LIFE_TTF
    if (ui->small && ui->small != ui->font && ui->small != ui->bold)
        TTF_CloseFont(ui->small);
    if (ui->font && ui->font != ui->bold) TTF_CloseFont(ui->font);
    if (ui->bold) TTF_CloseFont(ui->bold);
    ui->font = ui->bold = ui->small = NULL;
#else
    (void)ui;
#endif
}

static void draw_text(PcUi *ui, const char *txt, float x, float y, int style,
                      SDL_Color col) {
    if (!txt || !*txt) return;
#ifdef LIFE_TTF
    TTF_Font *f = style == 1 ? ui->bold : (style == 2 ? ui->small : ui->font);
    if (f) {
        SDL_Surface *s = TTF_RenderText_Blended(f, txt, strlen(txt), col);
        if (s) {
            SDL_Texture *t = SDL_CreateTextureFromSurface(ui->renderer, s);
            if (t) {
                SDL_FRect dst = {x, y, (float)s->w, (float)s->h};
                SDL_RenderTexture(ui->renderer, t, NULL, &dst);
                SDL_DestroyTexture(t);
            }
            SDL_DestroySurface(s);
            return;
        }
    }
#endif
    (void)style;
    SDL_SetRenderDrawColor(ui->renderer, col.r, col.g, col.b, col.a);
    SDL_RenderDebugText(ui->renderer, x, y + 2.0f, txt);
}

static void fill_rect(SDL_Renderer *r, SDL_FRect rc, SDL_Color c) {
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    SDL_RenderFillRect(r, &rc);
}

static void stroke_rect(SDL_Renderer *r, SDL_FRect rc, SDL_Color c) {
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    SDL_RenderRect(r, &rc);
}

static bool point_in(SDL_FRect rc, float x, float y) {
    return x >= rc.x && x <= rc.x + rc.w && y >= rc.y && y <= rc.y + rc.h;
}

static void draw_button(PcUi *ui, SDL_FRect rc, const char *label, bool active) {
    fill_rect(ui->renderer, rc, active ? (SDL_Color){30, 64, 96, 255} : COL_CARD);
    stroke_rect(ui->renderer, rc, active ? COL_ACCENT : COL_BORDER);
    draw_text(ui, label, rc.x + 8.0f, rc.y + 5.0f, active ? 1 : 2,
              active ? COL_TEXT : COL_MUTED);
}

static void refresh_metrics(PcUi *ui) {
    if (ui->region_cap < ui->world.count) {
        uint8_t *tmp = realloc(ui->region_map, ui->world.count);
        if (tmp) { ui->region_map = tmp; ui->region_cap = ui->world.count; }
    }
    pc_measure(&ui->world, &ui->snap);
    pc_classify_regions(&ui->world, &ui->reg, ui->region_map);
    pc_audit_assembly_topology(&ui->world, &ui->flux);
}

static PcSite *site_at(PcWorld *w, int x, int y) {
    if (!w || !w->sites || x < 0 || y < 0 || x >= w->width || y >= w->height)
        return NULL;
    return &w->sites[(size_t)y * (size_t)w->width + (size_t)x];
}

static void put_site(PcWorld *w, int x, int y, uint8_t type, uint8_t orient,
                     uint32_t heat, uint8_t charge) {
    PcSite *s = site_at(w, x, y);
    if (!s) return;
    *s = (PcSite){.heat = heat, .type = type, .orient = orient, .charge = charge};
}

static void load_scenario(PcUi *ui, PcScenarioId sc, uint64_t seed) {
    pc_world_free(&ui->world);
    memset(&ui->flux, 0, sizeof ui->flux);
    ui->scenario = sc;
    ui->seed = seed;
    ui->selected = -1;
    ui->paused = true;

    PcConfig c;
    pc_config_default(&c);
    c.seed = seed;
    c.step_audit = true;
    c.width = c.height = (sc == PC_SC_DISPERSED) ? 28 : 12;

    if (sc == PC_SC_RING) {
        c.break_rate = 0; c.form_rate = 5; c.move_rate = 10;
        c.diffuse_rate = 40; c.share_rate = 40;
    } else if (sc == PC_SC_BRIDGE) {
        c.break_rate = 0; c.form_rate = 0; c.move_rate = 0; c.rotate_rate = 0;
        c.diffuse_rate = 80; c.share_rate = 40; c.cycle_enabled = false;
        c.template_copy = false;
    } else if (sc == PC_SC_TEMPLATE) {
        c.reservoir = 60; c.supply = true; c.supply_rate = 2; c.supply_period = 1;
        c.form_rate = 10; c.break_rate = 0; c.copy_rate = 50;
        c.move_rate = 0; c.rotate_rate = 0;
    } else if (sc == PC_SC_CYCLE) {
        c.reservoir = 60; c.supply = true; c.supply_rate = 2; c.supply_period = 2;
        c.cycle_rate = 60; c.move_rate = 5;
    } else if (sc == PC_SC_SQUARE2X2) {
        c.break_rate = 0; c.form_rate = 0; c.move_rate = 0; c.rotate_rate = 0;
    } else {
        c.reservoir = 120; c.supply = true; c.sink = true;
        c.supply_rate = 3; c.supply_period = 2;
        c.sink_rate = 1; c.sink_period = 4;
    }

    if (!pc_world_init(&ui->world, &c)) return;
    PcWorld *w = &ui->world;
    if (sc == PC_SC_RING) {
        (void)pc_fixture(w, "ring");
        put_site(w, 4, 3, PC_Z, 0, 30, 5);
        put_site(w, 8, 4, PC_X, 0, 12, 0);
        put_site(w, 9, 4, PC_Y, 1, 0, 0);
    } else if (sc == PC_SC_BRIDGE) {
        (void)pc_fixture(w, "ring");
        /* Hot interior Z adjacent to wall X(4,2), plus tangential gradient on wall */
        put_site(w, 4, 3, PC_Z, 0, 80, 0);
        site_at(w, 3, 2)->heat = 12;
        site_at(w, 4, 2)->heat = 0;
        put_site(w, 4, 1, PC_X, 0, 2, 0);
    } else if (sc == PC_SC_TEMPLATE) {
        (void)pc_fixture(w, "template");
        /* Extra isolated Q-Q pair with NO P template to contrast ordinary bonding */
        put_site(w, 8, 4, PC_Q, 0, 0, 0);
        put_site(w, 8, 5, PC_Q, 0, 0, 0);
    } else if (sc == PC_SC_CYCLE) {
        (void)pc_fixture(w, "cycle");
        put_site(w, 6, 4, PC_Z, 0, 4, 6);
        put_site(w, 6, 5, PC_W, 0, 2, 1);
    } else if (sc == PC_SC_SQUARE2X2) {
        put_site(w, 4, 4, PC_Y, 1, 0, 0);
        put_site(w, 5, 4, PC_Y, 2, 0, 0);
        put_site(w, 5, 5, PC_Y, 3, 0, 0);
        put_site(w, 4, 5, PC_Y, 0, 0, 0);
        (void)pc_try_bond(w, 4, 4, 1);
        (void)pc_try_bond(w, 5, 4, 2);
        (void)pc_try_bond(w, 5, 5, 3);
        (void)pc_try_bond(w, 4, 5, 0);
    } else {
        static const uint8_t types[6] = {PC_X, PC_Y, PC_Z, PC_W, PC_P, PC_Q};
        for (int y = 0; y < w->height; ++y) {
            for (int x = 0; x < w->width; ++x) {
                if (pc_rand(w, 1000) >= 260) continue;
                put_site(w, x, y, types[pc_rand(w, 6)],
                         (uint8_t)pc_rand(w, 4), 2, 2);
            }
        }
    }
    w->initial_total = pc_total_energy(w);
    w->initial_charge = pc_charge_sum(w);
    life_camera_fit(&ui->cam, (uint32_t)w->width, (uint32_t)w->height);
    refresh_metrics(ui);
}

static void step_once(PcUi *ui) {
    if (!pc_step_audited(&ui->world, &ui->flux)) {
        ui->paused = true;
        set_status(ui, "Error de auditoria: simulacion detenida");
    }
    refresh_metrics(ui);
}

static void layout_ui(PcUi *ui, int win_w, int win_h) {
    float top_h = 50.0f;
    float panel_w = ui->show_details ? 370.0f : 310.0f;
    if (win_w < 960) panel_w = 270.0f;
    float bottom_h = 34.0f;
    ui->map_rect = (SDL_FRect){12.0f, top_h + 8.0f,
                               (float)win_w - panel_w - 28.0f,
                               (float)win_h - top_h - bottom_h - 16.0f};
    if (ui->map_rect.w < 200.0f) ui->map_rect.w = 200.0f;
    if (ui->map_rect.h < 200.0f) ui->map_rect.h = 200.0f;
    life_camera_resize(&ui->cam, ui->map_rect.x, ui->map_rect.y,
                       ui->map_rect.w, ui->map_rect.h);
    float x = 12.0f, y = 10.0f;
    ui->btn_pause = (SDL_FRect){x, y, 82, 28}; x += 88;
    ui->btn_step  = (SDL_FRect){x, y, 56, 28}; x += 62;
    ui->btn_reset = (SDL_FRect){x, y, 76, 28}; x += 82;
    for (int v = 0; v < 5; ++v) {
        ui->btn_view[v] = (SDL_FRect){x, y, 86, 28};
        x += 90;
    }
    float rx = (float)win_w - 12.0f;
    rx -= 64; ui->btn_help = (SDL_FRect){rx, y, 64, 28};
    rx -= 84; ui->btn_details = (SDL_FRect){rx, y, 80, 28};
    rx -= 68; ui->btn_load = (SDL_FRect){rx, y, 64, 28};
    rx -= 74; ui->btn_save = (SDL_FRect){rx, y, 70, 28};

    float px = ui->map_rect.x + ui->map_rect.w + 10.0f;
    float py = ui->map_rect.y + 24.0f;
    float bw = (panel_w - 22.0f) * 0.5f;
    for (int i = 0; i < 6; ++i) {
        ui->btn_sc[i] = (SDL_FRect){px + (float)(i % 2) * (bw + 6.0f),
                                    py + (float)(i / 2) * 26.0f, bw, 23.0f};
    }
}

static SDL_Color heat_color(uint32_t h) {
    float t = h > 80 ? 1.0f : (float)h / 80.0f;
    return (SDL_Color){
        (uint8_t)(20 + 235 * t),
        (uint8_t)(28 + 160 * (t < 0.5f ? t * 2.0f : 1.0f - (t - 0.5f) * 1.4f)),
        (uint8_t)(48 + 100 * (1.0f - t)),
        255
    };
}

static void draw_circle_fill(SDL_Renderer *r, float cx, float cy, float rad) {
    int ri = (int)rad;
    for (int dy = -ri; dy <= ri; ++dy) {
        float dx = sqrtf((float)(ri * ri - dy * dy));
        SDL_RenderLine(r, cx - dx, cy + (float)dy, cx + dx, cy + (float)dy);
    }
}

static void render_world(PcUi *ui) {
    const PcWorld *w = &ui->world;
    SDL_SetRenderClipRect(ui->renderer, &(SDL_Rect){
        (int)ui->map_rect.x, (int)ui->map_rect.y,
        (int)ui->map_rect.w, (int)ui->map_rect.h});
    fill_rect(ui->renderer, ui->map_rect, (SDL_Color){10, 15, 24, 255});

    /* Pass 1: tile backgrounds */
    for (int y = 0; y < w->height; ++y) {
        for (int x = 0; x < w->width; ++x) {
            size_t idx = (size_t)y * (size_t)w->width + (size_t)x;
            double sx, sy, sw, sh;
            if (!life_camera_site_rect(&ui->cam, (uint32_t)w->width,
                                       (uint32_t)w->height, idx, &sx, &sy, &sw, &sh))
                continue;
            SDL_FRect cell = {(float)sx, (float)sy, (float)sw, (float)sh};
            const PcSite *s = &w->sites[idx];
            SDL_Color bg = {14, 20, 30, 255};
            if (ui->view == 1) {
                bg = s->type ? heat_color(s->heat) : (SDL_Color){12, 17, 25, 255};
            } else if (ui->view == 2) {
                if (s->type) {
                    float t = (float)s->charge / (float)PC_CHARGE_MAX;
                    bg = (SDL_Color){(uint8_t)(20 + 40 * t),
                                     (uint8_t)(30 + 190 * t),
                                     (uint8_t)(48 + 180 * t), 255};
                }
            } else if (ui->view == 3) {
                if (s->type) {
                    int e = (int)pc_internal(s->type) + (int)s->heat + (int)s->charge;
                    float t = e > 50 ? 1.0f : (float)e / 50.0f;
                    bg = (SDL_Color){(uint8_t)(30 + 210 * t),
                                     (uint8_t)(28 + 150 * t),
                                     (uint8_t)(60 + 160 * (1.0f - t)), 255};
                }
            } else if (ui->view == 4 && ui->region_map) {
                uint8_t reg = ui->region_map[idx];
                if (reg == PC_REG_INTERIOR) bg = (SDL_Color){58, 42, 92, 255};
                else if (reg == PC_REG_WALL) bg = (SDL_Color){18, 72, 86, 255};
                else if (reg == PC_REG_PERIODIC) bg = (SDL_Color){42, 54, 70, 255};
            }
            fill_rect(ui->renderer, cell, bg);
            if (sw >= 8.0) stroke_rect(ui->renderer, cell, (SDL_Color){24, 34, 48, 255});
        }
    }

    /* Pass 2: draw bonds underneath particle glyphs so letters remain sharp */
    for (int y = 0; y < w->height; ++y) {
        for (int x = 0; x < w->width; ++x) {
            size_t ia = (size_t)y * (size_t)w->width + (size_t)x;
            const PcSite *a = &w->sites[ia];
            if (!a->type) continue;
            double ax, ay, aw, ah;
            if (!life_camera_site_rect(&ui->cam, (uint32_t)w->width,
                                       (uint32_t)w->height, ia, &ax, &ay, &aw, &ah))
                continue;
            for (int d = 1; d <= 2; ++d) {
                if (!(a->bonds & (1u << d))) continue;
                int nx = x + (d == 1 ? 1 : 0);
                int ny = y + (d == 2 ? 1 : 0);
                if (nx < 0 || ny < 0 || nx >= w->width || ny >= w->height) continue;
                size_t ib = (size_t)ny * (size_t)w->width + (size_t)nx;
                const PcSite *b = &w->sites[ib];
                double bx, by, bw, bh;
                if (!life_camera_site_rect(&ui->cam, (uint32_t)w->width,
                                           (uint32_t)w->height, ib, &bx, &by, &bw, &bh))
                    continue;
                unsigned weight = pc_bond_class(&w->config, a->type, a->orient, d,
                                                b->type, b->orient);
                SDL_Color lc = (a->type == PC_Q && b->type == PC_Q)
                                   ? (SDL_Color){244, 114, 182, 255}
                             : ((a->type == PC_X || a->type == PC_Y) &&
                                (b->type == PC_X || b->type == PC_Y))
                                   ? COL_WALL
                                   : (SDL_Color){192, 132, 252, 255};
                SDL_SetRenderDrawColor(ui->renderer, lc.r, lc.g, lc.b, 255);
                float x1 = (float)(ax + aw * 0.5), y1 = (float)(ay + ah * 0.5);
                float x2 = (float)(bx + bw * 0.5), y2 = (float)(by + bh * 0.5);
                int thick = weight >= 3 ? 2 : 0;
                for (int o = -thick; o <= thick; ++o) {
                    if (d == 1) SDL_RenderLine(ui->renderer, x1, y1 + (float)o, x2, y2 + (float)o);
                    else SDL_RenderLine(ui->renderer, x1 + (float)o, y1, x2 + (float)o, y2);
                }
            }
        }
    }

    /* Pass 3: particle shapes, letters, and directional arm ticks */
    for (int y = 0; y < w->height; ++y) {
        for (int x = 0; x < w->width; ++x) {
            size_t idx = (size_t)y * (size_t)w->width + (size_t)x;
            const PcSite *s = &w->sites[idx];
            if (!s->type) continue;
            double sx, sy, sw, sh;
            if (!life_camera_site_rect(&ui->cam, (uint32_t)w->width,
                                       (uint32_t)w->height, idx, &sx, &sy, &sw, &sh))
                continue;
            float cx = (float)(sx + sw * 0.5);
            float cy = (float)(sy + sh * 0.5);
            float r = (float)(sw * 0.31);
            SDL_Color mc = TYPE_COL[s->type];
            if (ui->view == 0 || ui->view == 4) {
                SDL_SetRenderDrawColor(ui->renderer, mc.r, mc.g, mc.b, 255);
                if (s->type == PC_X) {
                    SDL_FRect bar = {cx - r, cy - r * 0.72f, r * 2.0f, r * 1.44f};
                    fill_rect(ui->renderer, bar, mc);
                } else if (s->type == PC_Y) {
                    SDL_FRect box = {cx - r * 0.85f, cy - r * 0.85f, r * 1.7f, r * 1.7f};
                    fill_rect(ui->renderer, box, mc);
                } else if (s->type == PC_Z || s->type == PC_W) {
                    draw_circle_fill(ui->renderer, cx, cy, r);
                } else if (s->type == PC_P) {
                    SDL_FRect pbox = {cx - r * 0.85f, cy - r * 0.85f, r * 1.7f, r * 1.7f};
                    fill_rect(ui->renderer, pbox, mc);
                    stroke_rect(ui->renderer, pbox, COL_TEXT);
                } else {
                    draw_circle_fill(ui->renderer, cx, cy, r * 0.9f);
                    stroke_rect(ui->renderer, (SDL_FRect){cx - r, cy - r, r * 2, r * 2}, COL_TEXT);
                }
                if (sw >= 18.0) {
                    draw_text(ui, TYPE_LETTER[s->type], cx - 4.5f, cy - 8.5f, 1,
                              (SDL_Color){8, 12, 18, 255});
                }
            }
            if (sw >= 22.0 && (ui->view == 0 || ui->view == 4)) {
                static const int dx[4] = {0, 1, 0, -1};
                static const int dy[4] = {-1, 0, 1, 0};
                for (int d = 0; d < 4; ++d) {
                    uint8_t arm = pc_arms(s->type, s->orient, d);
                    if (!arm) continue;
                    SDL_Color ac = arm == 1 ? (SDL_Color){56, 189, 248, 255}
                                 : arm == 3 ? (SDL_Color){251, 146, 60, 255}
                                            : (SDL_Color){192, 132, 252, 255};
                    SDL_SetRenderDrawColor(ui->renderer, ac.r, ac.g, ac.b, 255);
                    float ax = cx + (float)dx[d] * (r + 1.0f);
                    float ay = cy + (float)dy[d] * (r + 1.0f);
                    float bx = cx + (float)dx[d] * (float)(sw * 0.47);
                    float by = cy + (float)dy[d] * (float)(sh * 0.47);
                    SDL_RenderLine(ui->renderer, ax, ay, bx, by);
                }
            }
        }
    }

    /* Selection / hover highlight */
    if (ui->selected >= 0 && (size_t)ui->selected < w->count) {
        double sx, sy, sw, sh;
        if (life_camera_site_rect(&ui->cam, (uint32_t)w->width, (uint32_t)w->height,
                                  (size_t)ui->selected, &sx, &sy, &sw, &sh)) {
            stroke_rect(ui->renderer, (SDL_FRect){(float)sx, (float)sy, (float)sw, (float)sh},
                        COL_WARN);
        }
    }
    SDL_SetRenderClipRect(ui->renderer, NULL);
    stroke_rect(ui->renderer, ui->map_rect, COL_BORDER);
}

static void render_panel(PcUi *ui, int win_w, int win_h) {
    float px = ui->map_rect.x + ui->map_rect.w + 10.0f;
    float py = ui->map_rect.y;
    float pw = (float)win_w - px - 12.0f;
    float ph = ui->map_rect.h;
    SDL_FRect panel = {px, py, pw, ph};
    fill_rect(ui->renderer, panel, COL_PANEL);
    stroke_rect(ui->renderer, panel, COL_BORDER);

    float x = px + 10.0f;
    float y = py + 6.0f;
    draw_text(ui, SCENARIOS[ui->scenario].guided ? "APRENDIZAJE GUIADO" : "UNIVERSO EXPERIMENTAL",
              x, y, 1, SCENARIOS[ui->scenario].guided ? COL_ACCENT : COL_WARN);
    for (int i = 0; i < 6; ++i) {
        draw_button(ui, ui->btn_sc[i], SCENARIOS[i].title, (int)ui->scenario == i);
    }
    y = ui->btn_sc[5].y + 30.0f;

    char buf[160];
    snprintf(buf, sizeof buf, "Tick %llu  |  %s  |  vel x%d  |  audit %s",
             (unsigned long long)ui->world.tick,
             ui->paused ? "Pausa" : "Activo",
             ui->speed,
             pc_audit(&ui->world) ? "OK" : "ERROR");
    draw_text(ui, buf, x, y, 2, COL_TEXT); y += 19;

    snprintf(buf, sizeof buf, "Materia: X=%llu Y=%llu Z=%llu W=%llu P=%llu Q=%llu",
             (unsigned long long)ui->snap.atom_x, (unsigned long long)ui->snap.atom_y,
             (unsigned long long)ui->snap.atom_z, (unsigned long long)ui->snap.atom_w,
             (unsigned long long)ui->snap.atom_p, (unsigned long long)ui->snap.atom_q);
    draw_text(ui, buf, x, y, 2, COL_MUTED); y += 17;

    snprintf(buf, sizeof buf, "Energia: calor=%llu carga=%llu pot=%llu res=%llu",
             (unsigned long long)ui->snap.heat, (unsigned long long)ui->snap.charge,
             (unsigned long long)ui->snap.potential, (unsigned long long)ui->world.reservoir);
    draw_text(ui, buf, x, y, 2, COL_MUTED); y += 17;

    snprintf(buf, sizeof buf, "Ciclo Z<->W: %llu / %llu  |  Grupos=%d Enlaces=%d",
             (unsigned long long)ui->world.counters.cycle_zw,
             (unsigned long long)ui->world.counters.cycle_wz,
             ui->snap.groups, ui->snap.edges);
    draw_text(ui, buf, x, y, 2, COL_MUTED); y += 22;

    /* Region & scientific audit summary */
    draw_text(ui, "AUDITORIA CIENTIFICA (solo lectura)", x, y, 1, COL_INT); y += 18;
    snprintf(buf, sizeof buf, "Ciclos de grafo: %d  |  Encierran interior: %d",
             ui->reg.cycle_membranes, ui->reg.enclosing_membranes);
    draw_text(ui, buf, x, y, 2, COL_TEXT); y += 16;
    snprintf(buf, sizeof buf, "Sitios int=%llu pared=%llu ext=%llu per=%llu",
             (unsigned long long)ui->reg.interior_sites,
             (unsigned long long)ui->reg.wall_sites,
             (unsigned long long)ui->reg.exterior_sites,
             (unsigned long long)ui->reg.periodic_sites);
    draw_text(ui, buf, x, y, 2, COL_MUTED); y += 16;
    snprintf(buf, sizeof buf, "Flujo calor tangencial: %llu (bloq %llu)",
             (unsigned long long)ui->flux.heat_along_membrane,
             (unsigned long long)ui->flux.heat_blocked_along);
    draw_text(ui, buf, x, y, 2, COL_WALL); y += 16;
    snprintf(buf, sizeof buf, "Flujo calor transversal: in=%llu out=%llu (bloq %llu)",
             (unsigned long long)ui->flux.heat_across_wall_in,
             (unsigned long long)ui->flux.heat_across_wall_out,
             (unsigned long long)ui->flux.heat_blocked_across);
    draw_text(ui, buf, x, y, 2, COL_WARN); y += 16;
    snprintf(buf, sizeof buf, "Q-Q ordinario (sin P): %llu  |  Asistido P: %llu",
             (unsigned long long)ui->flux.qq_bond_ordinary,
             (unsigned long long)ui->flux.qq_bond_template_copy);
    draw_text(ui, buf, x, y, 2, (SDL_Color){244, 114, 182, 255}); y += 22;

    if (ui->show_details) {
        draw_text(ui, "DETALLES AVANZADOS", x, y, 1, COL_ACCENT); y += 18;
        snprintf(buf, sizeof buf, "Elegibles Q-Q ord=%llu  con P=%llu",
                 (unsigned long long)ui->flux.ordinary_qq_eligible_pairs,
                 (unsigned long long)ui->flux.template_qq_eligible_pairs);
        draw_text(ui, buf, x, y, 2, COL_MUTED); y += 16;
        snprintf(buf, sizeof buf, "Carga bloq tang=%llu  compartida=%llu",
                 (unsigned long long)ui->flux.charge_blocked_along,
                 (unsigned long long)ui->world.counters.charge_shared);
        draw_text(ui, buf, x, y, 2, COL_MUTED); y += 16;
        snprintf(buf, sizeof buf, "Enlaces form=%llu  romp=%llu  mov=%llu",
                 (unsigned long long)ui->world.counters.bond_form,
                 (unsigned long long)ui->world.counters.bond_break,
                 (unsigned long long)ui->world.counters.moves);
        draw_text(ui, buf, x, y, 2, COL_MUTED); y += 16;
        snprintf(buf, sizeof buf, "Copia int=%llu ok=%llu rej_tpl=%llu rej_e=%llu",
                 (unsigned long long)ui->world.counters.copy_attempts,
                 (unsigned long long)ui->world.counters.copy_success,
                 (unsigned long long)ui->world.counters.copy_rej_template,
                 (unsigned long long)ui->world.counters.copy_rej_energy);
        draw_text(ui, buf, x, y, 2, COL_MUTED); y += 16;
        snprintf(buf, sizeof buf, "Hash: %016llx", (unsigned long long)pc_hash(&ui->world));
        draw_text(ui, buf, x, y, 2, COL_MUTED); y += 22;
    }

    /* Selected particle inspector */
    draw_text(ui, "INSPECTOR DE PARTICULA", x, y, 1, COL_ACCENT); y += 18;
    if (ui->selected >= 0 && (size_t)ui->selected < ui->world.count) {
        int sx = ui->selected % ui->world.width;
        int sy = ui->selected / ui->world.width;
        const PcSite *s = &ui->world.sites[ui->selected];
        uint8_t reg = ui->region_map ? ui->region_map[ui->selected] : PC_REG_UNKNOWN;
        const char *rn = reg == PC_REG_INTERIOR ? "interior"
                       : reg == PC_REG_WALL ? "pared"
                       : reg == PC_REG_PERIODIC ? "periodico" : "exterior";
        snprintf(buf, sizeof buf, "(%d,%d) %s  |  region: %s", sx, sy, TYPE_DESC[s->type], rn);
        draw_text(ui, buf, x, y, 2, COL_TEXT); y += 16;
        snprintf(buf, sizeof buf, "Orient=%u  calor=%u  carga=%u  interna=%u",
                 s->orient, s->heat, s->charge, pc_internal(s->type));
        draw_text(ui, buf, x, y, 2, COL_MUTED); y += 16;
        snprintf(buf, sizeof buf, "Brazos N:%u E:%u S:%u W:%u  enlaces=0x%x",
                 pc_arms(s->type, s->orient, 0), pc_arms(s->type, s->orient, 1),
                 pc_arms(s->type, s->orient, 2), pc_arms(s->type, s->orient, 3),
                 s->bonds & PC_BONDS_MASK);
        draw_text(ui, buf, x, y, 2, COL_MUTED); y += 16;
        if (s->type == PC_X || s->type == PC_Y)
            draw_text(ui, "Nota: atenua calor solo con otro X/Y enlazado.", x, y, 2, COL_WALL);
        else if (s->type == PC_Q)
            draw_text(ui, "Nota: enlaza Q-Q ordinario (2<->2) o con P (1<->3).", x, y, 2, COL_WARN);
        else if (s->type == PC_Z || s->type == PC_W)
            draw_text(ui, "Nota: ciclo Z+3c->W+1q; W->Z+2c (disipativo).", x, y, 2, COL_WARN);
    } else {
        draw_text(ui, "Haz clic en un sitio del mapa para inspeccionar.", x, y, 2, COL_MUTED);
    }

    /* Footer note */
    draw_text(ui, "Materia abstracta: no son organismos vivos ni metabolismo autonomo.",
              12.0f, (float)win_h - 24.0f, 2, COL_MUTED);
    if (ui->status_until > SDL_GetTicks()) {
        draw_text(ui, ui->status_msg, ui->map_rect.x + 8.0f, (float)win_h - 24.0f, 2, COL_WARN);
    } else {
        draw_text(ui, SCENARIOS[ui->scenario].summary,
                  ui->map_rect.x + 390.0f, (float)win_h - 24.0f, 2, COL_ACCENT);
    }
}

static void render_help(PcUi *ui, int win_w, int win_h) {
    SDL_FRect box = {(float)win_w * 0.14f, (float)win_h * 0.14f,
                     (float)win_w * 0.72f, (float)win_h * 0.72f};
    fill_rect(ui->renderer, box, (SDL_Color){12, 18, 28, 248});
    stroke_rect(ui->renderer, box, COL_ACCENT);
    float x = box.x + 22.0f, y = box.y + 18.0f;
    draw_text(ui, "PCWorld — Leyenda y ayuda contextual (Fase 24)", x, y, 1, COL_ACCENT); y += 26;
    draw_text(ui, "X (cian, barra): membrana recta, valencia 2. Y (turquesa, cuadro): esquina.", x, y, 2, COL_TEXT); y += 18;
    draw_text(ui, "Z (ambar, circulo): almacen baja energia. W (rosa, circulo): isomero alta energia.", x, y, 2, COL_TEXT); y += 18;
    draw_text(ui, "P (violeta, borde): plantilla. Q (magenta): complemento (enlaza con P y Q).", x, y, 2, COL_TEXT); y += 24;
    draw_text(ui, "Enlaces gruesos: fuerte 1<->3 (peso 3). Finos: debil 2<->2 (peso 1).", x, y, 2, COL_WALL); y += 18;
    draw_text(ui, "Atajos: Espacio pausa | -> paso | +/- velocidad | 1-5 vistas | F encuadrar", x, y, 2, COL_MUTED); y += 18;
    draw_text(ui, "S guardar (PC23) | L cargar | D detalles avanzados | R reiniciar | H ayuda", x, y, 2, COL_MUTED); y += 24;
    draw_text(ui, "LIMITES CIENTIFICOS VERIFICADOS:", x, y, 1, COL_WARN); y += 20;
    draw_text(ui, "- membrane_pair atenua conduccion TANGENCIAL entre X/Y enlazados, no transversal.", x, y, 2, COL_TEXT); y += 18;
    draw_text(ui, "- pc_try_bond permite enlaces Q-Q ordinarios sin plantilla P (no son copia).", x, y, 2, COL_TEXT); y += 18;
    draw_text(ui, "- cycle_membranes cuenta ciclos de grafo; enclosing_membranes exige interior real.", x, y, 2, COL_TEXT); y += 24;
    draw_text(ui, "Pulsa H, F1 o Esc para cerrar.", x, y, 2, COL_ACCENT);
}

static void render_frame(PcUi *ui) {
    int win_w = 0, win_h = 0;
    SDL_GetWindowSize(ui->window, &win_w, &win_h);
    layout_ui(ui, win_w, win_h);
    SDL_SetRenderDrawColor(ui->renderer, COL_BG.r, COL_BG.g, COL_BG.b, 255);
    SDL_RenderClear(ui->renderer);

    /* Top bar */
    fill_rect(ui->renderer, (SDL_FRect){0, 0, (float)win_w, 48.0f}, COL_PANEL);
    stroke_rect(ui->renderer, (SDL_FRect){0, 0, (float)win_w, 48.0f}, COL_BORDER);
    draw_button(ui, ui->btn_pause, ui->paused ? "Seguir" : "Pausa", !ui->paused);
    draw_button(ui, ui->btn_step, "Paso", false);
    draw_button(ui, ui->btn_reset, "Reiniciar", false);
    for (int v = 0; v < 5; ++v) draw_button(ui, ui->btn_view[v], VIEW_NAME[v], ui->view == v);
    draw_button(ui, ui->btn_save, "Guardar", false);
    draw_button(ui, ui->btn_load, "Cargar", false);
    draw_button(ui, ui->btn_details, "Detalles", ui->show_details);
    draw_button(ui, ui->btn_help, "Ayuda", ui->show_help);

    render_world(ui);
    render_panel(ui, win_w, win_h);
    if (ui->show_help) render_help(ui, win_w, win_h);
    SDL_RenderPresent(ui->renderer);
}

static PcScenarioId parse_scenario(const char *s) {
    if (!s) return PC_SC_RING;
    for (int i = 0; i < 6; ++i)
        if (strcmp(s, SCENARIOS[i].id) == 0) return (PcScenarioId)i;
    return PC_SC_RING;
}

static bool save_bmp(SDL_Renderer *r, const char *path) {
    SDL_Surface *surf = SDL_RenderReadPixels(r, NULL);
    if (!surf) return false;
    bool ok = SDL_SaveBMP(surf, path);
    SDL_DestroySurface(surf);
    return ok;
}

int main(int argc, char **argv) {
    const char *sc_arg = "anillo";
    const char *screenshot = NULL;
    int max_frames = 0;
    uint64_t seed = 5;
    int init_view = 0;
    bool init_details = false;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--scenario") == 0 && i + 1 < argc) sc_arg = argv[++i];
        else if (strcmp(argv[i], "--seed") == 0 && i + 1 < argc) seed = strtoull(argv[++i], NULL, 10);
        else if (strcmp(argv[i], "--view") == 0 && i + 1 < argc) init_view = atoi(argv[++i]);
        else if (strcmp(argv[i], "--details") == 0) init_details = true;
        else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) max_frames = atoi(argv[++i]);
        else if (strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) screenshot = argv[++i];
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "pc-ui: SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    PcUi ui;
    memset(&ui, 0, sizeof ui);
    ui.speed = 1;
    ui.view = (init_view >= 0 && init_view < 5) ? init_view : 0;
    ui.show_details = init_details;
    ui.selected = -1;
    ui.window = SDL_CreateWindow("PCWorld — Laboratorio de Vida Artificial (Fase 24)",
                                 1320, 820, SDL_WINDOW_RESIZABLE);
    if (!ui.window) {
        fprintf(stderr, "pc-ui: SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_SetWindowMinimumSize(ui.window, 860, 580);
    ui.renderer = SDL_CreateRenderer(ui.window, NULL);
    if (!ui.renderer) {
        fprintf(stderr, "pc-ui: SDL_CreateRenderer failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(ui.window);
        SDL_Quit();
        return 1;
    }
    open_fonts(&ui);
    life_camera_init(&ui.cam, 12, 58, 960, 720, 4.0, 96.0);
    load_scenario(&ui, parse_scenario(sc_arg), seed);

    int frames = 0;
    uint64_t last_step = SDL_GetTicks();
    while (!ui.should_quit) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) ui.should_quit = true;
            else if (ev.type == SDL_EVENT_KEY_DOWN) {
                SDL_Keycode k = ev.key.key;
                if (k == SDLK_ESCAPE) {
                    if (ui.show_help) ui.show_help = false;
                    else ui.should_quit = true;
                } else if (k == SDLK_SPACE) ui.paused = !ui.paused;
                else if (k == SDLK_RIGHT) step_once(&ui);
                else if (k == SDLK_R) load_scenario(&ui, ui.scenario, ui.seed);
                else if (k == SDLK_F) life_camera_fit(&ui.cam, (uint32_t)ui.world.width, (uint32_t)ui.world.height);
                else if (k == SDLK_D) ui.show_details = !ui.show_details;
                else if (k == SDLK_H || k == SDLK_F1) ui.show_help = !ui.show_help;
                else if (k == SDLK_PLUS || k == SDLK_EQUALS) { if (ui.speed < 16) ui.speed *= 2; }
                else if (k == SDLK_MINUS) { if (ui.speed > 1) ui.speed /= 2; }
                else if (k >= SDLK_1 && k <= SDLK_5) ui.view = (int)(k - SDLK_1);
                else if (k == SDLK_S) {
                    set_status(&ui, pc_save(&ui.world, "pc-ui-save.pcsave")
                                        ? "Guardado pc-ui-save.pcsave (PC23)"
                                        : "No se pudo guardar");
                } else if (k == SDLK_L) {
                    PcWorld tmp;
                    if (pc_load(&tmp, "pc-ui-save.pcsave")) {
                        pc_world_free(&ui.world);
                        ui.world = tmp;
                        memset(&ui.flux, 0, sizeof ui.flux);
                        life_camera_fit(&ui.cam, (uint32_t)ui.world.width, (uint32_t)ui.world.height);
                        refresh_metrics(&ui);
                        set_status(&ui, "Cargado pc-ui-save.pcsave");
                    } else set_status(&ui, "No se pudo cargar pc-ui-save.pcsave");
                }
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                float mx = ev.button.x, my = ev.button.y;
                if (point_in(ui.btn_pause, mx, my)) ui.paused = !ui.paused;
                else if (point_in(ui.btn_step, mx, my)) step_once(&ui);
                else if (point_in(ui.btn_reset, mx, my)) load_scenario(&ui, ui.scenario, ui.seed);
                else if (point_in(ui.btn_details, mx, my)) ui.show_details = !ui.show_details;
                else if (point_in(ui.btn_help, mx, my)) ui.show_help = !ui.show_help;
                else if (point_in(ui.btn_save, mx, my)) {
                    set_status(&ui, pc_save(&ui.world, "pc-ui-save.pcsave")
                                        ? "Guardado pc-ui-save.pcsave (PC23)"
                                        : "No se pudo guardar");
                } else if (point_in(ui.btn_load, mx, my)) {
                    PcWorld tmp;
                    if (pc_load(&tmp, "pc-ui-save.pcsave")) {
                        pc_world_free(&ui.world);
                        ui.world = tmp;
                        memset(&ui.flux, 0, sizeof ui.flux);
                        life_camera_fit(&ui.cam, (uint32_t)ui.world.width, (uint32_t)ui.world.height);
                        refresh_metrics(&ui);
                        set_status(&ui, "Cargado pc-ui-save.pcsave");
                    } else set_status(&ui, "No se pudo cargar");
                } else {
                    bool hit = false;
                    for (int v = 0; v < 5; ++v) {
                        if (point_in(ui.btn_view[v], mx, my)) { ui.view = v; hit = true; break; }
                    }
                    for (int i = 0; i < 6 && !hit; ++i) {
                        if (point_in(ui.btn_sc[i], mx, my)) {
                            load_scenario(&ui, (PcScenarioId)i, ui.seed);
                            hit = true; break;
                        }
                    }
                    if (!hit && point_in(ui.map_rect, mx, my)) {
                        ui.dragging = true;
                        ui.down_x = ui.drag_x = mx;
                        ui.down_y = ui.drag_y = my;
                    }
                }
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP) {
                if (ui.dragging) {
                    float dx = ev.button.x - ui.down_x;
                    float dy = ev.button.y - ui.down_y;
                    if (fabsf(dx) < 5.0f && fabsf(dy) < 5.0f) {
                        size_t idx = 0;
                        if (life_camera_hit(&ui.cam, (uint32_t)ui.world.width,
                                            (uint32_t)ui.world.height,
                                            ev.button.x, ev.button.y, &idx))
                            ui.selected = (int)idx;
                        else ui.selected = -1;
                    }
                    ui.dragging = false;
                }
            } else if (ev.type == SDL_EVENT_MOUSE_MOTION && ui.dragging) {
                life_camera_pan_pixels(&ui.cam, ev.motion.x - ui.drag_x,
                                       ev.motion.y - ui.drag_y);
                ui.drag_x = ev.motion.x;
                ui.drag_y = ev.motion.y;
            } else if (ev.type == SDL_EVENT_MOUSE_WHEEL) {
                float mx = 0, my = 0;
                SDL_GetMouseState(&mx, &my);
                double factor = ev.wheel.y > 0 ? 1.15 : 0.87;
                life_camera_zoom_at(&ui.cam, factor, mx, my);
            }
        }
        if (!ui.paused) {
            uint64_t now = SDL_GetTicks();
            uint64_t interval = (uint64_t)(220 / (ui.speed > 0 ? ui.speed : 1));
            if (now - last_step >= interval) {
                step_once(&ui);
                last_step = now;
            }
        }
        render_frame(&ui);
        ++frames;
        if (max_frames > 0 && frames >= max_frames) {
            if (screenshot) (void)save_bmp(ui.renderer, screenshot);
            break;
        }
        SDL_Delay(16);
    }

    free(ui.region_map);
    pc_world_free(&ui.world);
    close_fonts(&ui);
    SDL_DestroyRenderer(ui.renderer);
    SDL_DestroyWindow(ui.window);
    SDL_Quit();
    return 0;
}
