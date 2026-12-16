// SPDX-FileCopyrightText: 2026 caed1994
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The start screen of the wide screen of the Elecrow board, 1024 x 600. This
// target is built with PANEL_BOARD_P4. At each place of the band it holds:
//
// - the two pages on the screen, and no third at an edge;
// - one gap between each two cards, in a page and between the two pages;
// - the outer edges of the cards on the edges of the card of the sensors;
// - each page filled down to the same line, one gap over the sensors;
// - the time in the head, clear of the two places to tap there.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "lvgl.h"
#include "panel_screen.h"
#include "ui.h"

#ifndef PANEL_BOARD_P4
#error "check_wide needs PANEL_BOARD_P4"
#endif

#define GAP 12
#define STEP 472

static lv_obj_t *find_band(lv_obj_t *root)
{
    if(lv_obj_get_scroll_dir(root)==LV_DIR_HOR&&lv_obj_get_child_count(root)==PANEL_PAGES)return root;
    for(unsigned i=0;i<lv_obj_get_child_count(root);i++){lv_obj_t *f=find_band(lv_obj_get_child(root,i));if(f)return f;}
    return NULL;
}
static lv_obj_t *label(lv_obj_t *root,const char *text)
{
    if(lv_obj_has_flag(root,LV_OBJ_FLAG_HIDDEN))return NULL;
    if(lv_obj_check_type(root,&lv_label_class)&&strcmp(lv_label_get_text(root),text)==0)return root;
    for(unsigned i=0;i<lv_obj_get_child_count(root);i++){lv_obj_t *f=label(lv_obj_get_child(root,i),text);if(f)return f;}
    return NULL;
}
/* The child of the screen that holds this object. */
static lv_obj_t *on_screen(lv_obj_t *o)
{
    while(lv_obj_get_parent(o)!=lv_screen_active())o=lv_obj_get_parent(o);
    return o;
}
static lv_area_t area(lv_obj_t *o){lv_area_t a;lv_obj_get_coords(o,&a);return a;}
static bool apart(lv_area_t a,lv_area_t b){return a.x2<b.x1||b.x2<a.x1||a.y2<b.y1||b.y2<a.y1;}
/* The left, right and lowest edge of the cards of a page, and the count of
 * pairs of cards with one gap between them. */
typedef struct { int32_t left,right,low,top; } edges_t;
static edges_t page_edges(lv_obj_t *page)
{
    edges_t e={INT32_MAX,INT32_MIN,INT32_MIN,INT32_MAX};
    unsigned n=lv_obj_get_child_count(page);
    assert(n>0);
    for(unsigned i=0;i<n;i++){
        lv_area_t a=area(lv_obj_get_child(page,i));
        if(a.x1<e.left)e.left=a.x1;
        if(a.x2>e.right)e.right=a.x2;
        if(a.y2>e.low)e.low=a.y2;
        if(a.y1<e.top)e.top=a.y1;
        /* Two cards side by side or one over the other: one gap apart. */
        for(unsigned j=0;j<i;j++){
            lv_area_t b=area(lv_obj_get_child(page,j));
            bool beside=a.y1<=b.y2&&b.y1<=a.y2,over=a.x1<=b.x2&&b.x1<=a.x2;
            assert(!(beside&&over));
            if(beside){int32_t gap=a.x1>b.x2?a.x1-b.x2-1:b.x1-a.x2-1;assert(gap==GAP);}
            if(over){int32_t gap=a.y1>b.y2?a.y1-b.y2-1:b.y1-a.y2-1;assert(gap==GAP);}
        }
    }
    return e;
}
static void flush(lv_display_t *display,const lv_area_t *a,uint8_t *data){(void)a;(void)data;lv_display_flush_ready(display);}
static uint8_t pixels[PANEL_SCREEN_W*PANEL_SCREEN_H*4];
int main(void)
{
    lv_init();
    lv_display_t *display=lv_display_create(PANEL_SCREEN_W,PANEL_SCREEN_H);
    lv_display_set_color_format(display,LV_COLOR_FORMAT_XRGB8888);
    lv_display_set_buffers(display,pixels,NULL,sizeof(pixels),LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display,flush);
    panel_settings_t settings={.brightness=70,.sound_volume=30};
    panel_ui_create(NULL,NULL,NULL,&settings);
    panel_state_t state={.online=true,.wifi=true,.volume=42,.cpu_temp=49,.gpu_temp=56,.gpu_watts=78,
                         .clock_set=true,.hour=18,.minute=42,.weekday=3,.day=1,.month=10};
    panel_ui_update(&state);
    lv_obj_update_layout(lv_screen_active());
    lv_obj_t *band=find_band(lv_screen_active());
    assert(band);
    /* The card of the sensors, and Settings under it. */
    lv_area_t foot=area(on_screen(label(lv_screen_active(),"GPU-WATT")));
    lv_area_t settings_row=area(on_screen(label(lv_screen_active(),"Settings")));
    assert(foot.y2<settings_row.y1);
    assert(settings_row.y2<PANEL_SCREEN_H);
    lv_area_t seen=area(band);
    int checked=0;
    for(int place=0;place<PANEL_PAGES;place++){
        lv_obj_scroll_to_x(band,place*STEP,LV_ANIM_OFF);
        lv_obj_update_layout(band);
        /* The last page stands on the right, beside the one before it. */
        int left=place<PANEL_PAGES-1?place:PANEL_PAGES-2;
        assert(lv_obj_get_scroll_x(band)==left*STEP);
        edges_t one=page_edges(lv_obj_get_child(band,left)),two=page_edges(lv_obj_get_child(band,left+1));
        /* The two pages fill the band, and the edges of the band are those
         * of the cards of the sensors, to the pixel that 3 fields of one
         * width can give. */
        assert(two.left-one.right-1==GAP);
        assert(one.left==foot.x1);
        assert(two.right-foot.x2<=1&&two.right>=foot.x2);
        assert(one.left>=seen.x1&&two.right<=seen.x2);
        assert(one.top==two.top&&one.top==seen.y1);
        assert(one.low==two.low&&foot.y1-one.low-1==GAP);
        /* No third page shows: the band ends one card margin past them. */
        for(int other=0;other<PANEL_PAGES;other++){
            if(other==left||other==left+1)continue;
            lv_area_t a=area(lv_obj_get_child(band,other));
            assert(a.x2-10<seen.x1||a.x1+10>seen.x2);
        }
        checked++;
    }
    /* The time in the head, clear of the two places to tap there. */
    lv_obj_t *time=label(lv_screen_active(),"18:42");
    assert(time);
    lv_area_t clock=area(time);
    assert(clock.y2<57);
    unsigned taps=0;
    for(unsigned i=0;i<lv_obj_get_child_count(lv_screen_active());i++){
        lv_obj_t *o=lv_obj_get_child(lv_screen_active(),i);
        lv_area_t a=area(o);
        /* Each part of the screen on the screen. */
        assert(a.x1>=0&&a.y1>=0&&a.x2<PANEL_SCREEN_W&&a.y2<PANEL_SCREEN_H);
        if(a.y1==0&&lv_obj_has_flag(o,LV_OBJ_FLAG_CLICKABLE)&&o!=time){
            assert(apart(clock,a));
            taps++;
        }
    }
    assert(taps==2);
    printf("OK: %d places of the band, two pages each, one gap of %d between each two cards, "
           "and the time clear of the head.\n",checked,GAP);
    return 0;
}
