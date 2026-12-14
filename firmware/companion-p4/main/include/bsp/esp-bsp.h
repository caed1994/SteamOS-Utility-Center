// SPDX-FileCopyrightText: 2026 caed1994
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

/* The functions of the Waveshare board support that the shared logic in
 * ../companion/main calls. The Elecrow board has no such component, so
 * p4_board.c and p4_sound.c give them. Same names, same arguments. */
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "esp_codec_dev.h"

/* 0 to 100. The duty of the backlight PWM, see p4_board.c. */
esp_err_t bsp_display_brightness_set(int brightness_percent);

/* The LVGL lock. 0 waits with no end. */
bool bsp_display_lock(uint32_t timeout_ms);
void bsp_display_unlock(void);

/* The speaker of the board. NULL while the board has no sound. */
esp_codec_dev_handle_t bsp_audio_codec_speaker_init(void);
