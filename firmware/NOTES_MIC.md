# Mic notes (Day-1)

## Target

- Interface: **I2S** MEMS microphone
- Capture: **16 kHz mono**, 16-bit PCM for first bring-up
- Container: WAV fallback acceptable; Opus is a later HW1 milestone (H2 §2.4)

## Part selection (TBD on bench)

Record the exact mic SKU, breakout, and measured SNR here once the part is in hand.
Do **not** claim codec quality beyond measured notes.

| Field | Value |
| --- | --- |
| Part / breakout | _TBD_ |
| Supply | 3V3 (confirm datasheet) |
| L/R select wiring | _TBD_ |
| Observed noise floor | _TBD_ |

## Bring-up tips

- Confirm BCLK / WS / SD against `docs/PINMAP.md` before enabling DMA
- Start with short (≤5 s) silence captures to validate LIST size/sha
- Keep first segments tiny so UART GET loops stay fast during host debug
