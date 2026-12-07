#include "scope_ui.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
enum {W=800,H=480};
static uint8_t img[W*H*3], draw[W*50*3];
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *px)
{
    int w=lv_area_get_width(a);
    assert(a->x1>=0 && a->x2<W && a->y1>=0 && a->y2<H);
    for(int y=a->y1; y<=a->y2; y++) for(int x=a->x1; x<=a->x2; x++) {
        unsigned i=(y*W+x)*3,j=((y-a->y1)*w+(x-a->x1))*3;
        img[i]=px[j+2]; img[i+1]=px[j+1]; img[i+2]=px[j];
    }
    lv_display_flush_ready(d);
}
static void save(lv_display_t *d,const char *path)
{
    lv_refr_now(d);
    FILE *f=fopen(path,"wb");
    assert(f);
    fprintf(f,"P6\n%d %d\n255\n",W,H);
    assert(fwrite(img,1,sizeof img,f)==sizeof img && !fclose(f));
}
static int touch_x, touch_y;
static bool touch_down;
static lv_indev_t *pointer;
static void pointer_read(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    data->point=(lv_point_t){touch_x,touch_y};
    data->state=touch_down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}
static void touch(int x,int y,bool down)
{
    touch_x=x; touch_y=y; touch_down=down;
    lv_tick_inc(16); lv_indev_read(pointer);
}
static void click(int x,int y) {touch(x,y,true); touch(x,y,false);}
static uint32_t pixel(int x,int y)
{
    const unsigned i=(y*W+x)*3;
    return (uint32_t)img[i]<<16|(uint32_t)img[i+1]<<8|img[i+2];
}
static void color(lv_display_t *d,int x,int y,uint32_t expect)
{
    lv_refr_now(d);
    const uint32_t actual=pixel(x,y);
    if(actual!=expect) fprintf(stderr,"(%d,%d) actual=#%06x expected=#%06x\n",x,y,(unsigned)actual,(unsigned)expect);
    assert(actual==expect);
}
static void caption(lv_obj_t *b,const char *s)
{ assert(!strcmp(lv_label_get_text(lv_obj_get_child(b,0)),s)); }

static const char known[]="S 68:W/A 00/A Sr 68:R/A 37/N P";
static uint8_t sample[2048];
static unsigned sample_count;
static bool lane_swap;
static void samples(unsigned scl,unsigned sda,unsigned count)
{
    while(count--){
        assert(sample_count<sizeof sample);
        sample[sample_count++]=lane_swap?sda+2*scl:scl+2*sda;
    }
}
static void i2c_start(void){samples(1,1,6);samples(1,0,6);samples(0,0,4);}
static void i2c_bit(unsigned b){samples(0,b,4);samples(1,b,5);samples(0,b,1);}
static void i2c_byte(unsigned v,bool ack)
{
    for(int i=7;i>=0;--i)i2c_bit((v>>i)&1);
    i2c_bit(!ack);
}
static void capture_fixture(bool swapped)
{
    sample_count=0;lane_swap=swapped;
    i2c_start();i2c_byte(0xd0,true);i2c_byte(0x00,true);
    samples(0,1,5);i2c_start();i2c_byte(0xd1,true);i2c_byte(0x37,false);
    samples(0,0,5);samples(1,0,5);samples(1,1,20);
    click(695,445); /* SINGLE: one known capture, then HOLD */
    scope_ui_preview_logic(sample,sample_count);
}
static const char *result(lv_obj_t *screen)
{
    for(uint32_t i=0;i<lv_obj_get_child_count(screen);++i){
        lv_obj_t *o=lv_obj_get_child(screen,(int32_t)i);
        if(lv_obj_check_type(o,&lv_label_class)&&!lv_obj_has_flag(o,LV_OBJ_FLAG_HIDDEN)){
            const char *s=lv_label_get_text(o);
            if(!strncmp(s,"I2C D",5)||!strncmp(s,"UART 115200 ",12)||!strncmp(s,"D0 ",3))return s;
        }
    }
    return "";
}
static void check_mapping(lv_display_t *d,lv_obj_t *logic,lv_obj_t *footer)
{
    lv_obj_t *map=lv_obj_get_child(logic,5);
    lv_obj_t *scale=lv_obj_get_child(logic,2);
    lv_obj_update_layout(logic);
    lv_area_t a,b; lv_obj_get_coords(scale,&a); lv_obj_get_coords(lv_obj_get_child(logic,3),&b);
    assert(a.x2<b.x1);
    assert(!lv_obj_has_state(map,LV_STATE_DISABLED));
    caption(map,"SCL: D0");
    assert(!strcmp(result(logic),"I2C D0=SCL D1=SDA: waiting"));
    capture_fixture(false);
    assert(strstr(result(logic),"D0=SCL D1=SDA:")&&strstr(result(logic),known));
    caption(lv_obj_get_child(footer,2),"HOLD");
    capture_fixture(true);
    assert(!strstr(result(logic),known));
    const unsigned requests=scope_ui_preview_requests();
    touch(600,26,true);color(d,567,15,0x385979);
    touch(600,26,false);color(d,567,15,0x263545);
    caption(map,"SCL: D1");
    assert(strstr(result(logic),"D1=SCL D0=SDA:")&&strstr(result(logic),known));
    assert(scope_ui_preview_requests()==requests);
    caption(lv_obj_get_child(footer,2),"HOLD");
    caption(lv_obj_get_child(logic,6),"TRIG D0 +");
    save(d,"digital-scl-d1.ppm");
    click(390,26);
    assert(lv_obj_has_state(map,LV_STATE_DISABLED)&&!*result(logic));
    click(600,26);caption(map,"SCL: D1");
    click(390,26);assert(strstr(result(logic),known));
    click(600,26);caption(map,"SCL: D0");assert(!strstr(result(logic),known));
    capture_fixture(false);assert(strstr(result(logic),known));
    save(d,"digital-scl-d0.ppm");
    puts("PASS: I2C fixture through actual widget in both channel orders; HOLD retains frame; disabled mapping does not change it");
}


static void test_uart_screen(lv_display_t *d,lv_obj_t *logic,lv_obj_t *footer)
{
    lv_obj_t *map=lv_obj_get_child(logic,5);
    click(500,26);
    for(unsigned i=0;i<12;i++)click(100,445);
    for(unsigned i=0;i<10;i++){
        lv_obj_update_layout(logic);
        lv_area_t a,b;
        lv_obj_get_coords(lv_obj_get_child(logic,2),&a);
        lv_obj_get_coords(lv_obj_get_child(logic,3),&b);
        assert(a.x2<b.x1);
        click(290,445);
    }
    caption(lv_obj_get_child(logic,3),"I2C OFF");
    caption(lv_obj_get_child(logic,4),"UART ON");
    caption(map,"RX: D0");
    color(d,448,15,0x235c55);
    sample_count=0;lane_swap=true; /* Put the UART on D1, leave D0 idle. */
    samples(1,1,100);
    const unsigned message[]={ 'G','U','I','T','I','O','N',' ','U','A','R','T',' ','O','K','\r','\n',0xa5 };
    unsigned slot=0;
    for(unsigned j=0;j<sizeof message/sizeof *message;j++)
        for(unsigned bit=0;bit<10;bit++,slot++){
            const unsigned v=bit==0?0:bit==9?1:(message[j]>>(bit-1))&1u;
            const unsigned dt=(slot+1)*1000000u/115200u-slot*1000000u/115200u;
            samples(v,1,dt);
        }
    samples(1,1,100);
    click(695,445);scope_ui_preview_logic(sample,sample_count);
    assert(strstr(result(logic),"D0: no synced bytes"));
    const unsigned requests=scope_ui_preview_requests();
    click(601,26);caption(map,"RX: D1");
    assert(!strcmp(result(logic),"UART 115200 8N1 D1: GUITION UART OK\\r\\n<A5>"));
    assert(scope_ui_preview_requests()==requests);
    caption(lv_obj_get_child(footer,2),"HOLD");
    save(d,"digital-uart.ppm");
    click(390,26);
    caption(lv_obj_get_child(logic,4),"UART OFF");
    caption(map,"SCL: D0");
    capture_fixture(false);assert(strstr(result(logic),known));
    puts("PASS: UART display on D1, channel change on the held frame, text/hex, I2C restoration");
}

static void test_pwm_screen(lv_display_t *d,lv_obj_t *logic)
{
    static uint8_t signal[55296];
    click(54,381);
    color(d,14,367,0x235c55);
    caption(lv_obj_get_child(logic,3),"I2C OFF");
    for(unsigned i=0;i<sizeof signal;++i)
        signal[i]=(i%1000<250) | 2u*((i+231)%1000<750);
    click(695,445);scope_ui_preview_logic(signal,sizeof signal);
    const char expected[]="D0 1000 Hz / 250 us / 25.0%   |   D1 1000 Hz / 750 us / 75.0%";
    assert(!strcmp(result(logic),expected));
    const lv_font_t *font=&lv_font_montserrat_20;
    lv_point_t size; lv_text_get_size(&size,expected,font,0,0,2000,LV_TEXT_FLAG_NONE);
    assert(size.x<687);
    save(d,"digital-pwm.ppm");
    for(unsigned i=0;i<sizeof signal;++i)
        signal[i]=((i+19001)%20000<1500);
    click(695,445);scope_ui_preview_logic(signal,sizeof signal);
    const char slow[]="D0 50 Hz / 1.50 ms / 7.5%   |   D1 low in frame";
    assert(!strcmp(result(logic),slow));
    click(100,445);assert(!strcmp(result(logic),slow));
    click(695,445);scope_ui_preview_logic(signal,4096);
    assert(strstr(result(logic),"1.50 ms (width only)"));
    click(490,26);
    color(d,14,367,0x263545);
    assert(strstr(result(logic),"UART 115200"));
    puts("PASS: PWM screen, 25%/75%, 50 Hz, zoom independence, width only, decoder switch");
}

int main(void)
{
    const uint32_t base=0x263545, down=0x385979, active=0x235c55;
    lv_init();
    lv_display_t *d=lv_display_create(W,H);
    lv_display_set_color_format(d,LV_COLOR_FORMAT_RGB888);
    lv_display_set_buffers(d,draw,NULL,sizeof draw,LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d,flush);
    pointer=lv_indev_create();
    lv_indev_set_type(pointer,LV_INDEV_TYPE_POINTER);
    lv_indev_set_display(pointer,d);
    lv_indev_set_read_cb(pointer,pointer_read);
    scope_ui_create(d);
    lv_obj_t *home=lv_screen_active();
    assert(lv_obj_get_child_count(home)==8);
    for(int i=0;i<6;++i)color(d,28+(i%2)*389,85+(i/2)*107,base);
    save(d,"menu-idle.ppm");
    touch(200,120,true);
    color(d,28,85,down); color(d,417,85,base);
    assert(lv_screen_active()==home);
    save(d,"menu-pressed.ppm");
    touch(200,120,false);
    lv_obj_t *scope=lv_screen_active(), *footer=lv_obj_get_child(scope,-1);
    assert(scope!=home);
    color(d,675,418,active);
    caption(lv_obj_get_child(footer,5),"RUN");
    click(726,437);
    color(d,675,418,base);
    caption(lv_obj_get_child(footer,5),"HOLD");
    click(726,27);
    lv_obj_t *logic=lv_screen_active();
    assert(logic!=scope && logic!=home);
    footer=lv_obj_get_child(logic,-1);
    color(d,340,15,base); color(d,673,15,active); color(d,412,425,active);
    caption(lv_obj_get_child(footer,2),"RUN");
    touch(390,26,true); color(d,340,15,down);
    touch(390,26,false); color(d,340,15,active);
    touch(390,26,true); color(d,340,15,down);
    touch(390,26,false); color(d,340,15,base);
    click(390,26); color(d,340,15,active);
    click(730,26); color(d,673,15,base);
    click(730,26); color(d,673,15,active);
    touch(100,445,true); color(d,16,425,down);
    touch(100,445,false); color(d,16,425,base);
    touch(695,445,true); color(d,610,425,down);
    touch(695,445,false); color(d,610,425,base); color(d,412,425,base);
    caption(lv_obj_get_child(footer,2),"HOLD");
    click(500,445); color(d,412,425,active);
    caption(lv_obj_get_child(footer,2),"RUN");
    save(d,"digital-active.ppm");
    check_mapping(d,logic,footer);
    test_uart_screen(d,logic,footer);
    test_pwm_screen(d,logic);
    click(40,26);
    assert(lv_screen_active()==scope);
    click(40,26);
    assert(lv_screen_active()==home);
    color(d,28,85,base);
    puts("PASS: real LVGL pointer input, 6 idle tiles, single pressed tile, press over active, I2C/trigger/RUN/HOLD, TIME/SINGLE release, navigation");
}
