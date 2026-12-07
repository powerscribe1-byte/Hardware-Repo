# UART JSON-line protocol (Step 2)

Mirrors PowerScribe **H3** message semantics over USB Serial/JTAG console (or UART).  
Cloud ACK rule remains host-side: send `ACK` only after durable ingest accept.

## Framing

- Encoding: UTF-8 JSON, **one object per line**, terminated by `\n` (`\r` ignored)
- Requests include `"type"`: `HELLO` | `LIST` | `GET` | `ACK` | `NACK`
- Replies for HELLO/LIST/GET; ACK/NACK are **one-way** (no device reply)
- GET `data` is **base64** of raw file bytes (bring-up). TODO: binary framing for throughput

## Messages

### HELLO

```json
{"type":"HELLO"}
```

```json
{"ok":true,"board":"XIAO-ESP32S3-SENSE-01"}
```

Board id is identity only — not authentication.

### LIST

```json
{"type":"LIST"}
```

```json
{"ok":true,"files":[{"name":"seg-0001.wav","size":9600044,"sha256":"<64 hex>"}]}
```

Meta only. Pending (closed, un-ACKed) files. NACK keeps entries; ACK clears them.

### GET

```json
{"type":"GET","name":"seg-0001.wav","offset":0,"length":1024}
```

```json
{"ok":true,"name":"seg-0001.wav","offset":0,"length":1024,"data":"<base64>","eof":false}
```

Unknown/cleared file:

```json
{"ok":false,"error":"unknown_file"}
```

`length` is clamped (device max chunk 1024 for Step 2). `eof` true when offset+length reaches EOF.

### ACK

```json
{"type":"ACK","name":"seg-0001.wav","sha256":"<64 hex>"}
```

One-way. Device deletes the file **only** if it is pending and `sha256` matches. Host must send ACK only after durable cloud accept (`X-Content-SHA256`).

### NACK

```json
{"type":"NACK","name":"seg-0001.wav","reason":"checksum_mismatch"}
```

One-way. File stays in LIST for retry. Never treat as success.

## Host upload reminder (not on-device in Step 2)

- `POST /v1/sessions/:id/audio`
- `Authorization: Bearer <device-token>` (out-of-band; never in this repo)
- `X-Ingest-Source: card`
- `X-Content-SHA256: <hex>`
- ACK after 201 or idempotent 200 only
