#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * UART / USB-serial JSON-line shim for HELLO / LIST / GET / ACK / NACK.
 * Bring-up transport only — no Wi-Fi HTTP in Step 2.
 */

esp_err_t uart_shim_init(void);

/** Process one console/UART line if available; call from main loop / task. */
void uart_shim_poll(void);

#ifdef __cplusplus
}
#endif
