// SPDX-FileCopyrightText: 2026 caed1994
// SPDX-License-Identifier: GPL-3.0-or-later

// The clock chip, with the functions of panel_rtc.h that panel_time.c uses.
//
// Board version 1.2 has no clock chip, so the time comes from the network
// alone. Version 2.0 has a PCF8563 at the address of the PCF85063 of the
// Waveshare board, with other registers. ../companion/main/panel_rtc.c
// would read it wrong, so it is not built here.
#include "panel_rtc.h"

esp_err_t panel_rtc_init(void)
{
    return ESP_ERR_NOT_FOUND;
}

bool panel_rtc_read(time_t *utc)
{
    (void)utc;
    return false;
}

esp_err_t panel_rtc_write(time_t utc)
{
    (void)utc;
    return ESP_ERR_INVALID_STATE;
}
