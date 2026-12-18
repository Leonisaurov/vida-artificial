#include "life.h"
#include "../core/internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const unsigned char magic[8]={'L','I','F','E','1','7','\r','\n'};
typedef struct { FILE *file; uint64_t hash; bool ok; } Writer;
typedef struct { FILE *file; uint64_t hash; bool ok; } Reader;
static uint64_t mix(uint64_t h, unsigned char b) {
    return (h ^ b) * UINT64_C(1099511628211);
}
static void put_byte(Writer *s, unsigned char b) {
    s->hash=mix(s->hash,b);
    if (s->file && fputc(b,s->file)==EOF) s->ok=false;
}
static void put_num(Writer *s, uint64_t v, unsigned bytes) {
    for (unsigned k=0;k<bytes;++k) { put_byte(s,(unsigned char)v); v >>= 8u; }
}
static void payload(Writer *s, const LifeWorld *w) {
    for (unsigned i=0;i<sizeof magic;++i) put_byte(s,magic[i]);
    bool extended=(w->config.phases & LIFE_EXTENDED)!=0;
    bool open=(w->config.phases & LIFE_OPEN_ENERGY)!=0;
    bool spatial=(w->config.phases & LIFE_SPATIAL_ENERGY)!=0;
    bool bond_props=(w->config.phases & LIFE_BOND_PROPS)!=0;
    /* Version 5 marks worlds with component-dependent bond properties;
       versions 1-4 keep their original layout and hashes. */
    put_num(s,bond_props?5:spatial?4:open?3:extended?2:1,4); put_num(s,LIFE_RULE_VERSION,4);
    const LifeConfig *c=&w->config;
    put_num(s,c->width,4); put_num(s,c->height,4); put_num(s,c->density,4);
    put_num(s,c->heat,4); put_num(s,c->mutation,4); put_num(s,c->phases,4); put_num(s,c->flux,4); put_num(s,c->substeps,4);
    put_num(s,(uint32_t)c->mode,4); put_num(s,(uint32_t)c->boundary,4);
    if (open) {
        put_num(s,c->ext_mode,4); put_num(s,c->ext_stock,4);
        put_num(s,c->ext_rate,4); put_num(s,c->ext_period,4);
        put_num(s,c->ext_xfer,4);
        if (spatial) {
            put_num(s,c->supply_zone,4); put_num(s,c->sink_zone,4);
            put_num(s,c->sink_rate,4);
        }
        put_num(s,w->external.initial_reservoir,8);
        put_num(s,w->external.reservoir,8);
        put_num(s,w->external.inflow,8);
        put_num(s,w->external.supplied,8);
    }
    put_num(s,w->rng.state,8); put_num(s,w->rng.inc,8);
    const LifeHistory *h=&w->history;
    put_num(s,h->tick,8); put_num(s,h->births,8); put_num(s,h->mutations,8);
    put_num(s,h->deaths,8); put_num(s,h->next_id,8);
    put_num(s,h->initial_energy,8); put_num(s,h->initial_mass,8);
    put_num(s,h->initial_a,8); put_num(s,h->initial_b,8);
    put_num(s,h->energy_in,8); put_num(s,h->energy_out,8);
    for (unsigned g=0;g<4;++g) { put_num(s,h->exposure[g],8); put_num(s,h->offspring[g],8); }
    put_num(s,h->seed,8);
    for (size_t i=0;i<w->count;++i) {
        const LifeSite *p=&w->sites[i];
        put_num(s,p->type,1); put_num(s,p->bonds,1); put_num(s,p->gene,1);
        put_num(s,p->heat,4);
        if (extended) put_num(s,p->charge,1);
        if (c->mode == LIFE_CONTROL) {
            put_num(s,w->lineage[i],8); put_num(s,w->parent[i],8); put_num(s,w->born[i],8);
        }
    }
}
uint64_t life_hash(const LifeWorld *w) {
    Writer s={NULL,UINT64_C(14695981039346656037),true};
    payload(&s,w);
    return s.hash;
}
bool life_save(const LifeWorld *w, const char *path) {
    if (!path || !*path || !life_validate(w) || !life_balanced(w)) return false;
    size_t n=strlen(path);
    if (n > 4000) return false;
    char *tmp=malloc(n+32);
    if (!tmp) return false;
    FILE *f=NULL;
    for (unsigned k=0;k<100 && !f;++k) {
        (void)snprintf(tmp,n+32,"%s.tmp.%u",path,k);
        f=fopen(tmp,"wbx");
    }
    if (!f) { free(tmp); return false; }
    Writer s={f,UINT64_C(14695981039346656037),true};
    payload(&s,w);
    uint64_t hash=s.hash;
    for (unsigned k=0;k<8;++k) {
        if (fputc((unsigned char)hash,f)==EOF) s.ok=false;
        hash >>= 8u;
    }
    if (fclose(f)!=0) s.ok=false;
    if (s.ok && rename(tmp,path)!=0) s.ok=false;
    if (!s.ok) (void)remove(tmp);
    free(tmp);
    return s.ok;
}
static uint64_t get_num(Reader *s, unsigned bytes) {
    uint64_t v=0;
    for (unsigned k=0;k<bytes;++k) {
        int b=fgetc(s->file);
        if (b==EOF) { s->ok=false; return 0; }
        s->hash=mix(s->hash,(unsigned char)b);
        v |= (uint64_t)(unsigned char)b << (8u*k);
    }
    return v;
}
static int compare_ids(const void *a, const void *b) {
    uint64_t x=*(const uint64_t *)a, y=*(const uint64_t *)b;
    return (x>y)-(x<y);
}
static bool unique_lineages(const LifeWorld *w) {
    if (w->config.mode != LIFE_CONTROL) return true;
    size_t n=0;
    for (size_t i=0;i<w->count;++i) n+=w->sites[i].type == LIFE_R;
    if (n<2) return true;
    uint64_t *ids=malloc(n*sizeof *ids);
    if (!ids) return false;
    size_t k=0;
    for (size_t i=0;i<w->count;++i) if (w->sites[i].type == LIFE_R) ids[k++]=w->lineage[i];
    qsort(ids,n,sizeof *ids,compare_ids);
    bool ok=true;
    for (size_t i=1;i<n;++i) if (ids[i]==ids[i-1]) { ok=false; break; }
    free(ids);
    return ok;
}
bool life_load(LifeWorld *w, const char *path) {
    if (!w || !path) return false;
    FILE *f=fopen(path,"rb");
    if (!f) return false;
    Reader s={f,UINT64_C(14695981039346656037),true};
    bool ok=true;
    for (unsigned i=0;i<sizeof magic;++i) if (get_num(&s,1)!=magic[i]) ok=false;
    uint64_t version=get_num(&s,4);
    if ((version<1 || version>5) || get_num(&s,4)!=LIFE_RULE_VERSION) ok=false;
    LifeConfig c={0};
    c.width=(uint32_t)get_num(&s,4); c.height=(uint32_t)get_num(&s,4);
    c.density=(uint32_t)get_num(&s,4); c.heat=(uint32_t)get_num(&s,4);
    c.mutation=(uint32_t)get_num(&s,4); c.phases=(uint32_t)get_num(&s,4); c.flux=(uint32_t)get_num(&s,4); c.substeps=(uint32_t)get_num(&s,4);
    uint64_t mode=get_num(&s,4), boundary=get_num(&s,4);
    if (mode > LIFE_CONTROL || boundary > LIFE_CLOSED) ok=false;
    bool extended=(c.phases & LIFE_EXTENDED)!=0;
    bool open=(c.phases & LIFE_OPEN_ENERGY)!=0;
    bool spatial=(c.phases & LIFE_SPATIAL_ENERGY)!=0;
    bool bond_props=(c.phases & LIFE_BOND_PROPS)!=0;
    bool version_ok = version==1 ? !extended :
        version==2 ? (extended && !open && !bond_props) :
        version==3 ? (open && !spatial && !bond_props) :
        version==4 ? (extended && open && spatial && !bond_props) :
        (extended && bond_props);
    if (!version_ok) ok=false;
    LifeExternal ext={0};
    if (open) {
        c.ext_mode=(uint32_t)get_num(&s,4); c.ext_stock=(uint32_t)get_num(&s,4);
        c.ext_rate=(uint32_t)get_num(&s,4); c.ext_period=(uint32_t)get_num(&s,4);
        c.ext_xfer=(uint32_t)get_num(&s,4);
        if (version>=4 && spatial) {
            c.supply_zone=(uint32_t)get_num(&s,4); c.sink_zone=(uint32_t)get_num(&s,4);
            c.sink_rate=(uint32_t)get_num(&s,4);
        }
        ext.initial_reservoir=get_num(&s,8); ext.reservoir=get_num(&s,8);
        ext.inflow=get_num(&s,8); ext.supplied=get_num(&s,8);
    }
    c.mode=(LifeMode)mode; c.boundary=(LifeBoundary)boundary;
    LifeWorld tmp={0};
    if (!ok || !s.ok || !life_allocate(&tmp,&c)) { fclose(f); return false; }
    tmp.external=ext;
    tmp.rng.state=get_num(&s,8); tmp.rng.inc=get_num(&s,8);
    LifeHistory *h=&tmp.history;
    h->tick=get_num(&s,8); h->births=get_num(&s,8); h->mutations=get_num(&s,8);
    h->deaths=get_num(&s,8); h->next_id=get_num(&s,8);
    h->initial_energy=get_num(&s,8); h->initial_mass=get_num(&s,8);
    h->initial_a=get_num(&s,8); h->initial_b=get_num(&s,8);
    h->energy_in=get_num(&s,8); h->energy_out=get_num(&s,8);
    for (unsigned g=0;g<4;++g) { h->exposure[g]=get_num(&s,8); h->offspring[g]=get_num(&s,8); }
    h->seed=get_num(&s,8);
    for (size_t i=0;i<tmp.count && s.ok;++i) {
        LifeSite *p=&tmp.sites[i];
        p->type=(uint8_t)get_num(&s,1); p->bonds=(uint8_t)get_num(&s,1);
        p->gene=(uint8_t)get_num(&s,1); p->heat=(uint32_t)get_num(&s,4);
        p->charge=version>=2?(uint8_t)get_num(&s,1):0;
        if (c.mode == LIFE_CONTROL) {
            tmp.lineage[i]=get_num(&s,8); tmp.parent[i]=get_num(&s,8);
            tmp.born[i]=get_num(&s,8);
        }
    }
    uint64_t expected=0;
    for (unsigned k=0;k<8;++k) {
        int b=fgetc(f);
        if (b==EOF) { s.ok=false; break; }
        expected |= (uint64_t)(unsigned char)b << (8u*k);
    }
    ok=s.ok && expected==s.hash && fgetc(f)==EOF && !ferror(f);
    if (fclose(f)!=0) ok=false;
    if (!ok || !life_validate(&tmp) || !life_balanced(&tmp) || !unique_lineages(&tmp)) {
        life_world_destroy(&tmp);
        return false;
    }
    life_world_destroy(w);
    *w=tmp;
    return true;
}
