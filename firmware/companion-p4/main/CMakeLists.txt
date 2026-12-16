# SPDX-FileCopyrightText: 2026 caed1994
# SPDX-License-Identifier: GPL-3.0-or-later

# The logic of the panel comes from the Waveshare firmware unchanged. Only
# the files that speak to the board are replaced: the p4_ files here give
# the same functions for the Elecrow board. tests/test_panel_p4.py holds
# the two lists equal.
set(shared "${CMAKE_CURRENT_LIST_DIR}/../../companion/main")
set(logic main.c panel_auth.c panel_pair.c panel_text.c panel_ui_sleep.c
    panel_boot.c panel_wol.c panel_key.c ui.c icons.c panel_count_font.c
    panel_clock_font.c panel_font_12.c panel_font_14.c panel_font_16.c
    panel_font_18.c panel_font_20.c panel_font_24.c panel_font_26.c
    panel_font_32.c panel_timer.c panel_alarm.c panel_time.c panel_update.c
    panel_ota.c panel_history.c panel_lift.c panel_pages.c panel_frames.c
    panel_led.c panel_cpu.c panel_taps.c panel_theme.c panel_lvgl_mem.c
    config.c)
list(TRANSFORM logic PREPEND "${shared}/")

idf_component_register(SRCS ${logic} "p4_board.c" "p4_display.c" "p4_power.c"
                            "p4_battery.c" "p4_motion.c" "p4_rtc.c"
                            "p4_clock.c" "p4_sound.c" "p4_profile.c"
    INCLUDE_DIRS "include" "${shared}"
    REQUIRES mbedtls app_update esp_driver_ledc esp_driver_i2c esp_driver_gpio
             esp_wifi esp_event esp_netif esp_http_client esp_http_server
             nvs_flash json esp_lcd esp_timer esp_system esp_app_format
             esp_hw_support esp_driver_i2s lvgl esp_lcd_touch esp_lvgl_port
             esp_lcd_touch_gt911 esp_lcd_ek79007 cmake_utilities esp_hosted
             esp_wifi_remote
    EMBED_TXTFILES "${shared}/setup.html" "${shared}/setup-de.html"
    EMBED_FILES "${shared}/assets/boot-steam.gif")

# panel_lvgl_mem.c gives the memory of LVGL. See ../companion/main.
set_property(TARGET ${COMPONENT_LIB} APPEND PROPERTY INTERFACE_LINK_LIBRARIES "-u lv_mem_init")

# The shared logic draws for the screen of this board and asks the PC for
# the image of this board. See panel_screen.h and panel_update.h.
target_compile_definitions(${COMPONENT_LIB} PRIVATE PANEL_BOARD_P4)
