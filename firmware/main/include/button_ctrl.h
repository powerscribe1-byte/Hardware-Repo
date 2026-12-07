#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * GPIO1 start/pause only (Step 2). No bookmark dual-mode.
 * Press toggles recording ↔ paused. Debounced.
 */

typedef enum {
    BTN_EVT_NONE = 0,
    BTN_EVT_TOGGLE_RECORD,  /* start if idle/paused; pause if recording */
} button_event_t;

esp_err_t button_ctrl_init(void);
button_event_t button_ctrl_poll(void);

#ifdef __cplusplus
}
#endif
