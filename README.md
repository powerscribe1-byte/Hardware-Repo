# Hardware-Repo — PowerScribe wearable capture

ESP-IDF firmware for **Seeed XIAO ESP32S3 Sense**: PDM mic → 5-minute WAV chunks on microSD → UART HELLO/LIST/GET/ACK/NACK shim for store-and-forward ingest.

Cloud / app spine lives in [PowerScribe](https://github.com/arunbiopower/PowerScribe). **Do not put firmware there.**

## Step 2-3 status

See [`VERDICT.md`](./VERDICT.md) for in-scope vs out-of-scope. This tree is a **compile-ready skeleton** with first-pass modules; some HAL paths need on-desk board validation (documented TODOs).

## Locked defaults (Step 2)

| Item | Value |
| --- | --- |
| Board | Seeed XIAO ESP32S3 Sense |
| Mic | Onboard Sense **PDM**, 16 kHz / 16-bit mono |
| Storage | microSD FAT32, rolling **5-minute** WAV, crash-safe `.tmp` → `.wav` |
| Button | **GPIO1** start/pause only (no bookmark dual-mode) |
| Transport | USB/UART JSON lines: HELLO / LIST / GET / ACK / NACK |
| Checksum | SHA-256 of file bytes in LIST meta; ACK only deletes after host durable accept |
| Secrets | No `DEVICE_TOKENS` in this repo |

## Layout

```text
firmware/                 ESP-IDF project (idf.py)
  CMakeLists.txt
  sdkconfig.defaults      Sense + USB console + FAT + SPIRAM notes
  main/
    app_main.c            Orchestration: button + capture task + UART poll
    pdm_capture.c         PDM RX (soft-fail stub if init fails)
    wav_chunk.c           SD mount, 5-min WAV writer, .tmp→.wav, LIST/ACK
    button_ctrl.c         GPIO1 debounce toggle
    uart_shim.c           JSON-line HELLO/LIST/GET/ACK/NACK
    sha256_file.c         mbedTLS SHA-256 hex
    include/              Public headers + board_pins.h + protocol.h
VERDICT.md                Step 2 scope / non-goals
docs/UART_PROTOCOL.md     Framing details
```

## Pin notes (Sense)

| Function | GPIO | Notes |
| --- | --- | --- |
| PDM CLK | 42 | Onboard mic |
| PDM DATA | 41 | Onboard mic |
| SD CS | 21 | Conflicts with USER_LED on some pinouts — SD wins for Step 2 |
| SD SCK / MISO / MOSI | 7 / 8 / 9 | Sense expansion; keep **J3** SD pads enabled |
| Start/pause | **1** (XIAO D0) | Active-low, internal pull-up; wire button to GND |
| USB console | native USB | Message shim uses USB Serial/JTAG console |

## Prerequisites

- [ESP-IDF v5.x](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/get-started/) with `esp32s3` target
- FAT32 microSD ≤ 32 GB (Sense)
- USB data cable to the XIAO

## Build / flash / monitor

```bash
cd firmware
. $HOME/esp/esp-idf/export.sh   # or your IDF install
idf.py set-target esp32s3
idf.py build
idf.py -p /dev/ttyACM0 flash monitor   # port may be ttyUSB0 / cu.usbmodem*
```

Useful:

```bash
idf.py menuconfig          # confirm flash/PSRAM if build warns
idf.py fullclean build
```

`sdkconfig.defaults` assumes 8MB flash + OPI PSRAM. Adjust in menuconfig if your Sense revision differs (**TODO(board)**).

## Bring-up order (USB/UART first)

1. Flash + `idf.py monitor` — confirm boot log (`board=XIAO-ESP32S3-SENSE-01`).
2. Send a JSON line (press Enter):

   ```json
   {"type":"HELLO"}
   ```

   Expect: `{"ok":true,"board":"XIAO-ESP32S3-SENSE-01"}`.

3. Optional: press GPIO1 to start/pause recording (needs SD + working PDM for real audio; silence stub if PDM init soft-failed).
4. `{"type":"LIST"}` → pending closed `.wav` meta `{name,size,sha256}`.
5. `{"type":"GET","name":"seg-0001.wav","offset":0,"length":1024}` → meta + base64 `data` + `eof`.
6. After **host** uploads with `X-Content-SHA256` and gets durable 201/200:  
   `{"type":"ACK","name":"seg-0001.wav","sha256":"<hex>"}` — device deletes only then.  
   On failure: `{"type":"NACK","name":"...","reason":"checksum_mismatch"}` — file stays listed.

7. **(Step 3)** If `/sdcard/powerscribe-upload.json` exists and Wi-Fi connects:  
   firmware auto-uploads finalized `*.wav` chunks to PowerScribe with strict SHA-256 ACK verification, then deletes after durable accept.

## Stub vs implemented

| Module | Status |
| --- | --- |
| ESP-IDF CMake / sdkconfig.defaults | Implemented |
| UART HELLO/LIST/GET/ACK/NACK JSON lines | Implemented (GET uses base64; TODO binary framing) |
| SHA-256 LIST meta + ACK verify | Implemented |
| GPIO1 start/pause debounce | Implemented |
| WAV header + 5-min rotate + `.tmp`→`.wav` | Implemented (needs SD) |
| SD SPI mount (GPIO 21/7/8/9) | First-pass; soft-fails without card |
| PDM I2S RX @ 16 kHz | First-pass; soft-fails / silence stub if driver init fails — **TODO(board)** verify Sense slot config |
| Crash recovery of orphan `.tmp` | TODO |
| Wi-Fi HTTP upload (chunk POST + strict ACK + delete-after-accept) | Implemented (config-driven; no secrets committed) |
| Opus, pairing, bookmark | Out of scope |

## Protocol reference

Device framing: [`docs/UART_PROTOCOL.md`](./docs/UART_PROTOCOL.md).  
Semantics mirror PowerScribe H3/H2 (transport-agnostic objects → UART JSON lines here).

## Secrets

Never commit device tokens, bearer secrets, or `.env` files. Production `DEVICE_TOKENS` stay out-of-band on the cloud side.
