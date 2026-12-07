#pragma once

/**
 * UART JSON-line message shim mirroring PowerScribe H3 / H2 semantics.
 *
 * Framing (Step 2):
 * - One JSON object per line, terminated by '\\n'
 * - Host → device requests include a "type" field
 * - Device replies with {"ok":...} for HELLO/LIST/GET; ACK/NACK are one-way (no reply)
 * - GET returns base64 "data" for bring-up simplicity (TODO: binary framing for throughput)
 *
 * Contract references (PowerScribe docs, not vendored here):
 * - POWERSCRIBE_PS_H3_ESP_SIM_CONNECT.md
 * - POWERSCRIBE_PS_H2_CARD_ADAPTER_SPEC.md
 * - POWERSCRIBE_PS_HW1_BENCH_SCOPE.md
 *
 * Message table:
 * | type  | direction        | request                         | reply / effect                                      |
 * |-------|------------------|---------------------------------|-----------------------------------------------------|
 * | HELLO | host→dev, reply  | {}                              | {ok, board} board id string only                    |
 * | LIST  | host→dev, reply  | {}                              | {ok, files:[{name,size,sha256}]} meta only          |
 * | GET   | host→dev, reply  | {name,offset,length}            | {ok,name,offset,length,data,eof} or unknown_file    |
 * | ACK   | host→dev, one-way| {name,sha256}                   | delete file from pending LIST only if sha matches   |
 * | NACK  | host→dev, one-way| {name,reason}                   | keep file in LIST; never delete                     |
 *
 * Cloud rule (adapter-side, not implemented on device yet):
 * ACK only after durable cloud accept (201 / idempotent 200) with X-Content-SHA256.
 * Device must NOT delete a file until it receives a valid ACK.
 */

#define PROTO_MAX_LINE_LEN     2048
#define PROTO_MAX_GET_CHUNK    1024
#define PROTO_MAX_FILES        32
#define PROTO_NAME_MAX         64
#define PROTO_SHA256_HEX_LEN   64
