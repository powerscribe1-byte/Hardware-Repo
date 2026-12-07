#include "wifi_uploader.h"

#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "cJSON.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"

#include "sha256_file.h"
#include "wav_chunk.h"

static const char *TAG = "wifi_uploader";

#define SD_MOUNT_POINT "/sdcard"
#define CONFIG_PATH SD_MOUNT_POINT "/powerscribe-upload.json"
#define UPLOAD_INBOUND_MEDIA_TYPE "audio/wav"
#define UPLOAD_INGEST_SOURCE "card"

/* PowerScribe endpoint (per contract). */
#define POWER_SCRIBE_AUDIO_PATH "/v1/sessions/%s/audio"

#define MAX_WAV_FILES_SCAN  16
#define HTTP_RESP_BUF_SZ    4096
#define WIFI_CONNECT_TIMEOUT_MS  20000

/* Keep in sync with wav_chunk: seg-XXXX.wav filenames. */
#define SEG_NAME_MAX 64

typedef struct {
    char wifi_ssid[33];
    char wifi_password[65];
    char device_token[192];
    char base_url[256];
    char session_id[128];
    int poll_ms;
    int max_files;
} wifi_upload_config_t;

static EventGroupHandle_t s_wifi_event_group;
#define WIFI_CONNECTED_BIT BIT0

static bool s_wifi_inited = false;
static char s_wifi_ssid_cached[33];

static void wifi_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    (void)arg;
    (void)event_data;
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
        return;
    }
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        /* Auto-reconnect loop. */
        xEventGroupClearBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
        esp_wifi_connect();
        return;
    }
    if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
        return;
    }
}

static void str_trim(char *s)
{
    if (!s) return;
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == '\t')) {
        s[n - 1] = '\0';
        n--;
    }
}

static bool ends_with(const char *s, const char *suffix)
{
    if (!s || !suffix) return false;
    size_t sl = strlen(s);
    size_t tl = strlen(suffix);
    return sl >= tl && strcmp(s + (sl - tl), suffix) == 0;
}

static esp_err_t load_upload_config(wifi_upload_config_t *out)
{
    if (!out) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));

    out->poll_ms = 30000;
    out->max_files = MAX_WAV_FILES_SCAN;

    FILE *f = fopen(CONFIG_PATH, "rb");
    if (!f) {
        ESP_LOGW(TAG, "config missing: %s (errno=%d)", CONFIG_PATH, errno);
        return ESP_ERR_NOT_FOUND;
    }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 16384) {
        fclose(f);
        return ESP_FAIL;
    }

    char *buf = calloc(1, (size_t)sz + 1);
    if (!buf) {
        fclose(f);
        return ESP_ERR_NO_MEM;
    }
    size_t n = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    buf[n] = '\0';

    cJSON *root = cJSON_Parse(buf);
    free(buf);
    if (!root) {
        ESP_LOGE(TAG, "config JSON parse failed");
        return ESP_FAIL;
    }

    cJSON *wifi = cJSON_GetObjectItemCaseSensitive(root, "wifi");
    cJSON *ps = cJSON_GetObjectItemCaseSensitive(root, "powerscribe");
    cJSON *up = cJSON_GetObjectItemCaseSensitive(root, "upload");
    if (!cJSON_IsObject(wifi) || !cJSON_IsObject(ps)) {
        cJSON_Delete(root);
        return ESP_FAIL;
    }

    cJSON *ssid = cJSON_GetObjectItemCaseSensitive(wifi, "ssid");
    cJSON *pwd = cJSON_GetObjectItemCaseSensitive(wifi, "password");
    cJSON *baseUrl = cJSON_GetObjectItemCaseSensitive(ps, "baseUrl");
    cJSON *token = cJSON_GetObjectItemCaseSensitive(ps, "deviceToken");
    cJSON *sessionId = cJSON_GetObjectItemCaseSensitive(ps, "sessionId");

    if (!cJSON_IsString(ssid) || !ssid->valuestring || strlen(ssid->valuestring) == 0) goto bad;
    if (!cJSON_IsString(pwd) || !pwd->valuestring) goto bad;
    if (!cJSON_IsString(baseUrl) || !baseUrl->valuestring || strlen(baseUrl->valuestring) == 0) goto bad;
    if (!cJSON_IsString(token) || !token->valuestring) goto bad;
    if (!cJSON_IsString(sessionId) || !sessionId->valuestring || strlen(sessionId->valuestring) == 0) goto bad;

    snprintf(out->wifi_ssid, sizeof(out->wifi_ssid), "%s", ssid->valuestring);
    snprintf(out->wifi_password, sizeof(out->wifi_password), "%s", pwd->valuestring);
    snprintf(out->base_url, sizeof(out->base_url), "%s", baseUrl->valuestring);
    snprintf(out->device_token, sizeof(out->device_token), "%s", token->valuestring);
    snprintf(out->session_id, sizeof(out->session_id), "%s", sessionId->valuestring);
    str_trim(out->base_url);
    str_trim(out->device_token);
    str_trim(out->session_id);

    if (cJSON_IsObject(up)) {
        cJSON *pollMs = cJSON_GetObjectItemCaseSensitive(up, "pollMs");
        cJSON *maxFiles = cJSON_GetObjectItemCaseSensitive(up, "maxFiles");
        if (cJSON_IsNumber(pollMs) && pollMs->valuedouble > 1000) out->poll_ms = (int)pollMs->valuedouble;
        if (cJSON_IsNumber(maxFiles) && maxFiles->valuedouble > 0 && maxFiles->valuedouble <= MAX_WAV_FILES_SCAN) {
            out->max_files = (int)maxFiles->valuedouble;
        }
    }

    cJSON_Delete(root);
    return ESP_OK;

bad:
    cJSON_Delete(root);
    ESP_LOGE(TAG, "config missing required keys (wifi/powerscribe)");
    return ESP_FAIL;
}

static void wifi_start_sta(const wifi_upload_config_t *cfg)
{
    if (!cfg) return;

    if (!s_wifi_inited) {
        s_wifi_event_group = xEventGroupCreate();

        esp_netif_init();
        esp_event_loop_create_default();
        esp_netif_create_default_wifi_sta();

        wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
        ESP_ERROR_CHECK(esp_wifi_init(&init_cfg));

        esp_event_handler_instance_t inst_any_id;
        esp_event_handler_instance_t inst_got_ip;

        ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL, &inst_any_id));
        ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL, &inst_got_ip));

        s_wifi_inited = true;
    }

    wifi_config_t wifi_cfg;
    memset(&wifi_cfg, 0, sizeof(wifi_cfg));
    snprintf((char *)wifi_cfg.sta.ssid, sizeof(wifi_cfg.sta.ssid), "%s", cfg->wifi_ssid);
    snprintf((char *)wifi_cfg.sta.password, sizeof(wifi_cfg.sta.password), "%s", cfg->wifi_password);

    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_set_config(WIFI_IF_STA, &wifi_cfg);

    /* Start is idempotent in practice, but do the connect explicitly. */
    esp_wifi_start();
    xEventGroupClearBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    esp_wifi_connect();

    snprintf(s_wifi_ssid_cached, sizeof(s_wifi_ssid_cached), "%s", cfg->wifi_ssid);
}

static bool wifi_wait_connected(int timeout_ms)
{
    if (!s_wifi_event_group) return false;
    EventBits_t bits = xEventGroupWaitBits(
        s_wifi_event_group, WIFI_CONNECTED_BIT, pdFALSE, pdTRUE, timeout_ms / portTICK_PERIOD_MS);
    return (bits & WIFI_CONNECTED_BIT) != 0;
}

static esp_err_t http_post_wav_upload(
    const char *url,
    const char *device_token,
    const char *sha256_hex,
    const char *file_path,
    int *out_status,
    char *out_resp_json,
    size_t out_resp_json_sz)
{
    if (!url || !device_token || !sha256_hex || !file_path || !out_status || !out_resp_json) {
        return ESP_ERR_INVALID_ARG;
    }
    out_resp_json[0] = '\0';
    *out_status = 0;

    struct stat st;
    if (stat(file_path, &st) != 0) {
        return ESP_ERR_NOT_FOUND;
    }
    if (st.st_size <= 0 || st.st_size > INT32_MAX) {
        return ESP_FAIL;
    }

    FILE *f = fopen(file_path, "rb");
    if (!f) return ESP_FAIL;

    esp_http_client_config_t config = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = 30000,
        .disable_auto_redirect = true,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) {
        fclose(f);
        return ESP_FAIL;
    }

    char auth[256];
    snprintf(auth, sizeof(auth), "Bearer %s", device_token);
    esp_http_client_set_header(client, "Authorization", auth);
    esp_http_client_set_header(client, "X-Ingest-Source", UPLOAD_INGEST_SOURCE);
    esp_http_client_set_header(client, "X-Content-SHA256", sha256_hex);
    esp_http_client_set_header(client, "Content-Type", UPLOAD_INBOUND_MEDIA_TYPE);

    char content_len[32];
    snprintf(content_len, sizeof(content_len), "%ld", (long)st.st_size);
    esp_http_client_set_header(client, "Content-Length", content_len);

    esp_err_t err = esp_http_client_open(client, (int)st.st_size);
    if (err != ESP_OK) {
        esp_http_client_cleanup(client);
        fclose(f);
        return err;
    }

    char buf[1024];
    while (1) {
        size_t n = fread(buf, 1, sizeof(buf), f);
        if (n == 0) break;
        /* esp_http_client_write returns bytes written (or negative on failure). */
        int w = esp_http_client_write(client, buf, (size_t)n);
        if (w < 0) {
            err = ESP_FAIL;
            break;
        }
    }
    fclose(f);

    err = esp_http_client_fetch_headers(client);
    if (err != ESP_OK) {
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        return err;
    }

    *out_status = esp_http_client_get_status_code(client);

    size_t total = 0;
    while (total + 1 < out_resp_json_sz) {
        int r = esp_http_client_read(client, out_resp_json + total, out_resp_json_sz - total - 1);
        if (r <= 0) break;
        total += (size_t)r;
    }
    out_resp_json[total] = '\0';

    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return ESP_OK;
}

static bool verify_server_ack(
    int status,
    const char *resp_json,
    const char *expected_sha256_hex,
    const char *expected_session_id)
{
    if (!resp_json || !expected_sha256_hex) return false;

    cJSON *root = cJSON_Parse(resp_json);
    if (!root) {
        ESP_LOGW(TAG, "upload response JSON parse failed");
        return false;
    }

    cJSON *sha_j = cJSON_GetObjectItemCaseSensitive(root, "sha256");
    if (!cJSON_IsString(sha_j) || !sha_j->valuestring || strcmp(sha_j->valuestring, expected_sha256_hex) != 0) {
        cJSON_Delete(root);
        return false;
    }

    cJSON *sess_j = cJSON_GetObjectItemCaseSensitive(root, "sessionId");
    if (expected_session_id && (!cJSON_IsString(sess_j) || !sess_j->valuestring || strcmp(sess_j->valuestring, expected_session_id) != 0)) {
        cJSON_Delete(root);
        return false;
    }

    if (status == 200) {
        cJSON *idem_j = cJSON_GetObjectItemCaseSensitive(root, "idempotent");
        if (!cJSON_IsBool(idem_j) || !idem_j->valueint) {
            cJSON_Delete(root);
            return false;
        }
    }

    cJSON_Delete(root);
    return true;
}

static void maybe_delete_after_ack(const char *wav_name, const char *full_path, const char *sha256_hex)
{
    /* Prefer clearing the in-RAM LIST meta via wav_chunk_ack, if it knows this file. */
    esp_err_t ack_err = wav_chunk_ack(wav_name, sha256_hex);
    if (ack_err == ESP_OK) {
        return;
    }
    if (ack_err == ESP_ERR_NOT_FOUND) {
        /* Not pending in the current RAM list (e.g., pre-existing SD contents after reboot). */
        unlink(full_path);
        return;
    }
    /* For any other error: do not delete, so UART LIST/ACK can recover. */
    ESP_LOGW(TAG, "ACK-delete refused for %s (%s)", wav_name, esp_err_to_name(ack_err));
}

static size_t scan_wav_files(char out[][SEG_NAME_MAX], size_t max_out)
{
    DIR *d = opendir(SD_MOUNT_POINT);
    if (!d) return 0;

    size_t n = 0;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (n >= max_out) break;
        if (ent->d_name[0] == '.') continue;
        if (!ends_with(ent->d_name, ".wav")) continue;
        snprintf(out[n], SEG_NAME_MAX, "%s", ent->d_name);
        n++;
    }
    closedir(d);
    return n;
}

static void build_audio_url(char *out, size_t out_sz, const char *base_url, const char *session_id)
{
    if (!out || out_sz == 0) return;
    if (!base_url || !session_id) {
        out[0] = '\0';
        return;
    }

    /* Trim trailing slashes in base_url. */
    char base[256];
    snprintf(base, sizeof(base), "%s", base_url);
    str_trim(base);
    size_t bl = strlen(base);
    while (bl > 0 && base[bl - 1] == '/') {
        base[bl - 1] = '\0';
        bl--;
    }

    snprintf(out, out_sz, "%s" POWER_SCRIBE_AUDIO_PATH, base, session_id);
}

static void wifi_upload_task(void *arg)
{
    (void)arg;
    wifi_upload_config_t cfg;

    while (1) {
        if (!wav_chunk_sd_ready()) {
            vTaskDelay(pdMS_TO_TICKS(2000));
            continue;
        }

        esp_err_t conf_err = load_upload_config(&cfg);
        if (conf_err != ESP_OK) {
            ESP_LOGW(TAG, "upload config not ready (%s) — retrying", esp_err_to_name(conf_err));
            vTaskDelay(pdMS_TO_TICKS(cfg.poll_ms));
            continue;
        }

        if (!s_wifi_inited) {
            ESP_LOGI(TAG, "Initializing Wi-Fi STA");
            wifi_start_sta(&cfg);
        } else {
            /* If the SSID changed, force a new connect. Password/sessionId changes are handled naturally. */
            if (strncmp(s_wifi_ssid_cached, cfg.wifi_ssid, sizeof(s_wifi_ssid_cached)) != 0) {
                ESP_LOGI(TAG, "Wi-Fi SSID changed; reconnecting");
                wifi_start_sta(&cfg);
            } else {
                /* Ensure we're connected; handler auto-reconnects on disconnect. */
                esp_wifi_connect();
            }
        }

        if (!wifi_wait_connected(WIFI_CONNECT_TIMEOUT_MS)) {
            ESP_LOGW(TAG, "Wi-Fi connect timeout — will retry");
            vTaskDelay(pdMS_TO_TICKS(5000));
            continue;
        }

        ESP_LOGI(TAG, "Wi-Fi connected — scanning SD for *.wav chunks");
        char names[MAX_WAV_FILES_SCAN][SEG_NAME_MAX];
        size_t max_scan = (size_t)cfg.max_files;
        if (max_scan > MAX_WAV_FILES_SCAN) max_scan = MAX_WAV_FILES_SCAN;
        size_t n = scan_wav_files(names, max_scan);
        ESP_LOGI(TAG, "Found %u wav chunk(s) (max=%u)", (unsigned)n, (unsigned)max_scan);

        for (size_t i = 0; i < n; ++i) {
            const char *wav_name = names[i];
            char full_path[96];
            snprintf(full_path, sizeof(full_path), "%s/%s", SD_MOUNT_POINT, wav_name);

            char sha_hex[65];
            esp_err_t sha_err = sha256_file_hex(full_path, sha_hex);
            if (sha_err != ESP_OK) {
                ESP_LOGW(TAG, "sha256_file_hex failed for %s (%s)", wav_name, esp_err_to_name(sha_err));
                continue;
            }

            char url[320];
            build_audio_url(url, sizeof(url), cfg.base_url, cfg.session_id);
            if (url[0] == '\0') {
                ESP_LOGE(TAG, "base_url/session_id invalid; aborting scan pass");
                break;
            }

            char resp[HTTP_RESP_BUF_SZ];
            int http_status = 0;
            ESP_LOGI(TAG, "Uploading %s sha=%s", wav_name, sha_hex);

            esp_err_t up_err = http_post_wav_upload(
                url, cfg.device_token, sha_hex, full_path, &http_status, resp, sizeof(resp));
            if (up_err != ESP_OK) {
                ESP_LOGW(TAG, "HTTP upload failed for %s (%s)", wav_name, esp_err_to_name(up_err));
                continue;
            }

            ESP_LOGI(TAG, "HTTP %d for %s resp=%s", http_status, wav_name, resp);

            if ((http_status == 201 || http_status == 200) &&
                verify_server_ack(http_status, resp, sha_hex, cfg.session_id)) {
                ESP_LOGI(TAG, "ACK verified — deleting %s", wav_name);
                maybe_delete_after_ack(wav_name, full_path, sha_hex);
            } else {
                ESP_LOGW(TAG, "ACK verification failed for %s (http=%d) — keeping file for retry",
                         wav_name, http_status);
            }
        }

        vTaskDelay(pdMS_TO_TICKS(cfg.poll_ms));
    }
}

esp_err_t wifi_uploader_start(void)
{
    /* Lower priority than capture/UART so bring-up stays stable. */
    BaseType_t ok = xTaskCreate(wifi_upload_task, "wifi_upload", 8192, NULL, 3, NULL);
    return ok == pdPASS ? ESP_OK : ESP_FAIL;
}

