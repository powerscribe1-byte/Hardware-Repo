# HW1 Day-1 checklist

Goal: land the **no-board** scaffold so physical bring-up can start the moment an
ESP32-S3 + I2S mic is on the desk.

## Done on Day-1

- [x] Repo entry README pointing at PowerScribe contract
- [x] Message contract mirror (`MESSAGE_CONTRACT.md`)
- [x] Pin map template (`PINMAP.md`) — fill measured pins when board lands
- [x] Bench plan outline (`HW1_BENCH_PLAN.md`)
- [x] Firmware notes stubs (`firmware/README.md`, `NOTES_MIC.md`)
- [x] Host UART line-JSON framing + smoke (`host/` — `npm test` 5/5)
- [x] Day-1 VERDICT (`.handoff/PS_HW1_DAY1_VERDICT.md`)
- [x] `.gitignore` blocks secrets, `node_modules`, `*.bin`

## Still open (needs hardware)

- [ ] Confirm ESP32-S3 module + I2S mic part on the bench
- [ ] Fill `PINMAP.md` with actual wiring
- [ ] UART loopback against real firmware HELLO/LIST
- [ ] Record ≥30s silence WAV on card; pull via host framing
- [ ] Feed pulled file through PowerScribe `smoke:esp-sim` path (serial stub swap)

## Explicit non-goals for Day-1

- No production BLE/Wi-Fi stack
- No Opus encode requirement (WAV fallback OK for first bring-up)
- No enclosure / battery certification
- No `.bin` blobs committed to git
