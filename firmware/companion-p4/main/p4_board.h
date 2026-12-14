// SPDX-FileCopyrightText: 2026 caed1994
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include "esp_err.h"
#include "driver/i2c_master.h"

/* The Elecrow CrowPanel Advanced 9" (ESP32-P4), board version 1.2.
 * The pins come from its schematic and agree with the examples of Elecrow.
 * The C6 pins of the Wi-Fi are in sdkconfig.defaults. */
#define P4_LCD_H_RES 1024
#define P4_LCD_V_RES 600
#define P4_I2C_PORT 0
#define P4_I2C_SDA 45
#define P4_I2C_SCL 46
#define P4_TOUCH_RST 40
#define P4_TOUCH_INT 42
/* EN and PWM of the backlight driver MT9201. */
#define P4_BACKLIGHT 31
/* The BOOT key K3, low while pressed. */
#define P4_BOOT_KEY 35

/* The one I2C bus of the board: touch, codec, the power monitor and J13.
 * Made at the first call. */
i2c_master_bus_handle_t p4_i2c_bus(void);

/* The two LDO outputs of the chip that the display needs: 2.5 V for the
 * MIPI PHY and 3.3 V. A second call does nothing. */
esp_err_t p4_power_rails(void);

/* The PWM of the backlight, off. Before the first frame. */
esp_err_t p4_backlight_init(void);
