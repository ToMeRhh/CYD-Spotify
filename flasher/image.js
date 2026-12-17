// Firmware checks that run before anything touches the board. Pure functions on
// Uint8Arrays, so the same code runs in the browser and under `node --test`.
//
// Layout of a CYD-Spotify flash (see partitions.csv):
//   0x1000  second-stage bootloader (ESP image)
//   0x8000  partition table
//   0x10000 app (ESP image), the "-app.bin" of a release
// The "-full.bin" is all of that merged into one file that starts at 0x0.

export const BOOTLOADER_OFFSET = 0x1000;
export const PARTITIONS_OFFSET = 0x8000;
export const APP_OFFSET = 0x10000;
export const PARTITIONS_SIZE = 0xc00;
export const ESP32_CHIP_ID = 0;
export const APP_DESC_SIZE = 256;

const IMAGE_MAGIC = 0xe9;
const APP_DESC_MAGIC = 0xabcd5432;
const FLASH_SIZES = ["1MB", "2MB", "4MB", "8MB", "16MB", "32MB", "64MB", "128MB"];
const FLASH_MODES = ["QIO", "QOUT", "DIO", "DOUT"];

const u16 = (b, o) => b[o] | (b[o + 1] << 8);
const u32 = (b, o) => (b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | (b[o + 3] << 24)) >>> 0;
const cstr = (b, o, n) => {
  let end = o;
  while (end < o + n && b[end]) end++;
  return new TextDecoder().decode(b.subarray(o, end));
};
export const hex = (b) => Array.from(b, (x) => x.toString(16).padStart(2, "0")).join("");
export const flashSizeBytes = (s) => (s ? parseInt(s, 10) * 1024 * 1024 : 0);

export async function sha256Hex(bytes) {
  return hex(new Uint8Array(await crypto.subtle.digest("SHA-256", bytes)));
}

// Walks an ESP image the way the ROM/bootloader does: header, segments, XOR checksum and
// (when the header says so) the appended SHA-256. Returns what it found plus a list of problems.
export async function checkImage(bytes, offset = 0) {
  const r = { ok: false, problems: [], length: 0 };
  const b = bytes.subarray(offset);
  if (b.length < 24 || b[0] !== IMAGE_MAGIC) {
    r.problems.push("no ESP image header");
    return r;
  }
  r.segmentCount = b[1];
  r.flashMode = FLASH_MODES[b[2]] || `mode ${b[2]}`;
  r.flashSize = FLASH_SIZES[b[3] >> 4] || null;
  r.chipId = u16(b, 12);
  r.minRevFull = u16(b, 15);
  r.maxRevFull = u16(b, 17);
  r.hashAppended = b[23] === 1;
  if (r.segmentCount < 1 || r.segmentCount > 16) r.problems.push(`implausible segment count ${r.segmentCount}`);
  let pos = 24;
  let sum = 0xef;
  for (let i = 0; i < r.segmentCount && !r.problems.length; i++) {
    if (pos + 8 > b.length) {
      r.problems.push(`segment ${i} header past end of file`);
      break;
    }
    const len = u32(b, pos + 4);
    pos += 8;
    if (len > b.length - pos) {
      r.problems.push(`segment ${i} runs past end of file`);
      break;
    }
    for (let j = pos; j < pos + len; j++) sum ^= b[j];
    pos += len;
  }
  if (r.problems.length) return r;
  pos = (pos + 16) & ~15; // zero padding so the checksum byte is the last of a 16-byte block
  if (pos > b.length) {
    r.problems.push("checksum past end of file");
    return r;
  }
  r.checksumOk = b[pos - 1] === sum;
  if (!r.checksumOk) r.problems.push("segment checksum mismatch");
  r.length = pos;
  if (r.hashAppended) {
    if (pos + 32 > b.length) {
      r.problems.push("SHA-256 digest missing");
    } else {
      r.hashOk = (await sha256Hex(b.subarray(0, pos))) === hex(b.subarray(pos, pos + 32));
      if (!r.hashOk) r.problems.push("SHA-256 digest mismatch");
      r.length = pos + 32;
    }
  }
  if (r.chipId !== ESP32_CHIP_ID) r.problems.push(`built for chip id ${r.chipId}, not ESP32`);
  r.ok = r.problems.length === 0;
  return r;
}

// esp_app_desc_t sits right after the image header and the first segment header.
export function parseAppDesc(bytes, offset = 0) {
  const b = bytes.subarray(offset + 0x20);
  if (b.length < APP_DESC_SIZE || u32(b, 0) !== APP_DESC_MAGIC) return null;
  return {
    version: cstr(b, 16, 32),
    project: cstr(b, 48, 32),
    time: cstr(b, 80, 16),
    date: cstr(b, 96, 16),
    idf: cstr(b, 112, 32),
    elfSha256: hex(b.subarray(144, 176)),
  };
}

// ---- partition table -------------------------------------------------------

export function parsePartitions(bytes, offset = 0) {
  const b = bytes.subarray(offset, offset + PARTITIONS_SIZE);
  const entries = [];
  let md5Ok = null;
  for (let p = 0; p + 32 <= b.length; p += 32) {
    if (b[p] === 0xaa && b[p + 1] === 0x50) {
      entries.push({
        label: cstr(b, p + 12, 16),
        type: b[p + 2],
        subtype: b[p + 3],
        offset: u32(b, p + 4),
        size: u32(b, p + 8),
      });
    } else if (b[p] === 0xeb && b[p + 1] === 0xeb) {
      md5Ok = md5Hex(b.subarray(0, p)) === hex(b.subarray(p + 16, p + 32));
      break;
    } else {
      break;
    }
  }
  return { entries, md5Ok, ok: entries.length > 0 && md5Ok !== false };
}

export const sameLayout = (a, b) =>
  a.length === b.length &&
  a.every((e, i) => ["label", "type", "subtype", "offset", "size"].every((k) => e[k] === b[i][k]));

export const appPartitionAt = (entries, offset) => entries.find((e) => e.type === 0 && e.offset === offset);

// ---- whole firmware files ---------------------------------------------------

// Checks a downloaded file. kind is "full" (merged image at 0x0) or "app" (at 0x10000).
// expected: { sha256, partitions } from the site manifest. Returns { checks, image, app, partitions }.
export async function checkFirmware(bytes, kind, expected = {}) {
  const checks = [];
  const add = (ok, label, detail = "") => checks.push({ ok, label, detail });

  if (expected.sha256) {
    const got = await sha256Hex(bytes);
    add(got === expected.sha256, "Download intact", got === expected.sha256 ? "SHA-256 matches the release" : "SHA-256 differs from the release");
  }

  const appOffset = kind === "full" ? APP_OFFSET : 0;
  let layout = expected.partitions || null;
  if (kind === "full") {
    const boot = await checkImage(bytes, BOOTLOADER_OFFSET);
    add(boot.ok, "Bootloader image valid", boot.ok ? "checksum and SHA-256 ok" : boot.problems.join(", "));
    const pt = parsePartitions(bytes, PARTITIONS_OFFSET);
    const ptOk = pt.ok && (!expected.partitions || sameLayout(pt.entries, expected.partitions));
    add(ptOk, "Partition table valid", pt.ok ? `${pt.entries.length} partitions, MD5 ok` : "missing or corrupt");
    if (pt.ok) layout = pt.entries;
  }

  const image = await checkImage(bytes, appOffset);
  add(image.ok, "App image valid", image.ok ? "segments, checksum and SHA-256 ok" : image.problems.join(", "));
  const app = parseAppDesc(bytes, appOffset);
  add(!!app && app.project === "cyd-spotify", "App is CYD-Spotify", app ? `built ${app.date}, ESP-IDF ${app.idf}` : "no app description");

  const slot = layout && appPartitionAt(layout, APP_OFFSET);
  if (slot) {
    const fits = image.length > 0 && image.length <= slot.size;
    add(fits, "App fits its partition", `${kb(image.length)} of ${kb(slot.size)}`);
  }
  return { checks, ok: checks.every((c) => c.ok), image, app, partitions: layout };
}

export const kb = (n) => (n >= 1048576 ? `${(n / 1048576).toFixed(1)} MB` : `${Math.round(n / 1024)} KB`);

// ---- boot log ---------------------------------------------------------------

// Reads the serial output after the reset that follows flashing.
// state: "ok" (the app reached its UI), "crash", "loop", "power", "download" or "waiting".
export function analyzeBootLog(text) {
  const resets = text.match(/rst:0x[0-9a-f]+ \([A-Z_]+\)/gi) || [];
  if (/boot:0x[0-9a-f]+ \((DOWNLOAD|UART)/i.test(text))
    return { state: "download", detail: "The board restarted into download mode. Release the BOOT button and press RST." };
  if (/brownout/i.test(text))
    return { state: "power", detail: "Brownout: the board isn't getting enough power. Try another USB cable or port." };
  const crash = text.match(/(Guru Meditation[^\n]*|abort\(\) was called[^\n]*|invalid header[^\n]*|flash read err[^\n]*|No bootable app[^\n]*|Backtrace:)/);
  if (crash) return { state: "crash", detail: crash[1].trim() };
  if (resets.length > 1) return { state: "loop", detail: `The board restarted ${resets.length} times: ${resets.at(-1)}` };
  if (/\[boot\] cyd-spotify|\[mem\] ui\b/.test(text)) return { state: "ok", detail: "CYD-Spotify started and drew its screen" };
  return { state: "waiting", detail: resets.length ? "Booting…" : "Waiting for the board…" };
}

// ---- MD5 (only for the partition table checksum) ----------------------------

const S = [7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23, 6, 10, 15, 21];
const K = Array.from({ length: 64 }, (_, i) => Math.floor(Math.abs(Math.sin(i + 1)) * 2 ** 32) >>> 0);

export function md5Hex(data) {
  const len = data.length;
  const total = ((len + 8) >> 6) * 64 + 64;
  const m = new Uint8Array(total);
  m.set(data);
  m[len] = 0x80;
  const bits = len * 8;
  for (let i = 0; i < 4; i++) m[total - 8 + i] = (bits >>> (8 * i)) & 0xff;
  m[total - 4] = Math.floor(len / 2 ** 29) & 0xff;
  let a0 = 0x67452301, b0 = 0xefcdab89, c0 = 0x98badcfe, d0 = 0x10325476;
  const w = new Uint32Array(16);
  for (let off = 0; off < total; off += 64) {
    for (let i = 0; i < 16; i++) w[i] = u32(m, off + i * 4);
    let a = a0, b = b0, c = c0, d = d0;
    for (let i = 0; i < 64; i++) {
      let f, g;
      if (i < 16) (f = (b & c) | (~b & d)), (g = i);
      else if (i < 32) (f = (d & b) | (~d & c)), (g = (5 * i + 1) % 16);
      else if (i < 48) (f = b ^ c ^ d), (g = (3 * i + 5) % 16);
      else (f = c ^ (b | ~d)), (g = (7 * i) % 16);
      const s = S[(i >> 4) * 4 + (i % 4)];
      const x = (a + f + K[i] + w[g]) >>> 0;
      a = d;
      d = c;
      c = b;
      b = (b + ((x << s) | (x >>> (32 - s)))) >>> 0;
    }
    a0 = (a0 + a) >>> 0;
    b0 = (b0 + b) >>> 0;
    c0 = (c0 + c) >>> 0;
    d0 = (d0 + d) >>> 0;
  }
  const out = new Uint8Array(16);
  [a0, b0, c0, d0].forEach((v, i) => {
    for (let j = 0; j < 4; j++) out[i * 4 + j] = (v >>> (8 * j)) & 0xff;
  });
  return hex(out);
}
