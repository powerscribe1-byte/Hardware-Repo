#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Onboard Sense PDM capture at 16 kHz / 16-bit mono.
 * First-pass: opens I2S PDM RX when CONFIG allows; otherwise soft-fails so UART bring-up still works.
 */

esp_err_t pdm_capture_init(void);
esp_err_t pdm_capture_start(void);
esp_err_t pdm_capture_stop(void);
bool pdm_capture_is_running(void);

/** Read up to max_samples int16 frames into dst. Returns samples read (0 if idle/stub). */
size_t pdm_capture_read(int16_t *dst, size_t max_samples, uint32_t timeout_ms);

#ifdef __cplusplus
}
#endif
