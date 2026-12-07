#include "scope_capture_export.h"
#include <inttypes.h>

int scope_capture_export(FILE *out, uint32_t boot, uint32_t seq, unsigned rate,
    const uint16_t *analog, const uint8_t *logic, size_t count)
{
    if (!out || (!!analog == !!logic) || !rate || !count || count > 4096) return -1;
    for (size_t i=0; i<count; ++i) {
        if (logic ? logic[i]>3 : analog[i]>4095) return -1;
    }
    char id[32];
    snprintf(id,sizeof id,"jp1-%08" PRIx32 "-%08" PRIx32 "-%c",boot,seq,logic?'d':'a');
    if (fprintf(out,"{\"t\":\"header\",\"v\":1,\"id\":\"%s\",\"kind\":\"%s\","
                    "\"rate_hz\":%u,\"channels\":[%s],\"point\":\"JP1\",\"source\":\"bench\"}\n",
                id,logic?"logic":"analog_raw",rate,logic?"\"D0\",\"D1\"":"\"A0\"")<0) return -1;
    for (size_t base=0;base<count;base+=64) {
        if (fprintf(out,"{\"t\":\"samples\",\"id\":\"%s\",\"start\":%zu,\"samples\":[",id,base)<0) return -1;
        for (size_t i=base;i<count && i<base+64;++i) {
            if ((logic ? fprintf(out,"%s%u",i==base?"":",",(unsigned)logic[i])
                       : fprintf(out,"%s[%u]",i==base?"":",",(unsigned)analog[i]))<0) return -1;
        }
        if (fputs("]}\n",out)==EOF) return -1;
    }
    if (fprintf(out,"{\"t\":\"end\",\"id\":\"%s\",\"n\":%zu}\n",id,count)<0) return -1;
    return fflush(out)==EOF ? -1 : 0;
}
