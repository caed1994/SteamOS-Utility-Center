// SPDX-FileCopyrightText: 2026 caed1994
// SPDX-License-Identifier: GPL-3.0-or-later

// The key of the Elecrow board, with the functions of panel_power.h.
//
// The Waveshare board has two keys: PWR for the standby and BOOT for the
// start page. This board has one key that a program can read, BOOT (K3).
// Its short press toggles the standby, because a wall panel with no key
// for the standby can sleep only by the timeout. The start page stays one
// swipe away.
#include "panel_power.h"
#include "panel_key.h"
#include "p4_board.h"
#include <inttypes.h>
#include <stdatomic.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "panel_psram.h"

/* The values of panel_power.c, so a press feels the same on both boards. */
#define KEY_PERIOD_MS 15
#define KEY_TASK_PRIORITY 5
#define KEY_TASK_STACK 4096

static atomic_uint toggles;

static uint32_t clock_ms(void){return (uint32_t)(esp_timer_get_time()/1000);}

static void key_task(void *arg)
{
    (void)arg;
    panel_key_t key={0};
    TickType_t next=xTaskGetTickCount();
    for(;;){
        uint32_t now=clock_ms();
        if(panel_key_sample(&key,panel_key_home_pressed(gpio_get_level(P4_BOOT_KEY)),now)){
            atomic_fetch_add(&toggles,1);
            ESP_LOGI("panel_power","BOOT key short press of about %" PRIu32 " ms",
                     now-key.pressed_ms);
        }
        vTaskDelayUntil(&next,pdMS_TO_TICKS(KEY_PERIOD_MS));
    }
}

esp_err_t panel_power_init(void)
{
    const gpio_config_t boot={.pin_bit_mask=1ULL<<P4_BOOT_KEY,.mode=GPIO_MODE_INPUT,
                              .pull_up_en=GPIO_PULLUP_ENABLE,
                              .pull_down_en=GPIO_PULLDOWN_DISABLE,
                              .intr_type=GPIO_INTR_DISABLE};
    esp_err_t err=gpio_config(&boot);
    if(err!=ESP_OK)return err;
    if(panel_psram_task(key_task,"panel_key",KEY_TASK_STACK,KEY_TASK_PRIORITY,tskNO_AFFINITY)!=pdPASS)
        return ESP_ERR_NO_MEM;
    ESP_LOGI("panel_power","BOOT key short press: display standby toggle (GPIO%d, low "
             "while pressed), read every %d ms, the key is %s now",P4_BOOT_KEY,KEY_PERIOD_MS,
             panel_key_home_pressed(gpio_get_level(P4_BOOT_KEY))?"down":"up");
    return ESP_OK;
}

bool panel_power_take_toggle(void){return (atomic_exchange(&toggles,0)&1U)!=0;}

/* A GPIO read does not stall. */
uint32_t panel_power_slowest_read_ms(void){return 0;}

bool panel_power_take_home(void){return false;}
