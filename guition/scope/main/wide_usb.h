#pragma once
#include "checked_usb.h"
#include "scope_logic_view.h"

enum { WIDE_COUNT=55296, WIDE_BYTES=WIDE_COUNT/4, WIDE_SPAN=50000, WIDE_PRE=5000, WIDE_CHUNK=96 };
static inline uint32_t wide_crc32(const uint8_t *data,size_t count)
{
    uint32_t crc=UINT32_MAX;
    for(size_t i=0;i<count;i++){
        crc^=data[i];
        for(unsigned j=0;j<8;j++) crc=(crc>>1)^(crc&1u ? UINT32_C(0xedb88320):0);
    }
    return ~crc;
}
static inline live_result_t checked_wide_frame(checked_usb_t io,uint32_t boot,uint32_t seq,
                                                const uint8_t *data,size_t bytes)
{
    if(!data || bytes!=WIDE_BYTES) return LIVE_FORMAT;
    const logic_window_t w=logic_view_window_span(data,WIDE_COUNT,WIDE_PRE,WIDE_SPAN,true,true);
    const uint32_t crc=wide_crc32(data,bytes);
    char id[17],line[256];
    const char hex[]="0123456789abcdef";
    snprintf(id,sizeof id,"%08" PRIx32 "%08" PRIx32,boot,seq);
    int len=snprintf(line,sizeof line,"\nWIDE1 BEGIN %s %u %u %u %u %d\n",
                     id,(unsigned)LOGIC_VIEW_NOMINAL_RATE,(unsigned)WIDE_COUNT,w.start,(unsigned)WIDE_SPAN,
                     w.locked?WIDE_PRE:-1);
    if(len<=0 || len>=(int)sizeof line) return LIVE_FORMAT;
    if(io.put(io.ctx,line,(size_t)len)!=(size_t)len) return LIVE_WRITE;
    for(size_t base=0;base<bytes;base+=WIDE_CHUNK){
        len=snprintf(line,sizeof line,"WIDE1 DATA %s %zu ",id,base);
        const size_t n=bytes-base<WIDE_CHUNK?bytes-base:WIDE_CHUNK;
        if(len<=0 || (size_t)len+2*n+1>sizeof line) return LIVE_FORMAT;
        for(size_t i=0;i<n;i++){
            const uint8_t x=data[base+i];
            line[len++]=hex[x>>4];line[len++]=hex[x&15];
        }
        line[len++]='\n';
        if(io.put(io.ctx,line,(size_t)len)!=(size_t)len) return LIVE_WRITE;
    }
    if(!io.drain(io.ctx)) return LIVE_BODY_DRAIN;
    len=snprintf(line,sizeof line,"WIDE1 END %s %zu %08" PRIx32 "\n",id,bytes,crc);
    if(len<=0 || len>=(int)sizeof line) return LIVE_FORMAT;
    if(io.put(io.ctx,line,(size_t)len)!=(size_t)len) return LIVE_END_WRITE;
    return io.drain(io.ctx)?LIVE_OK:LIVE_END_DRAIN;
}
