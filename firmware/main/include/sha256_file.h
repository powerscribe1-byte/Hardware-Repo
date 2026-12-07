#pragma once

#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * SHA-256 of file bytes (hex lowercase, 64 chars + NUL).
 * Matches cloud X-Content-SHA256 / LIST meta / ACK verification.
 */

esp_err_t sha256_file_hex(const char *path, char out_hex[65]);
esp_err_t sha256_bytes_hex(const uint8_t *data, size_t len, char out_hex[65]);

#ifdef __cplusplus
}
#endif
