// SPDX-FileCopyrightText: 2026 caed1994
// SPDX-License-Identifier: GPL-3.0-or-later

// The Elecrow board has no motion sensor. These are the functions of
// panel_motion.h for a board with none: a lift never wakes the panel.
#include "panel_motion.h"

esp_err_t panel_motion_init(void)
{
    return ESP_ERR_NOT_SUPPORTED;
}

void panel_motion_watch(bool on)
{
    (void)on;
}

bool panel_motion_take_lift(void)
{
    return false;
}
