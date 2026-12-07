# PowerScribe Hardware-Repo (ESP32-S3)

Audio-first **ESP32-S3** bench fixture for PowerScribe card ingest.

Product contract lives in [`arunbiopower/PowerScribe`](https://github.com/arunbiopower/PowerScribe) — see:

- `docs/POWERSCRIBE_PS_HW1_BENCH_SCOPE.md`
- `docs/POWERSCRIBE_PS_H3_ESP_SIM_CONNECT.md` (HELLO/LIST/GET/ACK/NACK floor)
- `docs/POWERSCRIBE_PS_H2_CARD_ADAPTER_SPEC.md` (G11/G13 delta)

This repo is the **only** home for firmware / pin maps / host UART stubs. PowerScribe stays free of `.bin` / ESP-IDF / Arduino content.

## Day-1 status

| Item | State |
| --- | --- |
| Message contract mirror | landed (`docs/MESSAGE_CONTRACT.md`) |
| Pin map template | landed (`docs/PINMAP.md`) |
| Host line-JSON framing + no-board smoke | landed (`host/` — `npm test`) |
| Day-1 VERDICT | landed (`.handoff/PS_HW1_DAY1_VERDICT.md`) |
| Physical I2S mic bring-up | **blocked on local board** |
| Firmware binary | **out of scope for Day-1** (no `.bin` committed) |

Builder: `powerscribe1-byte` · Branch: `cursor/hw1-day1-bench-scaffold`

## Layout

```
docs/       Day-1 checklist, contract mirror, pin map, bench plan
firmware/   Bring-up notes only (no blobs)
host/       UART line-JSON framing + smoke (no board required)
.handoff/   Day-1 VERDICT
```

## Quick start (host framing, no hardware)

```bash
cd host
npm install
npm test
```

## Hard rules

- No real secrets / tokens in this tree
- No large firmware `.bin` blobs
- Do not push product-server changes here — those belong in PowerScribe
