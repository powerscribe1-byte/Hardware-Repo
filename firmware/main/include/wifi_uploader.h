#pragma once

#include "esp_err.h"

/**
 * Wi-Fi HTTP uploader (Step 3).
 *
 * Scans /sdcard for finalized `seg-*.wav` chunks, uploads them to
 * POST /v1/sessions/:id/audio with strict ACK verification, and deletes
 * chunks only after durable accept (HTTP 201 new segment OR HTTP 200
 * idempotent segment with matching sha256).
 *
 * Configuration is loaded at runtime from:
 *   /sdcard/powerscribe-upload.json
 */
esp_err_t wifi_uploader_start(void);

