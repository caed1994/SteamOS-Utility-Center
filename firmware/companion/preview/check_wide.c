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
#include <math.h>
#include <stdlib.h>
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
/* A colour of LVGL as panel_theme.h writes one, and the contrast of two
 * as WCAG 2 counts it. The same as in check_pages.c. */
static uint32_t rgb_of(lv_color_t colour){return (uint32_t)colour.red<<16|(uint32_t)colour.green<<8|colour.blue;}
static double channel(unsigned value)
{
    double c=value/255.0;
    return c<=0.04045?c/12.92:pow((c+0.055)/1.055,2.4);
}
static double luminance(uint32_t rgb)
{
    return 0.2126*channel(rgb>>16&255)+0.7152*channel(rgb>>8&255)+0.0722*channel(rgb&255);
}
static double contrast(uint32_t a,uint32_t b)
{
    double x=luminance(a)+0.05,y=luminance(b)+0.05;
    return x>y?x/y:y/x;
}
/* The labels under root that do not read on what they stand on, each
 * printed. The rule of check_pages, which holds the square screen to it:
 * 4.5, and 3 for the words of 24 px and up. */
static unsigned unreadable(lv_obj_t *root,const char *where)
{
    if(lv_obj_has_flag(root,LV_OBJ_FLAG_HIDDEN))return 0;
    if(lv_obj_get_style_opa(root,LV_PART_MAIN)<LV_OPA_COVER)return 0;
    unsigned bad=0;
    if(lv_obj_check_type(root,&lv_label_class)&&lv_label_get_text(root)[0]){
        lv_obj_t *under=lv_obj_get_parent(root);
        while(under&&lv_obj_get_style_bg_opa(under,LV_PART_MAIN)<LV_OPA_90)under=lv_obj_get_parent(under);
        assert(under);
        uint32_t words=rgb_of(lv_obj_get_style_text_color_filtered(root,LV_PART_MAIN));
        uint32_t ground=rgb_of(lv_obj_get_style_bg_color(under,LV_PART_MAIN));
        const lv_font_t *font=lv_obj_get_style_text_font(root,LV_PART_MAIN);
        double least=lv_font_get_line_height(font)>=lv_font_get_line_height(&panel_font_24)?3.0:4.5;
        double seen=contrast(words,ground);
        if(seen<least){
            bad++;
            printf("%s: \"%s\" in #%06X on #%06X reads %.2f, and %.1f is the least\n",where,
                   lv_label_get_text(root),(unsigned)words,(unsigned)ground,seen,least);
        }
    }
    for(unsigned i=0;i<lv_obj_get_child_count(root);i++)bad+=unreadable(lv_obj_get_child(root,i),where);
    return bad;
}
static bool colour_is(lv_color_t colour,uint32_t rgb){return lv_color_eq(colour,lv_color_hex(rgb));}
static bool bg_is(lv_obj_t *o,uint32_t rgb){assert(o);return colour_is(lv_obj_get_style_bg_color(o,0),rgb);}
static bool words_are(lv_obj_t *o,uint32_t rgb){assert(o);return colour_is(lv_obj_get_style_text_color(o,0),rgb);}
/* The number of a reading with its unit beside it. */
static lv_obj_t *reading(lv_obj_t *root,const char *number,const char *unit)
{
    if(lv_obj_has_flag(root,LV_OBJ_FLAG_HIDDEN))return NULL;
    for(unsigned i=0;i<lv_obj_get_child_count(root);i++){
        lv_obj_t *child=lv_obj_get_child(root,i);
        if(i==0&&lv_obj_get_child_count(root)==2&&lv_obj_check_type(child,&lv_label_class)&&
           strcmp(lv_label_get_text(child),number)==0){
            lv_obj_t *beside=lv_obj_get_child(root,1);
            if(lv_obj_check_type(beside,&lv_label_class)&&strcmp(lv_label_get_text(beside),unit)==0)return child;
        }
        lv_obj_t *f=reading(child,number,unit);
        if(f)return f;
    }
    return NULL;
}
/* Count the greyed buttons, and those that the theme mixes with grey. */
static void greyed(lv_obj_t *root,unsigned *all,unsigned *grey)
{
    if(lv_obj_check_type(root,&lv_button_class)&&lv_obj_has_state(root,LV_STATE_DISABLED)){
        (*all)++;
        if(lv_obj_get_style_recolor_opa(root,0)>LV_OPA_TRANSP)(*grey)++;
    }
    for(unsigned i=0;i<lv_obj_get_child_count(root);i++)greyed(lv_obj_get_child(root,i),all,grey);
}
/* The line that the letters of a label stand on. */
static int32_t base_of(lv_obj_t *o)
{
    lv_area_t a;
    lv_obj_get_content_coords(o,&a);
    const lv_font_t *font=lv_obj_get_style_text_font(o,0);
    return a.y1+font->line_height-font->base_line;
}
/* A unit is smaller than its number, muted, close to it, and stands on
 * the same line. */
static void unit_beside(lv_obj_t *number,uint32_t muted)
{
    assert(number);
    lv_obj_t *unit=lv_obj_get_child(lv_obj_get_parent(number),1);
    assert(!lv_obj_has_flag(unit,LV_OBJ_FLAG_HIDDEN)&&words_are(unit,muted));
    assert(lv_obj_get_style_text_font(unit,0)->line_height<lv_obj_get_style_text_font(number,0)->line_height);
    assert(base_of(unit)==base_of(number));
    assert(area(unit).x1-area(number).x2-1==4);
}
/* A state with a value near each limit: a hot processor, a hotter card,
 * a controller that is nearly flat and one that is flat, a memory and a
 * VRAM that are nearly full, and a profile of the CPU that is on. */
static panel_state_t near_limits(void)
{
    panel_state_t s={.online=true,.wifi=true,.volume=42,.cpu_temp=85,.gpu_temp=95,.gpu_watts=78,
                     .gpu_load=87,.vram_used=15ULL<<30,.vram_total=16ULL<<30,
                     .esp_supply=PANEL_SUPPLY_BATTERY,.esp_battery=15};
    s.pc.cpu_load=12;s.pc.memory_used=30ULL<<30;s.pc.memory_total=32ULL<<30;
    static const panel_pad_t pads[]={{"Steam Controller 1",15,false},{"Steam Controller 2",8,false},
                                     {"PlayStation Controller",8,true},{"8BitDo Ultimate 2C",-1,false}};
    memcpy(s.pads,pads,sizeof pads);s.pad_count=4;
    s.cpu_known=s.cpu_here=true;strcpy(s.cpu_profile,"balanced");
    s.cpu_offers=(uint8_t)((1u<<PANEL_CPU_PROFILES)-1);
    strcpy(s.host,"FractalMachine");
    return s;
}
/* The look of the wide screen after its modern pass: a choice that is on
 * in the tint, the name of the PC and the controllers in pills in the head,
 * small units, greyed buttons that only fade, and the colours of a value
 * near its limit. */
static void check_modern(void)
{
    panel_palette_t colours=panel_palette(0,0);
    panel_settings_t settings={.brightness=70,.sound_volume=30};
    panel_ui_create(NULL,NULL,NULL,&settings);
    panel_state_t state=near_limits();
    panel_ui_update(&state);
    lv_obj_update_layout(lv_screen_active());
    lv_obj_t *band=find_band(lv_screen_active());
    /* The sign of a card stands on the card itself, with no round tint
     * under it: its owner found the tint not good to look at. */
    static const panel_text_id_t names[]={TXT_PC_AUDIO_NAME,TXT_PC_CONTROL_NAME,TXT_MODE,TXT_DRIVES,TXT_PLAYING,
                                          TXT_LED_DESKTOP,TXT_LED_GAME,TXT_CPU_TITLE,TXT_CPU_RUNNING};
    for(unsigned i=0;i<sizeof names/sizeof *names;i++){
        lv_obj_t *card=lv_obj_get_parent(label(band,panel_text(names[i])));
        for(unsigned j=0;j<lv_obj_get_child_count(card);j++){
            lv_obj_t *o=lv_obj_get_child(card,j);
            assert(lv_obj_check_type(o,&lv_button_class)||!bg_is(o,colours.tint));
        }
    }
    /* A choice that is on: the tint and words that read on it. One that is
     * off: a button. */
    lv_obj_t *on=lv_obj_get_parent(label(band,panel_text(TXT_CPU_BALANCED)));
    lv_obj_t *off=lv_obj_get_parent(label(band,panel_text(TXT_CPU_POWERSAVE)));
    assert(bg_is(on,colours.tint)&&words_are(on,colours.on_tint));
    assert(bg_is(off,colours.button)&&words_are(off,colours.text));
    /* The pill: the name of the PC, round, in the area that opens the page
     * of the PC, and with its middle at the middle of the signs of the
     * controllers. */
    lv_obj_t *name=label(lv_screen_active(),"FractalMachine");
    assert(name);
    lv_obj_t *pill=lv_obj_get_parent(name),*area_of_pc=lv_obj_get_parent(pill);
    assert(lv_obj_get_style_radius(pill,0)==LV_RADIUS_CIRCLE&&bg_is(pill,colours.button));
    assert(lv_obj_get_parent(area_of_pc)==lv_screen_active());
    lv_area_t p=area(pill),room=area(area_of_pc);
    assert(p.x1>room.x1&&p.x2<room.x2&&p.y1>0&&p.y2<57);
    assert(p.y1+p.y2==19+19+24-1);
    lv_obj_t *dot=lv_obj_get_child(pill,0);
    assert(bg_is(dot,colours.online));
    assert(area(dot).x2<area(name).x1&&LV_ABS(area(dot).y1+area(dot).y2-(p.y1+p.y2))<=1);
    assert(LV_ABS(p.x1+lv_obj_get_style_pad_left(pill,0)-area(dot).x1)<=0);
    assert(LV_ABS(p.x2-lv_obj_get_style_pad_right(pill,0)-area(name).x2)<=1);
    /* A long name keeps in the area, with dots. */
    snprintf(state.host,sizeof state.host,"%s","A very long name of a gaming machine at home");
    panel_ui_update(&state);
    lv_obj_update_layout(lv_screen_active());
    assert(area(pill).x2<room.x2&&lv_label_get_long_mode(name)==LV_LABEL_LONG_DOT);
    state.host[0]=0;panel_ui_update(&state);
    assert(label(pill,panel_text(TXT_PC_ONLINE_NAME)));
    state.online=false;panel_ui_update(&state);
    assert(label(pill,panel_text(TXT_PC_OFFLINE_NAME))&&bg_is(dot,colours.offline));
    state.wifi=false;panel_ui_update(&state);
    assert(label(pill,panel_text(TXT_WIFI_OFFLINE_NAME)));
    assert(!label(lv_screen_active(),panel_text(TXT_PC_ONLINE))&&!label(lv_screen_active(),panel_text(TXT_WIFI_OFFLINE)));
    /* The colours of a value near its limit, and of one that is not. */
    state=near_limits();
    panel_ui_update(&state);
    lv_obj_update_layout(lv_screen_active());
    lv_obj_t *hot=reading(lv_screen_active(),"85","°C");
    assert(hot&&words_are(hot,colours.warn));
    unit_beside(hot,colours.muted);
    assert(words_are(reading(lv_screen_active(),"95","°C"),colours.red));
    assert(words_are(label(lv_screen_active(),"15 %"),colours.warn));
    assert(words_are(label(lv_screen_active(),"8 %"),colours.red));
    state.cpu_temp=84;state.gpu_temp=94;
    panel_ui_update(&state);
    assert(words_are(reading(lv_screen_active(),"84","°C"),colours.accent_text));
    assert(words_are(reading(lv_screen_active(),"94","°C"),colours.warn));
    lv_obj_t *vram=reading(band,"15.0 / 16.0","GB");
    assert(vram&&words_are(vram,colours.red));
    unit_beside(vram,colours.muted);
    lv_obj_t *bars[3];
    assert(with_bg(lv_obj_get_parent(lv_obj_get_parent(vram)),8,colours.red,bars,3)==1);
    /* The other readings: the power of the card and the volume of the PC. A
     * reading with no unit hides the place of the unit. */
    unit_beside(reading(lv_screen_active(),"78","W"),colours.muted);
    unit_beside(reading(band,"42","%"),colours.muted);
    state.online=false;panel_ui_update(&state);
    lv_obj_update_layout(lv_screen_active());
    unit_beside(reading(band,"--","%"),colours.muted);
    /* A greyed button only fades, and keeps its own face and words. */
    unsigned all=0,grey=0;
    greyed(lv_screen_active(),&all,&grey);
    assert(all>=4&&grey==0);
    state=near_limits();panel_ui_update(&state);
    /* The controllers in the head: one pill for each of the first two, with
     * the middle of the pill of the PC, side by side at the right. */
    lv_obj_update_layout(lv_screen_active());
    lv_obj_t *first=lv_obj_get_parent(label(lv_screen_active(),"15 %"));
    lv_obj_t *second=lv_obj_get_parent(label(lv_screen_active(),"8 %"));
    lv_area_t one=area(first),two=area(second);
    assert(lv_obj_get_style_radius(first,0)==LV_RADIUS_CIRCLE&&bg_is(first,colours.button)&&bg_is(second,colours.button));
    assert(one.y1+one.y2==p.y1+p.y2&&two.y1+two.y2==p.y1+p.y2&&one.y2-one.y1==p.y2-p.y1);
    assert(two.x1-one.x2-1==10&&one.x1>PANEL_SCREEN_W/2&&two.x2+p.x1==PANEL_SCREEN_W-1);
    assert(lv_obj_check_type(lv_obj_get_child(first,0),&lv_image_class));
    state.pad_count=1;panel_ui_update(&state);
    assert(!lv_obj_has_flag(first,LV_OBJ_FLAG_HIDDEN)&&lv_obj_has_flag(second,LV_OBJ_FLAG_HIDDEN));
    state.pad_count=0;panel_ui_update(&state);
    assert(label(first,"-- %")&&lv_obj_has_flag(second,LV_OBJ_FLAG_HIDDEN));
    state=near_limits();panel_ui_update(&state);
    panel_ui_pads_open();
    lv_obj_update_layout(lv_screen_active());
    lv_obj_t *page=lv_obj_get_child(lv_screen_active(),-1);
    lv_obj_t *nearly=label(page,"15");
    assert(words_are(nearly,colours.warn)&&words_are(label(page,"8"),colours.red));
    lv_obj_t *tile=lv_obj_get_parent(nearly);
    assert(words_are(label(tile,"%"),colours.warn)&&with_bg(tile,12,colours.warn,bars,3)==1);
    /* A controller that charges is no warning. */
    lv_obj_t *charging=label(page,"%" " " LV_SYMBOL_CHARGE);
    assert(charging&&words_are(charging,colours.accent_text));
    assert(with_bg(lv_obj_get_parent(charging),12,colours.accent,bars,3)==1);
    /* The memory of the PC, nearly full, in red, and its load in the
     * accent. */
    panel_ui_create(NULL,NULL,NULL,&settings);
    panel_ui_update(&state);
    panel_ui_pc_open();
    lv_obj_update_layout(lv_screen_active());
    page=lv_obj_get_child(lv_screen_active(),-1);
    lv_obj_t *load=lv_obj_get_parent(label(page,panel_text(TXT_PC_USE)));
    lv_obj_t *use[4];
    assert(with_bg(load,6,colours.red,use,4)==2&&with_bg(load,6,colours.accent,use,4)==2);
    /* Each label of each screen reads, in each theme and each accent. */
    unsigned bad=0;
    for(int theme=0;theme<PANEL_THEMES;theme++)for(int accent=0;accent<PANEL_ACCENTS;accent++){
        panel_settings_t chosen={.brightness=70,.sound_volume=30,.theme=(panel_theme_t)theme,
                                 .accent=(panel_accent_t)accent};
        panel_ui_create(NULL,NULL,NULL,&chosen);
        state=near_limits();
        panel_ui_update(&state);
        char where[64];
        lv_obj_t *strip=find_band(lv_screen_active());
        for(int place=0;place<PANEL_PAGES-1;place++){
            lv_obj_scroll_to_x(strip,place*STEP,LV_ANIM_OFF);
            lv_obj_update_layout(strip);
            snprintf(where,sizeof where,"theme %d, accent %d, the band at %d",theme,accent,place);
            bad+=unreadable(lv_screen_active(),where);
        }
        void (*opens[])(void)={panel_ui_settings_open,panel_ui_pads_open,panel_ui_pc_open,panel_ui_self_open};
        for(unsigned i=0;i<sizeof opens/sizeof *opens;i++){
            panel_ui_create(NULL,NULL,NULL,&chosen);
            panel_ui_update(&state);
            opens[i]();
            lv_obj_update_layout(lv_screen_active());
            snprintf(where,sizeof where,"theme %d, accent %d, screen %u",theme,accent,i);
            bad+=unreadable(lv_screen_active(),where);
        }
    }
    assert(bad==0);
}
static void flush(lv_display_t *display,const lv_area_t *a,uint8_t *data){(void)a;(void)data;lv_display_flush_ready(display);}
static uint8_t pixels[PANEL_SCREEN_W*PANEL_SCREEN_H*4];
/* A copy of a test picture of this directory, as main.c gives one. */
static uint8_t *picture(const char *name,size_t *size)
{
    char path[160];
    snprintf(path,sizeof path,"firmware/companion/preview/%s",name);
    FILE *f=fopen(path,"rb");
    assert(f);
    uint8_t *bytes=malloc(1<<16);
    *size=fread(bytes,1,1<<16,f);
    fclose(f);
    assert(*size>0&&*size<(1<<16));
    return bytes;
}
/* The image on the card of the game, or NULL where none shows. */
static lv_obj_t *art_on(lv_obj_t *card)
{
    for(unsigned i=0;i<lv_obj_get_child_count(card);i++){
        lv_obj_t *o=lv_obj_get_child(card,i);
        if(lv_obj_check_type(o,&lv_image_class)&&!lv_obj_has_flag(o,LV_OBJ_FLAG_HIDDEN))return o;
    }
    return NULL;
}
static uint32_t art_pixel(lv_obj_t *image,int x,int y)
{
    const lv_image_dsc_t *dsc=lv_image_get_src(image);
    assert(dsc&&dsc->header.cf==LV_COLOR_FORMAT_RGB565&&dsc->header.w==460&&dsc->header.h==215);
    uint16_t p=((const uint16_t *)dsc->data)[y*460+x];
    return (uint32_t)(((p>>11)&0x1F)<<19|((p>>5)&0x3F)<<10|(p&0x1F)<<3);
}
/* The mean difference of two pictures in each colour, 0 to 255. */
static double art_apart(lv_obj_t *image,const uint32_t *other)
{
    double sum=0;
    for(int y=0;y<215;y++)for(int x=0;x<460;x++){
        uint32_t p=art_pixel(image,x,y),q=other[y*460+x];
        for(int shift=0;shift<24;shift+=8)sum+=abs((int)((p>>shift)&0xFF)-(int)((q>>shift)&0xFF));
    }
    return sum/(460.0*215*3);
}
static bool near_rgb(uint32_t a,uint32_t b,int room)
{
    for(int shift=0;shift<24;shift+=8)
        if(abs((int)((a>>shift)&0xFF)-(int)((b>>shift)&0xFF))>room)return false;
    return true;
}
/* The picture of a game at the top of its card: in place of the name of
 * the card, as wide as the card, with the round of the card and the name
 * and the achievements under it. Only for the game that runs, and none
 * for a picture that does not decode. */
static void check_art(void)
{
    panel_settings_t settings={.brightness=70,.sound_volume=30};
    panel_ui_create(NULL,NULL,NULL,&settings);
    panel_state_t state=near_limits();
    strcpy(state.playing,"A game with a picture");
    state.achievements_done=49;state.achievements_total=60;
    state.art=570;
    panel_ui_update(&state);
    lv_obj_update_layout(lv_screen_active());
    lv_obj_t *band=find_band(lv_screen_active());
    lv_obj_t *name=label(band,"A game with a picture");
    lv_obj_t *card=lv_obj_get_parent(name);
    lv_obj_t *count=label(card,"49 / 60");
    lv_area_t before=area(name);
    assert(!art_on(card)&&label(card,panel_text(TXT_PLAYING)));
    size_t size;
    uint8_t *bytes=picture("art-test.jpg",&size);
    panel_ui_art(570,bytes,size);
    lv_obj_update_layout(lv_screen_active());
    lv_obj_t *image=art_on(card);
    assert(image&&!label(card,panel_text(TXT_PLAYING)));
    lv_area_t c=area(card),a=area(image),n=area(name),k=area(count);
    assert(a.x1==c.x1&&a.x2==c.x2&&a.y1==c.y1&&a.y2-a.y1+1==215);
    assert(n.y1>a.y2&&n.y1<before.y1+215&&k.y2<c.y2);
    assert(lv_obj_get_style_border_post(card,0));
    /* The colours of the picture, and the colour behind the card in its
     * two upper corners. */
    panel_palette_t colours=panel_palette(0,0);
    assert(near_rgb(art_pixel(image,360,60),0xFAA93D,8));
    assert(near_rgb(art_pixel(image,0,0),colours.bg,8)&&near_rgb(art_pixel(image,459,0),colours.bg,8));
    assert(!near_rgb(art_pixel(image,0,214),colours.bg,8));
    static uint32_t first[460*215];
    for(int y=0;y<215;y++)for(int x=0;x<460;x++)first[y*460+x]=art_pixel(image,x,y);
    /* Another game, no PC, and the game again. */
    state.art=571;panel_ui_update(&state);
    assert(!art_on(card)&&label(card,panel_text(TXT_PLAYING)));
    state.art=570;state.online=false;panel_ui_update(&state);
    assert(!art_on(card));
    state.online=true;panel_ui_update(&state);
    assert(art_on(card));
    /* A picture twice the size is halved. */
    bytes=picture("art-test-large.jpg",&size);
    panel_ui_art(570,bytes,size);
    assert(art_on(card)&&near_rgb(art_pixel(art_on(card),360,60),0xFAA93D,12));
    assert(art_apart(art_on(card),first)<4);
    /* Another theme decodes the picture again, behind the new card. */
    settings.theme=PANEL_THEME_LIGHT;
    panel_ui_create(NULL,NULL,NULL,&settings);
    panel_ui_update(&state);
    lv_obj_update_layout(lv_screen_active());
    card=lv_obj_get_parent(label(find_band(lv_screen_active()),"A game with a picture"));
    image=art_on(card);
    assert(image&&near_rgb(art_pixel(image,0,0),panel_palette(PANEL_THEME_LIGHT,0).bg,8));
    /* A part of a picture and bytes that are no picture: no picture. */
    bytes=picture("art-test.jpg",&size);
    panel_ui_art(570,bytes,size/2);
    assert(!art_on(card)&&label(card,panel_text(TXT_PLAYING)));
    bytes=malloc(64);
    memset(bytes,0x5A,64);
    panel_ui_art(570,bytes,64);
    assert(!art_on(card));
    panel_ui_art(570,malloc(1),0);
    assert(!art_on(card));
}
/* Time goes on by "ms", and each animation takes its step. */
static void steps(int ms){for(int i=0;i<ms;i+=10){lv_tick_inc(10);lv_anim_refr_now();}}
static int number_of(lv_obj_t *o){return atoi(lv_label_get_text(o));}
/* While the slides are on, a bar and the number of a reading glide to a
 * new value in 300 ms. The first value comes at once, and the same value
 * again does not start the glide again. */
static void check_glide(void)
{
    panel_palette_t colours=panel_palette(0,0);
    panel_settings_t settings={.brightness=70,.sound_volume=30};
    panel_ui_slides(true);
    panel_ui_create(NULL,NULL,NULL,&settings);
    lv_obj_update_layout(lv_screen_active());
    panel_state_t state=near_limits();
    state.cpu_temp=40;state.pc.cpu_load=10;
    panel_ui_update(&state);
    lv_obj_update_layout(lv_screen_active());
    lv_obj_t *foot=on_screen(label(lv_screen_active(),"GPU-WATT"));
    lv_obj_t *bars[4];
    assert(with_bg(foot,6,colours.accent,bars,4)==2);
    lv_obj_t *cpu=reading(foot,"40","°C");
    assert(cpu&&lv_obj_get_width(bars[0])==273*10/100);
    /* A new value: at the old one first, then between, then there. */
    state.cpu_temp=80;state.pc.cpu_load=90;
    panel_ui_update(&state);
    lv_obj_update_layout(lv_screen_active());
    assert(number_of(cpu)==40&&lv_obj_get_width(bars[0])==273*10/100);
    steps(150);
    lv_obj_update_layout(lv_screen_active());
    int32_t half=lv_obj_get_width(bars[0]);
    assert(number_of(cpu)>40&&number_of(cpu)<80&&half>273*10/100&&half<273*90/100);
    state.gpu_watts++;
    panel_ui_update(&state);
    steps(160);
    lv_obj_update_layout(lv_screen_active());
    assert(reading(foot,"80","°C")==cpu&&lv_obj_get_width(bars[0])==273*90/100);
    unit_beside(cpu,colours.muted);
    /* A bar with no width glides as well. */
    state.pc.cpu_load=0;state.cpu_temp=60;
    panel_ui_update(&state);
    steps(400);
    lv_obj_update_layout(lv_screen_active());
    assert(lv_obj_get_width(bars[0])==0);
    state.pc.cpu_load=50;state.cpu_temp=61;
    panel_ui_update(&state);
    steps(150);
    lv_obj_update_layout(lv_screen_active());
    half=lv_obj_get_width(bars[0]);
    assert(half>0&&half<273*50/100);
    steps(200);
    /* A text that is no number comes at once. */
    state.online=false;
    panel_ui_update(&state);
    assert(reading(foot,"--","°C")==cpu);
    panel_ui_slides(false);
}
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
    check_modern();
    check_glide();
    check_art();
    printf("OK: %d places of the band, two pages each, one gap of %d between each two cards, "
           "the time clear of the head, the wait for a buffer on the page of the panel, "
           "the pages over the start screen in two columns, and the look of the wide screen, "
           "with its tint, its pills, its units, its greyed buttons and its colours near a limit, in each theme and each accent, "
           "bars and numbers that glide to a new value, and the picture of the game on its card.\n",checked,GAP);
    return 0;
}
