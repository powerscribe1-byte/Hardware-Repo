# Wi-Fi HTTP upload (Step 3)

This firmware module auto-uploads finalized microSD `*.wav` chunks to the PowerScribe “spine” with **strict SHA-256 verification** and **delete only after durable accept**.

## Upload endpoint

- **HTTP method:** `POST`
- **Path:** `POST /v1/sessions/:id/audio`
- **Auth:** `Authorization: Bearer <device-token>`
- **Provenance:** `X-Ingest-Source: card`
- **Checksum:** `X-Content-SHA256: <sha256-hex-of-wav-bytes>`
- **Body:** **raw** audio bytes (no multipart).  
  **Content-Type:** `audio/wav`

## Required PowerScribe response fields (ACK verification)

PowerScribe returns the uploaded segment as a JSON object:

- Always present (both 201 + 200):  
  `segmentId`, `sessionId`, `sha256`, `bytes`, `contentType`, `createdAt`, `ingestSource`
- On **HTTP 200** (idempotent retry):  
  `idempotent: true`

Firmware deletes a local chunk only when:

- **HTTP 201:** response `sha256` matches the computed file SHA-256.
- **HTTP 200:** response `idempotent` is `true` **and** `sha256` matches the computed file SHA-256.

On any mismatch or HTTP/network error, the firmware **keeps the file** for retry.

## SD chunk selection

The uploader scans `/sdcard/` for finalized chunks:

- upload candidates: `*.wav` (files created by renaming `.tmp → .wav` on chunk close)
- not uploaded: `.tmp` while recording

## Config: `/sdcard/powerscribe-upload.json`

Create this JSON file on the FAT32 microSD card (no secrets in repo).

```json
{
  "wifi": {
    "ssid": "YOUR_SSID",
    "password": "YOUR_WIFI_PASSWORD"
  },
  "powerscribe": {
    "baseUrl": "https://powerscribe-production.up.railway.app",
    "deviceToken": "YOUR_DEVICE_BEARER_TOKEN",
    "sessionId": "CURRENT_SESSION_ID"
  },
  "upload": {
    "pollMs": 30000,
    "maxFiles": 16
  }
}
```

Required keys:

- `wifi.ssid`, `wifi.password`
- `powerscribe.baseUrl`, `powerscribe.deviceToken`, `powerscribe.sessionId`

Optional keys:

- `upload.pollMs` (default `30000`)
- `upload.maxFiles` (default `16`)

## Flow (per file)

1. Compute SHA-256 of the WAV bytes on SD.
2. POST raw bytes with required headers (`Authorization`, `X-Ingest-Source`, `X-Content-SHA256`).
3. Parse response JSON and verify the strict ACK conditions above.
4. On success, delete the chunk:
   - If the file is still present in the in-RAM UART “pending LIST”, call `wav_chunk_ack()` to clear it.
   - Otherwise, delete the `.wav` directly.

## Notes / TODOs

- TLS / HTTPS: this module uses `esp_http_client` and will upload over `http://` or `https://` depending on `baseUrl`.
- No physical flash / bench testing is performed in this cloud agent run.

