/**
 * No-board smoke for HW1 Day-1 UART line-JSON framing.
 * Run: npm test  → expect 5/5 PASS
 */
import {
  encodeFrame,
  decodeFrames,
  exchange,
  pullFile,
  sha256Hex,
  UartCardShim,
  DAY1_BOARD_ID,
} from "./uart-framing.mjs";

let checks = 0;
let failures = 0;
function check(label, cond) {
  checks += 1;
  console.log(`[${cond ? "PASS" : "FAIL"}] ${label}`);
  if (!cond) failures += 1;
}

const shim = new UartCardShim();

// 1) Frame codec round-trip (including split chunks)
const frame = encodeFrame({ type: "HELLO" });
const split = decodeFrames(frame.slice(0, 4), "");
const done = decodeFrames(frame.slice(4), split.rest);
check(
  "line-JSON encode/decode round-trip (split-safe)",
  frame.endsWith("\n") &&
    done.messages.length === 1 &&
    done.messages[0].type === "HELLO" &&
    done.rest === "",
);

// 2) HELLO → board id
const hello = exchange(shim, { type: "HELLO" });
check(
  "HELLO replies with board id string",
  hello?.ok === true && typeof hello.board === "string" && hello.board === DAY1_BOARD_ID,
);

// 3) LIST → meta only
const list = exchange(shim, { type: "LIST" });
const meta = list?.files?.[0];
check(
  "LIST returns exactly one meta entry {name,size,sha256}",
  list?.ok === true &&
    list.files.length === 1 &&
    typeof meta?.name === "string" &&
    Number.isInteger(meta?.size) &&
    /^[0-9a-f]{64}$/.test(meta?.sha256 ?? "") &&
    meta?.data === undefined &&
    meta?.bytes === undefined,
);

// 4) GET loop reassembles bytes matching LIST sha
const pulled = pullFile(shim, meta.name, 48);
check(
  "GET loop reassembles bytes matching LIST size/sha256",
  pulled.eof === true &&
    !pulled.error &&
    pulled.bytes?.length === meta.size &&
    sha256Hex(pulled.bytes) === meta.sha256 &&
    pulled.bytes.subarray(0, 4).toString("latin1") === "RIFF",
);

// 5) NACK keeps file; ACK clears; never a false ACK on sha mismatch
exchange(shim, { type: "NACK", name: meta.name, reason: "checksum_mismatch" });
const afterNack = exchange(shim, { type: "LIST" });
const nackKept = afterNack?.files?.some((f) => f.name === meta.name) === true;
const rejected = exchange(shim, { type: "ACK", name: meta.name, sha256: "0".repeat(64) });
const stillThere = exchange(shim, { type: "LIST" })?.files?.some((f) => f.name === meta.name);
exchange(shim, { type: "ACK", name: meta.name, sha256: meta.sha256 });
const cleared = exchange(shim, { type: "LIST" });
const afterClear = exchange(shim, { type: "GET", name: meta.name, offset: 0, length: 16 });
check(
  "NACK keeps file; bad ACK ignored; good ACK clears LIST (GET→unknown_file)",
  nackKept === true &&
    rejected === null &&
    stillThere === true &&
    shim.acks.length === 1 &&
    shim.nacks.length === 1 &&
    cleared?.files?.length === 0 &&
    afterClear?.ok === false &&
    afterClear?.error === "unknown_file",
);

if (failures > 0) {
  console.error(`smoke-host-framing FAILED (${failures} of ${checks} check(s))`);
  process.exit(1);
}
console.log(
  `smoke-host-framing OK — ${checks}/${checks}: line-JSON framing, HELLO/LIST/GET, NACK-keep + ACK-clear`,
);
