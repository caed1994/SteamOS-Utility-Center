// SPDX-FileCopyrightText: 2026 caed1994
// SPDX-License-Identifier: GPL-3.0-or-later

// The display and the touch of the Elecrow board: an EK79007 panel of
// 1024 x 600 on MIPI-DSI with two lanes, and a GT911 on the I2C bus.
//
// The functions of panel_display.h, as ../companion/main/panel_display.c
// gives them for the Waveshare board. The log, the frame counters and the
// reading of the touch are the same code. The panel is different: a DSI
// panel takes its pixels from a frame buffer of its own and has no pixel
// clock to change, so the boot and sleep clocks of the RGB panel are not
// here.
#include "panel_display.h"
#include "panel_ui_sleep.h"
#include "p4_board.h"
#include "bsp/esp-bsp.h"
#include "esp_check.h"
#include "esp_lcd_ek79007.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_touch.h"
#include "esp_lcd_touch_gt911.h"
#include "esp_lvgl_port.h"
#include <inttypes.h>
#include <stdint.h>
#include <string.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "panel_boot.h"
#include "panel_frames.h"
#include "lvgl_profiler/p4_profile.h"
#include "panel_screen.h"

// The screen of ui.c is the screen of this panel. A build without
// PANEL_BOARD_P4 draws for the square Waveshare screen.
_Static_assert(P4_LCD_H_RES == PANEL_SCREEN_W && P4_LCD_V_RES == PANEL_SCREEN_H,
               "ui.c must draw for the 1024 x 600 screen: define PANEL_BOARD_P4");
#include "panel_taps.h"

static lv_display_t *panel_screen;
static lv_indev_t *panel_input;
static esp_lcd_touch_handle_t panel_touch;
static bool is_asleep;

/* The timing of the examples of Elecrow for this panel: a pixel clock of
 * 51 MHz and 900 Mbit/s on each of the two lanes. */
#define PANEL_DPI_MHZ 51
#define PANEL_LANE_MBPS 900
#define PANEL_HSYNC_BACK 160
#define PANEL_HSYNC_PULSE 70
#define PANEL_HSYNC_FRONT 160
#define PANEL_VSYNC_BACK 23
#define PANEL_VSYNC_PULSE 10
#define PANEL_VSYNC_FRONT 12
#define PANEL_FRAME_CLOCKS \
    ((P4_LCD_H_RES + PANEL_HSYNC_BACK + PANEL_HSYNC_PULSE + PANEL_HSYNC_FRONT) * \
     (P4_LCD_V_RES + PANEL_VSYNC_BACK + PANEL_VSYNC_PULSE + PANEL_VSYNC_FRONT))

/* The DPI panel reads each RGB565 pixel in the byte order of the CPU, so
 * LVGL must not swap the two bytes. With the swap, the board showed the
 * dark theme as a brown background with light green text. */
#define PANEL_SWAP_BYTES false

#define BACKLIGHT_SLEEP_PERCENT 5

#define LOG_REPEATS 64
static char last_line[80];
static uint32_t repeats;
static void lvgl_log(lv_log_level_t level,const char *text)
{
    size_t len=strlen(text);
    while(len && (text[len-1]=='\n' || text[len-1]=='\r')) len--;
    size_t keep=len<sizeof(last_line)-1?len:sizeof(last_line)-1;
    if(strlen(last_line)==keep && strncmp(text,last_line,keep)==0){
        if(++repeats%LOG_REPEATS)return;
    }else{
        memcpy(last_line,text,keep);last_line[keep]=0;
        repeats=0;
    }
    if(level==LV_LOG_LEVEL_USER)
        ESP_LOGI("lvgl","%.*s%s",(int)len,text,repeats?" and again":"");
    else if(level>=LV_LOG_LEVEL_ERROR)
        ESP_LOGE("lvgl","%.*s%s",(int)len,text,repeats?" and again":"");
    else if(level==LV_LOG_LEVEL_WARN)
        ESP_LOGW("lvgl","%.*s%s",(int)len,text,repeats?" and again":"");
    else
        ESP_LOGI("lvgl","%.*s%s",(int)len,text,repeats?" and again":"");
}

#define PANEL_LVGL_STACK (16 * 1024)

size_t panel_display_stack_bytes(void){return PANEL_LVGL_STACK;}

static void frame_begun(lv_event_t *e)
{
    (void)e;
    panel_frames_begin(&panel_frames,esp_timer_get_time());
}
static void frame_flush(lv_event_t *e)
{
    if(lv_display_flush_is_last(lv_event_get_target(e)))
        panel_frames_drawn(&panel_frames,esp_timer_get_time());
}
static void frame_flushed(lv_event_t *e)
{
    if(!lv_display_flush_is_last(lv_event_get_target(e)))return;
    if(panel_boot_playing())panel_frames_break(&panel_frames);
    else panel_frames_shown(&panel_frames,esp_timer_get_time());
}
static void frame_wait_begin(lv_event_t *e)
{
    (void)e;
    panel_frames_wait_begin(&panel_frames,esp_timer_get_time());
}
static void frame_wait_end(lv_event_t *e)
{
    (void)e;
    panel_frames_wait_end(&panel_frames,esp_timer_get_time());
}

/* The hooks of the profiler of LVGL. See lvgl_profiler/p4_profile.h. */
void p4_profile_begin(const char *tag)
{
    p4_profile_enter(xTaskGetCurrentTaskHandle(),tag,esp_timer_get_time());
}
void p4_profile_end(const char *tag)
{
    p4_profile_leave(xTaskGetCurrentTaskHandle(),tag,esp_timer_get_time());
}
#define PROFILE_EVERY_US (30*1000000LL)
/* Each 30 s a line with where the time of the frames went since the line
 * before, and no line while no frame is drawn. */
static void profile_report(void *arg)
{
    (void)arg;
    static p4_profile_sums_t before;
    p4_profile_sums_t now;
    char line[256];
    p4_profile_sums(&now);
    if(p4_profile_line(&now,&before,line,sizeof line))ESP_LOGI("panel_profile","%s",line);
    before=now;
}

static uint32_t lvgl_tick_ms(void)
{
    return (uint32_t)(esp_timer_get_time()/1000);
}

static bool touch_down;
static lv_point_t touch_at;
static void touch_read(lv_indev_t *indev,lv_indev_data_t *data)
{
    (void)indev;
    uint32_t now=(uint32_t)(esp_timer_get_time()/1000);
    esp_lcd_touch_point_data_t point={0};
    uint8_t count=0;
    esp_err_t err=esp_lcd_touch_read_data(panel_touch);
    if(err==ESP_OK)err=esp_lcd_touch_get_data(panel_touch,&point,&count,1);
    panel_taps_press_t done;
    bool over;
    if(err!=ESP_OK){
        over=panel_taps_read(&panel_taps,now,false,touch_down,touch_at.x,touch_at.y,-1,&done);
    }else{
        touch_down=count>0;
        if(touch_down){touch_at.x=point.x;touch_at.y=point.y;}
        over=panel_taps_read(&panel_taps,now,true,touch_down,point.x,point.y,
                             touch_down?point.strength:-1,&done);
    }
    data->point=touch_at;
    data->state=touch_down?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;
    if(over){
        static const char *const ends[]={"nothing to tap","tap","swipe","LOST tap"};
        ESP_LOGI("panel_touch","%s: %" PRIu32 " ms, moved %d px, smallest contact %d",
                 ends[done.end],done.ms,done.moved,done.weakest);
    }
}
static void touch_event(lv_event_t *e)
{
    lv_event_code_t code=lv_event_get_code(e);
    lv_obj_t *on=lv_event_get_param(e);
    if(code==LV_EVENT_PRESSED)panel_taps_pressed(&panel_taps,on&&lv_obj_get_event_count(on)>0);
    else if(code==LV_EVENT_RELEASED)panel_taps_released(&panel_taps,lv_indev_get_scroll_obj(panel_input)!=NULL);
    else if(code==LV_EVENT_CLICKED)panel_taps_clicked(&panel_taps);
}
static void touch_chip_read(void)
{
    uint8_t config[PANEL_TAPS_CHIP_LENGTH];
    esp_err_t err=esp_lcd_panel_io_rx_param(panel_touch->io,PANEL_TAPS_CHIP_START,config,sizeof config);
    if(err!=ESP_OK||!panel_taps_chip_parse(config,sizeof config,&panel_taps_chip)){
        ESP_LOGW("panel_touch","The configuration of the touch controller could not be read: %s",
                 err!=ESP_OK?esp_err_to_name(err):"its checksum does not hold");
        return;
    }
    ESP_LOGI("panel_touch","Touch controller: configuration %c, thresholds %d down and %d up, "
             "a report every %d ms",panel_taps_chip.version,panel_taps_chip.touch_level,
             panel_taps_chip.leave_level,panel_taps_chip.report_ms);
}

/* The GT911 answers at 0x5D or at 0x14, by the level of its INT line at
 * its reset. The driver sets that level, and the examples of Elecrow try
 * the second address when the first gives no answer. */
static esp_err_t touch_start(esp_lcd_touch_handle_t *out)
{
    i2c_master_bus_handle_t i2c=p4_i2c_bus();
    ESP_RETURN_ON_FALSE(i2c,ESP_FAIL,"panel_touch","no I2C bus");
    const esp_lcd_touch_config_t config={
        .x_max=P4_LCD_H_RES,.y_max=P4_LCD_V_RES,
        .rst_gpio_num=P4_TOUCH_RST,.int_gpio_num=P4_TOUCH_INT,
        .levels={.reset=0,.interrupt=0},
    };
    const uint32_t addresses[]={ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS,
                                ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS_BACKUP};
    esp_err_t err=ESP_FAIL;
    for(size_t i=0;i<sizeof addresses/sizeof addresses[0];i++){
        esp_lcd_panel_io_i2c_config_t io_config=ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG();
        io_config.dev_addr=addresses[i];
        io_config.scl_speed_hz=400000;
        esp_lcd_panel_io_handle_t io=NULL;
        err=esp_lcd_new_panel_io_i2c(i2c,&io_config,&io);
        if(err!=ESP_OK)continue;
        esp_lcd_touch_config_t touch=config;
        touch.driver_data=&io_config.dev_addr;
        err=esp_lcd_touch_new_i2c_gt911(io,&touch,out);
        if(err==ESP_OK){
            ESP_LOGI("panel_touch","GT911 at 0x%02" PRIX32,addresses[i]);
            return ESP_OK;
        }
        esp_lcd_panel_io_del(io);
    }
    return err;
}

static esp_err_t panel_start(esp_lcd_panel_handle_t *panel,esp_lcd_panel_io_handle_t *io)
{
    ESP_RETURN_ON_ERROR(p4_power_rails(),"panel_display","LDO");
    esp_lcd_dsi_bus_handle_t dsi=NULL;
    const esp_lcd_dsi_bus_config_t bus={
        .bus_id=0,.num_data_lanes=2,
        .phy_clk_src=MIPI_DSI_PHY_CLK_SRC_DEFAULT,
        .lane_bit_rate_mbps=PANEL_LANE_MBPS,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_dsi_bus(&bus,&dsi),"panel_display","DSI bus");
    const esp_lcd_dbi_io_config_t dbi={.virtual_channel=0,.lcd_cmd_bits=8,.lcd_param_bits=8};
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_dbi(dsi,&dbi,io),"panel_display","DBI");
    const esp_lcd_dpi_panel_config_t dpi={
        .dpi_clk_src=MIPI_DSI_DPI_CLK_SRC_DEFAULT,
        .dpi_clock_freq_mhz=PANEL_DPI_MHZ,
        .virtual_channel=0,
        .pixel_format=LCD_COLOR_PIXEL_FORMAT_RGB565,
        .num_fbs=1,
        .video_timing={
            .h_size=P4_LCD_H_RES,.v_size=P4_LCD_V_RES,
            .hsync_back_porch=PANEL_HSYNC_BACK,.hsync_pulse_width=PANEL_HSYNC_PULSE,
            .hsync_front_porch=PANEL_HSYNC_FRONT,
            .vsync_back_porch=PANEL_VSYNC_BACK,.vsync_pulse_width=PANEL_VSYNC_PULSE,
            .vsync_front_porch=PANEL_VSYNC_FRONT,
        },
        .flags.use_dma2d=true,
    };
    ek79007_vendor_config_t vendor={.mipi_config={.dsi_bus=dsi,.dpi_config=&dpi}};
    const esp_lcd_panel_dev_config_t device={
        .reset_gpio_num=-1,
        .rgb_ele_order=LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel=16,
        .vendor_config=&vendor,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_ek79007(*io,&device,panel),"panel_display","EK79007");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(*panel),"panel_display","reset");
    return esp_lcd_panel_init(*panel);
}

lv_display_t *panel_display_start(void)
{
    const char *tag="panel_display";
    ESP_RETURN_ON_FALSE(xPortGetCoreID()==1,NULL,tag,"Display must initialize on core 1");
    lvgl_port_cfg_t port=ESP_LVGL_PORT_INIT_CONFIG();
    port.task_affinity=1;
    port.task_stack=PANEL_LVGL_STACK;
    ESP_ERROR_CHECK(lvgl_port_init(&port));
    lv_log_register_print_cb(lvgl_log);
    lvgl_port_lock(0);
    lv_tick_set_cb(lvgl_tick_ms);
    lvgl_port_unlock();

    /* Dark until the first frame is in the buffer, then the level of the
     * startup animation, as on the Waveshare board. */
    ESP_ERROR_CHECK(p4_backlight_init());
    esp_lcd_panel_handle_t panel=NULL;
    esp_lcd_panel_io_handle_t io=NULL;
    ESP_ERROR_CHECK(panel_start(&panel,&io));
    panel_frames_period(&panel_frames,
                        (int64_t)PANEL_FRAME_CLOCKS*1000000/(PANEL_DPI_MHZ*1000000LL));

    /* LVGL draws into two buffers of its own in PSRAM, and each flush
     * copies the area into the frame buffer of the panel with the 2D-DMA.
     * The byte swap happens on that copy, so it needs buffers of LVGL and
     * not the frame buffer itself. See tests/test_panel_p4.py for the size. */
    const lvgl_port_display_cfg_t display={
        .io_handle=io,
        .panel_handle=panel,
        .control_handle=panel,
        .buffer_size=P4_LCD_H_RES*P4_LCD_V_RES,
        .double_buffer=true,
        .hres=P4_LCD_H_RES,.vres=P4_LCD_V_RES,
        .color_format=LV_COLOR_FORMAT_RGB565,
        .flags={.buff_dma=false,.buff_spiram=true,.sw_rotate=false,
                .swap_bytes=PANEL_SWAP_BYTES},
    };
    const lvgl_port_display_dsi_cfg_t dsi={.flags={.avoid_tearing=false}};
    lv_display_t *screen=lvgl_port_add_disp_dsi(&display,&dsi);
    ESP_RETURN_ON_FALSE(screen,NULL,tag,"LVGL display allocation failed");

    lvgl_port_lock(0);
    lv_obj_t *blank=lv_screen_active();
    if(blank){
        lv_obj_set_style_bg_color(blank,lv_color_black(),0);
        lv_obj_set_style_bg_opa(blank,LV_OPA_COVER,0);
        lv_obj_invalidate(blank);
        lv_refr_now(screen);
    }
    lvgl_port_unlock();
    bsp_display_brightness_set(BACKLIGHT_SLEEP_PERCENT);

    esp_lcd_touch_handle_t touch=NULL;
    ESP_ERROR_CHECK(touch_start(&touch));
    panel_touch=touch;
    const lvgl_port_touch_cfg_t input={.disp=screen,.handle=touch};
    panel_input=lvgl_port_add_touch(&input);
    ESP_RETURN_ON_FALSE(panel_input,NULL,tag,"Touch allocation failed");
    touch_chip_read();
    panel_taps_reset(&panel_taps);

    lvgl_port_lock(0);
    lv_indev_set_read_cb(panel_input,touch_read);
    lv_indev_add_event_cb(panel_input,touch_event,LV_EVENT_ALL,NULL);
    lv_display_add_event_cb(screen,frame_begun,LV_EVENT_REFR_START,NULL);
    lv_display_add_event_cb(screen,frame_flush,LV_EVENT_FLUSH_START,NULL);
    lv_display_add_event_cb(screen,frame_flushed,LV_EVENT_FLUSH_FINISH,NULL);
    lv_display_add_event_cb(screen,frame_wait_begin,LV_EVENT_FLUSH_WAIT_START,NULL);
    lv_display_add_event_cb(screen,frame_wait_end,LV_EVENT_FLUSH_WAIT_FINISH,NULL);
    /* One tile for each frame. With a tile for each draw unit, LVGL walks
     * the objects once for each tile, and the profile of build 9 put 15 ms
     * of each frame of a swipe into that walk. Both draw units still take
     * the draw tasks of the one tile. */
    lv_display_set_tile_cnt(screen,1);
    lvgl_port_unlock();
    panel_screen=screen;
    const esp_timer_create_args_t profile={.callback=profile_report,.name="panel_profile"};
    esp_timer_handle_t profile_timer=NULL;
    if(esp_timer_create(&profile,&profile_timer)==ESP_OK)
        esp_timer_start_periodic(profile_timer,PROFILE_EVERY_US);
    ESP_LOGI(tag,"MIPI-DSI: %dx%d, EK79007, %d MHz, 2 lanes of %d Mbit/s, "
             "byte swap %s, core=1",P4_LCD_H_RES,P4_LCD_V_RES,PANEL_DPI_MHZ,
             PANEL_LANE_MBPS,PANEL_SWAP_BYTES?"on":"off");
    return screen;
}

static void backlight_off(void)
{
    esp_err_t err=bsp_display_brightness_set(BACKLIGHT_SLEEP_PERCENT);
    if(err!=ESP_OK)
        ESP_LOGW("panel_display","backlight to %d%% refused: %s",
                 BACKLIGHT_SLEEP_PERCENT,esp_err_to_name(err));
}

void panel_display_boot_over(void)
{
}

bool panel_display_touched(void)
{
    if(!panel_touch || !is_asleep)return false;
    if(esp_lcd_touch_read_data(panel_touch)!=ESP_OK)return false;
    esp_lcd_touch_point_data_t point={0};
    uint8_t count=0;
    return esp_lcd_touch_get_data(panel_touch,&point,&count,1)==ESP_OK && count>0;
}

void panel_display_sleep_clock(const char *time,const char *date,const char *alarm)
{
    if(panel_screen)panel_ui_sleep_clock(panel_screen,time,date,alarm);
}

esp_err_t panel_display_standby(bool sleep,int brightness)
{
    if(!panel_screen || !panel_input)return ESP_ERR_INVALID_STATE;
    if(sleep==is_asleep)return ESP_OK;
    if(sleep){
        panel_ui_sleep(panel_screen,panel_input,true);
        panel_taps_break(&panel_taps);
        backlight_off();
        ESP_LOGI("panel_display","Display asleep: backlight down to %d%%",
                 BACKLIGHT_SLEEP_PERCENT);
    }else{
        panel_taps_break(&panel_taps);
        panel_ui_sleep(panel_screen,panel_input,false);
        esp_err_t err=bsp_display_brightness_set(brightness);
        if(err!=ESP_OK){
            backlight_off();
            panel_ui_sleep(panel_screen,panel_input,true);
            return err;
        }
        ESP_LOGI("panel_display","Backlight ON: PWM restored to %d%%",brightness);
    }
    is_asleep=sleep;
    return ESP_OK;
}
