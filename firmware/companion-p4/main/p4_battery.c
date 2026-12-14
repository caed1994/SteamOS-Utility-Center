// SPDX-FileCopyrightText: 2026 caed1994
// SPDX-License-Identifier: GPL-3.0-or-later

// The supply of the Elecrow board, with the functions of panel_battery.h.
//
// The charger TP4059 has no bus. A small microcontroller (STC8H1K08) reads
// the voltage of the cell and the state of the charger, and drives the two
// LEDs of the board. It is on the I2C bus, but no document and no example
// of Elecrow gives its address or its registers. So this board reports no
// supply, and the screen leaves the place of the battery empty, as the
// Waveshare board does when it does not find its chip.
#include "panel_battery.h"
#include "esp_log.h"

esp_err_t panel_battery_init(void)
{
    ESP_LOGI("panel_battery","This board reports no battery: the monitor of its "
             "charger has no known interface");
    return ESP_ERR_NOT_SUPPORTED;
}

bool panel_battery_read(panel_supply_t *supply, int *percent, bool *charging)
{
    *supply=PANEL_SUPPLY_UNKNOWN;
    *percent=-1;
    *charging=false;
    return false;
}

bool panel_battery_cable(void)
{
    return false;
}

bool panel_battery_detail(panel_power_detail_t *out)
{
    *out=(panel_power_detail_t){.vbat_mv=-1,.vbus_mv=-1,.vsys_mv=-1,
        .die_c=PANEL_NO_DEGREES,.phase=-1,.charge_ma=-1,.charge_mv=-1,.input_ma=-1};
    return false;
}
