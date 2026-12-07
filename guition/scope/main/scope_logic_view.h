#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { LOGIC_VIEW_SAMPLES = 55296, LOGIC_VIEW_NOMINAL_RATE = 1000000 };
typedef struct { uint16_t x; uint8_t level; } logic_vertex_t;

static inline unsigned logic_view_x(unsigned sample, unsigned rate, unsigned span_us, unsigned width)
{
    if(rate==LOGIC_VIEW_NOMINAL_RATE && span_us && span_us<=UINT16_MAX && width<=UINT16_MAX) {
        if(sample>=span_us) return width;
        return (sample*width+span_us/2)/span_us;
    }
    const uint64_t denom=(uint64_t)rate*span_us;
    const uint64_t mapped=((uint64_t)sample*1000000*width + denom/2)/denom;
    return (unsigned)(mapped>width ? width : mapped);
}

static inline uint8_t logic_frame_value(const uint8_t *raw,unsigned n,bool packed)
{
    return packed?(raw[n/4] >> (2*(n%4)))&3u:raw[n]&3u;
}

/* Draw exact levels at pixel precision. A sub-pixel pulse still draws one
 * vertical excursion. Never extend the waveform past the last real sample. */
static inline size_t logic_view_trace_from(const uint8_t *raw, unsigned start, unsigned count,
                                           unsigned ch, unsigned rate, unsigned span_us, unsigned width,
                                           logic_vertex_t *out, size_t cap, bool packed)
{
    if(!raw || !out || !count || !rate || !span_us || width>65535 || ch>1 || cap<3*((size_t)width+1)+2)
        return 0;
    uint64_t last=(uint64_t)rate*span_us/1000000;
    if(last>=count) last=count-1;
    size_t n=0;
    uint8_t level=(logic_frame_value(raw,start,packed)>>ch)&1u;
    out[n++]=(logic_vertex_t){0,level};
    for(unsigned i=1;i<=last;) {
        const unsigned x=logic_view_x(i,rate,span_us,width);
        bool changed=false;
        unsigned j=i;
        for(;j<=last && logic_view_x(j,rate,span_us,width)==x;j++)
            changed |= ((logic_frame_value(raw,start+j,packed)>>ch)&1u)!=level;
        const uint8_t end=(logic_frame_value(raw,start+j-1,packed)>>ch)&1u;
        if(changed) {
            out[n++]=(logic_vertex_t){(uint16_t)x,level};
            out[n++]=(logic_vertex_t){(uint16_t)x,(uint8_t)!level};
            if(end==level) out[n++]=(logic_vertex_t){(uint16_t)x,level};
        }
        level=end;
        i=j;
    }
    const unsigned last_x=logic_view_x((unsigned)last,rate,span_us,width);
    if(out[n-1].x!=last_x) out[n++]=(logic_vertex_t){(uint16_t)last_x,level};
    return n;
}

static inline size_t logic_view_trace(const uint8_t *raw,unsigned count,unsigned ch,unsigned rate,
                                      unsigned span_us,unsigned width,logic_vertex_t *out,size_t cap)
{
    return logic_view_trace_from(raw,0,count,ch,rate,span_us,width,out,cap,false);
}

typedef struct { unsigned start; bool locked; } logic_window_t;

/* One division of genuine pretrigger samples. If no qualifying edge exists,
 * return the full free-running frame and keep zero at its first sample. */
static inline logic_window_t logic_view_window_span(const uint8_t *raw,unsigned count,
                                                    unsigned pre,unsigned span,bool trigger,bool packed)
{
    if(trigger && raw && pre && pre<count && span>=pre && span<count) {
        const unsigned limit=count-1-(span-pre);
        for(unsigned i=pre;i<=limit;i++) {
            if(!(logic_frame_value(raw,i-1,packed)&1) && (logic_frame_value(raw,i,packed)&1))
                return (logic_window_t){i-pre,true};
        }
    }
    return (logic_window_t){0,false};
}
static inline logic_window_t logic_view_window(const uint8_t *raw,unsigned count,unsigned pre,bool trigger)
{
    return logic_view_window_span(raw,count,pre,pre,trigger,false);
}

typedef struct { bool running, pending, accept; } logic_run_state_t;
static inline bool logic_scheduler_wants_frame(logic_run_state_t s, bool visible)
{
    return visible && s.running && !s.pending;
}
static inline void logic_scheduler_begin(logic_run_state_t *s)
{
    s->pending=true;
    s->accept=true;
}
static inline void logic_scheduler_pause(logic_run_state_t *s)
{
    s->running=false;
    s->accept=false;
}
static inline bool logic_scheduler_finish(logic_run_state_t *s,bool visible)
{
    const bool show=s->pending && s->accept && visible;
    s->pending=false;
    s->accept=false;
    return show;
}
