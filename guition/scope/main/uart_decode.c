#include "uart_decode.h"

static unsigned level(const uint8_t *raw,size_t at,unsigned lane)
{
    return (raw[at/4]>>(2*(at%4)+lane))&1u;
}

bool scope_uart_decode(const uint8_t *raw,size_t count,unsigned lane,unsigned sample_hz,
                       uart_sink emit,void *arg)
{
    if(!raw||!emit||lane>1||sample_hz<8*SCOPE_UART_BAUD) return false;
    size_t off[10];
    for(unsigned bit=0;bit<10;bit++)
        off[bit]=(size_t)(((uint64_t)(2*bit+1)*sample_hz)/(2*SCOPE_UART_BAUD));
    const size_t idle_needed=off[8];
    size_t high=0;
    bool synchronized=false;
    for(size_t at=0;at<count;++at){
        if(level(raw,at,lane)){
            if(high<idle_needed) ++high;
            continue;
        }
        const bool start=high&&(synchronized||high>=idle_needed);
        high=0;
        if(!start)continue;
        if(count-at<=off[0]){
            emit(arg,(uart_event){UART_PARTIAL,at,0});break;
        }
        if(level(raw,at+off[0],lane))continue; /* Short low glitch. */
        if(count-at<=off[9]){
            emit(arg,(uart_event){UART_PARTIAL,at,0});break;
        }
        uint8_t byte=0;
        for(unsigned bit=0;bit<8;bit++)
            byte|=level(raw,at+off[bit+1],lane)<<bit;
        const bool stop=level(raw,at+off[9],lane);
        if(!emit(arg,(uart_event){stop?UART_BYTE:UART_FRAME_ERROR,at,stop?byte:0}))break;
        synchronized=stop;
        at+=off[9];
        high=stop?1:0;
    }
    return true;
}
