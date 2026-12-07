#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "nvs_flash.h"

#include "board_pins.h"
#include "button_ctrl.h"
#include "pdm_capture.h"
#include "uart_shim.h"
#include "wav_chunk.h"
#include "wifi_uploader.h"

static const char *TAG = "main";

typedef enum {
    CAPTURE_IDLE = 0,
    CAPTURE_RECORDING,
    CAPTURE_PAUSED,
} capture_state_t;

static capture_state_t s_state = CAPTURE_IDLE;

static void set_recording(bool on)
{
    if (on) {
        esp_err_t err = wav_chunk_start_recording();
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "start_recording: %s (SD may be absent)", esp_err_to_name(err));
        }
        pdm_capture_start();
        s_state = CAPTURE_RECORDING;
        ESP_LOGI(TAG, "state=RECORDING");
    } else {
        pdm_capture_stop();
        wav_chunk_pause_flush();
        s_state = CAPTURE_PAUSED;
        ESP_LOGI(TAG, "state=PAUSED (chunk flushed)");
    }
}

static void capture_task(void *arg)
{
    (void)arg;
    int16_t buf[256];
    while (true) {
        if (s_state == CAPTURE_RECORDING) {
            size_t n = pdm_capture_read(buf, sizeof(buf) / sizeof(buf[0]), 100);
            if (n > 0) {
                esp_err_t err = wav_chunk_write_pcm(buf, n);
                if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
                    ESP_LOGW(TAG, "write_pcm: %s", esp_err_to_name(err));
                }
            } else {
                vTaskDelay(pdMS_TO_TICKS(10));
            }
        } else {
            vTaskDelay(pdMS_TO_TICKS(50));
        }
    }
}

static void control_task(void *arg)
{
    (void)arg;
    while (true) {
        uart_shim_poll();

        button_event_t ev = button_ctrl_poll();
        if (ev == BTN_EVT_TOGGLE_RECORD) {
            if (s_state == CAPTURE_RECORDING) {
                set_recording(false);
            } else {
                set_recording(true);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "PowerScribe XIAO ESP32S3 Sense — Step 2 skeleton");
    ESP_LOGI(TAG, "board=%s rate=%d chunk=%ds btn=GPIO%d",
             BOARD_ID_STRING, BOARD_AUDIO_SAMPLE_RATE_HZ, BOARD_CHUNK_SECONDS, (int)BOARD_BTN_GPIO);

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }

    /* Soft-fail modules so USB/UART bring-up works without SD/mic attached */
    err = pdm_capture_init();
    ESP_LOGI(TAG, "pdm_capture_init → %s", esp_err_to_name(err));

    err = wav_chunk_init();
    ESP_LOGI(TAG, "wav_chunk_init → %s (sd_ready=%d)", esp_err_to_name(err), (int)wav_chunk_sd_ready());

    err = button_ctrl_init();
    ESP_LOGI(TAG, "button_ctrl_init → %s", esp_err_to_name(err));

    uart_shim_init();

    xTaskCreate(capture_task, "capture", 4096, NULL, 5, NULL);
    xTaskCreate(control_task, "control", 6144, NULL, 4, NULL);

    ESP_LOGI(TAG, "bring-up order: USB console → HELLO → (optional) record → LIST/GET/ACK");
    ESP_LOGI(TAG, "Wi-Fi upload enabled (Step 3): SD scan + SHA-verified POST + delete-after-durable-accept");
    ESP_LOGI(TAG, "Wi-Fi upload config: /sdcard/powerscribe-upload.json (ssid/password/token/baseUrl/sessionId)");
    ESP_LOGI(TAG, "still out of scope: Opus, pairing UX, bookmark dual-mode, BLE transport");

    esp_err_t wu = wifi_uploader_start();
    ESP_LOGI(TAG, "wifi_uploader_start → %s", esp_err_to_name(wu));
}
