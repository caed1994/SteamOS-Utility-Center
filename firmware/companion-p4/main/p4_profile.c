// SPDX-FileCopyrightText: 2026 caed1994
// SPDX-License-Identifier: GPL-3.0-or-later
//
// See lvgl_profiler/p4_profile.h.
#include "lvgl_profiler/p4_profile.h"

#include <stdio.h>
#include <string.h>

// The names a thread saw last, each with its step, so that a name costs a
// comparison of strings only the first time.
#define SEEN 32

typedef struct {
    const void *thread;
    int64_t from_us[P4_PROFILE_KINDS];
    uint16_t depth[P4_PROFILE_KINDS];
    const char *seen[SEEN];
    int8_t seen_kind[SEEN];
    p4_profile_sums_t sums;
} slot_t;

static slot_t slots[P4_PROFILE_THREADS];
static uint32_t lost;

static const struct {
    const char *tag;
    int kind;
} steps[] = {
    {"refr_invalid_areas", P4_PROFILE_FRAME},
    {"layout", P4_PROFILE_LAYOUT},
    {"refr_obj_and_children", P4_PROFILE_WALK},
    {"lv_draw_dispatch", P4_PROFILE_DISPATCH},
    {"lv_draw_dispatch_wait_for_request", P4_PROFILE_IDLE},
    {"call_flush_cb", P4_PROFILE_FLUSH},
    {"wait_for_flushing", P4_PROFILE_FLUSH},
    {"execute_drawing", P4_PROFILE_DRAW},
    {"lv_draw_sw_label", P4_PROFILE_TEXT},
};

int p4_profile_kind(const char *tag)
{
    if (!tag) return -1;
    for (size_t i = 0; i < sizeof steps / sizeof *steps; i++)
        if (strcmp(tag, steps[i].tag) == 0) return steps[i].kind;
    return -1;
}

/* The slot of a thread. Only the thread itself takes a free slot for
 * itself, so the slot it finds or takes is its own. */
static slot_t *slot_of(const void *thread)
{
    if (!thread) return NULL;
    for (int i = 0; i < P4_PROFILE_THREADS; i++)
        if (__atomic_load_n(&slots[i].thread, __ATOMIC_ACQUIRE) == thread) return &slots[i];
    for (int i = 0; i < P4_PROFILE_THREADS; i++) {
        const void *none = NULL;
        if (__atomic_compare_exchange_n(&slots[i].thread, &none, thread, false,
                                        __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
            return &slots[i];
    }
    __atomic_fetch_add(&lost, 1, __ATOMIC_RELAXED);
    return NULL;
}

static int kind_in(slot_t *s, const char *tag)
{
    if (!tag) return -1;
    unsigned i = (unsigned)(((uintptr_t)tag >> 2) % SEEN);
    if (s->seen[i] != tag) {
        s->seen_kind[i] = (int8_t)p4_profile_kind(tag);
        s->seen[i] = tag;
    }
    return s->seen_kind[i];
}

void p4_profile_enter(const void *thread, const char *tag, int64_t now_us)
{
    slot_t *s = slot_of(thread);
    if (!s) return;
    __atomic_fetch_add(&s->sums.calls, 1, __ATOMIC_RELAXED);
    int kind = kind_in(s, tag);
    if (kind < 0) return;
    if (s->depth[kind]++ == 0) s->from_us[kind] = now_us;
}

/* A step counts at the end of its outermost start in the same thread. An
 * end with no start counts for nothing. */
void p4_profile_leave(const void *thread, const char *tag, int64_t now_us)
{
    slot_t *s = slot_of(thread);
    if (!s) return;
    int kind = kind_in(s, tag);
    if (kind < 0 || !s->depth[kind]) return;
    if (--s->depth[kind]) return;
    int64_t took = now_us - s->from_us[kind];
    if (took < 0) took = 0;
    __atomic_fetch_add(&s->sums.us[kind], (uint32_t)took, __ATOMIC_RELAXED);
    __atomic_fetch_add(&s->sums.count[kind], 1, __ATOMIC_RELAXED);
}

void p4_profile_sums(p4_profile_sums_t *out)
{
    memset(out, 0, sizeof *out);
    for (int i = 0; i < P4_PROFILE_THREADS; i++) {
        const p4_profile_sums_t *s = &slots[i].sums;
        for (int k = 0; k < P4_PROFILE_KINDS; k++) {
            out->us[k] += __atomic_load_n(&s->us[k], __ATOMIC_RELAXED);
            out->count[k] += __atomic_load_n(&s->count[k], __ATOMIC_RELAXED);
        }
        out->calls += __atomic_load_n(&s->calls, __ATOMIC_RELAXED);
    }
    out->lost = __atomic_load_n(&lost, __ATOMIC_RELAXED);
}

void p4_profile_reset(void)
{
    memset(slots, 0, sizeof slots);
    lost = 0;
}

/* The share of each frame, rounded to a tenth of a millisecond. */
static void each_frame(char *out, size_t room, uint32_t us, uint32_t frames)
{
    uint64_t tenths = ((uint64_t)us + (uint64_t)frames * 50) / ((uint64_t)frames * 100);
    snprintf(out, room, "%llu.%llu", (unsigned long long)(tenths / 10),
             (unsigned long long)(tenths % 10));
}

/* Text added at the end of out, and nothing past its room. */
static void add(char *out, size_t room, size_t *at, const char *text)
{
    if (*at >= room) return;
    int n = snprintf(out + *at, room - *at, "%s", text);
    if (n > 0) *at += (size_t)n;
}

bool p4_profile_line(const p4_profile_sums_t *now, const p4_profile_sums_t *before,
                     char *out, size_t room)
{
    static const char *const names[P4_PROFILE_KINDS] = {
        "frame", "layout", "walk", "dispatch", "idle", "flush", "draw", "text"};
    if (room) out[0] = 0;
    uint32_t frames = now->count[P4_PROFILE_FRAME] - before->count[P4_PROFILE_FRAME];
    if (!frames || !room) return false;
    size_t at = 0;
    char part[48], mean[24];
    snprintf(part, sizeof part, "frames=%u", (unsigned)frames);
    add(out, room, &at, part);
    for (int k = 0; k < P4_PROFILE_KINDS; k++) {
        each_frame(mean, sizeof mean, now->us[k] - before->us[k], frames);
        snprintf(part, sizeof part, " %s=%sms", names[k], mean);
        add(out, room, &at, part);
    }
    uint32_t tasks = now->count[P4_PROFILE_DRAW] - before->count[P4_PROFILE_DRAW];
    uint32_t calls = now->calls - before->calls;
    snprintf(part, sizeof part, " tasks=%u calls=%u lost=%u",
             (unsigned)((tasks + frames / 2) / frames), (unsigned)((calls + frames / 2) / frames),
             (unsigned)(now->lost - before->lost));
    add(out, room, &at, part);
    return true;
}
