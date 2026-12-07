#include "sha256_file.h"

#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "mbedtls/sha256.h"

static const char *TAG = "sha256";

static void to_hex(const unsigned char digest[32], char out_hex[65])
{
    static const char *hex = "0123456789abcdef";
    for (int i = 0; i < 32; ++i) {
        out_hex[i * 2] = hex[(digest[i] >> 4) & 0xF];
        out_hex[i * 2 + 1] = hex[digest[i] & 0xF];
    }
    out_hex[64] = '\0';
}

esp_err_t sha256_bytes_hex(const uint8_t *data, size_t len, char out_hex[65])
{
    if (!data || !out_hex) {
        return ESP_ERR_INVALID_ARG;
    }
    unsigned char digest[32];
    int rc = mbedtls_sha256(data, len, digest, 0);
    if (rc != 0) {
        ESP_LOGE(TAG, "mbedtls_sha256 failed: %d", rc);
        return ESP_FAIL;
    }
    to_hex(digest, out_hex);
    return ESP_OK;
}

esp_err_t sha256_file_hex(const char *path, char out_hex[65])
{
    if (!path || !out_hex) {
        return ESP_ERR_INVALID_ARG;
    }

    FILE *f = fopen(path, "rb");
    if (!f) {
        ESP_LOGE(TAG, "open failed: %s", path);
        return ESP_ERR_NOT_FOUND;
    }

    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    mbedtls_sha256_starts(&ctx, 0);

    uint8_t buf[1024];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
        mbedtls_sha256_update(&ctx, buf, n);
    }
    fclose(f);

    unsigned char digest[32];
    mbedtls_sha256_finish(&ctx, digest);
    mbedtls_sha256_free(&ctx);

    to_hex(digest, out_hex);
    return ESP_OK;
}
