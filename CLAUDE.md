<!--
SPDX-FileCopyrightText: 2026 caed1994
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Notes for Claude Code

This file is the memory of the project for each new session. It gives the
rules of the owner, the map of the repository, and the facts that were
measured on the hardware. Trust it, and read a source file only when the task
needs that file.

## 1. Rules of the owner

- Branch: work on `experimental` and push to it. A session can start on a branch such as `claude/...`. Then change to `experimental` before the first change, and bring the commits of that branch to `experimental` first.
- Other branches: push to `main`, `addfeature` and `debug` only when the owner asks ("push auf alle branches"). They take a fast-forward from `experimental`.
- Language: reply in German. Write code, comments, commit messages and documents in English. Words for the panel screen go in `panel_text.h`, in English and German.
- Replies: short, with no filler. Say what changed, what was checked, and what the owner must do on the board.
- Bigger features: report the plan first and wait for the approval of the owner. Do small fixes and clear requests directly.
- Measure, do not assert. Say which part is verified and which part is not. A cause with no measurement is a guess, and the reply says so.
- Prove a new test with one or two mutations of the code that it guards, in a scratch copy of the tree.
- Commit and push before the end of each turn. End each commit message with the attribution lines that the session gives.

## 2. Token economy

- Use this file as the map. Do not explore the tree to find what this file says.
- Find a symbol with `grep -n` first. Then read only the lines that you need, with `sed -n` or with an offset and a limit.
- Do not open generated or large files: `panel_font_*.c`, `panel_clock_font.c`, `panel_count_font.c`, `icons.c`, `firmware/companion/prebuilt/`, `managed_components/`, `third-party-licenses/`, `decky/dist/`, `docs/previews/`.
- Do not read a file again after an edit. The edit tool fails when a change does not apply.
- Send long output through `tail`, `head` or `grep`. Never print a full build log or a full test log.
- Put independent tool calls in one message. Do not start subagents unless the owner asks for them.
- During the work, run the tests of the changed module only. Run the full suite one time, before the push.
- Do not repeat the diff in the reply. Do not write a long report.
- Keep a commit message short: a title, the reason, and one line that starts with "Checked:".

## 3. Map of the repository

| Path | What it is |
| --- | --- |
| `server/steamos_utility_center/` | The service of the PC (Python 3, no third-party packages) |
| `server/*.service`, `*.conf` | systemd units and configuration templates |
| `server/steamos-utility-centerctl` | the control command that speaks JSON (`ctl.py`) |
| `gui/` | the control panel, Tk (`steamos-utility-center-panel`) |
| `decky/` | the Game Mode plugin (TypeScript and `main.py`) |
| `firmware/companion/` | the wall panel firmware (ESP-IDF, LVGL) |
| `firmware/companion/preview/` | host builds of the screen with LVGL: checks and a preview |
| `firmware/companion-p4/` | the wall panel firmware for the Elecrow CrowPanel Advanced 9" (ESP32-P4, board V1.2): the logic of `firmware/companion/main` with its own `p4_` board files, CI `companion-p4-firmware.yml`, image in `prebuilt/` (`tests/test_panel_p4.py`). `PANEL_BOARD_P4` gives 1024 x 600 (`panel_screen.h`): two pages of 480 x 408 side by side (`PAGE_STEP` 472), a gap of 12 between each two cards, the time in the middle of the head (`check_wide`). Only the P4 has: the card of the sensors 60 high with bars of the load, marks of the pages in the bottom row (`dots_show`), card names in one font with the sign in the accent colour (`card_name`), a large sign over the words of an empty card (`empty_sign`), large tiles for the controllers, a card of the load on the page of the PC, rounder corners, flat cards and buttons with a clear border (`EDGE_OPA`, `check_look`), a choice that is on in a pale tint of the accent and not in the full accent (`LIT_FACE`), the name of the PC and the first two controllers in pills in the head (`connection_show`, `pill_in`), a value with a small muted unit on the base line of its number (`reading_at`, `set_reading`), greyed buttons that only fade and do not take the grey of the LVGL theme (`recolor_opa`), bars and the numbers of readings that glide to a new value in 300 ms while the slides are on (`bar_to`, `count_to`, `check_glide`), orange and red for a temperature from 85 and 95 °C, a battery at 20 and 10 % and a memory at 90 % (`heat_colour`, `battery_colour`), a lighter dark card (`DARK_CARD` in `panel_theme.c`), and the picture of the game that runs at the top of its card (`art_fetch` in `main.c`, `panel_ui_art`, `art_decode`, `check_art`). The picture is a baseline JPEG of 460 x 215, or of up to four times that size, halved one time; the TJPGD of LVGL decodes it. A progressive JPEG gives no picture. Which files the librarycache on the PC holds is not measured. `check_modern` holds these and the contrast of each label in each theme and accent, because `check_pages` holds the square screen only. The settings, the controllers, the PC and the panel show their cards in two columns, `SIDE_STEP` apart, and the head goes from edge to edge (`check_wide`). Each other screen is a column of 480 in the middle. Each P4 number goes through `PANEL_WIDE(square, wide)`, so the Waveshare build keeps its pixels. A P4 preview: `cmake -DPANEL_BOARD_P4=ON` |
| `firmware/led-client/` | the LED bar firmware, PlatformIO, ESP8266 or ESP32 |
| `scripts/` | appliers, installer parts, flash and log tools |
| `install.sh`, `uninstall.sh` | install by module (`modules.py`): `led`, `pegboard`, `power`, `cec`, `companion`, `system` |
| `tests/` | Python tests; `tests/c/` holds the C harnesses for firmware logic |
| `tools/ste-check.py` | the style check of all prose |
| `docs/` | `PROTOCOL.md` (serial frames), `STYLE.md` (STE rules), `WIRING.md` |
| `leds-valve-shim/`, `cec-toolkit/`, `dbus-next/` | work of other people: do not change, other licences |

## 4. The PC side

The PC is a Steam Machine with SteamOS. The root file system is read-only.
The installer keeps its copy in `/var/lib/steamos-utility-center` and the
clone of the source in `/var/lib/steamos-utility-center/source`.

| Part | Fact |
| --- | --- |
| LED service | `service.py`: kernel shim, renderer, USB serial to the LED client (frames in `docs/PROTOCOL.md`) |
| Modules | `led` (the bar from Steam: game, achievements, messages, load), `pegboard` (Nanoleaf Pegboard Desk Dock on USB), `power` (CPU governor and EPP, GPU through LACT), `cec` (television), `companion` (the wall panel), `system` (drives, controller wake, magic packet, Game Mode plugin) |
| Settings | `/etc/steamos-utility-center.conf`, `-power.conf`, `-pegboard.conf` |
| Appliers | `scripts/apply-*.sh`, installed at fixed paths and run as root through `sudo -n` |
| sudoers | `ctl.sudoers_text`: one program and one file on each line, no wildcard |
| Wall panel service | `companion.py`, a user service of the desktop user, never root, port 8765 |
| Wall panel API | `GET /v1/status` (every 3 s), `POST /v1/action`, `POST /v1/led`, `POST /v1/cpu`, `GET /v1/firmware`, `GET /v1/art/<id>` (the `header.jpg` of the game from the librarycache of Steam, 300 KB at most; `steamapps.art_path`) |
| Wall panel auth | HMAC with a nonce, headers `X-Panel-Nonce` and `X-Panel-Auth`, no clock needed |
| Wall panel secret | `~/.config/steamos-utility-center/companion-token`, 32 characters or more |
| Pairing | `pairing.py` and `panel_pair.c`: X25519 (RFC 7748), a token and a code of six digits from the shared secret. `POST /v1/pair` and `GET /v1/pair/<id>` need no signature. One request at a time, 300 s |
| Pairing answer | the request in `$XDG_RUNTIME_DIR/steamos-utility-center-pairing.json`, the answer in `...-pairing-answer.json`. The control panel and the Decky plugin (`ctl pair accept <id>`) give the answer |
| Search for the PC | the panel broadcasts `steamos-utility-center discover 1` to UDP 8765, and `pairing.Responder` answers with the port and the host name |
| Refusals | 409 a change runs, 501 no module, 403 no sudo rule, 502 refused, 401 new nonce |
| Actions | a name from the fixed table `ACTIONS`, sent to subprocess with no shell |
| Mirror effect | `screen.py`: `RAINBOW_SHOWS=mirror` in Game Mode, `DESKTOP_SCENE=mirror` on the desktop. The LED service cannot see `/run/user` (`ProtectHome=yes`). So the user unit `steamos-utility-center-mirror` (`--mirror`) reads the screen with gst-launch-1.0: the PipeWire node `gamescope` first, else the share of the portal (only for the desktop scene, and only while `kwin_wayland` runs) |
| Mirror pipe | `/run/steamos-utility-center/mirror`, mode 0622, messages of 52 bytes. The LED service opens it only while the bar shows the mirror, and that starts the capture. Each change of the settings starts the LED service again, and the pipe goes and comes back: the capture goes on for `KEEP_SECONDS` (10 s), so gamescope sees no new reader (measured with the test stream: same gst-launch before and after) |
| Mirror start | With no picture the renderer gives the slot to the rainbow of Steam (`render._substitute`). So Watcher sends `screen.START` (kind 2) each `REPEAT_SECONDS` while it asks, starts or waits with no colours, and `Mirror.colours` gives `DARK_BAR` while a start is newer than `HOLD`, or in the first `START_GRACE` (4 s) after the pipe opens. Container, test stream: before 0.2 to 0.5 s of rainbow, with a still screen 3 s; now dark, then the picture. A mirror that cannot run (no GStreamer, refused, no screen) still gives the rainbow |
| Mirror status | `$XDG_RUNTIME_DIR/steamos-utility-center-mirror.json`, read by `companion.py` (`led.mirror`) and the Status page of the control panel. The LED service makes the pipe at each start, and Watcher looks for it each 2 s. So the control panel reads the status again 4 s after a change (`MIRROR_LOOK`) |
| Mirror cost | measured with GStreamer 1.24 and a test source: two scale steps cost less than 0.3 ms for each picture. Python with the profiles: 1.4 ms for each picture (2.1 % of one core at 15 fps, container). With a stream like that of gamescope (memfd, 1080p, 60 fps) in the container: 6 % of one core with no videorate, 2.5 % at 15 fps. Each picture is mapped again, so the cost is page faults. The same stream at 4K: 3.1 % of one core at 15 fps, 1080p 2.7 to 2.9 %, because the nearest-neighbour step reads only the pixels that it needs. The full size costs the compositor: one CPU copy of a 4K picture takes 3.2 ms in the container (4.8 % of one core at 15 fps). What gamescope or KWin spend on it is not measured on the PC |
| Mirror profiles | `MIRROR_PROFILE` (Game Mode) and `DESKTOP_MIRROR_PROFILE` (the desktop) = `pop` (Color Pop, default), `cinematic`, `solid`; names in `screen.PROFILE_NAMES`, English in each language. All use the light of the screen (`screen.LIGHT`, the sRGB curve), not the pixel values: the values made the bar pale. Saturation of the light, 12 Godot demo screenshots: screen 0.49, old bar 0.33, cinematic 0.45, pop 0.71, solid 0.63 (simulated, not measured on the strip). The LED service eases by the profile of the mode that shows the mirror (`Mirror.ease_for`, `screen.EASING`); Watcher uses the profile of its source and reads both again after a change of the file (`ProfileFile`, each 2 s). API keys `mirror_profile` and `desktop_mirror_profile` (`companion.LED_MIRROR`); on the panel a button beside "Mirror" on each card opens a menu of the three for that card (`profile_open`, `profile_card`) |
| Mirror stream | gamescope gives BGRx in a memfd, rate 0/1, no duration on the buffers, and a picture only when the screen changes (none at the start of a capture). `videorate max-rate=` stops on it with a failed assertion (GStreamer 1.24 and 1.26), so the pipeline has `videorate drop-only=true ! video/x-raw,framerate=15/1`. If videorate fails, Watcher starts again without it |
| Lost stream | pipewiresrc sets `node.dont-reconnect`. When its node goes, WirePlumber 0.4 sends "target not found" and gst-launch stops. WirePlumber 0.5.8 (`linking/prepare-link.lua`) sends no error, and the reader waits with no picture. With that rule in the container, the old Watcher sent the last colours of the desktop in Game Mode with no end. So `_check_desktop` stops the capture when KWin ends (`shared_by`) or the node goes (`has_node`). The Game Mode capture stops when the node of gamescope goes or has a new `object.serial`: PipeWire gave a new gamescope the old id (41 again, serial 205 then 209, container) |
| Desktop screen | `portal.py`: the screen cast portal through the carried `dbus_next` (`load_dbus`). One screen, no pointer, `persist_mode` 2 from version 4; the restore token in `~/.config/steamos-utility-center/mirror-screen-token` (0600, never in a log, good for one start). `portal.Share` holds bus and session in a thread; `stop()` takes an open dialog off the screen. Each capture is a new share, because each reader needs its own fd (`ScreenCast.remote`). `pipewiresrc fd=N path=<node>` (`screen.command(fd=)`, `Pipeline(keep=)`) |
| Desktop screen on the PC | measured with `--screen-probe`: Wayland, GStreamer 1.26.4, portal version 5 (monitor, window; pointer hidden, embedded, metadata). First start: dialog, answer after 3.3 s. Second start with the token: no dialog, 0.0 s, so the portal keeps the approval for a program with no Flatpak. Screen 2194 x 1234. Pipeline 0.9 % of one core at 15 fps; `kwin_wayland` 2.1 % with no capture, 15.4 to 16.6 % with it |
| Desktop screen, second PC | a PC with a dedicated GPU and CPU: Wayland, GStreamer 1.28.5, portal version 4. Restore works (0.0 s). 2560 x 1440. Pipeline 0.8 % of one core; `kwin_wayland` 2.2 % with no capture, 4.2 % with it. Second probe: 0.9 % with no capture, 4.8 % with a capture, 5.8 % with a second reader. Why KWin costs about 2 to 4 % here and 13 to 14 % on the Steam Machine is not known |
| Desktop refusal | a cancelled dialog, or a share that the person stops in KDE while KWin runs, gives `refused`. It holds for the process id of that KWin (`refused_by`), so a new desktop session asks again. The Status page button "Ask again for the screen" restarts the user unit |
| Rate limit | `video/x-raw,max-framerate=15/1` after `pipewiresrc`, measured on the second PC: KWin then sends no picture, gst-launch gives no error, and `kwin_wayland` stays at its idle load (0.7 %). A second reader of the same share with no limit gives 15 fps. So the limit stops the pictures, and the code has no limit now. Why KWin sends nothing is not known |
| Slow reader | Watcher reads with it in both modes (`screen.command(slow=True)`): `pipewiresrc min-buffers=2 max-buffers=2 ! identity sleep-time=66666`, no videorate. The stream finds no free buffer between two pictures, so it copies no picture. Measured in the container with the test stream (1080p, 60 Hz): the producer costs 28.5 to 28.9 % of one core with the old pipeline and 13.5 to 13.7 % with this one (through a portal fd: 27.4 and 10.2 %), at 14.7 to 14.8 fps. With 133 ms: 7.5 fps and 7.5 %. After `SLOW_TRIES` (2) captures in a row with no picture, Watcher reads each picture again (videorate) until it starts again. Whether KWin and gamescope skip pictures in the same way is not measured |
| Mirror test stream | `tools/gamescope-stream.c`: a PipeWire stream like that of gamescope (build and run steps in its head). It needs PipeWire, WirePlumber and a D-Bus session, and a short `XDG_RUNTIME_DIR`. `videotestsrc ... framerate=0/1` gives the videorate failure with no PipeWire |

## 5. The wall panel firmware

The board is a Waveshare ESP32-S3-Touch-LCD-4B ("Smart 86 Box"). It asks the
PC for its status over Wi-Fi and has no cable to the PC in normal use.

| Item | Fact |
| --- | --- |
| Versions | ESP-IDF 5.5.5, LVGL 9.5.0, esp_lvgl_port 2.9.0, BSP 2.0.0, GT911 driver 1.2.1 (`dependencies.lock`) |
| Memory | 16 MB flash, 8 MB PSRAM; LVGL objects and some task stacks in PSRAM (`panel_psram.h`) |
| Display | ST7701, 480 x 480 RGB; direct mode with two frame buffers in PSRAM; bounce buffers of 40 rows |
| Pixel clock | 12 MHz in the boot animation, 16 MHz awake, 8 MHz in standby. 4 MHz showed each line twice |
| Backlight | GPIO4, LEDC 5 kHz, 10 bit, inverted. 5 % is the lowest steady level. It cannot go dark |
| CPU clock | 240 MHz awake, 80 MHz in standby (`panel_clock.c`). Below 80 the PSRAM slows. No light sleep. A standby after the timeout on the cable keeps 240 (`clock_may_rest` in `main.c`): the owner saw its cover flicker slightly at 80 MHz, and a standby by the key did not. The key standby stops Wi-Fi and the poll of the PC. The cause is not measured; a late copy into the bounce buffers is a guess |
| I2C bus | SDA GPIO47, SCL GPIO48: TCA9554 0x20, AXP2101 0x34, PCF85063 0x51, QMI8658 0x6B, GT911, audio codecs |
| Upper key (PWR) | EXIO4 through a BSS138, high while pressed. A short press toggles the standby |
| Lower key (BOOT) | GPIO0, low while pressed. A short press opens the start page |
| Keys | one task, every 15 ms; settle 20 ms; short press 40 to 1000 ms (`panel_key.c`, `panel_power.c`) |
| Touch | GT911, read by LVGL every 15 ms; its INT line (EXIO6) is not used. Each place that takes a tap is 48 px each way, 44 at the edge of the screen (`BUTTON_REACH`, `check_touch`) |
| Standby | a black cover with a clock (`panel_ui_sleep.c`), one draw a minute. The key standby turns Wi-Fi off |
| Pages | settings, order, controllers, PC and panel slide in from the right in 250 ms and out again in 220 ms (`slide_in`, `slide_out`). A page is built hidden, and its slide starts after the build. A frame draws the band only beside the page (`slide_step`). The screen checks run with the slides off; `check_navigation` checks them and draws their frames |
| Alarm clock | one alarm on the clock page (`panel_alarm.c`, NVS key `alarm`): weekdays or one time, snooze 5 min, rings 5 min. Both keys snooze, Off by touch only. The cover shows the next ring |
| Settings | NVS namespace `panel`: Wi-Fi, server, token, page order, theme, accent, language and more |
| Update | the PC offers `firmware/companion/prebuilt/` through `/v1/firmware`; two slots, boot on trial. The P4 sends `X-Panel-Board: elecrow-p4` and gets `firmware/companion-p4/prebuilt/`; its offer names the board under the signature. No header is the Waveshare board, with the old offer |
| P4 frames | Elecrow board, build 4: PSRAM 80 MHz, L2 cache 128 KB, one LVGL draw unit. Swipes 16 fps; interval 63/95/99 ms, draw 52/87/94 ms, lead 9/21/92 ms (mean/95 %/most); free internal memory 422 KB, at the least 379 KB (photo of the panel page). Build 5 with PSRAM 200 MHz, L2 cache 256 KB and two draw units (`sdkconfig.defaults` of the P4): swipes 34 fps; interval 29/33/94 ms, draw 25/30/32 ms, lead 3/4/70 ms, panel frames 18/81/1/0 %; free internal memory 290 KB, at the least 248 KB. The panel shows a frame each 17.9 ms (55.9 Hz). The draw time holds the wait for the DMA2D copy of the frame before it: LVGL waits in `draw_buf_flush` before `LV_EVENT_FLUSH_START`. `panel_frames` measures that wait from `LV_EVENT_FLUSH_WAIT_START` to `..._FINISH`: the row "Buffer wait" on the P4 page and `wait=` in the health line. The square page has no room for the row. Build 6 (photo): 35 fps; interval 28/33/68 ms, draw 23/29/30 ms, buffer wait 0/0/4 ms, lead 3/13/67 ms; free internal memory 289 KB, at the least 247 KB. So the copy adds nothing to the draw time, and the rendering takes it. Build 6 drew into 2 buffers of 1024 x 600 in PSRAM. Build 7 drew into 2 stripes of 1024 x 30 in internal memory (photo): 36 fps; draw 24/32/34 ms, buffer wait 0/0/0 ms; free internal memory 168 KB, at the least 126 KB. The owner saw parts of the frame before during a swipe. So build 8 has the buffers of build 6 again. Build 9 counts the steps of each frame through the profiler hooks of LVGL (`p4_profile.c`, in commit 2e2e06c): a line `panel_profile` in the log each 30 s with frame, layout, walk, dispatch, idle, flush, draw and text in ms for each frame. Build 9 (log, 484 frames of swipes): frame 29.9, walk 15.3, dispatch 4.7, idle 11.3, flush 0.9 ms in the LVGL task; draw 34.5 ms in the two draw threads together, text 7.7 ms of it; 52 draw tasks and 2747 hook calls for each frame; 31 fps, draw time 28/39/41 ms. So the hooks cost about 5 ms of each frame, and the walk in the one LVGL task is the brake: the draw threads work about 58 % of the time. LVGL splits a swipe of about 1024 x 430 into 2 tiles (`tile_cnt` is the number of draw units) and walks the objects once for each tile (`lv_refr.c`, read, not measured). Build 10 sets `CONFIG_LV_OBJ_STYLE_CACHE`: each object keeps a mask of its style properties, 8 bytes more (72 to 80 bytes in the preview). The preview draws its 330 screens the same with it and without it. Build 11 holds it (log, 748 frames of swipes): frame 30.3 to 30.5, walk 15.6 to 15.9, dispatch 5.9 to 6.0, idle 10.6 to 11.1 ms; 30 fps, draw time 29/36/48 ms. So the cache gives no gain that the log shows, and the look-up of the styles is not the brake. Build 12 keeps the cache and draws one tile for each frame (`lv_display_set_tile_cnt` in `p4_display.c`), so LVGL walks the objects once. Build 12 (log, one window of 235 frames of swipes): frame 27.2, walk 13.2, dispatch 4.0, idle 10.9 ms; draw 31.8 ms in the two threads; 48 draw tasks and 2128 hook calls for each frame; 31 fps, draw time 28/34/48 ms. So the second walk cost about 2.5 ms, not half of the walk. PSRAM 250 MHz and a CPU clock of 400 MHz need a P4 of revision 3. An L2 cache of 512 KB takes 256 KB more of the internal memory, and 290 KB is free. Build 13 takes the profiler out again, because its hooks cost about 4 fps (35 fps in build 8, 31 in build 9). The stripes also walk the objects once for each stripe, so the two effects are not separate. The cause of the old parts is not measured: the 2D-DMA writes each stripe into the frame buffer that the panel shows, over the whole draw time. The P4 does not wait for the panel (`avoid_tearing` off), so its panel frames only round the interval |

Code layout of the firmware:

- `main.c` holds the tasks, the poll of the PC and the standby rules (`display_sleeping`, `ui_tick` every 200 ms). It writes a health log line every 30 s.
- `ui.c` holds every screen: a band of seven pages and the screens over it. It holds no words and no colours of its own.
- Words come from `panel_text.h` (English and German) and colours from `panel_theme.c` (dark, light, eight accents).
- Logic with no ESP-IDF is in its own file and is tested on the host: `tests/c/<name>-harness.c` and `tests/test_<name>.py`.
- Each preview check in `firmware/companion/preview/` must be named in the CI workflow (`tests/test_preview_checks.py`).

Facts about LVGL that cost time:

- `lv_display_enable_invalidation` counts its calls. Balance each switch on with one switch off.
- `LV_DISPLAY_RENDER_MODE_FULL` sends no `LV_EVENT_INVALIDATE_AREA`. A refresh also sends that event as a probe from `get_max_row`.
- `lv_obj_get_width` returns 0 before the layout runs. Call `lv_obj_update_layout` first.
- A label draws a margin of a quarter of its line height past its box.
- LVGL counts the bytes of a character by its first byte (`lv_text_utf8_get_byte_id`). A label with an ellipsis thus reads past a text that ends in the middle of a character. `main.c` cuts a long name of the PC at a byte, so each text of a label goes through `panel_text_whole` (`text_at`, `set_text`).
- A page that slides out stays on the screen for 220 ms, and a press that began on it goes on. `inert` takes the handlers of each object on it. A slider under a finger otherwise writes into a label that the page forgot.

## 6. Hard limits

- AXP2101: write only to register 0x50 bit 4, 0x62, 0x69, and 0x30 bits 2 to 4. Read the other registers only.
- Never put a Wi-Fi password, a token or an API key into output, a log or a commit.
- Do not read the message queue of mangoapp in gamescope.
- A sudoers line has no wildcard. An applier stays at its fixed path.

## 7. Tests and checks

| What | Command |
| --- | --- |
| One module | `python3.12 -m pytest -q tests/test_<name>.py` |
| Full suite (about 3650 tests, 9 min) | `xvfb-run -a python3.12 -m pytest -q -p no:cacheprovider` |
| Prose check, must report 0 | `python3 tools/ste-check.py --quiet` |
| Screen checks | `cmake -S firmware/companion/preview -B <dir>`, then build and run `check_power check_idle check_navigation check_boot check_wol check_pages check_touch check_wide`, and `check_walk <seed> 1500` for the seeds 1 to 6. Run them from the root of the repository |
| Random walk with AddressSanitizer | `tools/panel-walk.sh [first seed] [seeds] [operations]`: builds LVGL and `check_walk` with ASan and UBSan and walks each seed (20 seeds of 3000 operations take about 10 min). A seed that fails keeps its log |
| Draw a screen to a file | `<dir>/panel_preview out.ppm <mode> [de]` (modes in `preview.c`) |
| LED client parser | `./tests/firmware/run.sh` (needs g++) |

Notes for the checks:

- `python3` in the cloud container has no tkinter. Use `python3.12`, and `xvfb-run` for `tests/test_panel_live.py`.
- The C harnesses build with `-Wall -Wextra -Werror`. A build error is a failed test.
- The screen checks need LVGL v9.5.0 in `firmware/companion/managed_components/lvgl__lvgl` (clone it from GitHub).
- `check_walk` takes random ways over the screens: answers of the PC, taps, swipes, the keys and time. The same seed takes the same way. It found the two faults in the list of LVGL facts above, which no written check took.
- A new cloud container can be without pytest, tkinter and the mbedtls headers. Then make a venv with `--system-site-packages`, install pytest in it, and `apt-get install python3-tk libmbedtls-dev`. Without the headers, the tests of the pairing, the signature and the update skip.

## 8. Build, CI and the board

- CI (`.github/workflows/companion-firmware.yml`) runs on each push that changes `firmware/companion/`. It builds in `espressif/idf:v5.5.5` and runs the screen checks.
- CI then commits "Build the wall panel firmware for <sha>" with the image in `prebuilt/`. Always fetch and rebase on `origin/experimental` before a push.
- The owner flashes the image that CI made: the button "Flash the panel" in the control panel, or `scripts/flash-companion.sh /dev/ttyACM0`. The panel also takes it over Wi-Fi.
- The flash script and the panel page find the board from the USB id of the port. `303a` is the Waveshare board: ESP32-S3, bootloader at 0x0. `1a86:7522` is the Elecrow board: CH340K, ESP32-P4, bootloader at 0x2000, image in `firmware/companion-p4/prebuilt`.
- Logs of the board come from the owner: `/var/lib/steamos-utility-center/source/scripts/panel-log.sh /dev/ttyACM0 20`. The Elecrow board is `/dev/ttyUSB0` (CH340). Ask for a log or a photo when a fact of the board is missing.
- A crash dump: `tools/panel-backtrace.py` with the ELF from the artifact of the CI run.
- A local firmware build is optional, because CI builds each push. In the cloud container it needs esp-idf v5.5.5 and the xtensa tool chain from GitHub.
- The component registry and the sites of Espressif and Waveshare were blocked in the cloud container. Copy the components from their GitHub repositories into `managed_components/`, with the hash from `dependencies.lock`.

## 9. Style

- Comments, docstrings and documents follow ASD-STE100 (`docs/STYLE.md`). This applies to `.py`, `.sh`, `.md` and `.service` files.
- A sentence has 25 words or less, an instruction 20. A paragraph has 6 sentences or less.
- Do not use the continuous or the perfect tense, or a dash for a remark. Write "must" for an obligation and "can" for a possibility.
- Tables, code blocks and headings are data and are not checked.
- Write the reason in one place. Do not write the history of a fault into a comment.
- Each `.py`, `.sh`, `.c` and `.h` file starts with an SPDX header (`tests/test_licensing.py`).
- C code follows the style of the file that it is in.

## 10. Open items

None. The owner closed the project, and the open items are dropped.
