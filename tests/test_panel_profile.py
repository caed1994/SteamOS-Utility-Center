# SPDX-FileCopyrightText: 2026 caed1994
# SPDX-License-Identifier: GPL-3.0-or-later
"""Where the time of a frame goes on the Elecrow board.

Asked for: a measurement of the steps of a frame, after two changes that
were guesses. LVGL calls the hooks of its profiler at the start and the
end of its steps. firmware/companion-p4/main/p4_profile.c adds up a few of
them, and the health log gives a line each 30 s.

The harness in tests/c/panel-profile-harness.c drives the core here. The
last rules hold the settings that make LVGL call the hooks, and the names
of the steps in the code of LVGL.
"""
from __future__ import annotations

import os
import re
import shutil
import subprocess
import tempfile
import unittest

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
P4 = os.path.join(REPO, "firmware", "companion-p4")
P4_MAIN = os.path.join(P4, "main")
HARNESS = os.path.join(REPO, "tests", "c", "panel-profile-harness.c")
LVGL = os.path.join(REPO, "firmware", "companion", "managed_components", "lvgl__lvgl", "src")

# The steps, in the order of the sums, with the names that LVGL gives them.
KINDS = ("frame", "layout", "walk", "dispatch", "idle", "flush", "draw", "text")
NAMES = {
    "refr_invalid_areas": 0, "layout": 1, "refr_obj_and_children": 2,
    "lv_draw_dispatch": 3, "lv_draw_dispatch_wait_for_request": 4,
    "call_flush_cb": 5, "wait_for_flushing": 5, "execute_drawing": 6,
    "lv_draw_sw_label": 7,
}
THREADS = 8


def compiler():
    return shutil.which("cc") or shutil.which("gcc")


def read(path):
    with open(path, encoding="utf-8") as handle:
        return handle.read()


def no_comments(text):
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    return re.sub(r"//[^\n]*", " ", text)


@unittest.skipUnless(compiler(), "no C compiler here")
class ProfileTest(unittest.TestCase):

    @classmethod
    def setUpClass(cls):
        cls.where = tempfile.mkdtemp()
        cls.program = os.path.join(cls.where, "panel-profile")
        build = [compiler(), "-std=gnu17", "-Wall", "-Wextra", "-Werror",
                 "-I", P4_MAIN, "-o", cls.program, HARNESS,
                 os.path.join(P4_MAIN, "p4_profile.c")]
        done = subprocess.run(build + ["-fsanitize=address,undefined",
                                       "-fno-sanitize-recover=all"],
                              capture_output=True, text=True)
        if done.returncode != 0:
            done = subprocess.run(build, capture_output=True, text=True)
        if done.returncode != 0:
            shutil.rmtree(cls.where, ignore_errors=True)
            raise AssertionError("p4_profile.c did not build here:\n"
                                 + done.stderr.strip()[:500])

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.where, ignore_errors=True)

    def run_lines(self, *commands):
        done = subprocess.run([self.program], input="\n".join(commands) + "\n",
                              capture_output=True, text=True, timeout=60)
        self.assertEqual(done.returncode, 0, done.stderr)
        return done.stdout.splitlines()

    def sums(self, *commands):
        """The time of each step, the count of each step, the calls and the
        lost calls."""
        values = [int(value) for value in self.run_lines(*commands, "sums")[-1].split()]
        count = len(KINDS)
        return values[:count], values[count:2 * count], values[-2], values[-1]

    def test_each_name_gives_its_step(self):
        for name, kind in NAMES.items():
            self.assertEqual(self.run_lines("kind " + name), [str(kind)], name)
        for name in ("lv_draw_sw_blend", "lv_obj_update_layout", "refr_area", "x"):
            self.assertEqual(self.run_lines("kind " + name), ["-1"], name)

    def test_a_step_counts_from_its_outermost_start_to_its_end(self):
        us, count, calls, _ = self.sums(
            "enter 1 refr_obj_and_children 100", "enter 1 refr_obj_and_children 150",
            "leave 1 refr_obj_and_children 180", "leave 1 refr_obj_and_children 300")
        self.assertEqual((us[2], count[2], calls), (200, 1, 2))

    def test_each_thread_counts_its_own_steps(self):
        us, count, _, lost = self.sums(
            "enter 1 execute_drawing 0", "enter 2 execute_drawing 10",
            "leave 1 execute_drawing 50", "leave 2 execute_drawing 70",
            "enter 1 lv_draw_sw_label 80", "leave 1 lv_draw_sw_label 85")
        self.assertEqual((us[6], count[6], us[7], count[7], lost), (110, 2, 5, 1, 0))

    def test_an_end_in_another_thread_is_no_end(self):
        us, count, _, _ = self.sums("enter 1 execute_drawing 0", "leave 2 execute_drawing 70")
        self.assertEqual((us[6], count[6]), (0, 0))

    def test_two_names_of_one_step_add_up(self):
        us, count, _, _ = self.sums(
            "enter 1 wait_for_flushing 0", "leave 1 wait_for_flushing 400",
            "enter 1 call_flush_cb 400", "leave 1 call_flush_cb 1000")
        self.assertEqual((us[5], count[5]), (1000, 2))

    def test_an_end_with_no_start_and_a_time_back_count_nothing(self):
        us, count, calls, _ = self.sums(
            "leave 1 execute_drawing 50", "enter 1 refr_invalid_areas 500",
            "leave 1 refr_invalid_areas 400")
        self.assertEqual((us, count[:1], calls), ([0] * len(KINDS), [1], 1))

    def test_each_start_is_a_call_and_other_names_count_only_as_calls(self):
        us, count, calls, _ = self.sums(
            "enter 1 lv_draw_sw_blend 0", "leave 1 lv_draw_sw_blend 900",
            "enter 1 lv_draw_sw_blend 900", "leave 1 lv_draw_sw_blend 950",
            "enter 1 refr_area 0", "leave 1 refr_area 10")
        self.assertEqual((us, count, calls), ([0] * len(KINDS), [0] * len(KINDS), 3))

    def test_a_thread_after_the_last_slot_is_lost(self):
        lines = []
        for thread in range(1, THREADS + 3):
            lines += ["enter %d execute_drawing 0" % thread, "leave %d execute_drawing 10" % thread]
        us, count, calls, lost = self.sums(*lines)
        self.assertEqual((us[6], count[6], calls, lost), (10 * THREADS, THREADS, THREADS, 4))
        # No thread is no thread at all.
        self.assertEqual(self.sums("enter 0 execute_drawing 0", "leave 0 execute_drawing 10"),
                         ([0] * len(KINDS), [0] * len(KINDS), 0, 0))

    def test_a_reset_forgets_the_threads_and_the_sums(self):
        lines = []
        for thread in range(1, THREADS + 1):
            lines.append("enter %d refr_area 0" % thread)
        lines += ["reset", "enter 99 execute_drawing 0", "leave 99 execute_drawing 7"]
        us, count, calls, lost = self.sums(*lines)
        self.assertEqual((us[6], count[6], calls, lost), (7, 1, 1, 0))

    def test_the_line_gives_the_mean_of_each_step_for_each_frame(self):
        lines = ["enter 1 refr_invalid_areas 0", "leave 1 refr_invalid_areas 900",
                 "mark"]
        # Two frames after the mark: 24.1 ms and 23.9 ms in the LVGL task,
        # and draw tasks of 30.2 ms in two draw threads together.
        start = 1000
        for frame in (24100, 23900):
            lines += ["enter 1 layout %d" % start, "leave 1 layout %d" % (start + 300),
                      "enter 1 refr_invalid_areas %d" % start,
                      "enter 1 refr_obj_and_children %d" % start,
                      "leave 1 refr_obj_and_children %d" % (start + 9000),
                      "enter 2 execute_drawing %d" % start,
                      "leave 2 execute_drawing %d" % (start + 15000),
                      "enter 3 execute_drawing %d" % start,
                      "leave 3 execute_drawing %d" % (start + 15200),
                      "enter 1 lv_draw_dispatch_wait_for_request %d" % (start + 9000),
                      "leave 1 lv_draw_dispatch_wait_for_request %d" % (start + 20000),
                      "leave 1 refr_invalid_areas %d" % (start + frame)]
            start += 30000
        line = self.run_lines(*lines, "line 256")[-1]
        self.assertEqual(line, "frames=2 frame=24.0ms layout=0.3ms walk=9.0ms dispatch=0.0ms "
                               "idle=11.0ms flush=0.0ms draw=30.2ms text=0.0ms "
                               "tasks=2 calls=6 lost=0")

    def test_no_frame_gives_no_line(self):
        self.assertEqual(self.run_lines("line 256"), ["none"])
        self.assertEqual(self.run_lines("enter 1 refr_invalid_areas 0",
                                        "leave 1 refr_invalid_areas 9", "mark", "line 256"),
                         ["none"])

    def test_the_line_stays_in_its_room(self):
        lines = ["enter 1 refr_invalid_areas 0", "leave 1 refr_invalid_areas 900"]
        whole = self.run_lines(*lines, "line 256")[-1]
        for room in (1, 2, 10, 40, len(whole), len(whole) + 1):
            got = self.run_lines(*lines, "line %d" % room)[-1]
            self.assertEqual(got, whole[:max(room - 1, 0)], room)

    def test_the_line_holds_over_the_end_of_the_sums(self):
        # The sums run over after 71 minutes. The time between two sums is
        # still right.
        lines = ["enter 1 refr_invalid_areas 0", "leave 1 refr_invalid_areas 4294960000",
                 "mark", "enter 1 refr_invalid_areas 0", "leave 1 refr_invalid_areas 20000"]
        line = self.run_lines(*lines, "line 256")[-1]
        self.assertTrue(line.startswith("frames=1 frame=20.0ms "), line)


class SettingsTest(unittest.TestCase):
    """LVGL calls the hooks only with these settings."""

    def settings(self):
        values = {}
        for line in read(os.path.join(P4, "sdkconfig.defaults")).splitlines():
            if line.startswith("CONFIG_") and "=" in line:
                key, value = line.split("=", 1)
                values[key] = value
        return values

    def test_lvgl_includes_the_header_of_the_board(self):
        values = self.settings()
        self.assertEqual(values.get("CONFIG_LV_USE_PROFILER"), "y")
        self.assertEqual(values.get("CONFIG_LV_USE_PROFILER_BUILTIN"), "n")
        self.assertEqual(values.get("CONFIG_LV_PROFILER_INCLUDE"), '"p4_profile.h"')
        self.assertTrue(os.path.isfile(os.path.join(P4_MAIN, "lvgl_profiler", "p4_profile.h")))
        project = no_comments(read(os.path.join(P4, "CMakeLists.txt")).replace("#", "//"))
        self.assertRegex(project, r'idf_build_set_property\(COMPILE_OPTIONS\s+'
                                  r'"-I\$\{CMAKE_CURRENT_LIST_DIR\}/main/lvgl_profiler"\s+APPEND\)')
        self.assertLess(project.index("idf_build_set_property"), project.index("project("))
        self.assertIn('"p4_profile.c"', read(os.path.join(P4_MAIN, "CMakeLists.txt")))

    def test_only_the_refresh_the_layout_and_the_drawing_call_the_hooks(self):
        # The others call them too often: each event, each style, each
        # letter of a font.
        values = self.settings()
        for part in ("LAYOUT", "REFR", "DRAW"):
            self.assertEqual(values.get("CONFIG_LV_PROFILER_" + part), "y", part)
        for part in ("INDEV", "DECODER", "FONT", "FS", "STYLE", "TIMER", "CACHE", "EVENT"):
            self.assertEqual(values.get("CONFIG_LV_PROFILER_" + part), "n", part)

    def test_the_hooks_have_the_thread_and_the_clock_of_the_board(self):
        code = no_comments(read(os.path.join(P4_MAIN, "p4_display.c")))
        self.assertIn("p4_profile_enter(xTaskGetCurrentTaskHandle(),tag,esp_timer_get_time());",
                      code)
        self.assertIn("p4_profile_leave(xTaskGetCurrentTaskHandle(),tag,esp_timer_get_time());",
                      code)
        self.assertRegex(code, r"#define\s+PROFILE_EVERY_US\s+\(30\*1000000LL\)")
        self.assertIn("esp_timer_start_periodic(profile_timer,PROFILE_EVERY_US);", code)
        self.assertIn('ESP_LOGI("panel_profile","%s",line);', code)

    def test_the_header_gives_the_macros_that_lvgl_calls(self):
        header = no_comments(read(os.path.join(P4_MAIN, "lvgl_profiler", "p4_profile.h")))
        for macro, call in (("BEGIN_TAG(tag)", "p4_profile_begin(tag)"),
                            ("END_TAG(tag)", "p4_profile_end(tag)"),
                            ("BEGIN", "p4_profile_begin(__func__)"),
                            ("END", "p4_profile_end(__func__)")):
            self.assertRegex(header, r"#define\s+LV_PROFILER_BUILTIN_%s\s+%s"
                             % (re.escape(macro), re.escape(call)))


@unittest.skipUnless(os.path.isdir(LVGL), "no LVGL in managed_components")
class LvglTest(unittest.TestCase):
    """The names that the core counts are steps of LVGL 9.5."""

    def test_lvgl_calls_the_builtin_macros(self):
        conf = read(os.path.join(LVGL, "lv_conf_internal.h"))
        for name in ("BEGIN", "END", "BEGIN_TAG", "END_TAG"):
            self.assertRegex(conf, r"#define\s+LV_PROFILER_%s\s+LV_PROFILER_BUILTIN_%s\b"
                             % (name, name))

    def test_each_name_is_a_step_with_a_hook(self):
        files = {"core/lv_refr.c": ("refr_invalid_areas", "refr_obj_and_children",
                                    "call_flush_cb", "wait_for_flushing"),
                 "draw/lv_draw.c": ("lv_draw_dispatch", "lv_draw_dispatch_wait_for_request"),
                 "draw/sw/lv_draw_sw.c": ("execute_drawing",),
                 "draw/sw/lv_draw_sw_letter.c": ("lv_draw_sw_label",)}
        found = set()
        for path, names in files.items():
            code = read(os.path.join(LVGL, path))
            for name in names:
                body = re.search(r"\b%s\([^;{]*\)\s*\{(.*?)\n\}" % name, code, re.S)
                self.assertTrue(body, name)
                self.assertRegex(body.group(1), r"LV_PROFILER_(REFR|DRAW)_BEGIN;", name)
                found.add(name)
        self.assertIn('LV_PROFILER_LAYOUT_BEGIN_TAG("layout");', read(os.path.join(LVGL, "core/lv_refr.c")))
        found.add("layout")
        self.assertEqual(found, set(NAMES))


if __name__ == "__main__":
    unittest.main()
