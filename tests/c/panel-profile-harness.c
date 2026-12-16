// SPDX-FileCopyrightText: 2026 caed1994
// SPDX-License-Identifier: GPL-3.0-or-later
//
// firmware/companion-p4/main/p4_profile.c, asked line by line by
// tests/test_panel_profile.py.
//
//   enter <thread> <name> <us>   p4_profile_enter; thread 0 is NULL
//   leave <thread> <name> <us>   p4_profile_leave
//   kind <name>                  the step of a name
//   sums                         the sums: the time of each step, the
//                                count of each step, the calls and the
//                                lost calls
//   mark                         the sums now are the sums before
//   line <room>                  the line from the mark to now, or "none"
//   reset                        p4_profile_reset, and no mark
//
// The same name is the same pointer each time, as __func__ is in LVGL.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lvgl_profiler/p4_profile.h"

static char *names[64];

static const char *name_of(const char *text)
{
    for (int i = 0; i < 64; i++) {
        if (!names[i]) {
            names[i] = strdup(text);
            return names[i];
        }
        if (strcmp(names[i], text) == 0) return names[i];
    }
    exit(3);
}

int main(void)
{
    p4_profile_sums_t before;
    memset(&before, 0, sizeof before);
    char line[256], name[128];
    while (fgets(line, sizeof line, stdin)) {
        unsigned thread;
        long long us;
        unsigned room;
        if (sscanf(line, "enter %u %127s %lld", &thread, name, &us) == 3) {
            p4_profile_enter((const void *)(uintptr_t)thread, name_of(name), us);
        } else if (sscanf(line, "leave %u %127s %lld", &thread, name, &us) == 3) {
            p4_profile_leave((const void *)(uintptr_t)thread, name_of(name), us);
        } else if (sscanf(line, "kind %127s", name) == 1) {
            printf("%d\n", p4_profile_kind(name));
        } else if (strncmp(line, "sums", 4) == 0) {
            p4_profile_sums_t s;
            p4_profile_sums(&s);
            for (int k = 0; k < P4_PROFILE_KINDS; k++) printf("%u ", (unsigned)s.us[k]);
            for (int k = 0; k < P4_PROFILE_KINDS; k++) printf("%u ", (unsigned)s.count[k]);
            printf("%u %u\n", (unsigned)s.calls, (unsigned)s.lost);
        } else if (strncmp(line, "mark", 4) == 0) {
            p4_profile_sums(&before);
        } else if (sscanf(line, "line %u", &room) == 1) {
            p4_profile_sums_t now;
            char out[512];
            if (room > sizeof out) return 2;
            memset(out, '#', sizeof out);
            p4_profile_sums(&now);
            bool any = p4_profile_line(&now, &before, out, room);
            // A byte past the room is a write past the end.
            if (room < sizeof out && out[room] != '#') return 4;
            printf("%s\n", any ? out : "none");
        } else if (strncmp(line, "reset", 5) == 0) {
            p4_profile_reset();
            memset(&before, 0, sizeof before);
        } else {
            return 2;
        }
        fflush(stdout);
    }
    for (int i = 0; i < 64; i++) free(names[i]);
    return 0;
}
