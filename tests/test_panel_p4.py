# SPDX-FileCopyrightText: 2026 caed1994
# SPDX-License-Identifier: GPL-3.0-or-later

"""The firmware of the Elecrow CrowPanel Advanced 9 inch (ESP32-P4).

firmware/companion-p4 builds the logic of the Waveshare firmware with board
code of its own. Nothing here can build it, so this holds the facts that the
build depends on and that no compiler of this machine checks:

- the P4 build compiles every logic file of the Waveshare build, and it
  replaces only the files that speak to the board;
- the p4_ files give each function of the replaced files that the logic
  calls, and the shims give each board call of the logic;
- the settings name the chip revision and the pins of this board;
- the Waveshare build reads no file of the P4 build, and the two images
  have fingerprints of their own.
"""

from __future__ import annotations

import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(REPO, "server"))
sys.path.insert(0, os.path.join(REPO, "gui"))

from steamos_utility_center import companion  # noqa: E402
import ledpanel  # noqa: E402

SHARED = os.path.join(REPO, "firmware", "companion", "main")
P4 = os.path.join(REPO, "firmware", "companion-p4")
P4_MAIN = os.path.join(P4, "main")

# The files of the Waveshare build that speak to its board. The P4 build
# gives the functions of their headers in the p4_ files.
REPLACED = ("panel_power.c", "panel_battery.c", "panel_clock.c",
            "panel_display.c", "panel_motion.c", "panel_rtc.c")


def read(path):
    with open(path, encoding="utf-8") as handle:
        return handle.read()


def no_comments(text):
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    return re.sub(r"//[^\n]*", " ", text)


def waveshare_sources():
    text = read(os.path.join(SHARED, "CMakeLists.txt"))
    block = re.search(r"SRCS(.*?)INCLUDE_DIRS", text, re.S).group(1)
    return re.findall(r'"([\w.]+\.c)"', block)


def p4_logic():
    text = read(os.path.join(P4_MAIN, "CMakeLists.txt"))
    block = re.search(r"set\(logic(.*?)\)", text, re.S).group(1)
    return block.split()


def p4_sources():
    return sorted(name for name in os.listdir(P4_MAIN)
                  if name.startswith("p4_") and name.endswith(".c"))


def p4_code():
    return "\n".join(no_comments(read(os.path.join(P4_MAIN, name)))
                     for name in p4_sources())


def logic_code():
    return {name: no_comments(read(os.path.join(SHARED, name)))
            for name in p4_logic()}


def defines(code, name):
    """True if the code holds the body of the function with this name."""
    return re.search(r"\b%s\s*\([^;{}]*\)\s*\{" % re.escape(name),
                     code) is not None


def calls(code, name):
    return re.search(r"\b%s\s*\(" % re.escape(name), code) is not None


def header_functions(header):
    text = no_comments(read(os.path.join(SHARED, header)))
    return re.findall(r"^[a-z][\w \*]*?\b(panel_\w+)\s*\(", text, re.M)


class SourceListTest(unittest.TestCase):
    """The P4 build compiles the logic of the Waveshare build, all of it."""

    def test_the_logic_is_the_waveshare_list_less_the_board_files(self):
        waveshare = waveshare_sources()
        self.assertTrue(set(REPLACED) <= set(waveshare))
        expected = sorted(set(waveshare) - set(REPLACED))
        self.assertEqual(sorted(p4_logic()), expected)

    def test_no_logic_file_is_named_two_times(self):
        self.assertEqual(len(p4_logic()), len(set(p4_logic())))

    def test_each_p4_file_is_in_the_build(self):
        text = read(os.path.join(P4_MAIN, "CMakeLists.txt"))
        for name in p4_sources():
            self.assertIn('"%s"' % name, text)

    def test_each_logic_file_exists(self):
        for name in p4_logic():
            self.assertTrue(os.path.isfile(os.path.join(SHARED, name)), name)


class BoardFunctionTest(unittest.TestCase):
    """The link of the P4 build finds each function that the logic calls."""

    HEADERS = {"panel_display.h": "panel_display.c",
               "panel_power.h": "panel_power.c",
               "panel_battery.h": "panel_battery.c",
               "panel_motion.h": "panel_motion.c",
               "panel_rtc.h": "panel_rtc.c",
               "panel_clock.h": "panel_clock.c"}

    def test_each_header_belongs_to_a_replaced_file(self):
        self.assertEqual(sorted(self.HEADERS.values()), sorted(REPLACED))

    def test_each_called_function_has_a_body_in_a_p4_file(self):
        logic = "\n".join(logic_code().values())
        board = p4_code()
        checked = 0
        for header in self.HEADERS:
            names = header_functions(header)
            self.assertTrue(names, header)
            for name in names:
                if calls(logic, name):
                    checked += 1
                    self.assertTrue(defines(board, name),
                                    "%s from %s" % (name, header))
        self.assertGreater(checked, 15)

    def test_each_board_call_of_the_logic_is_in_the_shim(self):
        logic = "\n".join(logic_code().values())
        shim = no_comments(read(os.path.join(P4_MAIN, "include", "bsp",
                                             "esp-bsp.h")))
        board = p4_code()
        names = sorted(set(re.findall(r"\b(bsp_\w+)\s*\(", logic)))
        self.assertTrue(names)
        for name in names:
            self.assertRegex(shim, r"\b%s\s*\(" % name)
            self.assertTrue(defines(board, name), name)

    def test_each_codec_call_of_the_logic_is_in_the_shim(self):
        logic = "\n".join(logic_code().values())
        shim = no_comments(read(os.path.join(P4_MAIN, "include",
                                             "esp_codec_dev.h")))
        board = p4_code()
        names = sorted(set(re.findall(r"\b(esp_codec_dev_\w+)\s*\(",
                                      logic)))
        self.assertTrue(names)
        for name in names:
            self.assertRegex(shim, r"\b%s\s*\(" % name)
            self.assertTrue(defines(board, name), name)


class SettingsTest(unittest.TestCase):
    """The settings of the build name this board."""

    def settings(self):
        values = {}
        for line in read(os.path.join(P4, "sdkconfig.defaults")).splitlines():
            if line.startswith("CONFIG_") and "=" in line:
                key, value = line.split("=", 1)
                values[key] = value
        return values

    def test_the_chip_and_its_revision(self):
        # V1.0 to V1.2 of the board carry a P4 of revision 1.
        values = self.settings()
        self.assertEqual(values["CONFIG_IDF_TARGET"], '"esp32p4"')
        self.assertEqual(values["CONFIG_ESP32P4_SELECTS_REV_LESS_V3"], "y")

    def test_the_wifi_chip_pins(self):
        # The order of V1.1 and later. Reset is the EN line on GPIO32.
        values = self.settings()
        prefix = "CONFIG_ESP_HOSTED_PRIV_SDIO_PIN_"
        pins = {"CMD_SLOT_1": "19", "CLK_SLOT_1": "18", "D0_SLOT_1": "17",
                "D1_4BIT_BUS_SLOT_1": "16", "D2_4BIT_BUS_SLOT_1": "15",
                "D3_4BIT_BUS_SLOT_1": "14"}
        for name, pin in pins.items():
            self.assertEqual(values[prefix + name], pin, name)
        self.assertEqual(values["CONFIG_ESP_HOSTED_SDIO_GPIO_RESET_SLAVE"],
                         "32")
        self.assertEqual(values["CONFIG_ESP_HOSTED_SDIO_4_BIT_BUS"], "y")

    def test_the_flash_layout_is_that_of_the_waveshare_board(self):
        values = self.settings()
        name = values["CONFIG_PARTITION_TABLE_CUSTOM_FILENAME"].strip('"')
        self.assertTrue(os.path.samefile(
            os.path.join(P4, name),
            os.path.join(REPO, "firmware", "companion", "partitions.csv")))

    def test_the_task_stacks_in_psram_can_run(self):
        # panel_psram.h refuses a build with no XIP from PSRAM.
        self.assertEqual(self.settings()["CONFIG_SPIRAM_XIP_FROM_PSRAM"], "y")

    def test_each_lvgl_setting_of_the_waveshare_build_is_here(self):
        values = self.settings()
        shared = os.path.join(REPO, "firmware", "companion",
                              "sdkconfig.defaults")
        for line in read(shared).splitlines():
            if line.startswith("CONFIG_LV_"):
                key, value = line.split("=", 1)
                self.assertEqual(values.get(key), value, key)


class DisplayTest(unittest.TestCase):
    """Facts of the display that the board showed."""

    def test_lvgl_does_not_swap_the_bytes_of_a_pixel(self):
        # With the swap, the dark theme came out brown with green text.
        code = no_comments(read(os.path.join(P4_MAIN, "p4_display.c")))
        self.assertRegex(code, r"#define\s+PANEL_SWAP_BYTES\s+false\b")
        self.assertRegex(code, r"\.swap_bytes\s*=\s*PANEL_SWAP_BYTES\b")


class UpdateTest(unittest.TestCase):
    """The P4 panel takes no update until the PC offers an image for it."""

    def test_the_update_decision_goes_to_the_p4_file(self):
        text = read(os.path.join(P4_MAIN, "CMakeLists.txt"))
        self.assertIn("-Wl,--wrap=panel_update_wanted", text)
        self.assertIn('"p4_update.c"', text)
        code = no_comments(read(os.path.join(P4_MAIN, "p4_update.c")))
        self.assertTrue(defines(code, "__wrap_panel_update_wanted"))
        self.assertRegex(code, r"return\s+false\s*;")

    def test_the_wrapped_function_is_one_that_main_calls(self):
        self.assertTrue(calls(logic_code()["main.c"], "panel_update_wanted"))
        self.assertIn("panel_update_wanted",
                      header_functions("panel_update.h"))


class SeparationTest(unittest.TestCase):
    """The Waveshare build reads no file of the P4 build."""

    def tree(self):
        root = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, root)
        for path in (companion.FIRMWARE_DIR, companion.P4_FIRMWARE_DIR):
            shutil.copytree(os.path.join(REPO, path),
                            os.path.join(root, path),
                            ignore=shutil.ignore_patterns(
                                "build", "prebuilt", "managed_components",
                                "sdkconfig", "sdkconfig.old"))
        return root

    def change(self, root, *parts):
        with open(os.path.join(root, *parts), "a",
                  encoding="utf-8") as handle:
            handle.write("\n/* changed */\n")

    def test_a_p4_file_changes_the_p4_fingerprint_only(self):
        root = self.tree()
        waveshare = companion.firmware_fingerprint(root)
        p4 = companion.p4_firmware_fingerprint(root)
        self.change(root, companion.P4_FIRMWARE_DIR, "main", "p4_board.c")
        self.assertEqual(companion.firmware_fingerprint(root), waveshare)
        self.assertNotEqual(companion.p4_firmware_fingerprint(root), p4)

    def test_a_logic_file_changes_both(self):
        root = self.tree()
        waveshare = companion.firmware_fingerprint(root)
        p4 = companion.p4_firmware_fingerprint(root)
        self.change(root, companion.FIRMWARE_DIR, "main", "ui.c")
        self.assertNotEqual(companion.firmware_fingerprint(root), waveshare)
        self.assertNotEqual(companion.p4_firmware_fingerprint(root), p4)

    def test_the_p4_image_does_not_change_the_p4_fingerprint(self):
        root = self.tree()
        p4 = companion.p4_firmware_fingerprint(root)
        where = os.path.join(root, companion.P4_PREBUILT_DIR)
        os.makedirs(where)
        with open(os.path.join(where, companion.STAMP_NAME), "w",
                  encoding="utf-8") as handle:
            handle.write(p4 + "\n")
        self.assertEqual(companion.p4_firmware_fingerprint(root), p4)

    def test_the_waveshare_image_stays_where_it_is(self):
        self.assertEqual(companion.PREBUILT_DIR,
                         os.path.join("firmware", "companion", "prebuilt"))
        self.assertFalse(companion.P4_PREBUILT_DIR.startswith(
            companion.FIRMWARE_DIR + os.sep))


class WorkflowTest(unittest.TestCase):
    """The two CI jobs build their own board and write their own image."""

    def workflow(self, name):
        return read(os.path.join(REPO, ".github", "workflows", name))

    def test_the_waveshare_job_does_not_start_on_a_p4_change(self):
        text = self.workflow("companion-firmware.yml")
        self.assertNotIn("companion-p4", text)
        self.assertIn("'firmware/companion/**'", text)

    def test_the_p4_job_starts_on_each_source_of_its_fingerprint(self):
        text = self.workflow("companion-p4-firmware.yml")
        paths = re.findall(r"^      - '([^']+)'$", text, re.M)
        for source in companion.P4_FIRMWARE_SOURCE:
            covered = any(
                source == path or (path.endswith("/**") and (
                    source == path[:-3] or source.startswith(path[:-2])))
                for path in paths)
            self.assertTrue(covered, source)
        self.assertIn("!firmware/companion-p4/prebuilt/**", paths)

    def test_the_p4_job_writes_the_p4_stamp_and_its_lock(self):
        text = self.workflow("companion-p4-firmware.yml")
        self.assertIn("companion.p4_firmware_fingerprint", text)
        self.assertNotIn("companion.firmware_fingerprint", text)
        self.assertIn("out=" + companion.P4_PREBUILT_DIR, text)
        self.assertIn("git add firmware/companion-p4/prebuilt "
                      "firmware/companion-p4/dependencies.lock", text)
        self.assertIn("idf.py set-target esp32p4", text)

    def test_both_jobs_use_the_same_container(self):
        image = re.compile(r"container: (\S+)")
        self.assertEqual(
            image.findall(self.workflow("companion-firmware.yml")),
            image.findall(self.workflow("companion-p4-firmware.yml")))

    def test_the_p4_job_pushes_after_the_waveshare_job(self):
        text = self.workflow("companion-p4-firmware.yml")
        wait = text.index("workflows/companion-firmware.yml/runs")
        self.assertLess(wait, text.index("git push"))


class FlashBoardTest(unittest.TestCase):
    """scripts/flash-companion.sh finds the board from the USB id.

    Nothing here writes a board. udevadm and the Python of esptool are
    shell scripts, and the second one records what it was asked to do.
    """

    SCRIPT = os.path.join(REPO, "scripts", "flash-companion.sh")

    # The Python of the esptool environment: esptool is there, and each
    # call goes to the record.
    VENV_PYTHON = "#!/bin/sh\necho \"$*\" >> \"$RECORD\"\nexit 0\n"

    def run_it(self, vendor, product, image=True):
        root = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, root, ignore_errors=True)
        tools = os.path.join(root, "bin")
        os.makedirs(tools)
        self.write(os.path.join(tools, "udevadm"),
                   "#!/bin/sh\necho ID_VENDOR_ID=%s\necho ID_MODEL_ID=%s\n"
                   "echo ID_MODEL=Some_Board\n" % (vendor, product))
        venv = os.path.join(root, ".local", "share",
                            "steamos-utility-center", "esptool", "bin")
        os.makedirs(venv)
        self.write(os.path.join(venv, "python"), self.VENV_PYTHON)
        record = os.path.join(root, "record")
        open(record, "w").close()
        port = os.path.join(root, "ttyFake")
        open(port, "w").close()
        command = ["bash", self.SCRIPT, port]
        if image:
            build = os.path.join(root, "image")
            for part in companion.IMAGE_PARTS:
                path = os.path.join(build, part)
                os.makedirs(os.path.dirname(path), exist_ok=True)
                open(path, "w").close()
            command.append(build)
        prefix = []
        if os.geteuid() == 0:
            os.chmod(root, 0o755)
            for top, folders, files in os.walk(root):
                for name in [top] + [os.path.join(top, one)
                                     for one in folders + files]:
                    os.chown(name, 65534, 65534)
            prefix = ["setpriv", "--reuid=65534", "--regid=65534",
                      "--clear-groups"]
        place = dict(os.environ, HOME=root, RECORD=record,
                     PATH="%s:%s" % (tools, os.environ["PATH"]))
        done = subprocess.run(prefix + command, capture_output=True,
                              text=True, env=place, timeout=60)
        with open(record) as handle:
            return done, handle.read(), root

    def write(self, path, text):
        with open(path, "w") as handle:
            handle.write(text)
        os.chmod(path, 0o755)

    def test_the_elecrow_board_gets_the_p4_and_its_bootloader_offset(self):
        done, calls, root = self.run_it("1a86", "7522")
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertIn("--chip esp32p4", calls)
        self.assertIn("0x2000 %s/image/bootloader/bootloader.bin" % root,
                      calls)
        self.assertIn("0x20000 %s/image/steamos_companion.bin" % root, calls)

    def test_the_waveshare_board_keeps_the_s3_and_0x0(self):
        done, calls, root = self.run_it("303a", "1001")
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertIn("--chip esp32s3", calls)
        self.assertIn("0x0 %s/image/bootloader/bootloader.bin" % root, calls)

    def test_another_ch340_is_refused(self):
        done, calls, _root = self.run_it("1a86", "7523")
        self.assertNotEqual(done.returncode, 0)
        self.assertIn("not an Espressif board", done.stderr)
        self.assertNotIn("esptool", calls)

    def test_the_elecrow_board_takes_its_own_image(self):
        done, calls, _root = self.run_it("1a86", "7522", image=False)
        self.assertIn(os.path.join("firmware", "companion-p4", "prebuilt"),
                      done.stderr + calls)
        self.assertNotIn(os.path.join("firmware", "companion", "prebuilt"),
                         done.stderr + calls)

    def test_the_script_and_the_page_know_the_same_chip(self):
        text = read(self.SCRIPT)
        self.assertIn('CH340K="%04x:%04x"' % ledpanel.ELECROW_USB, text)


class PageBoardTest(unittest.TestCase):
    """The panel page writes the image of the board on the port."""

    def ports(self, *found):
        was = ledpanel.serialport.list_ports
        ledpanel.serialport.list_ports = lambda: [
            {"device": device, "vid": vid, "pid": pid}
            for device, vid, pid in found]
        self.addCleanup(setattr, ledpanel.serialport, "list_ports", was)

    def test_the_board_follows_the_usb_id(self):
        self.ports(("/dev/ttyUSB0", 0x1A86, 0x7522),
                   ("/dev/ttyACM0", 0x303A, 0x1001))
        self.assertEqual(ledpanel.companion_board("/dev/ttyUSB0"),
                         companion.BOARD_ELECROW_P4)
        self.assertEqual(ledpanel.companion_board("/dev/ttyACM0"),
                         companion.BOARD_WAVESHARE)
        self.assertEqual(ledpanel.companion_board("/dev/ttyACM7"),
                         companion.BOARD_WAVESHARE)
        self.assertEqual(ledpanel.companion_board(None),
                         companion.BOARD_WAVESHARE)

    def tree(self):
        root = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, root)
        shutil.copytree(P4, os.path.join(root, companion.P4_FIRMWARE_DIR),
                        ignore=shutil.ignore_patterns(
                            "build", "prebuilt", "managed_components"))
        shutil.copytree(SHARED, os.path.join(root, companion.FIRMWARE_DIR,
                                             "main"))
        return root

    def image(self, root, where, stamp):
        for part in companion.IMAGE_PARTS:
            path = os.path.join(root, where, part)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            open(path, "w").close()
        with open(os.path.join(root, where, companion.STAMP_NAME), "w",
                  encoding="utf-8") as handle:
            handle.write(stamp + "\n")

    def test_the_p4_image_with_its_stamp_is_written(self):
        root = self.tree()
        self.image(root, companion.P4_PREBUILT_DIR,
                   companion.p4_firmware_fingerprint(root))
        self.assertEqual(
            ledpanel.companion_image(root, companion.BOARD_ELECROW_P4),
            (os.path.join(root, companion.P4_PREBUILT_DIR),
             ledpanel.IMAGE_SHIPPED))

    def test_the_waveshare_stamp_does_not_pass_for_the_p4(self):
        root = self.tree()
        self.image(root, companion.P4_PREBUILT_DIR,
                   companion.firmware_fingerprint(root))
        self.assertEqual(
            ledpanel.companion_image(root, companion.BOARD_ELECROW_P4)[1],
            ledpanel.IMAGE_STALE)

    def test_the_waveshare_image_is_not_one_for_the_p4(self):
        root = self.tree()
        self.image(root, companion.PREBUILT_DIR,
                   companion.firmware_fingerprint(root))
        self.assertEqual(
            ledpanel.companion_image(root, companion.BOARD_ELECROW_P4),
            ("", ledpanel.IMAGE_NONE))
        self.assertEqual(
            ledpanel.companion_image(root)[0],
            os.path.join(root, companion.PREBUILT_DIR))


if __name__ == "__main__":
    unittest.main()
