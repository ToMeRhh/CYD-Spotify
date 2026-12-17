// node --test flasher/test
// Synthetic images always; real firmware too when FIRMWARE_DIR (or ../dist) holds
// cyd-spotify-<board>-<kind>.bin files.
import { test } from "node:test";
import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { existsSync, readdirSync, readFileSync, statSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import {
  analyzeBootLog,
  checkFirmware,
  checkImage,
  md5Hex,
  parseAppDesc,
  parsePartitions,
  sameLayout,
} from "../image.js";

const here = dirname(fileURLToPath(import.meta.url));

// Builds a minimal ESP32 image: header, one segment holding an app description, checksum, SHA-256.
function makeImage({ project = "cyd-spotify", chipId = 0, corrupt = false } = {}) {
  const seg = new Uint8Array(256 + 32);
  const dv = new DataView(seg.buffer);
  dv.setUint32(0, 0xabcd5432, true);
  new TextEncoder().encodeInto("v9.9.9", seg.subarray(16, 48));
  new TextEncoder().encodeInto(project, seg.subarray(48, 80));
  const head = new Uint8Array(24 + 8);
  head.set([0xe9, 1, 2, 0x20]);
  head[12] = chipId;
  head[23] = 1;
  new DataView(head.buffer).setUint32(28, seg.length, true);
  let pos = head.length + seg.length;
  const padded = (pos + 16) & ~15;
  const img = new Uint8Array(padded + 32);
  img.set(head);
  img.set(seg, head.length);
  let sum = 0xef;
  for (const b of seg) sum ^= b;
  img[padded - 1] = sum;
  img.set(createHash("sha256").update(img.subarray(0, padded)).digest(), padded);
  if (corrupt) img[40] ^= 1;
  return img;
}

function makePartitions(entries) {
  const pt = new Uint8Array(0xc00).fill(0xff);
  entries.forEach((e, i) => {
    const p = i * 32;
    const dv = new DataView(pt.buffer);
    pt.set([0xaa, 0x50, e.type, e.subtype], p);
    dv.setUint32(p + 4, e.offset, true);
    dv.setUint32(p + 8, e.size, true);
    pt.fill(0, p + 12, p + 32);
    new TextEncoder().encodeInto(e.label, pt.subarray(p + 12, p + 28));
  });
  const end = entries.length * 32;
  pt.set([0xeb, 0xeb], end);
  pt.set(createHash("md5").update(pt.subarray(0, end)).digest(), end + 16);
  return pt;
}

const LAYOUT = [
  { label: "nvs", type: 1, subtype: 2, offset: 0x9000, size: 0x5000 },
  { label: "app0", type: 0, subtype: 0x10, offset: 0x10000, size: 0x250000 },
];

test("md5 matches node's", () => {
  for (const s of ["", "abc", "x".repeat(55), "y".repeat(64), "z".repeat(1000)]) {
    const d = new TextEncoder().encode(s);
    assert.equal(md5Hex(d), createHash("md5").update(d).digest("hex"));
  }
});

test("valid image passes, corrupt ones fail", async () => {
  const img = makeImage();
  const r = await checkImage(img);
  assert.ok(r.ok, r.problems.join());
  assert.equal(r.length, img.length);
  assert.equal(r.flashSize, "4MB");
  assert.equal((await checkImage(makeImage({ corrupt: true }))).checksumOk, false);
  assert.match((await checkImage(makeImage({ chipId: 9 }))).problems.join(), /not ESP32/);
  assert.equal((await checkImage(img.subarray(0, 60))).ok, false);
  const badHash = img.slice();
  badHash[badHash.length - 1] ^= 1;
  assert.equal((await checkImage(badHash)).hashOk, false);
});

test("app description", () => {
  assert.deepEqual(
    { ...parseAppDesc(makeImage()), elfSha256: undefined },
    { version: "v9.9.9", project: "cyd-spotify", time: "", date: "", idf: "", elfSha256: undefined },
  );
  assert.equal(parseAppDesc(new Uint8Array(400)), null);
});

test("partition table and MD5", () => {
  const pt = makePartitions(LAYOUT);
  const r = parsePartitions(pt);
  assert.ok(r.ok);
  assert.ok(sameLayout(r.entries, LAYOUT));
  pt[5] ^= 1;
  assert.equal(parsePartitions(pt).ok, false);
  assert.equal(parsePartitions(new Uint8Array(0xc00).fill(0xff)).ok, false);
});

test("checkFirmware on a synthetic full image", async () => {
  const full = new Uint8Array(0x10000 + 1024).fill(0xff);
  full.set(makeImage(), 0x1000);
  full.set(makePartitions(LAYOUT), 0x8000);
  const app = makeImage();
  full.set(app, 0x10000);
  const r = await checkFirmware(full.subarray(0, 0x10000 + app.length), "full", { partitions: LAYOUT });
  assert.ok(r.ok, JSON.stringify(r.checks));
  const other = await checkFirmware(makeImage({ project: "blink" }), "app", { partitions: LAYOUT });
  assert.equal(other.ok, false);
});

test("boot log", () => {
  const rom = "ets Jul 29 2019 12:21:46\n\nrst:0x1 (POWERON_RESET),boot:0x13 (SPI_FAST_FLASH_BOOT)\n";
  assert.equal(analyzeBootLog("").state, "waiting");
  assert.equal(analyzeBootLog(rom).state, "waiting");
  assert.equal(analyzeBootLog(rom + "[mem] boot   free 200 KB\n[mem] ui         free 90 KB\n").state, "ok");
  assert.equal(analyzeBootLog(rom + "Guru Meditation Error: Core  1 panic'ed (LoadProhibited)\n").state, "crash");
  assert.equal(analyzeBootLog(rom + "rst:0xc (SW_CPU_RESET),boot:0x13 (SPI_FAST_FLASH_BOOT)\n").state, "loop");
  assert.equal(analyzeBootLog("rst:0x1 (POWERON_RESET),boot:0x3 (DOWNLOAD_BOOT(UART0/UART1/SDIO_REI_REO_V2))\n").state, "download");
  assert.equal(analyzeBootLog(rom + "Brownout detector was triggered\n").state, "power");
});

// ---- real release files -------------------------------------------------------

function findFirmware(dir) {
  if (!dir || !existsSync(dir)) return [];
  return readdirSync(dir).flatMap((n) => {
    const p = join(dir, n);
    if (statSync(p).isDirectory()) return findFirmware(p);
    const m = n.match(/^cyd-spotify-(\w+)-(full|app)\.bin$/);
    return m ? [{ path: p, board: m[1], kind: m[2] }] : [];
  });
}

const real = findFirmware(process.env.FIRMWARE_DIR || join(here, "../../dist"));
for (const f of real) {
  test(`real firmware ${f.path}`, async () => {
    const r = await checkFirmware(new Uint8Array(readFileSync(f.path)), f.kind);
    assert.ok(r.ok, JSON.stringify(r.checks, null, 1));
    assert.equal(r.app.project, "cyd-spotify");
  });
}
