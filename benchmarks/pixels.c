#include "life_view.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Reference implementation of the original per-pixel thermal conversion. */
static void reference(const LifeWorld *w, LifeView view, uint32_t *out) {
    double scale=(w->config.heat>12?w->config.heat:12)+(view==LIFE_VIEW_ENERGY?7:0);
    for (size_t i=0;i<w->count;++i) {
        LifeSite s=w->sites[i];
        double value=s.heat;
        if (view==LIFE_VIEW_ENERGY)
            value+=life_types[s.type].internal+!!(s.bonds & LIFE_E)+!!(s.bonds & LIFE_S);
        double f=value/scale;
        if (f>1) f=1;
        unsigned r=(unsigned)(255*f), g=(unsigned)(220*f*f), b=(unsigned)(35+80*(1-f));
        out[i]=(r<<24u)|(g<<16u)|(b<<8u)|255u;
    }
}
int main(void) {
    for (unsigned size=256;size<=1024;size*=2) {
        LifeConfig c=life_default_config();
        c.width=size; c.height=size;
        LifeWorld w={0};
        if (!life_world_create(&w,&c,42)) return 1;
        size_t bytes=w.count*sizeof(uint32_t);
        uint32_t *a=malloc(bytes), *b=malloc(bytes);
        if (!a || !b) return 1;
        for (unsigned mode=LIFE_VIEW_HEAT;mode<=LIFE_VIEW_ENERGY;++mode) {
            LifePalette palette;
            life_palette_init(&palette,(LifeView)mode,c.heat);
            reference(&w,(LifeView)mode,a);
            if (!life_view_write(&palette,&w,b,size*4u,bytes) || memcmp(a,b,bytes)) {
                fputs("Pixel mismatch\n",stderr); return 1;
            }
            const unsigned frames=100;
            clock_t start=clock();
            uint64_t checksum=0;
            for (unsigned f=0;f<frames;++f) {
                reference(&w,(LifeView)mode,a);
                checksum+=a[(size_t)f*997u%w.count];
            }
            double old=(double)(clock()-start)/CLOCKS_PER_SEC;
            start=clock();
            for (unsigned f=0;f<frames;++f) {
                if (!life_view_write(&palette,&w,b,size*4u,bytes)) return 1;
                checksum+=b[(size_t)f*997u%w.count];
            }
            double updated=(double)(clock()-start)/CLOCKS_PER_SEC;
            printf("size=%u view=%s frames=%u reference_cpu=%.6f palette_cpu=%.6f checksum=%" PRIu64 "\n",
                   size,mode==LIFE_VIEW_HEAT?"heat":"energy",frames,old,updated,checksum);
        }
        free(a); free(b); life_world_destroy(&w);
    }
    return 0;
}
