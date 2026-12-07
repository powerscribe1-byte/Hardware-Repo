# VERDICT — Step 2 hardware skeleton

**Date:** 2026-12-07  
**Repo:** powerscribe1-byte/Hardware-Repo  
**Board:** Seeed XIAO ESP32S3 Sense

## Verdict

**Step 2 skeleton shipped** in `firmware/`: ESP-IDF project layout, PDM/SD/WAV/GPIO1/UART modules, README bring-up, and UART framing docs. Suitable for local `idf.py build` once ESP-IDF v5.x + esp32s3 target are installed. **Not** bench-validated on physical hardware in this cloud agent (ask before flash/physical steps).

## In scope (this step)

- Minimal ESP-IDF CMake/`idf.py` tree for XIAO ESP32S3 Sense
- Onboard **PDM** capture path at **16 kHz / 16-bit mono** (first-pass + soft-fail)
- microSD **5-minute WAV** chunks with crash-safe **`.tmp` → `.wav`** rename
- **GPIO1** start/pause only
- UART/USB console JSON-line shim: **HELLO / LIST / GET / ACK / NACK** (H3 semantics)
- **SHA-256** of file bytes for LIST meta; ACK deletes only on sha match
- Docs: build/flash/monitor, pins, stub vs implemented, this VERDICT

## Out of scope (explicit)

- Wi-Fi HTTP upload client / production radio stack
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
5. Later: Wi-Fi HTTP with `X-Content-SHA256` / `X-Ingest-Source: card` (not Step 2)
