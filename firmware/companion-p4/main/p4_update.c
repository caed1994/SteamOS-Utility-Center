// SPDX-FileCopyrightText: 2026 caed1994
// SPDX-License-Identifier: GPL-3.0-or-later

// The update over the network, held back on this board for now.
//
// The PC offers one image, the one of the Waveshare board, and the panel
// takes an offer with a higher build number. An image for the ESP32-S3
// fails the check of the chip in esp_ota, but only after a download of two
// megabytes, at each status. So this build takes no offer until the PC
// offers an image for each board. The link sends the call in main.c here:
// see -Wl,--wrap in CMakeLists.txt.
#include "panel_update.h"

bool __wrap_panel_update_wanted(const char *token, int running,
                                const panel_offer_t *offer)
{
    (void)token;
    (void)running;
    (void)offer;
    return false;
}
