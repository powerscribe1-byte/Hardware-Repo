#include "uart_shim.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "board_pins.h"
#include "cJSON.h"
#include "esp_log.h"
#include "mbedtls/base64.h"
#include "protocol.h"
#include "wav_chunk.h"

static const char *TAG = "uart_shim";

static char s_line[PROTO_MAX_LINE_LEN];
static size_t s_line_len = 0;

static void reply_json(cJSON *obj)
{
    char *printed = cJSON_PrintUnformatted(obj);
    if (printed) {
        printf("%s\n", printed);
        fflush(stdout);
        free(printed);
    }
}

static void reply_error(const char *error)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "ok", false);
    cJSON_AddStringToObject(o, "error", error ? error : "error");
    reply_json(o);
    cJSON_Delete(o);
}

static void handle_hello(void)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "ok", true);
    cJSON_AddStringToObject(o, "board", BOARD_ID_STRING);
    reply_json(o);
    cJSON_Delete(o);
}

static void handle_list(void)
{
    wav_file_meta_t files[PROTO_MAX_FILES];
    size_t n = wav_chunk_list_pending(files, PROTO_MAX_FILES);

    cJSON *o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "ok", true);
    cJSON *arr = cJSON_AddArrayToObject(o, "files");
    for (size_t i = 0; i < n; ++i) {
        cJSON *f = cJSON_CreateObject();
        cJSON_AddStringToObject(f, "name", files[i].name);
        cJSON_AddNumberToObject(f, "size", (double)files[i].size);
        cJSON_AddStringToObject(f, "sha256", files[i].sha256_hex);
        cJSON_AddItemToArray(arr, f);
    }
    reply_json(o);
    cJSON_Delete(o);
}

static void handle_get(cJSON *req)
{
    cJSON *name_j = cJSON_GetObjectItem(req, "name");
    cJSON *off_j = cJSON_GetObjectItem(req, "offset");
    cJSON *len_j = cJSON_GetObjectItem(req, "length");
    if (!cJSON_IsString(name_j)) {
        reply_error("bad_request");
        return;
    }
    const char *name = name_j->valuestring;
    size_t offset = cJSON_IsNumber(off_j) && off_j->valuedouble >= 0 ? (size_t)off_j->valuedouble : 0;
    size_t length = cJSON_IsNumber(len_j) && len_j->valuedouble > 0
                        ? (size_t)len_j->valuedouble
                        : PROTO_MAX_GET_CHUNK;
    if (length > PROTO_MAX_GET_CHUNK) {
        length = PROTO_MAX_GET_CHUNK;
    }

    uint8_t *buf = calloc(1, length);
    if (!buf) {
        reply_error("oom");
        return;
    }
    size_t out_len = 0;
    bool eof = false;
    esp_err_t err = wav_chunk_get_bytes(name, offset, length, buf, &out_len, &eof);
    if (err == ESP_ERR_NOT_FOUND) {
        free(buf);
        reply_error("unknown_file");
        return;
    }
    if (err != ESP_OK) {
        free(buf);
        reply_error("read_failed");
        return;
    }

    size_t b64_len = 0;
    mbedtls_base64_encode(NULL, 0, &b64_len, buf, out_len);
    unsigned char *b64 = calloc(1, b64_len + 1);
    if (!b64) {
        free(buf);
        reply_error("oom");
        return;
    }
    if (mbedtls_base64_encode(b64, b64_len + 1, &b64_len, buf, out_len) != 0) {
        free(buf);
        free(b64);
        reply_error("b64_failed");
        return;
    }
    free(buf);

    cJSON *o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "ok", true);
    cJSON_AddStringToObject(o, "name", name);
    cJSON_AddNumberToObject(o, "offset", (double)offset);
    cJSON_AddNumberToObject(o, "length", (double)out_len);
    cJSON_AddStringToObject(o, "data", (const char *)b64);
    cJSON_AddBoolToObject(o, "eof", eof);
    reply_json(o);
    cJSON_Delete(o);
    free(b64);
}

static void handle_ack(cJSON *req)
{
    cJSON *name_j = cJSON_GetObjectItem(req, "name");
    cJSON *sha_j = cJSON_GetObjectItem(req, "sha256");
    if (!cJSON_IsString(name_j)) {
        return;
    }
    const char *sha = cJSON_IsString(sha_j) ? sha_j->valuestring : "";
    esp_err_t err = wav_chunk_ack(name_j->valuestring, sha);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "ACK rejected for %s (%s)", name_j->valuestring, esp_err_to_name(err));
    }
    /* one-way: no reply (H3 semantics) */
}

static void handle_nack(cJSON *req)
{
    cJSON *name_j = cJSON_GetObjectItem(req, "name");
    cJSON *reason_j = cJSON_GetObjectItem(req, "reason");
    const char *name = cJSON_IsString(name_j) ? name_j->valuestring : "?";
    const char *reason = cJSON_IsString(reason_j) ? reason_j->valuestring : "unspecified";
    wav_chunk_nack(name, reason);
}

static void handle_line(const char *line)
{
    cJSON *req = cJSON_Parse(line);
    if (!req) {
        reply_error("bad_json");
        return;
    }
    cJSON *type_j = cJSON_GetObjectItem(req, "type");
    if (!cJSON_IsString(type_j)) {
        cJSON_Delete(req);
        reply_error("unknown_message");
        return;
    }
    const char *type = type_j->valuestring;
    if (strcmp(type, "HELLO") == 0) {
        handle_hello();
    } else if (strcmp(type, "LIST") == 0) {
        handle_list();
    } else if (strcmp(type, "GET") == 0) {
        handle_get(req);
    } else if (strcmp(type, "ACK") == 0) {
        handle_ack(req);
    } else if (strcmp(type, "NACK") == 0) {
        handle_nack(req);
    } else {
        reply_error("unknown_message");
    }
    cJSON_Delete(req);
}

esp_err_t uart_shim_init(void)
{
    s_line_len = 0;
    int flags = fcntl(STDIN_FILENO, F_GETFL, 0);
    if (flags >= 0) {
        fcntl(STDIN_FILENO, F_SETFL, flags | O_NONBLOCK);
    }
    ESP_LOGI(TAG, "UART JSON-line shim ready (HELLO/LIST/GET/ACK/NACK over console)");
    ESP_LOGI(TAG, "Example: {\"type\":\"HELLO\"}");
    return ESP_OK;
}

void uart_shim_poll(void)
{
    int c;
    while ((c = getchar()) != EOF) {
        if (c == '\r') {
            continue;
        }
        if (c == '\n') {
            s_line[s_line_len] = '\0';
            if (s_line_len > 0) {
                handle_line(s_line);
            }
            s_line_len = 0;
            continue;
        }
        if (s_line_len + 1 < sizeof(s_line)) {
            s_line[s_line_len++] = (char)c;
        } else {
            /* overflow — reset */
            s_line_len = 0;
            reply_error("line_too_long");
        }
    }
}
