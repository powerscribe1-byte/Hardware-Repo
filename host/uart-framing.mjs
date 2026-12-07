/**
 * HW1 Day-1 UART line-JSON framing.
 * Mirrors PowerScribe PS_H3 HELLO/LIST/GET/ACK/NACK over LF-delimited JSON.
 * No serialport dependency — codec + in-memory card shim for no-board smoke.
 */
import { createHash } from "node:crypto";

export const DAY1_BOARD_ID = "HW1-ESP32S3-BENCH-01";

/** Encode one message object as a single LF-terminated JSON line. */
export function encodeFrame(msg) {
  if (msg === null || typeof msg !== "object" || Array.isArray(msg)) {
    throw new TypeError("frame message must be a plain object");
  }
  return `${JSON.stringify(msg)}\n`;
}

/**
 * Decode zero or more complete frames from a byte/string buffer.
 * Returns { messages, rest } where rest is the incomplete trailing fragment.
 */
export function decodeFrames(chunk, pending = "") {
  const text = pending + (typeof chunk === "string" ? chunk : Buffer.from(chunk).toString("utf8"));
  const parts = text.split("\n");
  const rest = parts.pop() ?? "";
  const messages = [];
  for (const line of parts) {
    const trimmed = line.trim();
    if (!trimmed) continue;
    messages.push(JSON.parse(trimmed));
  }
  return { messages, rest };
}

export function sha256Hex(buf) {
  return createHash("sha256").update(buf).digest("hex");
}

/** Tiny deterministic silent mono 16-bit PCM WAV (RIFF). */
export function makeSilentWav(seconds = 0.125, rate = 16000) {
  const samples = Math.max(1, Math.round(seconds * rate));
  const dataBytes = Buffer.alloc(samples * 2);
  const header = Buffer.alloc(44);
  header.write("RIFF", 0);
  header.writeUInt32LE(36 + dataBytes.length, 4);
  header.write("WAVE", 8);
  header.write("fmt ", 12);
  header.writeUInt32LE(16, 16);
  header.writeUInt16LE(1, 20);
  header.writeUInt16LE(1, 22);
  header.writeUInt32LE(rate, 24);
  header.writeUInt32LE(rate * 2, 28);
  header.writeUInt16LE(2, 32);
  header.writeUInt16LE(16, 34);
  header.write("data", 36);
  header.writeUInt32LE(dataBytes.length, 40);
  return Buffer.concat([header, dataBytes]);
}

/**
 * In-memory card shim that speaks the Day-1 UART contract.
 * Host↔card exchange is framed through encodeFrame/decodeFrames.
 */
export class UartCardShim {
  constructor({ board = DAY1_BOARD_ID, files } = {}) {
    this.board = board;
    this.files = new Map();
    const seed = files ?? [{ name: "seg-0001.wav", bytes: makeSilentWav() }];
    for (const { name, bytes } of seed) {
      this.files.set(name, { bytes, sha256: sha256Hex(bytes) });
    }
    this.acks = [];
    this.nacks = [];
    this.rxPending = "";
  }

  listMeta() {
    return [...this.files.entries()].map(([name, f]) => ({
      name,
      size: f.bytes.length,
      sha256: f.sha256,
    }));
  }

  /** Handle one decoded request object; returns reply object or null for one-way. */
  handle(msg) {
    switch (msg?.type) {
      case "HELLO":
        return { ok: true, board: this.board };

      case "LIST":
        return { ok: true, files: this.listMeta() };

      case "GET": {
        const file = this.files.get(msg.name);
        if (!file) return { ok: false, error: "unknown_file" };
        const offset = Number.isInteger(msg.offset) && msg.offset >= 0 ? msg.offset : 0;
        const remaining = file.bytes.subarray(Math.min(offset, file.bytes.length));
        const wanted =
          Number.isInteger(msg.length) && msg.length > 0 ? msg.length : remaining.length;
        const data = remaining.subarray(0, wanted);
        const eof = offset + data.length >= file.bytes.length;
        return {
          ok: true,
          name: msg.name,
          offset,
          length: data.length,
          data: data.toString("base64"),
          eof,
        };
      }

      case "ACK": {
        const file = this.files.get(msg.name);
        if (!file) return null;
        if (typeof msg.sha256 === "string" && msg.sha256 !== file.sha256) {
          return null;
        }
        this.acks.push({ name: msg.name, sha256: file.sha256 });
        this.files.delete(msg.name);
        return null;
      }

      case "NACK": {
        this.nacks.push({ name: msg.name, reason: String(msg.reason ?? "unspecified") });
        return null;
      }

      default:
        return { ok: false, error: "unknown_message" };
    }
  }

  /**
   * Feed host TX bytes; returns concatenated reply frames (may be empty).
   * Simulates a UART device that answers one request line at a time.
   */
  feed(chunk) {
    const { messages, rest } = decodeFrames(chunk, this.rxPending);
    this.rxPending = rest;
    let out = "";
    for (const msg of messages) {
      const reply = this.handle(msg);
      if (reply !== null && reply !== undefined) {
        out += encodeFrame(reply);
      }
    }
    return out;
  }
}

/** Host helper: send one request frame to a shim and parse the first reply. */
export function exchange(shim, request) {
  const raw = shim.feed(encodeFrame(request));
  if (!raw) return null;
  const { messages } = decodeFrames(raw);
  return messages[0] ?? null;
}

/** Pull a whole file via GET loop (base64 payloads). */
export function pullFile(shim, name, chunkSize = 64) {
  const parts = [];
  let offset = 0;
  let eof = false;
  for (let i = 0; i < 10_000 && !eof; i += 1) {
    const res = exchange(shim, { type: "GET", name, offset, length: chunkSize });
    if (!res?.ok) return { error: res?.error ?? "get_failed" };
    const buf = Buffer.from(res.data ?? "", "base64");
    if (buf.length !== res.length) return { error: "length_mismatch" };
    parts.push(buf);
    offset += res.length;
    eof = res.eof === true;
  }
  return { bytes: Buffer.concat(parts), eof };
}
