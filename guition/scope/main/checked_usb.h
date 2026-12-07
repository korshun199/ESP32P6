#pragma once
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    void *ctx;
    size_t (*put)(void *ctx,const void *data,size_t bytes);
    bool (*drain)(void *ctx);
} checked_usb_t;

typedef enum { LIVE_OK, LIVE_FORMAT, LIVE_WRITE, LIVE_BODY_DRAIN, LIVE_END_WRITE, LIVE_END_DRAIN } live_result_t;

typedef struct {
    checked_usb_t sink;
    size_t accepted, requested, returned;
} usb_tx_probe_t;

static inline size_t usb_tx_probe_put(void *ctx,const void *data,size_t bytes)
{
    usb_tx_probe_t *p=ctx;
    p->requested=bytes;
    p->returned=p->sink.put(p->sink.ctx,data,bytes);
    if(p->returned<=bytes) p->accepted+=p->returned;
    return p->returned;
}

static inline bool usb_tx_probe_drain(void *ctx)
{
    usb_tx_probe_t *p=ctx;
    return p->sink.drain(p->sink.ctx);
}

static inline checked_usb_t usb_tx_probe_io(usb_tx_probe_t *p)
{
    return (checked_usb_t){p,usb_tx_probe_put,usb_tx_probe_drain};
}


/* A terminator is queued only when the complete body has drained. If the
 * last drain fails, some or all of the terminator may already be on the wire;
 * the instrument reports the failure and only the host can validate receipt. */
static inline live_result_t checked_live_frame(checked_usb_t io, uint32_t boot, uint32_t seq,
                                              unsigned hz,const uint8_t *data,size_t count)
{
    if(!data || !count || count>4096 || !hz) return LIVE_FORMAT;
    for(size_t i=0;i<count;i++) if(data[i]>3) return LIVE_FORMAT;
    char line[256];
    char id[32];
    snprintf(id,sizeof id,"jp1-%08" PRIx32 "-%08" PRIx32 "-d",boot,seq);
    int len=snprintf(line,sizeof line,"\n{\"t\":\"header\",\"v\":1,\"id\":\"%s\",\"kind\":\"logic\",\"rate_hz\":%u,"
                     "\"channels\":[\"D0\",\"D1\"],\"point\":\"JP1\",\"source\":\"bench\"}\n",id,hz);
    if(len<=0 || len>=(int)sizeof line) return LIVE_FORMAT;
    if(io.put(io.ctx,line,(size_t)len)!=(size_t)len) return LIVE_WRITE;
    for(size_t base=0;base<count;base+=64) {
        len=snprintf(line,sizeof line,"{\"t\":\"samples\",\"id\":\"%s\",\"start\":%zu,\"samples\":[",id,base);
        if(len<=0 || (size_t)len+131>=sizeof line) return LIVE_FORMAT;
        for(size_t i=base;i<base+64 && i<count;i++) {
            if(i!=base) line[len++]=',';
            line[len++]='0'+data[i];
        }
        memcpy(line+len,"]}\n",3);len+=3;
        if(io.put(io.ctx,line,(size_t)len)!=(size_t)len) return LIVE_WRITE;
    }
    if(!io.drain(io.ctx)) return LIVE_BODY_DRAIN;
    len=snprintf(line,sizeof line,"{\"t\":\"end\",\"id\":\"%s\",\"n\":%zu}\n",id,count);
    if(len<=0 || len>=(int)sizeof line) return LIVE_FORMAT;
    if(io.put(io.ctx,line,(size_t)len)!=(size_t)len) return LIVE_END_WRITE;
    return io.drain(io.ctx)?LIVE_OK:LIVE_END_DRAIN;
}
