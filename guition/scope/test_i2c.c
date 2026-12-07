#include "i2c_decode.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint8_t fixture[2048];
static size_t n, used;
static i2c_event events[64];
static void put(unsigned clk,unsigned data,unsigned span) {
    for(unsigned j=0;j<span;j++,n++){
        assert(n<sizeof fixture*4);
        fixture[n/4]|=(clk+2*data)<<(2*(n%4));
    }
}
static void bit(unsigned b,unsigned low) {put(0,b,low);put(1,b,5);put(0,b,1);}
static void byte(unsigned v,bool ack,unsigned stretch) {
    for(int i=7;i>=0;i--) bit((v>>i)&1,i==3?stretch:4);
    bit(!ack,4);
}
static void start(void) {put(1,1,6);put(1,0,6);put(0,0,4);}
static void restart(void) {put(0,1,5);start();}
static void stop(void) {put(0,0,5);put(1,0,5);put(1,1,6);}
static void reset(void) {memset(fixture,0,sizeof fixture);n=used=0;}
static void save(void *unused,i2c_event e){
    (void)unused;assert(used<sizeof events/sizeof *events);
    assert(!used || events[used-1].at<=e.at); events[used++]=e;
}
static void run(void) {assert(i2c_decode(fixture,n,0,1,save,NULL));}
static void expect(size_t i,i2c_kind kind,unsigned v,bool ack,bool read) {
    assert(i<used && events[i].kind==kind && events[i].value==v);
    assert(events[i].ack==ack && events[i].read==read);
}

int main(void) {
    reset();start();byte(0xd0,true,4);byte(0x00,true,24);
    restart();byte(0xd1,true,4);byte(0x37,false,4);stop();run();
    assert(used==7);
    expect(0,I2C_START,0,false,false);expect(1,I2C_ADDRESS,0x68,true,false);
    expect(2,I2C_DATA,0x00,true,false);expect(3,I2C_RESTART,0,false,false);
    expect(4,I2C_ADDRESS,0x68,true,true);expect(5,I2C_DATA,0x37,false,true);
    expect(6,I2C_STOP,0,false,true);
    // Exact packed byte lane order: swap channels and decode with swapped mapping.
    for(size_t i=0;i<(n+3)/4;i++) fixture[i]=((fixture[i]&0x55)<<1)|((fixture[i]&0xaa)>>1);
    used=0;assert(i2c_decode(fixture,n,1,0,save,NULL));expect(5,I2C_DATA,0x37,false,true);
    puts("PASS: packed lanes, START/STOP, repeated START, 0x68 W/R, ACK/NACK, clock stretch.");

    reset();start();byte(0xa0,false,4);stop();run();assert(used==3);
    expect(1,I2C_ADDRESS,0x50,false,false);
    reset();start();bit(1,4);bit(0,4);run();assert(used==2);
    expect(1,I2C_PARTIAL,2,false,false);
    reset();put(0,1,10);byte(0x55,true,4);stop();run();assert(!used);
    reset();start();put(1,1,5);stop();start();byte(0x54,true,4);stop();run();
    assert(used==5);expect(1,I2C_AMBIGUOUS,0,false,false);expect(3,I2C_ADDRESS,0x2a,true,false);
    reset();start();byte(0xf4,true,4);byte(0x42,true,4);stop();run();
    expect(1,I2C_ADDRESS10_PREFIX,0xf4,true,false);
    puts("PASS: missing ACK, cut frame, capture starts mid-byte, ambiguous edge and resync, 10-bit prefix not mislabelled.");
}
