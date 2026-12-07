#include "scope_sim.h"
#include <inttypes.h>

scope_sample_t scope_sim_at(uint32_t us)
{
    const int k = (int)(us % 500);
    const int triangle = k < 250 ? k : 500-k;
    return (scope_sample_t){
        .mv = (int16_t)(-1500 + triangle*12),
        .bits = (uint8_t)(((us % 1000 >= 500) ? 1 : 0) |
                          ((us % 2000 >= 1000) ? 2 : 0))};
}

int scope_sim_export(FILE *out, uint32_t boot, uint32_t seq, bool logic)
{
    char id[32];
    snprintf(id, sizeof id, "sim-%08" PRIx32 "-%08" PRIx32 "-%c", boot, seq, logic?'d':'a');
    if (fprintf(out, "{\"t\":\"header\",\"v\":1,\"id\":\"%s\",\"kind\":\"%s\",\"rate_hz\":%d,"
                     "\"channels\":[%s],\"point\":\"SIM-Guition\",\"source\":\"synthetic\"}\n",
                id, logic?"logic":"analog_mv", SCOPE_CAPTURE_RATE,
                logic?"\"D0\",\"D1\"":"\"A0\"") < 0) return -1;
    for (unsigned base = 0; base < SCOPE_CAPTURE_COUNT; base += 40) {
        if (fprintf(out, "{\"t\":\"samples\",\"id\":\"%s\",\"start\":%u,\"samples\":[", id, base) < 0)
            return -1;
        for (unsigned j = 0; j < 40; ++j) {
            scope_sample_t s = scope_sim_at((base+j) * (1000000/SCOPE_CAPTURE_RATE));
            if ((logic ? fprintf(out,"%s%u",j?",":"",(unsigned)s.bits)
                       : fprintf(out,"%s[%d]",j?",":"",(int)s.mv)) < 0) return -1;
        }
        if (fputs("]}\n",out) == EOF) return -1;
    }
    if (fflush(out) == EOF || fprintf(out,"{\"t\":\"end\",\"id\":\"%s\",\"n\":%d}\n",
                                      id, SCOPE_CAPTURE_COUNT) < 0) return -1;
    return fflush(out) == EOF ? -1 : 0;
}
