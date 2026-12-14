// SPDX-FileCopyrightText: 2026 caed1994
// SPDX-License-Identifier: GPL-3.0-or-later

// The CPU clock of the P4, with the functions of panel_clock.h.
//
// The Waveshare build lowers the clock of its ESP32-S3 in the standby. This
// build keeps the P4 at its full clock: what the power management of the
// P4 does to the DSI panel and to the Wi-Fi link is not measured. The mean
// clock of the health line is counted the same way as on the S3.
#include "panel_clock.h"
#include "esp_cpu.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"

#define STRETCH_MAX_US (10 * 1000 * 1000)

static portMUX_TYPE readings_lock = portMUX_INITIALIZER_UNLOCKED;
static uint32_t last_cycles[portNUM_PROCESSORS];
static int64_t last_us[portNUM_PROCESSORS];
static uint64_t sum_cycles, sum_us;

esp_err_t panel_clock_init(void)
{
    return ESP_OK;
}

void panel_clock_low(bool low)
{
    (void)low;
}

void panel_clock_sample(void)
{
    portENTER_CRITICAL(&readings_lock);
    int core = esp_cpu_get_core_id();
    uint32_t cycles = esp_cpu_get_cycle_count();
    int64_t now = esp_timer_get_time();
    if (last_us[core] != 0 && now > last_us[core] &&
        now - last_us[core] < STRETCH_MAX_US) {
        sum_cycles += (uint32_t)(cycles - last_cycles[core]);
        sum_us += (uint64_t)(now - last_us[core]);
    }
    last_cycles[core] = cycles;
    last_us[core] = now;
    portEXIT_CRITICAL(&readings_lock);
}

void panel_clock_average(unsigned *mhz, unsigned *low_percent)
{
    portENTER_CRITICAL(&readings_lock);
    uint64_t cycles = sum_cycles, us = sum_us;
    sum_cycles = 0;
    sum_us = 0;
    portEXIT_CRITICAL(&readings_lock);
    *mhz = us ? (unsigned)(cycles / us) : 0;
    *low_percent = 0;
}
