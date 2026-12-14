// SPDX-FileCopyrightText: 2026 caed1994
// SPDX-License-Identifier: GPL-3.0-or-later
#include "p4_board.h"
#include "bsp/esp-bsp.h"
#include "driver/ledc.h"
#include "esp_ldo_regulator.h"
#include "esp_log.h"
#include "esp_lvgl_port.h"

static const char *TAG = "p4_board";

static i2c_master_bus_handle_t bus;

i2c_master_bus_handle_t p4_i2c_bus(void)
{
    if (bus) return bus;
    const i2c_master_bus_config_t config = {
        .i2c_port = P4_I2C_PORT,
        .sda_io_num = P4_I2C_SDA,
        .scl_io_num = P4_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    esp_err_t err = i2c_new_master_bus(&config, &bus);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "The I2C bus did not start: %s", esp_err_to_name(err));
        bus = NULL;
    }
    return bus;
}

/* LDO 3 feeds VDD_MIPI_DPHY at 2.5 V. LDO 4 gives 3.3 V. Both values are
 * the ones of the examples of Elecrow for this board. */
static esp_ldo_channel_handle_t phy_rail, io_rail;

esp_err_t p4_power_rails(void)
{
    if (phy_rail) return ESP_OK;
    const esp_ldo_channel_config_t phy = {.chan_id = 3, .voltage_mv = 2500};
    esp_err_t err = esp_ldo_acquire_channel(&phy, &phy_rail);
    if (err != ESP_OK) return err;
    const esp_ldo_channel_config_t io = {.chan_id = 4, .voltage_mv = 3300};
    return esp_ldo_acquire_channel(&io, &io_rail);
}

/* The backlight: LEDC at 30 kHz and 11 bits on the EN pin of the MT9201.
 * Below a duty of about 200 of 2047 the driver gives no steady light, so
 * 1 to 100 % go to 218 to 2000, the mapping of the Elecrow examples. GPIO29
 * switches the supply of the driver. The examples of Elecrow leave it as
 * the board starts it, and so does this. */
#define BACKLIGHT_FREQ_HZ 30000
#define BACKLIGHT_FLOOR 200
#define BACKLIGHT_STEP 18

static bool backlight_ready;

esp_err_t p4_backlight_init(void)
{
    if (backlight_ready) return ESP_OK;
    const ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_11_BIT,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = BACKLIGHT_FREQ_HZ,
        .clk_cfg = LEDC_USE_PLL_DIV_CLK,
    };
    esp_err_t err = ledc_timer_config(&timer);
    if (err != ESP_OK) return err;
    const ledc_channel_config_t channel = {
        .gpio_num = P4_BACKLIGHT,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = LEDC_TIMER_0,
        .duty = 0,
        .hpoint = 0,
    };
    err = ledc_channel_config(&channel);
    backlight_ready = err == ESP_OK;
    return err;
}

esp_err_t bsp_display_brightness_set(int brightness_percent)
{
    if (!backlight_ready) return ESP_ERR_INVALID_STATE;
    if (brightness_percent < 0) brightness_percent = 0;
    if (brightness_percent > 100) brightness_percent = 100;
    uint32_t duty = brightness_percent == 0
        ? 0 : (uint32_t)(BACKLIGHT_FLOOR + BACKLIGHT_STEP * brightness_percent);
    esp_err_t err = ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty);
    if (err == ESP_OK) err = ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
    return err;
}

bool bsp_display_lock(uint32_t timeout_ms)
{
    return lvgl_port_lock(timeout_ms);
}

void bsp_display_unlock(void)
{
    lvgl_port_unlock();
}
