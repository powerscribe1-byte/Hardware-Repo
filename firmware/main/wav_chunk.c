#include "wav_chunk.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "board_pins.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "driver/spi_common.h"
#include "driver/sdspi_host.h"
#include "sdmmc_cmd.h"
#include "sha256_file.h"

static const char *TAG = "wav";

#define MOUNT_POINT "/sdcard"
#define MAX_PENDING 32

typedef struct {
    FILE *fp;
    char tmp_path[96];
    char final_name[64];
    uint32_t data_bytes;
    uint32_t target_data_bytes;
    bool open;
} active_chunk_t;

static sdmmc_card_t *s_card = NULL;
static bool s_sd_ready = false;
static active_chunk_t s_active;
static wav_file_meta_t s_pending[MAX_PENDING];
static size_t s_pending_count = 0;
static uint32_t s_seg_seq = 1;

static uint32_t chunk_target_bytes(void)
{
    /* 16-bit mono PCM */
    return (uint32_t)BOARD_AUDIO_SAMPLE_RATE_HZ * 2u * (uint32_t)BOARD_CHUNK_SECONDS;
}

static void write_u32_le(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF);
    p[3] = (uint8_t)((v >> 24) & 0xFF);
}

static void write_u16_le(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
}

static esp_err_t write_wav_header(FILE *fp, uint32_t data_bytes)
{
    uint8_t h[44];
    memset(h, 0, sizeof(h));
    memcpy(h + 0, "RIFF", 4);
    write_u32_le(h + 4, 36 + data_bytes);
    memcpy(h + 8, "WAVE", 4);
    memcpy(h + 12, "fmt ", 4);
    write_u32_le(h + 16, 16);
    write_u16_le(h + 20, 1); /* PCM */
    write_u16_le(h + 22, BOARD_AUDIO_CHANNELS);
    write_u32_le(h + 24, BOARD_AUDIO_SAMPLE_RATE_HZ);
    write_u32_le(h + 28, BOARD_AUDIO_SAMPLE_RATE_HZ * BOARD_AUDIO_CHANNELS * (BOARD_AUDIO_BITS / 8));
    write_u16_le(h + 32, BOARD_AUDIO_CHANNELS * (BOARD_AUDIO_BITS / 8));
    write_u16_le(h + 34, BOARD_AUDIO_BITS);
    memcpy(h + 36, "data", 4);
    write_u32_le(h + 40, data_bytes);
    if (fwrite(h, 1, sizeof(h), fp) != sizeof(h)) {
        return ESP_FAIL;
    }
    return ESP_OK;
}

static esp_err_t patch_wav_sizes(FILE *fp, uint32_t data_bytes)
{
    uint8_t riff_size[4];
    uint8_t data_size[4];
    write_u32_le(riff_size, 36 + data_bytes);
    write_u32_le(data_size, data_bytes);
    if (fseek(fp, 4, SEEK_SET) != 0) {
        return ESP_FAIL;
    }
    if (fwrite(riff_size, 1, 4, fp) != 4) {
        return ESP_FAIL;
    }
    if (fseek(fp, 40, SEEK_SET) != 0) {
        return ESP_FAIL;
    }
    if (fwrite(data_size, 1, 4, fp) != 4) {
        return ESP_FAIL;
    }
    fflush(fp);
    fsync(fileno(fp));
    return ESP_OK;
}

static esp_err_t add_pending(const char *name, const char *path)
{
    if (s_pending_count >= MAX_PENDING) {
        ESP_LOGE(TAG, "pending list full");
        return ESP_ERR_NO_MEM;
    }
    wav_file_meta_t *m = &s_pending[s_pending_count];
    memset(m, 0, sizeof(*m));
    strncpy(m->name, name, sizeof(m->name) - 1);
    strncpy(m->path, path, sizeof(m->path) - 1);

    struct stat st;
    if (stat(path, &st) == 0) {
        m->size = (size_t)st.st_size;
    }
    esp_err_t err = sha256_file_hex(path, m->sha256_hex);
    if (err != ESP_OK) {
        return err;
    }
    m->pending = true;
    s_pending_count++;
    ESP_LOGI(TAG, "pending %s size=%u sha=%s", m->name, (unsigned)m->size, m->sha256_hex);
    return ESP_OK;
}

static wav_file_meta_t *find_pending(const char *name)
{
    for (size_t i = 0; i < s_pending_count; ++i) {
        if (strcmp(s_pending[i].name, name) == 0) {
            return &s_pending[i];
        }
    }
    return NULL;
}

static void remove_pending_at(size_t idx)
{
    if (idx >= s_pending_count) {
        return;
    }
    for (size_t i = idx + 1; i < s_pending_count; ++i) {
        s_pending[i - 1] = s_pending[i];
    }
    s_pending_count--;
}

esp_err_t wav_chunk_init(void)
{
    memset(&s_active, 0, sizeof(s_active));
    s_pending_count = 0;
    s_sd_ready = false;

    esp_vfs_fat_sdmmc_mount_config_t mount_config = {
        .format_if_mount_failed = false,
        .max_files = 4,
        .allocation_unit_size = 16 * 1024,
    };

    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    spi_bus_config_t bus_cfg = {
        .mosi_io_num = BOARD_SD_MOSI_GPIO,
        .miso_io_num = BOARD_SD_MISO_GPIO,
        .sclk_io_num = BOARD_SD_SCK_GPIO,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 4000,
    };

    esp_err_t err = spi_bus_initialize(host.slot, &bus_cfg, SDSPI_DEFAULT_DMA);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "SPI bus init failed (%s) — SD stubbed; UART shim still usable",
                 esp_err_to_name(err));
        return err;
    }

    sdspi_device_config_t slot_config = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot_config.gpio_cs = BOARD_SD_CS_GPIO;
    slot_config.host_id = host.slot;

    err = esp_vfs_fat_sdspi_mount(MOUNT_POINT, &host, &slot_config, &mount_config, &s_card);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "SD mount failed (%s) — insert FAT32 card / check J3; continuing without SD",
                 esp_err_to_name(err));
        return err;
    }

    s_sd_ready = true;
    ESP_LOGI(TAG, "SD mounted at %s", MOUNT_POINT);
    /* TODO(board): scan leftover *.tmp after crash and decide recover vs discard */
    return ESP_OK;
}

bool wav_chunk_sd_ready(void)
{
    return s_sd_ready;
}

static esp_err_t open_new_chunk(void)
{
    if (!s_sd_ready) {
        return ESP_ERR_INVALID_STATE;
    }
    if (s_active.open) {
        return ESP_OK;
    }

    /* Crash-safe: write seg-NNNN.tmp, rename to seg-NNNN.wav on close */
    snprintf(s_active.final_name, sizeof(s_active.final_name), "seg-%04lu.wav",
             (unsigned long)s_seg_seq);
    snprintf(s_active.tmp_path, sizeof(s_active.tmp_path), "%s/seg-%04lu.tmp",
             MOUNT_POINT, (unsigned long)s_seg_seq);
    s_seg_seq++;

    s_active.fp = fopen(s_active.tmp_path, "wb+");
    if (!s_active.fp) {
        ESP_LOGE(TAG, "failed to open %s", s_active.tmp_path);
        return ESP_FAIL;
    }

    s_active.data_bytes = 0;
    s_active.target_data_bytes = chunk_target_bytes();
    if (write_wav_header(s_active.fp, 0) != ESP_OK) {
        fclose(s_active.fp);
        s_active.fp = NULL;
        return ESP_FAIL;
    }
    s_active.open = true;
    ESP_LOGI(TAG, "opened chunk %s (target %u PCM bytes / 5 min)",
             s_active.tmp_path, (unsigned)s_active.target_data_bytes);
    return ESP_OK;
}

static esp_err_t close_active_chunk(void)
{
    if (!s_active.open || !s_active.fp) {
        return ESP_OK;
    }

    if (patch_wav_sizes(s_active.fp, s_active.data_bytes) != ESP_OK) {
        ESP_LOGE(TAG, "header patch failed");
    }
    fclose(s_active.fp);
    s_active.fp = NULL;
    s_active.open = false;

    char final_path[96];
    snprintf(final_path, sizeof(final_path), "%s/%s", MOUNT_POINT, s_active.final_name);

    if (rename(s_active.tmp_path, final_path) != 0) {
        ESP_LOGE(TAG, "rename %s -> %s failed", s_active.tmp_path, final_path);
        return ESP_FAIL;
    }
    ESP_LOGI(TAG, "finalized %s (%u data bytes)", final_path, (unsigned)s_active.data_bytes);

    return add_pending(s_active.final_name, final_path);
}

esp_err_t wav_chunk_start_recording(void)
{
    return open_new_chunk();
}

esp_err_t wav_chunk_pause_flush(void)
{
    return close_active_chunk();
}

esp_err_t wav_chunk_stop(void)
{
    return close_active_chunk();
}

esp_err_t wav_chunk_write_pcm(const int16_t *samples, size_t count)
{
    if (!samples || count == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_active.open || !s_active.fp) {
        return ESP_ERR_INVALID_STATE;
    }

    size_t bytes = count * sizeof(int16_t);
    if (fwrite(samples, 1, bytes, s_active.fp) != bytes) {
        ESP_LOGE(TAG, "PCM write failed");
        return ESP_FAIL;
    }
    s_active.data_bytes += (uint32_t)bytes;

    if (s_active.data_bytes >= s_active.target_data_bytes) {
        ESP_LOGI(TAG, "5-minute chunk full — rotating");
        esp_err_t err = close_active_chunk();
        if (err != ESP_OK) {
            return err;
        }
        return open_new_chunk();
    }
    return ESP_OK;
}

bool wav_chunk_is_recording(void)
{
    return s_active.open;
}

size_t wav_chunk_list_pending(wav_file_meta_t *out, size_t max_out)
{
    size_t n = s_pending_count < max_out ? s_pending_count : max_out;
    if (out && n > 0) {
        memcpy(out, s_pending, n * sizeof(wav_file_meta_t));
    }
    return n;
}

esp_err_t wav_chunk_get_bytes(const char *name, size_t offset, size_t length,
                              uint8_t *dst, size_t *out_len, bool *eof)
{
    if (!name || !dst || !out_len || !eof) {
        return ESP_ERR_INVALID_ARG;
    }
    wav_file_meta_t *m = find_pending(name);
    if (!m) {
        return ESP_ERR_NOT_FOUND;
    }

    FILE *f = fopen(m->path, "rb");
    if (!f) {
        return ESP_ERR_NOT_FOUND;
    }
    if (fseek(f, (long)offset, SEEK_SET) != 0) {
        fclose(f);
        return ESP_FAIL;
    }
    size_t n = fread(dst, 1, length, f);
    fclose(f);
    *out_len = n;
    *eof = (offset + n) >= m->size;
    return ESP_OK;
}

esp_err_t wav_chunk_ack(const char *name, const char *sha256_hex)
{
    wav_file_meta_t *m = find_pending(name);
    if (!m) {
        return ESP_ERR_NOT_FOUND;
    }
    if (sha256_hex && sha256_hex[0] && strcmp(m->sha256_hex, sha256_hex) != 0) {
        ESP_LOGW(TAG, "ACK sha mismatch for %s — refusing delete", name);
        return ESP_ERR_INVALID_CRC;
    }
    /* Delete only after valid ACK (cloud durable accept is host responsibility) */
    unlink(m->path);
    size_t idx = (size_t)(m - s_pending);
    remove_pending_at(idx);
    ESP_LOGI(TAG, "ACK cleared %s", name);
    return ESP_OK;
}

void wav_chunk_nack(const char *name, const char *reason)
{
    ESP_LOGW(TAG, "NACK %s reason=%s (file kept)", name ? name : "?", reason ? reason : "unspecified");
    /* intentionally no delete */
}
