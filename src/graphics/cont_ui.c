/* Interfaz SDL3 del universo continuo (fase 25): observacion de materia
 * microscopica, NO un tablero. Particles drawn as glowing discs with arm
 * ticks for orientation; bonds as soft lines; energy shimmer by e_therm/e_int.
 * Reuses LifeCamera (pure presentation geometry) and LiberationSans.
 * Controls: space pause, . step, +/- speed, wheel zoom, drag pan, click inspect,
 * D details (optional metrics), H help, S/L save/load CT25, R reset, Esc quit. */
#include "cont.h"
#include "life_camera.h"
#include <SDL3/SDL.h>
#ifdef LIFE_TTF
#include <SDL3_ttf/SDL_ttf.h>
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef struct {
    SDL_Window *window; SDL_Renderer *renderer; LifeCamera cam;
    ContWorld *world;
    int selected; /* particle index or -1 */
    int hover;
    bool paused, show_details, show_help, should_quit, dragging;
    float drag_x, drag_y, down_x, down_y;
    int speed; /* steps per frame 1..20 */
    char status[160]; uint64_t status_until;
    uint32_t seed; uint32_t nparticles;
    unsigned frames_run;
    const char *screenshot_path;
    SDL_FRect btn_pause, btn_step, btn_details, btn_help;
#ifdef LIFE_TTF
    TTF_Font *font, *bold, *small;
#endif
} ContUi;

static const SDL_Color COL_BG = {10, 14, 22, 255};
static const SDL_Color COL_TEXT = {231, 238, 247, 255};
static const SDL_Color COL_MUTED = {148, 166, 189, 255};
static const SDL_Color COL_ACCENT = {56, 189, 248, 255};
static const SDL_Color SP_COL[4] = {
    {56, 189, 248, 255},  /* A cian */
    {251, 191, 36, 255},  /* B ambar */
    {45, 212, 191, 255},  /* C turquesa */
    {232, 121, 249, 255}  /* D magenta */
};
static const char *SP_NAME[4] = {"A", "B", "C", "D"};

static void set_status(ContUi *ui, const char *m) {
    snprintf(ui->status, sizeof ui->status, "%s", m);
    ui->status_until = SDL_GetTicks() + 3000;
}
#ifdef LIFE_TTF
static void text(ContUi *ui, TTF_Font *f, const char *s, float x, float y, SDL_Color c) {
    if (!s || !*s) return;
    SDL_Surface *surf = TTF_RenderText_Blended(f, s, 0, c);
    if (!surf) return;
    SDL_Texture *tex = SDL_CreateTextureFromSurface(ui->renderer, surf);
    if (tex) { SDL_FRect d = {x, y, (float)surf->w, (float)surf->h}; SDL_RenderTexture(ui->renderer, tex, NULL, &d); SDL_DestroyTexture(tex); }
    SDL_DestroySurface(surf);
}
static void text_right(ContUi *ui, TTF_Font *f, const char *s, float rx, float y, SDL_Color c) {
    if (!s || !*s) return;
    SDL_Surface *surf = TTF_RenderText_Blended(f, s, 0, c);
    if (!surf) return;
    float w = (float)surf->w;
    SDL_Texture *tex = SDL_CreateTextureFromSurface(ui->renderer, surf);
    if (tex) { SDL_FRect d = {rx - w, y, w, (float)surf->h}; SDL_RenderTexture(ui->renderer, tex, NULL, &d); SDL_DestroyTexture(tex); }
    SDL_DestroySurface(surf);
}
static void open_fonts(ContUi *ui) {
    ui->font = ui->bold = ui->small = NULL;
    if (!TTF_WasInit()) TTF_Init();
    const char *reg[] = {"assets/fonts/LiberationSans-Regular.ttf", "../assets/fonts/LiberationSans-Regular.ttf", "/usr/share/fonts/TTF/LiberationSans-Regular.ttf", NULL};
    const char *bld[] = {"assets/fonts/LiberationSans-Bold.ttf", "../assets/fonts/LiberationSans-Bold.ttf", "/usr/share/fonts/TTF/LiberationSans-Bold.ttf", NULL};
    for (int i = 0; reg[i] && !ui->font; i++) ui->font = TTF_OpenFont(reg[i], 15.0f);
    for (int i = 0; reg[i] && !ui->small; i++) ui->small = TTF_OpenFont(reg[i], 12.0f);
    for (int i = 0; bld[i] && !ui->bold; i++) ui->bold = TTF_OpenFont(bld[i], 17.0f);
    if (!ui->small) ui->small = ui->font;
}
#endif

static void pal(float t, SDL_Color *c) { /* calor: azul -> rojo */
    if (t < 0) t = 0; if (t > 1) t = 1;
    c->r = (Uint8)(40 + 215 * t); c->g = (Uint8)(90 + 90 * (1 - (t > 0.5 ? (t - 0.5) * 2 : t)));
    c->b = (Uint8)(220 - 180 * t); c->a = 255;
}

static int pick(ContUi *ui, double wx, double wy) {
    int best = -1; double bd = 1e18;
    ContWorld *w = ui->world;
    for (uint32_t i = 0; i < w->n; i++) {
        double dx = (double)w->p[i].x - wx, dy = (double)w->p[i].y - wy;
        /* consider wrap copies */
        double W = w->cfg.width, H = w->cfg.height;
        double cand[3][2] = {{dx, dy}, {dx - W, dy}, {dx + W, dy}};
        for (int k = 0; k < 3; k++) { double d = cand[k][0] * cand[k][0] + cand[k][1] * cand[k][1]; if (d < bd) { bd = d; best = (int)i; } }
        (void)H;
    }
    double thresh = 14.0 / (ui->cam.scale > 0 ? ui->cam.scale : 1);
    return (best >= 0 && bd <= thresh * thresh) ? best : -1;
}

static void draw(ContUi *ui) {
    ContWorld *w = ui->world;
    SDL_SetRenderDrawColor(ui->renderer, COL_BG.r, COL_BG.g, COL_BG.b, 255);
    SDL_RenderClear(ui->renderer);
    int vw = 0, vh = 0; SDL_GetRenderOutputSize(ui->renderer, &vw, &vh);
    double scale = ui->cam.scale;
    /* enlaces primero (bajo las particulas) */
    for (uint32_t i = 0; i < w->n_bonds; i++) {
        ContBond *b = &w->bonds[i];
        if (b->a >= w->n || b->b >= w->n) continue;
        double ax, ay, bx, by;
        life_camera_world_to_screen(&ui->cam, w->p[b->a].x, w->p[b->a].y, &ax, &ay);
        life_camera_world_to_screen(&ui->cam, w->p[b->b].x, w->p[b->b].y, &bx, &by);
        /* copias periodicas para el salto de borde: dibuja el par mas cercano */
        double bestd = 1e18; double ox = 0, oy = 0;
        for (int oxi = -1; oxi <= 1; oxi++) for (int oyi = -1; oyi <= 1; oyi++) {
            double tx, ty;
            life_camera_world_to_screen(&ui->cam, w->p[b->b].x + oxi * w->cfg.width, w->p[b->b].y + oyi * w->cfg.height, &tx, &ty);
            double d = (tx - ax) * (tx - ax) + (ty - ay) * (ty - ay);
            if (d < bestd) { bestd = d; ox = tx - ax; oy = ty - ay; }
        }
        (void)bx; (void)by;
        SDL_Color lc = {120, 180, 230, 200};
        SDL_SetRenderDrawColor(ui->renderer, lc.r, lc.g, lc.b, lc.a);
        SDL_RenderLine(ui->renderer, (float)ax, (float)ay, (float)(ax + ox), (float)(ay + oy));
    }
    /* particulas */
    for (uint32_t i = 0; i < w->n; i++) {
        ContParticle *p = &w->p[i];
        double sx, sy;
        life_camera_world_to_screen(&ui->cam, p->x, p->y, &sx, &sy);
        for (int oxi = -1; oxi <= 1; oxi++) for (int oyi = -1; oyi <= 1; oyi++) {
            double tx, ty;
            life_camera_world_to_screen(&ui->cam, p->x + oxi * w->cfg.width, p->y + oyi * w->cfg.height, &tx, &ty);
            if (tx < -40 || ty < -40 || tx > vw + 40 || ty > vh + 40) continue;
            float rr = (float)(p->radius * scale);
            if (rr < 2) rr = 2;
            SDL_Color base = SP_COL[p->species & 3];
            if ((int)i == ui->selected) base = (SDL_Color){255, 255, 255, 255};
            else if ((int)i == ui->hover) base = (SDL_Color){200, 230, 255, 255};
            /* halo termico sutil (disco, no cuadrado) */
            float th = p->e_therm / 3.0f; if (th > 1) th = 1;
            if (th > 0.05f) {
                SDL_Color hc; pal(th, &hc);
                SDL_SetRenderDrawColor(ui->renderer, hc.r, hc.g, hc.b, 80);
                float hr = rr * 1.9f;
                for (float dy2 = -hr; dy2 <= hr; dy2 += (hr > 12 ? 2.0f : 1.0f)) {
                    float dx2 = sqrtf(hr * hr - dy2 * dy2);
                    SDL_RenderLine(ui->renderer, (float)(tx - dx2), (float)(ty + dy2), (float)(tx + dx2), (float)(ty + dy2));
                }
            }
            SDL_SetRenderDrawColor(ui->renderer, base.r, base.g, base.b, 255);
            for (float dy2 = -rr; dy2 <= rr; dy2 += (rr > 12 ? 2.0f : 1.0f)) {
                float dx2 = sqrtf(rr * rr - dy2 * dy2);
                SDL_RenderLine(ui->renderer, (float)(tx - dx2), (float)(ty + dy2), (float)(tx + dx2), (float)(ty + dy2));
            }
            /* brazo de orientacion (tick) */
            if (scale > 0.35) {
                float tl = rr * 1.8f;
                float dx = cosf(p->theta) * tl, dy = sinf(p->theta) * tl;
                SDL_SetRenderDrawColor(ui->renderer, 230, 238, 247, 220);
                SDL_RenderLine(ui->renderer, (float)tx, (float)ty, (float)(tx + dx), (float)(ty + dy));
            }
            if ((int)i == ui->selected) {
                SDL_SetRenderDrawColor(ui->renderer, 255, 255, 255, 255);
                SDL_FRect ring = {(float)(tx - rr - 3), (float)(ty - rr - 3), (rr + 3) * 2, (rr + 3) * 2};
                SDL_RenderRect(ui->renderer, &ring);
            }
        }
        (void)sx; (void)sy;
    }
#ifdef LIFE_TTF
    char buf[256];
    float y = 12;
    text(ui, ui->bold, "Universo continuo", 16, y, COL_TEXT); y += 30;
    text(ui, ui->small, "Materia libre en espacio continuo — sin cuadricula. Enlaces = afinidades locales; no hay organismos programados.", 16, y, COL_MUTED); y += 22;
    snprintf(buf, sizeof buf, "paso %llu  ·  particulas %u  ·  enlaces %u  %s", (unsigned long long)w->step, w->n, w->n_bonds, ui->paused ? " · PAUSA" : "");
    text(ui, ui->font, buf, 16, y, COL_TEXT); y += 24;
    /* controles (chips) */
    const char *labs[4] = {ui->paused ? "Reanudar" : "Pausar", "Paso", "Detalles", "Ayuda"};
    float cx = 16;
    SDL_FRect *btns[4] = {&ui->btn_pause, &ui->btn_step, &ui->btn_details, &ui->btn_help};
    for (int i = 0; i < 4; i++) {
        float bw = (float)(TTF_GetStringSize(ui->font, labs[i], 0, NULL, NULL) + 24);
        if (i == 0) bw = 110; if (i == 1) bw = 80; if (i == 2) bw = 96; if (i == 3) bw = 80;
        SDL_FRect r = {cx, y, bw, 30};
        *btns[i] = r;
        SDL_Color bc = (i == 2 && ui->show_details) || (i == 3 && ui->show_help) ? COL_ACCENT : (SDL_Color){44, 62, 84, 255};
        SDL_SetRenderDrawColor(ui->renderer, bc.r, bc.g, bc.b, 255);
        SDL_RenderFillRect(ui->renderer, &r);
        text(ui, ui->font, labs[i], cx + 12, y + 5, COL_TEXT);
        cx += bw + 10;
    }
    y += 44;
    if (ui->selected >= 0 && ui->selected < (int)w->n) {
        ContParticle *p = &w->p[ui->selected];
        snprintf(buf, sizeof buf, "Particula #%u (%s): pos (%.1f, %.1f) vel (%.2f, %.2f) energia interna %.2f calor %.2f enlaces %u",
                 p->id, SP_NAME[p->species & 3], p->x, p->y, p->vx, p->vy, p->e_int, p->e_therm, p->valence_used);
        text(ui, ui->font, buf, 16, y, COL_ACCENT); y += 22;
    }
    if (ui->show_details) {
        ContAudit au; cont_audit(w, &au);
        snprintf(buf, sizeof buf, "Detalles (opcionales): grupos %u (mayor %u) · reacciones %u · formados %u rotos %u", au.n_clusters, au.largest_cluster, au.n_reactions, au.bonds_formed, au.bonds_broken);
        text(ui, ui->small, buf, 16, y, COL_MUTED); y += 18;
        snprintf(buf, sizeof buf, "Energia: cin %.2f pot %.2f int %.2f term %.2f | deriva %.4f (no corregida) | masa %llu", au.kinetic, au.potential, au.internal, au.thermal, au.drift, (unsigned long long)au.mass_total);
        text(ui, ui->small, buf, 16, y, COL_MUTED); y += 18;
    }
    if (ui->show_help) {
        const char *hl[] = {"Arrastra: desplazar · Rueda: zoom · Clic: inspeccionar particula", "Espacio: pausa · . : paso · +/−: velocidad · R: reiniciar", "S: guardar CT25 · L: cargar · D: detalles · H: ayuda · Esc: salir", "La materia dispersa no contiene organismos: observa si surgen patrones.", NULL};
        for (int i = 0; hl[i]; i++) { text(ui, ui->small, hl[i], 16, y, COL_TEXT); y += 18; }
    }
    if (SDL_GetTicks() < ui->status_until && ui->status[0]) text(ui, ui->font, ui->status, 16, (float)vh - 34, COL_ACCENT);
    text_right(ui, ui->small, "cont-ui · espacio continuo · H ayuda", (float)vw - 16, (float)vh - 24, COL_MUTED);
#else
    (void)vw; (void)vh;
#endif
    SDL_RenderPresent(ui->renderer);
}

static int hit_rect(SDL_FRect r, float x, float y) { return x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h; }

static void do_reset(ContUi *ui) {
    free(ui->world); /* leak-free: recreate */
    ContConfig cfg = cont_default_config(); cfg.seed = ui->seed;
    ui->world = cont_create(&cfg);
    if (ui->world) cont_init_dispersed(ui->world, ui->nparticles, ui->seed);
    ui->selected = -1;
}

int main(int argc, char **argv) {
    uint32_t nparticles = 300, seed = 1; unsigned max_frames = 0;
    const char *scenario = "dispersed";
    const char *screenshot = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--particles") && i + 1 < argc) nparticles = (uint32_t)strtoul(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "--seed") && i + 1 < argc) seed = (uint32_t)strtoul(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc) max_frames = (unsigned)strtoul(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "--scenario") && i + 1 < argc) scenario = argv[++i];
        else if (!strcmp(argv[i], "--screenshot") && i + 1 < argc) screenshot = argv[++i];
        else if (!strcmp(argv[i], "--help")) { printf("cont-ui [--particles N] [--seed N] [--scenario dispersed|seeded] [--frames N] [--screenshot FILE.bmp]\n"); return 0; }
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) { fprintf(stderr, "cont-ui: SDL init: %s\n", SDL_GetError()); return 1; }
    ContUi ui; memset(&ui, 0, sizeof ui);
    ui.seed = seed; ui.nparticles = nparticles; ui.speed = 2; ui.selected = -1; ui.hover = -1;
    ui.screenshot_path = screenshot;
    {
        ContConfig cfg = cont_default_config(); cfg.seed = seed;
        ui.world = cont_create(&cfg);
        if (!ui.world) { SDL_Quit(); return 1; }
        if (!strcmp(scenario, "seeded")) cont_init_seeded_cluster(ui.world, seed);
        else cont_init_dispersed(ui.world, nparticles, seed);
    }
    ui.window = SDL_CreateWindow("Universo continuo — materia libre", 1280, 800, SDL_WINDOW_RESIZABLE);
    if (!ui.window) { fprintf(stderr, "cont-ui: ventana: %s\n", SDL_GetError()); cont_destroy(ui.world); SDL_Quit(); return 1; }
    ui.renderer = SDL_CreateRenderer(ui.window, NULL);
    if (!ui.renderer) { fprintf(stderr, "cont-ui: renderer: %s\n", SDL_GetError()); SDL_DestroyWindow(ui.window); cont_destroy(ui.world); SDL_Quit(); return 1; }
#ifdef LIFE_TTF
    open_fonts(&ui);
#endif
    life_camera_init(&ui.cam, ui.world->cfg.width / 2, ui.world->cfg.height / 2, 1280, 800, 0.05, 12.0);
    life_camera_fit(&ui.cam, (uint32_t)ui.world->cfg.width, (uint32_t)ui.world->cfg.height);
    life_camera_clamp(&ui.cam, ui.world->cfg.width, ui.world->cfg.height, &ui.cam.center_x, &ui.cam.center_y);
    uint64_t last = SDL_GetTicks();
    while (!ui.should_quit) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) ui.should_quit = 1;
            else if (ev.type == SDL_EVENT_WINDOW_RESIZED) {
                int w2 = ev.window.data1, h2 = ev.window.data2;
                life_camera_resize(&ui.cam, 0, 0, w2, h2);
            } else if (ev.type == SDL_EVENT_KEY_DOWN) {
                SDL_Keycode k = ev.key.key;
                if (k == SDLK_ESCAPE || k == SDLK_Q) ui.should_quit = 1;
                else if (k == SDLK_SPACE) ui.paused = !ui.paused;
                else if (k == SDLK_PERIOD) { cont_step(ui.world); }
                else if (k == SDLK_EQUALS || k == SDLK_KP_PLUS) { if (ui.speed < 20) ui.speed++; }
                else if (k == SDLK_MINUS || k == SDLK_KP_MINUS) { if (ui.speed > 1) ui.speed--; }
                else if (k == SDLK_D) ui.show_details = !ui.show_details;
                else if (k == SDLK_H || k == SDLK_F1) ui.show_help = !ui.show_help;
                else if (k == SDLK_R) { do_reset(&ui); set_status(&ui, "Reiniciado (materia dispersa)."); }
                else if (k == SDLK_S) {
                    if (cont_save(ui.world, "cont-autosave.ct25") == 0) set_status(&ui, "Guardado en cont-autosave.ct25 (CT25).");
                    else set_status(&ui, "Error al guardar.");
                } else if (k == SDLK_L) {
                    if (cont_load(ui.world, "cont-autosave.ct25") == 0) { ui.selected = -1; set_status(&ui, "Cargado cont-autosave.ct25."); }
                    else set_status(&ui, "No se pudo cargar cont-autosave.ct25.");
                } else if (k == SDLK_PLUS) { if (ui.speed < 20) ui.speed++; }
            } else if (ev.type == SDL_EVENT_MOUSE_WHEEL) {
                float f = ev.wheel.y > 0 ? 1.15f : 0.87f;
                life_camera_zoom_at(&ui.cam, f, ev.wheel.mouse_x, ev.wheel.mouse_y);
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_LEFT) {
                float mx = ev.button.x, my = ev.button.y;
                if (hit_rect(ui.btn_pause, mx, my)) ui.paused = !ui.paused;
                else if (hit_rect(ui.btn_step, mx, my)) cont_step(ui.world);
                else if (hit_rect(ui.btn_details, mx, my)) ui.show_details = !ui.show_details;
                else if (hit_rect(ui.btn_help, mx, my)) ui.show_help = !ui.show_help;
                else {
                    ui.dragging = 1; ui.drag_x = ui.down_x = mx; ui.drag_y = ui.down_y = my;
                    double wx, wy; life_camera_screen_to_world(&ui.cam, mx, my, &wx, &wy);
                    ui.selected = pick(&ui, wx, wy);
                }
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP && ev.button.button == SDL_BUTTON_LEFT) ui.dragging = 0;
            else if (ev.type == SDL_EVENT_MOUSE_MOTION) {
                if (ui.dragging) {
                    life_camera_pan_pixels(&ui.cam, ev.motion.x - ui.drag_x, ev.motion.y - ui.drag_y);
                    life_camera_clamp(&ui.cam, ui.world->cfg.width, ui.world->cfg.height, &ui.cam.center_x, &ui.cam.center_y);
                }
                ui.drag_x = ev.motion.x; ui.drag_y = ev.motion.y;
                double wx, wy; life_camera_screen_to_world(&ui.cam, ev.motion.x, ev.motion.y, &wx, &wy);
                ui.hover = pick(&ui, wx, wy);
            }
        }
        uint64_t now = SDL_GetTicks();
        if (!ui.paused && now - last >= 16) {
            for (int s = 0; s < ui.speed; s++) cont_step(ui.world);
            last = now;
        }
        draw(&ui);
        ui.frames_run++;
        if (ui.screenshot_path && max_frames && ui.frames_run >= max_frames) {
            SDL_Surface *surf = SDL_RenderReadPixels(ui.renderer, NULL);
            if (surf) { SDL_SaveBMP(surf, ui.screenshot_path); SDL_DestroySurface(surf); }
        }
        if (max_frames && ui.frames_run >= max_frames) break;
        SDL_Delay(8);
    }
#ifdef LIFE_TTF
    if (ui.small && ui.small != ui.font) TTF_CloseFont(ui.small);
    if (ui.font) TTF_CloseFont(ui.font);
    if (ui.bold && ui.bold != ui.font) TTF_CloseFont(ui.bold);
    if (TTF_WasInit()) TTF_Quit();
#endif
    SDL_DestroyRenderer(ui.renderer);
    SDL_DestroyWindow(ui.window);
    cont_destroy(ui.world);
    SDL_Quit();
    return 0;
}
