#include "pdm_capture.h"

#include <string.h>

#include "board_pins.h"
#include "esp_log.h"

#if __has_include("driver/i2s_pdm.h")
#include "driver/i2s_pdm.h"
#define PDM_HAS_DRIVER 1
#else
#define PDM_HAS_DRIVER 0
#endif

static const char *TAG = "pdm";

static bool s_running = false;
#if PDM_HAS_DRIVER
static i2s_chan_handle_t s_rx = NULL;
static bool s_inited = false;
#endif

esp_err_t pdm_capture_init(void)
{
#if PDM_HAS_DRIVER
    if (s_inited) {
        return ESP_OK;
    }

    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    esp_err_t err = i2s_new_channel(&chan_cfg, NULL, &s_rx);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "i2s_new_channel failed (%s) — PDM stubbed", esp_err_to_name(err));
        s_rx = NULL;
        return err;
    }

    i2s_pdm_rx_config_t pdm_cfg = {
        .clk_cfg = I2S_PDM_RX_CLK_DEFAULT_CONFIG(BOARD_AUDIO_SAMPLE_RATE_HZ),
        .slot_cfg = I2S_PDM_RX_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .clk = BOARD_PDM_CLK_GPIO,
            .din = BOARD_PDM_DIN_GPIO,
            .invert_flags = {
                .clk_inv = false,
            },
        },
    };

    err = i2s_channel_init_pdm_rx_mode(s_rx, &pdm_cfg);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "PDM RX init failed (%s) — stubbed; TODO(board) verify Sense mic clk/din",
                 esp_err_to_name(err));
        i2s_del_channel(s_rx);
        s_rx = NULL;
        return err;
    }

    s_inited = true;
    ESP_LOGI(TAG, "PDM RX ready @ %d Hz (CLK=%d DIN=%d)",
             BOARD_AUDIO_SAMPLE_RATE_HZ, (int)BOARD_PDM_CLK_GPIO, (int)BOARD_PDM_DIN_GPIO);
    return ESP_OK;
#else
    ESP_LOGW(TAG, "driver/i2s_pdm.h missing — PDM stub only (build with ESP-IDF v5+)");
    return ESP_ERR_NOT_SUPPORTED;
#endif
}

esp_err_t pdm_capture_start(void)
{
#if PDM_HAS_DRIVER
    if (!s_rx) {
        s_running = true; /* allow session state without hardware */
        ESP_LOGW(TAG, "start: no channel (stub running)");
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t err = i2s_channel_enable(s_rx);
    if (err == ESP_OK || err == ESP_ERR_INVALID_STATE) {
        s_running = true;
        return ESP_OK;
    }
    return err;
#else
    s_running = true;
    return ESP_OK;
#endif
}

esp_err_t pdm_capture_stop(void)
{
    s_running = false;
#if PDM_HAS_DRIVER
    if (s_rx) {
        i2s_channel_disable(s_rx);
    }
#endif
    return ESP_OK;
}

bool pdm_capture_is_running(void)
{
    return s_running;
}

size_t pdm_capture_read(int16_t *dst, size_t max_samples, uint32_t timeout_ms)
{
    if (!dst || max_samples == 0 || !s_running) {
        return 0;
    }
#if PDM_HAS_DRIVER
    if (!s_rx) {
        /* Stub: silence so WAV writer / timing can still be exercised off-hardware */
        memset(dst, 0, max_samples * sizeof(int16_t));
        return max_samples;
    }
    size_t bytes_read = 0;
    esp_err_t err = i2s_channel_read(s_rx, dst, max_samples * sizeof(int16_t), &bytes_read, timeout_ms);
    if (err != ESP_OK) {
        return 0;
    }
    return bytes_read / sizeof(int16_t);
#else
    (void)timeout_ms;
    memset(dst, 0, max_samples * sizeof(int16_t));
    return max_samples;
#endif
}
