#include <string.h>
#include "i2c_decode.h"
#include "uart_decode.h"
#include "pwm_measure.h"
#include "scope_ui.h"
#include "menu_art.h"
#include "scope_sim.h"
#include "scope_timebase.h"
#include "scope_logic_view.h"
#ifndef SCOPE_PREVIEW
#include "paced.h"
#endif
#ifndef SCOPE_PREVIEW
#include "sdkconfig.h"
#include "esp_random.h"
#include "esp_attr.h"
#if CONFIG_SCOPE_JP1_BENCH
#include "scope_jp1.h"
#include "scope_capture_export.h"
#include "ab_wire.h"
#include "ab_cmd.h"
#include "wide_usb.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include <inttypes.h>
#endif
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#endif

enum { W=800,H=480, PLOT_W=704, PLOT_H=224, STEPS=SCOPE_STEPS, TICKS=5 };
enum { HOME, SCOPE, SETTINGS, HELP, ABOUT, RESERVED, LOGIC, SCREEN_COUNT };
static lv_obj_t *screens[SCREEN_COUNT], *lines[3], *v_lbl, *t_lbl, *run_lbl, *export_lbl, *axis_hi, *axis_lo;
static lv_point_precise_t points[3][STEPS*2];
static lv_point_precise_t grid[40][2], trigger[2] = {{PLOT_W/2,0},{PLOT_W/2,304}};
static lv_obj_t *time_tick[TICKS];
static const unsigned tick_div[TICKS]={0,2,5,8,10};
static unsigned grid_n, phase, v_idx=1, t_idx=SCOPE_DEFAULT_TIME;
static bool running = true;
static const unsigned vdiv[] = {500,1000,2000,5000};
#ifndef SCOPE_PREVIEW
static TaskHandle_t tx_task;
#if CONFIG_SCOPE_JP1_BENCH
static QueueHandle_t logic_queue;
typedef struct { unsigned state,action,accepted,requested,returned,ms; } live_status_t;
static live_status_t live_status;
static portMUX_TYPE live_status_lock=portMUX_INITIALIZER_UNLOCKED;
static void live_publish(live_status_t value)
{
    portENTER_CRITICAL(&live_status_lock);
    live_status=value;
    portEXIT_CRITICAL(&live_status_lock);
}
static live_status_t live_snapshot(void)
{
    portENTER_CRITICAL(&live_status_lock);
    const live_status_t value=live_status;
    portEXIT_CRITICAL(&live_status_lock);
    return value;
}
enum { LS_IDLE, LS_RUNNING, LS_CAPTURE, LS_NO_DRIVER, LS_DONE, LS_OUTPUT_BASE };
_Static_assert((int)JP1_LOGIC_WIDE_COUNT == (int)LOGIC_VIEW_SAMPLES, "logic frame size");
_Static_assert((int)JP1_LOGIC_NOMINAL_RATE_HZ == (int)LOGIC_VIEW_NOMINAL_RATE, "logic frame rate");
#endif
#endif

static lv_obj_t *rect(lv_obj_t *p, int x, int y, int w, int h, uint32_t color)
{
    lv_obj_t *o = lv_obj_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(o,x,y); lv_obj_set_size(o,w,h);
    lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);
    lv_obj_set_style_bg_color(o,lv_color_hex(color),0);
    return o;
}

static lv_obj_t *label(lv_obj_t *p, const char *txt, uint32_t color)
{
    lv_obj_t *o=lv_label_create(p);
    lv_obj_remove_flag(o,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_text_color(o,lv_color_hex(color),0);
    lv_obj_set_style_text_font(o,&lv_font_montserrat_20,0);
    lv_label_set_text(o,txt);
    return o;
}

static void art_center(lv_obj_t *p, const lv_image_dsc_t *art)
{
    lv_obj_t *o=lv_image_create(p);
    lv_obj_remove_flag(o,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_image_recolor(o,lv_color_white(),0);
    lv_obj_set_style_image_recolor_opa(o,LV_OPA_COVER,0);
    lv_image_set_src(o,art);
    lv_obj_center(o);
}

static void logic_exit(void);

static void nav(lv_event_t *e)
{
    unsigned target=(unsigned)(uintptr_t)lv_event_get_user_data(e);
    if(lv_screen_active()==screens[LOGIC] && target!=LOGIC) logic_exit();
    lv_screen_load(screens[target]);
}

enum {
    BUTTON_BASE = 0x263545, BUTTON_EDGE = 0x405266,
    BUTTON_ACTIVE = 0x235c55, BUTTON_ACTIVE_EDGE = 0x68d4ba,
    BUTTON_PRESSED = 0x385979, BUTTON_PRESSED_EDGE = 0x9ed6ff
};
static void button_style(lv_obj_t *o, lv_style_selector_t state, uint32_t fill, uint32_t edge)
{
    lv_obj_set_style_bg_color(o,lv_color_hex(fill),state);
    lv_obj_set_style_border_color(o,lv_color_hex(edge),state);
}
static void button_active(lv_obj_t *o, bool active)
{
    if(lv_obj_has_state(o,LV_STATE_CHECKED)==active) return;
    if(active) lv_obj_add_state(o,LV_STATE_CHECKED);
    else lv_obj_remove_state(o,LV_STATE_CHECKED);
}
static lv_obj_t *button(lv_obj_t *p, int x, int y, int w, int h, const char *txt,
                        lv_event_cb_t cb, unsigned data)
{
    lv_obj_t *o=rect(p,x,y,w,h,BUTTON_BASE);
    lv_obj_add_flag(o,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_border_width(o,2,0);
    button_style(o,LV_STATE_DEFAULT,BUTTON_BASE,BUTTON_EDGE);
    button_style(o,LV_STATE_CHECKED,BUTTON_ACTIVE,BUTTON_ACTIVE_EDGE);
    button_style(o,LV_STATE_PRESSED,BUTTON_PRESSED,BUTTON_PRESSED_EDGE);
    button_style(o,LV_STATE_CHECKED|LV_STATE_PRESSED,BUTTON_PRESSED,BUTTON_PRESSED_EDGE);
    if(txt) lv_obj_center(label(o,txt,0xffffff));
    lv_obj_add_event_cb(o,cb,LV_EVENT_CLICKED,(void *)(uintptr_t)data);
    return o;
}

static lv_obj_t *trace(lv_obj_t *p,int x,int y,uint32_t color,unsigned width)
{
    lv_obj_t *o=lv_line_create(p);
    lv_obj_remove_flag(o,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_line_color(o,lv_color_hex(color),0);
    lv_obj_set_style_line_width(o,width,0);
    lv_obj_set_pos(o,x,y);
    return o;
}
static void grid_line(lv_obj_t *p,int x1,int y1,int x2,int y2,uint32_t color)
{
    lv_point_precise_t *g=grid[grid_n++];
    g[0]=(lv_point_precise_t){x1,y1}; g[1]=(lv_point_precise_t){x2,y2};
    lv_line_set_points(trace(p,65,57,color,1),g,2);
}

static int analog_y(int mv)
{
    int y = PLOT_H/2 - mv*(PLOT_H/4)/(int)vdiv[v_idx];
    return y < 0 ? 0 : (y > PLOT_H ? PLOT_H : y);
}

static void render(void)
{
    lv_label_set_text_fmt(v_lbl,"A0 %u%s/DIV",vdiv[v_idx] >= 1000?vdiv[v_idx]/1000:vdiv[v_idx],vdiv[v_idx]>=1000?"V":"mV");
    char tim[24];
    const uint32_t div_us=scope_div_us[t_idx];
    scope_time_label(tim,sizeof tim,(int)div_us,false);
    lv_label_set_text_fmt(t_lbl,"%s/div",tim);
    for(unsigned i=0;i<TICKS;++i) {
        scope_time_label(tim,sizeof tim,((int)tick_div[i]-SCOPE_HDIVS/2)*(int)div_us,true);
        lv_label_set_text(time_tick[i],tim);
    }
    lv_label_set_text_fmt(axis_hi,"+%u.%uV",2*vdiv[v_idx]/1000,(2*vdiv[v_idx]%1000)/100);
    lv_label_set_text_fmt(axis_lo,"-%u.%uV",2*vdiv[v_idx]/1000,(2*vdiv[v_idx]%1000)/100);
    lv_label_set_text(run_lbl, running ? "RUN" : "HOLD");
    button_active(lv_obj_get_parent(run_lbl),running);
    unsigned used[2]={0,0};
    uint8_t prev=0;
    for (unsigned i=0;i<STEPS;++i) {
        const int32_t offset=scope_relative_us(i,div_us);
        const int x=scope_plot_x(offset,div_us,PLOT_W);
        scope_sample_t s=scope_sim_at((uint32_t)(10125 + 500*(int)phase + offset));
        points[0][i]=(lv_point_precise_t){x,analog_y(s.mv)};
        for(unsigned ch=0;ch<2;ch++) {
            const unsigned lane=ch+1;
            const int hi=(ch==0?0:36), lo=hi+16;
            if(i && ((prev^s.bits)&(1u<<ch)))
                points[lane][used[ch]++]=(lv_point_precise_t){x,(prev&(1u<<ch))?hi:lo};
            points[lane][used[ch]++]=(lv_point_precise_t){x,(s.bits&(1u<<ch))?hi:lo};
        }
        prev=s.bits;
    }
    lv_line_set_points(lines[0],points[0],STEPS);
    lv_line_set_points(lines[1],points[1],used[0]);
    lv_line_set_points(lines[2],points[2],used[1]);
}
enum { L_TICKS=6, L_VERTS=3*(PLOT_W+1)+2 };
static lv_obj_t *llines[2], *lticks[L_TICKS], *lscale, *lstatus, *lrun, *ltrig, *lmarker;
static lv_point_precise_t lpoints[2][L_VERTS], ltrigger[2];
static logic_vertex_t vertices[L_VERTS];
static const unsigned logic_divs[]={10,20,50,100,200,500,1000,2000,3000,5000};
enum { LOGIC_DEFAULT_SCALE=5 };
#define LOGIC_TIME_COUNT (sizeof logic_divs / sizeof *logic_divs)
static unsigned lscale_index=LOGIC_DEFAULT_SCALE;
static bool logic_i2c=false, logic_uart=false, logic_pwm=false;
static lv_obj_t *lpwm;
static unsigned logic_uart_lane;
static lv_obj_t *luart_toggle;
static bool logic_i2c_swap=false; /* Session only; default is D0=SCL. */
static lv_obj_t *li2c_toggle,*li2c_map,*li2c_result;
/* First events only: keep waveform and controls visible on the same screen. */
typedef struct { char line[116]; size_t used; unsigned events; bool more; } i2c_line_t;
static void i2c_summary(void *arg,i2c_event e)
{
    i2c_line_t *l=arg;
    l->events++;
    if(l->more) return;
    char token[24];
    const char *ack=e.ack?"A":"N";
    switch(e.kind){
    case I2C_START: snprintf(token,sizeof token," S");break;
    case I2C_RESTART: snprintf(token,sizeof token," Sr");break;
    case I2C_STOP: snprintf(token,sizeof token," P");break;
    case I2C_ADDRESS: snprintf(token,sizeof token," %02X:%c/%s",(unsigned)e.value,e.read?'R':'W',ack);break;
    case I2C_DATA: snprintf(token,sizeof token," %02X/%s",(unsigned)e.value,ack);break;
    case I2C_ADDRESS10_PREFIX: snprintf(token,sizeof token," 10bit-raw");break;
    case I2C_PARTIAL: snprintf(token,sizeof token," partial");break;
    case I2C_AMBIGUOUS: snprintf(token,sizeof token," unclear");break;
    }
    const size_t len=strlen(token);
    if(l->used+len>68) {l->more=true;memcpy(l->line+l->used," ...",5);return;}
    memcpy(l->line+l->used,token,len+1);l->used+=len;
}

static bool uart_summary(void *arg, uart_event e)
{
    i2c_line_t *l=arg;
    char token[12];
    if(e.kind==UART_FRAME_ERROR) strcpy(token," [STOP?]");
    else if(e.kind==UART_PARTIAL) strcpy(token," [CUT]");
    else if(e.value=='\r') strcpy(token,"\\r");
    else if(e.value=='\n') strcpy(token,"\\n");
    else if(e.value=='\\') strcpy(token,"\\\\");
    else if(e.value>=0x20 && e.value<=0x7e) {token[0]=(char)e.value;token[1]=0;}
    else snprintf(token,sizeof token,"<%02X>",(unsigned)e.value);
    const size_t len=strlen(token);
    if(l->used+len>68) {memcpy(l->line+l->used," ...",5);return false;}
    memcpy(l->line+l->used,token,len+1);l->used+=len;
    ++l->events;
    return true;
}

typedef struct { int error; unsigned count; uint8_t raw[LOGIC_VIEW_SAMPLES/4]; } logic_frame_t;
#ifdef SCOPE_PREVIEW
static logic_frame_t logic_frame, logic_received;
#else
/* CPU-only snapshots and queued value do not need internal DMA memory. */
static EXT_RAM_BSS_ATTR logic_frame_t logic_frame, logic_received;
#if CONFIG_SCOPE_JP1_BENCH
static EXT_RAM_BSS_ATTR logic_frame_t captured, logic_queue_storage;
static StaticQueue_t logic_queue_control;
#endif
#endif
static enum { L_EMPTY, L_OK, L_ERROR } logic_result=L_EMPTY;
static bool logic_trigger=true;
static logic_run_state_t logic_run={.running=true};
static void logic_exit(void) {logic_run.accept=false;}
#ifdef SCOPE_PREVIEW
static unsigned preview_requests;
#endif

static void pwm_label(char *dst,size_t cap,unsigned ch,const pwm_measure_t *m)
{
    if(m->kind==PWM_NONE || m->kind==PWM_LOW || m->kind==PWM_HIGH || m->kind==PWM_PARTIAL){
        snprintf(dst,cap,"D%u %s",ch,m->kind==PWM_NONE?"waiting":
                 m->kind==PWM_LOW?"low in frame":m->kind==PWM_HIGH?"high in frame":"partial");
        return;
    }
    const bool full=m->kind==PWM_PERIOD;
    const unsigned n=full?m->cycles:m->pulses;
    const uint64_t high=full?m->high_sum:m->pulse_sum;
    const uint64_t denom=(uint64_t)n*LOGIC_VIEW_NOMINAL_RATE;
    const unsigned us=(unsigned)((high*1000000+denom/2)/denom);
    char width[24];
    if(us<1000) snprintf(width,sizeof width,"%u us",us);
    else {
        const unsigned cms=(us+5)/10;
        snprintf(width,sizeof width,"%u.%02u ms",cms/100,cms%100);
    }
    if(!full) {snprintf(dst,cap,"D%u %s (width only)",ch,width);return;}
    const unsigned hz=(unsigned)(((uint64_t)n*LOGIC_VIEW_NOMINAL_RATE+m->period_sum/2)/m->period_sum);
    const unsigned duty=(unsigned)((1000*m->high_sum+m->period_sum/2)/m->period_sum);
    snprintf(dst,cap,"D%u %u Hz / %s / %u.%u%%",ch,hz,width,duty/10,duty%10);
}

static void logic_render(void)
{
    const unsigned div=logic_divs[lscale_index], span=div*SCOPE_HDIVS;
    const bool valid=logic_result==L_OK;
    const logic_window_t window=logic_view_window_span(logic_frame.raw,valid?logic_frame.count:0,div,span,
                                                       logic_trigger,true);
    char time[24];
    scope_time_label(time,sizeof time,(int)div,false);
    lv_label_set_text_fmt(lscale,"%s/div",time);
    lv_label_set_text(lrun,logic_run.running?"RUN":"HOLD");
    button_active(lv_obj_get_parent(lrun),logic_run.running);
    lv_label_set_text(ltrig,logic_trigger?"TRIG D0 +":"FREE");
    button_active(lv_obj_get_parent(ltrig),logic_trigger);
    static const unsigned locked_tick[]={0,1,3,5,7,10};
    for(unsigned i=0;i<L_TICKS;i++) {
        const unsigned mark=window.locked?locked_tick[i]:2*i;
        const int time_us=((int)mark-(window.locked?1:0))*(int)div;
        scope_time_label(time,sizeof time,time_us,false);
        lv_label_set_text(lticks[i],time);
        const int x=65+scope_grid_x(mark,div,PLOT_W);
        const bool start_left=i==0 && !window.locked;
        lv_obj_set_style_text_align(lticks[i],start_left?LV_TEXT_ALIGN_LEFT:
                                    i==L_TICKS-1?LV_TEXT_ALIGN_RIGHT:LV_TEXT_ALIGN_CENTER,0);
        lv_obj_set_x(lticks[i],x-(start_left?0:i==L_TICKS-1?98:49));
    }
    if(window.locked) lv_obj_remove_flag(lmarker,LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(lmarker,LV_OBJ_FLAG_HIDDEN);
    for(unsigned ch=0;ch<2;ch++) {
        if(!valid) {lv_obj_add_flag(llines[ch],LV_OBJ_FLAG_HIDDEN);continue;}
        const size_t count=logic_view_trace_from(logic_frame.raw,window.start,logic_frame.count-window.start,
                                                 ch,LOGIC_VIEW_NOMINAL_RATE,span,PLOT_W,vertices,L_VERTS,true);
        if(!count) {lv_obj_add_flag(llines[ch],LV_OBJ_FLAG_HIDDEN);continue;}
        for(size_t i=0;i<count;i++)
            lpoints[ch][i]=(lv_point_precise_t){vertices[i].x,vertices[i].level?0:56};
        lv_line_set_points(llines[ch],lpoints[ch],(uint32_t)count);
        lv_obj_remove_flag(llines[ch],LV_OBJ_FLAG_HIDDEN);
        lv_obj_invalidate(llines[ch]);
    }
    lv_label_set_text(li2c_toggle,logic_i2c?"I2C ON":"I2C OFF");
    button_active(lv_obj_get_parent(li2c_toggle),logic_i2c);
    lv_label_set_text(luart_toggle,logic_uart?"UART ON":"UART OFF");
    button_active(lv_obj_get_parent(luart_toggle),logic_uart);
    button_active(lpwm,logic_pwm);
    const bool decoding=logic_i2c||logic_uart;
    lv_obj_t *map_button=lv_obj_get_parent(li2c_map);
    if(decoding==lv_obj_has_state(map_button,LV_STATE_DISABLED)) {
        if(decoding) lv_obj_remove_state(map_button,LV_STATE_DISABLED);
        else lv_obj_add_state(map_button,LV_STATE_DISABLED);
    }
    const unsigned scl=logic_i2c_swap?1:0, sda=scl^1u;
    lv_label_set_text(li2c_map,logic_uart?(logic_uart_lane?"RX: D1":"RX: D0"):
                      (logic_i2c_swap?"SCL: D1":"SCL: D0"));
    if(logic_i2c) {
        i2c_line_t summary={0};
        summary.used=(size_t)snprintf(summary.line,sizeof summary.line,"I2C D%u=SCL D%u=SDA:",scl,sda);
        if(valid){
            // Decode from the oldest real sample, not the D0 trigger crop;
            // otherwise the START may be lost from a valid packet.
            i2c_decode(logic_frame.raw,logic_frame.count,scl,sda,i2c_summary,&summary);
        }
        if(!summary.events)
            snprintf(summary.line+summary.used,sizeof summary.line-summary.used,"%s",valid?" no START":" waiting");
        lv_label_set_text(li2c_result,summary.line);
        lv_obj_remove_flag(li2c_result,LV_OBJ_FLAG_HIDDEN);
    }else if(logic_uart){
        i2c_line_t summary={0};
        summary.used=(size_t)snprintf(summary.line,sizeof summary.line,"UART 115200 8N1 D%u: ",logic_uart_lane);
        if(valid)
            scope_uart_decode(logic_frame.raw,logic_frame.count,logic_uart_lane,LOGIC_VIEW_NOMINAL_RATE,uart_summary,&summary);
        if(!summary.events)
            snprintf(summary.line+summary.used,sizeof summary.line-summary.used,"%s",valid?"no synced bytes":"waiting");
        lv_label_set_text(li2c_result,summary.line);
        lv_obj_remove_flag(li2c_result,LV_OBJ_FLAG_HIDDEN);
    }else if(logic_pwm){
        char ch0[48],ch1[48],out[104];
        const pwm_measure_t a=pwm_measure(logic_frame.raw,valid?logic_frame.count:0,0),
                            b=pwm_measure(logic_frame.raw,valid?logic_frame.count:0,1);
        pwm_label(ch0,sizeof ch0,0,&a);pwm_label(ch1,sizeof ch1,1,&b);
        snprintf(out,sizeof out,"%s   |   %s",ch0,ch1);
        lv_label_set_text(li2c_result,out);
        lv_obj_remove_flag(li2c_result,LV_OBJ_FLAG_HIDDEN);
    }else lv_obj_add_flag(li2c_result,LV_OBJ_FLAG_HIDDEN);
    const char *run=logic_run.running?"RUN":"HOLD";
    if(logic_result==L_ERROR) lv_label_set_text_fmt(lstatus,"%s | Capture failed",run);
    else if(!valid) lv_label_set_text_fmt(lstatus,"%s | Waiting for first frame",run);
    else {
        const char *mode=logic_frame.count<=span?"Short frame":window.locked?"D0 edge":logic_trigger?"No D0 edge / free":"Free";
#ifdef SCOPE_PREVIEW
        lv_label_set_text_fmt(lstatus,"TEST | %s | %s | %u samples",run,mode,logic_frame.count);
#else
        lv_label_set_text_fmt(lstatus,"%s | %s | %u samples | 1 MSa/s nom.",run,mode,logic_frame.count);
#endif
    }
}

static void logic_finished(void)
{
    if(logic_scheduler_finish(&logic_run,lv_screen_active()==screens[LOGIC])) {
        if(!logic_received.error) logic_frame=logic_received;
        logic_result=logic_received.error?L_ERROR:L_OK;
        logic_render();
    }
}

#ifdef SCOPE_PREVIEW
unsigned scope_ui_preview_requests(void) {return preview_requests;}
void scope_ui_preview_logic(const uint8_t *bytes, unsigned count)
{
    logic_received.error=!count || count>LOGIC_VIEW_SAMPLES || !bytes;
    logic_received.count=count;
    if(!logic_received.error) for(unsigned i=0;i<count;i++) {
        const uint8_t bits=(bytes[i]&3u) << (2*(i%4));
        if(i%4) logic_received.raw[i/4]|=bits;
        else logic_received.raw[i/4]=bits;
    }
    logic_finished();
}
#endif

static void logic_request(void)
{
    if(logic_run.pending)return;
#if !defined(SCOPE_PREVIEW) && CONFIG_SCOPE_JP1_BENCH
    const uint32_t request=(logic_pwm||logic_divs[lscale_index]==5000)?8:5;
    if(tx_task && logic_queue && xTaskNotify(tx_task,request,eSetValueWithoutOverwrite)==pdPASS)
        logic_scheduler_begin(&logic_run);
#else
#ifdef SCOPE_PREVIEW
    logic_scheduler_begin(&logic_run);
    ++preview_requests;
#endif
#endif
}

static void logic_controls(lv_event_t *e)
{
    switch((unsigned)(uintptr_t)lv_event_get_user_data(e)) {
    case 0: if(lscale_index) --lscale_index;break;
    case 1: if(lscale_index+1<LOGIC_TIME_COUNT) ++lscale_index;break;
    case 2:
        if(logic_run.running) logic_scheduler_pause(&logic_run);
        else {logic_run.running=true;logic_request();}
        break;
    case 3: /* SINGLE acquires one frame and then leaves it frozen. */
        logic_run.running=false;
        if(logic_run.pending) logic_run.accept=true;
        else logic_request();
        break;
    case 4: logic_trigger=!logic_trigger;break;
    case 5: logic_i2c=!logic_i2c;if(logic_i2c) {logic_uart=false;logic_pwm=false;}break;
    case 6: if(logic_uart) logic_uart_lane^=1u;else if(logic_i2c) logic_i2c_swap=!logic_i2c_swap;break;
    case 7: logic_uart=!logic_uart;if(logic_uart) {logic_i2c=false;logic_pwm=false;}break;
    case 8:
        logic_pwm=!logic_pwm;
        if(logic_pwm) {logic_i2c=false;logic_uart=false;}
        break;
    }
    logic_render();
}

static void logic_tick(lv_timer_t *timer)
{
    (void)timer;
#if !defined(SCOPE_PREVIEW) && CONFIG_SCOPE_JP1_BENCH
    if(logic_queue && xQueueReceive(logic_queue,&logic_received,0)==pdTRUE) logic_finished();
    static unsigned shown;
    const live_status_t status=live_snapshot();
    const unsigned state=status.state;
    if(state!=shown) {
        shown=state;
        switch(state&255u) {
        case LS_IDLE: break;
        case LS_RUNNING: lv_label_set_text(export_lbl,"D0/D1: capturing and sending");break;
        case LS_CAPTURE: lv_label_set_text(export_lbl,"D0/D1: capture failed");break;
        case LS_NO_DRIVER: lv_label_set_text(export_lbl,"D0/D1: USB driver unavailable");break;
        case LS_DONE: lv_label_set_text(export_lbl,"D0/D1: sent to USB; check laptop receipt");break;
        default: {
            const unsigned stage=(state&255u)-LS_OUTPUT_BASE;
            const char *name=stage==LIVE_WRITE?"write":stage==LIVE_BODY_DRAIN?"drain":
                stage==LIVE_END_WRITE?"end write":stage==LIVE_END_DRAIN?"end drain":"format";
            lv_label_set_text_fmt(export_lbl,"%s %s: %u B queued, last %u/%u B, %u ms",
                status.action==10?"WIDE":"SHORT",name,status.accepted,status.returned,status.requested,status.ms);
            break;
        }
        }
    }
#endif
    if(logic_scheduler_wants_frame(logic_run,lv_screen_active()==screens[LOGIC])) logic_request();
}

static void tick(lv_timer_t *timer)
{
    (void)timer;
    if(running && lv_screen_active()==screens[SCOPE]) {phase=(phase+1)%4;render();}
}

static void control(lv_event_t *e)
{
    switch((unsigned)(uintptr_t)lv_event_get_user_data(e)) {
    case 0: if(v_idx) --v_idx; break;
    case 1: if(v_idx+1<sizeof vdiv/sizeof vdiv[0]) ++v_idx; break;
    case 2: if(t_idx) --t_idx; break;
    case 3: if(t_idx+1<SCOPE_TIME_COUNT) ++t_idx; break;
    case 4: v_idx=1; t_idx=SCOPE_DEFAULT_TIME; phase=0; break; /* Auto scale for SIM source */
    case 5: running=!running; break;
    }
    render();
}

#ifndef SCOPE_PREVIEW
#if CONFIG_SCOPE_JP1_BENCH
static EXT_RAM_BSS_ATTR uint8_t ab_raw[AB_FRAMES][JP1_LOGIC_SCREEN_COUNT/4];

static void ab_test(uint32_t boot,uint32_t seq,bool usb_started)
{
    if(usb_started){fputs("\nAB_ACK USB\n",stdout);fflush(stdout);}
    static const unsigned kind[AB_FRAMES]={0,1,2,2,1,0};
    static const unsigned gaps_ms[]={13,31,17,29,23,11};
    unsigned started[AB_FRAMES], elapsed[AB_FRAMES];
    const int64_t t0=esp_timer_get_time();
    for(unsigned i=0;i<AB_FRAMES;i++){
        const int64_t start=esp_timer_get_time();
        started[i]=(unsigned)(start-t0);
        const esp_err_t rc=kind[i]==2?scope_jp1_capture_compact(ab_raw[i]):
                           kind[i]==1?scope_jp1_capture_xtal(ab_raw[i]):scope_jp1_capture_screen(ab_raw[i]);
        elapsed[i]=(unsigned)(esp_timer_get_time()-start);
        if(rc!=ESP_OK){
            printf("\nAB_ERR %08" PRIx32 "%08" PRIx32 " %u %s\n",boot,seq,i,esp_err_to_name(rc));
            fflush(stdout);
            return;
        }
        vTaskDelay(pdMS_TO_TICKS(gaps_ms[i])+1);
    }
    for(unsigned i=0;i<2;i++){
        if(ab_header(stdout,boot,seq)) return;
        vTaskDelay(pdMS_TO_TICKS(12)+1);
    }
    for(unsigned i=0;i<AB_FRAMES;i++){
        const unsigned rate=kind[i]==2?JP1_LOGIC_COMPACT_RATE_HZ:JP1_LOGIC_NOMINAL_RATE_HZ;
        const unsigned n=kind[i]==2?JP1_LOGIC_COMPACT_COUNT:JP1_LOGIC_SCREEN_COUNT;
        if(ab_frame(stdout,i,rate,n,started[i],elapsed[i],ab_raw[i])) return;
        vTaskDelay(pdMS_TO_TICKS(12)+1);
    }
    (void)ab_end(stdout,boot,seq);
}

/* Bench-only USB input: accept one exact capture request, no shell or commands
 * affecting GPIO outputs, flash, networking or reset. Buffered driver RX. */
static TickType_t live_budget(const void *ctx)
{
    const int64_t remaining=*(const int64_t *)ctx-esp_timer_get_time();
    if(remaining<=0) return 0;
    // The driver can wait this long for each of two operations.
    return pdMS_TO_TICKS((uint32_t)remaining/1000)/2;
}
static size_t live_put(void *ctx,const void *buffer,size_t bytes)
{
    const TickType_t ticks=live_budget(ctx);
    if(!ticks) return 0;
    const int written=usb_serial_jtag_write_bytes(buffer,bytes,ticks);
    return written>0?(size_t)written:0;
}
static bool live_drain(void *ctx)
{
    const TickType_t ticks=live_budget(ctx);
    return ticks && usb_serial_jtag_wait_tx_done(ticks)==ESP_OK;
}
static void ab_usb_rx(void *arg)
{
    (void)arg;
    ab_cmd_t parser={0};
    unsigned char buf[64];
    int64_t last=-3000000;
    for(;;){
        const int count=usb_serial_jtag_read_bytes(buf,sizeof buf,pdMS_TO_TICKS(40)+1);
        for(int i=0;i<count;i++){
            const unsigned action=ab_cmd_feed(&parser,buf[i]);
            if(!action) continue;
            const int64_t now=esp_timer_get_time();
            if(tx_task && now-last>=3000000 && xTaskNotify(tx_task,action,eSetValueWithoutOverwrite)==pdPASS)
                last=now;
        }
        vTaskDelay(pdMS_TO_TICKS(20)+1);
    }
}
#endif

static void tx_run(void *arg)
{
    (void)arg;
    const uint32_t boot=esp_random();
    for(uint32_t seq=0;;seq++) {
        const uint32_t action=ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        if(action==1 || action==2) {
            if(scope_sim_export(stdout,boot,seq,action==2)) clearerr(stdout);
        }
#if CONFIG_SCOPE_JP1_BENCH
        if(action==3) {
            static paced_a0_sample_t points[PACED_A0_COUNT];
            const unsigned period = 500;
            const esp_err_t rc = paced_a0_capture(period, points);
            if(rc!=ESP_OK) {
                printf("PACED_ERR %lu %u %s\n",(unsigned long)seq,period,esp_err_to_name(rc));
            } else {
                printf("PACED_BEGIN %lu %u %u\n",(unsigned long)seq,period,PACED_A0_COUNT);
                for(unsigned i=0;i<PACED_A0_COUNT;i++) {
                    printf("PACED_SAMPLE %lu %u %" PRIu32 " %" PRIu32 " %u\n",
                           (unsigned long)seq,i,points[i].t_us,points[i].elapsed_us,(unsigned)points[i].code);
                }
                printf("PACED_END %lu\n",(unsigned long)seq);
            }
            fflush(stdout);
        }
        if(action==6 || action==7) ab_test(boot,seq,action==7);
        if((action==5 || action==8) && logic_queue) {
            captured.count=action==8?JP1_LOGIC_WIDE_COUNT:JP1_LOGIC_SCREEN_COUNT;
            captured.error=action==8?scope_jp1_capture_wide(captured.raw):scope_jp1_capture_screen(captured.raw);
            xQueueOverwrite(logic_queue,&captured);
        }
        if(action==10) {
            _Static_assert((int)JP1_LOGIC_WIDE_COUNT==(int)WIDE_COUNT &&
                           (int)JP1_LOGIC_NOMINAL_RATE_HZ==(int)LOGIC_VIEW_NOMINAL_RATE, "matching wide timebase");
            const unsigned tag=seq<<8;
            live_publish((live_status_t){.state=tag|LS_RUNNING,.action=action});
            if(!usb_serial_jtag_is_driver_installed()) {
                live_publish((live_status_t){.state=tag|LS_NO_DRIVER,.action=action});
                continue;
            }
            // Same worker and scratch buffer as screen capture; no queued display frame is modified.
            if(scope_jp1_capture_wide(captured.raw)!=ESP_OK) {
                live_publish((live_status_t){.state=tag|LS_CAPTURE,.action=action});
                continue;
            }
            const int64_t start=esp_timer_get_time();
            int64_t deadline=start+2500000;
            usb_tx_probe_t probe={.sink={&deadline,live_put,live_drain}};
            const checked_usb_t writer=usb_tx_probe_io(&probe);
            const live_result_t result=checked_wide_frame(writer,boot,seq,captured.raw,WIDE_BYTES);
            live_publish((live_status_t){tag|(result==LIVE_OK?LS_DONE:LS_OUTPUT_BASE+result),action,
                (unsigned)probe.accepted,(unsigned)probe.requested,(unsigned)probe.returned,
                (unsigned)((esp_timer_get_time()-start)/1000)});
        }
        if(action==4 || action==9) {
            static uint8_t digital[JP1_LOGIC_COUNT];
            const unsigned tag=seq<<8;
            live_publish((live_status_t){.state=tag|LS_RUNNING,.action=action});
            if(!usb_serial_jtag_is_driver_installed()) {
                live_publish((live_status_t){.state=tag|LS_NO_DRIVER,.action=action});
                continue;
            }
            if(scope_jp1_capture_logic(digital)!=ESP_OK) {
                live_publish((live_status_t){.state=tag|LS_CAPTURE,.action=action});
                continue;
            }
            const int64_t start=esp_timer_get_time();
            int64_t deadline=start+2500000;
            usb_tx_probe_t probe={.sink={&deadline,live_put,live_drain}};
            const checked_usb_t writer=usb_tx_probe_io(&probe);
            const live_result_t result=checked_live_frame(writer,boot,seq,JP1_LOGIC_NOMINAL_RATE_HZ,
                                                           digital,JP1_LOGIC_COUNT);
            live_publish((live_status_t){tag|(result==LIVE_OK?LS_DONE:LS_OUTPUT_BASE+result),action,
                (unsigned)probe.accepted,(unsigned)probe.requested,(unsigned)probe.returned,
                (unsigned)((esp_timer_get_time()-start)/1000)});
        }
#endif
    }
}

static void send_test(lv_event_t *e)
{
    const unsigned action=(unsigned)(uintptr_t)lv_event_get_user_data(e);
    if(!tx_task) {lv_label_set_text(export_lbl,"USB export task unavailable");return;}
    BaseType_t res=xTaskNotify(tx_task,action,eSetValueWithoutOverwrite);
#if CONFIG_SCOPE_JP1_BENCH
    lv_label_set_text(export_lbl,res==pdPASS?(action<=2?"SIM frame queued":"JP1 request queued"):"USB export busy");
#else
    lv_label_set_text(export_lbl,res==pdPASS?"SIM frame queued (no delivery confirmation)":"USB export busy");
#endif
}

#else
static void send_test(lv_event_t *e)
{
    (void)e;
    lv_label_set_text(export_lbl,"Desktop preview: USB not used");
}
#endif

static void menu(void)
{
    lv_obj_t *s=screens[HOME];
    art_center(rect(s,0,18,W,52,0x151f2b),&art_title);
    const lv_image_dsc_t *titles[]={&art_scope,&art_setup,&art_spare,&art_spare,&art_help,&art_about};
    const unsigned dest[]={SCOPE,SETTINGS,RESERVED,RESERVED,HELP,ABOUT};
    for(unsigned i=0;i<6;i++) {
        int x=22+(i%2)*389,y=79+(i/2)*107;
        art_center(button(s,x,y,367,94,NULL,nav,dest[i]),titles[i]);
    }
    art_center(rect(s,0,411,W,52,0x090f17),&art_hint);
}

static void scope(void)
{
    lv_obj_t *s=screens[SCOPE];
    button(s,6,9,83,37,"MENU",nav,HOME);
    v_lbl=label(s,"",0xe8ed20); lv_obj_set_pos(v_lbl,101,17);
    t_lbl=label(s,"",0xe4f6ff); lv_obj_set_pos(t_lbl,302,17);
    lv_obj_set_pos(label(s,"TRIG UP",0xff9838),530,17);
    lv_obj_set_pos(label(s,"SIM",0x8bf742),648,17);
    button(s,703,9,91,37,"D0/D1",nav,LOGIC);

    for(unsigned i=0;i<=SCOPE_HDIVS;i++) {
        const int x=scope_grid_x(i,scope_div_us[SCOPE_DEFAULT_TIME],PLOT_W);
        grid_line(s,x,0,x,304,0x2a4355);
    }
    for(int i=0;i<=4;i++) grid_line(s,0,i*PLOT_H/4,PLOT_W,i*PLOT_H/4,0x2a4355);
    for(unsigned i=0;i<TICKS;++i) {
        lv_obj_t *mark=time_tick[i]=label(s,"",tick_div[i]==5?0xff9838:0xb7d0de);
        lv_obj_set_size(mark,100,25);
        lv_obj_set_style_text_align(mark,i==0?LV_TEXT_ALIGN_LEFT:
                                      i==TICKS-1?LV_TEXT_ALIGN_RIGHT:LV_TEXT_ALIGN_CENTER,0);
        const int anchor=65+scope_grid_x(tick_div[i],scope_div_us[SCOPE_DEFAULT_TIME],PLOT_W);
        lv_obj_set_pos(mark,anchor-(i==0?0:i==TICKS-1?100:50),365);
    }
    axis_hi=label(s,"",0x9cdbef);lv_obj_set_pos(axis_hi,4,57);
    lv_obj_set_pos(label(s,"0V",0x9cdbef),8,157);
    axis_lo=label(s,"",0x9cdbef);lv_obj_set_pos(axis_lo,4,268);
    lv_obj_set_pos(label(s,"D0",0x37e1ef),10,309);
    lv_obj_set_pos(label(s,"D1",0xef6ff1),10,346);
    lv_line_set_points(trace(s,65,57,0xff4630,2),trigger,2);
    lines[0]=trace(s,65,57,0xe8ed20,2);
    lines[1]=trace(s,65,311,0x37e1ef,3);
    lines[2]=trace(s,65,311,0xef6ff1,3);

    lv_obj_t *footer=rect(s,0,396,W,84,0x15263e);
    const char *controls[]={"V/DIV-","V/DIV+","TIME-","TIME+","AUTO","RUN"};
    for(unsigned i=0;i<6;i++) {
        lv_obj_t *b=button(footer,6+i*132,16,124,52,
                          i==5?NULL:controls[i],control,i);
        if(i==5) {run_lbl=label(b,"RUN",0xffffff);lv_obj_center(run_lbl);}
    }
    render();
}

static void logic_screen(void)
{
    lv_obj_t *s=screens[LOGIC];
    button(s,6,9,98,37,"BACK",nav,SCOPE);
    lv_obj_set_pos(label(s,"DIGITAL",0x8bf742),112,17);
    lscale=label(s,"",0xe4f6ff);lv_obj_set_pos(lscale,213,17);
    lv_obj_t *i2cbtn=button(s,334,9,100,37,NULL,logic_controls,5);
    li2c_toggle=label(i2cbtn,"",0xffffff);lv_obj_center(li2c_toggle);
    lv_obj_t *uartbtn=button(s,442,9,111,37,NULL,logic_controls,7);
    luart_toggle=label(uartbtn,"",0xffffff);lv_obj_center(luart_toggle);
    lv_obj_t *mapbtn=button(s,561,9,99,37,NULL,logic_controls,6);
    button_style(mapbtn,LV_STATE_DISABLED,0x151f2b,0x263545);
    li2c_map=label(mapbtn,"",0xffffff);lv_obj_center(li2c_map);
    lv_obj_add_flag(mapbtn,LV_OBJ_FLAG_STATE_TRICKLE);
    lv_obj_set_style_text_color(li2c_map,lv_color_hex(0x9eafbf),LV_STATE_DISABLED);
    lv_obj_t *trigbtn=button(s,667,9,127,37,NULL,logic_controls,4);
    ltrig=label(trigbtn,"",0xffffff);lv_obj_center(ltrig);
    for(unsigned i=0;i<=SCOPE_HDIVS;i++) {
        const int x=scope_grid_x(i,scope_div_us[3],PLOT_W);
        grid_line(s,x,10,x,272,0x2a4355);
    }
    const int marker_x=scope_grid_x(1,logic_divs[LOGIC_DEFAULT_SCALE],PLOT_W);
    ltrigger[0]=(lv_point_precise_t){marker_x,10};
    ltrigger[1]=(lv_point_precise_t){marker_x,272};
    lmarker=trace(s,65,57,0xff9838,2);
    lv_line_set_points(lmarker,ltrigger,2);
    for(unsigned ch=0;ch<2;ch++) {
        const int y=54+(int)ch*121;
        const uint32_t color=ch?0xef6ff1:0x37e1ef;
        grid_line(s,0,y,PLOT_W,y,0x2a4355);
        grid_line(s,0,y+56,PLOT_W,y+56,0x2a4355);
        lv_obj_set_pos(label(s,ch?"D1":"D0",color),10,y+65);
        llines[ch]=trace(s,65,y+57,color,3);
    }
    for(unsigned i=0;i<L_TICKS;i++) {
        lv_obj_t *l=lticks[i]=label(s,"",0xb7d0de);
        lv_obj_set_size(l,98,25);
        lv_obj_set_style_text_align(l,i==0?LV_TEXT_ALIGN_LEFT:
                                     i==L_TICKS-1?LV_TEXT_ALIGN_RIGHT:LV_TEXT_ALIGN_CENTER,0);
        const int x=65+scope_grid_x(2*i,scope_div_us[3],PLOT_W);
        lv_obj_set_pos(l,x-(i==0?0:i==L_TICKS-1?98:49),336);
    }
    lstatus=label(s,"",0xa6c9d8);lv_obj_set_pos(lstatus,108,360);
    li2c_result=label(s,"",0xe4f6ff);lv_obj_set_pos(li2c_result,108,385);
    lv_obj_set_size(li2c_result,687,24);
    lv_label_set_long_mode(li2c_result,LV_LABEL_LONG_MODE_DOTS);

    lpwm=button(s,7,360,91,44,"PWM",logic_controls,8);
    lv_obj_t *footer=rect(s,0,410,W,70,0x15263e);
    const char *names[]={"TIME-","TIME+",NULL,"SINGLE"};
    for(unsigned i=0;i<4;i++) {
        lv_obj_t *b=button(footer,10+198*i,9,186,52,names[i],logic_controls,i);
        if(i==2){ lrun=label(b,"",0xffffff);lv_obj_center(lrun); }
    }
    logic_render();
}

static void sub(unsigned page,const lv_image_dsc_t *heading,const char *detail)
{
    lv_obj_t *s=screens[page];
    button(s,8,12,100,40,"MENU",nav,HOME);
    art_center(rect(s,124,4,552,65,0x151f2b),heading);
    lv_obj_set_pos(label(s,detail,0xb7d0de),30,110);
}

void scope_ui_create(lv_display_t *disp)
{
    (void)disp;
    for(unsigned i=0;i<SCREEN_COUNT;i++) screens[i]=rect(NULL,0,0,W,H,0x090f17);
    menu();
    scope();
    logic_screen();
#if !defined(SCOPE_PREVIEW) && CONFIG_SCOPE_JP1_BENCH
    sub(SETTINGS,&art_setup,"BENCH | Confirm wiring before JP1 capture");
#else
    sub(SETTINGS,&art_setup,"SIM ONLY | External inputs disabled");
#endif
    button(screens[SETTINGS],30,180,325,58,"USB SIM A0",send_test,1);
    button(screens[SETTINGS],380,180,325,58,"USB SIM D0/D1",send_test,2);
#if !defined(SCOPE_PREVIEW) && CONFIG_SCOPE_JP1_BENCH
    button(screens[SETTINGS],30,250,325,58,"JP1 A0 TIMER (USB)",send_test,3);
    button(screens[SETTINGS],380,250,325,58,"JP1 D0/D1 (USB)",send_test,4);
    export_lbl=label(screens[SETTINGS],"JP1 is inactive until requested",0x99b3c2);
    lv_obj_set_pos(export_lbl,30,322);
    button(screens[SETTINGS],380,367,325,58,"D0 A/B TEST (USB)",send_test,6);
    sub(HELP,&art_help,"Scope D0/D1: JP1. Settings: capture to USB.");
#else
    export_lbl=label(screens[SETTINGS],"Select a synthetic capture to export",0x99b3c2);
    lv_obj_set_pos(export_lbl,30,270);
    sub(HELP,&art_help,"SIM only. No live measurements or input configuration.");
#endif
    sub(ABOUT,&art_about,"ESP32-P4 | Scope preview | Guition JC4880P443C");
    sub(RESERVED,&art_spare,"Reserved");
    lv_screen_load(screens[HOME]);
    lv_timer_create(tick,220,NULL);
    lv_timer_create(logic_tick,90,NULL);
#ifndef SCOPE_PREVIEW
#if CONFIG_SCOPE_JP1_BENCH
    logic_queue=xQueueCreateStatic(1,sizeof(logic_frame_t),(uint8_t *)&logic_queue_storage,
                                   &logic_queue_control);
#endif
#if CONFIG_SCOPE_JP1_BENCH
    const uint32_t internal = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    const unsigned tx_free=(unsigned)heap_caps_get_free_size(internal);
    const unsigned tx_big=(unsigned)heap_caps_get_largest_free_block(internal);
    const BaseType_t tx_ok=xTaskCreate(tx_run,"scope_tx",4096,NULL,3,&tx_task);
    const unsigned drv_free=(unsigned)heap_caps_get_free_size(internal);
    const unsigned drv_big=(unsigned)heap_caps_get_largest_free_block(internal);
    esp_err_t rc=ESP_ERR_INVALID_STATE;
    BaseType_t rx_ok=pdFAIL;
    unsigned rx_free=0,rx_big=0;
    if(tx_ok==pdPASS) {
        usb_serial_jtag_driver_config_t usb_cfg=USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
        usb_cfg.tx_buffer_size=4096;
        usb_cfg.rx_buffer_size=256;
        rc=usb_serial_jtag_is_driver_installed()?ESP_OK:usb_serial_jtag_driver_install(&usb_cfg);
        if(rc==ESP_OK) {
            usb_serial_jtag_vfs_use_driver();
            rx_free=(unsigned)heap_caps_get_free_size(internal);
            rx_big=(unsigned)heap_caps_get_largest_free_block(internal);
            rx_ok=xTaskCreate(ab_usb_rx,"scope_cmd",3072,NULL,2,NULL);
            if(rx_ok==pdPASS) {
                fputs("\nAB USB READY\n",stdout);
                fflush(stdout);
            }
        }
    }
    lv_obj_t *u=label(screens[SETTINGS],"",0xb7d0de);
    lv_obj_set_pos(u,30,137);
    lv_label_set_text_fmt(u,"USB: TX %s | driver %s | RX %s",
                         tx_ok==pdPASS?"OK":"FAIL",
                         tx_ok==pdPASS?esp_err_to_name(rc):"SKIPPED",
                         rc!=ESP_OK?"SKIPPED":rx_ok==pdPASS?"OK":"FAIL");
    lv_obj_t *m=label(screens[SETTINGS],"",0xb7d0de);
    lv_obj_set_pos(m,30,438);
    lv_label_set_text_fmt(m,"RAM F/L: TX %u/%u | drv %u/%u | RX %u/%u",
                         tx_free,tx_big,drv_free,drv_big,rx_free,rx_big);
#else
    xTaskCreate(tx_run,"scope_tx",4096,NULL,3,&tx_task);
#endif
#endif
}
