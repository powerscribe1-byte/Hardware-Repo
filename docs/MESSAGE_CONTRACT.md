# Message contract (HW1 Day-1 mirror)

Transport-agnostic HELLO/LIST/GET/ACK/NACK contract mirrored from PowerScribe
`docs/POWERSCRIBE_PS_H3_ESP_SIM_CONNECT.md` (sim floor) and
`docs/POWERSCRIBE_PS_H2_CARD_ADAPTER_SPEC.md` §2.2.

Day-1 bring-up transport: **UART / USB-serial**, one JSON object per line
(LF-terminated). BLE comes later; the object shapes stay identical.

## Framing

- Encoding: UTF-8 JSON, one message per line, terminated by `\n`
- Binary GET payloads: `data` is **base64** of the raw bytes (UART-safe)
- Unknown `type` → `{ "ok": false, "error": "unknown_message" }`

## Messages

| Message | Direction | Request | Reply | Semantics |
| --- | --- | --- | --- | --- |
| `HELLO` | host → card | `{ "type":"HELLO" }` | `{ "ok":true, "board":"<id>" }` | Board id string only — identity, **not** auth |
| `LIST` | host → card | `{ "type":"LIST" }` | `{ "ok":true, "files":[{name,size,sha256}] }` | Meta only; never bytes |
| `GET` | host → card | `{ "type":"GET", "name", "offset", "length" }` | `{ "ok":true, "name", "offset", "length", "data"(b64), "eof" }` | Offset/length clamped; `eof` on tail; miss → `unknown_file` |
| `ACK` | host → card | `{ "type":"ACK", "name", "sha256" }` | *(none / empty line ok)* | **Only after durable cloud accept**; clears file from LIST |
| `NACK` | host → card | `{ "type":"NACK", "name", "reason" }` | *(none)* | File stays in LIST; never a false ACK |

## Checksum / ACK order (non-negotiable)

1. Host reassembles GET bytes and hashes SHA-256
2. Upload with `X-Content-SHA256` + `X-Ingest-Source: card` through PowerScribe
3. On durable accept (201 / idempotent 200) → send `ACK`
4. On checksum / auth / short-read failure → send `NACK`; file remains listed

## Day-1 host implementation

See `host/uart-framing.mjs` (codec + in-memory card shim) and
`host/smoke-host-framing.mjs` (`npm test`, no board required).
