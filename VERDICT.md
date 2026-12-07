# VERDICT — Step 2 + Step 3 hardware firmware

**Date:** 2026-12-07  
**Repo:** powerscribe1-byte/Hardware-Repo  
**Board:** Seeed XIAO ESP32S3 Sense

## Verdict

**Step 2 + Step 3 shipped** in `firmware/`: ESP-IDF project layout, PDM/SD/WAV/GPIO1/UART modules, plus Wi‑Fi HTTP chunk uploader (SD scan → SHA‑256 → strict ACK verification → delete after durable accept).
Suitable for local `idf.py build` once ESP-IDF v5.x + esp32s3 target are installed. **Not** bench-validated on physical hardware in this cloud agent (ask before flash/physical steps).

## In scope (this step)

- Minimal ESP-IDF CMake/`idf.py` tree for XIAO ESP32S3 Sense
- Onboard **PDM** capture path at **16 kHz / 16-bit mono** (first-pass + soft-fail)
- microSD **5-minute WAV** chunks with crash-safe **`.tmp` → `.wav`** rename
- **GPIO1** start/pause only
- UART/USB console JSON-line shim: **HELLO / LIST / GET / ACK / NACK** (H3 semantics)
- **SHA-256** of file bytes for LIST meta; ACK deletes only on sha match
- Wi-Fi HTTP uploader: scans `/sdcard/*.wav`, uploads to `POST /v1/sessions/:id/audio`, verifies strict ACK (201 new / 200 idempotent) and deletes only after durable accept
- Docs: build/flash/monitor, pins, stub vs implemented, this VERDICT

## Out of scope (explicit)

- Wi-Fi provisioning UX (Wi-Fi config UX, captive portal, pairing flows); radio stack hardening
- Opus encoding or container negotiation
- Pair / unpair / revoke UX
- Bookmark dual-mode on the button
- Putting firmware in the PowerScribe repo
- Inventing or committing `DEVICE_TOKENS`
- Modifying PowerScribe cloud code or relay-kit scripts
- Physical flash/monitor from this agent without ask
- Full G13 battery/retention disclosure numbers

## Follow-ups (board desk)

1. `idf.py set-target esp32s3 && idf.py build` on a workstation with IDF
2. Confirm flash/PSRAM sizes vs `sdkconfig.defaults`
3. Validate PDM RX slot/clk against Sense mic; replace silence stub
4. Insert FAT32 SD; confirm J3; exercise 5-min rotate + ACK delete
5. Validate the Step 3 loop on a real card:
   - create `powerscribe-upload.json`
   - ensure Wi-Fi connects
   - verify `*.wav` deletion happens only after durable accept
