#include "life_view.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"%s:%d %s\n",__FILE__,__LINE__,#x); exit(1); } } while (0)
static uint32_t at(const unsigned char *p, size_t offset) {
    uint32_t v;
    memcpy(&v,p+offset,sizeof v);
    return v;
}
int main(void) {
    LifeConfig c=life_default_config();
    c.width=3; c.height=3; c.density=0; c.heat=0;
    LifeWorld w={0};
    CHECK(life_world_create(&w,&c,42));
    w.sites[0].type=LIFE_A;
    w.sites[1].type=LIFE_B;
    w.sites[2].heat=UINT32_MAX;
    unsigned char pixels[3*16+4];
    LifePalette p;
    memset(pixels,0xa5,sizeof pixels);
    life_palette_init(&p,LIFE_VIEW_MATTER,0);
    CHECK(life_view_write(&p,&w,pixels,16,sizeof pixels));
    CHECK(at(pixels,0)==0x4fc3f7ffu && at(pixels,4)==0xffb74dffu);
    CHECK(at(pixels,12)==0xa5a5a5a5u);
    CHECK(!life_view_write(&p,&w,pixels,11,sizeof pixels));
    CHECK(!life_view_write(&p,&w,pixels,16,43));
    life_palette_init(&p,LIFE_VIEW_HEAT,0);
    CHECK(life_view_write(&p,&w,pixels,16,sizeof pixels));
    CHECK(at(pixels,8)==p.colors[p.entries]);
    life_palette_init(&p,LIFE_VIEW_ENERGY,1000000);
    CHECK(life_view_write(&p,&w,pixels,16,sizeof pixels));
    CHECK(at(pixels,8)==p.colors[p.entries]);
    life_palette_init(&p,LIFE_VIEW_STRUCTURE,12);
    CHECK(life_view_write(&p,&w,pixels,16,sizeof pixels));
    CHECK(at(pixels,0)==0x101822ffu);
    /* Extended type D has its own matter colour. */
    life_palette_init(&p,LIFE_VIEW_MATTER,0);
    w.sites[0].type=LIFE_D;
    CHECK(life_view_write(&p,&w,pixels,16,sizeof pixels));
    CHECK(at(pixels,0)==0xb388ffffu);
    /* Charge view maps the local usable-energy store (0..LIFE_CHARGE_MAX). */
    life_palette_init(&p,LIFE_VIEW_CHARGE,0);
    CHECK(p.scale==LIFE_CHARGE_MAX && p.entries==LIFE_CHARGE_MAX);
    w.sites[0].charge=3; w.sites[1].charge=LIFE_CHARGE_MAX;
    CHECK(life_view_write(&p,&w,pixels,16,sizeof pixels));
    CHECK(at(pixels,0)==p.colors[3] && at(pixels,4)==p.colors[p.entries]);
    CHECK(at(pixels,8)==p.colors[0]);
    life_world_destroy(&w);
    puts("View tests passed");
    return 0;
}
