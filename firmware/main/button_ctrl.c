#include "button_ctrl.h"

#include "board_pins.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"

static const char *TAG = "btn";

#define DEBOUNCE_US (50 * 1000)

static int64_t s_last_change_us = 0;
static int s_stable_level = 1; /* pulled up idle */
static int s_last_raw = 1;

esp_err_t button_ctrl_init(void)
{
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << BOARD_BTN_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t err = gpio_config(&io);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "GPIO1 config failed (%s)", esp_err_to_name(err));
        return err;
    }
    s_last_raw = gpio_get_level(BOARD_BTN_GPIO);
    s_stable_level = s_last_raw;
    s_last_change_us = esp_timer_get_time();
    ESP_LOGI(TAG, "GPIO1 start/pause ready (active-low, internal pull-up)");
    return ESP_OK;
}

button_event_t button_ctrl_poll(void)
{
    int raw = gpio_get_level(BOARD_BTN_GPIO);
    int64_t now = esp_timer_get_time();

    if (raw != s_last_raw) {
        s_last_raw = raw;
        s_last_change_us = now;
        return BTN_EVT_NONE;
    }

    if ((now - s_last_change_us) < DEBOUNCE_US) {
        return BTN_EVT_NONE;
    }

    if (raw != s_stable_level) {
        int prev = s_stable_level;
        s_stable_level = raw;
        /* Falling edge = press (active low) */
        if (prev == 1 && raw == 0) {
            ESP_LOGI(TAG, "press → toggle record/pause");
            return BTN_EVT_TOGGLE_RECORD;
        }
    }
    return BTN_EVT_NONE;
}
