#include "i2c_decode.h"

static unsigned get(const uint8_t *p,size_t n)
{
    return (p[n/4]>>(2*(n%4)))&3u;
}

bool i2c_decode(const uint8_t *raw,size_t count,unsigned scl,unsigned sda,
                i2c_sink emit,void *arg)
{
    if(!raw || !count || !emit || scl>1 || sda>1 || scl==sda) return false;
    const unsigned clock=1u<<scl,data=1u<<sda;
    unsigned prev=get(raw,0), bits=0, value=0;
    bool active=false,first=false,ten=false,rd=false,pending=false,level=false;
    for(size_t i=1;i<count;i++){
        const unsigned now=get(raw,i);
        const bool hi=now&clock, was_hi=prev&clock, d=now&data, was_d=prev&data;
        if(hi && was_hi && d!=was_d){
            if(active && (bits || first))
                emit(arg,(i2c_event){I2C_PARTIAL,i,(uint8_t)bits,false,rd});
            if(!d){
                emit(arg,(i2c_event){active?I2C_RESTART:I2C_START,i,0,false,false});
                active=first=true;ten=rd=false;bits=value=0;
            }else if(active){
                emit(arg,(i2c_event){I2C_STOP,i,0,false,rd});
                active=false;
            }
            pending=false; // the rise preceding a STOP or restart was setup, not data
        }else if(active && hi && !was_hi){
            if(d!=was_d){
                emit(arg,(i2c_event){I2C_AMBIGUOUS,i,0,false,rd});
                // Resynchronize at the next visible START, not at an invented byte boundary.
                active=pending=false;
            }else{
                pending=true;level=d;
            }
        }else if(active && was_hi && !hi && pending){
            pending=false;
            if(bits<8){
                value=(value<<1)|level;bits++;
            }else{
                i2c_kind kind=I2C_DATA;
                unsigned v=value;
                if(first){
                    ten=(value&0xf8)==0xf0;
                    rd=value&1;
                    kind=ten?I2C_ADDRESS10_PREFIX:I2C_ADDRESS;
                    if(!ten) v=value>>1;
                    first=false;
                }
                (void)ten; // 10-bit sequences are not interpreted by this decoder
                emit(arg,(i2c_event){kind,i,(uint8_t)v,!level,rd});
                bits=value=0;
            }
        }
        prev=now;
    }
    if(active) emit(arg,(i2c_event){I2C_PARTIAL,count-1,(uint8_t)(bits+pending),false,rd});
    return true;
}
