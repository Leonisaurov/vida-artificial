#ifndef LIFE_VIEW_H
#define LIFE_VIEW_H
#include "life.h"

/* Presentation only. No SDL dependency or simulation mutations. */
typedef enum { LIFE_VIEW_MATTER, LIFE_VIEW_HEAT, LIFE_VIEW_ENERGY,
               LIFE_VIEW_STRUCTURE, LIFE_VIEW_CHARGE } LifeView;
#define LIFE_PALETTE_MAX 4096u
typedef struct {
    LifeView view;
    uint32_t scale, entries;
    uint32_t colors[LIFE_PALETTE_MAX+1u];
    uint32_t matter[LIFE_TYPE_COUNT], structure[16];
} LifePalette;

void life_palette_init(LifePalette *palette, LifeView view, uint32_t initial_heat);
bool life_view_write(const LifePalette *palette, const LifeWorld *world,
                     void *pixels, size_t pitch, size_t bytes);
#endif
