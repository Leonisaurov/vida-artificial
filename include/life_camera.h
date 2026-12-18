#ifndef LIFE_CAMERA_H
#define LIFE_CAMERA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Pure presentation geometry. No SDL dependency and no world mutation. */
typedef struct {
    double center_x, center_y; /* world coordinate at the viewport centre */
    double scale;              /* screen pixels per world site */
    double viewport_x, viewport_y, viewport_w, viewport_h;
    double min_scale, max_scale;
} LifeCamera;

void life_camera_init(LifeCamera *camera, double x, double y, double w, double h,
                      double min_scale, double max_scale);
void life_camera_resize(LifeCamera *camera, double x, double y, double w, double h);
void life_camera_fit(LifeCamera *camera, uint32_t world_w, uint32_t world_h);
void life_camera_world_to_screen(const LifeCamera *camera, double wx, double wy,
                                 double *sx, double *sy);
void life_camera_screen_to_world(const LifeCamera *camera, double sx, double sy,
                                 double *wx, double *wy);
bool life_camera_hit(const LifeCamera *camera, uint32_t world_w, uint32_t world_h,
                     double sx, double sy, size_t *index);
bool life_camera_site_rect(const LifeCamera *camera, uint32_t world_w, uint32_t world_h,
                           size_t index, double *x, double *y, double *w, double *h);
void life_camera_zoom_at(LifeCamera *camera, double factor, double sx, double sy);
void life_camera_pan_pixels(LifeCamera *camera, double dx, double dy);
void life_camera_clamp(const LifeCamera *camera, uint32_t world_w, uint32_t world_h,
                       double *center_x, double *center_y);

#endif
