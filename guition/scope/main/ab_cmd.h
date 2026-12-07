#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

typedef struct { unsigned used; bool bad; char line[11]; } ab_cmd_t;
static inline unsigned ab_cmd_feed(ab_cmd_t *p,uint8_t c)
{
    if(c=='\n') {
        const unsigned ok=p->bad?0:
            p->used==9 && memcmp(p->line,"SCOPE AB1",9)==0?7:
            p->used==11 && memcmp(p->line,"SCOPE LIVE1",11)==0?9:
            p->used==11 && memcmp(p->line,"SCOPE WIDE1",11)==0?10:0;
        p->used=0;p->bad=false;
        return ok;
    }
    if(!p->bad){
        if(p->used>=sizeof p->line || c<0x20 || c>0x7e) p->bad=true;
        else p->line[p->used++]=(char)c;
    }
    return false;
}
