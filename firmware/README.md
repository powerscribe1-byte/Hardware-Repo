# Firmware (ESP32-S3)

Day-1 status: **notes only**. No ESP-IDF / Arduino project tree and **no `.bin`
artifacts** are committed here.

## Intent

Minimal audio-first firmware that:

1. Captures 16 kHz mono I2S PCM
2. Writes WAV (Opus later) segments to a non-volatile ring
3. Speaks HELLO/LIST/GET/ACK/NACK over UART line-JSON (see `docs/MESSAGE_CONTRACT.md`)

## Build / flash policy

- Build artifacts (`*.bin`, `*.elf`, `build/`) stay local or in CI artifacts — never git
- Secrets (Wi-Fi, pair secrets) live in local `sdkconfig.local` / `.env` (gitignored)
- Prefer documenting the exact commit + IDF version in the VERDICT when a flash is demonstrated

## Next firmware slice (post Day-1)

- UART console answering HELLO + empty LIST
- Then I2S → WAV file → LIST/GET
