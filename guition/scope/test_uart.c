#include "uart_decode.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint8_t bits[3000], raw[8192];
static size_t bit_count;
static uart_event got[280];
static size_t seen;

static void put(unsigned value,unsigned count)
{
    while(count--){assert(bit_count<sizeof bits);bits[bit_count++]=value;}
}
static void byte(unsigned v,bool good)
{
    put(0,1);
    for(unsigned i=0;i<8;i++)put((v>>i)&1,1);
    put(good,1);
}
static size_t pack(unsigned width,unsigned phase,unsigned lane)
{
    size_t n=0;memset(raw,0,sizeof raw);
    for(unsigned t=phase;t/width<bit_count;t+=1000,++n){
        const unsigned decoy=(unsigned)(n&1);
        assert(n/4<sizeof raw);
        raw[n/4]|=(bits[t/width]<<lane|decoy<<(lane^1u))<<(2*(n%4));
    }
    return n;
}
static bool save(void *unused,uart_event e)
{
    (void)unused;assert(seen<sizeof got/sizeof *got);
    assert(!seen||got[seen-1].at<e.at);
    got[seen++]=e;return true;
}
static bool stop_once(void *unused,uart_event e)
{save(unused,e);return false;}
static void run(unsigned width,unsigned phase,unsigned lane)
{
    seen=0;size_t n=pack(width,phase,lane);
    assert(scope_uart_decode(raw,n,lane,1000000,save,NULL));
}
int main(void)
{
    put(1,18);
    for(unsigned v=0;v<=255;v++)byte(v,true);
    put(1,3);
    const unsigned widths[]={8500,8681,8860};
    unsigned trials=0;
    for(unsigned w=0;w<sizeof widths/sizeof *widths;w++)for(unsigned lane=0;lane<2;lane++)
        for(unsigned phase=0;phase<1000;phase+=37){
            run(widths[w],phase,lane);
            assert(seen==256);
            for(unsigned k=0;k<256;k++)assert(got[k].kind==UART_BYTE&&got[k].value==k);
            trials++;
        }
    printf("PASS: UART all byte values, back-to-back, both packed lanes, %u phase/baud trials.\n",trials);

    bit_count=0;put(0,30);put(1,4);byte(0x55,true);put(1,18);byte(0xa6,false);put(1,18);byte(0x5a,true);
    put(0,1);put(1,2); /* partial frame after a valid stop */
    run(8681,333,0);
    assert(seen==3);
    assert(got[0].kind==UART_FRAME_ERROR);
    assert(got[1].kind==UART_BYTE&&got[1].value==0x5a);
    assert(got[2].kind==UART_PARTIAL);

    bit_count=0;put(1,18);byte('A',true);byte('B',true);
    size_t n=pack(8681,0,1);seen=0;
    assert(scope_uart_decode(raw,n,1,1000000,stop_once,NULL));
    assert(seen==1&&got[0].value=='A');
    assert(!scope_uart_decode(raw,n,2,1000000,save,NULL));
    assert(!scope_uart_decode(raw,n,1,500000,save,NULL));
    assert(!scope_uart_decode(NULL,n,1,1000000,save,NULL));
    puts("PASS: UART idle sync, clipped frame rejection, stop error recovery, sink limit and invalid input.");
}
