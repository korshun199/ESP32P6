#include "pwm_measure.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint8_t frame[LOGIC_VIEW_SAMPLES/4];
static void fill(unsigned phase)
{
    for(unsigned i=0;i<LOGIC_VIEW_SAMPLES;i++){
        const unsigned val=((i+phase)%20000<1500) | 2u*((i+phase+731)%1000<750);
        if(i%4==0)frame[i/4]=0;
        frame[i/4]|=val<<(2*(i%4));
    }
}
int main(void)
{
    for(unsigned phase=0;phase<20000;phase+=97){
        fill(phase);
        pwm_measure_t a=pwm_measure(frame,LOGIC_VIEW_SAMPLES,0),b=pwm_measure(frame,LOGIC_VIEW_SAMPLES,1);
        assert(a.kind==PWM_PERIOD && a.cycles>=1 && a.period_sum==20000*a.cycles && a.high_sum==1500*a.cycles);
        assert(b.kind==PWM_PERIOD && b.cycles>=53 && b.period_sum==1000*b.cycles && b.high_sum==750*b.cycles);
    }
    fill(19000);
    pwm_measure_t a=pwm_measure(frame,4096,0);
    assert(a.kind==PWM_WIDTH && a.pulse_sum==1500 && !a.cycles);
    a=pwm_measure(frame,1600,0);
    assert(a.kind==PWM_PARTIAL);
    memset(frame,0xAA,sizeof frame);
    assert(pwm_measure(frame,LOGIC_VIEW_SAMPLES,0).kind==PWM_LOW);
    assert(pwm_measure(frame,LOGIC_VIEW_SAMPLES,1).kind==PWM_HIGH);
    assert(pwm_measure(frame,0,0).kind==PWM_NONE);
    puts("PWM: packed 50 Hz and 1 kHz, clipped frames and constant levels OK");
}
