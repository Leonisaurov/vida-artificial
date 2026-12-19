/* Unified graphical launcher for Vida Artificial Laboratory (phase 24).
   Provides a single accessible entry point to select any of the three
   independent engines (LifeWorld, AltWorld, PCWorld) and distinguishes
   clearly between Aprendizaje guiado (designed demos) and Universo
   experimental (dispersed matter and free configuration). */
#include <SDL3/SDL.h>
#ifdef LIFE_TTF
#include <SDL3_ttf/SDL_ttf.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *id;
    const char *name;
    const char *binary;
    const char *tagline;
    const char *physics;
    const char *phenomena;
    const char *limits;
    SDL_Color accent;
    const char *guided_label;
    const char *guided_args;
    const char *exp_label;
    const char *exp_args;
} UniverseCard;

static const UniverseCard UNIVERSES[3] = {
    {
        "life", "LifeWorld (Referencia estable)", "life-sim",
        "Cuadricula 2D con materia A/B/C/D, calor entero y enlaces.",
        "Fisica: conservacion exacta, quimica extendida (D), carga util, paredes termicas, reservorio y entorno espacial.",
        "Investiga: difusion, enlaces, compartimentos, balance energetico, seguimiento de fragmentos y controles disenados.",
        "Limite: replicante R y copia estructural solo existen como mecanismos programados.",
        {56, 189, 248, 255},
        "Guiado: primeros pasos", "--scenario primeros-pasos",
        "Experimental: quimica extendida", "--scenario experimental-integrado"
    },
    {
        "alt", "AltWorld (Direccional y ramificado)", "alt-ui",
        "Particulas con 4 orientaciones, brazos y afinidades direccionales.",
        "Fisica: potencial de enlace, quimica ramificada (valencia 4), estado quimico excitado y observador temporal.",
        "Investiga: selectividad quimica, autoensamblaje local, captacion A/B/C y censo de configuraciones realizables.",
        "Limite: no conserva una configuracion objetivo durante el recambio ni tiene herencia.",
        {167, 139, 250, 255},
        "Guiado: energia quimica", "--scenario 1",
        "Experimental: universo disperso", "--scenario 0 --mode D --size 48 --seed 3"
    },
    {
        "pc", "PCWorld (Protocelulas abstractas)", "pc-ui",
        "Materia X/Y (membrana), Z/W (ciclo) y P/Q (plantilla/complemento).",
        "Fisica: enlaces locales, atenuacion tangencial X/Y, almacen disipativo Z<->W y auditoria tangencial vs transversal.",
        "Investiga: fronteras cerradas frente a ciclos de grafo, flujo termico y Q-Q ordinario frente a asistido por P.",
        "Limite: sin compartimentos ni copia Q-Q espontaneos; membrane_pair no bloquea flujo transversal.",
        {34, 211, 238, 255},
        "Guiado: anillo hueco", "--scenario anillo",
        "Experimental: materia dispersa", "--scenario disperso"
    }
};

typedef struct {
    SDL_Window *window;
    SDL_Renderer *renderer;
    int selected;   /* 0=life, 1=alt, 2=pc */
    int mode;       /* 0=Aprendizaje guiado, 1=Universo experimental */
    bool should_quit;
    bool launch_requested;
    SDL_FRect btn_mode[2];
    SDL_FRect card_rect[3];
    SDL_FRect btn_launch;
    SDL_FRect btn_quit;
#ifdef LIFE_TTF
    TTF_Font *font, *bold, *small, *title;
#endif
} LabUi;

static const SDL_Color BG     = {9, 13, 20, 255};
static const SDL_Color PANEL  = {15, 22, 33, 255};
static const SDL_Color CARD   = {20, 29, 43, 255};
static const SDL_Color BORDER = {44, 62, 84, 255};
static const SDL_Color TEXT   = {233, 240, 249, 255};
static const SDL_Color MUTED  = {151, 169, 192, 255};
static const SDL_Color WARN   = {251, 191, 36, 255};

static void open_fonts(LabUi *ui) {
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
    for (size_t i = 0; i < 4 && !ui->font; ++i) ui->font = TTF_OpenFont(reg[i], 13.5f);
    for (size_t i = 0; i < 4 && !ui->small; ++i) ui->small = TTF_OpenFont(reg[i], 12.0f);
    for (size_t i = 0; i < 4 && !ui->bold; ++i) ui->bold = TTF_OpenFont(bld[i], 16.0f);
    for (size_t i = 0; i < 4 && !ui->title; ++i) ui->title = TTF_OpenFont(bld[i], 24.0f);
    if (!ui->font) ui->font = ui->bold;
    if (!ui->small) ui->small = ui->font;
    if (!ui->bold) ui->bold = ui->font;
    if (!ui->title) ui->title = ui->bold;
#else
    (void)ui;
#endif
}

static void close_fonts(LabUi *ui) {
#ifdef LIFE_TTF
    if (ui->title && ui->title != ui->bold) TTF_CloseFont(ui->title);
    if (ui->small && ui->small != ui->font) TTF_CloseFont(ui->small);
    if (ui->font && ui->font != ui->bold) TTF_CloseFont(ui->font);
    if (ui->bold) TTF_CloseFont(ui->bold);
    ui->font = ui->bold = ui->small = ui->title = NULL;
#else
    (void)ui;
#endif
}

static void draw_text(LabUi *ui, const char *txt, float x, float y, int style, SDL_Color col) {
    if (!txt || !*txt) return;
#ifdef LIFE_TTF
    TTF_Font *f = style == 2 ? ui->title : style == 1 ? ui->bold : style == 3 ? ui->small : ui->font;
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

static void fill_rc(SDL_Renderer *r, SDL_FRect rc, SDL_Color c) {
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    SDL_RenderFillRect(r, &rc);
}
static float draw_wrapped(LabUi *ui, const char *txt, float x, float y, float max_w,
                          int style, SDL_Color col) {
    if (!txt || !*txt) return 0.0f;
#ifdef LIFE_TTF
    TTF_Font *f = style == 2 ? ui->title : style == 1 ? ui->bold : style == 3 ? ui->small : ui->font;
    if (f) {
        SDL_Surface *s = TTF_RenderText_Blended_Wrapped(f, txt, strlen(txt), col, (int)max_w);
        if (s) {
            float sh = (float)s->h;
            SDL_Texture *t = SDL_CreateTextureFromSurface(ui->renderer, s);
            if (t) {
                SDL_FRect dst = {x, y, (float)s->w, sh};
                SDL_RenderTexture(ui->renderer, t, NULL, &dst);
                SDL_DestroyTexture(t);
            }
            SDL_DestroySurface(s);
            return sh;
        }
    }
#endif
    draw_text(ui, txt, x, y, style, col);
    return 18.0f;
}

static void stroke_rc(SDL_Renderer *r, SDL_FRect rc, SDL_Color c) {
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    SDL_RenderRect(r, &rc);
}

static bool hit_rc(SDL_FRect rc, float x, float y) {
    return x >= rc.x && x <= rc.x + rc.w && y >= rc.y && y <= rc.y + rc.h;
}

static void layout(LabUi *ui, int w, int h) {
    float pad = 28.0f;
    float mode_w = 240.0f;
    ui->btn_mode[0] = (SDL_FRect){pad, 112.0f, mode_w, 38.0f};
    ui->btn_mode[1] = (SDL_FRect){pad + mode_w + 12.0f, 112.0f, mode_w, 38.0f};
    float cw = ((float)w - pad * 2.0f - 24.0f) / 3.0f;
    float ch = (float)h - 320.0f;
    if (ch < 220.0f) ch = 220.0f;
    for (int i = 0; i < 3; ++i) {
        ui->card_rect[i] = (SDL_FRect){pad + (float)i * (cw + 12.0f), 174.0f, cw, ch};
    }
    ui->btn_launch = (SDL_FRect){(float)w - pad - 240.0f, (float)h - 86.0f, 240.0f, 44.0f};
    ui->btn_quit   = (SDL_FRect){pad, (float)h - 86.0f, 120.0f, 44.0f};
}

static void build_command(const char *argv0, int sel, int mode, char *out, size_t cap) {
    const char *slash = argv0 ? strrchr(argv0, '/') : NULL;
    size_t dir_len = slash ? (size_t)(slash - argv0 + 1) : 0;
    const UniverseCard *u = &UNIVERSES[sel];
    const char *args = mode == 0 ? u->guided_args : u->exp_args;
    if (dir_len > 0 && dir_len < cap - 32) {
        snprintf(out, cap, "%.*s%s %s", (int)dir_len, argv0, u->binary, args);
    } else {
        snprintf(out, cap, "./%s %s", u->binary, args);
    }
}

static void render(LabUi *ui) {
    int w = 0, h = 0;
    SDL_GetWindowSize(ui->window, &w, &h);
    layout(ui, w, h);
    SDL_SetRenderDrawColor(ui->renderer, BG.r, BG.g, BG.b, 255);
    SDL_RenderClear(ui->renderer);

    /* Header */
    fill_rc(ui->renderer, (SDL_FRect){0, 0, (float)w, 92.0f}, PANEL);
    stroke_rc(ui->renderer, (SDL_FRect){0, 0, (float)w, 92.0f}, BORDER);
    draw_text(ui, "Laboratorio de Vida Artificial", 28.0f, 18.0f, 2, TEXT);
    draw_text(ui, "Tres motores independientes y reproducibles en C17 + SDL3. "
                  "Ninguno declara aparicion espontanea de vida ni evolucion.",
              28.0f, 54.0f, 0, MUTED);

    /* Mode selector */
    for (int m = 0; m < 2; ++m) {
        bool act = ui->mode == m;
        fill_rc(ui->renderer, ui->btn_mode[m], act ? (SDL_Color){28, 58, 88, 255} : CARD);
        stroke_rc(ui->renderer, ui->btn_mode[m], act ? UNIVERSES[ui->selected].accent : BORDER);
        draw_text(ui, m == 0 ? "1. Aprendizaje guiado" : "2. Universo experimental",
                  ui->btn_mode[m].x + 16.0f, ui->btn_mode[m].y + 10.0f, act ? 1 : 0,
                  act ? TEXT : MUTED);
    }
    draw_text(ui, ui->mode == 0
                  ? "Demostraciones disenadas con semilla fija para entender cada mecanismo."
                  : "Materia dispersa sin estructuras iniciales ni plantillas disenadas.",
              542.0f, 122.0f, 3, MUTED);

    /* Universe cards */
    for (int i = 0; i < 3; ++i) {
        const UniverseCard *u = &UNIVERSES[i];
        bool act = ui->selected == i;
        SDL_FRect rc = ui->card_rect[i];
        fill_rc(ui->renderer, rc, act ? (SDL_Color){24, 37, 56, 255} : CARD);
        stroke_rc(ui->renderer, rc, act ? u->accent : BORDER);
        fill_rc(ui->renderer, (SDL_FRect){rc.x, rc.y, rc.w, 6.0f}, u->accent);
        float tx = rc.x + 16.0f, ty = rc.y + 22.0f;
        float tw = rc.w - 32.0f;
        draw_text(ui, u->name, tx, ty, 1, TEXT); ty += 28;
        ty += draw_wrapped(ui, u->tagline, tx, ty, tw, 3, u->accent) + 12.0f;
        ty += draw_wrapped(ui, u->physics, tx, ty, tw, 3, TEXT) + 12.0f;
        ty += draw_wrapped(ui, u->phenomena, tx, ty, tw, 3, MUTED) + 12.0f;
        ty += draw_wrapped(ui, u->limits, tx, ty, tw, 3, WARN) + 10.0f;
        draw_text(ui, ui->mode == 0 ? u->guided_label : u->exp_label,
                  tx, rc.y + rc.h - 36.0f, 0, act ? TEXT : MUTED);
    }

    /* Footer controls */
    char cmd[512];
    build_command("build-linux/lab-ui", ui->selected, ui->mode, cmd, sizeof cmd);
    draw_text(ui, "Ejecutable seleccionado:", 170.0f, (float)h - 78.0f, 3, MUTED);
    draw_text(ui, cmd, 170.0f, (float)h - 60.0f, 3, TEXT);

    fill_rc(ui->renderer, ui->btn_quit, CARD);
    stroke_rc(ui->renderer, ui->btn_quit, BORDER);
    draw_text(ui, "Salir (Esc)", ui->btn_quit.x + 22.0f, ui->btn_quit.y + 13.0f, 0, MUTED);

    fill_rc(ui->renderer, ui->btn_launch, (SDL_Color){22, 78, 112, 255});
    stroke_rc(ui->renderer, ui->btn_launch, UNIVERSES[ui->selected].accent);
    draw_text(ui, "Abrir universo (Enter)", ui->btn_launch.x + 30.0f, ui->btn_launch.y + 13.0f, 1, TEXT);

    draw_text(ui, "Atajos: Tab / flechas cambian universo | M cambia modo | Enter abre | Esc sale",
              28.0f, (float)h - 26.0f, 3, MUTED);

    SDL_RenderPresent(ui->renderer);
}

static bool save_bmp(SDL_Renderer *r, const char *path) {
    SDL_Surface *s = SDL_RenderReadPixels(r, NULL);
    if (!s) return false;
    bool ok = SDL_SaveBMP(s, path);
    SDL_DestroySurface(s);
    return ok;
}

int main(int argc, char **argv) {
    const char *screenshot = NULL;
    int max_frames = 0;
    bool print_cmd = false;
    int init_sel = 0, init_mode = 0;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--universe") == 0 && i + 1 < argc) {
            const char *u = argv[++i];
            if (strcmp(u, "alt") == 0) init_sel = 1;
            else if (strcmp(u, "pc") == 0) init_sel = 2;
            else init_sel = 0;
        } else if (strcmp(argv[i], "--mode") == 0 && i + 1 < argc) {
            init_mode = (strcmp(argv[++i], "experimental") == 0) ? 1 : 0;
        } else if (strcmp(argv[i], "--print-cmd") == 0) {
            print_cmd = true;
        } else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            max_frames = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) {
            screenshot = argv[++i];
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            puts("lab-ui: selector grafico unificado para LifeWorld, AltWorld y PCWorld\n"
                 "Uso: lab-ui [--universe life|alt|pc] [--mode guided|experimental]\n"
                 "            [--print-cmd] [--frames N] [--screenshot FILE]");
            return 0;
        }
    }
    if (print_cmd) {
        char cmd[512];
        build_command(argv[0], init_sel, init_mode, cmd, sizeof cmd);
        puts(cmd);
        return 0;
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "lab-ui: SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    LabUi ui;
    memset(&ui, 0, sizeof ui);
    ui.selected = init_sel;
    ui.mode = init_mode;
    ui.window = SDL_CreateWindow("Laboratorio de Vida Artificial — Selector Unificado",
                                 1280, 680, SDL_WINDOW_RESIZABLE);
    if (!ui.window) {
        fprintf(stderr, "lab-ui: SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_SetWindowMinimumSize(ui.window, 920, 560);
    ui.renderer = SDL_CreateRenderer(ui.window, NULL);
    if (!ui.renderer) {
        SDL_DestroyWindow(ui.window);
        SDL_Quit();
        return 1;
    }
    open_fonts(&ui);

    int frames = 0;
    while (!ui.should_quit) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) ui.should_quit = true;
            else if (ev.type == SDL_EVENT_KEY_DOWN) {
                SDL_Keycode k = ev.key.key;
                if (k == SDLK_ESCAPE) ui.should_quit = true;
                else if (k == SDLK_LEFT) ui.selected = (ui.selected + 2) % 3;
                else if (k == SDLK_RIGHT || k == SDLK_TAB) ui.selected = (ui.selected + 1) % 3;
                else if (k == SDLK_M) ui.mode = 1 - ui.mode;
                else if (k == SDLK_1) ui.mode = 0;
                else if (k == SDLK_2) ui.mode = 1;
                else if (k == SDLK_RETURN || k == SDLK_SPACE) {
                    ui.launch_requested = true;
                    ui.should_quit = true;
                }
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                float mx = ev.button.x, my = ev.button.y;
                if (hit_rc(ui.btn_mode[0], mx, my)) ui.mode = 0;
                else if (hit_rc(ui.btn_mode[1], mx, my)) ui.mode = 1;
                else if (hit_rc(ui.btn_quit, mx, my)) ui.should_quit = true;
                else if (hit_rc(ui.btn_launch, mx, my)) {
                    ui.launch_requested = true;
                    ui.should_quit = true;
                } else {
                    for (int i = 0; i < 3; ++i)
                        if (hit_rc(ui.card_rect[i], mx, my)) ui.selected = i;
                }
            }
        }
        render(&ui);
        ++frames;
        if (max_frames > 0 && frames >= max_frames) {
            if (screenshot) (void)save_bmp(ui.renderer, screenshot);
            break;
        }
        SDL_Delay(16);
    }

    close_fonts(&ui);
    SDL_DestroyRenderer(ui.renderer);
    SDL_DestroyWindow(ui.window);
    SDL_Quit();

    if (ui.launch_requested) {
        char cmd[512];
        build_command(argv[0], ui.selected, ui.mode, cmd, sizeof cmd);
        printf("lab-ui: launching %s\n", cmd);
        return system(cmd);
    }
    return 0;
}
