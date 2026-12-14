// SPDX-FileCopyrightText: 2026 caed1994
// SPDX-License-Identifier: GPL-3.0-or-later

// The speaker of the Elecrow board: two NS4168 amplifiers on I2S1, with
// the functions of esp_codec_dev.h that main.c uses for its sounds.
//
// An NS4168 has no registers. It takes the I2S data, and GPIO30 switches
// it: low is on, high is off. The pins and that level are the ones of the
// sound examples of Elecrow. The volume scales the samples, because the
// amplifier has no volume of its own.
#include "esp_codec_dev.h"
#include "bsp/esp-bsp.h"
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_log.h"

#define SOUND_LRCLK 21
#define SOUND_BCLK 22
#define SOUND_DATA 23
#define SOUND_SWITCH 30
#define SOUND_ON 0
#define SOUND_OFF 1
/* Samples scaled in one go. A longer write goes in parts of this size. */
#define SOUND_PART 512

struct p4_speaker {
    i2s_chan_handle_t channel;
    int volume;
    bool open;
};

static struct p4_speaker speaker;

esp_codec_dev_handle_t bsp_audio_codec_speaker_init(void)
{
    if (speaker.channel) return &speaker;
    const gpio_config_t power = {.pin_bit_mask = 1ULL << SOUND_SWITCH,
                                 .mode = GPIO_MODE_OUTPUT,
                                 .pull_up_en = GPIO_PULLUP_DISABLE,
                                 .pull_down_en = GPIO_PULLDOWN_DISABLE,
                                 .intr_type = GPIO_INTR_DISABLE};
    if (gpio_config(&power) != ESP_OK) return NULL;
    gpio_set_level(SOUND_SWITCH, SOUND_OFF);
    i2s_chan_config_t config = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
    config.auto_clear = true;
    esp_err_t err = i2s_new_channel(&config, &speaker.channel, NULL);
    if (err != ESP_OK) {
        ESP_LOGW("p4_sound", "No I2S channel for the speaker: %s", esp_err_to_name(err));
        speaker.channel = NULL;
        return NULL;
    }
    speaker.volume = 100;
    return &speaker;
}

int esp_codec_dev_open(esp_codec_dev_handle_t dev, esp_codec_dev_sample_info_t *fs)
{
    if (!dev || !dev->channel || !fs || fs->bits_per_sample != 16 || fs->channel != 1)
        return ESP_ERR_INVALID_ARG;
    if (dev->open) return ESP_OK;
    /* Mono data, which the driver sends in both slots: one to each NS4168. */
    const i2s_std_config_t std = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(fs->sample_rate),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,
                                                        I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = SOUND_BCLK,
            .ws = SOUND_LRCLK,
            .dout = SOUND_DATA,
            .din = I2S_GPIO_UNUSED,
        },
    };
    esp_err_t err = i2s_channel_init_std_mode(dev->channel, &std);
    if (err == ESP_OK) err = i2s_channel_enable(dev->channel);
    dev->open = err == ESP_OK;
    return err;
}

int esp_codec_dev_set_out_vol(esp_codec_dev_handle_t dev, int volume)
{
    if (!dev) return ESP_ERR_INVALID_ARG;
    dev->volume = volume < 0 ? 0 : volume > 100 ? 100 : volume;
    return ESP_OK;
}

int esp_codec_dev_set_out_mute(esp_codec_dev_handle_t dev, bool mute)
{
    if (!dev) return ESP_ERR_INVALID_ARG;
    return gpio_set_level(SOUND_SWITCH, mute ? SOUND_OFF : SOUND_ON);
}

int esp_codec_dev_write(esp_codec_dev_handle_t dev, void *data, int len)
{
    if (!dev || !dev->open || !data || len < 0) return ESP_ERR_INVALID_ARG;
    static int16_t part[SOUND_PART];
    const int16_t *samples = data;
    size_t count = (size_t)len / sizeof(int16_t);
    while (count > 0) {
        size_t now = count < SOUND_PART ? count : SOUND_PART;
        for (size_t i = 0; i < now; i++) part[i] = (int16_t)(samples[i] * dev->volume / 100);
        size_t written = 0;
        esp_err_t err = i2s_channel_write(dev->channel, part, now * sizeof(int16_t),
                                          &written, portMAX_DELAY);
        if (err != ESP_OK) return err;
        samples += now;
        count -= now;
    }
    return ESP_OK;
}
