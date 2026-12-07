#pragma once
#include "scope_logic_view.h"

typedef enum { PWM_NONE, PWM_LOW, PWM_HIGH, PWM_PARTIAL, PWM_WIDTH, PWM_PERIOD } pwm_kind_t;
typedef struct {
    pwm_kind_t kind;
    unsigned cycles;
    uint64_t period_sum, high_sum;
    unsigned pulses;
    uint64_t pulse_sum;
} pwm_measure_t;

/* A period needs rise-fall-rise; a width needs an uncropped rise-fall.
 * Do not interpret a constant level in this frame as a measured frequency. */
static inline pwm_measure_t pwm_measure(const uint8_t *raw,unsigned n,unsigned ch)
{
    pwm_measure_t m={0};
    if(!raw || !n || n>LOGIC_VIEW_SAMPLES || ch>1) return m;
    const unsigned mask=1u<<ch;
    unsigned last=logic_frame_value(raw,0,true)&mask, rise=0, fall=0;
    bool changed=false;
    for(unsigned i=1;i<n;i++){
        const unsigned level=logic_frame_value(raw,i,true)&mask;
        if(level==last) continue;
        last=level;
        changed=true;
        if(level){
            if(rise && fall>rise){
                ++m.cycles;
                m.period_sum+=i-rise;
                m.high_sum+=fall-rise;
            }
            rise=i;
        }else if(rise){
            fall=i;
            ++m.pulses;
            m.pulse_sum+=fall-rise;
        }
    }
    m.kind=m.cycles?PWM_PERIOD:m.pulses?PWM_WIDTH:changed?PWM_PARTIAL:last?PWM_HIGH:PWM_LOW;
    return m;
}
