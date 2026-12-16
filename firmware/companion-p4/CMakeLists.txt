# SPDX-FileCopyrightText: 2026 caed1994
# SPDX-License-Identifier: GPL-3.0-or-later

# The wall panel firmware for the Elecrow CrowPanel Advanced 9" (ESP32-P4).
#
# A project of its own, so that no file of the Waveshare build changes. It
# builds the logic in ../companion/main with the board code in main/ here.
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
set(COMPONENTS main)

# The same version scheme as ../companion: the run number of CI, then the
# commit. The panel takes an update only with a higher number.
if(DEFINED ENV{PANEL_BUILD} AND NOT "$ENV{PANEL_BUILD}" STREQUAL "")
    set(PROJECT_VER "$ENV{PANEL_BUILD}-$ENV{PANEL_COMMIT}")
else()
    set(PROJECT_VER "0-local")
endif()

# LVGL includes the header of the profiler of this board by its name
# (CONFIG_LV_PROFILER_INCLUDE), so each component must find it. See
# main/lvgl_profiler/p4_profile.h.
idf_build_set_property(COMPILE_OPTIONS "-I${CMAKE_CURRENT_LIST_DIR}/main/lvgl_profiler" APPEND)

project(steamos_companion)
