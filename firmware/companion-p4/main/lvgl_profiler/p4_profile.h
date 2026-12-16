// SPDX-FileCopyrightText: 2026 caed1994
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Where the time of a frame goes, for the health log of the Elecrow board.
//
// LVGL calls a pair of hooks at the start and the end of the steps of its
// refresh and of its software renderer, with the name of the step. This is
// the header that sdkconfig.defaults gives LVGL as LV_PROFILER_INCLUDE, so
// LVGL calls p4_profile_begin and p4_profile_end.
//
// A few steps are counted, each the time from its outermost start to its
// end in its own thread:
//   frame     refr_invalid_areas: a refresh that draws, in the LVGL task
//   layout    the layout before the refresh
//   walk      refr_obj_and_children: the walk over the objects, which
//             makes the draw tasks
//   dispatch  lv_draw_dispatch: the tasks given to the draw threads
//   idle      lv_draw_dispatch_wait_for_request: the LVGL task waits for
//             the draw threads
//   flush     the hand-over of the frame to the panel, and its wait
//   draw      execute_drawing: the draw tasks, in the draw threads
//             together
//   text      lv_draw_sw_label: the text in the draw tasks
// The other steps only add to the count of the calls, so the cost of the
// hooks can be seen.
//
// The core has no ESP-IDF in it: tests/test_panel_profile.py builds
// p4_profile.c on the machine that runs the tests.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    P4_PROFILE_FRAME, P4_PROFILE_LAYOUT, P4_PROFILE_WALK, P4_PROFILE_DISPATCH,
    P4_PROFILE_IDLE, P4_PROFILE_FLUSH, P4_PROFILE_DRAW, P4_PROFILE_TEXT,
    P4_PROFILE_KINDS
};
// The threads that can count: the LVGL task, the draw threads, and the
// tasks that call LVGL under its lock. The calls of a thread after these
// count as lost.
#define P4_PROFILE_THREADS 8

// Sums since the start, in microseconds, which run over after 71 minutes.
// Two of them taken apart give the time between.
typedef struct {
    uint32_t us[P4_PROFILE_KINDS];
    uint32_t count[P4_PROFILE_KINDS];
    uint32_t calls, lost;
} p4_profile_sums_t;

// The step of a name, or -1 for a step that is not counted.
int p4_profile_kind(const char *tag);
// A step starts or ends in a thread, which any pointer that is not NULL
// names.
void p4_profile_enter(const void *thread, const char *tag, int64_t now_us);
void p4_profile_leave(const void *thread, const char *tag, int64_t now_us);
// The sums of all threads.
void p4_profile_sums(p4_profile_sums_t *out);
// Back to no threads and no sums, for the tests.
void p4_profile_reset(void);
// The line of the log for the frames between two sums: each step as the
// mean in milliseconds for each frame. False with no frame between.
bool p4_profile_line(const p4_profile_sums_t *now, const p4_profile_sums_t *before,
                     char *out, size_t room);

// The hooks for LVGL, in p4_display.c: the thread and the clock of the
// board.
void p4_profile_begin(const char *tag);
void p4_profile_end(const char *tag);

#define LV_PROFILER_BUILTIN_BEGIN_TAG(tag) p4_profile_begin(tag)
#define LV_PROFILER_BUILTIN_END_TAG(tag)   p4_profile_end(tag)
#define LV_PROFILER_BUILTIN_BEGIN          p4_profile_begin(__func__)
#define LV_PROFILER_BUILTIN_END            p4_profile_end(__func__)
