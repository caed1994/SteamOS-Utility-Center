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
//
// And on the page of the panel, in English and German: the frames in
// movement with the wait for a buffer, which the square screen has no room
// for, on the first screen of the page.
//
// And on the settings, the controllers, the PC and the panel, the pages
// over the start screen:
//
// - their cards in two columns in the middle of the screen, a gap apart,
//   both columns from the same height and each with a gap between cards;
// - Back as far out from the cards as on the square screen, and the
//   button on the right of the head of the settings as far from its edge;
// - the line under the head from one edge to the other;
// - the controllers and the PC on the screen, with no scroll.
//
// And the look of the wide screen (check_look):
//
// - the card of the sensors 60 high, with a bar of the load under the
//   processor and under the card;
// - a mark for each page in the bottom row, the two on the screen long
//   and lit, and none while a message is there;
// - the name of each card in one font, and its sign in the accent colour;
// - the sign of an empty card large above its words, and drawn whole;
// - a large tile for each controller, its level in large digits;
// - the load of the PC in a card of its own, gone while the PC is off;
// - the rounder corners of the cards and of the buttons, and no border
//   in sight on either;
// - the sign, the two lines of words and the switch of the sound on one
//   middle line.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "lvgl.h"
#include "panel_fonts.h"
#include "panel_frames.h"
#include "panel_screen.h"
#include "panel_text.h"
#include "panel_theme.h"
#include "ui.h"

#ifndef PANEL_BOARD_P4
#error "check_wide needs PANEL_BOARD_P4"
#endif

LV_FONT_DECLARE(panel_count_font);

#define GAP 12
#define STEP 472
/* The cards of a page over the start screen, and where its two columns
 * start. */
#define CARD_W 440
#define SIDE_LEFT ((PANEL_SCREEN_W-2*CARD_W-GAP)/2)
#define SIDE_RIGHT (SIDE_LEFT+CARD_W+GAP)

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
/* Four frames of a swipe: the lead, the draw time, the interval, and the
 * wait for a buffer in the draw, in us. They take two, three, two and four
 * periods of the panel. */
static void count_frames(void)
{
    static const int64_t frames[][4]={{2000,29000,33150,5000},{3000,31000,49725,12000},
                                       {2000,30000,33150,7000},{9000,45000,66300,21000}};
    panel_frames_reset(&panel_frames);
    panel_frames_period(&panel_frames,16575);
    int64_t shown=1000000;
    panel_frames_begin(&panel_frames,shown-20000);
    panel_frames_drawn(&panel_frames,shown-10000);
    panel_frames_shown(&panel_frames,shown);
    for(unsigned i=0;i<sizeof frames/sizeof *frames;i++){
        int64_t begun=shown+frames[i][0];
        panel_frames_begin(&panel_frames,begun);
        panel_frames_wait_begin(&panel_frames,begun+1000);
        panel_frames_wait_end(&panel_frames,begun+1000+frames[i][3]);
        panel_frames_drawn(&panel_frames,begun+frames[i][1]);
        shown+=frames[i][2];
        panel_frames_shown(&panel_frames,shown);
    }
    assert(panel_frames.counted==4);
}
/* The text of a label in one line in its box. */
static bool fits(lv_obj_t *o)
{
    lv_point_t size;
    lv_text_get_size(&size,lv_label_get_text(o),lv_obj_get_style_text_font(o,0),0,0,
                     LV_COORD_MAX,LV_TEXT_FLAG_NONE);
    return size.x<=lv_obj_get_width(o);
}
/* The cards that show on a page, in the page and in its columns of flex. */
typedef struct { lv_area_t at[24]; int count; } cards_t;
static void cards_in(lv_obj_t *o,cards_t *cards)
{
    for(unsigned i=0;i<lv_obj_get_child_count(o);i++){
        lv_obj_t *child=lv_obj_get_child(o,i);
        if(lv_obj_has_flag(child,LV_OBJ_FLAG_HIDDEN))continue;
        if(lv_obj_get_style_layout(child,0)==LV_LAYOUT_FLEX){cards_in(child,cards);continue;}
        if(lv_obj_get_class(child)!=&lv_obj_class||lv_obj_get_width(child)!=CARD_W)continue;
        assert(cards->count<(int)(sizeof cards->at/sizeof *cards->at));
        cards->at[cards->count++]=area(child);
    }
}
/* A page over the start screen, opened over a new start screen. See the
 * head of this file. Gives the count of its cards. */
static int check_side(void (*open)(void),const panel_state_t *state,bool on_screen_only)
{
    panel_settings_t settings={.brightness=70,.sound_volume=30};
    panel_ui_create(NULL,NULL,NULL,&settings);
    panel_ui_update(state);
    open();
    lv_obj_update_layout(lv_screen_active());
    lv_obj_t *page=lv_obj_get_child(lv_screen_active(),-1);
    cards_t cards={.count=0};
    cards_in(page,&cards);
    int32_t top[2]={INT32_MAX,INT32_MAX},low=INT32_MIN;
    for(int i=0;i<cards.count;i++){
        lv_area_t a=cards.at[i];
        assert(a.x1==SIDE_LEFT||a.x1==SIDE_RIGHT);
        int side=a.x1==SIDE_RIGHT;
        if(a.y1<top[side])top[side]=a.y1;
        if(a.y2>low)low=a.y2;
        for(int j=0;j<i;j++){
            lv_area_t b=cards.at[j];
            if(b.x1!=a.x1)continue;
            assert(a.y1>b.y2+GAP||b.y1>a.y2+GAP);
        }
    }
    assert(top[0]!=INT32_MAX&&top[0]==top[1]&&top[0]>62);
    if(on_screen_only)assert(low<PANEL_SCREEN_H);
    lv_area_t back=area(lv_obj_get_parent(label(page,panel_text(TXT_BACK))));
    assert(back.x1+8==SIDE_LEFT);
    lv_obj_t *language=label(page,panel_language_name(PANEL_GERMAN));
    if(language)assert(PANEL_SCREEN_W-1-area(lv_obj_get_parent(language)).x2==back.x1);
    bool line=false;
    for(unsigned i=0;i<lv_obj_get_child_count(page);i++){
        lv_area_t a=area(lv_obj_get_child(page,i));
        if(a.y1==62&&a.y2==62)line=a.x1==0&&a.x2==PANEL_SCREEN_W-1;
    }
    assert(line);
    return cards.count;
}
/* The objects under "root" with this height and this background, in the
 * order of the tree. */
static int with_bg(lv_obj_t *root,int32_t high,uint32_t rgb,lv_obj_t **found,int room)
{
    int n=0;
    for(unsigned i=0;i<lv_obj_get_child_count(root);i++){
        lv_obj_t *child=lv_obj_get_child(root,i);
        if(lv_obj_get_height(child)==high&&lv_obj_get_style_bg_opa(child,0)==LV_OPA_COVER&&
           lv_color_eq(lv_obj_get_style_bg_color(child,0),lv_color_hex(rgb))&&n<room)found[n++]=child;
        n+=with_bg(child,high,rgb,found+n,room-n);
    }
    return n;
}
/* The marks of the pages: the child of the screen with one child for
 * each page, each 8 high. */
static lv_obj_t *find_dots(void)
{
    lv_obj_t *screen=lv_screen_active();
    for(unsigned i=0;i<lv_obj_get_child_count(screen);i++){
        lv_obj_t *o=lv_obj_get_child(screen,i);
        if(lv_obj_get_child_count(o)!=PANEL_PAGES)continue;
        bool marks=true;
        for(unsigned j=0;j<PANEL_PAGES;j++)marks=marks&&lv_obj_get_height(lv_obj_get_child(o,j))==8;
        if(marks)return o;
    }
    return NULL;
}
/* The places of the two lit marks, or -1. */
static int dots_lit(lv_obj_t *dots,int *second)
{
    int first=-1;*second=-1;
    for(int i=0;i<PANEL_PAGES;i++){
        lv_obj_t *dot=lv_obj_get_child(dots,i);
        if(lv_obj_has_flag(dot,LV_OBJ_FLAG_HIDDEN)||lv_obj_get_width(dot)!=22)continue;
        if(first<0)first=i;else *second=i;
    }
    return first;
}
/* The sign of a card or a page with nothing to show: a child of its words,
 * twice its size, in the middle over them, and drawn whole. */
static void check_empty(lv_obj_t *words)
{
    assert(words&&lv_obj_get_child_count(words)==1);
    lv_obj_t *sign=lv_obj_get_child(words,0);
    assert(lv_obj_check_type(sign,&lv_image_class));
    assert(lv_image_get_scale(sign)==2*LV_SCALE_NONE);
    lv_area_t box=area(sign),text=area(words);
    int32_t half=lv_area_get_width(&box)/2;
    lv_area_t drawn={box.x1-half,box.y1-half,box.x2+half,box.y2+half};
    lv_area_t seen=drawn;
    assert(lv_obj_area_is_visible(sign,&seen));
    assert(seen.x1==drawn.x1&&seen.y1==drawn.y1&&seen.x2==drawn.x2&&seen.y2==drawn.y2);
    assert(drawn.y2+12+1==text.y1);
    assert(LV_ABS((drawn.x1+drawn.x2)-(text.x1+text.x2))<=1);
}
/* The track of the switch after the words of the card of the sound. */
static lv_obj_t *track_of(lv_obj_t *sound,int32_t at){return lv_obj_get_child(lv_obj_get_child(sound,at+2),0);}
static void check_look(void)
{
    panel_palette_t colours=panel_palette(0,0);
    panel_settings_t settings={.brightness=70,.sound_volume=30};
    panel_ui_create(NULL,NULL,NULL,&settings);
    panel_state_t state={.online=true,.wifi=true,.volume=42,.cpu_temp=49,.gpu_temp=56,.gpu_watts=78,
                         .gpu_load=87,.vram_used=8ULL<<30,.vram_total=16ULL<<30};
    state.pc.cpu_load=12;state.pc.memory_used=8ULL<<30;state.pc.memory_total=32ULL<<30;
    panel_ui_update(&state);
    lv_obj_update_layout(lv_screen_active());
    /* The card of the sensors, and the load under two of the three. */
    lv_obj_t *foot=on_screen(label(lv_screen_active(),"GPU-WATT"));
    assert(lv_obj_get_height(foot)==60);
    assert(lv_obj_get_style_radius(foot,0)==10);
    lv_obj_t *bars[4];
    assert(with_bg(foot,6,colours.accent,bars,4)==2);
    assert(lv_obj_get_width(bars[0])==273*12/100&&lv_obj_get_width(bars[1])==273*87/100);
    assert(area(bars[1]).x1>area(label(foot,"GPU")).x1-40);
    /* The marks of the pages, on the start page. */
    lv_obj_t *dots=find_dots();
    assert(dots&&!lv_obj_has_flag(dots,LV_OBJ_FLAG_HIDDEN));
    int second,first=dots_lit(dots,&second);
    assert(first==0&&second==1);
    lv_area_t row=area(dots),one=area(lv_obj_get_child(dots,0)),last=area(lv_obj_get_child(dots,PANEL_PAGES-1));
    assert(LV_ABS(one.x1+last.x2-(PANEL_SCREEN_W-1))<=1);
    assert(row.y1>area(foot).y2&&row.y2<PANEL_SCREEN_H);
    assert(apart(row,area(on_screen(label(lv_screen_active(),"Settings")))));
    /* The name of each card in one font, with no capitals, and the sign
     * before it in the accent colour. */
    static const panel_text_id_t names[]={TXT_PC_AUDIO_NAME,TXT_PC_VOLUME_NAME,TXT_PC_CONTROL_NAME,TXT_MODE,
                                          TXT_DRIVES,TXT_PLAYING,TXT_LED_DESKTOP,TXT_LED_GAME,TXT_CPU_TITLE,
                                          TXT_CPU_RUNNING};
    lv_obj_t *band=find_band(lv_screen_active());
    for(unsigned i=0;i<sizeof names/sizeof *names;i++){
        lv_obj_t *name=label(band,panel_text(names[i]));
        assert(name&&lv_obj_get_style_text_font(name,0)==&panel_font_16);
        if(names[i]==TXT_PC_VOLUME_NAME)continue;
        lv_obj_t *sign=NULL,*card=lv_obj_get_parent(name);
        for(unsigned j=0;j<lv_obj_get_child_count(card);j++)
            if(lv_obj_check_type(lv_obj_get_child(card,j),&lv_image_class)){sign=lv_obj_get_child(card,j);break;}
        assert(sign&&area(sign).x2<area(name).x1);
        assert(lv_color_eq(lv_obj_get_style_image_recolor(sign,0),lv_color_hex(colours.accent_text)));
    }
    assert(!label(band,panel_text(TXT_PC_AUDIO))&&!label(band,panel_text(TXT_PC_CONTROL)));
    lv_obj_t *to_game=lv_obj_get_parent(label(band,panel_text(TXT_TO_GAME)));
    assert(lv_obj_get_style_radius(to_game,0)==8);
    assert(lv_obj_get_style_border_opa(to_game,0)==LV_OPA_TRANSP&&lv_obj_get_style_border_opa(foot,0)==LV_OPA_TRANSP);
    /* The head of the card of the sound. The sum of the two edges is twice
     * the middle, so 2 is one pixel. */
    lv_obj_t *title=label(band,panel_text(TXT_PC_AUDIO_NAME)),*sound=lv_obj_get_parent(title);
    int32_t at=(int32_t)lv_obj_get_index(title);
    lv_area_t sign=area(lv_obj_get_child(sound,at-1)),said=area(lv_obj_get_child(sound,at+1));
    lv_area_t track=area(track_of(sound,at));
    assert(lv_obj_check_type(lv_obj_get_child(sound,at-1),&lv_image_class)&&lv_area_get_height(&track)==28);
    int32_t middle=sign.y1+sign.y2;
    assert(LV_ABS(area(title).y1+said.y2-middle)<=2&&LV_ABS(track.y1+track.y2-middle)<=2);
    /* A drive less: the sign over the words. */
    check_empty(label(band,panel_text(TXT_NO_DRIVES)));
    /* The marks follow the band, to the last two pages. */
    for(int place=0;place<PANEL_PAGES;place++){
        lv_obj_scroll_to_x(band,place*STEP,LV_ANIM_OFF);
        lv_obj_update_layout(band);
        int left=place<PANEL_PAGES-1?place:PANEL_PAGES-2;
        first=dots_lit(dots,&second);
        assert(first==left&&second==left+1);
    }
    /* A message takes the place of the marks. */
    snprintf(state.message,sizeof state.message,"%s","PC not found");
    panel_ui_update(&state);
    assert(lv_obj_has_flag(dots,LV_OBJ_FLAG_HIDDEN));
    state.message[0]=0;
    panel_ui_update(&state);
    assert(!lv_obj_has_flag(dots,LV_OBJ_FLAG_HIDDEN));
    /* The controllers: a tile each, two rows down to 20 over the bottom,
     * and the level in large digits with the per cent sign on their base
     * line. */
    static const panel_pad_t pads[]={{"Steam Controller 1",93,false},{"PlayStation Controller",100,true},
                                     {"Steam Controller 2",8,false},{"8BitDo Ultimate 2C",-1,false}};
    memcpy(state.pads,pads,sizeof pads);
    state.pad_count=4;
    panel_ui_update(&state);
    panel_ui_pads_open();
    lv_obj_update_layout(lv_screen_active());
    lv_obj_t *page=lv_obj_get_child(lv_screen_active(),-1);
    lv_obj_t *digits=label(page,"93");
    assert(digits&&lv_obj_get_style_text_font(digits,0)==&panel_count_font);
    lv_obj_t *tile=lv_obj_get_parent(digits);
    assert(area(tile).y2==PANEL_SCREEN_H-20-1-lv_obj_get_height(tile)-GAP);
    lv_obj_t *unit=label(tile,"%");
    assert(unit&&area(unit).x1>area(digits).x2);
    const lv_font_t *big=&panel_count_font,*small=lv_obj_get_style_text_font(unit,0);
    assert(area(digits).y1+big->line_height-big->base_line==area(unit).y1+small->line_height-small->base_line);
    assert(label(page,"%" " " LV_SYMBOL_CHARGE)&&label(page,"--"));
    lv_obj_t *low=lv_obj_get_parent(label(page,"8"));
    assert(area(low).y2==PANEL_SCREEN_H-20-1);
    /* The load of the PC, and none while it is off. */
    panel_ui_create(NULL,NULL,NULL,&settings);
    panel_ui_update(&state);
    panel_ui_pc_open();
    lv_obj_update_layout(lv_screen_active());
    page=lv_obj_get_child(lv_screen_active(),-1);
    lv_obj_t *load=label(page,panel_text(TXT_PC_USE));
    assert(load);
    lv_obj_t *use[4];
    assert(with_bg(lv_obj_get_parent(load),6,colours.accent,use,4)==4);
    assert(lv_obj_get_width(use[0])==404*12/100&&lv_obj_get_width(use[1])==404*87/100);
    assert(lv_obj_get_width(use[2])==404/4&&lv_obj_get_width(use[3])==404/2);
    state.online=false;
    panel_ui_update(&state);
    assert(!label(page,panel_text(TXT_PC_USE)));
    check_empty(label(page,panel_text(TXT_PC_OFFLINE)));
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
    /* The rows of the frames on the page of the panel, in their order, each
     * name beside its value and in its box, and the card over the bottom
     * of the screen. */
    static const panel_text_id_t names[]={TXT_SELF_FPS,TXT_SELF_INTERVAL,TXT_SELF_DRAW,
                                          TXT_SELF_WAIT,TXT_SELF_LEAD,TXT_SELF_PERIODS};
    static const char *const values[]={"45 / 66 / 66 ms","33 / 45 / 45 ms","11 / 21 / 21 ms",
                                       "4 / 9 / 9 ms","0 / 50 / 25 / 25 %"};
    for(int language=PANEL_ENGLISH;language<=PANEL_GERMAN;language++){
        panel_settings_t words={.brightness=70,.sound_volume=30,.language=language};
        panel_ui_create(NULL,NULL,NULL,&words);
        panel_ui_update(&state);
        count_frames();
        panel_ui_self_open();
        lv_obj_update_layout(lv_screen_active());
        lv_obj_t *card=lv_obj_get_parent(label(lv_screen_active(),panel_text(TXT_SELF_MOTION)));
        assert(card);
        int32_t above=-1;
        for(unsigned i=0;i<sizeof names/sizeof *names;i++){
            lv_obj_t *name=label(card,panel_text(names[i]));
            assert(name&&fits(name));
            lv_area_t at=area(name);
            assert(at.y1>above);
            above=at.y1;
            if(i==0)continue;
            lv_obj_t *value=label(card,values[i-1]);
            assert(value&&fits(value)&&area(value).y1==at.y1);
        }
        lv_area_t whole=area(card);
        assert(whole.y2<PANEL_SCREEN_H);
    }
    /* The pages over the start screen, with four controllers. */
    static const panel_pad_t pads[]={{"Steam Controller 1",93,false},{"PlayStation Controller",100,true},
                                     {"Steam Controller 2",8,false},{"8BitDo Ultimate 2C",-1,false}};
    memcpy(state.pads,pads,sizeof pads);
    state.pad_count=4;
    assert(check_side(panel_ui_settings_open,&state,false)==6);
    assert(check_side(panel_ui_pads_open,&state,true)==4);
    /* The PC: the system and its load on the left, the hardware and the
     * network on the right. */
    assert(check_side(panel_ui_pc_open,&state,true)==4);
    assert(check_side(panel_ui_self_open,&state,false)>=6);
    check_look();
    printf("OK: %d places of the band, two pages each, one gap of %d between each two cards, "
           "the time clear of the head, the wait for a buffer on the page of the panel, "
           "the pages over the start screen in two columns, and the look of the wide screen.\n",checked,GAP);
    return 0;
}
