#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * 5-minute WAV chunk writer on microSD with crash-safe .tmp → .wav rename.
 *
 * Lifecycle:
 * 1. Open /sdcard/seg-NNNN.tmp, write WAV header (sizes patched on close)
 * 2. Append PCM frames while recording
 * 3. On chunk close (time limit, pause flush, or stop): finalize sizes, fsync, rename to .wav
 * 4. Incomplete .tmp files after reboot are left for recovery / discard (documented TODO)
 */

typedef struct {
    char name[64];     /* final .wav basename once closed; .tmp while open */
    char path[96];
    size_t size;       /* bytes on disk (finalized WAV size once closed) */
    char sha256_hex[65];
    bool pending;      /* true while in LIST (closed, not yet ACKed) */
} wav_file_meta_t;

esp_err_t wav_chunk_init(void);
bool wav_chunk_sd_ready(void);

esp_err_t wav_chunk_start_recording(void);
esp_err_t wav_chunk_pause_flush(void);   /* close current chunk as .wav; keep session paused */
esp_err_t wav_chunk_stop(void);

esp_err_t wav_chunk_write_pcm(const int16_t *samples, size_t count);
bool wav_chunk_is_recording(void);

/** Pending closed .wav files for LIST (not ACKed). Returns count written to out[]. */
size_t wav_chunk_list_pending(wav_file_meta_t *out, size_t max_out);

/** Open pending file by name for GET. */
esp_err_t wav_chunk_get_bytes(const char *name, size_t offset, size_t length,
                              uint8_t *dst, size_t *out_len, bool *eof);

/** ACK: verify sha256 and remove file from SD + pending list. */
esp_err_t wav_chunk_ack(const char *name, const char *sha256_hex);

/** NACK: keep file; optionally log reason. */
void wav_chunk_nack(const char *name, const char *reason);

#ifdef __cplusplus
}
#endif
