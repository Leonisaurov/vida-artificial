#include "life_camera.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
static int near(double a, double b, double eps) { return fabs(a - b) <= eps; }

int main(void) {
    LifeCamera c;
    life_camera_init(&c, 40.0, 100.0, 800.0, 600.0, 0.05, 64.0);
    life_camera_fit(&c, 28, 20);
    CHECK(near(c.scale, 800.0 * 0.92 / 28.0, 1e-9));
    double sx, sy, wx, wy;
    life_camera_world_to_screen(&c, 14.0, 10.0, &sx, &sy);
    CHECK(near(sx, 40.0 + 400.0, 1e-9) && near(sy, 100.0 + 300.0, 1e-9));
    life_camera_screen_to_world(&c, sx, sy, &wx, &wy);
    CHECK(near(wx, 14.0, 1e-9) && near(wy, 10.0, 1e-9));

    /* Site rectangles and hit testing, including viewport offsets and margins. */
    double rx, ry, rw, rh;
    CHECK(life_camera_site_rect(&c, 28, 20, (size_t)5 * 28 + 4, &rx, &ry, &rw, &rh));
    CHECK(near(rw, c.scale, 1e-9) && near(rh, c.scale, 1e-9));
    size_t hit = 999;
    CHECK(life_camera_hit(&c, 28, 20, rx + rw * 0.1, ry + rh * 0.9, &hit));
    CHECK(hit == (size_t)5 * 28 + 4);
    CHECK(life_camera_hit(&c, 28, 20, rx + rw * 0.99, ry + rh * 0.01, &hit));
    CHECK(life_camera_hit(&c, 28, 20, rx + rw - 1e-6, ry + rh - 1e-6, &hit));
    CHECK(hit == (size_t)5 * 28 + 4);
    life_camera_site_rect(&c, 28, 20, 0, &rx, &ry, &rw, &rh);
    CHECK(!life_camera_hit(&c, 28, 20, rx - 0.5, ry, &hit));
    CHECK(!life_camera_hit(&c, 28, 20, 39.0, 101.0, &hit)); /* outside viewport */
    CHECK(!life_camera_hit(&c, 28, 20, 40.0, 100.0, &hit)); /* margin, outside world */
    CHECK(!life_camera_site_rect(&c, 28, 20, 28 * 20, &rx, &ry, &rw, &rh));

    /* Zoom keeps the world point under the cursor fixed. */
    double mx = 520.0, my = 260.0, before_x, before_y, after_x, after_y;
    life_camera_screen_to_world(&c, mx, my, &before_x, &before_y);
    double old_scale = c.scale;
    life_camera_zoom_at(&c, 1.25, mx, my);
    CHECK(c.scale > old_scale);
    life_camera_screen_to_world(&c, mx, my, &after_x, &after_y);
    CHECK(near(before_x, after_x, 1e-9) && near(before_y, after_y, 1e-9));
    life_camera_zoom_at(&c, 0.8, mx, my);
    CHECK(near(c.scale, old_scale, 1e-9));
    for (int i = 0; i < 100; ++i) life_camera_zoom_at(&c, 1.5, mx, my);
    CHECK(near(c.scale, 64.0, 1e-12));
    for (int i = 0; i < 100; ++i) life_camera_zoom_at(&c, 0.5, mx, my);
    CHECK(near(c.scale, 0.05, 1e-12));

    /* Panning and clamping. */
    life_camera_fit(&c, 28, 20);
    double cx0 = c.center_x, cy0 = c.center_y;
    life_camera_pan_pixels(&c, c.scale * 2.0, -c.scale * 3.0);
    CHECK(near(c.center_x, cx0 - 2.0, 1e-9) && near(c.center_y, cy0 + 3.0, 1e-9));
    double clx = 100.0, cly = -50.0;
    life_camera_clamp(&c, 28, 20, &clx, &cly);
    CHECK(near(clx, 28.0, 0) && near(cly, 0.0, 0));

    /* Resize and high-DPI output scaling preserve the same mapping. */
    life_camera_fit(&c, 28, 20);
    LifeCamera hi = c;
    life_camera_init(&hi, 80.0, 200.0, 1600.0, 1200.0, 0.05, 64.0);
    life_camera_fit(&hi, 28, 20);
    CHECK(near(hi.scale, c.scale * 2.0, 1e-9));
    double hx, hy, lx, ly;
    life_camera_site_rect(&hi, 28, 20, (size_t)5 * 28 + 4, &hx, &hy, &rw, &rh);
    life_camera_site_rect(&c, 28, 20, (size_t)5 * 28 + 4, &lx, &ly, &rw, &rh);
    CHECK(near(hx, lx * 2.0, 1e-6));
    CHECK(near(hy, ly * 2.0, 1e-6));
    CHECK(life_camera_hit(&hi, 28, 20, hx + 2.0, hy + 2.0, &hit));
    CHECK(life_camera_hit(&c, 28, 20, lx + 1.0, ly + 1.0, &hit));
    CHECK(hit == (size_t)5 * 28 + 4);
    life_camera_resize(&c, 10.0, 20.0, 500.0, 400.0);
    CHECK(near(c.viewport_w, 500.0, 0) && near(c.viewport_h, 400.0, 0));
    life_camera_fit(&c, 28, 20);
    CHECK(c.scale <= 500.0 / 28.0 && c.scale * 28.0 <= 500.0);
    CHECK(c.scale * 20.0 <= 400.0);

    puts("Camera geometry tests passed");
    return 0;
}
