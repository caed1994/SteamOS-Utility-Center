// SPDX-FileCopyrightText: 2026 caed1994
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

/* The size of the screen of each board.
 *
 * The Waveshare board has a square screen of 480 x 480, and each screen of
 * ui.c is made for it. The Elecrow board (firmware/companion-p4) has 1024 x
 * 600 and defines PANEL_BOARD_P4. There the start screen shows two pages
 * side by side, and each other screen is a column of 480 in the middle.
 * Without PANEL_BOARD_P4 each value here is the number that ui.c had
 * before, so the Waveshare build draws the same pixels. */
#ifdef PANEL_BOARD_P4
#define PANEL_SCREEN_W 1024
#define PANEL_SCREEN_H 600
#else
#define PANEL_SCREEN_W 480
#define PANEL_SCREEN_H 480
#endif

/* The size that each screen other than the start screen is made for. */
#define PANEL_COLUMN 480
/* Where that column starts on the screen. */
#define PANEL_COLUMN_X ((PANEL_SCREEN_W-PANEL_COLUMN)/2)
#define PANEL_COLUMN_Y ((PANEL_SCREEN_H-PANEL_COLUMN)/2)

/* A number of a screen on the square screen, and its number on the wide
 * screen. The start screen of the wide screen uses it for its pages. */
#ifdef PANEL_BOARD_P4
#define PANEL_WIDE(square, wide) (wide)
#else
#define PANEL_WIDE(square, wide) (square)
#endif
