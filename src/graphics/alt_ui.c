/* Experimental SDL3 view for the second engine (phase 18).  It reuses the
   project's pure camera geometry and is completely separate from the original
   engine's UI and save formats. */
#include "alt.h"
#include "life_camera.h"
#include <SDL3/SDL.h>
#ifdef LIFE_TTF
#include <SDL3_ttf/SDL_ttf.h>
#endif
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    SDL_Window *window;
    SDL_Renderer *renderer;
    LifeCamera cam;
    AltWorld world;
    AltConfig initial;
    AltObserver *obs;
    AltObserverSummary obs_sum;
    uint64_t seed;
    bool paused, should_quit, loaded;
    int speed;
    int view; /* 0 matter, 1 charge, 2 heat, 3 energy */
    int selected; /* linear index or -1 */
    int scenario;
    struct {
        uint64_t tick, charge, active, chem, heat;
        int size, edges;
    } hist[8];
    int hist_n, hist_sel;
    bool have_prev;
    int prev_w, prev_h;
    SDL_FRect map_rect;
#ifdef LIFE_TTF
    TTF_Font *font, *bold;
#endif
} AltUi;

static const SDL_Color BG = {8, 12, 18, 255};
static const SDL_Color PANEL = {15, 23, 33, 255};
static const SDL_Color BORDER = {39, 55, 74, 255};
static const SDL_Color TEXT = {231, 238, 247, 255};
static const SDL_Color MUTED = {149, 167, 187, 255};
static const SDL_Color ACCENT = {56, 189, 248, 255};
static const SDL_Color SELECT = {251, 191, 36, 255};
static const SDL_Color MATTER[5] = {
    {16, 24, 34, 255}, {79, 195, 247, 255}, {255, 183, 77, 255},
    {129, 199, 132, 255}, {179, 136, 255, 255}
};
static const char *TYPE_NAME[5] = {"--", "A", "B", "C", "D"};
static const char *DIR_NAME[4] = {"N", "E", "S", "W"};
static const char *scenario_kind(int sc) {
    if (sc >= 13 && sc <= 14)
        return "dinamico ramificado (control de mecanismo)";
    if (sc == 15 || sc == 16)
        return "funcional ramificado (composicion equivalente)";
    if (sc >= 5 && sc <= 11) return "control disenado (no espontaneo)";
    if (sc == 12) return "formacion independiente sin semilla";
    if (sc == 0 || sc == 3) return "universo disperso espontaneo";
    return "escenario de mecanismo (fixture)";
}
static void refresh_observer(AltUi *ui, bool fresh) {
    if (fresh) {
        if (ui->obs) alt_observer_free(ui->obs);
        ui->obs = alt_observer_create();
    }
    if (ui->obs && ui->world.sites) alt_observer_update(ui->obs, &ui->world);
    memset(&ui->obs_sum, 0, sizeof ui->obs_sum);
    if (ui->obs) alt_observer_summary(ui->obs, &ui->obs_sum);
}

static void draw_text(AltUi *ui, const char *text, float x, float y, bool bold,
                      SDL_Color col) {
#ifdef LIFE_TTF
    TTF_Font *f = bold ? ui->bold : ui->font;
    if (!f || !text || !*text) return;
    SDL_Surface *s = TTF_RenderText_Blended(f, text, strlen(text), col);
    if (!s) return;
    SDL_Texture *t = SDL_CreateTextureFromSurface(ui->renderer, s);
    int w = s->w, h = s->h;
    SDL_DestroySurface(s);
    if (t) {
        SDL_FRect dst = {x, y, (float)w, (float)h};
        SDL_RenderTexture(ui->renderer, t, NULL, &dst);
        SDL_DestroyTexture(t);
    }
#else
    (void)ui; (void)text; (void)x; (void)y; (void)bold; (void)col;
#endif
}
static void open_fonts(AltUi *ui) {
#ifdef LIFE_TTF
    if (!TTF_WasInit()) TTF_Init();
    const char *reg[] = {"assets/fonts/LiberationSans-Regular.ttf",
        "../assets/fonts/LiberationSans-Regular.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        "/usr/share/fonts/TTF/LiberationSans-Regular.ttf"};
    const char *bld[] = {"assets/fonts/LiberationSans-Bold.ttf",
        "../assets/fonts/LiberationSans-Bold.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
        "/usr/share/fonts/TTF/LiberationSans-Bold.ttf"};
    for (size_t i = 0; i < 4 && !ui->font; ++i)
        ui->font = TTF_OpenFont(reg[i], 14.0f);
    for (size_t i = 0; i < 4 && !ui->bold; ++i)
        ui->bold = TTF_OpenFont(bld[i], 16.0f);
    if (!ui->font) ui->font = ui->bold;
    if (!ui->bold) ui->bold = ui->font;
#endif
}
static void close_fonts(AltUi *ui) {
#ifdef LIFE_TTF
    if (ui->font) TTF_CloseFont(ui->font);
    if (ui->bold && ui->bold != ui->font) TTF_CloseFont(ui->bold);
    ui->font = ui->bold = NULL;
#endif
}
static void set_color(SDL_Renderer *r, SDL_Color c) {
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
}
static void fill(SDL_Renderer *r, SDL_FRect rc, SDL_Color c) {
    set_color(r, c); SDL_RenderFillRect(r, &rc);
}
static void frame(SDL_Renderer *r, SDL_FRect rc, SDL_Color c) {
    set_color(r, c); SDL_RenderRect(r, &rc);
}
static AltSite *site_at(AltUi *ui, int x, int y) {
    if (x < 0 || y < 0 || x >= ui->world.width || y >= ui->world.height) return NULL;
    return &ui->world.sites[(size_t)y * ui->world.width + (size_t)x];
}
static unsigned incident_weight(AltUi *ui, int x, int y, const AltSite *s) {
    static const int dx[4] = {0,1,0,-1}, dy[4] = {-1,0,1,0};
    unsigned sum = 0;
    for (int d = 0; d < 4; ++d) {
        if (!(s->bonds & (1u << d))) continue;
        AltSite *b = site_at(ui, x + dx[d], y + dy[d]);
        if (b) sum += alt_bond_weight(&ui->world.config, s->type, s->orient, d,
                                      b->type, b->orient);
    }
    return sum;
}
static void color_for(const AltUi *ui, const AltSite *s, SDL_Color *out) {
    if (ui->view == 0) { *out = MATTER[s->type]; return; }
    double f = 0;
    if (ui->view == 1) f = s->charge / 15.0;
    else if (ui->view == 2) f = s->heat / 40.0;
    else {
        double e = s->heat + alt_internal[s->type] + s->charge +
                   incident_weight((AltUi *)ui,
                       (int)((s - ui->world.sites) % ui->world.width),
                       (int)((s - ui->world.sites) / ui->world.width), s);
        if (s->bonds & ALT_ACTIVE_BIT) e += alt_active_energy[s->type];
        f = e / 60.0;
    }
    if (f < 0) f = 0;
    if (f > 1) f = 1;
    out->r = (Uint8)(20 + 225 * f);
    out->g = (Uint8)(35 + 190 * (1 - fabs(f - 0.5) * 2));
    out->b = (Uint8)(60 + 170 * (1 - f));
    out->a = 255;
}
static void draw_bond(AltUi *ui, int x, int y, int d, double sc, double ox, double oy) {
    static const int dx[4] = {0,1,0,-1}, dy[4] = {-1,0,1,0};
    int nx = x + dx[d], ny = y + dy[d];
    if (nx < 0 || ny < 0 || nx >= ui->world.width || ny >= ui->world.height) return;
    double x1 = ox + (x + 0.5) * sc, y1 = oy + (y + 0.5) * sc;
    double x2 = ox + (nx + 0.5) * sc, y2 = oy + (ny + 0.5) * sc;
    AltSite *a = site_at(ui, x, y), *b = site_at(ui, nx, ny);
    unsigned w = alt_bond_weight(&ui->world.config, a->type, a->orient, d,
                                 b->type, b->orient);
    SDL_Color col = w >= 2 ? (SDL_Color){125, 211, 252, 255}
                           : (SDL_Color){56, 120, 150, 255};
    set_color(ui->renderer, col);
    SDL_RenderLine(ui->renderer, (float)x1, (float)y1, (float)x2, (float)y2);
    if (w >= 2) {
        SDL_RenderLine(ui->renderer, (float)(x1 + 1), (float)(y1 + 1),
                       (float)(x2 + 1), (float)(y2 + 1));
    }
}
static void draw_world(AltUi *ui) {
    AltWorld *w = &ui->world;
    SDL_FRect r = ui->map_rect;
    fill(ui->renderer, r, (SDL_Color){10, 15, 22, 255});
    double scale = ui->cam.scale;
    if (scale <= 0) return;
    double ox = ui->cam.viewport_x - ui->cam.center_x * scale +
                ui->cam.viewport_w * 0.5;
    double oy = ui->cam.viewport_y - ui->cam.center_y * scale +
                ui->cam.viewport_h * 0.5;
    int x0 = (int)floor(ui->cam.center_x - (ui->cam.viewport_w * 0.5) / scale) - 1;
    int y0 = (int)floor(ui->cam.center_y - (ui->cam.viewport_h * 0.5) / scale) - 1;
    int x1 = (int)ceil(ui->cam.center_x + (ui->cam.viewport_w * 0.5) / scale) + 1;
    int y1 = (int)ceil(ui->cam.center_y + (ui->cam.viewport_h * 0.5) / scale) + 1;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w->width) x1 = w->width;
    if (y1 > w->height) y1 = w->height;
    float px = (float)(1.0 / w->width * 4.0);
    (void)px;
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            AltSite *s = site_at(ui, x, y);
            if (!s->type) continue;
            SDL_FRect cell = {(float)(ox + x * scale), (float)(oy + y * scale),
                              (float)scale, (float)scale};
            SDL_Color col;
            color_for(ui, s, &col);
            fill(ui->renderer, cell, col);
            if ((s->bonds & ALT_ACTIVE_BIT) && scale >= 4) {
                SDL_FRect glow = {cell.x + 1, cell.y + 1,
                                  cell.w > 2 ? cell.w - 2 : cell.w,
                                  cell.h > 2 ? cell.h - 2 : cell.h};
                frame(ui->renderer, glow, (SDL_Color){255, 241, 118, 255});
                if (scale >= 10) fill(ui->renderer,
                    (SDL_FRect){cell.x + cell.w * 0.35f, cell.y + cell.h * 0.35f,
                                cell.w * 0.3f, cell.h * 0.3f},
                    (SDL_Color){255, 247, 170, 255});
            }
            /* Draw available arms as short ticks on the four sides. */
            if (w->config.arms && scale >= 6) {
                double cx = ox + (x + 0.5) * scale, cy = oy + (y + 0.5) * scale;
                for (int d = 0; d < 4; ++d) {
                    uint8_t a = alt_arm_at(&w->config, s, d);
                    if (!a) continue;
                    SDL_Color ac = a >= 2 ? (SDL_Color){255, 255, 255, 230}
                                          : (SDL_Color){220, 235, 245, 180};
                    set_color(ui->renderer, ac);
                    float thick = (float)(1.0 + 0.8 * a);
                    if (d == 0) SDL_RenderLine(ui->renderer, (float)cx, (float)(oy + y * scale + 1),
                                               (float)cx - 4, (float)(oy + y * scale + 1 + thick));
                    if (d == 2) SDL_RenderLine(ui->renderer, (float)cx, (float)(oy + (y + 1) * scale - 1),
                                               (float)cx - 4, (float)(oy + (y + 1) * scale - 1 - thick));
                    if (d == 1) SDL_RenderLine(ui->renderer, (float)(ox + (x + 1) * scale - 1), (float)cy,
                                               (float)(ox + (x + 1) * scale - 1 - thick), (float)cy - 4);
                    if (d == 3) SDL_RenderLine(ui->renderer, (float)(ox + x * scale + 1), (float)cy,
                                               (float)(ox + x * scale + 1 + thick), (float)cy - 4);
                }
            }
            if (s->charge && scale >= 4) {
                SDL_FRect bar = {cell.x + 1, cell.y + cell.h - 3,
                    (float)((cell.w - 2) * s->charge / ALT_CHARGE_MAX), 2};
                fill(ui->renderer, bar, (SDL_Color){52, 211, 153, 255});
            }
            for (int d = 0; d < 4; ++d)
                if (s->bonds & (1u << d)) draw_bond(ui, x, y, d, scale, ox, oy);
            if (ui->selected == y * w->width + x) {
                SDL_FRect sel = {cell.x - 1, cell.y - 1, cell.w + 2, cell.h + 2};
                frame(ui->renderer, sel, SELECT);
            }
        }
    }
    frame(ui->renderer, r, BORDER);
}
static void textf(AltUi *ui, float x, float y, bool bold, SDL_Color c,
                  const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    draw_text(ui, buf, x, y, bold, c);
}
static void update_history(AltUi *ui) {
    AltWorld *w = &ui->world;
    if (ui->selected < 0 || (size_t)ui->selected >= w->count) {
        ui->hist_n = 0; return;
    }
    if (ui->hist_sel != ui->selected) {
        ui->hist_sel = ui->selected; ui->hist_n = 0;
    }
    size_t pos = (size_t)ui->selected;
    const AltSite *root = &w->sites[pos];
    if (!root->type) { ui->hist_n = 0; return; }
    if (ui->hist_n > 0 && ui->hist[ui->hist_n - 1].tick == w->tick) return;
    uint32_t head = 0, tail = 0;
    w->queue[tail++] = (uint32_t)pos;
    w->seen[pos] = 1;
    int size = 0, edges2 = 0;
    uint64_t charge = 0, active = 0, chem = 0, heat = 0;
    while (head < tail) {
        uint32_t u = w->queue[head++];
        const AltSite *s = &w->sites[u];
        ++size;
        charge += s->charge; heat += s->heat;
        if (s->bonds & ALT_ACTIVE_BIT) {
            ++active; chem += alt_active_energy[s->type];
        }
        int ux = (int)(u % (uint32_t)w->width);
        int uy = (int)(u / (uint32_t)w->width);
        for (int d = 0; d < 4; ++d) {
            if (!(s->bonds & (1u << d))) continue;
            int vx = ux + (d == 1 ? 1 : d == 3 ? -1 : 0);
            int vy = uy + (d == 0 ? -1 : d == 2 ? 1 : 0);
            if (vx < 0 || vy < 0 || vx >= w->width || vy >= w->height) continue;
            uint32_t v = (uint32_t)((size_t)vy * (size_t)w->width + (size_t)vx);
            if (!w->seen[v]) { w->seen[v] = 1; w->queue[tail++] = v; }
        }
        edges2 += (int)alt_site_degree(s->bonds);
    }
    for (uint32_t k = 0; k < tail; ++k) w->seen[w->queue[k]] = 0;
    if (ui->hist_n == 8) {
        memmove(&ui->hist[0], &ui->hist[1], 7 * sizeof ui->hist[0]);
        ui->hist_n = 7;
    }
    ui->hist[ui->hist_n].tick = w->tick;
    ui->hist[ui->hist_n].charge = charge;
    ui->hist[ui->hist_n].active = active;
    ui->hist[ui->hist_n].chem = chem;
    ui->hist[ui->hist_n].heat = heat;
    ui->hist[ui->hist_n].size = size;
    ui->hist[ui->hist_n].edges = edges2 / 2;
    ui->hist_n++;
}
static void draw_panel(AltUi *ui, int win_w) {
    AltWorld *w = &ui->world;
    const AltConfig *c = &w->config;
    const AltCounters *k = &w->counters;
    AltSnapshot m;
    alt_measure(w, &m);
    update_history(ui);
    bool audit = alt_audit(w, NULL);
    float px = (float)win_w - 380.0f;
    SDL_FRect panel = {px, 0, 380, (float)win_w > 0 ? 900 : 900};
    fill(ui->renderer, panel, PANEL);
    set_color(ui->renderer, BORDER);
    SDL_RenderLine(ui->renderer, px, 0, px, 900);
    float y = 10;
    textf(ui, px + 14, y, true, TEXT, "Universo ALT (experimental)"); y += 21;
    textf(ui, px + 14, y, false, MUTED,
          "Modo %c%s%s | tick %llu | %s x%d",
          c->potential ? (c->arms ? 'D' : 'B') : (c->arms ? 'C' : 'A'),
          c->arms ? " dir" : "", c->potential ? " pot" : "",
          (unsigned long long)w->tick, ui->paused ? "PAUSA" : "activo",
          ui->speed); y += 17;
    textf(ui, px + 14, y, false, MUTED,
          "Ramif. %s | afinidad %s | selectiva %s | alin. %s | cat. %s",
          c->branched ? "si (hasta 4)" : "no (max 2)",
          c->affinity ? "si" : "no", c->selective ? "si" : "no",
          c->alignment ? "si" : "no", c->catalysis ? "si" : "no");
    y += 17;
    textf(ui, px + 14, y, false,
          audit ? (SDL_Color){52, 211, 153, 255}
                : (SDL_Color){248, 113, 113, 255},
          "Auditoria %s | escenario %d: %s",
          audit ? "OK" : "FALLO", ui->scenario,
          alt_scenario_name(ui->scenario)); y += 17;
    textf(ui, px + 14, y, false, MUTED, "Tipo de mundo: %s",
          scenario_kind(ui->scenario)); y += 17;
    textf(ui, px + 14, y, false, TEXT,
          "Ocup. %llu | libres %llu | enlaz. %d | grupos %d (mayor %d)",
          (unsigned long long)m.occupied, (unsigned long long)m.free_sites,
          m.bonded_sites, m.groups, m.largest); y += 17;
    textf(ui, px + 14, y, false, TEXT,
          "Aristas %d | ciclos %d | ramif. %d | firmas %d",
          m.edges, m.cycles, m.branched, m.distinct_sigs); y += 17;
    textf(ui, px + 14, y, false, TEXT,
          "Interna %llu | calor %llu | carga %llu | pot. %llu",
          (unsigned long long)m.internal, (unsigned long long)m.heat,
          (unsigned long long)m.charge, (unsigned long long)m.potential);
    y += 17;
    textf(ui, px + 14, y, false, TEXT,
          "Activas %llu | E. quimica %llu | masa %llu (A %llu B %llu)",
          (unsigned long long)m.active_sites,
          (unsigned long long)m.chem_energy, (unsigned long long)m.mass,
          (unsigned long long)m.atom_a, (unsigned long long)m.atom_b);
    y += 17;
    textf(ui, px + 14, y, false, TEXT,
          "Reservorio %llu/%llu | sumin. %llu | sumidero %llu",
          (unsigned long long)w->reservoir,
          (unsigned long long)w->reservoir_initial,
          (unsigned long long)w->supplied,
          (unsigned long long)w->sink_out); y += 17;
    textf(ui, px + 14, y, false, TEXT,
          "Excitacion %llu (E %llu) | rechazos suministro %llu",
          (unsigned long long)k->excitation_supplied,
          (unsigned long long)k->excitation_energy,
          (unsigned long long)(k->supply_rejected_zone +
              k->supply_rejected_ineligible + k->supply_rejected_bonded +
              k->supply_rejected_full + k->supply_rejected_active +
              k->supply_rejected_empty_reservoir)); y += 17;
    textf(ui, px + 14, y, false, ACCENT,
          "Quimica: relaj %llu transf. %llu libres %llu",
          (unsigned long long)k->chem_relax,
          (unsigned long long)k->chem_transfer,
          (unsigned long long)k->chem_free_reaction); y += 17;
    textf(ui, px + 14, y, false, ACCENT,
          "  catalisis %llu orient. %llu | carga +%llu -%llu",
          (unsigned long long)k->chem_catalyzed,
          (unsigned long long)k->chem_orient,
          (unsigned long long)k->charge_from_chem,
          (unsigned long long)k->charge_to_chem); y += 17;
    textf(ui, px + 14, y, false, ACCENT,
          "  reorg. reorient %llu pivot %llu | excite %llu",
          (unsigned long long)k->chem_reorient,
          (unsigned long long)k->chem_pivot,
          (unsigned long long)k->chem_excite_charge); y += 17;
    textf(ui, px + 14, y, false, TEXT,
          "Reacciones: incorp %llu liber. %llu interc. %llu",
          (unsigned long long)k->chem_incorporate,
          (unsigned long long)k->chem_release,
          (unsigned long long)k->chem_exchange); y += 17;
    textf(ui, px + 14, y, false, TEXT,
          "Rechazos: incompat %llu energia %llu enlaces %llu",
          (unsigned long long)k->chem_rej_incompat,
          (unsigned long long)k->chem_rej_energy,
          (unsigned long long)k->chem_rej_bonds); y += 17;
    textf(ui, px + 14, y, false, TEXT,
          "Consumo: enl. %llu quim. %llu mov. %llu | calor %llu",
          (unsigned long long)k->charge_spent_bonds,
          (unsigned long long)k->charge_spent_chem,
          (unsigned long long)k->charge_spent_move,
          (unsigned long long)k->charge_to_heat); y += 17;
    textf(ui, px + 14, y, false, TEXT,
          "Disipacion: sumidero %llu | perturb. %lld (%llu sitios)",
          (unsigned long long)k->heat_sink_units,
          (long long)w->disturbance_out,
          (unsigned long long)w->disturbance_sites); y += 17;
    const AltObserverSummary *os = &ui->obs_sum;
    textf(ui, px + 14, y, false, ACCENT,
          "Observador: %llu->%llu estructuras | clases %llu | comp. %llu",
          (unsigned long long)os->initial_structures,
          (unsigned long long)os->final_structures,
          (unsigned long long)os->sig_classes,
          (unsigned long long)os->composition_classes); y += 17;
    textf(ui, px + 14, y, false, TEXT,
          "  equiv. %llu rel. %llu | nuevas %llu (rel. %llu indep. %llu)",
          (unsigned long long)os->equivalent_pairs,
          (unsigned long long)os->related_pairs,
          (unsigned long long)os->new_structures,
          (unsigned long long)os->new_related,
          (unsigned long long)os->new_independent); y += 17;
    textf(ui, px + 14, y, false, TEXT,
          "  frag. %llu modif. %llu orig. %llu | recambio %llu | parcial %llu%%",
          (unsigned long long)os->fragments,
          (unsigned long long)os->modified,
          (unsigned long long)os->original_survivors,
          (unsigned long long)os->turnover_persist,
          (unsigned long long)os->max_partial_x100); y += 17;
    textf(ui, px + 14, y, false, ACCENT,
          "  traza: +%llu -%llu act %llu | cons %llu mov %llu rot %llu",
          (unsigned long long)os->track_created,
          (unsigned long long)os->track_ended,
          (unsigned long long)os->track_active,
          (unsigned long long)os->track_preserved,
          (unsigned long long)os->track_moved,
          (unsigned long long)os->track_rotated); y += 17;
    textf(ui, px + 14, y, false, MUTED,
          "  crec %llu frag %llu fus %llu | rel.tard %llu | hist %llu",
          (unsigned long long)os->track_grew,
          (unsigned long long)os->track_fragmented,
          (unsigned long long)os->track_merged,
          (unsigned long long)os->track_new_related_later,
          (unsigned long long)os->history_classes); y += 17;
    textf(ui, px + 14, y, false, MUTED,
          "  libre->grupo %llu | alineac. %llu | regiones %llu",
          (unsigned long long)k->charge_free_to_group,
          (unsigned long long)k->chem_align,
          (unsigned long long)os->enclosed_regions); y += 17;
    set_color(ui->renderer, BORDER);
    SDL_RenderLine(ui->renderer, px + 12, y, px + 368, y); y += 8;
    if (ui->selected >= 0 && (size_t)ui->selected < w->count) {
        size_t pos = (size_t)ui->selected;
        int sx = (int)(pos % (size_t)w->width);
        int sy = (int)(pos / (size_t)w->width);
        const AltSite *s = &w->sites[pos];
        textf(ui, px + 14, y, true, SELECT, "Particula en (%d,%d)", sx, sy);
        y += 19;
        if (!s->type) {
            textf(ui, px + 14, y, false, MUTED,
                  "Espacio vacio: no interactua."); y += 17;
        } else {
            bool active = (s->bonds & ALT_ACTIVE_BIT) != 0;
            textf(ui, px + 14, y, true, MATTER[s->type],
                  "Tipo %s | masa %u | atoms %u/%u | int %u%s",
                  TYPE_NAME[s->type], alt_mass[s->type],
                  alt_atom_a[s->type], alt_atom_b[s->type],
                  alt_internal[s->type], active ? " ACTIVA" : ""); y += 18;
            textf(ui, px + 14, y, false, TEXT,
                  "Orient. %u | brazos N:%u E:%u S:%u W:%u",
                  s->orient, alt_arm_at(c, s, 0), alt_arm_at(c, s, 1),
                  alt_arm_at(c, s, 2), alt_arm_at(c, s, 3)); y += 17;
            unsigned deg = alt_site_degree(s->bonds);
            textf(ui, px + 14, y, false, TEXT,
                  "Enlaces %u/%u | calor %u | carga %u | E.quim %u",
                  deg, alt_valence(c, s->type), s->heat, s->charge,
                  active ? alt_active_energy[s->type] : 0); y += 17;
            unsigned inc = incident_weight(ui, sx, sy, s);
            textf(ui, px + 14, y, false, TEXT,
                  "Potencial incidente %u | %s", inc,
                  active ? "estado elevado transferible"
                         : (s->charge ? "puede excitarse con carga" : "estado basal"));
            y += 17;
            static const int dx[4] = {0,1,0,-1}, dy[4] = {-1,0,1,0};
            bool any = false;
            for (int d = 0; d < 4; ++d) {
                AltSite *b = site_at(ui, sx + dx[d], sy + dy[d]);
                if (!b || !b->type || (s->bonds & (1u << d))) continue;
                unsigned wgt = alt_bond_weight(c, s->type, s->orient, d,
                                               b->type, b->orient);
                if (!wgt) continue;
                if (!any) {
                    textf(ui, px + 14, y, true, ACCENT,
                          "Vecinos compatibles:"); y += 17;
                    any = true;
                }
                if (y < 620) {
                    textf(ui, px + 14, y, false, TEXT,
                          "  %s %s peso %u%s", DIR_NAME[d], TYPE_NAME[b->type],
                          wgt, c->potential ? " libera calor" : " cuesta energia");
                    y += 16;
                }
            }
            if (!any) {
                textf(ui, px + 14, y, false, MUTED,
                      "Sin vecinos compatibles directos."); y += 16;
            }
            if (!(s->bonds & ALT_BONDS_MASK)) {
                textf(ui, px + 14, y, false, MUTED,
                      "Libre: se mueve/rota; suministro externo la activa o carga.");
                y += 16;
            } else {
                textf(ui, px + 14, y, false, MUTED,
                      "Enlazada: comparte carga; reorienta o pivota si es compatible.");
                y += 16;
            }
        }
    } else {
        textf(ui, px + 14, y, false, MUTED,
              "Haz clic en una particula para inspeccionarla."); y += 17;
    }
    /* Functional history of the currently selected structure. */
    if (y < 640) y = 640;
    set_color(ui->renderer, BORDER);
    SDL_RenderLine(ui->renderer, px + 12, y, px + 368, y); y += 8;
    textf(ui, px + 14, y, true, ACCENT,
          "Historial de estructura (tick: sitios/enl/carga/activa/Eq)");
    y += 17;
    if (ui->hist_n == 0) {
        textf(ui, px + 14, y, false, MUTED, "  sin datos para la seleccion");
    } else {
        int start = ui->hist_n > 5 ? ui->hist_n - 5 : 0;
        for (int r = start; r < ui->hist_n && y < 760; ++r) {
            textf(ui, px + 14, y, false, TEXT,
                  "  %llu: %d/%d/%llu/%llu/%llu (calor %llu)",
                  (unsigned long long)ui->hist[r].tick,
                  ui->hist[r].size, ui->hist[r].edges,
                  (unsigned long long)ui->hist[r].charge,
                  (unsigned long long)ui->hist[r].active,
                  (unsigned long long)ui->hist[r].chem,
                  (unsigned long long)ui->hist[r].heat);
            y += 16;
        }
    }
    float fy = 790;
    set_color(ui->renderer, BORDER);
    SDL_RenderLine(ui->renderer, px + 12, fy - 8, px + 368, fy - 8);
    textf(ui, px + 14, fy, false, MUTED,
          "Espacio pausa | +/- vel | V vista (%s)",
          ui->view == 0 ? "materia" : ui->view == 1 ? "carga" :
          ui->view == 2 ? "calor" : "energia");
    fy += 17;
    textf(ui, px + 14, fy, false, MUTED,
          "1-9 escenario | N/P siguiente/anterior | M modo | C quimica");
    fy += 17;
    textf(ui, px + 14, fy, false, MUTED,
          "H estructura | E excitacion | B suministro | T ramif. | R reiniciar");
    fy += 17;
    textf(ui, px + 14, fy, false, MUTED,
          "S guardar | L cargar (ALT18) | clic inspeccionar | rueda zoom");
}
static void layout(AltUi *ui, int win_w, int win_h) {
    ui->map_rect.x = 0; ui->map_rect.y = 48;
    ui->map_rect.w = (float)(win_w > 380 ? win_w - 380 : 100);
    ui->map_rect.h = (float)(win_h > 48 ? win_h - 48 : 100);
    if (!ui->have_prev || ui->prev_w != win_w || ui->prev_h != win_h) {
        life_camera_resize(&ui->cam, ui->map_rect.x, ui->map_rect.y,
                           ui->map_rect.w, ui->map_rect.h);
        life_camera_fit(&ui->cam, (uint32_t)ui->world.width,
                        (uint32_t)ui->world.height);
        ui->have_prev = true; ui->prev_w = win_w; ui->prev_h = win_h;
    }
}
static void reset_world(AltUi *ui) {
    AltWorld old = ui->world;
    AltConfig base = ui->initial;
    base.seed = ui->seed;
    if (alt_scenario_init(&ui->world, &base, ui->scenario)) {
        alt_world_free(&old);
        alt_sample(&ui->world);
        refresh_observer(ui, true);
    } else {
        ui->world = old;
    }
    ui->selected = -1; ui->hist_n = 0; ui->hist_sel = -1;
    ui->have_prev = false;
}
static void draw_header(AltUi *ui, int win_w) {
    SDL_FRect bar = {0, 0, (float)win_w, 48};
    fill(ui->renderer, bar, (SDL_Color){12, 19, 28, 255});
    set_color(ui->renderer, BORDER);
    SDL_RenderLine(ui->renderer, 0, 48, (float)win_w, 48);
    textf(ui, 14, 13, true, ACCENT, "ALT · segundo universo fisico-quimico experimental");
    const AltConfig *c = &ui->world.config;
    textf(ui, 430, 15, false, MUTED,
          "A=tabla B=potencial C=direccional D=combinacion | actual %c | Fase 21 | %s",
          c->potential ? (c->arms ? 'D' : 'B') : (c->arms ? 'C' : 'A'),
          alt_scenario_name(ui->scenario));
}
int main(int argc, char **argv) {
    AltUi ui;
    memset(&ui, 0, sizeof ui);
    AltConfig cfg;
    alt_config_default(&cfg);
    cfg.width = cfg.height = 48;
    cfg.seed = 3;
    cfg.reservoir = 160;
    cfg.supply = true; cfg.sink = true;
    cfg.supply_rate = 1; cfg.supply_period = 3;
    cfg.sink_rate = 1; cfg.sink_period = 5;
    cfg.exchange_zone = 0;
    int frames = -1;
    const char *shot = NULL;
    int scenario_arg = 0;
    int density_arg = -1;
    (void)density_arg;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--mode") && i + 1 < argc) {
            const char *v = argv[++i];
            if (v[0] >= 'A' && v[0] <= 'D' && !v[1])
                alt_config_mode(&cfg, v[0] - 'A');
        } else if (!strcmp(argv[i], "--size") && i + 1 < argc) {
            int n = atoi(argv[++i]);
            if (n >= 8 && n <= 160) cfg.width = cfg.height = n;
        } else if (!strcmp(argv[i], "--seed") && i + 1 < argc) {
            cfg.seed = strtoull(argv[++i], NULL, 10);
        } else if (!strcmp(argv[i], "--frames") && i + 1 < argc) {
            frames = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--screenshot") && i + 1 < argc) {
            shot = argv[++i];
        } else if (!strcmp(argv[i], "--scenario") && i + 1 < argc) {
            int n = atoi(argv[++i]);
            if (n >= 0 && n < ALT_SCENARIO_COUNT) scenario_arg = n;
        } else if (!strcmp(argv[i], "--excite")) {
            cfg.supply_excite = true;
        } else if (!strcmp(argv[i], "--struct")) {
            cfg.structural_dynamics = true;
        } else if (!strcmp(argv[i], "--no-supply")) {
            cfg.supply = false; cfg.sink = false;
        }
    }
    ui.initial = cfg;
    ui.seed = cfg.seed;
    ui.paused = false; ui.speed = 1; ui.view = 0; ui.selected = -1;
    ui.hist_sel = -1; ui.scenario = scenario_arg;
    if (!alt_scenario_init(&ui.world, &cfg, ui.scenario)) return 1;
    alt_sample(&ui.world);
    refresh_observer(&ui, true);
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "SDL_Init fallo: %s\n", SDL_GetError());
        alt_world_free(&ui.world); return 1;
    }
    ui.window = SDL_CreateWindow("ALT - Segundo universo fisico-quimico (experimental)",
        1320, 860, SDL_WINDOW_RESIZABLE);
    if (!ui.window) {
        fprintf(stderr, "ventana fallo: %s\n", SDL_GetError());
        SDL_Quit(); alt_world_free(&ui.world); return 1;
    }
    ui.renderer = SDL_CreateRenderer(ui.window, NULL);
    if (!ui.renderer) ui.renderer = SDL_CreateRenderer(ui.window, "software");
    if (!ui.renderer) {
        fprintf(stderr, "renderer fallo: %s\n", SDL_GetError());
        SDL_DestroyWindow(ui.window); SDL_Quit(); alt_world_free(&ui.world);
        return 1;
    }
    open_fonts(&ui);
    life_camera_init(&ui.cam, 0, 0, 1, 1, 0.5, 96.0);
    int win_w = 1320, win_h = 860;
    SDL_GetCurrentRenderOutputSize(ui.renderer, &win_w, &win_h);
    layout(&ui, win_w, win_h);
    int drawn = 0;
    double last = (double)SDL_GetTicksNS() / 1e9;
    double acc = 0;
    bool dragging = false;
    float drag_x = 0, drag_y = 0;
    while (!ui.should_quit) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) ui.should_quit = true;
            else if (ev.type == SDL_EVENT_WINDOW_RESIZED) {
                SDL_GetCurrentRenderOutputSize(ui.renderer, &win_w, &win_h);
                layout(&ui, win_w, win_h);
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                if (ev.button.button == SDL_BUTTON_LEFT) {
                    size_t hit = 0;
                    if (life_camera_hit(&ui.cam, (uint32_t)ui.world.width,
                            (uint32_t)ui.world.height, ev.button.x, ev.button.y, &hit)) {
                        ui.selected = (int)hit;
                        if (ui.hist_sel != ui.selected) {
                            ui.hist_n = 0; ui.hist_sel = ui.selected;
                        }
                    } else if (ev.button.x < ui.map_rect.w) {
                        ui.selected = -1; ui.hist_n = 0; ui.hist_sel = -1;
                    }
                    dragging = true; drag_x = ev.button.x; drag_y = ev.button.y;
                }
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP) {
                dragging = false;
            } else if (ev.type == SDL_EVENT_MOUSE_MOTION && dragging) {
                life_camera_pan_pixels(&ui.cam, -(ev.motion.x - drag_x),
                                       -(ev.motion.y - drag_y));
                double nx, ny;
                life_camera_clamp(&ui.cam, (uint32_t)ui.world.width,
                                  (uint32_t)ui.world.height, &nx, &ny);
                ui.cam.center_x = nx; ui.cam.center_y = ny;
                drag_x = ev.motion.x; drag_y = ev.motion.y;
            } else if (ev.type == SDL_EVENT_MOUSE_WHEEL) {
                double wx = ev.wheel.mouse_x, wy = ev.wheel.mouse_y;
                if (wx < ui.map_rect.w)
                    life_camera_zoom_at(&ui.cam, ev.wheel.y > 0 ? 1.15 : 1/1.15f, wx, wy);
            } else if (ev.type == SDL_EVENT_KEY_DOWN) {
                SDL_Keycode k = ev.key.key;
                if (k == SDLK_ESCAPE) ui.should_quit = true;
                else if (k == SDLK_SPACE) ui.paused = !ui.paused;
                else if (k == SDLK_PLUS || k == SDLK_EQUALS) {
                    if (ui.speed < 8) ui.speed++;
                } else if (k == SDLK_MINUS) { if (ui.speed > 1) ui.speed--; }
                else if (k == SDLK_V) ui.view = (ui.view + 1) & 3;
                else if (k >= SDLK_1 && k <= SDLK_9) {
                    ui.scenario = (int)(k - SDLK_1);
                    reset_world(&ui);
                    layout(&ui, win_w, win_h);
                } else if (k == SDLK_N) {
                    ui.scenario = (ui.scenario + 1) % ALT_SCENARIO_COUNT;
                    reset_world(&ui);
                    layout(&ui, win_w, win_h);
                } else if (k == SDLK_P) {
                    ui.scenario = (ui.scenario + ALT_SCENARIO_COUNT - 1) %
                                  ALT_SCENARIO_COUNT;
                    reset_world(&ui);
                    layout(&ui, win_w, win_h);
                } else if (k == SDLK_M) {
                    int mode = ui.initial.potential ?
                        (ui.initial.arms ? 3 : 1) :
                        (ui.initial.arms ? 2 : 0);
                    alt_config_mode(&ui.initial, (mode + 1) & 3);
                    reset_world(&ui); layout(&ui, win_w, win_h);
                } else if (k == SDLK_C) {
                    ui.initial.chemistry = !ui.initial.chemistry;
                    reset_world(&ui); layout(&ui, win_w, win_h);
                } else if (k == SDLK_T) {
                    ui.initial.branched = !ui.initial.branched;
                    ui.initial.arms = true;
                    reset_world(&ui); layout(&ui, win_w, win_h);
                } else if (k == SDLK_H) {
                    ui.initial.structural_dynamics = !ui.initial.structural_dynamics;
                    reset_world(&ui); layout(&ui, win_w, win_h);
                } else if (k == SDLK_E) {
                    ui.initial.supply_excite = !ui.initial.supply_excite;
                    reset_world(&ui); layout(&ui, win_w, win_h);
                } else if (k == SDLK_B) {
                    ui.initial.supply = !ui.initial.supply;
                    ui.initial.sink = ui.initial.supply;
                    reset_world(&ui); layout(&ui, win_w, win_h);
                } else if (k == SDLK_D) {
                    if (alt_disturb(&ui.world, 8)) alt_sample(&ui.world);
                    ui.paused = true;
                } else if (k == SDLK_R) {
                    reset_world(&ui); layout(&ui, win_w, win_h);
                } else if (k == SDLK_S) alt_save(&ui.world, "alt-ui-save.alt");
                else if (k == SDLK_L) {
                    AltWorld loaded;
                    memset(&loaded, 0, sizeof loaded);
                    if (alt_load(&loaded, "alt-ui-save.alt")) {
                        alt_world_free(&ui.world); ui.world = loaded;
                        alt_sample(&ui.world);
                        refresh_observer(&ui, true);
                        ui.selected = -1; ui.hist_n = 0; ui.hist_sel = -1;
                        ui.have_prev = false;
                        layout(&ui, win_w, win_h);
                    }
                }
            }
        }
        double now = (double)SDL_GetTicksNS() / 1e9;
        double dt = now - last; last = now;
        if (dt > 0.1) dt = 0.1;
        if (!ui.paused) {
            acc += dt * 60.0 * ui.speed;
            int budget = 0;
            while (acc >= 1.0 && budget < 16) {
                if (!alt_step(&ui.world)) { ui.paused = true; break; }
                alt_sample(&ui.world);
                refresh_observer(&ui, false);
                acc -= 1.0; budget++;
            }
            if (acc > 4) acc = 0;
        }
        SDL_GetCurrentRenderOutputSize(ui.renderer, &win_w, &win_h);
        layout(&ui, win_w, win_h);
        set_color(ui.renderer, BG);
        SDL_RenderClear(ui.renderer);
        draw_header(&ui, win_w);
        draw_world(&ui);
        draw_panel(&ui, win_w);
        SDL_RenderPresent(ui.renderer);
        drawn++;
        if (shot && drawn == 3) {
            SDL_Surface *surf = SDL_RenderReadPixels(ui.renderer, NULL);
            if (surf) { SDL_SaveBMP(surf, shot); SDL_DestroySurface(surf); }
        }
        if (frames > 0 && drawn >= frames) ui.should_quit = true;
        if (!frames && ui.should_quit) break;
    }
    close_fonts(&ui);
    SDL_DestroyRenderer(ui.renderer);
    SDL_DestroyWindow(ui.window);
    SDL_Quit();
    if (ui.obs) alt_observer_free(ui.obs);
    alt_world_free(&ui.world);
    return 0;
}
