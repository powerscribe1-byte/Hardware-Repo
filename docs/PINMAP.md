# ESP32-S3 pin map (Day-1 template)

Fill measured pins when the board is on the bench. Values below are **placeholders**
for a typical I2S MEMS + UART bring-up; do not treat them as locked.

## Board

| Field | Value |
| --- | --- |
| Module | ESP32-S3 (TBD exact SKU) |
| Mic | I2S MEMS (see `firmware/NOTES_MIC.md`) |
| Bring-up transport | USB-UART |

## UART (host framing)

| Signal | GPIO (TBD) | Notes |
| --- | --- | --- |
| UART TX (card → host) | _TBD_ | 115200 8N1 default for Day-1 |
| UART RX (host → card) | _TBD_ | |
| GND | GND | Common ground with host adapter |

## I2S mic

| Signal | GPIO (TBD) | Notes |
| --- | --- | --- |
| BCLK / SCK | _TBD_ | |
| WS / LRCLK | _TBD_ | Mono → tie L/R per mic datasheet |
| SD / DIN | _TBD_ | Mic → ESP data |
| VDD / GND | 3V3 / GND | Check mic max voltage |

## Controls

| Function | GPIO (TBD) | Notes |
| --- | --- | --- |
| Start / pause button | _TBD_ | Active-low with pull-up preferred |
| Status LED | _TBD_ | recording / warning / full (H2 UX words stay on phone) |

## Power

| Rail | Notes |
| --- | --- |
| 5V USB | Bring-up only |
| 3V3 | ESP + mic |
| Battery | Deferred past Day-1 |
