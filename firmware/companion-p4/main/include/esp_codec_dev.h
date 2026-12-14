// SPDX-FileCopyrightText: 2026 caed1994
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

/* The part of the esp_codec_dev interface that main.c uses for its sounds.
 * The speaker of the Elecrow board is an I2S amplifier with no codec to
 * set up, so p4_sound.c gives these functions with the I2S driver. The
 * return value is 0 (ESP_OK) for success, as in esp_codec_dev. */
#include <stdbool.h>
#include <stdint.h>

typedef struct p4_speaker *esp_codec_dev_handle_t;

typedef struct {
    uint8_t bits_per_sample;
    uint8_t channel;
    uint16_t channel_mask;
    uint32_t sample_rate;
    int mclk_multiple;
} esp_codec_dev_sample_info_t;

int esp_codec_dev_open(esp_codec_dev_handle_t dev, esp_codec_dev_sample_info_t *fs);
/* 0 to 100. */
int esp_codec_dev_set_out_vol(esp_codec_dev_handle_t dev, int volume);
int esp_codec_dev_set_out_mute(esp_codec_dev_handle_t dev, bool mute);
/* Mono samples of 16 bits, len in bytes. */
int esp_codec_dev_write(esp_codec_dev_handle_t dev, void *data, int len);
