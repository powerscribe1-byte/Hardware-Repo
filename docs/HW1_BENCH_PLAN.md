# HW1 bench plan (audio-first)

Aligned with PowerScribe `docs/POWERSCRIBE_PS_HW1_BENCH_SCOPE.md`.

## Purpose

Prove a real ESP32-S3 card can produce files that satisfy the PS_H2 / PS_H3
HELLO/LIST/GET/ACK/NACK path end-to-end. Day-1 lands the **scaffold + host framing**
so later days only add firmware against a fixed contract.

## Phases

### Day-1 — scaffold (this branch)

- Contract mirror, pin template, firmware notes
- Host line-JSON UART framing + no-board smoke (`host/npm test`)
- VERDICT recording Day-1 floor

### Day-2 — UART HELLO/LIST on iron

- Flash minimal firmware (kept local; no `.bin` in git)
- Host talks real UART; HELLO board id + empty LIST

### Day-3 — capture + GET

- I2S 16 kHz mono silence/ambient → WAV segment on NV
- Host GET loop reassembles; sha matches LIST meta

### Day-4 — ACK/NACK against PowerScribe

- Serial stub adapter swaps into the `smoke:esp-sim` flow
- Wrong checksum → NACK, file stays; durable accept → ACK, LIST clears

### Bench exit (from product scope)

1. ~10 min continuous audio across ≥1 pause + one brownout; no un-ACKed loss
2. Checksum → durable `X-Ingest-Source: card` → ACK; NACK never false-ACKs
3. G13 readouts (remaining duration / battery / full-stop) in HELLO/LIST meta
4. Results in this repo's VERDICT; PowerScribe gets a pointer only

## Out of scope

Vision/camera, enclosure, battery-life cert, production radio, competitor parity.
