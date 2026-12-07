#ifndef SCOPE_TIMEBASE_H
#define SCOPE_TIMEBASE_H
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
enum { SCOPE_HDIVS = 10, SCOPE_STEPS = 235, SCOPE_DEFAULT_TIME = 2 };
static const uint32_t scope_div_us[] = {50, 100, 200, 500, 1000};
#define SCOPE_TIME_COUNT (sizeof scope_div_us / sizeof *scope_div_us)

/* Position derives from the acquisition window, not the sample index alone. */
static inline int32_t scope_relative_us(unsigned point, uint32_t div_us)
{
    const int32_t span = (int32_t)div_us * SCOPE_HDIVS;
    return (int32_t)(((int64_t)point * span + (SCOPE_STEPS - 1)/2) /
                                   (SCOPE_STEPS - 1)) - span/2;
}
static inline int scope_plot_x(int32_t sample_us, uint32_t div_us, int plot_w)
{
    const int32_t span = (int32_t)div_us * SCOPE_HDIVS;
    const int32_t left = -span / 2;
    if(sample_us <= left) return 0;
    if(sample_us >= -left) return plot_w;
    return (int)(((int64_t)(sample_us-left)*plot_w + span/2) / span);
}
static inline int scope_grid_x(unsigned div, uint32_t div_us, int plot_w)
{
    return scope_plot_x(((int)div - SCOPE_HDIVS/2)*(int32_t)div_us, div_us, plot_w);
}
static inline void scope_time_label(char *s, size_t n, int us, bool sign)
{
    const unsigned abs_us = us < 0 ? (unsigned)-us : (unsigned)us;
    const char *prefix = us < 0 ? "-" : us > 0 && sign ? "+" : "";
    if (abs_us >= 1000 && abs_us % 100 == 0) {
        if (abs_us % 1000)
            snprintf(s,n,"%s%u.%u ms",prefix,abs_us/1000,(abs_us%1000)/100);
        else snprintf(s,n,"%s%u ms",prefix,abs_us/1000);
    } else snprintf(s,n,"%s%u us",prefix,abs_us);
}
#endif
