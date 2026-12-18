#include "life_camera.h"

#include <math.h>
#include <string.h>

#define LIFE_FIT_FILL 0.92

static double clampd(double v, double lo, double hi) {
    return v < lo ? lo : v > hi ? hi : v;
}
static double viewport_cx(const LifeCamera *c) {
    return c->viewport_x + c->viewport_w * 0.5;
}
static double viewport_cy(const LifeCamera *c) {
    return c->viewport_y + c->viewport_h * 0.5;
}
void life_camera_init(LifeCamera *camera, double x, double y, double w, double h,
                      double min_scale, double max_scale) {
    if (!camera) return;
    memset(camera, 0, sizeof *camera);
    camera->viewport_x = x; camera->viewport_y = y;
    camera->viewport_w = w > 0 ? w : 1;
    camera->viewport_h = h > 0 ? h : 1;
    camera->min_scale = min_scale > 0 ? min_scale : 0.05;
    camera->max_scale = max_scale > camera->min_scale ? max_scale : camera->min_scale;
    camera->scale = 1.0;
    camera->center_x = camera->center_y = 0.0;
}
void life_camera_resize(LifeCamera *camera, double x, double y, double w, double h) {
    if (!camera) return;
    camera->viewport_x = x; camera->viewport_y = y;
    camera->viewport_w = w > 0 ? w : 1;
    camera->viewport_h = h > 0 ? h : 1;
}
void life_camera_fit(LifeCamera *camera, uint32_t world_w, uint32_t world_h) {
    if (!camera || !world_w || !world_h) return;
    double sx = camera->viewport_w * LIFE_FIT_FILL / (double)world_w;
    double sy = camera->viewport_h * LIFE_FIT_FILL / (double)world_h;
    camera->scale = clampd(sx < sy ? sx : sy, camera->min_scale, camera->max_scale);
    camera->center_x = world_w * 0.5;
    camera->center_y = world_h * 0.5;
}
void life_camera_world_to_screen(const LifeCamera *camera, double wx, double wy,
                                 double *sx, double *sy) {
    if (!camera) return;
    if (sx) *sx = viewport_cx(camera) + (wx - camera->center_x) * camera->scale;
    if (sy) *sy = viewport_cy(camera) + (wy - camera->center_y) * camera->scale;
}
void life_camera_screen_to_world(const LifeCamera *camera, double sx, double sy,
                                 double *wx, double *wy) {
    if (!camera) return;
    if (wx) *wx = camera->center_x + (sx - viewport_cx(camera)) / camera->scale;
    if (wy) *wy = camera->center_y + (sy - viewport_cy(camera)) / camera->scale;
}
bool life_camera_hit(const LifeCamera *camera, uint32_t world_w, uint32_t world_h,
                     double sx, double sy, size_t *index) {
    if (!camera || camera->scale <= 0) return false;
    if (sx < camera->viewport_x || sy < camera->viewport_y ||
        sx >= camera->viewport_x + camera->viewport_w ||
        sy >= camera->viewport_y + camera->viewport_h) return false;
    double wx, wy;
    life_camera_screen_to_world(camera, sx, sy, &wx, &wy);
    if (wx < 0 || wy < 0 || wx >= (double)world_w || wy >= (double)world_h) return false;
    size_t ix = (size_t)floor(wx), iy = (size_t)floor(wy);
    if (ix >= world_w || iy >= world_h) return false;
    if (index) *index = iy * world_w + ix;
    return true;
}
bool life_camera_site_rect(const LifeCamera *camera, uint32_t world_w, uint32_t world_h,
                           size_t index, double *x, double *y, double *w, double *h) {
    if (!camera || index >= (size_t)world_w * world_h) return false;
    size_t ix = index % world_w, iy = index / world_w;
    double sx, sy;
    life_camera_world_to_screen(camera, (double)ix, (double)iy, &sx, &sy);
    if (x) *x = sx;
    if (y) *y = sy;
    if (w) *w = camera->scale;
    if (h) *h = camera->scale;
    return true;
}
void life_camera_zoom_at(LifeCamera *camera, double factor, double sx, double sy) {
    if (!camera || factor <= 0) return;
    double wx, wy;
    life_camera_screen_to_world(camera, sx, sy, &wx, &wy);
    double next = clampd(camera->scale * factor, camera->min_scale, camera->max_scale);
    if (next == camera->scale) return;
    camera->scale = next;
    camera->center_x = wx - (sx - viewport_cx(camera)) / camera->scale;
    camera->center_y = wy - (sy - viewport_cy(camera)) / camera->scale;
}
void life_camera_pan_pixels(LifeCamera *camera, double dx, double dy) {
    if (!camera || camera->scale <= 0) return;
    camera->center_x -= dx / camera->scale;
    camera->center_y -= dy / camera->scale;
}
void life_camera_clamp(const LifeCamera *camera, uint32_t world_w, uint32_t world_h,
                       double *center_x, double *center_y) {
    (void)camera;
    if (center_x) *center_x = clampd(*center_x, 0.0, (double)world_w);
    if (center_y) *center_y = clampd(*center_y, 0.0, (double)world_h);
}
