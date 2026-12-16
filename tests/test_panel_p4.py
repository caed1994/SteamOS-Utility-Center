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

import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import unittest
from http.client import HTTPConnection
from http.server import ThreadingHTTPServer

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

    # The settings of LVGL that this board sets in its own way.
    OWN_LVGL = {"CONFIG_LV_DRAW_SW_DRAW_UNIT_CNT": "2"}

    def test_each_lvgl_setting_of_the_waveshare_build_is_here(self):
        values = self.settings()
        shared = os.path.join(REPO, "firmware", "companion",
                              "sdkconfig.defaults")
        for line in read(shared).splitlines():
            if line.startswith("CONFIG_LV_"):
                key, value = line.split("=", 1)
                self.assertEqual(values.get(key), self.OWN_LVGL.get(key, value), key)

    def test_the_frames_get_the_speed_of_the_memory(self):
        # At 80 MHz and with one draw unit, a frame of a swipe took 52 ms.
        values = self.settings()
        self.assertEqual(values.get("CONFIG_SPIRAM_SPEED_200M"), "y")
        self.assertNotIn("CONFIG_SPIRAM_SPEED_80M", values)
        self.assertEqual(values.get("CONFIG_CACHE_L2_CACHE_256KB"), "y")

    def test_lvgl_counts_no_profile(self):
        # The hooks of the profiler cost about 4 fps in a swipe.
        values = self.settings()
        self.assertNotEqual(values.get("CONFIG_LV_USE_PROFILER"), "y")
        self.assertNotIn("CONFIG_LV_PROFILER_INCLUDE", values)

    def test_each_object_keeps_the_mask_of_its_styles(self):
        # The walk over the objects took 15 ms of each frame of a swipe.
        self.assertEqual(self.settings().get("CONFIG_LV_OBJ_STYLE_CACHE"), "y")


class DisplayTest(unittest.TestCase):
    """Facts of the display that the board showed."""

    def test_lvgl_does_not_swap_the_bytes_of_a_pixel(self):
        # With the swap, the dark theme came out brown with green text.
        code = no_comments(read(os.path.join(P4_MAIN, "p4_display.c")))
        self.assertRegex(code, r"#define\s+PANEL_SWAP_BYTES\s+false\b")
        self.assertRegex(code, r"\.swap_bytes\s*=\s*PANEL_SWAP_BYTES\b")

    def test_lvgl_draws_a_whole_screen_in_psram(self):
        # Build 7 drew into two stripes of 30 rows in internal memory. A
        # frame of a swipe took 24/32/34 ms against 23/29/30 ms, the stripes
        # took 120 KB of internal memory, and the owner saw parts of the
        # frame before during a swipe.
        code = no_comments(read(os.path.join(P4_MAIN, "p4_display.c")))
        self.assertRegex(code, r"\.buffer_size\s*=\s*P4_LCD_H_RES\s*\*\s*P4_LCD_V_RES\s*,")
        self.assertRegex(code, r"\.double_buffer\s*=\s*true\b")
        self.assertRegex(code, r"\.buff_dma\s*=\s*false\b")
        self.assertRegex(code, r"\.buff_spiram\s*=\s*true\b")

    def test_lvgl_walks_the_objects_once_for_each_frame(self):
        # With two tiles, the walk over the objects took 15 ms of each frame.
        code = no_comments(read(os.path.join(P4_MAIN, "p4_display.c")))
        self.assertRegex(code, r"\blv_display_set_tile_cnt\(\s*screen\s*,\s*1\s*\)\s*;")
        self.assertNotRegex(code, r"\blv_display_set_tile_cnt\(\s*screen\s*,\s*[02-9]")


class UpdateTest(unittest.TestCase):
    """The P4 panel asks the PC for the image of its board."""

    def test_the_p4_build_draws_and_asks_for_its_board(self):
        text = re.sub(r"#[^\n]*", " ",
                      read(os.path.join(P4_MAIN, "CMakeLists.txt")))
        self.assertRegex(text, r"target_compile_definitions\(\$\{COMPONENT_LIB\}"
                               r"\s+PRIVATE\s+PANEL_BOARD_P4\s*\)")
        self.assertNotIn("--wrap", text)

    def test_the_two_sides_name_one_header(self):
        text = read(os.path.join(SHARED, "panel_update.h"))
        self.assertIn('#define PANEL_UPDATE_BOARD_HEADER "%s"'
                      % companion.BOARD_HEADER, text)

    def test_each_request_names_the_board(self):
        """The status picks the offer, and the download the image. Both
        must come from the same board."""
        code = logic_code()["main.c"]
        for head in (r"static int attempt\(", r"static bool download\("):
            found = re.search(head + r".*?\n\}", code, re.S)
            self.assertIsNotNone(found, head)
            self.assertRegex(found.group(0),
                             r"esp_http_client_set_header\(client,\s*"
                             r"PANEL_UPDATE_BOARD_HEADER,\s*PANEL_UPDATE_BOARD\)")
        self.assertRegex(code, r'pc_text\(offer\.board,\s*sizeof offer\.board,'
                               r'\s*firmware,\s*"board"\)')


def compiler():
    return shutil.which("cc") or shutil.which("gcc")


def buildable():
    """Whether this machine has a C compiler and the mbedtls headers."""
    return bool(compiler()) and any(
        os.path.exists(os.path.join(place, "mbedtls", "md.h"))
        for place in ("/usr/include", "/usr/local/include"))


def image_bytes(version, size=4096):
    """An ESP-IDF image with that version in its app description."""
    head = bytearray(size)
    head[0] = companion.IMAGE_MAGIC
    at = companion.APP_DESC_OFFSET
    head[at:at + 4] = companion.APP_DESC_MAGIC.to_bytes(4, "little")
    raw = version.encode()
    head[at + companion.VERSION_AT:at + companion.VERSION_AT + len(raw)] = raw
    return bytes(head)


TOKEN = "x" * 32


class BoardTree:
    """A toolbox with an image of each board, each with its stamp."""

    VERSIONS = {companion.BOARD_WAVESHARE: "61-1eec536",
                companion.BOARD_ELECROW_P4: "7-2bc0f11"}

    def make_tree(self):
        root = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, root, ignore_errors=True)
        for project, name in ((companion.FIRMWARE_DIR, "main.c"),
                              (companion.P4_FIRMWARE_DIR, "p4_board.c")):
            main = os.path.join(root, project, "main")
            os.makedirs(main)
            with open(os.path.join(main, name), "w") as handle:
                handle.write("int %s;\n" % name[:-2])
        self.data = {}
        for board, (project, fingerprint) in companion.BOARDS.items():
            where = os.path.join(root, project, "prebuilt")
            for part in companion.IMAGE_PARTS:
                path = os.path.join(where, part)
                os.makedirs(os.path.dirname(path), exist_ok=True)
                with open(path, "wb") as handle:
                    handle.write(b"\0")
            self.data[board] = image_bytes(self.VERSIONS[board], 8192)
            with open(os.path.join(where, "steamos_companion.bin"),
                      "wb") as handle:
                handle.write(self.data[board])
            with open(os.path.join(where, companion.STAMP_NAME), "w") as handle:
                handle.write(fingerprint(root) + "\n")
        return root

    def offers(self, root):
        return {board: companion.FirmwareOffer((root,), board=board)
                for board in companion.BOARDS}


class BoardOfferTest(BoardTree, unittest.TestCase):
    """The service offers each board the image of its own project."""

    def setUp(self):
        self.offer = self.offers(self.make_tree())

    def test_each_board_gets_its_own_image(self):
        for board, version in self.VERSIONS.items():
            self.assertEqual(self.offer[board].current()["version"], version)

    def test_the_waveshare_offer_keeps_its_old_form(self):
        """A Waveshare panel with an older firmware takes it."""
        signed = self.offer[companion.BOARD_WAVESHARE].signed(TOKEN)
        self.assertNotIn("board", signed)
        self.assertEqual(signed["sign"], companion.offer_signature(
            TOKEN, 61, 8192, signed["sha256"]))

    def test_the_p4_offer_names_its_board_under_the_signature(self):
        signed = self.offer[companion.BOARD_ELECROW_P4].signed(TOKEN)
        self.assertEqual(signed["board"], companion.BOARD_ELECROW_P4)
        self.assertEqual(signed["sign"], companion.offer_signature(
            TOKEN, 7, 8192, signed["sha256"], companion.BOARD_ELECROW_P4))
        self.assertNotEqual(signed["sign"], companion.offer_signature(
            TOKEN, 7, 8192, signed["sha256"]))

    def test_the_waveshare_stamp_does_not_pass_for_the_p4(self):
        root = self.make_tree()
        where = os.path.join(root, companion.P4_PREBUILT_DIR)
        with open(os.path.join(where, companion.STAMP_NAME), "w") as handle:
            handle.write(companion.firmware_fingerprint(root) + "\n")
        self.assertIsNone(companion.FirmwareOffer(
            (root,), board=companion.BOARD_ELECROW_P4).current())


class BoardServeTest(BoardTree, unittest.TestCase):
    """The header of the panel picks the offer and the image."""

    def setUp(self):
        self.nonces = companion.Nonces()
        httpd = ThreadingHTTPServer(
            ("127.0.0.1", 0),
            companion.make_handler(TOKEN, self.nonces,
                                   self.offers(self.make_tree())))
        thread = threading.Thread(target=httpd.serve_forever, daemon=True)
        thread.start()
        self.addCleanup(httpd.server_close)
        self.addCleanup(httpd.shutdown)
        self.conn = HTTPConnection("127.0.0.1", httpd.server_port)
        self.addCleanup(self.conn.close)

    def get(self, path, board=None):
        nonce = self.nonces.issue()
        headers = {companion.NONCE_HEADER: nonce,
                   companion.AUTH_HEADER: companion.signature(
                       TOKEN, "GET", path, nonce, b"")}
        if board:
            headers[companion.BOARD_HEADER] = board
        self.conn.request("GET", path, headers=headers)
        answer = self.conn.getresponse()
        return answer, answer.read()

    def test_a_panel_with_no_header_is_a_waveshare_board(self):
        answer, body = self.get("/v1/status")
        self.assertEqual(json.loads(body)["firmware"]["build"], 61)
        answer, body = self.get(companion.FIRMWARE_PATH)
        self.assertEqual(body, self.data[companion.BOARD_WAVESHARE])

    def test_the_p4_gets_its_offer_and_its_image(self):
        answer, body = self.get("/v1/status", companion.BOARD_ELECROW_P4)
        offer = json.loads(body)["firmware"]
        self.assertEqual((offer["build"], offer["board"]),
                         (7, companion.BOARD_ELECROW_P4))
        answer, body = self.get(companion.FIRMWARE_PATH,
                                companion.BOARD_ELECROW_P4)
        self.assertEqual(answer.status, 200)
        self.assertEqual(body, self.data[companion.BOARD_ELECROW_P4])

    def test_a_board_the_service_does_not_know_gets_nothing(self):
        answer, body = self.get("/v1/status", "another-board")
        self.assertEqual(answer.status, 200)
        self.assertIsNone(json.loads(body)["firmware"])
        answer, _ = self.get(companion.FIRMWARE_PATH, "another-board")
        self.assertEqual(answer.status, 404)


@unittest.skipUnless(buildable(), "no C compiler or no mbedtls headers here")
class PanelBoardTest(BoardTree, unittest.TestCase):
    """panel_update.c of each board, built here, against the service."""

    @classmethod
    def setUpClass(cls):
        cls.where = tempfile.mkdtemp()
        cls.built = {}
        for board, flags in ((companion.BOARD_WAVESHARE, []),
                             (companion.BOARD_ELECROW_P4, ["-DPANEL_BOARD_P4"])):
            program = os.path.join(cls.where, board)
            cls.built[board] = (program, subprocess.run(
                [compiler(), "-Wall", "-Wextra", "-Werror"] + flags +
                ["-I", SHARED, "-o", program,
                 os.path.join(REPO, "tests", "c", "panel-update-harness.c"),
                 os.path.join(SHARED, "panel_update.c"),
                 os.path.join(SHARED, "panel_auth.c"), "-lmbedcrypto"],
                capture_output=True, text=True))

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.where, ignore_errors=True)

    def ask(self, board, *words):
        program, built = self.built[board]
        self.assertEqual(built.returncode, 0, built.stderr)
        done = subprocess.run([program] + [str(one) for one in words],
                              capture_output=True, text=True, timeout=10)
        self.assertEqual(done.returncode, 0, done.stderr)
        return done.stdout.strip()

    def wanted(self, board, signed):
        words = [signed["build"], signed["size"], signed["sha256"],
                 signed["sign"]]
        if "board" in signed:
            words.append(signed["board"])
        return self.ask(board, "wanted", TOKEN, 1, *words) == "1"

    def setUp(self):
        offers = self.offers(self.make_tree())
        self.signed = {board: offer.signed(TOKEN)
                       for board, offer in offers.items()}

    def test_the_p4_names_a_board_the_service_knows(self):
        self.assertEqual(self.ask(companion.BOARD_ELECROW_P4, "board"),
                         companion.BOARD_ELECROW_P4)
        self.assertEqual(self.ask(companion.BOARD_WAVESHARE, "board"), "")

    def test_each_panel_takes_the_offer_for_its_board_only(self):
        for panel in companion.BOARDS:
            for board, signed in self.signed.items():
                self.assertEqual(self.wanted(panel, signed), panel == board,
                                 (panel, board))

    def test_the_board_is_under_the_signature(self):
        """A Waveshare offer with the name of the P4 added is no offer
        for the P4."""
        signed = dict(self.signed[companion.BOARD_WAVESHARE],
                      board=companion.BOARD_ELECROW_P4)
        self.assertFalse(self.wanted(companion.BOARD_ELECROW_P4, signed))

    def test_the_two_sides_sign_alike_with_a_board(self):
        sha = "ab" * 32
        self.assertEqual(
            self.ask(companion.BOARD_ELECROW_P4, "sign", TOKEN, 7, 8192, sha,
                     companion.BOARD_ELECROW_P4),
            companion.offer_signature(TOKEN, 7, 8192, sha,
                                      companion.BOARD_ELECROW_P4))


@unittest.skipUnless(compiler(), "no C compiler here")
class ScreenTest(unittest.TestCase):
    """The screen that ui.c draws for. See panel_screen.h."""

    def size(self, *flags):
        where = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, where, ignore_errors=True)
        source = os.path.join(where, "size.c")
        with open(source, "w") as handle:
            handle.write('#include <stdio.h>\n#include "panel_screen.h"\n'
                         "int main(void){printf(\"%d %d %d %d %d\\n\","
                         "PANEL_SCREEN_W,PANEL_SCREEN_H,PANEL_COLUMN_X,"
                         "PANEL_COLUMN_Y,PANEL_WIDE(1,2));return 0;}\n")
        program = os.path.join(where, "size")
        built = subprocess.run([compiler(), "-Wall", "-Werror"] + list(flags)
                               + ["-I", SHARED, "-o", program, source],
                               capture_output=True, text=True)
        self.assertEqual(built.returncode, 0, built.stderr)
        return subprocess.run([program], capture_output=True, text=True,
                              check=True).stdout.split()

    def test_the_waveshare_build_draws_the_square(self):
        self.assertEqual(self.size(), ["480", "480", "0", "0", "1"])

    def test_the_p4_build_draws_a_column_in_the_middle(self):
        self.assertEqual(self.size("-DPANEL_BOARD_P4"),
                         ["1024", "600", "272", "60", "2"])

    def test_the_p4_display_and_ui_have_one_size(self):
        board = no_comments(read(os.path.join(P4_MAIN, "p4_board.h")))
        self.assertRegex(board, r"#define\s+P4_LCD_H_RES\s+1024\b")
        self.assertRegex(board, r"#define\s+P4_LCD_V_RES\s+600\b")
        code = no_comments(read(os.path.join(P4_MAIN, "p4_display.c")))
        self.assertRegex(code, r"_Static_assert\(\s*P4_LCD_H_RES\s*==\s*PANEL_SCREEN_W"
                               r"\s*&&\s*P4_LCD_V_RES\s*==\s*PANEL_SCREEN_H")

    def test_the_preview_draws_the_square_unless_asked(self):
        text = read(os.path.join(REPO, "firmware", "companion", "preview",
                                 "CMakeLists.txt"))
        self.assertRegex(text, r"option\(PANEL_BOARD_P4\s+\"[^\"]*\"\s+OFF\)")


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


class LogPortTest(unittest.TestCase):
    """scripts/panel-log.sh names the port of each board when the port
    is not there. The owner asked the Elecrow board on /dev/ttyACM0, the
    port of the Waveshare board."""

    def test_a_missing_port_names_the_port_of_each_board(self):
        script = os.path.join(REPO, "scripts", "panel-log.sh")
        done = subprocess.run(["bash", script, "/dev/panel-port-that-is-not-there", "1"],
                              capture_output=True, text=True, timeout=30)
        self.assertEqual(done.returncode, 1, done.stderr)
        self.assertIn("The Waveshare board is /dev/ttyACM0, the Elecrow board /dev/ttyUSB0.",
                      done.stderr)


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
