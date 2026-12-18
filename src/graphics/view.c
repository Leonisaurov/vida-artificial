#include "life_view.h"

#include <math.h>
#include <string.h>

static uint32_t rgba(unsigned r, unsigned g, unsigned b) {
    return (r<<24u)|(g<<16u)|(b<<8u)|255u;
}
static unsigned degree(unsigned b) {
    unsigned n=0;
    for (;b;b&=b-1u) ++n;
    return n;
}
void life_palette_init(LifePalette *p, LifeView view, uint32_t heat) {
    static const uint32_t matter[]={0x101822ffu,0x4fc3f7ffu,0xffb74dffu,0x81c784ffu,
                                    0xe573ccffu,0xb388ffffu};
    p->view=view;
    if (heat > 1000000u) heat=1000000u;
    p->scale=(heat>12u?heat:12u)+(view==LIFE_VIEW_ENERGY?7u:0u);
    if (view==LIFE_VIEW_CHARGE) p->scale=LIFE_CHARGE_MAX;
    p->entries=p->scale<LIFE_PALETTE_MAX?p->scale:LIFE_PALETTE_MAX;
    memcpy(p->matter,matter,sizeof matter);
    for (unsigned i=0;i<16;++i) {
        unsigned d=degree(i);
        p->structure[i]=d?rgba(40u+55u*d,180u,220u-35u*d):matter[0];
    }
    if (view==LIFE_VIEW_CHARGE) {
        for (uint32_t i=0;i<=p->entries;++i) {
            double f=sqrt((double)i/p->entries);
            p->colors[i]=rgba((unsigned)(12+208*f),(unsigned)(35+210*f),
                              (unsigned)(50+205*f));
        }
        return;
    }
    if (view!=LIFE_VIEW_HEAT && view!=LIFE_VIEW_ENERGY) return;
    for (uint32_t i=0;i<=p->entries;++i) {
        double f=(double)i/p->entries;
        p->colors[i]=rgba((unsigned)(255*f),(unsigned)(220*f*f),(unsigned)(35+80*(1-f)));
    }
}
static uint32_t color(const LifePalette *p, LifeSite s) {
    if (p->view==LIFE_VIEW_MATTER) return p->matter[s.type];
    if (p->view==LIFE_VIEW_STRUCTURE)
        return s.type==LIFE_R?p->matter[LIFE_R]:p->structure[s.bonds & 15u];
    if (p->view==LIFE_VIEW_CHARGE) {
        uint32_t value=s.charge;
        if (value>=p->scale) return p->colors[p->entries];
        return p->colors[value];
    }
    if (s.heat>=p->scale) return p->colors[p->entries];
    uint32_t value=s.heat;
    if (p->view==LIFE_VIEW_ENERGY)
        value+=life_types[s.type].internal+!!(s.bonds & LIFE_E)+!!(s.bonds & LIFE_S)+s.charge;
    if (value>=p->scale) return p->colors[p->entries];
    uint32_t index=p->entries==p->scale?value:
        (uint32_t)((uint64_t)value*p->entries/p->scale);
    return p->colors[index];
}
bool life_view_write(const LifePalette *p, const LifeWorld *w,
                     void *pixels, size_t pitch, size_t bytes) {
    if (!p || !w || !w->sites || !pixels || p->view<LIFE_VIEW_MATTER || p->view>LIFE_VIEW_CHARGE) return false;
    size_t row=(size_t)w->config.width*sizeof(uint32_t), height=w->config.height;
    if (!height || pitch<row || bytes<row || (height-1)>(bytes-row)/pitch) return false;
    for (size_t y=0;y<height;++y) {
        unsigned char *dst=(unsigned char *)pixels+y*pitch;
        const LifeSite *src=w->sites+y*w->config.width;
        for (size_t x=0;x<w->config.width;++x) {
            uint32_t v=color(p,src[x]);
            memcpy(dst+x*sizeof v,&v,sizeof v);
        }
    }
    return true;
}
