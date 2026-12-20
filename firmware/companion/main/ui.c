// SPDX-FileCopyrightText: 2026 caed1994
// SPDX-License-Identifier: GPL-3.0-or-later
#include <stdarg.h>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "lvgl.h"
#include "ui.h"
#include "icons.h"
#include "panel_frames.h"
#include "panel_taps.h"
#include "panel_text.h"
#include "panel_ui_sleep.h"
#include "panel_timer.h"
#include "panel_fonts.h"
#include "panel_update.h"
#include "panel_screen.h"
#ifdef PANEL_BOARD_P4
#include "src/libs/tjpgd/tjpgd.h"
#include "src/misc/cache/instance/lv_image_cache.h"
#endif

/* The colours of the theme and the accent somebody chose: see
 * panel_theme.h. panel_ui_create takes them before it builds anything, and
 * a new choice builds the screen again, the way a new language does. Each
 * name here was a fixed colour of the dark theme, and ACCENT was BLUE.
 *
 * ACCENT is for a face: a slider, a switch, a bar, a button. ACCENT_TEXT is
 * for words and thin lines in the accent, on a card or a button. The two
 * are one colour in the dark theme. In the light one, a yellow that reads
 * as words on white is a brown that does not look yellow as a face. */
static panel_palette_t palette;
#define BG palette.bg
#define CARD palette.card
#define EDGE palette.edge
#define TEXT palette.text
#define MUTED palette.muted
#define BUTTON palette.button
#define ACCENT palette.accent
#define ACCENT_TEXT palette.accent_text
#define ON_ACCENT palette.on_accent
#define KNOB palette.knob
#define KNOB_EDGE palette.knob_edge
/* The width of that rim: none where it is the knob itself, because a rim in
 * the colour of the knob still draws the edge of the knob again, a shade
 * off the one the dark theme always had. */
#define KNOB_RIM (KNOB_EDGE!=KNOB)
#define RED palette.red
#define TINT palette.tint
#define ON_TINT palette.on_tint
#define WARN palette.warn
/* A choice that is on: the profile of the CPU, the theme, a day of the
 * alarm, a row of a menu. The square screen fills it with the accent. The
 * wide screen gives it the tint and the words in the accent, so that only
 * a button that acts, such as Done, is a face in the full accent. */
#define LIT_FACE PANEL_WIDE(ACCENT,TINT)
#define LIT_WORDS PANEL_WIDE(ON_ACCENT,ON_TINT)
#ifdef PANEL_BOARD_P4
/* The pill of the connection in the head of the wide screen: its place in
 * the area that opens the page of the PC, its height, the room at each
 * end, the room between the dot and the words, and the most room for the
 * words. The pill stays inside the area of 234, and its middle is the
 * middle of the signs of the controllers, at 31. */
#define PILL_X 10
#define PILL_HIGH 36
#define PILL_Y (31-PILL_HIGH/2)
#define PILL_SIDE 14
#define PILL_GAP 10
#define PILL_WORDS (234-2*PILL_X-2*PILL_SIDE-PILL_GAP-10)
/* A reading near its limit on the wide screen: orange, and red at the
 * limit. Load stays in the accent, because a card at full load in a game is
 * no fault. A drive that is nearly full is red on both screens. */
#define WARM_C 85
#define HOT_C 95
#define LOW_BATTERY 20
#define EMPTY_BATTERY 10
static uint32_t heat_colour(int celsius,uint32_t otherwise)
{
    return celsius>=HOT_C?RED:celsius>=WARM_C?WARN:otherwise;
}
/* A battery that charges is no warning, and neither is one with no level. */
static uint32_t battery_colour(int level,bool charging,uint32_t otherwise)
{
    if(level<0||charging)return otherwise;
    return level<=EMPTY_BATTERY?RED:level<=LOW_BATTERY?WARN:otherwise;
}
/* A memory with a tenth of it or less free, as a drive. */
static bool nearly_full(int64_t part,int64_t whole){return whole>0&&part>=whole-whole/10;}
#endif

static lv_obj_t *connection,*dot,*audio_status,*audio_toggle,*audio_knob,*volume,*brightness_label,*sleep_label,*message;
static lv_obj_t *controls[6],*overlay,*setup_screen,*setup_text,*cpu_value,*gpu_value,*power_value;
/* The screen of the pairing with the PC, and what changes on it. */
static lv_obj_t *pair_screen,*pair_text,*pair_code,*pair_pc,*pair_left,*pair_right,*pair_right_label;
/* Not in controls[]: that table is indexed by the action, it holds the
 * six the service performs, and PANEL_WAKE is done by the panel. */
static lv_obj_t *wake_button,*wake_what;
/* The second and third pages. Not in controls[] either: that table is
 * indexed by the action and holds the six on the first page. */
static lv_obj_t *mode_now,*mode_button,*mode_caption,*playing_name,*achievement_count;
#ifdef PANEL_BOARD_P4
/* The card of the game, its name box, its picture, and the line and the
 * name of the achievements, which move under the picture. */
static lv_obj_t *play_box,*play_head,*art_image,*achievements_rule,*achievements_said;
static bool art_on,art_good;
static bool art_decode(void);
static void art_show(void);
#endif
/* The room of the name on the third page: from under the line below "Now
 * playing" at 44 to the line over the achievements. */
#define NAME_TOP 45
#define NAME_ROOM PANEL_WIDE(71,120)
#define NAME_FONT (&panel_font_26)
#ifdef PANEL_BOARD_P4
/* The wide screen moves the name under the picture of the game. See
 * art_layout. */
static int32_t name_top=NAME_TOP,name_room=NAME_ROOM;
#define NAME_AT name_top
#define NAME_SPACE name_room
#else
#define NAME_AT NAME_TOP
#define NAME_SPACE NAME_ROOM
#endif
/* Under that line: the name of the achievements and their count, in the
 * middle of the room down to the foot of the card. */
#define ACHIEVEMENTS_Y PANEL_WIDE(160,236)
/* The card of the session on the second page. The card of the drives
 * fills the page under it. */
#define MODE_HIGH PANEL_WIDE(104,120)
LV_FONT_DECLARE(panel_count_font);
static void name_show(const char *text);
static lv_obj_t *drive_rows[PANEL_DRIVES],*drive_names[PANEL_DRIVES];
static lv_obj_t *drive_bars[PANEL_DRIVES],*drive_free[PANEL_DRIVES];
static lv_obj_t *no_drives,*band,*esp_power,*wifi_mark;
/* The fourth page: the clock, and the timer under it. */
LV_FONT_DECLARE(panel_clock_font);
static lv_obj_t *clock_digits,*clock_date,*timer_value,*timer_minus,*timer_plus;
static lv_obj_t *timer_go,*timer_go_label,*timer_reset,*alarm_layer;
/* The alarm clock: its button on the clock card, the layer that sets it,
 * and the layer over everything while it rings. See alarm_clock_open. */
static lv_obj_t *alarm_clock_button,*alarm_clock_icon,*alarm_clock_layer,*alarm_clock_ring_layer;
static lv_obj_t *alarm_clock_switch,*alarm_clock_hours,*alarm_clock_minutes,*alarm_clock_status;
static lv_obj_t *alarm_clock_days[PANEL_ALARM_DAYS];
/* The timer itself is not part of the screen. panel_ui_create builds the
 * screen again when the language changes, and a timer that runs goes on
 * running through that. */
static panel_timer_t timer;
/* When a held + or - last counted on. LVGL repeats a held press every
 * 100 ms, and the steps of five come every TIMER_HOLD_EVERY_MS of those. */
static uint32_t hold_counted;
#define TIMER_HOLD_EVERY_MS 400
/* The card of the clock, and in the card of the timer under it its row of
 * - and + and its row of Start and Reset. */
#define CLOCK_HIGH PANEL_WIDE(136,184)
/* The gap between two cards of a page of the wide screen, and of most
 * pages of the square screen. */
#define CARD_GAP PANEL_WIDE(10,12)
#define TIMER_ROW PANEL_WIDE(14,24)
#define TIMER_GO_Y PANEL_WIDE(96,120)
#define TIMER_GO_HIGH PANEL_WIDE(44,72)
/* The alarm stays audible with the sound turned right down. */
#define ALARM_LEAST_VOLUME 40
/* The fifth page: the card, and the history of the temperatures and the
 * power under it. See panel_history.h. The history is main.c's and
 * outlives a new screen; the objects are children of the screen and go
 * with a clean, and so does what was drawn. */
static panel_history_t *history;
static uint32_t history_answers,history_drawn;
static bool history_stale=true;
static lv_obj_t *gpu_load_value,*gpu_load_track,*gpu_load_bar,*vram_value,*vram_track,*vram_bar;
static lv_obj_t *gpu_clock_value,*gpu_clock_track,*gpu_clock_bar;
/* The fan of the card, in a column at the right of the history: zero
 * RPM, Auto and Cooling Boost, from the top down. The face of a button is
 * its icon or its word, which takes the colour. fan_lit has a bit for each
 * button that is lit, and -1 for nothing yet, so that only a change goes
 * to LVGL. */
enum{FAN_ZERO_RPM,FAN_AUTO,FAN_BOOST,FAN_BUTTONS};
static lv_obj_t *fan_buttons[FAN_BUTTONS],*fan_faces[FAN_BUTTONS];
static int fan_lit=-1;
static lv_obj_t *history_chart,*history_empty,*history_axis[4];
static lv_chart_series_t *history_series[PANEL_HISTORY_SERIES];
/* The colours of the three curves, and the legend that names them: the
 * processor in blue, the card in orange and its power in green, which read
 * apart from each other. Not in the accent, which can be the orange of the
 * card. Each theme has its own three: see panel_theme.h. */
#define CURVE_COLOURS {palette.curve_cpu,palette.curve_gpu,palette.curve_watts}
/* The card of the GPU: three columns at one pitch, each a name, a value
 * and a bar, and the three in the middle of the bar. Inside its border the
 * card is 458 wide, and the bars stand 16 from each side of that. The
 * value of the middle column is the longest, the 162 px of "23.9 / 24.0
 * GB" at 24 px, and has the most room. The rooms of the outer two, for
 * "100 %" and the 126 px of "4000 MHz", end 8 from the side. check_pages
 * measures all three. */
#define GPU_BAR_X 16
#define GPU_BAR_WIDTH 116
#define GPU_PITCH 155
#define GPU_ROOM_SIDE 132
#define GPU_ROOM_MIDDLE 168
_Static_assert(2*GPU_BAR_X+2*GPU_PITCH+GPU_BAR_WIDTH==460-2,"the bars 16 from each side of the card");
_Static_assert(GPU_BAR_X+GPU_BAR_WIDTH/2-GPU_ROOM_SIDE/2==8,"the outer rooms 8 from the side");
/* The card of the history, HISTORY_HIGH-2 high inside its border. On the left the
 * chart, with the degrees on the left of it and the watts on the right,
 * the time under it, and the legend under the time. The legend runs from
 * the left edge of the chart to its right edge, with one gap between a
 * name and the next dot. On the right a column of three squares for the
 * fan of the card, as large as the alarm clock has on the clock page,
 * from 10 under the top of the card to 10 over its foot. The foot of the
 * legend is the foot of the column. */
#define GPU_HIGH PANEL_WIDE(96,112)
#define HISTORY_HIGH PANEL_WIDE(194,284)
#define FAN_SIZE PANEL_WIDE(52,76)
#define FAN_GAP PANEL_WIDE(8,17)
#define FAN_X (460-10-FAN_SIZE)
#define FAN_Y 10
#define CHART_X 52
#define CHART_Y 14
#define CHART_WIDTH PANEL_WIDE(288,264)
#define LEGEND_Y (FAN_Y+3*FAN_SIZE+2*FAN_GAP-16)
#define CHART_HEIGHT (LEGEND_Y-32-CHART_Y)
_Static_assert(FAN_Y+3*FAN_SIZE+2*FAN_GAP+10==HISTORY_HIGH-2,"the column from 10 under the top to 10 over the foot");
_Static_assert(CHART_X+CHART_WIDTH+6+44+8<=FAN_X,"the watts left of the column");
_Static_assert(TXT_SATURDAY==TXT_SUNDAY+6,"the days of the week in a row, from Sunday as tm_wday counts");
_Static_assert(TXT_DECEMBER==TXT_JANUARY+11,"the months in a row");
static panel_action_cb_t send_action;
static panel_setting_cb_t save_setting;
static panel_sound_cb_t play_sound;
static panel_settings_t local;
static lv_obj_t *settings_screen, *sound_value, *sound_status;
/* The controllers in the head: two places, each an icon and a value, and
 * the whole of it one place to tap. */
#define PAD_HEAD 2
/* Where the two places stand in the head, from its left edge, and the room
 * of each value: "100 %" and the charge symbol, which check_pages
 * measures. */
#define PAD_HEAD_X 13
#define PAD_HEAD_STEP 118
#define PAD_VALUE_WIDTH 76
/* The cards of the page: four of them between the line under the title
 * and the bottom edge. */
#define PAD_CARD_TOP 78
/* The square screen holds the cards one under the other. The wide screen
 * holds two in a row and two rows down to 20 over its bottom edge, with
 * the gap between cards each way: a large tile for each controller. */
#define PAD_CARD_HEIGHT PANEL_WIDE(86,245)
#define PAD_CARD_STEP PANEL_WIDE(96,PAD_CARD_HEIGHT+CARD_GAP)
#define PAD_COLUMNS PANEL_WIDE(1,2)
#define PAD_BAR_LEFT PANEL_WIDE(56,20)
#define PAD_NAME_WIDTH PANEL_WIDE(250,364)
#define PAD_NAME_FONT PANEL_WIDE(&panel_font_18,&panel_font_20)
#define PAD_BAR_WIDTH PANEL_WIDE(368,398)
#define PAD_BAR_HIGH PANEL_WIDE(10,12)
#define PAD_BAR_Y PANEL_WIDE(54,PAD_CARD_HEIGHT-2-20-PAD_BAR_HIGH)
/* The digits of the level in the middle between the name and the bar, and
 * the per cent sign on the same base line. */
#define PAD_DIGITS_Y 96
#define PAD_UNIT_GAP 8
static lv_obj_t *pad_area,*pad_icons[PAD_HEAD],*pad_values[PAD_HEAD];
/* The head: how far in it starts, which on the wide screen is the edge of
 * the cards under it, and the time in its middle on the wide screen. */
#define HEAD_X PANEL_WIDE(0,32)
#define HEAD_CLOCK_W 160
static lv_obj_t *head_clock;
/* The page of the panel itself: its firmware, an update when the PC offers
 * one, its network and its power. A column, so the card of the update
 * takes no room while there is none. */
enum { SELF_VERSION, SELF_UPTIME, SELF_MEMORY,
       SELF_WIFI, SELF_SIGNAL, SELF_IP, SELF_MAC, SELF_SERVER,
       SELF_CHARGE, SELF_SUPPLY, SELF_VBAT, SELF_PHASE, SELF_VBUS,
       SELF_VSYS, SELF_DIE, SELF_HELD,
       SELF_CHARGE_MA, SELF_CHARGE_MV, SELF_INPUT_MA,
       SELF_FPS, SELF_INTERVAL, SELF_DRAW, SELF_WAIT, SELF_LEAD, SELF_PERIODS,
       SELF_PRESSES, SELF_LOST, SELF_SHORTEST, SELF_LATE, SELF_WEAKEST, SELF_ERRORS,
       SELF_THRESHOLDS, SELF_ROWS };
/* The phases of the charge in a row, as the power chip counts them: see
 * panel_power_detail_t. */
_Static_assert(TXT_PHASE_IDLE==TXT_PHASE_TRICKLE+5,"the six phases of the charge in a row");
static lv_obj_t *self_screen,*self_values[SELF_ROWS];
static lv_obj_t *update_card,*update_offered,*update_note,*update_button;
/* The screen over everything while an update writes, which nothing closes:
 * the panel restarts at its end, or the page says why it did not. */
static lv_obj_t *update_layer,*update_title,*update_bar,*update_percent,*update_hint;
/* The order of the pages of the band: the page at each place, the pages
 * that are hidden, and the pages themselves, which stand at their place in
 * the band. See panel_pages.h. */
static uint8_t page_order[PANEL_PAGES];
static uint32_t page_hidden;
static lv_obj_t *band_pages[PANEL_PAGES];
/* The screen that puts them in order: a row for each place, with the name
 * of the page there, a button that hides or shows it, and a button up and
 * one down. */
static lv_obj_t *arrange_screen,*arrange_names[PANEL_PAGES],*arrange_starts[PANEL_PAGES];
static lv_obj_t *arrange_eyes[PANEL_PAGES],*arrange_up[PANEL_PAGES],*arrange_down[PANEL_PAGES];
static const panel_text_id_t page_names[PANEL_PAGES]={TXT_PAGE_CONTROLS,TXT_PAGE_SESSION,
    TXT_PLAYING,TXT_PAGE_CLOCK,TXT_PAGE_CARD,TXT_PAGE_LED,TXT_PAGE_CPU};
static void arrange_forget(void);
/* The layer of the colour and the brightness of the LED bar. See look_open. */
static lv_obj_t *look_layer;
/* The menu that chooses the sensor of a tile, and which tile it is for. */
static lv_obj_t *sensor_layer;
/* The menu that chooses the profile of the mirror. See profile_open. */
static lv_obj_t *profile_layer;
static bool sensor_gpu;
/* The key of each row of the open menu, kept when it opens: a new state
 * while it is open can bring the list in another order. */
static uint32_t sensor_keys[PANEL_SENSORS+1];
/* The left of the head, the PC and its connection, which opens the page of
 * the PC. */
static lv_obj_t *pc_area;
/* The page of the PC: three cards, the system, the hardware and the
 * network, with a row for each thing in them. */
enum { PC_NAME, PC_OS, PC_BUILD, PC_CHANNEL, PC_KERNEL, PC_UPTIME,
       PC_CPU, PC_LOAD, PC_GPU, PC_MEMORY, PC_FAN, PC_GPU_FAN,
       PC_IP, PC_LINK, PC_MAC, PC_ANSWER, PC_ROWS };
#define PC_GROUPS 3
static const struct { uint8_t group; panel_text_id_t name; } pc_rows[PC_ROWS]={
    {0,TXT_PC_NAME},{0,TXT_PC_OS},{0,TXT_PC_BUILD},{0,TXT_PC_CHANNEL},
    {0,TXT_PC_KERNEL},{0,TXT_PC_UPTIME},
    {1,TXT_PC_CPU},{1,TXT_PC_LOAD},{1,TXT_PC_GPU},{1,TXT_PC_MEMORY},
    {1,TXT_PC_FAN},{1,TXT_PC_GPU_FAN},
    {2,TXT_PC_IP},{2,TXT_PC_LINK},{2,TXT_PC_MAC},{2,TXT_PC_ANSWER}};
static const panel_text_id_t pc_titles[PC_GROUPS]={TXT_PC_SYSTEM,TXT_PC_HARDWARE,TXT_PC_NETWORK};
static lv_obj_t *pc_screen,*pc_none,*pc_cards[PC_GROUPS],*pc_values[PC_ROWS];
#ifdef PANEL_BOARD_P4
/* The wide screen has the room for one more card under the system: how
 * busy the processor and the card are, and how full the memory of each
 * is, with a bar for each. */
enum { USE_CPU, USE_GPU, USE_MEMORY, USE_VRAM, USE_ROWS };
static const panel_text_id_t use_names[USE_ROWS]={TXT_PC_LOAD,TXT_GPU_LOAD,TXT_PC_MEMORY,TXT_GPU_VRAM};
static lv_obj_t *use_card,*use_values[USE_ROWS],*use_bars[USE_ROWS];
#define USE_ROW_STEP 44
#define USE_BAR_Y 24
#define USE_BAR_WIDTH 404
#endif
/* The cards of the page of the PC: the title of a card, a row for each
 * thing 30 apart, and the room at the end of a card and between two. A row
 * is one line at 14 px, its name on the left and its value on the right:
 * "Radeon RX 9070/9070 XT/9070 GRE" fits the value at that size, and a
 * longer one ends in dots.
 *
 * The memory is its row of text and nothing more. A bar under it said the
 * same thing again, and its owner had it taken out. */
/* The menu of the sensors: the title, a row of 44 for each choice 50
 * apart, and the end of the box. Seven rows at the most, the choice of the
 * service and six sensors, fit the screen. */
#define SENSOR_TITLE_ROOM 62
#define SENSOR_ROW_STEP 50
#define SENSOR_BOX_END 14
/* The card of the update: its row, two lines for what it has to say, and
 * the button at its end. */
#define UPDATE_CARD_HEIGHT 172
#define PC_CARD_TOP 78
#define PC_TITLE_ROOM 40
#define PC_ROW_STEP 30
#define PC_CARD_END 10
#define PC_CARD_GAP 14
#define PC_NAME_WIDTH 140
#define PC_VALUE_X 150
#define PC_VALUE_WIDTH 272
static void say_size(char *out,size_t room,uint64_t bytes);
static int32_t text_width(const char *text,const lv_font_t *font);
/* The page of the controllers, one card for each of four. */
static lv_obj_t *pads_screen,*pads_none;
static lv_obj_t *pad_cards[PANEL_PADS],*pad_names[PANEL_PADS],*pad_levels[PANEL_PADS];
static lv_obj_t *pad_tracks[PANEL_PADS],*pad_bars[PANEL_PADS],*pad_unknown[PANEL_PADS];
#ifdef PANEL_BOARD_P4
/* The wide screen gives the level in large digits, and the per cent sign
 * and the mark of the charge beside them in a smaller font. */
static lv_obj_t *pad_units[PANEL_PADS];
#endif
static void feedback(void){if(local.touch_tones && play_sound)play_sound(local.sound_volume);}
static panel_action_t pending;
static panel_state_t last_state;
static bool last_state_valid;

/* The room for a text with a character that is not whole. See
 * panel_text_whole: a name of the PC can end in the middle of a character,
 * and a label with an ellipsis then reads past the end of its text. */
#define WHOLE_ROOM 128
static lv_obj_t *text_at(lv_obj_t *parent,const char *text,int x,int y,int width,const lv_font_t *font,uint32_t color)
{
    char whole[WHOLE_ROOM];
    lv_obj_t *label=lv_label_create(parent);
    lv_obj_set_pos(label,x,y);lv_obj_set_width(label,width);
    lv_label_set_long_mode(label,LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(label,font,0);lv_obj_set_style_text_color(label,lv_color_hex(color),0);
    lv_label_set_text(label,panel_text_whole(text,whole,sizeof whole));return label;
}
static void center_text(lv_obj_t *label){lv_obj_set_style_text_align(label,LV_TEXT_ALIGN_CENTER,0);}
/* Writes that change nothing draw nothing.
 *
 * LVGL draws a label again at each lv_label_set_text, and an object at
 * each new local style and at each removal of LV_OBJ_FLAG_HIDDEN, with the
 * same value as well. panel_ui_update writes the whole screen at each new
 * state. With no PC the state is new every 5 s too: the readings of the
 * power chip and the uptime of the panel. Measured on this screen with no
 * PC, each of those updates drew 14 areas again, 14 % of the screen, and
 * none of them had changed. The update writes through these, and they
 * write a change only. The timer and the clock use set_text as well: they
 * are asked five times a second. */
static void set_text(lv_obj_t *label,const char *text)
{
    char whole[WHOLE_ROOM];
    text=panel_text_whole(text,whole,sizeof whole);
    if(label&&strcmp(lv_label_get_text(label),text)!=0)lv_label_set_text(label,text);
}
static void set_textf(lv_obj_t *label,const char *format,...)
{
    char text[128];
    va_list args;
    va_start(args,format);vsnprintf(text,sizeof text,format,args);va_end(args);
    set_text(label,text);
}
static void set_bg(lv_obj_t *o,uint32_t rgb)
{
    lv_color_t colour=lv_color_hex(rgb);
    if(o&&!lv_color_eq(lv_obj_get_style_bg_color(o,0),colour))lv_obj_set_style_bg_color(o,colour,0);
}
static void set_text_colour(lv_obj_t *o,uint32_t rgb)
{
    lv_color_t colour=lv_color_hex(rgb);
    if(o&&!lv_color_eq(lv_obj_get_style_text_color(o,0),colour))lv_obj_set_style_text_color(o,colour,0);
}
static void set_shown(lv_obj_t *o,bool shown)
{
    if(!o||lv_obj_has_flag(o,LV_OBJ_FLAG_HIDDEN)!=shown)return;
    if(shown)lv_obj_remove_flag(o,LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(o,LV_OBJ_FLAG_HIDDEN);
}
#ifdef PANEL_BOARD_P4
/* A reading on the wide screen: the number large, and its unit smaller
 * and muted beside it on the same base line. The two are a row as wide as
 * their words, at "align" in a room of "w". The number is the label that
 * reading_at returns, and set_reading writes both. */
#define UNIT_GAP 4
static lv_obj_t *reading_at(lv_obj_t *parent,int x,int y,int w,const lv_font_t *font,uint32_t colour,
                            const lv_font_t *unit_font,lv_flex_align_t align)
{
    lv_obj_t *row=lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_set_pos(row,x,y);
    lv_obj_set_size(row,w,lv_font_get_line_height(font));
    lv_obj_remove_flag(row,LV_OBJ_FLAG_CLICKABLE);lv_obj_remove_flag(row,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(row,LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row,align,LV_FLEX_ALIGN_END,LV_FLEX_ALIGN_END);
    lv_obj_set_style_pad_column(row,UNIT_GAP,0);
    lv_obj_t *number=text_at(row,"--",0,0,w,font,colour);
    lv_obj_set_width(number,LV_SIZE_CONTENT);
    lv_obj_t *unit=text_at(row,"",0,0,w,unit_font,MUTED);
    lv_obj_set_width(unit,LV_SIZE_CONTENT);
    /* Flex sets the feet of the two boxes level, so the room under the
     * base line of the unit grows to that of the number. */
    lv_obj_set_style_pad_bottom(unit,font->base_line-unit_font->base_line,0);
    lv_obj_add_flag(unit,LV_OBJ_FLAG_HIDDEN);
    return number;
}
#endif
/* A value and its unit after the last space, as "49 °C" or "9.8 / 16.0
 * GB". The wide screen writes the unit into the label beside the number:
 * see reading_at. A text with no unit hides that label. */
/* The pages over the band slide in from the right when they open, and out
 * to the right again when they close.
 *
 * Asked for: an animation for the pages of the settings, the controllers,
 * the PC and the panel. The slide moves the page and changes no pixel of
 * it. A frame draws the page where it stands and the strip of the band
 * that it left, and no place twice: see slide_step.
 *
 * For the rest of the screen a page opens and closes at once: its pointer
 * is set when it opens and forgotten when it closes. Only the picture
 * slides. main.c switches the slides on. The checks of the screen leave
 * them off and get each page at once where it ends, and check_navigation
 * switches them on to check the slides. */
/* In a little slower than out: the eye follows what comes, and lets go of
 * what goes. */
#define SLIDE_IN_MS 250
#define SLIDE_OUT_MS 220
static bool slides;
void panel_ui_slides(bool on){slides=on;}
#ifdef PANEL_BOARD_P4
/* A bar and the number of a reading glide to a new value in GLIDE_MS on
 * the wide screen while the slides are on. The first value of an object,
 * and an object off the screen, take the value at once. The track of a bar
 * or the row of a reading tells if it is on the screen, because LVGL sees
 * no bar of no width. */
#define GLIDE_MS 300
static bool may_glide(lv_obj_t *o)
{
    bool known=lv_obj_has_flag(o,LV_OBJ_FLAG_USER_1);
    lv_obj_add_flag(o,LV_OBJ_FLAG_USER_1);
    return slides&&known&&lv_obj_is_visible(lv_obj_get_parent(o));
}
static void glide(lv_obj_t *o,lv_anim_exec_xcb_t step,int32_t from,int32_t to)
{
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a,o);
    lv_anim_set_exec_cb(&a,step);
    lv_anim_set_values(&a,from,to);
    lv_anim_set_duration(&a,GLIDE_MS);
    lv_anim_set_path_cb(&a,lv_anim_path_ease_out);
    lv_anim_start(&a);
}
static void glide_width(void *bar,int32_t width){lv_obj_set_width(bar,width);}
/* The value of a text that is one number, in steps of its last place, and
 * the count of its places after the point. */
static bool number_in(const char *text,int32_t *value,int *places)
{
    const char *at=text;
    bool minus=*at=='-';
    if(minus)at++;
    if(*at<'0'||*at>'9')return false;
    int32_t got=0;
    int after=0;
    bool point=false;
    for(;*at;at++){
        if(*at>='0'&&*at<='9'){
            if(got>100000000)return false;
            got=got*10+(*at-'0');
            if(point)after++;
        }else if(*at=='.'&&!point&&at[1]>='0'&&at[1]<='9')point=true;
        else return false;
    }
    *value=minus?-got:got;
    *places=after;
    return true;
}
static void say_number(char *out,size_t room,int32_t value,int places)
{
    if(!places){snprintf(out,room,"%ld",(long)value);return;}
    long whole=labs((long)value);
    snprintf(out,room,"%s%ld.%ld",value<0?"-":"",whole/10,whole%10);
}
static void count_whole(void *number,int32_t value)
{
    char text[24];
    say_number(text,sizeof text,value,0);
    set_text(number,text);
}
static void count_tenths(void *number,int32_t value)
{
    char text[24];
    say_number(text,sizeof text,value,1);
    set_text(number,text);
}
#endif
/* A bar at a new width. */
static void bar_to(lv_obj_t *bar,int32_t width)
{
#ifdef PANEL_BOARD_P4
    lv_anim_t *going=lv_anim_get(bar,glide_width);
    if(going&&going->end_value==width)return;
    lv_anim_delete(bar,glide_width);
    int32_t was=lv_obj_get_style_width(bar,0);
    if(may_glide(bar)&&was!=width){glide(bar,glide_width,was,width);return;}
#endif
    lv_obj_set_width(bar,width);
}
#ifdef PANEL_BOARD_P4
/* The number of a reading at a new text. A number counts to a new number
 * with the same count of places, one or none. Each other text comes at
 * once. */
static void count_to(lv_obj_t *number,const char *text)
{
    static const lv_anim_exec_xcb_t steps[]={count_whole,count_tenths};
    int32_t to=0,from=0;
    int places=0,were=0;
    char again[24];
    bool counts=number_in(text,&to,&places)&&places<=1&&
                number_in(lv_label_get_text(number),&from,&were)&&were==places;
    if(counts){
        say_number(again,sizeof again,to,places);
        counts=strcmp(again,text)==0;
    }
    lv_anim_t *going=lv_anim_get(number,steps[places<=1?places:0]);
    if(counts&&going&&going->end_value==to)return;
    lv_anim_delete(number,count_whole);
    lv_anim_delete(number,count_tenths);
    if(may_glide(number)&&counts&&from!=to){glide(number,steps[places],from,to);return;}
    set_text(number,text);
}
#endif
static void set_reading(lv_obj_t *number,const char *text)
{
#ifdef PANEL_BOARD_P4
    lv_obj_t *unit=lv_obj_get_child(lv_obj_get_parent(number),1);
    const char *space=strrchr(text,' ');
    if(space&&space[1]&&(space[1]<'0'||space[1]>'9')){
        char part[48];
        snprintf(part,sizeof part,"%.*s",(int)(space-text),text);
        count_to(number,part);
        set_text(unit,space+1);
        set_shown(unit,true);
    }else{
        count_to(number,text);
        set_shown(unit,false);
    }
#else
    set_text(number,text);
#endif
}
static void set_readingf(lv_obj_t *number,const char *format,...)
{
    char text[64];
    va_list args;
    va_start(args,format);vsnprintf(text,sizeof text,format,args);va_end(args);
    set_reading(number,text);
}
/* One step of a slide.
 *
 * lv_obj_set_x marks the place that the page leaves and the place that it
 * reaches, and LVGL joins the two into one area. On the way out that area
 * is wider than the page, and a frame then draws the band and the whole
 * page over it. This marks the two apart: the page where it stands, which
 * LVGL draws alone, and the strip of the band that the page left. */
static void slide_step(void *var,int32_t x)
{
    lv_obj_t *page=var;
    lv_display_t *display=lv_obj_get_display(page);
    /* Anything else that waits for its layout gets it first, and marks what
     * it changes as it always does. */
    lv_obj_update_layout(page);
    lv_area_t was,now;
    lv_obj_get_coords(page,&was);
    lv_display_enable_invalidation(display,false);
    lv_obj_set_x(page,x);
    lv_obj_update_layout(page);
    lv_display_enable_invalidation(display,true);
    lv_obj_get_coords(page,&now);
    if(now.x1==was.x1)return;
    lv_obj_invalidate(page);
    if(now.x1>was.x1){
        lv_area_t left={was.x1,was.y1,now.x1-1,was.y2};
        lv_obj_invalidate_area(lv_obj_get_parent(page),&left);
    }
}
static void slide(lv_obj_t *page,int32_t from,int32_t to,uint32_t ms,lv_anim_path_cb_t path,
                  bool then_delete)
{
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a,page);
    lv_anim_set_exec_cb(&a,slide_step);
    lv_anim_set_values(&a,from,to);
    lv_anim_set_duration(&a,ms);
    lv_anim_set_path_cb(&a,path);
    if(then_delete)lv_anim_set_completed_cb(&a,lv_obj_delete_anim_completed_cb);
    lv_anim_start(&a);
}
/* A new page waits off the screen and hidden while it is built. LVGL
 * gives a new object its size where its parent starts, and only then
 * moves it: a page that shows, at that moment, marks the whole screen,
 * and the first frame of its slide draws the band again under it. */
static void slide_ready(lv_obj_t *page)
{
    if(!slides||!page)return;
    lv_obj_add_flag(page,LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_x(page,PANEL_SCREEN_W);
}
/* At the end of the build. An animation counts its time from its start,
 * and a slide that starts before the build loses the time of the build
 * and opens the page nearly at once. */
static void slide_in(lv_obj_t *page)
{
    if(!slides||!page)return;
    lv_obj_update_layout(page);
    lv_obj_remove_flag(page,LV_OBJ_FLAG_HIDDEN);
    slide(page,PANEL_SCREEN_W,0,SLIDE_IN_MS,lv_anim_path_ease_out,false);
}
/* A page on its way out takes no press and answers none: everything on it
 * is forgotten already, and a handler on it would act on nothing.
 *
 * A press that began before the page went does not end with it. A slider
 * under a finger says its value at each move and at the release, to a
 * handler that writes into a label the page forgot. So each handler goes
 * as well. They are all handlers of presses: this file adds no other. From
 * the last one down, because LVGL keeps a handler that runs now in its
 * list until that event is over. */
static void inert(lv_obj_t *o)
{
    lv_obj_remove_flag(o,LV_OBJ_FLAG_CLICKABLE);
    for(uint32_t i=lv_obj_get_event_count(o);i>0;i--)lv_obj_remove_event(o,i-1);
    for(uint32_t i=0;i<lv_obj_get_child_count(o);i++)inert(lv_obj_get_child(o,i));
}
/* The page goes, and deletes itself at the end of its slide. A page that
 * still slides in turns round where it is. */
static void slide_out(lv_obj_t *page)
{
    if(!page)return;
    if(!slides){lv_obj_delete(page);return;}
    inert(page);
    lv_anim_delete(page,NULL);
    slide(page,lv_obj_get_style_x(page,LV_PART_MAIN),PANEL_SCREEN_W,SLIDE_OUT_MS,lv_anim_path_ease_in_out,true);
}
/* The corners of a card and of a button. The wide screen has rounder
 * ones: its cards are larger, and the same corner looks sharper there. */
#define CARD_RADIUS PANEL_WIDE(6,10)
#define BUTTON_RADIUS PANEL_WIDE(5,8)
/* The wide screen is flat: a card and a button stand off by their face
 * alone, and their border is clear. The border keeps its width, so that
 * what is in a card stands where it stands on the square screen. */
#define EDGE_OPA PANEL_WIDE(LV_OPA_COVER,LV_OPA_TRANSP)
static lv_obj_t *panel(lv_obj_t *parent,int x,int y,int w,int h,uint32_t color,bool border)
{
    lv_obj_t *o=lv_obj_create(parent);lv_obj_remove_style_all(o);
    lv_obj_set_pos(o,x,y);lv_obj_set_size(o,w,h);
    lv_obj_set_style_bg_color(o,lv_color_hex(color),0);lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);
    lv_obj_remove_flag(o,LV_OBJ_FLAG_SCROLLABLE);
    if(border){
        lv_obj_set_style_border_width(o,1,0);lv_obj_set_style_border_color(o,lv_color_hex(EDGE),0);
        lv_obj_set_style_border_opa(o,EDGE_OPA,0);lv_obj_set_style_radius(o,CARD_RADIUS,0);
    }
    return o;
}
#ifdef PANEL_BOARD_P4
/* A pill of the head: round, in the face of a button, as wide as what is
 * in it, with its parts in a row on its middle line. See PILL_HIGH. */
static lv_obj_t *pill_in(lv_obj_t *parent)
{
    lv_obj_t *pill=panel(parent,0,0,PILL_SIDE,PILL_HIGH,BUTTON,false);
    lv_obj_set_width(pill,LV_SIZE_CONTENT);
    lv_obj_set_style_radius(pill,LV_RADIUS_CIRCLE,0);
    lv_obj_set_style_pad_hor(pill,PILL_SIDE,0);
    lv_obj_set_flex_flow(pill,LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(pill,LV_FLEX_ALIGN_START,LV_FLEX_ALIGN_CENTER,LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(pill,PILL_GAP,0);
    lv_obj_remove_flag(pill,LV_OBJ_FLAG_CLICKABLE);
    return pill;
}
#endif
/* A page over the start screen: the settings, the order, the controllers,
 * the PC and the panel. Each is made for a column of 480. The wide screen
 * puts the column in its middle, or two columns side by side, a card and
 * one gap between cards apart: give SIDE_STEP for two. The cards of the
 * second column stand SIDE_STEP to the right of those of the first. */
#define SIDE_STEP PANEL_WIDE(0,440+CARD_GAP)
static lv_obj_t *page_screen(int step)
{
    lv_obj_t *o=panel(lv_screen_active(),0,0,PANEL_SCREEN_W,PANEL_SCREEN_H,BG,false);
#ifdef PANEL_BOARD_P4
    lv_obj_set_style_pad_hor(o,(PANEL_SCREEN_W-PANEL_COLUMN-step)/2,0);
#else
    (void)step;
#endif
    return o;
}
/* A layer over everything: a question, a choice, the alarm, the setup.
 * Each is made for the square of 480, which stands in the middle of a
 * larger screen. */
static lv_obj_t *square_layer(void)
{
    lv_obj_t *o=panel(lv_screen_active(),0,0,PANEL_SCREEN_W,PANEL_SCREEN_H,BG,false);
#ifdef PANEL_BOARD_P4
    lv_obj_set_style_pad_hor(o,PANEL_COLUMN_X,0);
    lv_obj_set_style_pad_ver(o,PANEL_COLUMN_Y,0);
#endif
    return o;
}
static void line(lv_obj_t *parent,int x,int y,int w,int h){lv_obj_t *o=panel(parent,x,y,w,h,EDGE,false);lv_obj_remove_flag(o,LV_OBJ_FLAG_CLICKABLE);}
/* The line under the head of a page, from one edge of the screen to the
 * other. */
static void head_line(lv_obj_t *screen){line(screen,-lv_obj_get_style_pad_left(screen,0),62,PANEL_SCREEN_W,1);}
static lv_obj_t *icon(lv_obj_t *parent,const lv_image_dsc_t *source,int x,int y,uint32_t color)
{
    lv_obj_t *o=lv_image_create(parent);lv_image_set_src(o,source);lv_obj_set_pos(o,x,y);
    lv_obj_set_style_image_recolor(o,lv_color_hex(color),0);lv_obj_set_style_image_recolor_opa(o,LV_OPA_COVER,0);return o;
}
/* The name of a card, and its sign at sign_x, sign_y before it when it
 * has one. The square screen draws each name in the font that it gives
 * and each sign muted. The wide screen draws each name at one size and
 * each sign in the accent colour, so that its cards are of a piece. */
static lv_obj_t *card_name(lv_obj_t *card,const lv_image_dsc_t *sign,int sign_x,int sign_y,
                           panel_text_id_t name,int x,int y,int w,const lv_font_t *font)
{
    (void)font;
    if(sign)icon(card,sign,sign_x,sign_y,PANEL_WIDE(MUTED,ACCENT_TEXT));
    return text_at(card,panel_text(name),x,y,w,PANEL_WIDE(font,&panel_font_16),MUTED);
}
/* The sign of a card or a page over the words that say it has nothing to
 * show, on the wide screen: twice its size, muted, and in the middle above
 * the words. "w" is the width of the words. The sign is a child of the
 * words, so it is shown and hidden with them. The square screen has the
 * words only. */
#define EMPTY_GAP 12
#ifdef PANEL_BOARD_P4
/* LVGL draws a child out of its parent only as far as the parent draws
 * past its own edge, so the words reach up to the top of their sign. */
#define EMPTY_REACH (EMPTY_GAP+2*24)
static void empty_reach(lv_event_t *e){lv_event_set_ext_draw_size(e,EMPTY_REACH);}
#endif
static void empty_sign(lv_obj_t *words,const lv_image_dsc_t *sign,int w)
{
#ifdef PANEL_BOARD_P4
    int32_t size=(int32_t)sign->header.h;
    lv_obj_t *o=icon(words,sign,(w-(int32_t)sign->header.w)/2,-EMPTY_GAP-size-size/2,MUTED);
    lv_image_set_scale(o,2*LV_SCALE_NONE);
    lv_obj_add_flag(words,LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_add_event_cb(words,empty_reach,LV_EVENT_REFR_EXT_DRAW_SIZE,NULL);
    lv_obj_refresh_ext_draw_size(words);
#else
    (void)words;(void)sign;(void)w;
#endif
}
/* The knob of a switch that the panel draws itself, "size" across. */
static lv_obj_t *knob_in(lv_obj_t *track,int x,int y,int size)
{
    lv_obj_t *o=panel(track,x,y,size,size,KNOB,false);
    lv_obj_set_style_radius(o,LV_RADIUS_CIRCLE,0);
    lv_obj_set_style_border_width(o,KNOB_RIM,0);lv_obj_set_style_border_color(o,lv_color_hex(KNOB_EDGE),0);
    lv_obj_remove_flag(o,LV_OBJ_FLAG_CLICKABLE);
    return o;
}
/* The room past its edge where a button still takes a press.
 *
 * A press needs 48 px each way, about 7 mm on this screen, to land without
 * aim. Most buttons here are 44 px high, and 2 px on each side takes them
 * to 48. Two buttons stand 4 px apart or more, so the rooms of two meet and
 * do not overlap. tests/test_panel_display.py and check_touch hold this. */
#define BUTTON_REACH 2
static lv_obj_t *button(lv_obj_t *parent,const char *caption,int x,int y,int w,int h,lv_event_cb_t cb,intptr_t data)
{
    lv_obj_t *b=lv_button_create(parent);lv_obj_set_pos(b,x,y);lv_obj_set_size(b,w,h);
    lv_obj_set_style_bg_color(b,lv_color_hex(BUTTON),0);
    lv_obj_set_style_text_color(b,lv_color_hex(TEXT),0);lv_obj_set_style_text_font(b,&panel_font_16,0);
    lv_obj_set_style_radius(b,BUTTON_RADIUS,0);lv_obj_set_style_border_width(b,1,0);lv_obj_set_style_border_color(b,lv_color_hex(EDGE),0);
    lv_obj_set_style_border_opa(b,EDGE_OPA,0);
    lv_obj_set_style_shadow_width(b,0,0);lv_obj_set_style_pad_all(b,0,0);
    lv_obj_set_style_opa(b,LV_OPA_40,LV_STATE_DISABLED);
#ifdef PANEL_BOARD_P4
    /* A greyed button keeps its own face and words and fades with them.
     * The theme of LVGL mixes a greyed one half with grey, which is a light
     * block on a dark card. */
    lv_obj_set_style_recolor_opa(b,LV_OPA_TRANSP,LV_STATE_DISABLED);
#endif
    if(caption[0]){lv_obj_t *l=lv_label_create(b);lv_label_set_text(l,caption);lv_obj_center(l);}
    lv_obj_set_ext_click_area(b,BUTTON_REACH);
    lv_obj_add_event_cb(b,cb,LV_EVENT_CLICKED,(void *)data);return b;
}
static void confirmation(lv_event_t *e)
{
    bool yes=(intptr_t)lv_event_get_user_data(e)!=0;
    feedback();
    lv_obj_delete(overlay);overlay=NULL;if(yes&&send_action)send_action(pending);
}
void panel_ui_confirm(panel_action_t action)
{
    if (overlay) return;
    pending=action;
    overlay=square_layer();lv_obj_set_style_bg_opa(overlay,LV_OPA_90,0);
    const char *caption=action==PANEL_SUSPEND?panel_text(TXT_CONFIRM_SUSPEND):action==PANEL_REBOOT?panel_text(TXT_CONFIRM_REBOOT):action==PANEL_POWEROFF?panel_text(TXT_CONFIRM_OFF):(action==PANEL_DESKTOP_MODE||action==PANEL_GAME_MODE)?panel_text(TXT_CONFIRM_MODE):action==PANEL_UPDATE?panel_text(TXT_CONFIRM_UPDATE):panel_text(TXT_CONFIRM_SETUP);
    lv_obj_t *box=panel(overlay,20,132,440,216,CARD,true);
    text_at(box,caption,20,26,400,&panel_font_20,TEXT);
    /* A second line only where there is something to say. Switching the
     * session says it in the question, and a sentence under it that
     * repeats the obvious is a sentence somebody reads once and then
     * reads past. */
    const char *what=action==PANEL_SETUP?panel_text(TXT_SETUP_WHAT)
        :action==PANEL_UPDATE?panel_text(TXT_UPDATE_WHAT)
        :(action==PANEL_DESKTOP_MODE||action==PANEL_GAME_MODE)?""
        :panel_text(TXT_CONFIRM_HERE);
    if(what[0])text_at(box,what,20,66,400,&panel_font_16,MUTED);
    button(box,panel_text(TXT_CANCEL),20,126,192,62,confirmation,0);
    lv_obj_t *yes=button(box,panel_text(TXT_CONFIRM),228,126,192,62,confirmation,1);lv_obj_set_style_bg_color(yes,lv_color_hex(ACCENT),0);
    lv_obj_set_style_text_color(yes,lv_color_hex(ON_ACCENT),0);
}
static void clicked(lv_event_t *e)
{
    feedback();
    panel_action_t action=(panel_action_t)(intptr_t)lv_event_get_user_data(e);
    /* The four that interrupt what somebody is doing ask first. Waking a
     * machine that is off interrupts nothing, so it is one press. */
    if(action>=PANEL_SUSPEND&&action<=PANEL_SETUP)panel_ui_confirm(action);
    else if(send_action)send_action(action);
}
/* What the slider for the sleep timeout stops at, in minutes.
 *
 * Stops and not every number between. A minute either way means nothing
 * at a quarter of an hour, and a slider that lands on 23 minutes reads
 * like a mistake. Nought is the first, because "never" belongs at the end
 * a slider starts from.
 *
 * The count of minutes is what is stored, not the place in this list. A
 * later firmware that offers other stops still reads what somebody picked
 * with this one. */
static const uint8_t sleep_choices[]={0,1,2,5,10,15,30,45,60};
#define SLEEP_CHOICES (int)(sizeof sleep_choices/sizeof *sleep_choices)

/* The nearest stop to a count of minutes.
 *
 * Nearest and not equal: the stored number comes from another firmware or
 * from a hand at nvs, and a value between two stops has to land on one of
 * them rather than on the first. */
static int sleep_index(int minutes)
{
    int best=0,gap=-1;
    for(int i=0;i<SLEEP_CHOICES;i++){
        int away=minutes>sleep_choices[i]?minutes-sleep_choices[i]
                                         :sleep_choices[i]-minutes;
        if(gap<0||away<gap){gap=away;best=i;}
    }
    return best;
}
static void sleep_words(char *out,size_t room,int minutes)
{
    if(minutes<=0)snprintf(out,room,"%s",panel_text(TXT_SLEEP_NEVER));
    else snprintf(out,room,"%d %s",minutes,panel_text(TXT_MINUTES));
}
static void setting_slider(lv_event_t *e)
{
    panel_setting_t key=(panel_setting_t)(intptr_t)lv_event_get_user_data(e);
    int value=lv_slider_get_value(lv_event_get_target(e));
    if(key==PANEL_BRIGHTNESS){local.brightness=value;lv_label_set_text_fmt(brightness_label,"%d %%",value);}
    else if(key==PANEL_SLEEP_AFTER){
        /* The slider stands on a place in the list; everything below this
         * line counts minutes. */
        char said[24];
        value=sleep_choices[value<0?0:value>=SLEEP_CHOICES?SLEEP_CHOICES-1:value];
        local.sleep_after=value;
        sleep_words(said,sizeof said,value);
        lv_label_set_text(sleep_label,said);
    }
    else {local.sound_volume=value;lv_label_set_text_fmt(sound_value,"%d %%",value);}
    bool save=lv_event_get_code(e)==LV_EVENT_RELEASED;
    if(save_setting)save_setting(key,value,save);
    if(save && key==PANEL_SOUND_VOLUME)feedback();
}
/* A slider of the panel, 380 wide. cb gets each move and the release. */
static lv_obj_t *slider_with(lv_obj_t *parent,int x,int y,int minimum,int maximum,int value,
                             lv_event_cb_t cb,intptr_t data)
{
    lv_obj_t *slider=lv_slider_create(parent);lv_obj_set_pos(slider,x,y);lv_obj_set_size(slider,380,8);
    lv_slider_set_range(slider,minimum,maximum);lv_slider_set_value(slider,value,LV_ANIM_OFF);
    lv_obj_set_style_bg_color(slider,lv_color_hex(EDGE),LV_PART_MAIN);
    lv_obj_set_style_bg_color(slider,lv_color_hex(ACCENT),LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider,lv_color_hex(palette.slider_knob),LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider,7,LV_PART_KNOB);lv_obj_set_ext_click_area(slider,20);
    lv_obj_add_event_cb(slider,cb,LV_EVENT_VALUE_CHANGED,(void *)data);
    lv_obj_add_event_cb(slider,cb,LV_EVENT_RELEASED,(void *)data);
    return slider;
}
/* A switch of the settings, 58 by 30, in the colours of the two the panel
 * draws itself: the track in the colour of a line while it is off and in
 * the accent while it is on, and the knob of the theme. The theme of LVGL
 * had a light grey track and a white knob for it, which was no colour of
 * either theme. cb gets each change. */
static lv_obj_t *switch_at(lv_obj_t *parent,int x,int y,bool on,lv_event_cb_t cb)
{
    lv_obj_t *sw=lv_switch_create(parent);lv_obj_set_pos(sw,x,y);lv_obj_set_size(sw,58,30);
    lv_obj_set_style_bg_color(sw,lv_color_hex(EDGE),LV_PART_MAIN);
    lv_obj_set_style_bg_color(sw,lv_color_hex(ACCENT),LV_PART_INDICATOR|LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(sw,lv_color_hex(KNOB),LV_PART_KNOB);
    lv_obj_set_style_border_width(sw,KNOB_RIM,LV_PART_KNOB);
    lv_obj_set_style_border_color(sw,lv_color_hex(KNOB_EDGE),LV_PART_KNOB);
    /* 30 high, and 9 on each side is 48. */
    lv_obj_set_ext_click_area(sw,9);
    if(on)lv_obj_add_state(sw,LV_STATE_CHECKED);
    lv_obj_add_event_cb(sw,cb,LV_EVENT_VALUE_CHANGED,NULL);
    return sw;
}
static void slider_range(lv_obj_t *parent,int y,int minimum,int maximum,int value,panel_setting_t key)
{
    slider_with(parent,28,y,minimum,maximum,value,setting_slider,key);
}
/* The two that run from a lowest value to a hundred, which is what a per
 * cent is. */
static void slider_at(lv_obj_t *parent,int y,int minimum,int value,panel_setting_t key)
{
    slider_range(parent,y,minimum,100,value,key);
}
static void tones_changed(lv_event_t *e)
{
    local.touch_tones=lv_obj_has_state(lv_event_get_target(e),LV_STATE_CHECKED);
    if(save_setting)save_setting(PANEL_TOUCH_TONES,local.touch_tones,true);
    feedback();
}
static void test_sound(lv_event_t *e){(void)e;if(play_sound)play_sound(local.sound_volume);}
static void lift_changed(lv_event_t *e)
{
    local.lift_wake=lv_obj_has_state(lv_event_get_target(e),LV_STATE_CHECKED);
    if(save_setting)save_setting(PANEL_LIFT_WAKE,local.lift_wake,true);
    feedback();
}
/* Every pointer into the settings screen, dropped.
 *
 * One list and not four. The back button, the language button, the setup
 * screen and a rebuild all take the settings screen away, and each of
 * them kept its own list of labels to forget. The label of the sleep
 * timeout reached one of the four lists the day it was added and missed
 * the other three: a pointer to a deleted label in each, waiting for the
 * next thing to write to it.
 *
 * This only drops. A rebuild cleans the whole screen first and the
 * settings page goes with that clean, so deleting it again here would be
 * a second free of the same object. settings_forget below is for the
 * callers where the page is still there. */
static void settings_drop(void)
{
    settings_screen=NULL;
    brightness_label=NULL;sleep_label=NULL;sound_value=NULL;sound_status=NULL;
}
static void settings_forget(void)
{
    /* The order of the pages stands on the settings, and goes with them. */
    arrange_forget();
    slide_out(settings_screen);
    settings_drop();
}
/* The screen built again, for new words or new colours, with the person
 * where they were: on the settings, and as far down them as they had
 * scrolled. Nothing opens or closes for them, so no page slides. */
static void settings_again(void)
{
    int32_t scrolled=settings_screen?lv_obj_get_scroll_y(settings_screen):0;
    bool sliding=slides;
    slides=false;
    settings_forget();
    panel_ui_create(send_action,save_setting,play_sound,&local);
    panel_ui_settings_open();
    slides=sliding;
    lv_obj_update_layout(settings_screen);
    lv_obj_scroll_to_y(settings_screen,scrolled,LV_ANIM_OFF);
}
static void language_clicked(lv_event_t *e)
{
    (void)e;feedback();
    panel_language_t next=panel_text_language()==PANEL_ENGLISH?PANEL_GERMAN:PANEL_ENGLISH;
    panel_text_set(next);local.language=next;
    if(save_setting)save_setting(PANEL_LANGUAGE,(int)next,true);
    // Both screens are built one time, with the words of the language that
    // was current then. Every one of them is now wrong, so both are built
    // again.
    settings_again();
}
/* The colours of the screen, from the card of the appearance.
 *
 * Every object took its colours when it was built, so a new theme or a new
 * accent builds the screen again, the way a new language does. A tap on the
 * choice that is there already changes nothing and builds nothing. */
static void theme_clicked(lv_event_t *e)
{
    panel_theme_t theme=(panel_theme_t)(intptr_t)lv_event_get_user_data(e);
    feedback();
    if(theme==local.theme)return;
    local.theme=theme;
    if(save_setting)save_setting(PANEL_THEME,(int)theme,true);
    settings_again();
}
static void accent_clicked(lv_event_t *e)
{
    panel_accent_t accent=(panel_accent_t)(intptr_t)lv_event_get_user_data(e);
    feedback();
    if(accent==local.accent)return;
    local.accent=accent;
    if(save_setting)save_setting(PANEL_ACCENT,(int)accent,true);
    settings_again();
}
static void settings_close(lv_event_t *e)
{
    (void)e;feedback();settings_forget();
}
/* The screen that puts the pages in order, and hides the ones nobody uses.
 *
 * A row for each place, with the name of the page there and three buttons:
 * an eye, one up and one down. Up or down moves the page one place and the
 * page there to the place it left, saves the order, and moves the pages of
 * the band at once. The top row has no way up and the bottom row no way
 * down.
 *
 * The eye hides the page or shows it again, and saves that at once. A
 * hidden page has the eye with a stroke through it and its name in grey,
 * and it keeps its place in the order. The band holds only the pages that
 * are shown, and the first of them is the start page. The last page that
 * is shown cannot go: its eye does nothing.
 *
 * The names are in the 16 point font. Three buttons leave 212 points for a
 * name, and the longest, "Graphics card and history", takes 206 in it and
 * 232 in the 18 point font.
 *
 * Every row on the screen, with no scroll: the room under the title, 8 over
 * the bottom edge, shared by the pages, with a gap of ARRANGE_GAP between
 * two rows. Seven pages give rows of 52, and eight would give 44, the
 * height of the buttons. The name of the start page and the line under it
 * that says so stand in the middle of the row together. See arrange_name_y. */
#define ARRANGE_TOP 72
#define ARRANGE_GAP 6
#define ARRANGE_STEP ((480-8-ARRANGE_TOP+ARRANGE_GAP)/PANEL_PAGES)
#define ARRANGE_HEIGHT (ARRANGE_STEP-ARRANGE_GAP)
_Static_assert(ARRANGE_HEIGHT>=44,"a row of the order has no room for its buttons");
/* The name of the start page, with the line that says so 2 under it. */
static int32_t arrange_name_y(void)
{
    return (ARRANGE_HEIGHT-lv_font_get_line_height(&panel_font_16)-2
            -lv_font_get_line_height(&panel_font_12))/2;
}
static void arrange_drop(void)
{
    arrange_screen=NULL;
    for(int i=0;i<PANEL_PAGES;i++){
        arrange_names[i]=NULL;arrange_starts[i]=NULL;arrange_eyes[i]=NULL;
        arrange_up[i]=NULL;arrange_down[i]=NULL;
    }
}
static void arrange_forget(void)
{
    slide_out(arrange_screen);
    arrange_drop();
}
/* The band of the start screen. The square screen shows one page of 480
 * at a time. The wide screen shows two side by side, PAGE_STEP apart, so
 * that the cards of the two pages have the gap of the cards of one page.
 * Its pages are higher, and the cards fill the room down to the sensors.
 * The band is as wide as the two pages, so no third page shows at its
 * edge. */
#ifdef PANEL_BOARD_P4
#define PAGE_STEP 472
#define BAND_W (PAGE_STEP+480)
#define BAND_Y 69
#else
#define PAGE_STEP 480
#define BAND_W 480
#define BAND_Y 70
#endif
#define BAND_X ((PANEL_SCREEN_W-BAND_W)/2)
#define PAGE_H PANEL_WIDE(300,408)
#ifdef PANEL_BOARD_P4
/* The marks of the pages in the middle of the bottom row of the wide
 * screen: one for each page that is shown, and a longer one in the accent
 * colour for each of the two pages on the screen. The square screen has
 * none: see the build of the band. */
#define DOT_SIZE 8
#define DOT_LONG 22
#define DOT_GAP 8
#define DOTS_W (PANEL_PAGES*(DOT_LONG+DOT_GAP))
static lv_obj_t *page_dots,*page_dot[PANEL_PAGES];
/* The count of the pages and the first one on the screen, as the marks
 * show them, or -1. */
static int dots_shown=-1;
static void dots_show(void)
{
    if(!page_dots)return;
    int count=0;
    for(int i=0;i<PANEL_PAGES;i++)if(panel_pages_band_place(page_order,page_hidden,i)>=0)count++;
    int first=band?(lv_obj_get_scroll_x(band)+PAGE_STEP/2)/PAGE_STEP:0;
    first=LV_MAX(LV_MIN(first,count-2),0);
    if(count*PANEL_PAGES+first==dots_shown)return;
    dots_shown=count*PANEL_PAGES+first;
    int lit=LV_MIN(count,2),across=count*DOT_SIZE+lit*(DOT_LONG-DOT_SIZE)+(count-1)*DOT_GAP;
    int x=(DOTS_W-across)/2;
    for(int i=0;i<PANEL_PAGES;i++){
        set_shown(page_dot[i],i<count);
        if(i>=count)continue;
        bool on=i==first||i==first+1;
        lv_obj_set_pos(page_dot[i],x,0);
        lv_obj_set_width(page_dot[i],on?DOT_LONG:DOT_SIZE);
        set_bg(page_dot[i],on?ACCENT:EDGE);
        x+=(on?DOT_LONG:DOT_SIZE)+DOT_GAP;
    }
}
static void dots_scrolled(lv_event_t *e){(void)e;dots_show();}
#endif
/* The page the band shows now, read from where the band stands: a swipe
 * that did not carry far enough left it on the page it was on. The start
 * page while there is no band. */
static int band_page(void)
{
    int32_t place=band?(lv_obj_get_scroll_x(band)+PAGE_STEP/2)/PAGE_STEP:0;
    return panel_pages_band_page(page_order,page_hidden,place);
}
/* Each page of the band at its place now: the pages that are shown next to
 * each other in the order, and the hidden ones out of the band. A hidden
 * object is not drawn, not touched, and not a place the band snaps to.
 *
 * The band stays on the page it showed, which is at another place after a
 * move, or goes to the start page when that page was hidden. */
static void band_arrange(int showing)
{
    for(int i=0;i<PANEL_PAGES;i++){
        if(!band_pages[i])continue;
        int place=panel_pages_band_place(page_order,page_hidden,i);
        if(place<0){lv_obj_add_flag(band_pages[i],LV_OBJ_FLAG_HIDDEN);continue;}
        lv_obj_remove_flag(band_pages[i],LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_x(band_pages[i],place*PAGE_STEP);
    }
    if(!band)return;
    /* lv_obj_scroll_to_x brings the layout up to date before it bounds
     * the scroll, so the new places count. */
    int place=panel_pages_band_place(page_order,page_hidden,showing);
    lv_obj_scroll_to_x(band,(place<0?0:place)*PAGE_STEP,LV_ANIM_OFF);
#ifdef PANEL_BOARD_P4
    dots_show();
#endif
}
static void arrange_show(void)
{
    if(!arrange_screen)return;
    int start=panel_pages_place(page_order,panel_pages_band_page(page_order,page_hidden,0));
    bool last=panel_pages_shown(page_hidden)==1;
    for(int place=0;place<PANEL_PAGES;place++){
        int page=page_order[place];
        bool hidden=(page_hidden>>page)&1;
        lv_label_set_text(arrange_names[place],panel_text(page_names[page]));
        lv_obj_set_style_text_color(arrange_names[place],lv_color_hex(hidden?MUTED:TEXT),0);
        /* The start page has a second line, and the others have their name
         * in the middle of the row. */
        lv_obj_set_y(arrange_names[place],place==start?arrange_name_y():
                     (ARRANGE_HEIGHT-lv_font_get_line_height(&panel_font_16))/2);
        if(place==start)lv_obj_remove_flag(arrange_starts[place],LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(arrange_starts[place],LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(lv_obj_get_child(arrange_eyes[place],0),
                          hidden?LV_SYMBOL_EYE_CLOSE:LV_SYMBOL_EYE_OPEN);
        if(!hidden&&last)lv_obj_add_state(arrange_eyes[place],LV_STATE_DISABLED);
        else lv_obj_remove_state(arrange_eyes[place],LV_STATE_DISABLED);
        if(place==0)lv_obj_add_state(arrange_up[place],LV_STATE_DISABLED);
        else lv_obj_remove_state(arrange_up[place],LV_STATE_DISABLED);
        if(place==PANEL_PAGES-1)lv_obj_add_state(arrange_down[place],LV_STATE_DISABLED);
        else lv_obj_remove_state(arrange_down[place],LV_STATE_DISABLED);
    }
}
static void arrange_move(lv_event_t *e)
{
    int code=(int)(intptr_t)lv_event_get_user_data(e);
    int place=code/2,step=code%2?1:-1;
    feedback();
    int showing=band_page();
    if(!panel_pages_move(page_order,place,step))return;
    local.page_order=panel_pages_pack(page_order);
    if(save_setting)save_setting(PANEL_PAGE_ORDER,(int)local.page_order,true);
    band_arrange(showing);
    arrange_show();
}
static void arrange_eye(lv_event_t *e)
{
    int place=(int)(intptr_t)lv_event_get_user_data(e);
    feedback();
    int showing=band_page();
    if(!panel_pages_toggle(&page_hidden,page_order[place]))return;
    local.page_hidden=page_hidden;
    if(save_setting)save_setting(PANEL_PAGE_HIDDEN,(int)local.page_hidden,true);
    band_arrange(showing);
    arrange_show();
}
static void arrange_close(lv_event_t *e){(void)e;feedback();arrange_forget();}
static void sensor_close(void);
static void pads_forget(void);
static void pc_forget(void);
static void self_forget(void);
static void look_close(void);
static void profile_close(void);
static void alarm_clock_close(void);
bool panel_ui_home(void)
{
    if(!band||setup_screen||update_layer)return false;
    /* No answer to the question, which is what Cancel sends: nothing. */
    if(overlay){lv_obj_delete(overlay);overlay=NULL;}
    sensor_close();look_close();profile_close();alarm_clock_close();settings_forget();pads_forget();pc_forget();
    /* Only when it is open: self_drop starts the counts of the frames and
     * of the touches again, and a press of the key is no visit of that
     * page. */
    if(self_screen)self_forget();
    /* The start page is the first place of the band. See band_arrange. */
    lv_obj_scroll_to_x(band,0,LV_ANIM_ON);
    return true;
}
void panel_ui_arrange_open(void)
{
    if(arrange_screen||!settings_screen)return;
    arrange_screen=page_screen(0);
    slide_ready(arrange_screen);
    button(arrange_screen,panel_text(TXT_BACK),12,8,112,44,arrange_close,0);
    text_at(arrange_screen,panel_text(TXT_PAGES_TITLE),136,20,320,&panel_font_20,TEXT);
    head_line(arrange_screen);
    for(int place=0;place<PANEL_PAGES;place++){
        lv_obj_t *row=panel(arrange_screen,20,ARRANGE_TOP+place*ARRANGE_STEP,440,ARRANGE_HEIGHT,CARD,true);
        lv_obj_remove_flag(row,LV_OBJ_FLAG_CLICKABLE);
        char number[4];
        snprintf(number,sizeof number,"%d",place+1);
        text_at(row,number,16,(ARRANGE_HEIGHT-lv_font_get_line_height(&panel_font_24))/2,24,&panel_font_24,ACCENT_TEXT);
        arrange_names[place]=text_at(row,"",52,arrange_name_y(),212,&panel_font_16,TEXT);
        lv_obj_set_height(arrange_names[place],lv_font_get_line_height(&panel_font_16));
        arrange_starts[place]=text_at(row,panel_text(TXT_PAGES_START),52,
                                      arrange_name_y()+lv_font_get_line_height(&panel_font_16)+2,
                                      212,&panel_font_12,MUTED);
        int32_t button_y=(ARRANGE_HEIGHT-44)/2;
        arrange_eyes[place]=button(row,LV_SYMBOL_EYE_OPEN,270,button_y,48,44,arrange_eye,place);
        arrange_up[place]=button(row,LV_SYMBOL_UP,324,button_y,48,44,arrange_move,place*2);
        arrange_down[place]=button(row,LV_SYMBOL_DOWN,378,button_y,48,44,arrange_move,place*2+1);
    }
    arrange_show();
    slide_in(arrange_screen);
}
static void arrange_clicked(lv_event_t *e){(void)e;feedback();panel_ui_arrange_open();}
/* The card of the appearance: as high as the card of the sound under it.
 * The two themes are two buttons in the place of the one button of the
 * cards under it, and the eight accents are a row over the width of the
 * line in the card, 402 from 18: a circle of 38 every 52. */
#define APPEARANCE_HIGH 216
#define THEME_WIDTH 70
#define THEME_STEP 74
#define SWATCH 38
#define SWATCH_STEP 52
#define SWATCH_Y 158
_Static_assert((PANEL_ACCENTS-1)*SWATCH_STEP+SWATCH==402,"the row of the accents fills the width of the line over it");
void panel_ui_settings_open(void)
{
    if(settings_screen)return;
    last_state_valid=false;
    settings_screen=page_screen(SIDE_STEP);
    slide_ready(settings_screen);
    button(settings_screen,panel_text(TXT_BACK),12,8,112,44,settings_close,0);
    text_at(settings_screen,panel_text(TXT_SETTINGS_TITLE),136,20,200,&panel_font_20,TEXT);
    // The name of the other language, written in that language. Somebody
    // who cannot read the one on the screen still finds their own.
    button(settings_screen,panel_language_name(panel_text_language()==PANEL_ENGLISH?PANEL_GERMAN:PANEL_ENGLISH),
           344+SIDE_STEP,8,124,44,language_clicked,0);
    head_line(settings_screen);
    /* There is more here than a screen holds, so it scrolls. The band on
     * the main screen scrolls as well, so this is not a new thing to
     * learn. A slider takes the drag that lands on it, which is what
     * keeps the two apart. */
    lv_obj_add_flag(settings_screen,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(settings_screen,LV_DIR_VER);
    lv_obj_set_scrollbar_mode(settings_screen,LV_SCROLLBAR_MODE_AUTO);
    /* Two rows of the same shape. Each starts with its name, the line
     * under it 27 below, the slider 72 below, and 24 from the top of the
     * slider to whatever comes next: the line between the rows, or the
     * edge of the card. The second row was squeezed against the bottom
     * until the board showed it, and check_pages holds the two gaps
     * equal. A third row under them holds the switch for a lift. */
    lv_obj_t *display=panel(settings_screen,20,78,440,300,CARD,true);
    icon(display,&icon_sun,16,18,MUTED);
    text_at(display,panel_text(TXT_BRIGHTNESS),62,16,268,&panel_font_18,TEXT);
    brightness_label=text_at(display,"",338,16,88,&panel_font_18,ACCENT_TEXT);
    lv_label_set_text_fmt(brightness_label,"%d %%",local.brightness);
    text_at(display,panel_text(TXT_BRIGHTNESS_WHAT),62,43,350,&panel_font_12,MUTED);
    slider_at(display,88,PANEL_BRIGHTNESS_MIN,local.brightness,PANEL_BRIGHTNESS);
    line(display,18,112,402,1);
    text_at(display,panel_text(TXT_SLEEP_AFTER),20,128,268,&panel_font_18,TEXT);
    sleep_label=text_at(display,"",318,128,108,&panel_font_18,ACCENT_TEXT);
    {
        char said[24];
        sleep_words(said,sizeof said,local.sleep_after);
        lv_label_set_text(sleep_label,said);
    }
    text_at(display,panel_text(TXT_SLEEP_AFTER_WHAT),20,155,404,&panel_font_12,MUTED);
    slider_range(display,200,0,SLEEP_CHOICES-1,sleep_index(local.sleep_after),
                 PANEL_SLEEP_AFTER);
    /* A lift brings the display back, after the set time and not after
     * the button. It belongs to the time: it is the other way out of the
     * sleep that time starts. */
    line(display,18,224,402,1);
    text_at(display,panel_text(TXT_LIFT_WAKE),20,240,330,&panel_font_18,TEXT);
    text_at(display,panel_text(TXT_LIFT_WAKE_WHAT),20,268,336,&panel_font_12,MUTED);
    switch_at(display,358,241,local.lift_wake,lift_changed);
    /* The colours of the screen, under the display they are on: the
     * theme, and the accent in the eight colours of panel_theme.h. Each
     * colour is a round button in the tone it has in this theme, and the
     * one chosen has a tick and a ring. See settings_again for a tap. */
    lv_obj_t *appearance=panel(settings_screen,20,392,440,APPEARANCE_HIGH,CARD,true);
    text_at(appearance,panel_text(TXT_APPEARANCE),20,16,248,&panel_font_18,TEXT);
    text_at(appearance,panel_text(TXT_APPEARANCE_WHAT),20,44,248,&panel_font_12,MUTED);
    for(int t=0;t<PANEL_THEMES;t++){
        lv_obj_t *b=button(appearance,panel_text(panel_theme_name(t)),276+t*THEME_STEP,20,THEME_WIDTH,44,
                           theme_clicked,t);
        if(t!=(int)local.theme)continue;
        lv_obj_set_style_bg_color(b,lv_color_hex(LIT_FACE),0);
        lv_obj_set_style_text_color(b,lv_color_hex(LIT_WORDS),0);
    }
    line(appearance,18,84,402,1);
    text_at(appearance,panel_text(TXT_ACCENT),20,100,268,&panel_font_18,TEXT);
    text_at(appearance,panel_text(panel_accent_name(local.accent)),318,100,108,&panel_font_18,ACCENT_TEXT);
    text_at(appearance,panel_text(TXT_ACCENT_WHAT),20,127,400,&panel_font_12,MUTED);
    for(int a=0;a<PANEL_ACCENTS;a++){
        bool chosen=a==(int)local.accent;
        lv_obj_t *b=button(appearance,chosen?LV_SYMBOL_OK:"",18+a*SWATCH_STEP,SWATCH_Y,SWATCH,SWATCH,
                           accent_clicked,a);
        lv_obj_set_style_bg_color(b,lv_color_hex(panel_palette(local.theme,a).accent),0);
        lv_obj_set_style_radius(b,LV_RADIUS_CIRCLE,0);
        lv_obj_set_style_border_width(b,0,0);
        lv_obj_set_style_text_color(b,lv_color_hex(ON_ACCENT),0);
        /* The gap between two belongs to both, so a finger between them
         * still finds one. */
        lv_obj_set_ext_click_area(b,(SWATCH_STEP-SWATCH)/2);
        if(!chosen)continue;
        lv_obj_set_style_outline_width(b,2,0);
        lv_obj_set_style_outline_pad(b,2,0);
        lv_obj_set_style_outline_color(b,lv_color_hex(TEXT),0);
    }
    /* The wide screen holds the display and its colours on the left, and
     * the sound and the three ways to other screens on the right. */
    lv_obj_t *sound=panel(settings_screen,20+SIDE_STEP,PANEL_WIDE(622,78),440,216,CARD,true);
    icon(sound,&icon_volume_2,12,12,MUTED);
    text_at(sound,panel_text(TXT_TONES),70,16,240,&panel_font_18,TEXT);
    text_at(sound,panel_text(TXT_TONES_WHAT),70,44,340,&panel_font_12,MUTED);
    switch_at(sound,358,17,local.touch_tones,tones_changed);
    line(sound,18,76,402,1);
    text_at(sound,panel_text(TXT_ESP_VOLUME),20,92,296,&panel_font_16,TEXT);
    sound_value=text_at(sound,"",338,92,88,&panel_font_18,ACCENT_TEXT);
    lv_label_set_text_fmt(sound_value,"%d %%",local.sound_volume);
    slider_at(sound,138,0,local.sound_volume,PANEL_SOUND_VOLUME);
    button(sound,panel_text(TXT_TEST_TONE),276,164,144,44,test_sound,0);
    sound_status=text_at(sound,panel_text(TXT_SPEAKER),20,176,248,&panel_font_12,MUTED);
    /* The setup, which used to stand in a corner of the main screen.
     *
     * It is not an everyday button. It takes the panel off the network
     * until somebody finishes it, and a corner of the main screen is where
     * a stray finger lands. It still asks before it starts, the same
     * question as before, and the setup screen that follows closes this
     * one: see settings_forget in panel_ui_update. */
    /* The order of the pages, on a screen of its own. */
    lv_obj_t *pages=panel(settings_screen,20+SIDE_STEP,PANEL_WIDE(852,308),440,84,CARD,true);
    text_at(pages,panel_text(TXT_PAGES),20,16,240,&panel_font_18,TEXT);
    text_at(pages,panel_text(TXT_PAGES_WHAT),20,44,248,&panel_font_12,MUTED);
    button(pages,panel_text(TXT_PAGES_ARRANGE),276,20,144,44,arrange_clicked,0);
    lv_obj_t *link=panel(settings_screen,20+SIDE_STEP,PANEL_WIDE(950,406),440,84,CARD,true);
    text_at(link,panel_text(TXT_CONNECTION),20,16,240,&panel_font_18,TEXT);
    text_at(link,panel_text(TXT_SETUP_WHAT),20,44,240,&panel_font_12,MUTED);
    button(link,panel_text(TXT_SETUP),276,20,144,44,clicked,PANEL_SETUP);
    /* A new secret from the PC, with no setup: the network stays, and the
     * secret of the panel stays until the PC gives the new one. */
    lv_obj_t *pairing=panel(settings_screen,20+SIDE_STEP,PANEL_WIDE(1048,504),440,84,CARD,true);
    text_at(pairing,panel_text(TXT_PAIR),20,16,240,&panel_font_18,TEXT);
    text_at(pairing,panel_text(TXT_PAIR_WHAT),20,44,248,&panel_font_12,MUTED);
    button(pairing,panel_text(TXT_PAIR_START),276,20,144,44,clicked,PANEL_PAIR);
    text_at(settings_screen,panel_text(TXT_AUTOSAVE),22+SIDE_STEP,PANEL_WIDE(1146,602),440,&panel_font_12,MUTED);
    slide_in(settings_screen);
}
static void settings_clicked(lv_event_t *e){(void)e;feedback();panel_ui_settings_open();}
/* What a controller says in the head and on its card: the battery, the
 * charge symbol while it charges, and "--" where nobody reports one. */
static void pad_level(char *out,size_t room,const panel_pad_t *pad)
{
    if(pad->battery<0)snprintf(out,room,"-- %%");
    else snprintf(out,room,"%d %%%s",pad->battery,pad->charging?" " LV_SYMBOL_CHARGE:"");
}
/* Whether a text is as narrow as a room, in one line of that font. */
static bool fits(const char *text,const lv_font_t *font,int32_t width)
{
    char whole[WHOLE_ROOM];
    lv_point_t size;
    text=panel_text_whole(text,whole,sizeof whole);
    lv_text_get_size(&size,text,font,0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
    return size.x<=width;
}
/* A text without one word wherever it stands alone, and how many words
 * are left. */
static int without_word(char *out,size_t room,const char *text,const char *word)
{
    size_t used=0;int words=0;
    out[0]=0;
    for(const char *at=text;*at;){
        while(*at==' ')at++;
        const char *end=at;
        while(*end&&*end!=' ')end++;
        size_t length=(size_t)(end-at);
        bool drop=length==strlen(word)&&strncmp(at,word,length)==0;
        if(length&&!drop&&used+length+2<room){
            if(used)out[used++]=' ';
            memcpy(out+used,at,length);used+=length;out[used]=0;
            words++;
        }
        at=end;
    }
    return words;
}
/* The name of a controller, made to fit its line.
 *
 * A name that fits stays as it is. One that does not loses "Wireless" and
 * then "Controller", which say what every line on this page is: "8BitDo
 * Ultimate 2C Wireless Controller" reads "8BitDo Ultimate 2C". A word goes
 * only while two words stay, so a "Steam Controller" never reads "Steam".
 * What still does not fit ends in dots. */
static void pad_fit(char *out,size_t room,const char *name,const lv_font_t *font,int32_t width)
{
    static const char *const fillers[]={"Wireless","Controller"};
    snprintf(out,room,"%s",name);
    for(unsigned i=0;i<sizeof fillers/sizeof *fillers&&!fits(out,font,width);i++){
        char shorter[PANEL_PAD_NAME];
        if(without_word(shorter,sizeof shorter,out,fillers[i])>=2)snprintf(out,room,"%s",shorter);
    }
}
/* How many controllers to draw. The list of a PC that does not answer is
 * the list of the last answer, and that is no list to show. */
static int pads_known(const panel_state_t *s)
{
    if(!s->online)return 0;
    return s->pad_count<0?0:s->pad_count>PANEL_PADS?PANEL_PADS:s->pad_count;
}
static void pads_head(const panel_state_t *s)
{
    if(!pad_area)return;
    int count=pads_known(s);
    for(int i=0;i<PAD_HEAD;i++){
        /* The first place shows "--" with no controller at all, so the
         * head says that there is none. The second is there only for a
         * second controller. */
        bool shown=i==0||i<count;
#ifdef PANEL_BOARD_P4
        set_shown(lv_obj_get_parent(pad_values[i]),shown);
#else
        if(shown){
            set_shown(pad_icons[i],true);
            set_shown(pad_values[i],true);
        }else{
            set_shown(pad_icons[i],false);
            set_shown(pad_values[i],false);
        }
#endif
        char said[24];
        if(i<count)pad_level(said,sizeof said,&s->pads[i]);
        else snprintf(said,sizeof said,"-- %%");
        set_text(pad_values[i],said);
#ifdef PANEL_BOARD_P4
        set_text_colour(pad_values[i],i<count?battery_colour(s->pads[i].battery,s->pads[i].charging,TEXT):TEXT);
#endif
    }
}
/* Every pointer into the page of the controllers, dropped. The same rule
 * as settings_drop: this only drops, and pads_forget deletes as well. */
static void pads_drop(void)
{
    pads_screen=NULL;pads_none=NULL;
    for(int i=0;i<PANEL_PADS;i++){
        pad_cards[i]=NULL;pad_names[i]=NULL;pad_levels[i]=NULL;
        pad_tracks[i]=NULL;pad_bars[i]=NULL;pad_unknown[i]=NULL;
#ifdef PANEL_BOARD_P4
        pad_units[i]=NULL;
#endif
    }
}
static void pads_forget(void)
{
    slide_out(pads_screen);
    pads_drop();
}
static void pads_show(const panel_state_t *s)
{
    if(!pads_screen)return;
    int count=pads_known(s);
    set_text(pads_none,panel_text(s->online?TXT_NO_PADS:TXT_PC_OFFLINE));
    if(count>0)set_shown(pads_none,false);
    else set_shown(pads_none,true);
    for(int i=0;i<PANEL_PADS;i++){
        if(i>=count){set_shown(pad_cards[i],false);continue;}
        const panel_pad_t *pad=&s->pads[i];
        char said[24];
        set_shown(pad_cards[i],true);
        char name[PANEL_PAD_NAME];
        pad_fit(name,sizeof name,pad->name,PAD_NAME_FONT,PAD_NAME_WIDTH);
        set_text(pad_names[i],name);
#ifdef PANEL_BOARD_P4
        if(pad->battery<0)snprintf(said,sizeof said,"--");
        else snprintf(said,sizeof said,"%d",pad->battery);
        set_text(pad_levels[i],said);
        set_text(pad_units[i],pad->battery<0?"":pad->charging?"% " LV_SYMBOL_CHARGE:"%");
        lv_obj_set_x(pad_units[i],PAD_BAR_LEFT+text_width(said,&panel_count_font)+PAD_UNIT_GAP);
        set_text_colour(pad_levels[i],battery_colour(pad->battery,pad->charging,TEXT));
        set_text_colour(pad_units[i],battery_colour(pad->battery,pad->charging,ACCENT_TEXT));
        set_bg(pad_bars[i],battery_colour(pad->battery,pad->charging,ACCENT));
#else
        pad_level(said,sizeof said,pad);
        set_text(pad_levels[i],said);
#endif
        /* A bar for a battery, and words for a controller with none: an
         * empty bar reads as a flat battery. */
        if(pad->battery<0){
            set_shown(pad_tracks[i],false);
            set_shown(pad_unknown[i],true);
        }else{
            set_shown(pad_tracks[i],true);
            set_shown(pad_unknown[i],false);
            bar_to(pad_bars[i],PAD_BAR_WIDTH*pad->battery/100);
        }
    }
}
static void pads_close(lv_event_t *e){(void)e;feedback();pads_forget();}
void panel_ui_pads_open(void)
{
    if(pads_screen||pc_screen||self_screen||settings_screen||setup_screen)return;
    pads_screen=page_screen(SIDE_STEP);
    slide_ready(pads_screen);
    button(pads_screen,panel_text(TXT_BACK),12,8,112,44,pads_close,0);
    text_at(pads_screen,panel_text(TXT_CONTROLLERS),136,20,200,&panel_font_20,TEXT);
    head_line(pads_screen);
    pads_none=text_at(pads_screen,"",20,PANEL_WIDE(220,334),440+SIDE_STEP,&panel_font_18,MUTED);
    center_text(pads_none);
    empty_sign(pads_none,&icon_gamepad_2,440+SIDE_STEP);
    for(int i=0;i<PANEL_PADS;i++){
        lv_obj_t *card=panel(pads_screen,20+i%PAD_COLUMNS*SIDE_STEP,PAD_CARD_TOP+i/PAD_COLUMNS*PAD_CARD_STEP,
                             440,PAD_CARD_HEIGHT,CARD,true);
        lv_obj_remove_flag(card,LV_OBJ_FLAG_CLICKABLE);
        pad_cards[i]=card;
        icon(card,&icon_gamepad_2,PANEL_WIDE(16,18),PANEL_WIDE(16,20),PANEL_WIDE(MUTED,ACCENT_TEXT));
        /* One line, with the height of one: a label as wide as its text
         * wraps, and the dots of LONG_DOT need the height. */
        pad_names[i]=text_at(card,"",56,PANEL_WIDE(16,18),PAD_NAME_WIDTH,PAD_NAME_FONT,TEXT);
        lv_obj_set_height(pad_names[i],lv_font_get_line_height(PAD_NAME_FONT));
#ifdef PANEL_BOARD_P4
        const lv_font_t *digits=&panel_count_font,*unit=&panel_font_32;
        pad_levels[i]=text_at(card,"",PAD_BAR_LEFT,PAD_DIGITS_Y,PAD_BAR_WIDTH,digits,TEXT);
        lv_obj_set_width(pad_levels[i],LV_SIZE_CONTENT);
        pad_units[i]=text_at(card,"",PAD_BAR_LEFT,
                             PAD_DIGITS_Y+(digits->line_height-digits->base_line)-(unit->line_height-unit->base_line),
                             120,unit,ACCENT_TEXT);
#else
        pad_levels[i]=text_at(card,"",306,16,118,&panel_font_18,ACCENT_TEXT);
        lv_obj_set_style_text_align(pad_levels[i],LV_TEXT_ALIGN_RIGHT,0);
#endif
        pad_tracks[i]=panel(card,PAD_BAR_LEFT,PAD_BAR_Y,PAD_BAR_WIDTH,PAD_BAR_HIGH,EDGE,false);
        lv_obj_set_style_radius(pad_tracks[i],LV_RADIUS_CIRCLE,0);
        lv_obj_remove_flag(pad_tracks[i],LV_OBJ_FLAG_CLICKABLE);
        pad_bars[i]=panel(pad_tracks[i],0,0,0,PAD_BAR_HIGH,ACCENT,false);
        lv_obj_set_style_radius(pad_bars[i],LV_RADIUS_CIRCLE,0);
        lv_obj_remove_flag(pad_bars[i],LV_OBJ_FLAG_CLICKABLE);
        pad_unknown[i]=text_at(card,panel_text(TXT_NO_BATTERY),PAD_BAR_LEFT,PANEL_WIDE(50,PAD_BAR_Y-6),PAD_BAR_WIDTH,
                               PANEL_WIDE(&panel_font_14,&panel_font_16),MUTED);
        lv_obj_add_flag(card,LV_OBJ_FLAG_HIDDEN);
    }
    /* What the last update said, at once. panel_ui_update draws nothing
     * for a state it saw before, so the page waits for no change. */
    if(last_state_valid)pads_show(&last_state);
    slide_in(pads_screen);
}
static void pads_clicked(lv_event_t *e){(void)e;feedback();panel_ui_pads_open();}
/* A place of the head that opens a page: no face of its own, and a shade
 * while a finger is on it. */
static lv_obj_t *head_area(lv_obj_t *s,int x,int width,lv_event_cb_t opens)
{
    lv_obj_t *o=panel(s,x,0,width,57,BG,false);
    lv_obj_set_style_bg_opa(o,LV_OPA_TRANSP,0);
    lv_obj_set_style_bg_color(o,lv_color_hex(EDGE),LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(o,LV_OPA_40,LV_STATE_PRESSED);
    lv_obj_add_event_cb(o,opens,LV_EVENT_CLICKED,NULL);
    return o;
}
/* Every pointer into the page of the PC, dropped. The rule of
 * settings_drop: this only drops, and pc_forget deletes as well. */
static void pc_drop(void)
{
    pc_screen=NULL;pc_none=NULL;
    for(int i=0;i<PC_GROUPS;i++)pc_cards[i]=NULL;
    for(int i=0;i<PC_ROWS;i++)pc_values[i]=NULL;
#ifdef PANEL_BOARD_P4
    use_card=NULL;
    for(int i=0;i<USE_ROWS;i++){use_values[i]=NULL;use_bars[i]=NULL;}
#endif
}
static void pc_forget(void)
{
    slide_out(pc_screen);
    pc_drop();
}
static void pc_say(int row,const char *text)
{
    set_text(pc_values[row],text&&text[0]?text:"--");
}
/* The uptime in days, hours and minutes, and with no days below one. */
static void pc_uptime(char *out,size_t room,int32_t seconds)
{
    if(seconds<0){snprintf(out,room,"--");return;}
    int days=(int)(seconds/86400),hours=(int)(seconds%86400/3600),minutes=(int)(seconds%3600/60);
    if(days>0)snprintf(out,room,panel_text(TXT_UPTIME_DAYS),days,hours,minutes);
    else snprintf(out,room,panel_text(TXT_UPTIME_HOURS),hours,minutes);
}
static void pc_count(char *out,size_t room,const char *format,int value)
{
    if(value<0)snprintf(out,room,"--");
    else snprintf(out,room,format,value);
}
/* The card the PC answers through: what it is, and how fast where the
 * kernel says. 1000 Mbit/s and up is written in Gbit/s, as a box says it. */
static void pc_link(char *out,size_t room,const panel_pc_t *pc)
{
    if(pc->link==PANEL_LINK_UNKNOWN){snprintf(out,room,"--");return;}
    const char *kind=panel_text(pc->link==PANEL_LINK_WIRED?TXT_WIRED:TXT_WIRELESS);
    if(pc->link_mbit<=0)snprintf(out,room,"%s",kind);
    else if(pc->link_mbit>=1000&&pc->link_mbit%1000==0)snprintf(out,room,"%s, %d Gbit/s",kind,pc->link_mbit/1000);
    else if(pc->link_mbit>=1000)snprintf(out,room,"%s, %d.%d Gbit/s",kind,pc->link_mbit/1000,pc->link_mbit%1000/100);
    else snprintf(out,room,"%s, %d Mbit/s",kind,pc->link_mbit);
}
/* "9.2 / 31.3 GB": one unit for both, and not "9.2 GB / 31.3 GB". An
 * empty text for a total of nought. */
static void say_used(char *out,size_t room,uint64_t used,uint64_t total)
{
    if(!total){snprintf(out,room,"%s","");return;}
    char part[16],whole[16];
    say_size(part,sizeof part,used);
    say_size(whole,sizeof whole,total);
    char *unit=strstr(part," GB");
    if(unit)*unit=0;
    snprintf(out,room,"%s / %s",part,whole);
}
#ifdef PANEL_BOARD_P4
/* One row of the card of the load: its words, and its bar at a share of
 * "whole", empty for a whole of nought or a part under nought. */
static void use_show(int row,const char *words,int64_t part,int64_t whole)
{
    set_text(use_values[row],words[0]?words:"--");
    int width=whole>0&&part>0?(int)((double)LV_MIN(part,whole)*USE_BAR_WIDTH/whole):0;
    bar_to(use_bars[row],width);
    bool full=row>=USE_MEMORY&&nearly_full(part,whole);
    set_bg(use_bars[row],full?RED:ACCENT);
    set_text_colour(use_values[row],full?RED:TEXT);
}
#endif
static void pc_show(const panel_state_t *s)
{
    if(!pc_screen)return;
    /* What a PC that does not answer said last is no answer to show. */
    for(int i=0;i<PC_GROUPS;i++){
        if(s->online)set_shown(pc_cards[i],true);
        else set_shown(pc_cards[i],false);
    }
    if(s->online)set_shown(pc_none,false);
    else set_shown(pc_none,true);
#ifdef PANEL_BOARD_P4
    set_shown(use_card,s->online);
#endif
    if(!s->online)return;
    const panel_pc_t *pc=&s->pc;
    char said[64];
    pc_say(PC_NAME,s->host);
    pc_say(PC_OS,pc->os);
    pc_say(PC_BUILD,pc->build);
    pc_say(PC_CHANNEL,pc->channel);
    pc_say(PC_KERNEL,pc->kernel);
    pc_uptime(said,sizeof said,pc->uptime_s);pc_say(PC_UPTIME,said);
    pc_say(PC_CPU,pc->cpu);
    pc_count(said,sizeof said,"%d %%",pc->cpu_load);pc_say(PC_LOAD,said);
    pc_say(PC_GPU,pc->gpu);
    say_used(said,sizeof said,pc->memory_used,pc->memory_total);
    pc_say(PC_MEMORY,said);
#ifdef PANEL_BOARD_P4
    pc_count(said,sizeof said,"%d %%",pc->cpu_load);use_show(USE_CPU,said,pc->cpu_load,100);
    pc_count(said,sizeof said,"%d %%",s->gpu_load);use_show(USE_GPU,said,s->gpu_load,100);
    say_used(said,sizeof said,pc->memory_used,pc->memory_total);
    use_show(USE_MEMORY,said,(int64_t)pc->memory_used,(int64_t)pc->memory_total);
    say_used(said,sizeof said,s->vram_used,s->vram_total);
    use_show(USE_VRAM,said,(int64_t)s->vram_used,(int64_t)s->vram_total);
#endif
    pc_count(said,sizeof said,panel_text(TXT_RPM),pc->fan_rpm);pc_say(PC_FAN,said);
    pc_count(said,sizeof said,panel_text(TXT_RPM),pc->gpu_fan_rpm);pc_say(PC_GPU_FAN,said);
    pc_say(PC_IP,pc->ip);
    pc_link(said,sizeof said,pc);pc_say(PC_LINK,said);
    pc_say(PC_MAC,pc->mac);
    pc_count(said,sizeof said,"%d ms",pc->answer_ms);pc_say(PC_ANSWER,said);
}
static void pc_close(lv_event_t *e){(void)e;feedback();pc_forget();}
void panel_ui_pc_open(void)
{
    if(pc_screen||pads_screen||self_screen||settings_screen||setup_screen)return;
    pc_screen=page_screen(SIDE_STEP);
    slide_ready(pc_screen);
    button(pc_screen,panel_text(TXT_BACK),12,8,112,44,pc_close,0);
    text_at(pc_screen,panel_text(TXT_PC_DETAILS),136,20,320,&panel_font_20,TEXT);
    head_line(pc_screen);
    /* More than a screen holds, so it scrolls up and down, the way the
     * settings do. */
    lv_obj_add_flag(pc_screen,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(pc_screen,LV_DIR_VER);
    lv_obj_set_scrollbar_mode(pc_screen,LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_pad_bottom(pc_screen,20,0);
    pc_none=text_at(pc_screen,panel_text(TXT_PC_OFFLINE),20,PANEL_WIDE(220,334),440+SIDE_STEP,&panel_font_18,MUTED);
    center_text(pc_none);
    empty_sign(pc_none,&icon_monitor,440+SIDE_STEP);
    /* The wide screen holds the system on the left, and the hardware with
     * the network under it on the right. */
    int top[2]={PC_CARD_TOP,PC_CARD_TOP};
    for(int g=0;g<PC_GROUPS;g++){
        int side=PANEL_WIDE(0,g>0);
        int rows=0;
        for(int r=0;r<PC_ROWS;r++)if(pc_rows[r].group==g)rows++;
        int height=PC_TITLE_ROOM+rows*PC_ROW_STEP+PC_CARD_END;
        lv_obj_t *card=panel(pc_screen,20+side*SIDE_STEP,top[side],440,height,CARD,true);
        lv_obj_remove_flag(card,LV_OBJ_FLAG_CLICKABLE);
        pc_cards[g]=card;
        text_at(card,panel_text(pc_titles[g]),18,14,300,&panel_font_12,MUTED);
        int y=PC_TITLE_ROOM;
        for(int r=0;r<PC_ROWS;r++){
            if(pc_rows[r].group!=g)continue;
            /* One line each, with a height of one line: a label as wide as
             * its text wraps, and the dots of LONG_DOT need the height. */
            int32_t high=lv_font_get_line_height(&panel_font_14);
            lv_obj_t *name=text_at(card,panel_text(pc_rows[r].name),18,y,PC_NAME_WIDTH,&panel_font_14,MUTED);
            lv_obj_set_height(name,high);
            pc_values[r]=text_at(card,"--",PC_VALUE_X,y,PC_VALUE_WIDTH,&panel_font_14,TEXT);
            lv_obj_set_height(pc_values[r],high);
            lv_obj_set_style_text_align(pc_values[r],LV_TEXT_ALIGN_RIGHT,0);
            y+=PC_ROW_STEP;
        }
        top[side]+=height+PC_CARD_GAP;
    }
#ifdef PANEL_BOARD_P4
    use_card=panel(pc_screen,20,top[0],440,PC_TITLE_ROOM+USE_ROWS*USE_ROW_STEP+PC_CARD_END,CARD,true);
    lv_obj_remove_flag(use_card,LV_OBJ_FLAG_CLICKABLE);
    text_at(use_card,panel_text(TXT_PC_USE),18,14,300,&panel_font_12,MUTED);
    for(int r=0;r<USE_ROWS;r++){
        int y=PC_TITLE_ROOM+r*USE_ROW_STEP;
        text_at(use_card,panel_text(use_names[r]),18,y,PC_NAME_WIDTH,&panel_font_14,MUTED);
        use_values[r]=text_at(use_card,"--",PC_VALUE_X,y,PC_VALUE_WIDTH,&panel_font_14,TEXT);
        lv_obj_set_style_text_align(use_values[r],LV_TEXT_ALIGN_RIGHT,0);
        lv_obj_t *track=panel(use_card,18,y+USE_BAR_Y,USE_BAR_WIDTH,6,EDGE,false);
        lv_obj_set_style_radius(track,LV_RADIUS_CIRCLE,0);
        lv_obj_remove_flag(track,LV_OBJ_FLAG_CLICKABLE);
        use_bars[r]=panel(track,0,0,0,6,ACCENT,false);
        lv_obj_set_style_radius(use_bars[r],LV_RADIUS_CIRCLE,0);
        lv_obj_remove_flag(use_bars[r],LV_OBJ_FLAG_CLICKABLE);
    }
#endif
    if(last_state_valid)pc_show(&last_state);
    slide_in(pc_screen);
}
static void pc_clicked(lv_event_t *e){(void)e;feedback();panel_ui_pc_open();}
uint32_t panel_sensor_key(const char *id)
{
    uint32_t key=2166136261u;
    for(const unsigned char *at=(const unsigned char *)id;*at;at++){key^=*at;key*=16777619u;}
    return key?key:1u;
}
/* The reading a tile shows: the one of the sensor somebody chose, while
 * the service still lists it, and otherwise the one the service chose. A
 * stored key no sensor has any more is the choice of the service, which
 * is what an update of the PC that renames a sensor comes to. */
static int sensor_shown(const panel_sensor_t *list,int count,uint32_t chosen,int otherwise)
{
    if(chosen)for(int i=0;i<count&&i<PANEL_SENSORS;i++)
        if(panel_sensor_key(list[i].id)==chosen)return list[i].celsius;
    return otherwise;
}
static void temperatures_show(const panel_state_t *s)
{
    int cpu=sensor_shown(s->cpu_sensors,s->cpu_sensor_count,local.cpu_sensor,s->cpu_temp);
    int gpu=sensor_shown(s->gpu_sensors,s->gpu_sensor_count,local.gpu_sensor,s->gpu_temp);
    if(s->online&&cpu>=0)set_readingf(cpu_value,"%d °C",cpu);else set_reading(cpu_value,"-- °C");
    if(s->online&&gpu>=0)set_readingf(gpu_value,"%d °C",gpu);else set_reading(gpu_value,"-- °C");
#ifdef PANEL_BOARD_P4
    set_text_colour(cpu_value,s->online?heat_colour(cpu,ACCENT_TEXT):ACCENT_TEXT);
    set_text_colour(gpu_value,s->online?heat_colour(gpu,ACCENT_TEXT):ACCENT_TEXT);
#endif
}
void panel_ui_history_use(panel_history_t *kept){history=kept;history_stale=true;}
void panel_ui_history_tick(const panel_state_t *s,uint32_t now_ms)
{
    if(!history)return;
    /* A point is an answer. The state keeps the last reading while the PC
     * is gone, and that reading again is not a measurement. */
    if(s->online&&s->answers!=history_answers){
        int values[PANEL_HISTORY_SERIES]={
            sensor_shown(s->cpu_sensors,s->cpu_sensor_count,local.cpu_sensor,s->cpu_temp),
            sensor_shown(s->gpu_sensors,s->gpu_sensor_count,local.gpu_sensor,s->gpu_temp),
            s->gpu_watts};
        panel_history_offer(history,values);
    }
    history_answers=s->answers;
    panel_history_tick(history,now_ms);
}
/* A scale with room around the curve: tens of degrees at least 20 apart,
 * and watts from nought in steps of 50. */
static int floor_to(int value,int step){return value>=0?value/step*step:-((-value+step-1)/step*step);}
static int ceil_to(int value,int step){return -floor_to(-value,step);}
static void history_show(void)
{
    if(!history_chart)return;
    if(!history_stale&&(!history||history_drawn==history->version))return;
    history_stale=false;
    int found=0,low=0,high=0,cpu_low=0,cpu_high=0,watts_low=0,watts_high=0;
    if(history){
        history_drawn=history->version;
        for(int i=0;i<PANEL_HISTORY_SERIES;i++){
            int32_t *points=history->drawn[i];
            found+=panel_history_read(history,(panel_history_series_t)i,PANEL_HISTORY_MINUTES,points,PANEL_HISTORY_DRAWN);
            for(int k=0;k<PANEL_HISTORY_DRAWN;k++)if(points[k]==PANEL_HISTORY_GAP)points[k]=LV_CHART_POINT_NONE;
        }
    }
    bool cpu=history&&panel_history_range(history,PANEL_HISTORY_CPU,PANEL_HISTORY_MINUTES,&cpu_low,&cpu_high);
    bool gpu=history&&panel_history_range(history,PANEL_HISTORY_GPU,PANEL_HISTORY_MINUTES,&low,&high);
    if(cpu&&(!gpu||cpu_low<low))low=cpu_low;
    if(cpu&&(!gpu||cpu_high>high))high=cpu_high;
    bool watts=history&&panel_history_range(history,PANEL_HISTORY_WATTS,PANEL_HISTORY_MINUTES,&watts_low,&watts_high);
    int bottom=30,top=90,most=300;
    if(cpu||gpu){
        bottom=floor_to(low-3,10);top=ceil_to(high+3,10);
        if(top-bottom<20)top=bottom+20;
    }
    if(watts){most=ceil_to(watts_high+watts_high/10+1,50);if(most<50)most=50;}
    lv_chart_set_axis_range(history_chart,LV_CHART_AXIS_PRIMARY_Y,bottom,top);
    lv_chart_set_axis_range(history_chart,LV_CHART_AXIS_SECONDARY_Y,0,most);
    /* A scale with no curve on it is empty: the note in the middle says
     * why. */
    if(cpu||gpu){
        set_textf(history_axis[0],"%d °C",top);
        set_textf(history_axis[1],"%d °C",bottom);
    }else{set_text(history_axis[0],"");set_text(history_axis[1],"");}
    if(watts){
        set_textf(history_axis[2],"%d W",most);
        set_text(history_axis[3],"0 W");
    }else{set_text(history_axis[2],"");set_text(history_axis[3],"");}
    if(found)set_shown(history_empty,false);
    else set_shown(history_empty,true);
    lv_chart_refresh(history_chart);
}
/* The profile that the fan of the card runs. Auto is the fan that the PC
 * has when Cooling Boost does not have it. */
static int fan_running(const panel_state_t *s){return s->boost_on?FAN_BOOST:FAN_AUTO;}
/* The column of the fan: there where the PC has LACT with a card, as the
 * last answer said, and usable while the PC answers. Of Auto and Cooling
 * Boost one is lit, the profile that runs. Zero RPM is lit while it is on,
 * whatever the profile, and is usable only on a card that has it. Lit is
 * the face and the edge in the accent. The rest, and all three while the
 * PC is gone, are grey. */
static void fan_show(const panel_state_t *s)
{
    if(!fan_buttons[FAN_BOOST])return;
    for(int i=0;i<FAN_BUTTONS;i++){
        set_shown(fan_buttons[i],s->boost_here);
        bool usable=s->online&&(i!=FAN_ZERO_RPM||s->zero_rpm_here);
        if(usable==lv_obj_has_state(fan_buttons[i],LV_STATE_DISABLED)){
            if(usable)lv_obj_remove_state(fan_buttons[i],LV_STATE_DISABLED);
            else lv_obj_add_state(fan_buttons[i],LV_STATE_DISABLED);
        }
    }
    int lit=0;
    if(s->online)lit=(1<<fan_running(s))|((s->zero_rpm_here&&s->zero_rpm_on)<<FAN_ZERO_RPM);
    if(lit==fan_lit)return;
    fan_lit=lit;
    for(int i=0;i<FAN_BUTTONS;i++){
        bool on=lit>>i&1;
        lv_color_t face=lv_color_hex(on?PANEL_WIDE(ACCENT_TEXT,ON_TINT):MUTED);
        if(lv_obj_check_type(fan_faces[i],&lv_image_class))lv_obj_set_style_image_recolor(fan_faces[i],face,0);
        else lv_obj_set_style_text_color(fan_faces[i],face,0);
        lv_obj_set_style_border_color(fan_buttons[i],lv_color_hex(on?ACCENT_TEXT:EDGE),0);
#ifdef PANEL_BOARD_P4
        /* The wide screen draws no border, so the tint shows the choice. */
        set_bg(fan_buttons[i],on?TINT:BUTTON);
#endif
    }
}
/* A tap on Auto or on Cooling Boost asks for the profile of its button.
 * Auto asks for the end of the boost, which gives the fan back to the
 * settings that it had before. A tap on the profile that runs asks for
 * nothing, as on the page of the CPU. A tap on zero RPM asks for the other
 * state than the one it shows. A button changes when the next status says
 * so, which comes at once after the press: a button that changed before
 * the PC took it would show a fan that is not.
 *
 * Not through clicked, whose range asks first and holds these: a fan at
 * full speed interrupts nothing, and nor does a fan that stops. */
static void fan_clicked(lv_event_t *e)
{
    int button=(int)(intptr_t)lv_event_get_user_data(e);
    if(!last_state_valid||!last_state.online||!last_state.boost_here)return;
    if(button==FAN_ZERO_RPM){
        if(!last_state.zero_rpm_here)return;
        feedback();
        if(send_action)send_action(last_state.zero_rpm_on?PANEL_GPU_ZERO_RPM_OFF:PANEL_GPU_ZERO_RPM_ON);
        return;
    }
    feedback();
    if(button==fan_running(&last_state))return;
    if(send_action)send_action(button==FAN_BOOST?PANEL_GPU_BOOST_ON:PANEL_GPU_BOOST_OFF);
}
/* The load, the memory and the clock of the card. "--" where the service
 * sent nothing, as on the page of the PC, and for all of them while the
 * PC is gone: the last reading would read as current.
 * The bar of the clock is its share of the highest level of the clock. */
static void card_show(const panel_state_t *s)
{
    if(!gpu_load_value)return;
    if(s->online&&s->gpu_load>=0){
        set_readingf(gpu_load_value,"%d %%",s->gpu_load);
        set_shown(gpu_load_track,true);
        bar_to(gpu_load_bar,GPU_BAR_WIDTH*(s->gpu_load>100?100:s->gpu_load)/100);
    }else{
        set_reading(gpu_load_value,"--");
        set_shown(gpu_load_track,false);
    }
    if(s->online&&s->vram_total>0&&s->vram_used<=s->vram_total){
        char used[16],total[16],said[40];
        say_size(used,sizeof used,s->vram_used);
        say_size(total,sizeof total,s->vram_total);
        /* One unit for both, as on the page of the PC. */
        char *unit=strstr(used," GB");
        if(unit)*unit=0;
        snprintf(said,sizeof said,"%s / %s",used,total);
        set_reading(vram_value,said);
        set_shown(vram_track,true);
        bar_to(vram_bar,(int32_t)(GPU_BAR_WIDTH*s->vram_used/s->vram_total));
#ifdef PANEL_BOARD_P4
        bool full=nearly_full((int64_t)s->vram_used,(int64_t)s->vram_total);
        set_bg(vram_bar,full?RED:ACCENT);
        set_text_colour(vram_value,full?RED:TEXT);
#endif
    }else{
        set_reading(vram_value,"--");
        set_shown(vram_track,false);
    }
    if(s->online&&s->gpu_mhz>=0)set_readingf(gpu_clock_value,"%d MHz",s->gpu_mhz);
    else set_reading(gpu_clock_value,"--");
    if(s->online&&s->gpu_mhz>=0&&s->gpu_mhz_max>0){
        int mhz=s->gpu_mhz>s->gpu_mhz_max?s->gpu_mhz_max:s->gpu_mhz;
        set_shown(gpu_clock_track,true);
        bar_to(gpu_clock_bar,GPU_BAR_WIDTH*mhz/s->gpu_mhz_max);
    }else{
        set_shown(gpu_clock_track,false);
    }
    fan_show(s);
}
static void sensor_close(void){if(sensor_layer){lv_obj_delete(sensor_layer);sensor_layer=NULL;}}
static void sensor_outside(lv_event_t *e){(void)e;sensor_close();}
/* A row of the menu, by its place: row nought is the choice of the
 * service. */
static void sensor_chosen(lv_event_t *e)
{
    int row=(int)(intptr_t)lv_event_get_user_data(e);
    uint32_t key=row>=0&&row<=PANEL_SENSORS?sensor_keys[row]:0;
    if(sensor_gpu)local.gpu_sensor=key;else local.cpu_sensor=key;
    if(save_setting)save_setting(sensor_gpu?PANEL_GPU_SENSOR:PANEL_CPU_SENSOR,(int)key,true);
    feedback();
    sensor_close();
    if(last_state_valid)temperatures_show(&last_state);
}
static void sensor_row(lv_obj_t *box,int row,int y,const char *name,int celsius,bool chosen)
{
    lv_obj_t *b=button(box,"",20,y,400,44,sensor_chosen,row);
    uint32_t color=chosen?PANEL_WIDE(ACCENT_TEXT,ON_TINT):TEXT;
#ifdef PANEL_BOARD_P4
    if(chosen)set_bg(b,TINT);
#endif
    char said[48];
    snprintf(said,sizeof said,"%s%s",chosen?LV_SYMBOL_OK "  ":"",name);
    lv_obj_t *left=text_at(b,said,14,12,250,&panel_font_16,color);
    lv_obj_set_height(left,lv_font_get_line_height(&panel_font_16));
    if(celsius>=0)snprintf(said,sizeof said,"%d °C",celsius);else snprintf(said,sizeof said,"-- °C");
    lv_obj_t *right=text_at(b,said,270,12,116,&panel_font_16,color);
    lv_obj_set_style_text_align(right,LV_TEXT_ALIGN_RIGHT,0);
}
/* The choice of the sensor of a tile: the choice of the service first,
 * with what it reads now, then each sensor with its reading. A tap on a
 * row chooses and closes, and a tap beside the box closes. Over the whole
 * screen, as a question is. */
static void sensor_menu(bool gpu)
{
    if(sensor_layer||look_layer||profile_layer||alarm_clock_layer||overlay||settings_screen||pads_screen||pc_screen
       ||self_screen||update_layer||setup_screen)return;
    const panel_state_t *s=&last_state;
    int count=!last_state_valid?0:gpu?s->gpu_sensor_count:s->cpu_sensor_count;
    if(count<0)count=0;
    if(count>PANEL_SENSORS)count=PANEL_SENSORS;
    const panel_sensor_t *list=gpu?s->gpu_sensors:s->cpu_sensors;
    uint32_t chosen=gpu?local.gpu_sensor:local.cpu_sensor;
    bool known=false;
    for(int i=0;i<count;i++)if(panel_sensor_key(list[i].id)==chosen)known=true;
    sensor_gpu=gpu;
    sensor_layer=square_layer();
    lv_obj_set_style_bg_opa(sensor_layer,LV_OPA_90,0);
    lv_obj_add_event_cb(sensor_layer,sensor_outside,LV_EVENT_CLICKED,NULL);
    int high=SENSOR_TITLE_ROOM+(count+1)*SENSOR_ROW_STEP+SENSOR_BOX_END;
    lv_obj_t *box=panel(sensor_layer,20,(480-high)/2,440,high,CARD,true);
    lv_obj_remove_flag(box,LV_OBJ_FLAG_CLICKABLE);
    text_at(box,panel_text(gpu?TXT_GPU_TEMPERATURE:TXT_CPU_TEMPERATURE),20,18,400,&panel_font_20,TEXT);
    int automatic=!last_state_valid||!s->online?-1:gpu?s->gpu_temp:s->cpu_temp;
    sensor_keys[0]=0;
    sensor_row(box,0,SENSOR_TITLE_ROOM,panel_text(TXT_SENSOR_AUTO),automatic,!known);
    for(int i=0;i<count;i++)sensor_keys[i+1]=panel_sensor_key(list[i].id);
    for(int i=0;i<count;i++)
        sensor_row(box,i+1,SENSOR_TITLE_ROOM+(i+1)*SENSOR_ROW_STEP,list[i].name,
                   s->online?list[i].celsius:-1,known&&panel_sensor_key(list[i].id)==chosen);
}
static void cpu_tile_clicked(lv_event_t *e){(void)e;feedback();sensor_menu(false);}
/* A third of the card of the sensors, which is 460 wide: the processor
 * from 0, the card from 153 and its power from 306, with a line of 1 at
 * 153 and at 306. What stands in the card counts from inside its border,
 * one further in, so those lines are at 152 and 305 there, and each third
 * is SENSOR_FIELD-1 wide. See the card in panel_ui_create. */
#define SENSOR_FIELD PANEL_WIDE(153,310)
/* The card of the three, in the middle of the screen and under the band.
 * On the wide screen its edges are those of the cards above it. */
#define FOOT_W (3*SENSOR_FIELD+1)
#define FOOT_X ((PANEL_SCREEN_W-FOOT_W)/2)
#define FOOT_Y (BAND_Y+PAGE_H+PANEL_WIDE(16,12))
/* The wide screen has a higher card, with a bar under two of the
 * readings. */
#define FOOT_HIGH PANEL_WIDE(48,60)
/* The room on each side of the marks of the network and the battery. */
#define STATUS_PAD 12
/* From the sign of a third to its words. */
#define SENSOR_GAP 9
/* How wide a text is in a font. */
static int32_t text_width(const char *text,const lv_font_t *font)
{
    char whole[WHOLE_ROOM];
    lv_point_t size;
    text=panel_text_whole(text,whole,sizeof whole);
    lv_text_get_size(&size,text,font,0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
    return size.x;
}
/* The sign, the caption and the reading of the third that starts at
 * "from", as one block in the middle of the third. Returns the reading.
 *
 * Reported from the board: the readings stood at the left of their
 * thirds, and the rest of each third was empty.
 *
 * The block is as wide as the wider of the caption and "widest", a
 * reading as wide as the ones the third shows, and not as wide as the
 * reading of the moment. The digits of this font are not all of one
 * width, and a block that followed the reading would move its sign by
 * three pixels from 49 to 51 degrees. */
#ifdef PANEL_BOARD_P4
/* The wide screen has the room for one line in a third: the sign and the
 * caption on the left, the reading on the right, and the bar of the load
 * under them. */
#define SENSOR_SIDE 18
#define SENSOR_BAR_Y 44
#define SENSOR_BAR_HIGH 6
#define SENSOR_BAR_W (SENSOR_FIELD-1-2*SENSOR_SIDE)
static lv_obj_t *sensor_bars[2];
static lv_obj_t *sensor_bar(lv_obj_t *field,int from)
{
    lv_obj_t *track=panel(field,from+SENSOR_SIDE,SENSOR_BAR_Y,SENSOR_BAR_W,SENSOR_BAR_HIGH,EDGE,false);
    lv_obj_set_style_radius(track,LV_RADIUS_CIRCLE,0);
    lv_obj_remove_flag(track,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *bar=panel(track,0,0,0,SENSOR_BAR_HIGH,ACCENT,false);
    lv_obj_set_style_radius(bar,LV_RADIUS_CIRCLE,0);
    lv_obj_remove_flag(bar,LV_OBJ_FLAG_CLICKABLE);
    return bar;
}
/* A bar at the load in per cent, and empty for no reading. */
static void sensor_load(lv_obj_t *bar,int percent)
{
    if(!bar)return;
    percent=percent<0?0:percent>100?100:percent;
    bar_to(bar,SENSOR_BAR_W*percent/100);
}
#endif
static lv_obj_t *sensor_reading(lv_obj_t *field,int from,const lv_image_dsc_t *sign,
                                const char *caption,const char *widest,const char *first)
{
#ifdef PANEL_BOARD_P4
    (void)widest;
    lv_obj_remove_flag(icon(field,sign,from+SENSOR_SIDE,10,MUTED),LV_OBJ_FLAG_CLICKABLE);
    int32_t text=from+SENSOR_SIDE+(int32_t)sign->header.w+SENSOR_GAP,room=from+SENSOR_FIELD-1-SENSOR_SIDE-text;
    text_at(field,caption,text,15,room,&panel_font_14,MUTED);
    lv_obj_t *reading=reading_at(field,text,6,room,&panel_font_24,ACCENT_TEXT,&panel_font_16,LV_FLEX_ALIGN_END);
    set_reading(reading,first);
    return reading;
#else
    int32_t words=LV_MAX(text_width(caption,&panel_font_12),text_width(widest,&panel_font_18));
    int32_t x=from+(SENSOR_FIELD-1-(int32_t)sign->header.w-SENSOR_GAP-words)/2;
    int32_t text=x+(int32_t)sign->header.w+SENSOR_GAP,room=from+SENSOR_FIELD-1-text;
    lv_obj_remove_flag(icon(field,sign,x,12,MUTED),LV_OBJ_FLAG_CLICKABLE);
    text_at(field,caption,text,6,room,&panel_font_12,MUTED);
    return text_at(field,first,text,22,room,&panel_font_18,ACCENT_TEXT);
#endif
}
/* A part of that card that a tap opens a choice from: clear, and lit while
 * it is pressed. */
static lv_obj_t *sensor_field(lv_obj_t *card,int x,int w,lv_event_cb_t cb)
{
    lv_obj_t *f=lv_obj_create(card);lv_obj_remove_style_all(f);
    lv_obj_set_pos(f,x,0);lv_obj_set_size(f,w,FOOT_HIGH-2);
    lv_obj_remove_flag(f,LV_OBJ_FLAG_SCROLLABLE);
    /* 46 inside the border of its card, and the border takes the press
     * too: 48. */
    lv_obj_set_ext_click_area(f,1);
    lv_obj_set_style_radius(f,CARD_RADIUS-1,0);
    lv_obj_set_style_bg_color(f,lv_color_hex(BUTTON),LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(f,LV_OPA_COVER,LV_STATE_PRESSED);
    lv_obj_add_event_cb(f,cb,LV_EVENT_CLICKED,NULL);
    return f;
}
/* "Build 61 (1eec536)", out of the version "61-1eec536". */
static void say_version(char *out,size_t room,const char *version)
{
    if(!version[0]){snprintf(out,room,"--");return;}
    char number[16]="";
    size_t length=strcspn(version,"-");
    if(length>=sizeof number)length=sizeof number-1;
    memcpy(number,version,length);number[length]=0;
    const char *rest=version[length]=='-'?version+length+1:"";
    snprintf(out,room,panel_text(TXT_SELF_BUILD),number,rest[0]?rest:"--");
}
static void self_drop(void)
{
    self_screen=NULL;update_card=NULL;update_offered=NULL;update_note=NULL;update_button=NULL;
    for(int i=0;i<SELF_ROWS;i++)self_values[i]=NULL;
    /* The page went, so the count of the frames starts again: the next
     * visit shows the movement between the two. The touches the same way. */
    panel_frames_reset(&panel_frames);
    panel_taps_reset(&panel_taps);
}
static void self_forget(void)
{
    slide_out(self_screen);
    self_drop();
}
static void self_say(int row,const char *text)
{
    set_text(self_values[row],text&&text[0]?text:"--");
}
/* Millivolts as volts with two places, "3.98 V", and nothing for none. */
static void say_volts(char *out,size_t room,int mv)
{
    if(mv<0){out[0]=0;return;}
    int centivolts=(mv+5)/10;
    snprintf(out,room,"%d.%02d V",centivolts/100,centivolts%100);
}
static void say_milliamps(char *out,size_t room,int ma)
{
    if(ma<0)out[0]=0;
    else snprintf(out,room,"%d mA",ma);
}
/* The power chip in detail: the rows under the charge and the supply,
 * and the settings of the charger in a card of their own. */
static void self_detail_show(const panel_power_detail_t *d)
{
    char said[96];
    say_volts(said,sizeof said,d->vbat_mv);self_say(SELF_VBAT,said);
    self_say(SELF_PHASE,d->phase>=0&&d->phase<=5?panel_text((panel_text_id_t)(TXT_PHASE_TRICKLE+d->phase)):"");
    say_volts(said,sizeof said,d->vbus_mv);self_say(SELF_VBUS,said);
    say_volts(said,sizeof said,d->vsys_mv);self_say(SELF_VSYS,said);
    if(d->die_c!=PANEL_NO_DEGREES)snprintf(said,sizeof said,"%d °C",d->die_c);else said[0]=0;
    self_say(SELF_DIE,said);
    /* What holds the charge current down, and "nothing" for nothing:
     * a chip that answered says so as much as one that names a reason. */
    if(d->charge_ma<0)said[0]=0;
    else{
        const panel_text_id_t why[3]={TXT_HELD_HEAT,TXT_HELD_CURRENT,TXT_HELD_VOLTAGE};
        const bool held[3]={d->held_heat,d->held_current,d->held_voltage};
        said[0]=0;
        for(int i=0;i<3;i++){
            if(!held[i])continue;
            if(said[0])strncat(said,", ",sizeof said-strlen(said)-1);
            strncat(said,panel_text(why[i]),sizeof said-strlen(said)-1);
        }
        if(!said[0])snprintf(said,sizeof said,"%s",panel_text(TXT_HELD_NOTHING));
    }
    self_say(SELF_HELD,said);
    say_milliamps(said,sizeof said,d->charge_ma);self_say(SELF_CHARGE_MA,said);
    say_volts(said,sizeof said,d->charge_mv);self_say(SELF_CHARGE_MV,said);
    say_milliamps(said,sizeof said,d->input_ma);self_say(SELF_INPUT_MA,said);
}
static bool update_power_ok(const panel_state_t *s)
{
    bool on_battery=s->esp_supply==PANEL_SUPPLY_BATTERY&&!s->esp_cable;
    return !on_battery||s->esp_charging||s->esp_battery>=PANEL_UPDATE_LEAST_BATTERY;
}
static void self_show(const panel_state_t *s)
{
    if(!self_screen)return;
    const panel_self_t *self=&s->self;
    char said[64];
    say_version(said,sizeof said,self->version);self_say(SELF_VERSION,said);
    pc_uptime(said,sizeof said,(int32_t)self->uptime_s);self_say(SELF_UPTIME,said);
    unsigned psram_mb=(unsigned)(self->psram_free/1048576),
             psram_tenth=(unsigned)(self->psram_free%1048576*10/1048576);
    if(self->heap_least)
        snprintf(said,sizeof said,"%u KB (min %u KB), PSRAM %u.%u MB",(unsigned)(self->heap_free/1024),
                 (unsigned)(self->heap_least/1024),psram_mb,psram_tenth);
    else
        snprintf(said,sizeof said,"%u KB, PSRAM %u.%u MB",(unsigned)(self->heap_free/1024),
                 psram_mb,psram_tenth);
    self_say(SELF_MEMORY,self->heap_free?said:"");
    self_say(SELF_WIFI,self->ssid);
    if(self->rssi<0){snprintf(said,sizeof said,"%d dBm",self->rssi);self_say(SELF_SIGNAL,said);}
    else self_say(SELF_SIGNAL,"");
    self_say(SELF_IP,self->ip);
    self_say(SELF_MAC,self->mac);
    self_say(SELF_SERVER,self->server);
    if(s->esp_supply==PANEL_SUPPLY_BATTERY){
        snprintf(said,sizeof said,"%d %%%s",s->esp_battery,s->esp_charging?" " LV_SYMBOL_CHARGE:"");
        self_say(SELF_CHARGE,said);
    }else self_say(SELF_CHARGE,"");
    self_say(SELF_SUPPLY,s->esp_supply==PANEL_SUPPLY_UNKNOWN?""
             :s->esp_supply==PANEL_SUPPLY_CABLE?panel_text(TXT_SELF_CABLE)
             :s->esp_charging?panel_text(TXT_CHARGING)
             :s->esp_cable?panel_text(TXT_CHARGED)
             :panel_text(TXT_ON_BATTERY));
    self_detail_show(&s->esp_detail);
    /* The card of the update: there for an offer and for an update that
     * failed, and nowhere else. */
    const panel_update_t *update=&s->update;
    bool failed=update->phase==PANEL_UPDATE_FAILED;
    if(!update->offered[0]&&!failed){set_shown(update_card,false);return;}
    set_shown(update_card,true);
    say_version(said,sizeof said,update->offered);
    set_text(update_offered,update->offered[0]?said:"--");
    /* What stands in the way, or what went wrong the last time. The
     * battery first: it is the one somebody can change now. */
    bool power=update_power_ok(s);
    char note[128]="";
    uint32_t color=MUTED;
    if(!power)snprintf(note,sizeof note,"%s",panel_text(TXT_UPDATE_POWER));
    else if(failed&&update->failure!=TXT_UPDATE_POWER){
        snprintf(note,sizeof note,panel_text(TXT_UPDATE_FAILED),panel_text(update->failure));
        color=RED;
    }
    set_text(update_note,note);
    set_text_colour(update_note,color);
    bool can=s->online&&update->offered[0]&&power;
    if(can)lv_obj_remove_state(update_button,LV_STATE_DISABLED);
    else lv_obj_add_state(update_button,LV_STATE_DISABLED);
}
/* The frames in movement, read off the count itself and not off the state:
 * see the end of panel_state_t. Once, as the page opens. The page holds
 * the count while it is open, so the numbers stay as they are.
 *
 * Each time row is the mean, the 95th percentile and the most, and the
 * last row the share of the frames that took one, two, three, and four or
 * more frames of the panel. The line under the card says both. */
static void self_frames_show(void)
{
    panel_frame_stats_t frames;
    panel_frames_stats(&panel_frames,&frames);
    bool any=frames.frames>0;
    char said[64];
    snprintf(said,sizeof said,panel_text(TXT_SELF_FPS_SAID),frames.fps,(unsigned)frames.frames);
    self_say(SELF_FPS,any?said:"");
    snprintf(said,sizeof said,"%d / %d / %d ms",frames.interval_mean_ms,
             frames.interval_p95_ms,frames.interval_most_ms);
    self_say(SELF_INTERVAL,any?said:"");
    snprintf(said,sizeof said,"%d / %d / %d ms",frames.draw_mean_ms,
             frames.draw_p95_ms,frames.draw_most_ms);
    self_say(SELF_DRAW,any?said:"");
    snprintf(said,sizeof said,"%d / %d / %d ms",frames.wait_mean_ms,
             frames.wait_p95_ms,frames.wait_most_ms);
    self_say(SELF_WAIT,any?said:"");
    snprintf(said,sizeof said,"%d / %d / %d ms",frames.lead_mean_ms,
             frames.lead_p95_ms,frames.lead_most_ms);
    self_say(SELF_LEAD,any?said:"");
    const int *share=frames.periods_pct;
    snprintf(said,sizeof said,"%d / %d / %d / %d %%",share[0],share[1],share[2],share[3]);
    self_say(SELF_PERIODS,share[0]+share[1]+share[2]+share[3]?said:"");
}
/* The touches since the page was last closed, the same way, and the
 * thresholds of the controller, which the start of the panel read. */
static void self_taps_show(void)
{
    const panel_taps_t *t=&panel_taps;
    char said[64];
    bool any=t->presses>0;
    snprintf(said,sizeof said,panel_text(TXT_SELF_PRESSES_SAID),(unsigned)t->presses,
             (unsigned)t->taps,(unsigned)t->swipes);
    self_say(SELF_PRESSES,any?said:"");
    snprintf(said,sizeof said,"%u",(unsigned)t->lost);
    self_say(SELF_LOST,any?said:"");
    snprintf(said,sizeof said,"%u ms",(unsigned)t->shortest_ms);
    self_say(SELF_SHORTEST,any?said:"");
    snprintf(said,sizeof said,panel_text(TXT_SELF_LATE_SAID),(unsigned)t->late,(unsigned)t->longest_gap_ms);
    self_say(SELF_LATE,t->read_before?said:"");
    snprintf(said,sizeof said,"%d",t->weakest_ever);
    self_say(SELF_WEAKEST,t->weakest_ever>=0?said:"");
    snprintf(said,sizeof said,"%u",(unsigned)t->errors);
    self_say(SELF_ERRORS,t->read_before?said:"");
    const panel_taps_chip_t *chip=&panel_taps_chip;
    snprintf(said,sizeof said,panel_text(TXT_SELF_THRESHOLDS_SAID),chip->touch_level,chip->leave_level,
             chip->report_ms);
    self_say(SELF_THRESHOLDS,chip->known?said:"");
}
static void update_clicked(lv_event_t *e){(void)e;feedback();panel_ui_confirm(PANEL_UPDATE);}
static void self_close(lv_event_t *e){(void)e;feedback();self_forget();}
/* A card of the page, its title and a row for each of its rows. */
static lv_obj_t *self_card(lv_obj_t *column,panel_text_id_t title,const int *rows,int count,const panel_text_id_t *names)
{
    lv_obj_t *card=panel(column,0,0,440,PC_TITLE_ROOM+count*PC_ROW_STEP+PC_CARD_END,CARD,true);
    lv_obj_remove_flag(card,LV_OBJ_FLAG_CLICKABLE);
    text_at(card,panel_text(title),18,14,300,&panel_font_12,MUTED);
    int32_t high=lv_font_get_line_height(&panel_font_14);
    for(int i=0;i<count;i++){
        int y=PC_TITLE_ROOM+i*PC_ROW_STEP;
        lv_obj_t *name=text_at(card,panel_text(names[i]),18,y,PC_NAME_WIDTH,&panel_font_14,MUTED);
        lv_obj_set_height(name,high);
        self_values[rows[i]]=text_at(card,"--",PC_VALUE_X,y,PC_VALUE_WIDTH,&panel_font_14,TEXT);
        lv_obj_set_height(self_values[rows[i]],high);
        lv_obj_set_style_text_align(self_values[rows[i]],LV_TEXT_ALIGN_RIGHT,0);
    }
    return card;
}
/* A column of cards of the page, which grows with its cards. */
static lv_obj_t *self_column(int x)
{
    lv_obj_t *column=lv_obj_create(self_screen);
    lv_obj_remove_style_all(column);
    lv_obj_set_pos(column,x,PC_CARD_TOP);
    lv_obj_set_size(column,440,LV_SIZE_CONTENT);
    lv_obj_remove_flag(column,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(column,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(column,LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(column,PC_CARD_GAP,0);
    return column;
}
void panel_ui_self_open(void)
{
    if(self_screen||pc_screen||pads_screen||settings_screen||setup_screen||sensor_layer||look_layer
       ||profile_layer||alarm_clock_layer)return;
    self_screen=page_screen(SIDE_STEP);
    slide_ready(self_screen);
    button(self_screen,panel_text(TXT_BACK),12,8,112,44,self_close,0);
    text_at(self_screen,panel_text(TXT_SELF_TITLE),136,20,320,&panel_font_20,TEXT);
    head_line(self_screen);
    lv_obj_add_flag(self_screen,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(self_screen,LV_DIR_VER);
    lv_obj_set_scrollbar_mode(self_screen,LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_pad_bottom(self_screen,20,0);
    /* The wide screen holds the firmware and how the screen answers on the
     * left, and the network and the power on the right. */
    lv_obj_t *column=self_column(20);
#ifdef PANEL_BOARD_P4
    lv_obj_t *right=self_column(20+SIDE_STEP);
#else
    lv_obj_t *right=column;
#endif
    static const int firmware[]={SELF_VERSION,SELF_UPTIME,SELF_MEMORY};
    static const panel_text_id_t firmware_names[]={TXT_SELF_VERSION,TXT_PC_UPTIME,TXT_SELF_MEMORY};
    self_card(column,TXT_SELF_FIRMWARE,firmware,3,firmware_names);
    /* The update, under the firmware it replaces. */
    update_card=panel(column,0,0,440,UPDATE_CARD_HEIGHT,CARD,true);
    lv_obj_remove_flag(update_card,LV_OBJ_FLAG_CLICKABLE);
    text_at(update_card,panel_text(TXT_UPDATE),18,14,300,&panel_font_12,MUTED);
    lv_obj_t *name=text_at(update_card,panel_text(TXT_UPDATE_OFFERED),18,PC_TITLE_ROOM,PC_NAME_WIDTH,&panel_font_14,MUTED);
    lv_obj_set_height(name,lv_font_get_line_height(&panel_font_14));
    update_offered=text_at(update_card,"--",PC_VALUE_X,PC_TITLE_ROOM,PC_VALUE_WIDTH,&panel_font_14,ACCENT_TEXT);
    lv_obj_set_style_text_align(update_offered,LV_TEXT_ALIGN_RIGHT,0);
    update_note=text_at(update_card,"",18,PC_TITLE_ROOM+PC_ROW_STEP,404,&panel_font_14,MUTED);
    lv_label_set_long_mode(update_note,LV_LABEL_LONG_WRAP);
    update_button=button(update_card,panel_text(TXT_UPDATE_NOW),18,UPDATE_CARD_HEIGHT-58,404,44,update_clicked,0);
    lv_obj_set_style_bg_color(update_button,lv_color_hex(ACCENT),0);
    lv_obj_set_style_text_color(update_button,lv_color_hex(ON_ACCENT),0);
    lv_obj_add_flag(update_card,LV_OBJ_FLAG_HIDDEN);
    /* The frames in movement, with a line under the rows that says what
     * the numbers are and since when they count. The square screen has no
     * room for the wait on the first screen of the page, so the health
     * line alone gives its wait. */
#ifdef PANEL_BOARD_P4
    static const int motion[]={SELF_FPS,SELF_INTERVAL,SELF_DRAW,SELF_WAIT,SELF_LEAD,SELF_PERIODS};
    static const panel_text_id_t motion_names[]={TXT_SELF_FPS,TXT_SELF_INTERVAL,TXT_SELF_DRAW,
                                                 TXT_SELF_WAIT,TXT_SELF_LEAD,TXT_SELF_PERIODS};
#else
    static const int motion[]={SELF_FPS,SELF_INTERVAL,SELF_DRAW,SELF_LEAD,SELF_PERIODS};
    static const panel_text_id_t motion_names[]={TXT_SELF_FPS,TXT_SELF_INTERVAL,TXT_SELF_DRAW,
                                                 TXT_SELF_LEAD,TXT_SELF_PERIODS};
#endif
    int motion_rows=(int)(sizeof motion/sizeof *motion);
    lv_obj_t *motion_card=self_card(column,TXT_SELF_MOTION,motion,motion_rows,motion_names);
    int32_t note_top=PC_TITLE_ROOM+motion_rows*PC_ROW_STEP;
    lv_obj_t *note=text_at(motion_card,panel_text(TXT_SELF_MOTION_WHAT),18,note_top,404,&panel_font_12,MUTED);
    lv_label_set_long_mode(note,LV_LABEL_LONG_WRAP);
    lv_obj_set_height(motion_card,note_top+2*lv_font_get_line_height(&panel_font_12)+PC_CARD_END+4);
    /* The touches, under the frames: both say how the screen answers. */
    static const int touch[]={SELF_PRESSES,SELF_LOST,SELF_SHORTEST,SELF_LATE,SELF_WEAKEST,
                              SELF_ERRORS,SELF_THRESHOLDS};
    static const panel_text_id_t touch_names[]={TXT_SELF_PRESSES,TXT_SELF_LOST,TXT_SELF_SHORTEST,
        TXT_SELF_LATE,TXT_SELF_WEAKEST,TXT_SELF_READ_ERRORS,TXT_SELF_THRESHOLDS};
    lv_obj_t *touch_card=self_card(column,TXT_SELF_TOUCH,touch,7,touch_names);
    note_top=PC_TITLE_ROOM+7*PC_ROW_STEP;
    note=text_at(touch_card,panel_text(TXT_SELF_TOUCH_WHAT),18,note_top,404,&panel_font_12,MUTED);
    lv_label_set_long_mode(note,LV_LABEL_LONG_WRAP);
    lv_obj_set_height(touch_card,note_top+2*lv_font_get_line_height(&panel_font_12)+PC_CARD_END+4);
    static const int network[]={SELF_WIFI,SELF_SIGNAL,SELF_IP,SELF_MAC,SELF_SERVER};
    static const panel_text_id_t network_names[]={TXT_WIRELESS,TXT_SELF_SIGNAL,TXT_PC_IP,TXT_PC_MAC,TXT_SELF_SERVER};
    self_card(right,TXT_PC_NETWORK,network,5,network_names);
    static const int power[]={SELF_CHARGE,SELF_SUPPLY,SELF_VBAT,SELF_PHASE,
                              SELF_VBUS,SELF_VSYS,SELF_DIE,SELF_HELD};
    static const panel_text_id_t power_names[]={TXT_SELF_CHARGE,TXT_SELF_SUPPLY,
        TXT_SELF_VBAT,TXT_SELF_PHASE,TXT_SELF_VBUS,TXT_SELF_VSYS,TXT_SELF_DIE,TXT_SELF_HELD};
    self_card(right,TXT_SELF_POWER,power,8,power_names);
    /* What the charger is set to: the current and the voltage it charges
     * at, and the most it takes from the cable. */
    static const int charger[]={SELF_CHARGE_MA,SELF_CHARGE_MV,SELF_INPUT_MA};
    static const panel_text_id_t charger_names[]={TXT_SELF_CHARGE_MA,TXT_SELF_CHARGE_MV,TXT_SELF_INPUT_MA};
    self_card(right,TXT_SELF_CHARGER,charger,3,charger_names);
    /* What the page shows stays as it was while it is open: its own frames,
     * its scroll among them, are not the movement it reports. */
    panel_frames_hold(&panel_frames,true);
    self_frames_show();
    panel_taps_hold(&panel_taps,true);
    self_taps_show();
    if(last_state_valid)self_show(&last_state);
    slide_in(self_screen);
}
static void self_clicked(lv_event_t *e){(void)e;feedback();panel_ui_self_open();}
/* The screen of an update that writes, over everything, with its share
 * done. It stays until the restart; a failure takes it away and the page
 * of the panel says why. */
static void update_layer_show(const panel_state_t *s)
{
    bool busy=s->update.phase==PANEL_UPDATE_RUNNING||s->update.phase==PANEL_UPDATE_RESTARTING;
    if(!busy){
        if(update_layer){lv_obj_delete(update_layer);update_layer=NULL;}
        return;
    }
    if(!update_layer){
        update_layer=square_layer();
        lv_obj_t *box=panel(update_layer,20,140,440,200,CARD,true);
        lv_obj_remove_flag(box,LV_OBJ_FLAG_CLICKABLE);
        update_title=text_at(box,"",20,22,400,&panel_font_20,TEXT);
        lv_obj_t *track=panel(box,20,78,400,12,EDGE,false);
        lv_obj_set_style_radius(track,LV_RADIUS_CIRCLE,0);
        lv_obj_remove_flag(track,LV_OBJ_FLAG_CLICKABLE);
        update_bar=panel(track,0,0,0,12,ACCENT,false);
        lv_obj_set_style_radius(update_bar,LV_RADIUS_CIRCLE,0);
        lv_obj_remove_flag(update_bar,LV_OBJ_FLAG_CLICKABLE);
        update_percent=text_at(box,"",20,104,400,&panel_font_24,ACCENT_TEXT);
        update_hint=text_at(box,"",20,150,400,&panel_font_16,MUTED);
    }
    bool restarting=s->update.phase==PANEL_UPDATE_RESTARTING;
    int percent=s->update.percent<0?0:s->update.percent>100?100:s->update.percent;
    set_text(update_title,panel_text(TXT_UPDATE_RUNNING));
    lv_obj_set_width(update_bar,400*percent/100);
    set_textf(update_percent,"%d %%",percent);
    set_text(update_hint,panel_text(restarting?TXT_UPDATE_RESTART:TXT_UPDATE_KEEP_ON));
}
static void gpu_tile_clicked(lv_event_t *e){(void)e;feedback();sensor_menu(true);}
const char *panel_ui_where(void)
{
    if(setup_screen)return "the setup";
    if(overlay)return "a question";
    if(sensor_layer)return "a choice of sensor";
    if(profile_layer)return "the profile of the mirror";
    if(look_layer)return "the colour of the LED bar";
    if(alarm_clock_layer)return "the alarm clock";
    if(arrange_screen)return "the order of the pages";
    if(settings_screen)return "the settings";
    if(pads_screen)return "the controllers";
    if(pc_screen)return "the PC";
    if(update_layer)return "an update";
    if(self_screen)return "the panel";
    if(!band)return "no screen";
    /* The name is the one of the page and not of its place, which
     * somebody can change. See band_page. */
    static const char *const pages[PANEL_PAGES]={"the controls","the session",
                                                 "the game","the clock","the card",
                                                 "the LED bar","the CPU"};
    return pages[band_page()];
}

static void enable(lv_obj_t *o,bool on)
{
    if(!o)return;
    if(on)lv_obj_remove_state(o,LV_STATE_DISABLED);else lv_obj_add_state(o,LV_STATE_DISABLED);
}
/* The page of the LED bar: a card for each mode of the PC, with its
 * effect between two arrows.
 *
 * A tap shows the next effect at once, and the change goes to the PC
 * LED_WAIT_MS after the last tap. Each change starts the LED service of
 * the PC again, and somebody who steps through four effects to reach the
 * fifth means the fifth. The page shows the choice until the PC shows it
 * back. It goes back to the effect of the PC when the PC refuses the
 * change, and when no answer shows the change in LED_SHOWN_MS. */
#define LED_WAIT_MS 1500
#define LED_SHOWN_MS 20000
/* The two cards, one above the other with a gap of 8. The card of the
 * desktop has the button of the colour and the brightness under its arrows,
 * across the card as the button of SteamOS on the page of the CPU is, and
 * the card of Game Mode a line in that place. */
#define LED_DESKTOP_HIGH PANEL_WIDE(158,206)
#define LED_GAME_HIGH PANEL_WIDE(134,190)
#define LED_GAP PANEL_WIDE(8,12)
/* In each card: the line under the title, the row of the arrows, and the
 * note under them. The button of the colour has the place of the note of
 * the desktop. */
#define LED_LINE_Y PANEL_WIDE(40,52)
#define LED_ROW PANEL_WIDE(48,68)
#define LED_ROW_HIGH PANEL_WIDE(52,60)
#define LOOK_Y PANEL_WIDE(108,144)
#define LOOK_HIGH PANEL_WIDE(36,44)
/* In the button: the dot of the colour, and the room after it. */
#define LOOK_DOT 14
#define LOOK_GAP 8
/* Their layer: the title, the colours in three rows, and the brightness with
 * its slider and Done. */
#define LOOK_TOP 62
#define LOOK_COLOURS_ROOM (24+3*54+8)
#define LOOK_LEVEL_ROOM (62+44+16)
/* How long the reason for a refusal stays under the effect. */
#define LED_REFUSAL_MS 8000
typedef struct {
    lv_obj_t *now,*back,*next,*name,*note;
    /* The place of the effect somebody chose and the PC does not show
     * yet, or -1. sent: it went to main.c, at sent_at. */
    int wanted;
    bool sent;
    uint32_t sent_at;
    /* Why the PC did not take the last change, since refused_at. */
    bool refused;
    panel_text_id_t refusal;
    uint32_t refused_at;
} led_card_t;
static led_card_t led_cards[PANEL_LED_MODES];
static panel_led_cb_t led_send;
static lv_timer_t *led_timer;
/* A colour or a brightness of the desktop scenes that somebody chose and
 * the PC does not show yet, as for an effect: wanted is the place of the
 * colour, or the brightness from 0 to 255, and -1 for none. They go with
 * the effects, and a refusal of them goes on the card of the desktop. */
typedef struct { int wanted; bool sent; uint32_t sent_at; } led_pick_t;
static led_pick_t look_colour={.wanted=-1},look_level={.wanted=-1};
/* The button under the effect of the desktop, with the dot of the colour
 * and its words, and the colour the dot has: -1 for none yet. */
static lv_obj_t *look_button,*look_dot,*look_words;
static int32_t look_dot_rgb=-1;
/* The layer that chooses the two, over the whole screen as the choice of a
 * sensor is. It has the colours only for a scene in the desktop colour.
 * look_lit is what each colour shows: -1 for nothing yet, 0, 1 chosen. */
static lv_obj_t *look_slider,*look_value,*look_swatches[PANEL_LED_COLOURS];
static int8_t look_lit[PANEL_LED_COLOURS];
static bool look_with_colours;
/* The button of the profile of the mirror on each card, with its words.
 * It stands beside the name of the effect while that effect is the mirror,
 * and the name then makes room for it. A tap opens the menu of the
 * profiles, and the profile goes to the PC as a colour does. Each mode has
 * its own profile, and its own choice of it. */
static lv_obj_t *profile_buttons[PANEL_LED_MODES],*profile_words[PANEL_LED_MODES];
static led_pick_t profile_picks[PANEL_LED_MODES]={{.wanted=-1},{.wanted=-1}};
static bool profile_beside[PANEL_LED_MODES];
/* The card of the button that opened the menu: the menu sets the profile
 * of that mode. */
static panel_led_mode_t profile_card=PANEL_LED_GAME;
/* The name on each row of the menu, and what the row shows: -1 for
 * nothing yet, 0 dark, 1 lit. */
static lv_obj_t *profile_names[PANEL_LED_PROFILES];
static int8_t profile_lit[PANEL_LED_PROFILES];
#define PROFILE_X 224
#define PROFILE_WIDE 140
#define PROFILE_NAME_WIDE 120
/* The count of the answers to changes that the page has seen. */
static uint32_t led_replies_seen;
void panel_ui_led_use(panel_led_cb_t callback){led_send=callback;}
/* What the code of an answer to a change means to somebody at a page:
 * the page of the LED bar or of the CPU, which name their own module. */
static panel_text_id_t change_refusal(int code,panel_text_id_t no_module)
{
    switch(code){
    case 403:return TXT_CHANGE_NO_RULE;
    case 409:return TXT_CHANGE_BUSY;
    case 501:return no_module;
    default:return TXT_CHANGE_REFUSED;
    }
}
static void look_button_show(const panel_state_t *s,int index,bool show);
static void look_show(const panel_state_t *s);
static void profile_show(const panel_state_t *s,panel_led_mode_t m,bool show);
/* The line of the mirror on its card. */
static char mirror_note[96];
static void led_show(const panel_state_t *s)
{
    if(!led_cards[PANEL_LED_DESKTOP].name)return;
    /* An answer to a change: a refusal takes back each choice that went
     * with it. A choice made after it went is not in it, and stays. */
    if(s->led_replies!=led_replies_seen){
        led_replies_seen=s->led_replies;
        for(int m=0;m<PANEL_LED_MODES&&s->led_code!=200;m++){
            led_card_t *c=&led_cards[m];
            if(c->wanted<0||!c->sent)continue;
            c->wanted=-1;c->sent=false;
            c->refused=true;c->refusal=change_refusal(s->led_code,TXT_LED_NO_MODULE);c->refused_at=lv_tick_get();
        }
        /* Each choice that is no effect, and the card that says so. */
        struct { led_pick_t *pick; panel_led_mode_t card; } picks[]={
            {&look_colour,PANEL_LED_DESKTOP},{&look_level,PANEL_LED_DESKTOP},
            {&profile_picks[PANEL_LED_DESKTOP],PANEL_LED_DESKTOP},
            {&profile_picks[PANEL_LED_GAME],PANEL_LED_GAME}};
        for(size_t i=0;i<sizeof picks/sizeof picks[0]&&s->led_code!=200;i++){
            led_pick_t *pick=picks[i].pick;
            if(pick->wanted<0||!pick->sent)continue;
            pick->wanted=-1;pick->sent=false;
            led_card_t *c=&led_cards[picks[i].card];
            c->refused=true;c->refusal=change_refusal(s->led_code,TXT_LED_NO_MODULE);c->refused_at=lv_tick_get();
        }
    }
    /* A colour or a brightness shown by the PC, or not shown in time. */
    const char *colour=panel_led_colour(look_colour.wanted);
    if(look_colour.sent&&(!colour||strcmp(s->led_colour,colour)==0
                          ||lv_tick_elaps(look_colour.sent_at)>LED_SHOWN_MS)){look_colour.wanted=-1;look_colour.sent=false;}
    if(look_level.sent&&(s->led_brightness==look_level.wanted
                         ||lv_tick_elaps(look_level.sent_at)>LED_SHOWN_MS)){look_level.wanted=-1;look_level.sent=false;}
    for(int m=0;m<PANEL_LED_MODES;m++){
        led_pick_t *pick=&profile_picks[m];
        const char *profile=panel_led_profile(pick->wanted);
        if(pick->sent&&(!profile||strcmp(s->led_profile[m],profile)==0
                        ||lv_tick_elaps(pick->sent_at)>LED_SHOWN_MS)){pick->wanted=-1;pick->sent=false;}
    }
    bool usable=s->online&&s->led_here;
    for(int m=0;m<PANEL_LED_MODES;m++){
        led_card_t *c=&led_cards[m];
        const char *chosen=panel_led_key((panel_led_mode_t)m,c->wanted);
        /* Shown by the PC, or not shown in time: the choice is over. */
        if(c->sent&&(!chosen||strcmp(s->led_effect[m],chosen)==0
                     ||lv_tick_elaps(c->sent_at)>LED_SHOWN_MS)){c->wanted=-1;c->sent=false;}
        if(c->refused&&lv_tick_elaps(c->refused_at)>LED_REFUSAL_MS)c->refused=false;
        int index=c->wanted>=0?c->wanted:panel_led_find((panel_led_mode_t)m,s->led_effect[m]);
        /* A key of a later service has no name here, and shows as it is. */
        set_text(c->name,!usable?panel_text(TXT_LED_UNKNOWN)
                 :index>=0?panel_text(panel_led_name((panel_led_mode_t)m,index))
                 :s->led_effect[m][0]?s->led_effect[m]:panel_text(TXT_LED_UNKNOWN));
        enable(c->back,usable);enable(c->next,usable);
        /* The card of the mode the PC is in. A flag set or taken again
         * draws the label again, at each answer of the PC, so only a
         * change goes to LVGL. */
        bool now=s->online&&(m==PANEL_LED_GAME)==s->game_mode;
        if(now==lv_obj_has_flag(c->now,LV_OBJ_FLAG_HIDDEN)){
            if(now)lv_obj_remove_flag(c->now,LV_OBJ_FLAG_HIDDEN);else lv_obj_add_flag(c->now,LV_OBJ_FLAG_HIDDEN);
        }
        const char *note="";
        bool look=false;
        const char *key=panel_led_key((panel_led_mode_t)m,index);
        bool mirror=usable&&key&&strcmp(key,"mirror")==0;
        /* The capture serves the mode that the PC is in, so its line is on
         * that card alone. */
        bool here=(m==PANEL_LED_GAME)==s->game_mode;
        if(c->wanted>=0||(m==PANEL_LED_DESKTOP&&(look_colour.wanted>=0||look_level.wanted>=0))
           ||profile_picks[m].wanted>=0)
            note=panel_text(TXT_CHANGE_APPLYING);
        else if(c->refused)note=panel_text(c->refusal);
        else if(s->online&&!s->led_here){
            /* Once, on the first card: no LED module, or a service of the PC
             * that is older than this firmware and knows no page of this
             * kind. A firmware that comes before the update of the PC is
             * the usual way to get the second. */
            if(m==PANEL_LED_DESKTOP)note=panel_text(s->led_known?TXT_LED_NONE:TXT_PC_TOO_OLD);
        }
        else if(m==PANEL_LED_GAME){
            /* The mirror says what it does on the PC, so a person sees why
             * the bar does not follow the screen. */
            if(mirror&&here){
                panel_led_mirror_line(mirror_note,sizeof mirror_note,&s->led_mirror);
                note=mirror_note;
            }else note=panel_text(TXT_LED_GAME_WHAT);
        }
        /* On the desktop the line of the mirror stays until the mirror
         * runs, because a person has to allow the share of the screen
         * there. The button of the brightness then takes its place. */
        else if(mirror&&here&&s->led_mirror.state[0]&&strcmp(s->led_mirror.state,"running")!=0){
            panel_led_mirror_line(mirror_note,sizeof mirror_note,&s->led_mirror);
            note=mirror_note;
        }
        /* The button of the colour and the brightness takes the place of
         * the line, for a scene that uses them. A service that sends
         * neither keeps the line that says where the colour comes from. */
        else if(usable&&s->led_look&&panel_led_lit((panel_led_mode_t)m,index))look=true;
        else if(usable&&panel_led_coloured((panel_led_mode_t)m,index))note=panel_text(TXT_LED_COLOUR_WHAT);
        set_text(c->note,note);
        if(m==PANEL_LED_DESKTOP)look_button_show(s,index,look);
        /* The profile, for the mirror and from a service that has them. */
        profile_show(s,(panel_led_mode_t)m,mirror&&s->led_profile[m][0]);
    }
    look_show(s);
}
/* LED_WAIT_MS after the last tap: each choice that is new goes to main.c
 * in one change. A choice of the effect the PC has already is no change. */
static void led_due(lv_timer_t *timer)
{
    lv_timer_pause(timer);
    panel_led_change_t change={.brightness=-1};
    bool any=false;
    for(int m=0;m<PANEL_LED_MODES;m++){
        led_card_t *c=&led_cards[m];
        if(c->wanted<0||c->sent)continue;
        const char *chosen=panel_led_key((panel_led_mode_t)m,c->wanted);
        if(!chosen||(last_state_valid&&strcmp(last_state.led_effect[m],chosen)==0)){c->wanted=-1;continue;}
        snprintf(change.effect[m],sizeof change.effect[m],"%s",chosen);
        c->sent=true;c->sent_at=lv_tick_get();any=true;
    }
    /* The colour and the brightness, the same way. */
    if(look_colour.wanted>=0&&!look_colour.sent){
        const char *chosen=panel_led_colour(look_colour.wanted);
        if(!chosen||(last_state_valid&&strcmp(last_state.led_colour,chosen)==0))look_colour.wanted=-1;
        else{
            snprintf(change.colour,sizeof change.colour,"%s",chosen);
            look_colour.sent=true;look_colour.sent_at=lv_tick_get();any=true;
        }
    }
    if(look_level.wanted>=0&&!look_level.sent){
        if(last_state_valid&&last_state.led_brightness==look_level.wanted)look_level.wanted=-1;
        else{change.brightness=look_level.wanted;look_level.sent=true;look_level.sent_at=lv_tick_get();any=true;}
    }
    for(int m=0;m<PANEL_LED_MODES;m++){
        led_pick_t *pick=&profile_picks[m];
        if(pick->wanted<0||pick->sent)continue;
        const char *chosen=panel_led_profile(pick->wanted);
        if(!chosen||(last_state_valid&&strcmp(last_state.led_profile[m],chosen)==0))pick->wanted=-1;
        else{
            snprintf(change.profile[m],sizeof change.profile[m],"%s",chosen);
            pick->sent=true;pick->sent_at=lv_tick_get();any=true;
        }
    }
    if(any&&led_send)led_send(&change);
    if(last_state_valid)led_show(&last_state);
}
/* The wait after a choice of the page starts again. */
static void led_later(void)
{
    if(!led_timer)led_timer=lv_timer_create(led_due,LED_WAIT_MS,NULL);
    lv_timer_reset(led_timer);lv_timer_resume(led_timer);
}
static void led_step(lv_event_t *e)
{
    int data=(int)(intptr_t)lv_event_get_user_data(e);
    panel_led_mode_t m=(panel_led_mode_t)(data/2);
    if(!last_state_valid||!last_state.online||!last_state.led_here)return;
    feedback();
    led_card_t *c=&led_cards[m];
    int from=c->wanted>=0?c->wanted:panel_led_find(m,last_state.led_effect[m]);
    c->wanted=panel_led_step(m,from,data%2?1:-1);
    c->sent=false;c->refused=false;
    led_later();
    led_show(&last_state);
}
static void profile_close(void)
{
    if(!profile_layer)return;
    lv_obj_delete(profile_layer);profile_layer=NULL;
    for(int i=0;i<PANEL_LED_PROFILES;i++)profile_names[i]=NULL;
}
static void profile_outside(lv_event_t *e){(void)e;profile_close();}
/* The mark and the accent on the row of the profile at "index": the
 * choice, or the profile of the PC. */
static void profile_mark(int index)
{
    for(int i=0;profile_layer&&i<PANEL_LED_PROFILES;i++){
        int8_t lit=i==index;
        if(lit==profile_lit[i])continue;
        profile_lit[i]=lit;
        char said[48];
        snprintf(said,sizeof said,"%s%s",lit?LV_SYMBOL_OK "  ":"",panel_text(panel_led_profile_name(i)));
        set_text(profile_names[i],said);
        set_text_colour(profile_names[i],lit?PANEL_WIDE(ACCENT_TEXT,ON_TINT):TEXT);
#ifdef PANEL_BOARD_P4
        set_bg(lv_obj_get_parent(profile_names[i]),lit?TINT:BUTTON);
#endif
    }
}
/* A tap on a row chooses and closes the menu, and the choice goes after
 * LED_WAIT_MS with whatever else the page chose. The profile of the PC,
 * with no other on its way to it, is no change. Each status that shows a
 * PC that cannot take a profile closes the menu, so the menu that takes a
 * tap belongs to a PC that can. */
static void profile_chosen(lv_event_t *e)
{
    int row=(int)(intptr_t)lv_event_get_user_data(e);
    feedback();
    profile_close();
    led_pick_t *pick=&profile_picks[profile_card];
    if(!pick->sent&&row==panel_led_profile_find(last_state.led_profile[profile_card]))pick->wanted=-1;
    else{pick->wanted=row;pick->sent=false;led_later();}
    led_cards[profile_card].refused=false;
    led_show(&last_state);
}
/* The profiles from the top, each with what it does, and a mark on the
 * one that the button shows. A tap beside the rows closes the menu, as on
 * the menu of a sensor. */
static void profile_open(void)
{
    if(profile_layer||sensor_layer||look_layer||alarm_clock_layer||overlay||settings_screen||pads_screen||pc_screen
       ||self_screen||update_layer||setup_screen)return;
    int high=SENSOR_TITLE_ROOM+PANEL_LED_PROFILES*SENSOR_ROW_STEP+SENSOR_BOX_END;
    profile_layer=square_layer();
    lv_obj_set_style_bg_opa(profile_layer,LV_OPA_90,0);
    lv_obj_add_event_cb(profile_layer,profile_outside,LV_EVENT_CLICKED,NULL);
    lv_obj_t *box=panel(profile_layer,20,(480-high)/2,440,high,CARD,true);
    lv_obj_remove_flag(box,LV_OBJ_FLAG_CLICKABLE);
    text_at(box,panel_text(TXT_PROFILE_TITLE),20,18,400,&panel_font_20,TEXT);
    for(int i=0;i<PANEL_LED_PROFILES;i++){
        lv_obj_t *b=button(box,"",20,SENSOR_TITLE_ROOM+i*SENSOR_ROW_STEP,400,44,profile_chosen,i);
        profile_names[i]=text_at(b,"",14,12,150,&panel_font_16,TEXT);
        lv_obj_set_height(profile_names[i],lv_font_get_line_height(&panel_font_16));
        lv_obj_t *what=text_at(b,panel_text(panel_led_profile_what(i)),164,14,222,&panel_font_14,MUTED);
        lv_obj_set_height(what,lv_font_get_line_height(&panel_font_14));
        lv_obj_set_style_text_align(what,LV_TEXT_ALIGN_RIGHT,0);
        profile_lit[i]=-1;
    }
    const led_pick_t *pick=&profile_picks[profile_card];
    profile_mark(pick->wanted>=0?pick->wanted:panel_led_profile_find(last_state.led_profile[profile_card]));
}
/* The button shows only for a PC that can take a profile. */
static void profile_clicked(lv_event_t *e)
{
    profile_card=(panel_led_mode_t)(intptr_t)lv_event_get_user_data(e);
    feedback();
    profile_open();
}
static void profile_show(const panel_state_t *s,panel_led_mode_t m,bool show)
{
    if(!profile_buttons[m])return;
    if(show!=profile_beside[m]){
        profile_beside[m]=show;
        if(show)lv_obj_remove_flag(profile_buttons[m],LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(profile_buttons[m],LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_width(led_cards[m].name,show?PROFILE_NAME_WIDE:270);
    }
    /* A PC that goes, or an effect that is no mirror: the menu of this
     * card has nothing left to set. */
    if(!show){
        if(m==profile_card)profile_close();
        return;
    }
    /* A profile of a later service has no name here, and shows as it is. */
    int wanted=profile_picks[m].wanted;
    int index=wanted>=0?wanted:panel_led_profile_find(s->led_profile[m]);
    set_text(profile_words[m],index>=0?panel_text(panel_led_profile_name(index)):s->led_profile[m]);
    /* The open menu marks the profile of the card that opened it. */
    if(m==profile_card)profile_mark(index);
}
/* The effect that the card of the desktop shows: the choice, or the PC's. */
static int look_scene(const panel_state_t *s)
{
    const led_card_t *c=&led_cards[PANEL_LED_DESKTOP];
    return c->wanted>=0?c->wanted:panel_led_find(PANEL_LED_DESKTOP,s->led_effect[PANEL_LED_DESKTOP]);
}
/* The colour and the brightness that the page shows: the choice, or the
 * PC's. The colour is its place, or -1 for one that is not in the list. */
static int look_colour_shown(const panel_state_t *s)
{
    return look_colour.wanted>=0?look_colour.wanted:panel_led_colour_find(s->led_colour);
}
static int look_level_shown(const panel_state_t *s)
{
    return look_level.wanted>=0?look_level.wanted:s->led_brightness;
}
static void look_button_show(const panel_state_t *s,int index,bool show)
{
    if(!look_button)return;
    if(show==lv_obj_has_flag(look_button,LV_OBJ_FLAG_HIDDEN)){
        if(show)lv_obj_remove_flag(look_button,LV_OBJ_FLAG_HIDDEN);else lv_obj_add_flag(look_button,LV_OBJ_FLAG_HIDDEN);
    }
    if(!show)return;
    /* The colour and the brightness for a scene in the desktop colour, and
     * the brightness alone for one that makes its own colours. */
    bool coloured=panel_led_coloured(PANEL_LED_DESKTOP,index);
    int colour=look_colour_shown(s);
    int percent=panel_led_percent(look_level_shown(s));
    char said[48];
    if(coloured)snprintf(said,sizeof said,"%s • %d %%",panel_text(panel_led_colour_name(colour)),percent);
    else snprintf(said,sizeof said,"%s %d %%",panel_text(TXT_LED_BRIGHTNESS),percent);
    uint32_t rgb=0;
    bool dot=coloured&&panel_led_rgb(colour>=0?panel_led_colour(colour):s->led_colour,&rgb);
    int32_t dot_now=dot?(int32_t)rgb:-1;
    if(dot_now==look_dot_rgb&&strcmp(lv_label_get_text(look_words),said)==0)return;
    if(dot_now!=look_dot_rgb){
        if(dot){
            lv_obj_set_style_bg_color(look_dot,lv_color_hex(rgb),0);
            lv_obj_remove_flag(look_dot,LV_OBJ_FLAG_HIDDEN);
        }
        else lv_obj_add_flag(look_dot,LV_OBJ_FLAG_HIDDEN);
        look_dot_rgb=dot_now;
    }
    set_text(look_words,said);
    /* The dot and the words together in the middle of the button, which
     * is 428 wide inside its border. */
    int32_t from=(428-(dot?LOOK_DOT+LOOK_GAP:0)-text_width(said,&panel_font_16))/2;
    lv_obj_set_x(look_dot,from);
    lv_obj_set_x(look_words,from+(dot?LOOK_DOT+LOOK_GAP:0));
}
static void look_close(void)
{
    if(!look_layer)return;
    lv_obj_delete(look_layer);look_layer=NULL;look_slider=NULL;look_value=NULL;
    for(int i=0;i<PANEL_LED_COLOURS;i++)look_swatches[i]=NULL;
}
static void look_outside(lv_event_t *e){(void)e;look_close();}
static void look_done(lv_event_t *e){(void)e;feedback();look_close();}
static void look_show(const panel_state_t *s)
{
    if(!look_layer)return;
    /* A PC that goes, or a scene that takes another set of the two: the
     * layer has nothing left to set. */
    int index=look_scene(s);
    if(!s->online||!s->led_here||!s->led_look||!panel_led_lit(PANEL_LED_DESKTOP,index)
       ||panel_led_coloured(PANEL_LED_DESKTOP,index)!=look_with_colours){look_close();return;}
    int colour=look_colour_shown(s);
    for(int i=0;look_with_colours&&i<PANEL_LED_COLOURS;i++){
        int8_t lit=i==colour;
        if(lit==look_lit[i])continue;
        look_lit[i]=lit;
        /* An outline and not a wider border, which would move what the
         * button holds. */
        lv_obj_set_style_outline_width(look_swatches[i],lit?2:0,0);
    }
    /* Not under a finger that moves it. */
    if(lv_obj_has_state(look_slider,LV_STATE_PRESSED))return;
    int percent=panel_led_percent(look_level_shown(s));
    if(lv_slider_get_value(look_slider)!=percent)lv_slider_set_value(look_slider,percent,LV_ANIM_OFF);
    char said[16];
    snprintf(said,sizeof said,"%d %%",percent);
    set_text(look_value,said);
}
/* A tap on a colour and the release of the slider. Each status that shows
 * a PC that cannot take them closes the layer, so the layer that takes a
 * tap belongs to a PC that can. */
static void look_pick(lv_event_t *e)
{
    feedback();
    look_colour.wanted=(int)(intptr_t)lv_event_get_user_data(e);look_colour.sent=false;
    led_cards[PANEL_LED_DESKTOP].refused=false;
    led_later();
    led_show(&last_state);
}
static void look_slid(lv_event_t *e)
{
    int percent=lv_slider_get_value(look_slider);
    char said[16];
    snprintf(said,sizeof said,"%d %%",percent);
    set_text(look_value,said);
    if(lv_event_get_code(e)!=LV_EVENT_RELEASED)return;
    look_level.wanted=panel_led_brightness(percent);look_level.sent=false;
    led_cards[PANEL_LED_DESKTOP].refused=false;
    led_later();
    led_show(&last_state);
}
/* The colours from the top, three in a row, and the brightness under them.
 * A tap on a colour or the release of the slider chooses, and the choice
 * goes after LED_WAIT_MS with whatever else the page chose. Done, or a tap
 * beside the box, closes it. */
static void look_open(void)
{
    if(look_layer||sensor_layer||profile_layer||alarm_clock_layer||overlay||settings_screen||pads_screen||pc_screen
       ||self_screen||update_layer||setup_screen)return;
    int index=look_scene(&last_state);
    look_with_colours=panel_led_coloured(PANEL_LED_DESKTOP,index);
    int colours=look_with_colours?LOOK_COLOURS_ROOM:0;
    int high=LOOK_TOP+colours+LOOK_LEVEL_ROOM;
    look_layer=square_layer();
    lv_obj_set_style_bg_opa(look_layer,LV_OPA_90,0);
    lv_obj_add_event_cb(look_layer,look_outside,LV_EVENT_CLICKED,NULL);
    /* The box takes a tap of its own, so a tap beside the slider does not
     * close it. */
    lv_obj_t *box=panel(look_layer,20,(480-high)/2,440,high,CARD,true);
    text_at(box,panel_text(TXT_LED_DESKTOP),20,16,400,&panel_font_20,TEXT);
    line(box,20,50,398,1);
    for(int i=0;look_with_colours&&i<PANEL_LED_COLOURS;i++){
        if(i==0)text_at(box,panel_text(TXT_LED_COLOUR),20,LOOK_TOP,400,&panel_font_14,MUTED);
        lv_obj_t *b=button(box,"",20+(i%3)*136,LOOK_TOP+24+(i/3)*54,128,46,look_pick,i);
        lv_obj_set_style_outline_color(b,lv_color_hex(ACCENT_TEXT),0);
        lv_obj_set_style_outline_pad(b,1,0);
        uint32_t rgb=0;
        panel_led_rgb(panel_led_colour(i),&rgb);
        lv_obj_t *dot=panel(b,12,15,16,16,rgb,false);
        lv_obj_set_style_radius(dot,LV_RADIUS_CIRCLE,0);
        lv_obj_set_style_border_width(dot,1,0);lv_obj_set_style_border_color(dot,lv_color_hex(MUTED),0);
        lv_obj_remove_flag(dot,LV_OBJ_FLAG_CLICKABLE);
        lv_obj_t *name=text_at(b,panel_text(panel_led_colour_name(i)),36,
                               (46-lv_font_get_line_height(&panel_font_16))/2-1,86,&panel_font_16,TEXT);
        lv_obj_set_height(name,lv_font_get_line_height(&panel_font_16));
        look_swatches[i]=b;look_lit[i]=-1;
    }
    int y=LOOK_TOP+colours;
    text_at(box,panel_text(TXT_LED_BRIGHTNESS),20,y,280,&panel_font_14,MUTED);
    look_value=text_at(box,"",300,y,118,&panel_font_14,TEXT);
    lv_obj_set_style_text_align(look_value,LV_TEXT_ALIGN_RIGHT,0);
    look_slider=slider_with(box,29,y+34,0,100,panel_led_percent(look_level_shown(&last_state)),look_slid,0);
    button(box,panel_text(TXT_LED_DONE),149,y+62,140,44,look_done,0);
    look_show(&last_state);
}
/* The button shows only for a PC that can take the two. */
static void look_clicked(lv_event_t *e)
{
    (void)e;
    feedback();
    look_open();
}
/* The page of the CPU: a button for each profile, and under them what runs.
 *
 * A tap sends the profile at once: one tap is one choice, and nothing here
 * starts a service again. The button of the choice is lit until the status
 * shows the profile, and the page goes back to the profile of the PC when
 * the PC refuses it or no answer shows it in LED_SHOWN_MS, as the page of
 * the LED bar does. A profile that the PC does not offer is grey: a driver
 * with no preference has no power saving profile. See power.PROFILES. */
static lv_obj_t *cpu_buttons[PANEL_CPU_PROFILES],*cpu_running,*cpu_driver_line,*cpu_note;
/* What each button shows: -1 for nothing yet, 0 dark, 1 lit. */
static int8_t cpu_lit[PANEL_CPU_PROFILES];
static panel_cpu_cb_t cpu_send;
/* The profile somebody chose and the PC does not show yet, or -1, sent at
 * cpu_sent_at; and why the PC did not take the last one. */
static int cpu_wanted=-1;
static uint32_t cpu_sent_at,cpu_refused_at,cpu_replies_seen;
static bool cpu_refused;
static panel_text_id_t cpu_refusal;
void panel_ui_cpu_use(panel_cpu_cb_t callback){cpu_send=callback;}
static void cpu_show(const panel_state_t *s)
{
    if(!cpu_note)return;
    if(s->cpu_replies!=cpu_replies_seen){
        cpu_replies_seen=s->cpu_replies;
        if(s->cpu_code!=200&&cpu_wanted>=0){
            cpu_wanted=-1;
            cpu_refused=true;cpu_refusal=change_refusal(s->cpu_code,TXT_CPU_NO_MODULE);
            cpu_refused_at=lv_tick_get();
        }
    }
    int current=panel_cpu_find(s->cpu_profile);
    /* Shown by the PC, or not shown in time: the choice is over. */
    if(cpu_wanted>=0&&(cpu_wanted==current||lv_tick_elaps(cpu_sent_at)>LED_SHOWN_MS))cpu_wanted=-1;
    if(cpu_refused&&lv_tick_elaps(cpu_refused_at)>LED_REFUSAL_MS)cpu_refused=false;
    bool usable=s->online&&s->cpu_here;
    int selected=!usable?-1:cpu_wanted>=0?cpu_wanted:current;
    for(int p=0;p<PANEL_CPU_PROFILES;p++){
        enable(cpu_buttons[p],usable&&((s->cpu_offers>>p)&1));
        int8_t lit=p==selected;
        if(lit==cpu_lit[p])continue;
        cpu_lit[p]=lit;
        set_bg(cpu_buttons[p],lit?LIT_FACE:BUTTON);
        set_text_colour(cpu_buttons[p],lit?LIT_WORDS:TEXT);
    }
    char running[56];
    if(usable&&s->cpu_governor[0])
        snprintf(running,sizeof running,s->cpu_epp[0]?"%s / %s":"%s%s",s->cpu_governor,s->cpu_epp);
    else snprintf(running,sizeof running,"--");
    set_text(cpu_running,running);
    char driver[48]="";
    if(usable&&s->cpu_driver[0])snprintf(driver,sizeof driver,panel_text(TXT_CPU_DRIVER),s->cpu_driver);
    set_text(cpu_driver_line,driver);
    const char *note="";
    if(cpu_wanted>=0)note=panel_text(TXT_CHANGE_APPLYING);
    else if(cpu_refused)note=panel_text(cpu_refusal);
    else if(s->online&&!s->cpu_here)note=panel_text(s->cpu_known?TXT_CPU_NONE:TXT_PC_TOO_OLD);
    else if(usable&&current<0&&s->cpu_profile[0])note=panel_text(TXT_CPU_CUSTOM);
    set_text(cpu_note,note);
}
static void cpu_clicked(lv_event_t *e)
{
    int profile=(int)(intptr_t)lv_event_get_user_data(e);
    if(!last_state_valid||!last_state.online||!last_state.cpu_here
       ||!((last_state.cpu_offers>>profile)&1))return;
    feedback();
    cpu_refused=false;
    /* The profile the PC has already is no change. */
    if(cpu_wanted<0&&profile==panel_cpu_find(last_state.cpu_profile)){cpu_show(&last_state);return;}
    cpu_wanted=profile;cpu_sent_at=lv_tick_get();
    if(cpu_send)cpu_send(profile);
    cpu_show(&last_state);
}
/* The card of the profiles. The card of what runs fills the page under
 * it. */
#define CPU_HIGH PANEL_WIDE(170,226)
static void cpu_page(lv_obj_t *page)
{
    lv_obj_t *card=panel(page,10,0,460,CPU_HIGH,CARD,true);
    card_name(card,&icon_cpu,14,PANEL_WIDE(14,20),TXT_CPU_TITLE,52,PANEL_WIDE(16,21),380,&panel_font_14);
    line(card,14,PANEL_WIDE(44,52),432,1);
    /* The three from the least power to the most, side by side, and the way
     * back to SteamOS under them across the card. */
    for(int p=0;p<PANEL_CPU_STEAMOS;p++)
        cpu_buttons[p]=button(card,panel_text(panel_cpu_name(p)),14+p*146,PANEL_WIDE(56,68),138,
                              PANEL_WIDE(56,72),cpu_clicked,p);
    cpu_buttons[PANEL_CPU_STEAMOS]=button(card,panel_text(TXT_CPU_STEAMOS),14,PANEL_WIDE(120,154),430,
                                          PANEL_WIDE(40,52),cpu_clicked,PANEL_CPU_STEAMOS);
    lv_obj_set_style_text_font(cpu_buttons[PANEL_CPU_STEAMOS],&panel_font_14,0);
    lv_obj_set_ext_click_area(cpu_buttons[PANEL_CPU_STEAMOS],4);
    for(int p=0;p<PANEL_CPU_PROFILES;p++){cpu_lit[p]=-1;enable(cpu_buttons[p],false);}
    lv_obj_t *now=panel(page,10,CPU_HIGH+CARD_GAP,460,PAGE_H-CPU_HIGH-CARD_GAP,CARD,true);
#ifdef PANEL_BOARD_P4
    /* A sign and a line under the name, as the card above has. */
    card_name(now,&icon_zap,14,20,TXT_CPU_RUNNING,52,21,380,&panel_font_14);
    line(now,14,52,432,1);
#define CPU_NOW_X 52
#else
    text_at(now,panel_text(TXT_CPU_RUNNING),16,12,300,&panel_font_14,MUTED);
#define CPU_NOW_X 16
#endif
    cpu_running=text_at(now,"--",CPU_NOW_X,PANEL_WIDE(34,66),444-CPU_NOW_X,&panel_font_18,TEXT);
    cpu_driver_line=text_at(now,"",CPU_NOW_X,PANEL_WIDE(62,96),444-CPU_NOW_X,&panel_font_12,MUTED);
    cpu_note=text_at(now,"",CPU_NOW_X,PANEL_WIDE(88,120),444-CPU_NOW_X,&panel_font_12,MUTED);
}
/* One card of the page, "y" down the page. */
static void led_card(lv_obj_t *page,panel_led_mode_t m,int y)
{
    led_card_t *c=&led_cards[m];
    lv_obj_t *card=panel(page,10,y,460,m==PANEL_LED_DESKTOP?LED_DESKTOP_HIGH:LED_GAME_HIGH,CARD,true);
    card_name(card,m==PANEL_LED_GAME?&icon_gamepad_2:&icon_monitor,14,LED_LINE_Y-26,
              m==PANEL_LED_GAME?TXT_LED_GAME:TXT_LED_DESKTOP,52,LED_LINE_Y-PANEL_WIDE(24,25),290,&panel_font_14);
    c->now=text_at(card,panel_text(TXT_LED_NOW),346,LED_LINE_Y-24,100,&panel_font_14,ACCENT_TEXT);
    lv_obj_set_style_text_align(c->now,LV_TEXT_ALIGN_RIGHT,0);
    lv_obj_add_flag(c->now,LV_OBJ_FLAG_HIDDEN);
    line(card,14,LED_LINE_Y,432,1);
    c->back=button(card,LV_SYMBOL_LEFT,14,LED_ROW,72,LED_ROW_HIGH,led_step,m*2);
    c->next=button(card,LV_SYMBOL_RIGHT,372,LED_ROW,72,LED_ROW_HIGH,led_step,m*2+1);
    lv_obj_set_style_text_font(c->back,&panel_font_24,0);
    lv_obj_set_style_text_font(c->next,&panel_font_24,0);
    enable(c->back,false);enable(c->next,false);
    c->name=text_at(card,panel_text(TXT_LED_UNKNOWN),94,LED_ROW+(LED_ROW_HIGH-lv_font_get_line_height(&panel_font_24))/2,
                    270,&panel_font_24,TEXT);
    center_text(c->name);
    c->note=text_at(card,"",14,m==PANEL_LED_DESKTOP?PANEL_WIDE(118,158):PANEL_WIDE(108,154),430,&panel_font_12,MUTED);
    center_text(c->note);
    /* Hidden until the mirror. profile_show sets what it holds. */
    profile_buttons[m]=button(card,"",PROFILE_X,LED_ROW,PROFILE_WIDE,LED_ROW_HIGH,profile_clicked,m);
    lv_obj_add_flag(profile_buttons[m],LV_OBJ_FLAG_HIDDEN);
    profile_words[m]=text_at(profile_buttons[m],"",0,(LED_ROW_HIGH-2-lv_font_get_line_height(&panel_font_16))/2,
                             PROFILE_WIDE-2,&panel_font_16,TEXT);
    center_text(profile_words[m]);
    profile_beside[m]=false;
    if(m==PANEL_LED_GAME)return;
    /* Hidden until a scene that uses it. look_button_show sets what it holds,
     * and where. */
    look_button=button(card,"",14,LOOK_Y,430,LOOK_HIGH,look_clicked,0);
    lv_obj_set_ext_click_area(look_button,6);
    lv_obj_add_flag(look_button,LV_OBJ_FLAG_HIDDEN);
    look_dot=panel(look_button,0,(LOOK_HIGH-2-LOOK_DOT)/2,LOOK_DOT,LOOK_DOT,TEXT,false);
    lv_obj_set_style_radius(look_dot,LV_RADIUS_CIRCLE,0);
    lv_obj_set_style_border_width(look_dot,1,0);lv_obj_set_style_border_color(look_dot,lv_color_hex(MUTED),0);
    lv_obj_remove_flag(look_dot,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(look_dot,LV_OBJ_FLAG_HIDDEN);
    look_words=text_at(look_button,"",0,(LOOK_HIGH-2-lv_font_get_line_height(&panel_font_16))/2,
                       LV_SIZE_CONTENT,&panel_font_16,TEXT);
    look_dot_rgb=-1;
}
/* What the timer shows: what is left in minutes and seconds, a second
 * rounded up, so a timer of five minutes starts at 05:00 and reaches 00:00
 * as it goes off. + and - stay usable while it is idle or paused, and the
 * start turns into a pause while it runs. */
static void timer_show(void)
{
    if(!timer_value)return;
    uint32_t left=panel_timer_left_ms(&timer,lv_tick_get());
    unsigned seconds=(unsigned)((left+999u)/1000u);
    char text[16];
    snprintf(text,sizeof text,"%02u:%02u",seconds/60u,seconds%60u);
    set_text(timer_value,text);
    bool still=timer.phase==PANEL_TIMER_IDLE||timer.phase==PANEL_TIMER_PAUSED;
    enable(timer_minus,still&&left>0);
    enable(timer_plus,still&&left<(uint32_t)PANEL_TIMER_MAX_MIN*60u*1000u);
    enable(timer_go,timer.phase==PANEL_TIMER_RUNNING||(still&&left>0));
    set_text(timer_go_label,panel_text(timer.phase==PANEL_TIMER_RUNNING?TXT_PAUSE:TXT_START));
    enable(timer_reset,timer.phase!=PANEL_TIMER_IDLE||left>0);
}
/* + and -, a tap and a press that is held. A tap is SHORT_CLICKED, which
 * LVGL sends only for a press that did not turn long, so the release of a
 * held press adds nothing. CLICKED comes after both and is left alone. */
static void timer_step(lv_event_t *e)
{
    lv_event_code_t code=lv_event_get_code(e);
    int sign=(int)(intptr_t)lv_event_get_user_data(e);
    int minutes=0;
    if(code==LV_EVENT_SHORT_CLICKED)minutes=PANEL_TIMER_TAP_MIN;
    else if(code==LV_EVENT_LONG_PRESSED){
        minutes=PANEL_TIMER_HOLD_MIN;hold_counted=lv_tick_get();
    }else if(code==LV_EVENT_LONG_PRESSED_REPEAT&&lv_tick_elaps(hold_counted)>=TIMER_HOLD_EVERY_MS){
        minutes=PANEL_TIMER_HOLD_MIN;hold_counted=lv_tick_get();
    }
    if(minutes&&panel_timer_adjust(&timer,sign*minutes)){feedback();timer_show();}
}
static void timer_go_clicked(lv_event_t *e)
{
    (void)e;
    uint32_t now=lv_tick_get();
    if(timer.phase==PANEL_TIMER_RUNNING)panel_timer_pause(&timer,now);
    else panel_timer_start(&timer,now);
    feedback();timer_show();
}
static void timer_reset_clicked(lv_event_t *e){(void)e;panel_timer_reset(&timer);feedback();timer_show();}
static void alarm_hide(void){if(alarm_layer){lv_obj_delete(alarm_layer);alarm_layer=NULL;}}
static void alarm_clicked(lv_event_t *e){(void)e;panel_ui_timer_stop();}
/* Over everything else on the screen, the settings and a question too,
 * because the timer that rings may not be the page somebody is on. A tap
 * anywhere on it stops it, and so does the button of the panel: see
 * ui_tick in main.c. */
static void alarm_show(void)
{
    if(alarm_layer)return;
    alarm_layer=square_layer();
    lv_obj_set_style_bg_opa(alarm_layer,LV_OPA_90,0);
    lv_obj_add_event_cb(alarm_layer,alarm_clicked,LV_EVENT_CLICKED,NULL);
    /* The card takes no press of its own, so a press on it reaches the
     * layer under it. */
    lv_obj_t *box=panel(alarm_layer,20,112,440,256,CARD,true);
    lv_obj_remove_flag(box,LV_OBJ_FLAG_CLICKABLE);
    center_text(text_at(box,panel_text(TXT_TIMER),20,26,400,&panel_font_20,MUTED));
    center_text(text_at(box,panel_text(TXT_TIME_UP),20,64,400,&panel_font_32,TEXT));
    lv_obj_t *stop=button(box,panel_text(TXT_STOP),70,152,300,72,alarm_clicked,0);
    lv_obj_set_style_bg_color(stop,lv_color_hex(ACCENT),0);
    lv_obj_set_style_text_color(stop,lv_color_hex(ON_ACCENT),0);
    lv_obj_set_style_text_font(stop,&panel_font_24,0);
}
panel_timer_news_t panel_ui_timer_tick(void)
{
    panel_timer_news_t news=panel_timer_tick(&timer,lv_tick_get());
    if(news.went_off)alarm_show();
    if(news.gave_up)alarm_hide();
    timer_show();
    return news;
}
bool panel_ui_timer_stop(void)
{
    if(!panel_timer_stop(&timer))return false;
    alarm_hide();
    timer_show();
    return true;
}
bool panel_ui_timer_ringing(void){return timer.phase==PANEL_TIMER_RINGING;}
int panel_ui_alarm_volume(void)
{
    return local.sound_volume>ALARM_LEAST_VOLUME?local.sound_volume:ALARM_LEAST_VOLUME;
}
/* The alarm clock of the fourth page. See panel_alarm.h.
 *
 * The alarm and its state outlive a new screen, as the timer does: a new
 * language rings on. The button on the clock card opens the layer that
 * sets it, and the button is in the accent colour while an alarm is set. */
static panel_alarm_t alarm_clock;
static bool alarm_clock_ready;
/* The local time of the last tick, from main.c. */
static panel_alarm_clock_t alarm_clock_now;
/* The setting as NVS holds it, so that only a change goes there. */
static uint32_t alarm_clock_stored;
/* A snooze by a touch that main.c did not take yet. */
static bool alarm_clock_snoozed;
/* What the layer shows, until it closes. */
static panel_alarm_set_t alarm_clock_draft;
/* The layer: the box, the two wheels of the time and the colon between
 * them, a button for each day, a line that says when it rings, and Done. */
#define ALARM_BOX_HIGH 384
#define ALARM_ROLLER_TOP 68
#define ALARM_ROLLER_WIDTH 120
#define ALARM_ROLLER_SPACE 10
#define ALARM_COLON_WIDTH 40
#define ALARM_ROLLER_X ((440-2*ALARM_ROLLER_WIDTH-ALARM_COLON_WIDTH)/2)
#define ALARM_DAYS_TOP 220
#define ALARM_DAY_WIDTH 56
#define ALARM_DAY_GAP 4
#define ALARM_DAY_X ((440-PANEL_ALARM_DAYS*ALARM_DAY_WIDTH-(PANEL_ALARM_DAYS-1)*ALARM_DAY_GAP)/2)
#define ALARM_STATUS_TOP 276
#define ALARM_BUTTONS_TOP 312
/* The button on the clock card, in its top right corner. */
#define ALARM_BUTTON_SIZE 52
static void alarm_clock_store(void)
{
    uint32_t packed=panel_alarm_pack(alarm_clock.set);
    if(packed==alarm_clock_stored)return;
    alarm_clock_stored=packed;local.alarm=packed;
    if(save_setting)save_setting(PANEL_ALARM,(int)packed,true);
}
static void alarm_clock_mark(void)
{
    if(!alarm_clock_icon)return;
    bool set=alarm_clock.set.on||alarm_clock.phase!=PANEL_ALARM_WAITING;
    lv_obj_set_style_image_recolor(alarm_clock_icon,lv_color_hex(set?ACCENT_TEXT:MUTED),0);
}
/* "Mo 07:00": the short name of the day, and the time. */
static void alarm_clock_when(char *out,size_t room,panel_alarm_next_t next)
{
    if(!room)return;
    out[0]=0;
    if(!next.due)return;
    snprintf(out,room,"%s %02d:%02d",
             panel_text((panel_text_id_t)(TXT_SUNDAY_SHORT+next.weekday%7)),next.hour,next.minute);
}
void panel_ui_alarm_clock_next(char *out,size_t room)
{
    alarm_clock_when(out,room,panel_alarm_next(&alarm_clock,&alarm_clock_now,lv_tick_get()));
}
static void alarm_clock_ring_hide(void)
{
    if(!alarm_clock_ring_layer)return;
    lv_obj_delete(alarm_clock_ring_layer);alarm_clock_ring_layer=NULL;
}
bool panel_ui_alarm_clock_snooze(void)
{
    if(!panel_alarm_snooze(&alarm_clock,lv_tick_get()))return false;
    alarm_clock_ring_hide();alarm_clock_mark();
    return true;
}
static void alarm_clock_snooze_touched(lv_event_t *e){(void)e;if(panel_ui_alarm_clock_snooze())alarm_clock_snoozed=true;}
static void alarm_clock_off_touched(lv_event_t *e)
{
    (void)e;
    if(!panel_alarm_off(&alarm_clock))return;
    alarm_clock_ring_hide();alarm_clock_store();alarm_clock_mark();
}
/* Over everything else on the screen, as the ring of the timer is. A tap
 * anywhere on it is a snooze, and so is a key: see ui_tick in main.c. Off
 * is the one button that ends it, so a hand that gropes for the panel in
 * the dark does not switch the alarm off by chance. */
static void alarm_clock_ring_show(void)
{
    if(alarm_clock_ring_layer)return;
    alarm_clock_ring_layer=square_layer();
    lv_obj_set_style_bg_opa(alarm_clock_ring_layer,LV_OPA_90,0);
    lv_obj_add_event_cb(alarm_clock_ring_layer,alarm_clock_snooze_touched,LV_EVENT_CLICKED,NULL);
    /* The card takes no press of its own, so a press on it reaches the
     * layer under it. */
    lv_obj_t *box=panel(alarm_clock_ring_layer,20,96,440,288,CARD,true);
    lv_obj_remove_flag(box,LV_OBJ_FLAG_CLICKABLE);
    center_text(text_at(box,panel_text(TXT_ALARM),20,22,400,&panel_font_20,MUTED));
    char time[8];
    snprintf(time,sizeof time,"%02d:%02d",alarm_clock.set.hour%24,alarm_clock.set.minute%60);
    center_text(text_at(box,time,20,54,400,&panel_count_font,TEXT));
    lv_obj_t *snooze=button(box,panel_text(TXT_SNOOZE),20,148,400,64,alarm_clock_snooze_touched,0);
    lv_obj_set_style_bg_color(snooze,lv_color_hex(ACCENT),0);
    lv_obj_set_style_text_color(snooze,lv_color_hex(ON_ACCENT),0);
    lv_obj_set_style_text_font(snooze,&panel_font_24,0);
    lv_obj_t *off=button(box,panel_text(TXT_ALARM_OFF),20,224,400,48,alarm_clock_off_touched,0);
    lv_obj_set_style_text_font(off,&panel_font_20,0);
}
panel_alarm_news_t panel_ui_alarm_clock_tick(const panel_alarm_clock_t *now)
{
    alarm_clock_now=*now;
    panel_alarm_news_t news=panel_alarm_tick(&alarm_clock,now,lv_tick_get());
    if(news.went_off){alarm_clock_ring_show();alarm_clock_mark();}
    if(news.gave_up){alarm_clock_ring_hide();alarm_clock_store();alarm_clock_mark();}
    return news;
}
bool panel_ui_alarm_clock_ringing(void){return alarm_clock.phase==PANEL_ALARM_RINGING;}
bool panel_ui_alarm_clock_take_snooze(void)
{
    bool snoozed=alarm_clock_snoozed;
    alarm_clock_snoozed=false;
    return snoozed;
}
/* The line under the days: when the alarm rings once the layer closes,
 * with what the layer shows now. */
static void alarm_clock_status_show(void)
{
    if(!alarm_clock_status)return;
    char when[24],text[64]="";
    if(!alarm_clock_now.known)snprintf(text,sizeof text,"%s",panel_text(TXT_CLOCK_UNSET));
    else{
        panel_alarm_t after=alarm_clock;
        if(panel_alarm_pack(alarm_clock_draft)!=panel_alarm_pack(alarm_clock.set))
            panel_alarm_change(&after,alarm_clock_draft,&alarm_clock_now);
        panel_alarm_next_t next=panel_alarm_next(&after,&alarm_clock_now,lv_tick_get());
        alarm_clock_when(when,sizeof when,next);
        if(next.due)snprintf(text,sizeof text,
                             panel_text(after.phase==PANEL_ALARM_SNOOZING?TXT_ALARM_SNOOZED:TXT_ALARM_RINGS),
                             when);
    }
    set_text(alarm_clock_status,text);
}
static void alarm_clock_draft_show(void)
{
    if(alarm_clock_switch){
        if(alarm_clock_draft.on)lv_obj_add_state(alarm_clock_switch,LV_STATE_CHECKED);
        else lv_obj_remove_state(alarm_clock_switch,LV_STATE_CHECKED);
    }
    for(int i=0;i<PANEL_ALARM_DAYS;i++){
        if(!alarm_clock_days[i])continue;
        if(alarm_clock_draft.days>>i&1)lv_obj_add_state(alarm_clock_days[i],LV_STATE_CHECKED);
        else lv_obj_remove_state(alarm_clock_days[i],LV_STATE_CHECKED);
    }
    alarm_clock_status_show();
}
static void alarm_clock_switched(lv_event_t *e)
{
    lv_obj_t *sw=lv_event_get_target(e);
    alarm_clock_draft.on=lv_obj_has_state(sw,LV_STATE_CHECKED);
    feedback();alarm_clock_status_show();
}
/* A new time or a new day switches the alarm on: that is what somebody
 * who sets one wants. */
static void alarm_clock_rolled(lv_event_t *e)
{
    lv_obj_t *roller=lv_event_get_target(e);
    uint8_t value=(uint8_t)lv_roller_get_selected(roller);
    if(roller==alarm_clock_hours)alarm_clock_draft.hour=value;
    else alarm_clock_draft.minute=value;
    alarm_clock_draft.on=true;
    alarm_clock_draft_show();
}
static void alarm_clock_day_clicked(lv_event_t *e)
{
    int day=(int)(intptr_t)lv_event_get_user_data(e);
    alarm_clock_draft.days^=(uint8_t)(1u<<day);
    alarm_clock_draft.on=true;
    feedback();alarm_clock_draft_show();
}
static void alarm_clock_forget(void)
{
    alarm_clock_layer=NULL;alarm_clock_switch=NULL;alarm_clock_hours=NULL;
    alarm_clock_minutes=NULL;alarm_clock_status=NULL;
    for(int i=0;i<PANEL_ALARM_DAYS;i++)alarm_clock_days[i]=NULL;
}
/* Done, a tap beside the box and the home key all close the layer, and
 * each sets what it shows. A layer that changed nothing leaves a snooze
 * that runs alone. */
static void alarm_clock_close(void)
{
    if(!alarm_clock_layer)return;
    if(panel_alarm_pack(alarm_clock_draft)!=panel_alarm_pack(alarm_clock.set)){
        panel_alarm_change(&alarm_clock,alarm_clock_draft,&alarm_clock_now);
        alarm_clock_store();alarm_clock_mark();
    }
    lv_obj_delete(alarm_clock_layer);alarm_clock_forget();
}
static void alarm_clock_outside(lv_event_t *e){(void)e;alarm_clock_close();}
static void alarm_clock_done(lv_event_t *e){(void)e;feedback();alarm_clock_close();}
static void alarm_clock_end_snooze(lv_event_t *e)
{
    (void)e;
    feedback();
    bool edited=panel_alarm_pack(alarm_clock_draft)!=panel_alarm_pack(alarm_clock.set);
    if(panel_alarm_off(&alarm_clock)){alarm_clock_store();alarm_clock_mark();}
    /* An alarm with no day switched itself off just now. A layer that
     * changed nothing follows it, or the close switches it on again. */
    if(!edited)alarm_clock_draft=alarm_clock.set;
    alarm_clock_close();
}
/* A wheel of two digit numbers, from nought to count less one, that turns
 * round from the last to the first. */
static lv_obj_t *alarm_clock_roller(lv_obj_t *box,int x,int count,int selected)
{
    char options[60*3+1];
    size_t at=0;
    for(int i=0;i<count&&at<sizeof options;i++)
        at+=(size_t)snprintf(options+at,sizeof options-at,i?"\n%02d":"%02d",i);
    lv_obj_t *r=lv_roller_create(box);
    lv_obj_set_style_text_font(r,&panel_font_32,0);
    lv_obj_set_style_text_font(r,&panel_font_32,LV_PART_SELECTED);
    lv_obj_set_style_text_line_space(r,ALARM_ROLLER_SPACE,0);
    lv_obj_set_style_text_align(r,LV_TEXT_ALIGN_CENTER,0);
    lv_obj_set_style_text_color(r,lv_color_hex(MUTED),0);
    lv_obj_set_style_bg_color(r,lv_color_hex(BUTTON),0);
    lv_obj_set_style_border_width(r,1,0);lv_obj_set_style_border_color(r,lv_color_hex(EDGE),0);
    lv_obj_set_style_border_opa(r,EDGE_OPA,0);
    lv_obj_set_style_radius(r,6,0);
    lv_obj_set_style_bg_color(r,lv_color_hex(LIT_FACE),LV_PART_SELECTED);
    lv_obj_set_style_bg_opa(r,LV_OPA_COVER,LV_PART_SELECTED);
    lv_obj_set_style_text_color(r,lv_color_hex(LIT_WORDS),LV_PART_SELECTED);
    lv_roller_set_options(r,options,LV_ROLLER_MODE_INFINITE);
    lv_roller_set_visible_row_count(r,3);
    lv_obj_set_pos(r,x,ALARM_ROLLER_TOP);lv_obj_set_width(r,ALARM_ROLLER_WIDTH);
    lv_roller_set_selected(r,(uint32_t)selected,LV_ANIM_OFF);
    lv_obj_add_event_cb(r,alarm_clock_rolled,LV_EVENT_VALUE_CHANGED,NULL);
    return r;
}
/* The layer that sets the alarm: on or off, the time on two wheels, and
 * the days. No day is one ring, and the alarm then switches itself off.
 * The line under the days says when it rings. Nothing is set until the
 * layer closes. */
static void alarm_clock_open(lv_event_t *e)
{
    (void)e;
    if(alarm_clock_layer||alarm_clock_ring_layer||alarm_layer||look_layer||sensor_layer||profile_layer||overlay
       ||settings_screen||pads_screen||pc_screen||self_screen||update_layer||setup_screen)return;
    feedback();
    alarm_clock_draft=alarm_clock.set;
    alarm_clock_layer=square_layer();
    lv_obj_set_style_bg_opa(alarm_clock_layer,LV_OPA_90,0);
    lv_obj_add_event_cb(alarm_clock_layer,alarm_clock_outside,LV_EVENT_CLICKED,NULL);
    /* The box takes a tap of its own, so a tap beside a wheel does not
     * close the layer. */
    lv_obj_t *box=panel(alarm_clock_layer,20,(480-ALARM_BOX_HIGH)/2,440,ALARM_BOX_HIGH,CARD,true);
    text_at(box,panel_text(TXT_ALARM_TITLE),20,18,300,&panel_font_20,TEXT);
    alarm_clock_switch=switch_at(box,362,14,alarm_clock_draft.on,alarm_clock_switched);
    line(box,20,56,398,1);
    alarm_clock_hours=alarm_clock_roller(box,ALARM_ROLLER_X,24,alarm_clock_draft.hour);
    alarm_clock_minutes=alarm_clock_roller(box,ALARM_ROLLER_X+ALARM_ROLLER_WIDTH+ALARM_COLON_WIDTH,
                                           60,alarm_clock_draft.minute);
    lv_obj_update_layout(box);
    int32_t middle=ALARM_ROLLER_TOP+lv_obj_get_height(alarm_clock_hours)/2;
    center_text(text_at(box,":",ALARM_ROLLER_X+ALARM_ROLLER_WIDTH,
                        middle-lv_font_get_line_height(&panel_font_32)/2,ALARM_COLON_WIDTH,
                        &panel_font_32,TEXT));
    /* Monday first, as a calendar of this country has it. */
    static const panel_text_id_t names[PANEL_ALARM_DAYS]={TXT_MONDAY_SHORT,TXT_TUESDAY_SHORT,
        TXT_WEDNESDAY_SHORT,TXT_THURSDAY_SHORT,TXT_FRIDAY_SHORT,TXT_SATURDAY_SHORT,TXT_SUNDAY_SHORT};
    for(int i=0;i<PANEL_ALARM_DAYS;i++){
        lv_obj_t *b=button(box,panel_text(names[i]),ALARM_DAY_X+i*(ALARM_DAY_WIDTH+ALARM_DAY_GAP),
                           ALARM_DAYS_TOP,ALARM_DAY_WIDTH,44,alarm_clock_day_clicked,i);
        lv_obj_set_style_bg_color(b,lv_color_hex(LIT_FACE),LV_STATE_CHECKED);
        lv_obj_set_style_text_color(b,lv_color_hex(LIT_WORDS),LV_STATE_CHECKED);
        alarm_clock_days[i]=b;
    }
    alarm_clock_status=text_at(box,"",20,ALARM_STATUS_TOP,400,&panel_font_16,MUTED);
    center_text(alarm_clock_status);
    lv_obj_t *done;
    if(alarm_clock.phase==PANEL_ALARM_SNOOZING){
        button(box,panel_text(TXT_SNOOZE_END),20,ALARM_BUTTONS_TOP,196,52,alarm_clock_end_snooze,0);
        done=button(box,panel_text(TXT_ALARM_DONE),224,ALARM_BUTTONS_TOP,196,52,alarm_clock_done,0);
    }else done=button(box,panel_text(TXT_ALARM_DONE),20,ALARM_BUTTONS_TOP,400,52,alarm_clock_done,0);
    lv_obj_set_style_bg_color(done,lv_color_hex(ACCENT),0);
    lv_obj_set_style_text_color(done,lv_color_hex(ON_ACCENT),0);
    alarm_clock_draft_show();
}
/* How a drive row sits in its card.
 *
 * The card is 460 across. The icon and the line above it stand 14 in from
 * the left, so a row that starts at nought sits against the border on one
 * side and a long way off it on the other. Reported from the board, and it
 * is the same 14 on both sides now.
 *
 * The width is one name with two readers: this builds the track and
 * panel_ui_update fills it. Two numbers here drift apart, and a bar that
 * is full at nine tenths is a bar nobody can read. */
#define DRIVE_MARGIN 14
#define DRIVE_BAR_WIDTH (460 - 2 * DRIVE_MARGIN)
/* One drive, as a name, a bar and what is left of it. */
static void drive_row(lv_obj_t *parent,int index,int y)
{
    drive_rows[index]=panel(parent,DRIVE_MARGIN,y,DRIVE_BAR_WIDTH,44,CARD,false);
    lv_obj_set_style_bg_opa(drive_rows[index],LV_OPA_TRANSP,0);
    lv_obj_remove_flag(drive_rows[index],LV_OBJ_FLAG_CLICKABLE);
    drive_names[index]=text_at(drive_rows[index],"",0,0,150,&panel_font_16,TEXT);
    drive_free[index]=text_at(drive_rows[index],"",152,0,DRIVE_BAR_WIDTH-152,&panel_font_14,MUTED);
    lv_obj_set_style_text_align(drive_free[index],LV_TEXT_ALIGN_RIGHT,0);
    lv_obj_t *track=panel(drive_rows[index],0,26,DRIVE_BAR_WIDTH,10,EDGE,false);
    lv_obj_set_style_radius(track,LV_RADIUS_CIRCLE,0);
    lv_obj_remove_flag(track,LV_OBJ_FLAG_CLICKABLE);
    drive_bars[index]=panel(track,0,0,0,10,ACCENT,false);
    lv_obj_set_style_radius(drive_bars[index],LV_RADIUS_CIRCLE,0);
    lv_obj_remove_flag(drive_bars[index],LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(drive_rows[index],LV_OBJ_FLAG_HIDDEN);
}
/* The three buttons of the card of the PC, from POWER_TOP down. On the
 * wide screen they are higher and share the room of the higher card. */
#define POWER_HIGH PANEL_WIDE(56,76)
#define POWER_TOP PANEL_WIDE(82,106)
#define POWER_STEP PANEL_WIDE(74,104)
/* The buttons at the foot of a card of the first page. */
#define BIG_BUTTON_HIGH PANEL_WIDE(56,72)
static lv_obj_t *power_button(lv_obj_t *parent,const char *caption,const lv_image_dsc_t *source,int y,panel_action_t action)
{
    lv_obj_t *b=button(parent,"",14,y,196,POWER_HIGH,clicked,action);
    uint32_t color=action==PANEL_POWEROFF?RED:MUTED;
    icon(b,source,14,POWER_HIGH/2-14,color);
    text_at(b,caption,54,POWER_HIGH/2-10,136,&panel_font_16,color);
    if(action==PANEL_POWEROFF){lv_obj_set_style_bg_color(b,lv_color_hex(palette.danger),0);lv_obj_set_style_border_color(b,lv_color_hex(palette.danger_edge),0);}
    return b;
}
void panel_ui_create(panel_action_cb_t callback,panel_setting_cb_t setting_cb,panel_sound_cb_t sound_cb,const panel_settings_t *settings)
{
    last_state_valid=false;
    send_action=callback;save_setting=setting_cb;play_sound=sound_cb;local=*settings;
    /* The alarm clock from what NVS holds, one time only: a new screen
     * keeps an alarm that rings or snoozes. */
    if(!alarm_clock_ready){
        panel_alarm_init(&alarm_clock,panel_alarm_unpack(local.alarm));
        alarm_clock_stored=panel_alarm_pack(alarm_clock.set);
        alarm_clock_ready=true;
    }
    local.alarm=alarm_clock_stored;
    panel_text_set(local.language);
    /* A theme or an accent outside the lists is the dark theme or blue, as
     * panel_palette draws it, and so the card of the appearance shows it. */
    if((unsigned)local.theme>=PANEL_THEMES)local.theme=PANEL_THEME_DARK;
    if((unsigned)local.accent>=PANEL_ACCENTS)local.accent=PANEL_ACCENT_BLUE;
    palette=panel_palette(local.theme,local.accent);
    lv_obj_t *s=lv_screen_active();
    // Everything on the screen goes, because this runs a second time when
    // the language changes. Without it the new words are drawn over the old
    // ones. The pointers below are the ones that outlive a clean.
    lv_obj_clean(s);overlay=NULL;setup_screen=NULL;setup_text=NULL;sensor_layer=NULL;pair_screen=NULL;
    look_layer=NULL;look_slider=NULL;look_value=NULL;
    for(int i=0;i<PANEL_LED_COLOURS;i++)look_swatches[i]=NULL;
    profile_layer=NULL;
    for(int i=0;i<PANEL_LED_PROFILES;i++)profile_names[i]=NULL;
    /* The settings page is a child of this screen too, so the clean
     * above took it. Kept, its pointer is the reason that
     * panel_ui_settings_open returns at once and the page never opens
     * again. check_navigation builds the screens with that page open. */
    settings_drop();
    /* The pages of the controllers and of the PC too, for the same
     * reason. */
    pads_drop();pc_drop();self_drop();
    update_layer=NULL;
    /* The band and everything on the second and third pages are children
     * of this screen too. A pointer kept past the clean above is a pointer
     * to freed memory, and panel_ui_update writes through these. */
    band=NULL;mode_now=NULL;mode_button=NULL;mode_caption=NULL;
    for(int i=0;i<PANEL_PAGES;i++)band_pages[i]=NULL;
    arrange_drop();
    /* The cards of the LED bar, and a choice that waits to go: a change
     * that the old screen made goes with it. */
    for(int m=0;m<PANEL_LED_MODES;m++)led_cards[m]=(led_card_t){.wanted=-1};
    look_colour=look_level=(led_pick_t){.wanted=-1};
    for(int m=0;m<PANEL_LED_MODES;m++)profile_picks[m]=(led_pick_t){.wanted=-1};
    look_button=NULL;look_dot=NULL;look_words=NULL;
    for(int m=0;m<PANEL_LED_MODES;m++){profile_buttons[m]=NULL;profile_words[m]=NULL;profile_beside[m]=false;}
    profile_card=PANEL_LED_GAME;
    if(led_timer)lv_timer_pause(led_timer);
    for(int p=0;p<PANEL_CPU_PROFILES;p++){cpu_buttons[p]=NULL;cpu_lit[p]=-1;}
    cpu_running=NULL;cpu_driver_line=NULL;cpu_note=NULL;cpu_wanted=-1;cpu_refused=false;
    playing_name=NULL;achievement_count=NULL;no_drives=NULL;esp_power=NULL;wifi_mark=NULL;
#ifdef PANEL_BOARD_P4
    play_box=NULL;play_head=NULL;art_image=NULL;achievements_rule=NULL;achievements_said=NULL;art_on=false;
#endif
#ifdef PANEL_BOARD_P4
    sensor_bars[0]=sensor_bars[1]=NULL;
    page_dots=NULL;
    for(int i=0;i<PANEL_PAGES;i++)page_dot[i]=NULL;
#endif
    clock_digits=NULL;clock_date=NULL;head_clock=NULL;timer_value=NULL;timer_minus=NULL;timer_plus=NULL;
    timer_go=NULL;timer_go_label=NULL;timer_reset=NULL;alarm_layer=NULL;
    alarm_clock_button=NULL;alarm_clock_icon=NULL;alarm_clock_ring_layer=NULL;alarm_clock_forget();
    gpu_load_value=NULL;gpu_load_track=NULL;gpu_load_bar=NULL;
    vram_value=NULL;vram_track=NULL;vram_bar=NULL;
    gpu_clock_value=NULL;gpu_clock_track=NULL;gpu_clock_bar=NULL;
    for(int i=0;i<FAN_BUTTONS;i++){fan_buttons[i]=NULL;fan_faces[i]=NULL;}
    fan_lit=-1;
    history_chart=NULL;history_empty=NULL;
    for(int i=0;i<4;i++)history_axis[i]=NULL;
    for(int i=0;i<PANEL_HISTORY_SERIES;i++)history_series[i]=NULL;
    for(int i=0;i<PANEL_DRIVES;i++){
        drive_rows[i]=NULL;drive_names[i]=NULL;
        drive_bars[i]=NULL;drive_free[i]=NULL;
    }
    /* The black cover of a sleeping panel is a child of this screen,
     * so the clean above took it. See panel_ui_sleep_reset. */
    panel_ui_sleep_reset();
    lv_obj_remove_style_all(s);lv_obj_remove_flag(s,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(s,lv_color_hex(BG),0);lv_obj_set_style_bg_opa(s,LV_OPA_COVER,0);
    lv_obj_set_style_text_color(s,lv_color_hex(TEXT),0);
    /* The font of a label that names none, so that no text on this screen
     * falls back to a built-in font without the German letters. */
    lv_obj_set_style_text_font(s,&panel_font_16,0);
    /* The PC and its connection, and the whole of it one place to tap: the
     * page of the PC opens from it. */
    pc_area=head_area(s,HEAD_X,234,pc_clicked);
#ifdef PANEL_BOARD_P4
    /* A pill with the dot of the connection and the name of the PC that
     * answers, in words and not in capitals. See connection_show. */
    lv_obj_t *pill=pill_in(pc_area);
    lv_obj_set_pos(pill,PILL_X,PILL_Y);
    dot=panel(pill,0,0,10,10,palette.offline,false);lv_obj_set_style_radius(dot,LV_RADIUS_CIRCLE,0);
    lv_obj_remove_flag(dot,LV_OBJ_FLAG_CLICKABLE);
    connection=text_at(pill,panel_text(TXT_PC_OFFLINE_NAME),0,0,PILL_WORDS,&panel_font_16,TEXT);
    lv_obj_set_height(connection,lv_font_get_line_height(&panel_font_16));
    lv_label_set_long_mode(connection,LV_LABEL_LONG_DOT);
    lv_obj_remove_flag(connection,LV_OBJ_FLAG_CLICKABLE);
#else
    lv_obj_t *monitor=icon(pc_area,&icon_monitor,14,19,MUTED);
    lv_obj_remove_flag(monitor,LV_OBJ_FLAG_CLICKABLE);
    line(pc_area,50,16,1,28);
    connection=text_at(pc_area,panel_text(TXT_PC_OFFLINE),62,22,140,&panel_font_14,TEXT);
    lv_obj_remove_flag(connection,LV_OBJ_FLAG_CLICKABLE);
    dot=panel(pc_area,202,26,9,9,palette.offline,false);lv_obj_set_style_radius(dot,LV_RADIUS_CIRCLE,0);
    lv_obj_remove_flag(dot,LV_OBJ_FLAG_CLICKABLE);
    line(s,HEAD_X+234,16,1,28);
#endif
#ifdef PANEL_BOARD_P4
    /* The time, in the middle of the head. The clock page has it too, but
     * that page is not always on the screen. */
    head_clock=text_at(s,"",(PANEL_SCREEN_W-HEAD_CLOCK_W)/2,(57-lv_font_get_line_height(&panel_font_24))/2,
                       HEAD_CLOCK_W,&panel_font_24,TEXT);
    center_text(head_clock);
#endif
    /* The controllers, two side by side over the whole right of the head,
     * with no caption: the icon says what the number is. The value stands
     * at the height of the middle of its icon. A tap anywhere on the two
     * opens the page of the controllers, which has room for four. */
    pad_area=head_area(s,PANEL_SCREEN_W-245-HEAD_X,245,pads_clicked);
#ifdef PANEL_BOARD_P4
    /* The wide screen puts each controller in a pill as that of the PC,
     * the pills at the right of the area. pads_head shows and hides each
     * pill whole. */
    {
        lv_obj_t *row=lv_obj_create(pad_area);
        lv_obj_remove_style_all(row);
        lv_obj_set_pos(row,0,PILL_Y);
        lv_obj_set_size(row,245-PILL_X,PILL_HIGH);
        lv_obj_remove_flag(row,LV_OBJ_FLAG_CLICKABLE);lv_obj_remove_flag(row,LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_flex_flow(row,LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row,LV_FLEX_ALIGN_END,LV_FLEX_ALIGN_CENTER,LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(row,PILL_GAP,0);
        for(int i=0;i<PAD_HEAD;i++){
            lv_obj_t *pill=pill_in(row);
            pad_icons[i]=icon(pill,&icon_gamepad_2,0,0,MUTED);
            lv_obj_remove_flag(pad_icons[i],LV_OBJ_FLAG_CLICKABLE);
            pad_values[i]=text_at(pill,"-- %",0,0,PAD_VALUE_WIDTH,&panel_font_16,TEXT);
            lv_obj_set_width(pad_values[i],LV_SIZE_CONTENT);
            lv_obj_remove_flag(pad_values[i],LV_OBJ_FLAG_CLICKABLE);
        }
        lv_obj_add_flag(lv_obj_get_parent(pad_values[1]),LV_OBJ_FLAG_HIDDEN);
    }
#else
    {
        int32_t high=lv_font_get_line_height(&panel_font_16);
        for(int i=0;i<PAD_HEAD;i++){
            int x=PAD_HEAD_X+i*PAD_HEAD_STEP;
            pad_icons[i]=icon(pad_area,&icon_gamepad_2,x,19,MUTED);
            lv_obj_remove_flag(pad_icons[i],LV_OBJ_FLAG_CLICKABLE);
            pad_values[i]=text_at(pad_area,"-- %",x+32,19+12-high/2,PAD_VALUE_WIDTH,&panel_font_16,TEXT);
            lv_obj_remove_flag(pad_values[i],LV_OBJ_FLAG_CLICKABLE);
        }
        lv_obj_add_flag(pad_icons[1],LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(pad_values[1],LV_OBJ_FLAG_HIDDEN);
    }
#endif
    line(s,0,57,PANEL_SCREEN_W,1);
    /* The middle band, which scrolls sideways. Seven pages of one screen
     * each, and the head above it and the sensors below it stay where they
     * are: those are the numbers somebody looks at without touching
     * anything, and a page that can carry them away is a page that hides
     * them.
     *
     * LV_SCROLL_SNAP_CENTER with SCROLL_ONE is what makes it pages rather
     * than a strip. A swipe moves exactly one and lands on it, so there is
     * no place to stop between two.
     *
     * The band itself is not clickable, which matters: lv_obj_create makes
     * a clickable object, and a band that takes a press swallows the one
     * meant for a button on it. */
    band=lv_obj_create(s);lv_obj_remove_style_all(band);
    lv_obj_set_pos(band,BAND_X,BAND_Y);lv_obj_set_size(band,BAND_W,PAGE_H+2);
    lv_obj_set_scroll_dir(band,LV_DIR_HOR);
#ifdef PANEL_BOARD_P4
    /* Two pages side by side. A page snaps to the left edge of the band,
     * and the next page stands to its right. */
    lv_obj_set_scroll_snap_x(band,LV_SCROLL_SNAP_START);
    lv_obj_add_event_cb(band,dots_scrolled,LV_EVENT_SCROLL,NULL);
#else
    lv_obj_set_scroll_snap_x(band,LV_SCROLL_SNAP_CENTER);
#endif
    lv_obj_add_flag(band,LV_OBJ_FLAG_SCROLL_ONE);
    lv_obj_remove_flag(band,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_pad_all(band,0,0);
    lv_obj_set_scrollbar_mode(band,LV_SCROLLBAR_MODE_OFF);
    /* Each page at its place, in the order somebody chose. The pages are
     * built in the order of the firmware and stand where their place is,
     * so the snap and the swipe follow the order and nothing else does. */
    panel_pages_order(local.page_order,page_order);
    page_hidden=panel_pages_hidden(local.page_hidden);
    lv_obj_t *page[PANEL_PAGES];
    for(int i=0;i<PANEL_PAGES;i++){
        page[i]=panel(band,0,0,480,PAGE_H,BG,false);
        lv_obj_set_style_bg_opa(page[i],LV_OPA_TRANSP,0);
        lv_obj_remove_flag(page[i],LV_OBJ_FLAG_CLICKABLE);
        band_pages[i]=page[i];
    }
    /* Each at its place, and the hidden ones out of the band. The band
     * starts on the start page, the first that is shown. */
    band_arrange(panel_pages_band_page(page_order,page_hidden,0));
    /* No marks under the band for the page on the screen. There were
     * three, and its owner found them of no use and not good to look at.
     * check_pages holds the room between the band and the sensors empty.
     * The wide screen has them in its bottom row: see dots_show. */
    lv_obj_t *left=panel(page[0],10,0,222,PAGE_H,CARD,true);
    lv_obj_t *right=panel(page[0],244,0,226,PAGE_H,CARD,true);
    card_name(left,&icon_volume_2,12,PANEL_WIDE(26,34),PANEL_WIDE(TXT_PC_AUDIO,TXT_PC_AUDIO_NAME),
              70,PANEL_WIDE(19,38),PANEL_WIDE(78,82),&panel_font_12);
    /* The wide screen has the sign, the two lines of words and the switch
     * on one middle line, half way down to the line under them. */
    audio_status=text_at(left,"--",70,PANEL_WIDE(40,58),82,&panel_font_18,TEXT);
    audio_toggle=button(left,"",154,PANEL_WIDE(24,34),54,48,clicked,PANEL_MUTE);controls[PANEL_MUTE]=audio_toggle;
    lv_obj_set_style_bg_opa(audio_toggle,LV_OPA_TRANSP,0);lv_obj_set_style_border_width(audio_toggle,0,0);
    lv_obj_t *track=panel(audio_toggle,0,10,52,28,ACCENT,false);lv_obj_remove_flag(track,LV_OBJ_FLAG_CLICKABLE);lv_obj_set_style_radius(track,LV_RADIUS_CIRCLE,0);
    audio_knob=knob_in(track,27,3,22);
    lv_obj_set_user_data(audio_toggle,track);
    line(left,16,PANEL_WIDE(108,116),190,1);
    center_text(card_name(left,NULL,0,0,PANEL_WIDE(TXT_PC_VOLUME,TXT_PC_VOLUME_NAME),12,PANEL_WIDE(131,180),196,
                          &panel_font_14));
#ifdef PANEL_BOARD_P4
    volume=reading_at(left,12,217,196,&panel_font_32,TEXT,&panel_font_20,LV_FLEX_ALIGN_CENTER);
    set_reading(volume,"-- %");
#else
    volume=text_at(left,"-- %",12,162,196,&panel_font_32,TEXT);center_text(volume);
#endif
    /* Two buttons over the width of the card, and nothing between them.
     * The number was there twice: once in the big label above, and once
     * again in a box between these two, which said the same thing in a
     * smaller font. The room it took is theirs now, and the sign on each
     * one grew with it. */
    controls[PANEL_VOLUME_DOWN]=button(left,LV_SYMBOL_MINUS,12,PAGE_H-16-BIG_BUTTON_HIGH,92,BIG_BUTTON_HIGH,
                                       clicked,PANEL_VOLUME_DOWN);
    controls[PANEL_VOLUME_UP]=button(left,LV_SYMBOL_PLUS,116,PAGE_H-16-BIG_BUTTON_HIGH,92,BIG_BUTTON_HIGH,
                                     clicked,PANEL_VOLUME_UP);
    lv_obj_set_style_text_font(controls[PANEL_VOLUME_DOWN],&panel_font_24,0);
    lv_obj_set_style_text_font(controls[PANEL_VOLUME_UP],&panel_font_24,0);
    card_name(right,&icon_monitor,22,PANEL_WIDE(19,27),PANEL_WIDE(TXT_PC_CONTROL,TXT_PC_CONTROL_NAME),
              60,PANEL_WIDE(23,29),160,&panel_font_14);
    line(right,14,PANEL_WIDE(64,72),196,1);
    controls[PANEL_SUSPEND]=power_button(right,panel_text(TXT_SUSPEND),&icon_moon,POWER_TOP,PANEL_SUSPEND);
    controls[PANEL_REBOOT]=power_button(right,panel_text(TXT_REBOOT),&icon_rotate_cw,POWER_TOP+POWER_STEP,
                                        PANEL_REBOOT);
    controls[PANEL_POWEROFF]=power_button(right,panel_text(TXT_POWEROFF),&icon_power,POWER_TOP+2*POWER_STEP,
                                          PANEL_POWEROFF);
    /* In the place of the first of them, and hidden while the PC answers.
     * Standby, restart and switch off mean nothing to a machine that is
     * already off, so the card shows this instead of three buttons that
     * cannot do anything. */
    wake_button=power_button(right,panel_text(TXT_WAKE),&icon_power,POWER_TOP,PANEL_WAKE);
    wake_what=text_at(right,panel_text(TXT_WAKE_WHAT),16,POWER_TOP+POWER_HIGH+14,192,&panel_font_12,MUTED);
    lv_label_set_long_mode(wake_what,LV_LABEL_LONG_WRAP);
    lv_obj_add_flag(wake_button,LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(wake_what,LV_OBJ_FLAG_HIDDEN);
    /* The second page: which session runs, and how full each drive is.
     * Two answers about the machine rather than about what is on it, which
     * is why they share a page. */
    lv_obj_t *mode_card=panel(page[1],10,0,460,MODE_HIGH,CARD,true);
    card_name(mode_card,&icon_monitor,14,PANEL_WIDE(18,26),TXT_MODE,52,PANEL_WIDE(14,19),180,&panel_font_12);
    mode_now=text_at(mode_card,"--",52,PANEL_WIDE(34,42),180,&panel_font_24,TEXT);
    mode_button=button(mode_card,"",236,PANEL_WIDE(20,24),208,PANEL_WIDE(64,72),clicked,PANEL_DESKTOP_MODE);
    mode_caption=text_at(mode_button,"",10,PANEL_WIDE(22,26),188,&panel_font_16,TEXT);
    center_text(mode_caption);
    lv_obj_t *disk_card=panel(page[1],10,MODE_HIGH+12,460,PAGE_H-MODE_HIGH-12,CARD,true);
    card_name(disk_card,&icon_circuit_board,14,14,TXT_DRIVES,52,PANEL_WIDE(16,15),240,&panel_font_14);
    line(disk_card,14,44,432,1);
    for(int i=0;i<PANEL_DRIVES;i++)drive_row(disk_card,i,PANEL_WIDE(58,64)+i*PANEL_WIDE(46,64));
    no_drives=text_at(disk_card,panel_text(TXT_NO_DRIVES),DRIVE_MARGIN,PANEL_WIDE(70,172),DRIVE_BAR_WIDTH,
                      PANEL_WIDE(&panel_font_14,&panel_font_16),MUTED);
#ifdef PANEL_BOARD_P4
    center_text(no_drives);
#endif
    empty_sign(no_drives,&icon_circuit_board,DRIVE_BAR_WIDTH);
    lv_obj_add_flag(no_drives,LV_OBJ_FLAG_HIDDEN);
    /* The third page: what is on the machine. One card and one name, and
     * the room under it is deliberate: the picture Steam already keeps for
     * every game goes there, and that is a step of its own. */
    lv_obj_t *play_card=panel(page[2],10,0,460,PAGE_H,CARD,true);
#ifdef PANEL_BOARD_P4
    /* The name of the card in a box of its own, because the picture of
     * the game takes its place. See art_layout. */
    play_box=play_card;
    play_head=lv_obj_create(play_card);
    lv_obj_remove_style_all(play_head);
    lv_obj_set_size(play_head,460,45);
    lv_obj_remove_flag(play_head,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(play_head,LV_OBJ_FLAG_SCROLLABLE);
    card_name(play_head,&icon_gamepad_2,14,14,TXT_PLAYING,52,PANEL_WIDE(16,15),240,&panel_font_14);
    line(play_head,14,44,432,1);
    art_image=lv_image_create(play_card);
    /* On the edge of the card, and not on the edge of its content. */
    int32_t edge=lv_obj_get_style_border_width(play_card,LV_PART_MAIN);
    lv_obj_set_pos(art_image,-edge,-edge);
    lv_obj_remove_flag(art_image,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(art_image,LV_OBJ_FLAG_HIDDEN);
    name_top=NAME_TOP;name_room=NAME_ROOM;
#else
    card_name(play_card,&icon_gamepad_2,14,14,TXT_PLAYING,52,PANEL_WIDE(16,15),240,&panel_font_14);
    line(play_card,14,44,432,1);
#endif
    /* The name of the game, in the middle of the room between the two
     * lines. See name_show, which also keeps it to two lines. */
    playing_name=text_at(play_card,"",20,NAME_TOP,420,NAME_FONT,TEXT);
    center_text(playing_name);
    lv_label_set_long_mode(playing_name,LV_LABEL_LONG_DOT);
    name_show(panel_text(TXT_NOTHING_PLAYING));
    /* The achievements of that game, where a mockup once had a frame
     * rate. The rate had no clean source on the PC; these come out of the
     * page the Steam client keeps for each game. See
     * steamapps.achievements.
     *
     * A name and a large number under it, the pair in the middle of the
     * room under the line. The number is Montserrat Medium like every other
     * text on this panel, at 64: larger than any size LVGL ships, so the
     * font is one of this firmware's own, with only the glyphs a count
     * needs. See panel_count_font.c. */
    line(play_card,14,NAME_TOP+NAME_ROOM,432,1);
    lv_obj_t *achievements_name=text_at(play_card,panel_text(PANEL_WIDE(TXT_ACHIEVEMENTS,TXT_ACHIEVEMENTS_NAME)),20,
                                        ACHIEVEMENTS_Y,420,&panel_font_20,MUTED);
    center_text(achievements_name);
    achievement_count=text_at(play_card,"--",20,ACHIEVEMENTS_Y+36,420,&panel_count_font,TEXT);
    center_text(achievement_count);
#ifdef PANEL_BOARD_P4
    achievements_rule=lv_obj_get_child(play_card,-3);
    achievements_said=achievements_name;
    art_good=art_decode();
    art_show();
#else
    (void)achievements_name;
#endif
    /* The fourth page: the time of day, and a timer under it.
     *
     * The digits of the clock are Montserrat Medium at 96, one more font of
     * this firmware's own with only what a clock needs. See
     * panel_clock_font.c. What is left of the timer uses the font of the
     * achievements, which holds ":" for this. */
    lv_obj_t *clock_card=panel(page[3],10,0,460,CLOCK_HIGH,CARD,true);
    clock_digits=text_at(clock_card,"--:--",20,PANEL_WIDE(14,41),420,&panel_clock_font,TEXT);
    center_text(clock_digits);
    clock_date=text_at(clock_card,panel_text(TXT_CLOCK_UNSET),20,PANEL_WIDE(96,123),420,&panel_font_18,MUTED);
    center_text(clock_date);
    /* The alarm clock, in the top right corner of the card: right of the
     * digits even at their widest. See alarm_clock_open. */
    alarm_clock_button=button(clock_card,"",460-10-ALARM_BUTTON_SIZE,10,ALARM_BUTTON_SIZE,
                              ALARM_BUTTON_SIZE,alarm_clock_open,0);
    alarm_clock_icon=icon(alarm_clock_button,&icon_alarm_clock,(ALARM_BUTTON_SIZE-26)/2,
                          (ALARM_BUTTON_SIZE-26)/2,MUTED);
    alarm_clock_mark();
    lv_obj_t *timer_card=panel(page[3],10,CLOCK_HIGH+CARD_GAP,460,PAGE_H-CLOCK_HIGH-CARD_GAP,CARD,true);
    timer_minus=button(timer_card,LV_SYMBOL_MINUS,14,TIMER_ROW,84,72,timer_step,-1);
    timer_plus=button(timer_card,LV_SYMBOL_PLUS,362,TIMER_ROW,84,72,timer_step,1);
    lv_obj_t *steps[]={timer_minus,timer_plus};
    for(int i=0;i<2;i++){
        lv_obj_set_style_text_font(steps[i],&panel_font_24,0);
        void *sign=(void *)(intptr_t)(i?1:-1);
        lv_obj_add_event_cb(steps[i],timer_step,LV_EVENT_SHORT_CLICKED,sign);
        lv_obj_add_event_cb(steps[i],timer_step,LV_EVENT_LONG_PRESSED,sign);
        lv_obj_add_event_cb(steps[i],timer_step,LV_EVENT_LONG_PRESSED_REPEAT,sign);
    }
    timer_value=text_at(timer_card,"00:00",98,TIMER_ROW+6,264,&panel_count_font,TEXT);
    center_text(timer_value);
    timer_go=button(timer_card,panel_text(TXT_START),14,TIMER_GO_Y,212,TIMER_GO_HIGH,timer_go_clicked,0);
    timer_go_label=lv_obj_get_child(timer_go,0);
    timer_reset=button(timer_card,panel_text(TXT_RESET),234,TIMER_GO_Y,212,TIMER_GO_HIGH,timer_reset_clicked,0);
    timer_show();
    /* A new screen for a new language, while the timer or the alarm
     * rings. */
    if(timer.phase==PANEL_TIMER_RINGING)alarm_show();
    if(alarm_clock.phase==PANEL_ALARM_RINGING)alarm_clock_ring_show();
    /* The fifth page: the card, and the history under it.
     *
     * Three columns over the card: its load, its memory and its clock,
     * each with a bar. Under them the history of the two temperatures and
     * the power, with the degrees on the left and the watts on the right,
     * and Cooling Boost and the fan of the card over it. */
    lv_obj_t *gpu_card=panel(page[4],10,0,460,GPU_HIGH,CARD,true);
    const panel_text_id_t gpu_names[3]={TXT_GPU_LOAD,TXT_GPU_VRAM,TXT_GPU_CLOCK};
    lv_obj_t *gpu_values[3];
    lv_obj_t **tracks[3]={&gpu_load_track,&vram_track,&gpu_clock_track};
    lv_obj_t **bars[3]={&gpu_load_bar,&vram_bar,&gpu_clock_bar};
    for(int i=0;i<3;i++){
        int bar_x=GPU_BAR_X+i*GPU_PITCH,room=i==1?GPU_ROOM_MIDDLE:GPU_ROOM_SIDE;
        int text_x=bar_x+GPU_BAR_WIDTH/2-room/2;
        center_text(text_at(gpu_card,panel_text(gpu_names[i]),text_x,PANEL_WIDE(12,18),room,&panel_font_14,MUTED));
#ifdef PANEL_BOARD_P4
        gpu_values[i]=reading_at(gpu_card,text_x,42,room,&panel_font_24,TEXT,&panel_font_16,LV_FLEX_ALIGN_CENTER);
#else
        gpu_values[i]=text_at(gpu_card,"--",text_x,34,room,&panel_font_24,TEXT);
        lv_obj_set_height(gpu_values[i],lv_font_get_line_height(&panel_font_24));
        center_text(gpu_values[i]);
#endif
        *tracks[i]=panel(gpu_card,bar_x,PANEL_WIDE(72,84),GPU_BAR_WIDTH,8,EDGE,false);
        lv_obj_set_style_radius(*tracks[i],LV_RADIUS_CIRCLE,0);
        lv_obj_remove_flag(*tracks[i],LV_OBJ_FLAG_CLICKABLE);
        *bars[i]=panel(*tracks[i],0,0,0,8,ACCENT,false);
        lv_obj_set_style_radius(*bars[i],LV_RADIUS_CIRCLE,0);
        lv_obj_remove_flag(*bars[i],LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(*tracks[i],LV_OBJ_FLAG_HIDDEN);
    }
    gpu_load_value=gpu_values[0];vram_value=gpu_values[1];gpu_clock_value=gpu_values[2];
    lv_obj_t *history_card=panel(page[4],10,GPU_HIGH+CARD_GAP,460,HISTORY_HIGH,CARD,true);
    /* The column of the fan, with no names on the icons: see fan_show.
     * Hidden until the PC says that it has LACT. */
    for(int i=0;i<FAN_BUTTONS;i++){
        fan_buttons[i]=button(history_card,i==FAN_AUTO?panel_text(TXT_FAN_AUTO):"",FAN_X,
                              FAN_Y+i*(FAN_SIZE+FAN_GAP),FAN_SIZE,FAN_SIZE,fan_clicked,i);
        if(i==FAN_AUTO){
            fan_faces[i]=lv_obj_get_child(fan_buttons[i],0);
            lv_obj_set_style_text_color(fan_faces[i],lv_color_hex(MUTED),0);
        }else{
            fan_faces[i]=icon(fan_buttons[i],i==FAN_ZERO_RPM?&icon_fan_off:&icon_snowflake,
                              (FAN_SIZE-26)/2,(FAN_SIZE-26)/2,MUTED);
        }
        lv_obj_add_flag(fan_buttons[i],LV_OBJ_FLAG_HIDDEN);
    }
    /* The legend, one dot and one name for each curve. The rest of the
     * width of the chart goes in the two gaps, the odd pixel in the last. */
    const char *legend[PANEL_HISTORY_SERIES]={"CPU °C","GPU °C","GPU W"};
    const uint32_t curves[PANEL_HISTORY_SERIES]=CURVE_COLOURS;
    int32_t legend_width[PANEL_HISTORY_SERIES],rest=CHART_WIDTH;
    for(int i=0;i<PANEL_HISTORY_SERIES;i++){
        lv_point_t size;
        lv_text_get_size(&size,legend[i],&panel_font_12,0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
        legend_width[i]=size.x;
        rest-=16+size.x;
    }
    int32_t legend_x=CHART_X;
    for(int i=0;i<PANEL_HISTORY_SERIES;i++){
        lv_obj_t *mark=panel(history_card,legend_x,LEGEND_Y+4,10,10,curves[i],false);
        lv_obj_set_style_radius(mark,LV_RADIUS_CIRCLE,0);
        lv_obj_remove_flag(mark,LV_OBJ_FLAG_CLICKABLE);
        text_at(history_card,legend[i],legend_x+16,LEGEND_Y,legend_width[i]+1,&panel_font_12,MUTED);
        legend_x+=16+legend_width[i]+rest/(PANEL_HISTORY_SERIES-1)+(i==PANEL_HISTORY_SERIES-2?rest%(PANEL_HISTORY_SERIES-1):0);
    }
    history_chart=lv_chart_create(history_card);
    lv_obj_set_pos(history_chart,CHART_X,CHART_Y);lv_obj_set_size(history_chart,CHART_WIDTH,CHART_HEIGHT);
    /* Not a place to press: a swipe over it moves the band. */
    lv_obj_remove_flag(history_chart,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(history_chart,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(history_chart,LV_OPA_TRANSP,0);
    lv_obj_set_style_border_width(history_chart,0,0);
    lv_obj_set_style_radius(history_chart,0,0);
    lv_obj_set_style_pad_hor(history_chart,0,0);
    lv_obj_set_style_pad_ver(history_chart,2,0);
    lv_obj_set_style_line_color(history_chart,lv_color_hex(EDGE),LV_PART_MAIN);
    lv_obj_set_style_line_width(history_chart,1,LV_PART_MAIN);
    lv_obj_set_style_line_width(history_chart,2,LV_PART_ITEMS);
    lv_obj_set_style_width(history_chart,0,LV_PART_INDICATOR);
    lv_obj_set_style_height(history_chart,0,LV_PART_INDICATOR);
    lv_chart_set_type(history_chart,LV_CHART_TYPE_LINE);
    lv_chart_set_div_line_count(history_chart,3,0);
    lv_chart_set_point_count(history_chart,PANEL_HISTORY_DRAWN);
    for(int i=0;i<PANEL_HISTORY_SERIES;i++){
        history_series[i]=lv_chart_add_series(history_chart,lv_color_hex(curves[i]),
            i==PANEL_HISTORY_WATTS?LV_CHART_AXIS_SECONDARY_Y:LV_CHART_AXIS_PRIMARY_Y);
        /* The points of the history in place, in PSRAM. Without a history
         * the chart keeps its own, which are empty. */
        if(history)lv_chart_set_series_ext_y_array(history_chart,history_series[i],history->drawn[i]);
    }
    /* The ends of the two scales, beside the chart. */
    for(int i=0;i<4;i++){
        bool right=i>=2,low=i%2;
        history_axis[i]=text_at(history_card,"",right?CHART_X+CHART_WIDTH+6:0,
                                low?CHART_Y+CHART_HEIGHT-16:CHART_Y-2,right?44:CHART_X-6,&panel_font_12,MUTED);
        lv_obj_set_style_text_align(history_axis[i],right?LV_TEXT_ALIGN_LEFT:LV_TEXT_ALIGN_RIGHT,0);
    }
    lv_obj_t *ago=text_at(history_card,"",CHART_X,CHART_Y+CHART_HEIGHT+6,120,&panel_font_12,MUTED);
    set_textf(ago,"-%d %s",PANEL_HISTORY_MINUTES,panel_text(TXT_MINUTES));
    lv_obj_t *now=text_at(history_card,panel_text(TXT_HISTORY_NOW),CHART_X+CHART_WIDTH-120,
                          CHART_Y+CHART_HEIGHT+6,120,&panel_font_12,MUTED);
    lv_obj_set_style_text_align(now,LV_TEXT_ALIGN_RIGHT,0);
    history_empty=text_at(history_card,panel_text(TXT_HISTORY_EMPTY),CHART_X,CHART_Y+CHART_HEIGHT/2-10,
                          CHART_WIDTH,&panel_font_16,MUTED);
    center_text(history_empty);
    history_stale=true;
    history_show();
    /* The sixth page: the effect of the LED bar of the PC, a card for the
     * desktop and one for Game Mode. See led_show. */
    led_card(page[PANEL_PAGE_LED],PANEL_LED_DESKTOP,0);
    led_card(page[PANEL_PAGE_LED],PANEL_LED_GAME,LED_DESKTOP_HIGH+LED_GAP);
    /* The seventh page: the energy profile of the CPU of the PC. See
     * cpu_show. */
    cpu_page(page[PANEL_PAGE_CPU]);
    /* The temperatures and the power of the card, in one card across the
     * screen: three fields of the same width, the processor, the card and
     * its power, with a short line between each two. Two tiles stood
     * here, the processor and the card with its power, and its owner found
     * the gap between them not of a piece with the rest.
     *
     * A tap on the processor opens the choice of its temperature sensor,
     * and a tap on the card or its power the choice of the card's. Each of
     * the two is a field of its own that lights up while it is pressed. */
    lv_obj_t *foot=panel(s,FOOT_X,FOOT_Y,FOOT_W,FOOT_HIGH,CARD,true);
    lv_obj_remove_flag(foot,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *cpu_tile=sensor_field(foot,0,SENSOR_FIELD-1,cpu_tile_clicked);
    lv_obj_t *gpu_tile=sensor_field(foot,SENSOR_FIELD,2*SENSOR_FIELD-1,gpu_tile_clicked);
    cpu_value=sensor_reading(cpu_tile,0,&icon_cpu,"CPU","00 °C","-- °C");
    line(foot,SENSOR_FIELD-1,PANEL_WIDE(9,12),1,PANEL_WIDE(30,34));
    gpu_value=sensor_reading(gpu_tile,0,&icon_circuit_board,"GPU","00 °C","-- °C");
    line(gpu_tile,SENSOR_FIELD-1,PANEL_WIDE(9,12),1,PANEL_WIDE(30,34));
    power_value=sensor_reading(gpu_tile,SENSOR_FIELD,&icon_zap,"GPU-WATT","000 W","-- W");
#ifdef PANEL_BOARD_P4
    sensor_bars[0]=sensor_bar(cpu_tile,0);
    sensor_bars[1]=sensor_bar(gpu_tile,0);
#endif
    /* The bottom row: the settings on the left, what the panel has to
     * say in the middle, and the state of the panel itself on the right.
     *
     * The settings sit where a left thumb finds them. The caption goes to
     * the left edge of its button and not the middle, so it lines up with
     * the edge of the card above it. */
    lv_obj_t *settings_button=button(s,panel_text(TXT_SETTINGS),FOOT_X-10,PANEL_SCREEN_H-44,150,44,settings_clicked,0);
    lv_obj_set_style_bg_opa(settings_button,LV_OPA_TRANSP,0);lv_obj_set_style_border_width(settings_button,0,0);
    lv_obj_set_style_text_font(settings_button,&panel_font_14,0);
    lv_obj_align(lv_obj_get_child(settings_button,0),LV_ALIGN_LEFT_MID,12,0);
    /* Empty unless there is something to say. See the poll in main.c:
     * the state of the connection is the mark on the right now, and what
     * reaches this line is what a mark cannot say. */
    message=text_at(s,"",(PANEL_SCREEN_W-180)/2,PANEL_SCREEN_H-29,180,&panel_font_12,MUTED);
    lv_obj_set_height(message,18);
    lv_obj_set_style_text_align(message,LV_TEXT_ALIGN_CENTER,0);
    lv_label_set_long_mode(message,LV_LABEL_LONG_DOT);
    lv_obj_add_flag(message,LV_OBJ_FLAG_HIDDEN);
#ifdef PANEL_BOARD_P4
    /* The marks of the pages, in the place of the message. A message
     * hides them while it is there. */
    page_dots=lv_obj_create(s);lv_obj_remove_style_all(page_dots);
    lv_obj_set_pos(page_dots,(PANEL_SCREEN_W-DOTS_W)/2,PANEL_SCREEN_H-22-DOT_SIZE/2);
    lv_obj_set_size(page_dots,DOTS_W,DOT_SIZE);
    lv_obj_remove_flag(page_dots,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(page_dots,LV_OBJ_FLAG_SCROLLABLE);
    for(int i=0;i<PANEL_PAGES;i++){
        page_dot[i]=panel(page_dots,0,0,DOT_SIZE,DOT_SIZE,EDGE,false);
        lv_obj_set_style_radius(page_dot[i],LV_RADIUS_CIRCLE,0);
        lv_obj_remove_flag(page_dot[i],LV_OBJ_FLAG_CLICKABLE);
    }
    dots_shown=-1;
    dots_show();
#endif
    /* The network and then the battery, side by side from the right edge.
     *
     * A row that lays itself out, because the battery is a different width
     * at 5 and at 100 per cent and is not there at all on a board whose
     * power chip did not answer. The network mark stays against the
     * battery in every one of those, and against the edge when there is
     * no battery to stand against. */
    lv_obj_t *status=lv_obj_create(s);
    lv_obj_remove_style_all(status);
    /* As wide as the marks with STATUS_PAD on each side, so that the shade
     * of a press has the marks in its middle. Its right edge stands
     * STATUS_PAD past the marks, and the marks end 5 in from the edge of
     * the card above. 44 at the least with the reach of a press: 48. */
    lv_obj_set_size(status,LV_SIZE_CONTENT,44);
    lv_obj_set_style_pad_hor(status,STATUS_PAD,0);
    lv_obj_set_style_min_width(status,48-2*BUTTON_REACH,0);
    lv_obj_align(status,LV_ALIGN_BOTTOM_RIGHT,FOOT_X+FOOT_W-4+STATUS_PAD-PANEL_SCREEN_W,0);
    lv_obj_remove_flag(status,LV_OBJ_FLAG_SCROLLABLE);
    /* A tap on the network and the battery of the panel opens the page of
     * the panel itself. */
    lv_obj_set_style_bg_color(status,lv_color_hex(EDGE),LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(status,LV_OPA_40,LV_STATE_PRESSED);
    lv_obj_set_style_radius(status,PANEL_WIDE(6,BUTTON_RADIUS),0);
    lv_obj_add_event_cb(status,self_clicked,LV_EVENT_CLICKED,NULL);
    lv_obj_set_ext_click_area(status,BUTTON_REACH);
    lv_obj_set_flex_flow(status,LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(status,LV_FLEX_ALIGN_CENTER,LV_FLEX_ALIGN_CENTER,LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(status,10,0);
    wifi_mark=lv_label_create(status);
    lv_label_set_text(wifi_mark,LV_SYMBOL_WIFI);
    lv_obj_set_style_text_font(wifi_mark,&panel_font_14,0);
    /* Red until the network is joined, which is the one state of it that
     * asks for a look. */
    lv_obj_set_style_text_color(wifi_mark,lv_color_hex(RED),0);
    /* The battery of this panel, and not of the controller: that one has
     * its place at the top. Hidden until the power chip answers. */
    esp_power=lv_label_create(status);
    lv_label_set_text(esp_power,"");
    lv_obj_set_style_text_font(esp_power,&panel_font_14,0);
    lv_obj_set_style_text_color(esp_power,lv_color_hex(MUTED),0);
    lv_obj_add_flag(esp_power,LV_OBJ_FLAG_HIDDEN);
}
/* A size a person reads, out of a count of bytes.
 *
 * Gibibytes, because that is what an operating system counts in and what
 * the number on the box does not. One decimal below a hundred and none
 * above it: "9.4 GB" and "916 GB" are both four characters of meaning, and
 * "916.3" is one of noise.
 */
static void say_size(char *out,size_t room,uint64_t bytes)
{
    double gib=(double)bytes/(1024.0*1024.0*1024.0);
    if(gib<100.0)snprintf(out,room,"%.1f GB",gib);
    else snprintf(out,room,"%.0f GB",gib);
}
#ifdef PANEL_BOARD_P4
/* The picture of the game: the wide header that Steam keeps for it, 460 x
 * 215, over the whole width of its card and in place of the name of the
 * card. A picture of twice that size is halved, a larger one is cut to
 * that size round its middle, and a smaller one is not shown.
 *
 * The decoder is the one in LVGL (tjpgd.c), once for each picture and
 * each theme, into pixels of the panel in PSRAM. The two upper corners
 * take the round of the card in those pixels, so that each frame draws
 * the picture as a plain copy, with no mask. */
#define ART_W 460
#define ART_H 215
/* The room of the name under the picture, and the achievements under the
 * line below it. */
#define ART_NAME_ROOM 64
#define ART_ACHIEVEMENTS_Y (ART_H+ART_NAME_ROOM+12)
/* A picture past this size takes too long to decode on the panel. */
#define ART_LARGEST 4
/* The work memory of the decoder: about 3.5 KB at JD_SZBUF 512. */
#define ART_POOL 8192
static uint8_t *art_jpeg;
static size_t art_jpeg_size;
static uint32_t art_id;
static uint16_t *art_pixels;
static lv_image_dsc_t art_dsc;
typedef struct {
    const uint8_t *data;
    size_t size,at;
    int halve;
    int32_t left,top;
} art_read_t;
static size_t art_in(JDEC *jd,uint8_t *into,size_t want)
{
    art_read_t *read=jd->device;
    size_t n=read->size-read->at<want?read->size-read->at:want;
    if(into)memcpy(into,read->data+read->at,n);
    read->at+=n;
    return n;
}
static uint16_t rgb565(unsigned r,unsigned g,unsigned b){return (uint16_t)(((r&0xF8)<<8)|((g&0xFC)<<3)|(b>>3));}
/* One block from the decoder, with three bytes for each pixel in the
 * order blue, green, red, into the pixels of the card: halved where the
 * picture is twice the size, and cut round its middle. */
static int art_out(JDEC *jd,void *bitmap,JRECT *rect)
{
    art_read_t *read=jd->device;
    const uint8_t *rgb=bitmap;
    int w=rect->right-rect->left+1,step=1<<read->halve;
    for(int y=rect->top;y+step-1<=rect->bottom;y+=step){
        int32_t to_y=(y>>read->halve)-read->top;
        if(to_y<0||to_y>=ART_H)continue;
        for(int x=rect->left;x+step-1<=rect->right;x+=step){
            int32_t to_x=(x>>read->halve)-read->left;
            if(to_x<0||to_x>=ART_W)continue;
            unsigned sum[3]={0,0,0};
            for(int dy=0;dy<step;dy++)for(int dx=0;dx<step;dx++){
                const uint8_t *p=rgb+3*((y-rect->top+dy)*w+(x-rect->left+dx));
                sum[0]+=p[0];sum[1]+=p[1];sum[2]+=p[2];
            }
            unsigned n=(unsigned)(step*step);
            art_pixels[to_y*ART_W+to_x]=rgb565(sum[2]/n,sum[1]/n,sum[0]/n);
        }
    }
    return 1;
}
/* The two upper corners take the round of the card, with the colour
 * behind the card outside it and a soft edge. */
static void art_corners(uint32_t behind)
{
    int radius=CARD_RADIUS;
    lv_color_t back=lv_color_hex(behind);
    for(int y=0;y<radius;y++)for(int x=0;x<radius;x++){
        float dx=radius-(x+0.5f),dy=radius-(y+0.5f);
        float cover=radius-sqrtf(dx*dx+dy*dy)+0.5f;
        if(cover>=1)continue;
        lv_opa_t keep=cover<=0?LV_OPA_TRANSP:(lv_opa_t)(cover*LV_OPA_COVER);
        for(int side=0;side<2;side++){
            uint16_t *p=&art_pixels[y*ART_W+(side?ART_W-1-x:x)];
            lv_color_t was=lv_color_make((uint8_t)(((*p>>11)&0x1F)<<3),(uint8_t)(((*p>>5)&0x3F)<<2),
                                         (uint8_t)((*p&0x1F)<<3));
            lv_color_t mixed=lv_color_mix(was,back,keep);
            *p=rgb565(mixed.red,mixed.green,mixed.blue);
        }
    }
}
/* The picture into its pixels. False for a picture that does not decode,
 * that is too small or that is too large. */
static bool art_decode(void)
{
    if(!art_jpeg)return false;
    if(!art_pixels)art_pixels=lv_malloc(ART_W*ART_H*sizeof *art_pixels);
    void *pool=lv_malloc(ART_POOL);
    if(!art_pixels||!pool){lv_free(pool);return false;}
    memset(art_pixels,0,ART_W*ART_H*sizeof *art_pixels);
    art_dsc.header.magic=LV_IMAGE_HEADER_MAGIC;
    art_dsc.header.cf=LV_COLOR_FORMAT_RGB565;
    art_dsc.header.w=ART_W;
    art_dsc.header.h=ART_H;
    art_dsc.header.stride=ART_W*sizeof *art_pixels;
    art_dsc.data=(const uint8_t *)art_pixels;
    art_dsc.data_size=ART_W*ART_H*sizeof *art_pixels;
    art_read_t read={.data=art_jpeg,.size=art_jpeg_size};
    JDEC jd;
    bool good=jd_prepare(&jd,art_in,pool,ART_POOL,&read)==JDR_OK;
    if(good){
        read.halve=jd.width>=2*ART_W&&jd.height>=2*ART_H;
        int32_t w=jd.width>>read.halve,h=jd.height>>read.halve;
        good=w>=ART_W&&h>=ART_H&&jd.width<=ART_LARGEST*ART_W&&jd.height<=ART_LARGEST*ART_H;
        read.left=(w-ART_W)/2;read.top=(h-ART_H)/2;
        if(good)good=jd_decomp(&jd,art_out,0)==JDR_OK;
    }
    lv_free(pool);
    if(good)art_corners(BG);
    return good;
}
/* The card of the game with its picture, or with its name at the top. */
static void art_layout(bool on)
{
    if(!art_image||on==art_on)return;
    art_on=on;
    set_shown(art_image,on);
    set_shown(play_head,!on);
    lv_obj_set_style_border_post(play_box,on,0);
    name_top=on?ART_H:NAME_TOP;
    name_room=on?ART_NAME_ROOM:NAME_ROOM;
    int32_t said=on?ART_ACHIEVEMENTS_Y:ACHIEVEMENTS_Y;
    lv_obj_set_y(achievements_rule,name_top+name_room);
    lv_obj_set_y(achievements_said,said);
    lv_obj_set_y(achievement_count,said+36);
    char name[WHOLE_ROOM];
    snprintf(name,sizeof name,"%s",lv_label_get_text(playing_name));
    name_show(name);
}
/* The picture where the PC offers it for the game that runs, and the
 * screen has it. */
static void art_show(void)
{
    if(!art_image)return;
    lv_image_cache_drop(&art_dsc);
    lv_image_set_src(art_image,NULL);
    if(art_good)lv_image_set_src(art_image,&art_dsc);
    art_layout(art_good&&last_state_valid&&last_state.online&&last_state.art==art_id);
}
#endif
/* The name of the game, one line or two, in the middle of its room.
 *
 * An LVGL label centres across and not up and down, so a single line
 * would sit at the top of a box made for two. The text is measured
 * instead, and the label is made one line or two lines tall and placed in
 * the middle of the room between the line under "Now playing" and the
 * line over the achievements. Past two lines the rest is cut with an
 * ellipsis: a long name used to have the whole card, and it now stops
 * short of the count. */
static void name_show(const char *text)
{
    if(!playing_name)return;
    char whole[WHOLE_ROOM];
    text=panel_text_whole(text,whole,sizeof whole);
    int32_t line=lv_font_get_line_height(NAME_FONT);
    lv_point_t size;
    lv_text_get_size(&size,text,NAME_FONT,0,0,420,LV_TEXT_FLAG_NONE);
    int32_t lines=size.y>line?2:1;
    lv_obj_set_height(playing_name,lines*line);
    lv_obj_set_y(playing_name,NAME_AT+(NAME_SPACE-lines*line)/2);
    set_text(playing_name,text);
}
/* The battery of this panel, in the corner of the main screen.
 *
 * Read off the panel itself and not off the PC, so it does not wait for
 * online the way the numbers beside it do: a panel on its battery with
 * the PC off is exactly the case where somebody wants to see it.
 *
 * A symbol of the level beside the number, in five steps, because a
 * glance at a corner reads a shape before a figure. The cable is a plug
 * and no number, because a board with no cell behind the chip has
 * nothing to count. */
/* The state of the connection in the head. The wide screen names the PC
 * that answers, and the pill is as wide as its words, up to PILL_WORDS. */
static void connection_show(const panel_state_t *s)
{
#ifdef PANEL_BOARD_P4
    const char *said=!s->wifi?panel_text(TXT_WIFI_OFFLINE_NAME)
                    :!s->online?panel_text(TXT_PC_OFFLINE_NAME)
                    :s->host[0]?s->host:panel_text(TXT_PC_ONLINE_NAME);
    set_text(connection,said);
    lv_obj_set_width(connection,LV_MIN(text_width(lv_label_get_text(connection),&panel_font_16),PILL_WORDS));
#else
    set_text(connection,!s->wifi?panel_text(TXT_WIFI_OFFLINE):s->online?panel_text(TXT_PC_ONLINE):panel_text(TXT_PC_OFFLINE));
#endif
}
static void esp_power_show(const panel_state_t *s)
{
    if(!esp_power)return;
    if(s->esp_supply==PANEL_SUPPLY_UNKNOWN){
        set_shown(esp_power,false);
        return;
    }
    set_shown(esp_power,true);
    if(s->esp_supply==PANEL_SUPPLY_CABLE){
        set_text(esp_power,LV_SYMBOL_USB);
#ifdef PANEL_BOARD_P4
        set_text_colour(esp_power,MUTED);
#endif
        return;
    }
    int level=s->esp_battery<0?0:s->esp_battery>100?100:s->esp_battery;
    const char *shape=level>=90?LV_SYMBOL_BATTERY_FULL
                     :level>=65?LV_SYMBOL_BATTERY_3
                     :level>=40?LV_SYMBOL_BATTERY_2
                     :level>=15?LV_SYMBOL_BATTERY_1
                     :LV_SYMBOL_BATTERY_EMPTY;
    set_textf(esp_power,"%s%s %d %%",
                          s->esp_charging?LV_SYMBOL_CHARGE " ":"",shape,level);
#ifdef PANEL_BOARD_P4
    set_text_colour(esp_power,battery_colour(s->esp_battery,s->esp_charging,MUTED));
#endif
}
/* The screen of the pairing with the PC, over everything else while the
 * panel pairs. The left button opens the setup, for an address by hand.
 * The right one tries again after an end with no secret, or goes back for
 * a panel that keeps the secret it has. */
static bool pair_ended(panel_pairing_t phase)
{
    return phase==PANEL_PAIRING_REFUSED||phase==PANEL_PAIRING_EXPIRED
        ||phase==PANEL_PAIRING_NOT_FOUND;
}
static void pair_right_clicked(lv_event_t *e)
{
    (void)e;
    feedback();
    if(send_action)send_action(pair_ended(last_state.pairing)?PANEL_PAIR:PANEL_PAIR_CANCEL);
}
static void pair_show(const panel_state_t *s)
{
    if(!pair_screen){
        if(overlay){lv_obj_delete(overlay);overlay=NULL;}
        pair_screen=square_layer();
        text_at(pair_screen,panel_text(TXT_PAIR_TITLE),24,28,432,&panel_font_24,ACCENT_TEXT);
        pair_text=text_at(pair_screen,"",24,84,432,&panel_font_18,TEXT);
        lv_label_set_long_mode(pair_text,LV_LABEL_LONG_WRAP);
        pair_code=text_at(pair_screen,"",24,214,432,&panel_font_32,TEXT);
        center_text(pair_code);
        lv_obj_set_style_text_letter_space(pair_code,6,0);
        pair_pc=text_at(pair_screen,"",24,276,432,&panel_font_16,MUTED);
        center_text(pair_pc);
        pair_left=button(pair_screen,panel_text(TXT_SETUP),24,396,208,60,clicked,PANEL_SETUP);
        pair_right=button(pair_screen,panel_text(TXT_CANCEL),248,396,208,60,pair_right_clicked,0);
        pair_right_label=lv_obj_get_child(pair_right,0);
    }
    static const panel_text_id_t says[]={
        [PANEL_PAIRING_SEARCH]=TXT_PAIR_SEARCH,[PANEL_PAIRING_ASK]=TXT_PAIR_ASK,
        [PANEL_PAIRING_WAIT]=TXT_PAIR_WAIT,[PANEL_PAIRING_DONE]=TXT_PAIR_DONE,
        [PANEL_PAIRING_BUSY]=TXT_PAIR_BUSY,[PANEL_PAIRING_NO_ANSWER]=TXT_PAIR_NO_ANSWER,
        [PANEL_PAIRING_REFUSED]=TXT_PAIR_REFUSED,[PANEL_PAIRING_EXPIRED]=TXT_PAIR_EXPIRED,
        [PANEL_PAIRING_NOT_FOUND]=TXT_PAIR_NOT_FOUND};
    set_text(pair_text,panel_text(says[s->pairing]));
    /* "482913" as "482 913", which is easier to compare. */
    char code[12]="";
    if(s->pair_code[0])snprintf(code,sizeof code,"%.3s %.3s",s->pair_code,s->pair_code+3);
    set_text(pair_code,code);
    char pc[96]="";
    if(s->pair_pc[0]&&s->pair_address[0]){
        char both[80];
        snprintf(both,sizeof both,"%s (%s)",s->pair_pc,s->pair_address);
        snprintf(pc,sizeof pc,panel_text(TXT_PAIR_PC),both);
    }else if(s->pair_pc[0]||s->pair_address[0])
        snprintf(pc,sizeof pc,panel_text(TXT_PAIR_PC),s->pair_pc[0]?s->pair_pc:s->pair_address);
    set_text(pair_pc,pc);
    bool ended=pair_ended(s->pairing),done=s->pairing==PANEL_PAIRING_DONE;
    bool right=!done&&(ended||s->pair_can_cancel);
    if(right==lv_obj_has_flag(pair_right,LV_OBJ_FLAG_HIDDEN)){
        if(right)lv_obj_remove_flag(pair_right,LV_OBJ_FLAG_HIDDEN);else lv_obj_add_flag(pair_right,LV_OBJ_FLAG_HIDDEN);
    }
    set_text(pair_right_label,panel_text(ended?TXT_PAIR_AGAIN:TXT_CANCEL));
    /* The accent for the way forward, and not for the way back. */
    lv_obj_set_style_bg_color(pair_right,lv_color_hex(ended?ACCENT:BUTTON),0);
    lv_obj_set_style_text_color(pair_right,lv_color_hex(ended?ON_ACCENT:TEXT),0);
    if(done==!lv_obj_has_flag(pair_left,LV_OBJ_FLAG_HIDDEN)){
        if(done)lv_obj_add_flag(pair_left,LV_OBJ_FLAG_HIDDEN);else lv_obj_remove_flag(pair_left,LV_OBJ_FLAG_HIDDEN);
    }
}
void panel_ui_art(uint32_t id,uint8_t *jpeg,size_t size)
{
#ifdef PANEL_BOARD_P4
    free(art_jpeg);
    art_jpeg=jpeg;art_jpeg_size=size;art_id=id;
    art_good=art_decode();
    if(!art_good){free(art_jpeg);art_jpeg=NULL;art_jpeg_size=0;art_id=0;}
    art_show();
#else
    (void)id;(void)size;
    free(jpeg);
#endif
}
void panel_ui_update(const panel_state_t *s)
{
    /* Before the test for a new state: the history moves on without one,
     * and a PC that is gone sends none. */
    history_show();
    /* Repeated label_set_text_fmt calls allocate and invalidate even unchanged
     * values. Status is polled at 3 s; idle 200 ms UI ticks need no redraw.
     * A padding-only difference can merely cause an extra update, never hide one. */
    if(last_state_valid && memcmp(&last_state,s,sizeof(*s))==0)return;
    memcpy(&last_state,s,sizeof(*s));last_state_valid=true;
    set_text(sound_status,s->sound_error?panel_text(TXT_NO_AUDIO):panel_text(TXT_SPEAKER));
    if(s->setup){
        settings_forget();pads_forget();pc_forget();sensor_close();look_close();profile_close();self_forget();
        if(!setup_screen){
            if(overlay){lv_obj_delete(overlay);overlay=NULL;}
            setup_screen=square_layer();
            text_at(setup_screen,panel_text(TXT_SETUP_TITLE),24,28,432,&panel_font_24,ACCENT_TEXT);
            setup_text=text_at(setup_screen,"",24,96,432,&panel_font_18,TEXT);lv_label_set_long_mode(setup_text,LV_LABEL_LONG_WRAP);
            text_at(setup_screen,panel_text(TXT_SETUP_STOP),24,428,432,&panel_font_16,MUTED);
        }
        lv_label_set_text_fmt(setup_text,panel_text(TXT_SETUP_STEPS),s->setup_ssid,s->setup_password);return;
    }
    if(s->pairing!=PANEL_PAIRING_NONE){
        settings_forget();pads_forget();pc_forget();sensor_close();look_close();profile_close();self_forget();
        pair_show(s);return;
    }
    if(pair_screen){lv_obj_delete(pair_screen);pair_screen=NULL;}
    connection_show(s);
    set_bg(dot,s->online?palette.online:palette.offline);
    pads_head(s);
    pads_show(s);
    led_show(s);
    cpu_show(s);
    pc_show(s);
    self_show(s);
    update_layer_show(s);
    esp_power_show(s);
    bool audio=s->online&&s->volume>=0;
    set_text(audio_status,!audio?"--":s->muted?panel_text(TXT_MUTED):panel_text(TXT_ACTIVE));
    lv_obj_t *track=lv_obj_get_user_data(audio_toggle);set_bg(track,audio&&!s->muted?ACCENT:EDGE);lv_obj_set_x(audio_knob,audio&&!s->muted?27:3);
    if(audio)set_readingf(volume,"%d %%",s->volume);else set_reading(volume,"-- %");
    for(int i=0;i<6;i++){bool enabled=s->online&&(i>=3||audio);if(enabled)lv_obj_remove_state(controls[i],LV_STATE_DISABLED);else lv_obj_add_state(controls[i],LV_STATE_DISABLED);}
    /* One card, two faces. Offline with an address to wake at shows the
     * wake button; anything else shows the three, greyed where they cannot
     * be used. A panel that never met a PC with a wired card has no address
     * and keeps the three, because a wake button with nothing to name is
     * worse than none. */
    bool offer_wake=!s->online&&s->can_wake;
    for(int i=PANEL_SUSPEND;i<=PANEL_POWEROFF;i++){
        if(offer_wake)set_shown(controls[i],false);
        else set_shown(controls[i],true);
    }
    if(offer_wake){set_shown(wake_button,true);set_shown(wake_what,true);}
    else{set_shown(wake_button,false);set_shown(wake_what,false);}
    temperatures_show(s);
    if(s->online&&s->gpu_watts>=0)set_readingf(power_value,"%d W",s->gpu_watts);else set_reading(power_value,"-- W");
#ifdef PANEL_BOARD_P4
    sensor_load(sensor_bars[0],s->online?s->pc.cpu_load:-1);
    sensor_load(sensor_bars[1],s->online?s->gpu_load:-1);
#endif
    card_show(s);
    set_text(message,s->message);
    if(s->message[0])set_shown(message,true);
    else set_shown(message,false);
#ifdef PANEL_BOARD_P4
    set_shown(page_dots,!s->message[0]);
#endif
    /* The mark for the network. It answers one question, whether the panel
     * is on the network, and leaves whether the PC answers to the dot at
     * the top: a mark that meant both would say nothing about either. */
    if(wifi_mark)set_text_colour(wifi_mark,s->wifi?MUTED:RED);
    /* The second page. Offline leaves every one of these at a dash rather
     * than at the last thing the PC said, which would read as current. */
    if(mode_now){
        set_text(mode_now,!s->online?"--":
                          s->game_mode?panel_text(TXT_MODE_GAME):panel_text(TXT_MODE_DESKTOP));
        set_text(mode_caption,s->game_mode?panel_text(TXT_TO_DESKTOP):panel_text(TXT_TO_GAME));
        /* The button carries where it goes, so the press is the target and
         * never "the other one". See PANEL_DESKTOP_MODE in ui.h. */
        lv_obj_remove_event_cb(mode_button,clicked);
        lv_obj_add_event_cb(mode_button,clicked,LV_EVENT_CLICKED,
                            (void *)(intptr_t)(s->game_mode?PANEL_DESKTOP_MODE:PANEL_GAME_MODE));
        if(s->online)lv_obj_remove_state(mode_button,LV_STATE_DISABLED);
        else lv_obj_add_state(mode_button,LV_STATE_DISABLED);
    }
    int shown=s->online&&s->drive_count>0?s->drive_count:0;
    if(shown>PANEL_DRIVES)shown=PANEL_DRIVES;
    for(int i=0;i<PANEL_DRIVES;i++){
        if(!drive_rows[i])break;
        if(i>=shown){set_shown(drive_rows[i],false);continue;}
        set_shown(drive_rows[i],true);
        set_text(drive_names[i],s->drives[i].name);
        char left[24],whole[24];
        say_size(left,sizeof(left),s->drives[i].free);
        say_size(whole,sizeof(whole),s->drives[i].total);
        set_textf(drive_free[i],"%s %s / %s",left,panel_text(TXT_FREE),whole);
        /* The bar fills with what is used, because a bar that fills as a
         * drive empties reads backwards. A total of nought would divide by
         * nought, and drives() never sends one. */
        uint64_t total=s->drives[i].total;
        uint64_t used=total>s->drives[i].free?total-s->drives[i].free:0;
        int width=total?(int)((used*DRIVE_BAR_WIDTH)/total):0;
        bar_to(drive_bars[i],width);
        /* Red where a drive is nearly full, which is the one thing about a
         * drive somebody wants to see without reading. What is left says it
         * in red too: in the red accent every bar is red. */
        bool full=total&&used*10>=total*9;
        set_bg(drive_bars[i],full?RED:ACCENT);
        set_text_colour(drive_free[i],full?RED:MUTED);
    }
    if(no_drives){
        if(shown==0)set_shown(no_drives,true);
        else set_shown(no_drives,false);
    }
    /* The third page. */
#ifdef PANEL_BOARD_P4
    art_layout(art_good&&s->online&&s->art==art_id);
#endif
    if(playing_name)
        name_show(s->online&&s->playing[0]?s->playing:panel_text(TXT_NOTHING_PLAYING));
    /* A dash for nothing to count, the same dash the temperatures show.
     * Nought of sixty is a real answer about a game, and no game is not
     * that answer. */
    if(achievement_count){
        if(s->online&&s->playing[0]&&s->achievements_total>0)
            set_textf(achievement_count,"%d / %d",
                                  s->achievements_done,s->achievements_total);
        else set_text(achievement_count,"--");
    }
    /* The fourth page: the time, and the date under it, or dashes and a
     * word until the network has set the clock. */
    if(clock_digits){
        bool known=s->clock_set&&s->weekday>=0&&s->weekday<=6&&s->month>=1&&s->month<=12;
        char text[64];
        if(known)snprintf(text,sizeof text,"%02d:%02d",s->hour,s->minute);
        else snprintf(text,sizeof text,"--:--");
        set_text(clock_digits,text);
        /* Nothing in the head until the network set the clock. */
        if(head_clock)set_text(head_clock,known?text:"");
        if(known)panel_text_date(text,sizeof text,s->weekday,s->day,s->month);
        else snprintf(text,sizeof text,"%s",panel_text(TXT_CLOCK_UNSET));
        set_text(clock_date,text);
    }
}
