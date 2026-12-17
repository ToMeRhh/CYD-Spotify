// CYD-Spotify web flasher: pick a release, connect over Web Serial, check everything we
// can, write the firmware, then watch the board boot.
import { ESPLoader, Transport } from "./vendor/esptool.js";
import {
  APP_OFFSET,
  BOOTLOADER_OFFSET,
  PARTITIONS_OFFSET,
  PARTITIONS_SIZE,
  analyzeBootLog,
  checkFirmware,
  flashSizeBytes,
  kb,
  parseAppDesc,
  parsePartitions,
  sameLayout,
} from "./image.js";

const $ = (id) => document.getElementById(id);
const BOARD_NAMES = { cyd: "Classic", cyd2usb: "2-USB" };
const FAST_BAUD = 921600;
const SAFE_BAUD = 115200;
const BOOT_WATCH_MS = 15000;
const FRAME_TIMEOUT_MS = 5000;
// ?trace adds esptool-js's serial trace to the log when something fails.
const TRACE = new URLSearchParams(location.search).has("trace");
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

const st = {
  versions: [],
  version: null,
  board: localStorage.getItem("board") || "cyd",
  kind: "full",
  touched: { board: false, kind: false },
  fw: null, // { key, progress } while downloading, then { key, bytes, result } or { key, error }
  fwJob: 0,
  dev: null, // what we read from the connected board
  port: null,
  transport: null,
  loader: null,
  busy: false,
  slow: false, // after a failed connect or write, use the safe baud rate
  installChecks: [],
};
const downloads = new Map(); // path -> Promise<Uint8Array>

// ---- log ----------------------------------------------------------------------

const logEl = $("log");
function log(text, newline = true) {
  logEl.textContent += text + (newline ? "\n" : "");
  if (logEl.textContent.length > 200000) logEl.textContent = logEl.textContent.slice(-150000);
  logEl.scrollTop = logEl.scrollHeight;
}
const terminal = { clean() {}, writeLine: (s) => log(s), write: (s) => log(s, false) };

// ---- selection ------------------------------------------------------------------

const current = () => st.versions.find((v) => v.tag === st.version);
const fileFor = (v = current(), board = st.board, kind = st.kind) => v?.boards?.[board]?.[kind];
const radios = (name) => [...document.querySelectorAll(`input[name=${name}]`)];

function syncControls() {
  const v = current();
  $("version").value = st.version ?? "";
  for (const r of radios("board")) {
    r.checked = r.value === st.board;
    r.disabled = st.busy || !v?.boards?.[r.value];
  }
  for (const r of radios("kind")) {
    r.checked = r.value === st.kind;
    r.disabled = st.busy || !fileFor(v, st.board, r.value);
  }
  $("version").disabled = st.busy || !st.versions.length;
  const notes = $("notes");
  notes.hidden = !v?.url;
  if (v?.url) notes.href = v.url;
  const licenses = $("licenses");
  licenses.hidden = !v?.licenses;
  if (v?.licenses) licenses.href = v.licenses;
}

function select(changes) {
  Object.assign(st, changes);
  const v = current();
  if (v && !v.boards[st.board]) st.board = Object.keys(v.boards)[0];
  if (v && !fileFor(v)) st.kind = fileFor(v, st.board, "full") ? "full" : "app";
  st.installChecks = [];
  hideResult();
  syncControls();
  render();
  refreshFirmware();
}

async function loadVersions() {
  try {
    const r = await fetch("firmware/index.json", { cache: "no-cache" });
    if (!r.ok) throw new Error(`HTTP ${r.status}`);
    st.versions = (await r.json()).versions || [];
  } catch (e) {
    showResult("fail", "Couldn't load the list of releases", e.message);
    return;
  }
  const sel = $("version");
  sel.replaceChildren(
    ...st.versions.map((v) => {
      const tags = [v.latest && "latest", v.prerelease && "pre-release", date(v.published)].filter(Boolean);
      return new Option(`${v.tag} · ${tags.join(" · ")}`, v.tag);
    }),
  );
  if (!st.versions.length) {
    sel.replaceChildren(new Option("No releases yet"));
    render();
    return;
  }
  const q = new URLSearchParams(location.search);
  const wanted = st.versions.find((v) => v.tag === q.get("version"));
  if (q.get("board")) st.board = q.get("board");
  if (["full", "app"].includes(q.get("mode"))) (st.kind = q.get("mode")), (st.touched.kind = true);
  select({ version: (wanted || st.versions[0]).tag });
}

const date = (iso) => (iso ? new Date(iso).toLocaleDateString(undefined, { year: "numeric", month: "short", day: "numeric" }) : "");

// ---- firmware download and checks -----------------------------------------------

function download(file, onProgress) {
  if (!downloads.has(file.path)) {
    const p = (async () => {
      const r = await fetch(file.path);
      if (!r.ok) throw new Error(`HTTP ${r.status} for ${file.path}`);
      const out = new Uint8Array(file.size);
      const reader = r.body.getReader();
      let got = 0;
      for (;;) {
        const { value, done } = await reader.read();
        if (done) break;
        if (got + value.length > out.length) throw new Error("file is larger than the release says");
        out.set(value, got);
        got += value.length;
        onProgress(got / file.size);
      }
      if (got !== file.size) throw new Error(`got ${kb(got)} of ${kb(file.size)}`);
      return out;
    })();
    downloads.set(file.path, p);
    p.catch(() => downloads.delete(file.path));
  }
  return downloads.get(file.path);
}

async function refreshFirmware() {
  const v = current();
  const f = fileFor();
  if (!f) {
    st.fw = null;
    return render();
  }
  if (st.fw?.key === f.path && (st.fw.result || st.fw.progress !== undefined)) return render();
  const job = ++st.fwJob;
  st.fw = { key: f.path, progress: 0 };
  render();
  try {
    const bytes = await download(f, (p) => {
      if (job === st.fwJob) (st.fw.progress = p), render();
    });
    const kind = f.path.endsWith("-full.bin") ? "full" : "app";
    const result = await checkFirmware(bytes, kind, { sha256: f.sha256, partitions: v.partitions });
    if (job === st.fwJob) st.fw = { key: f.path, bytes, result };
  } catch (e) {
    if (job === st.fwJob) st.fw = { key: f.path, error: e.message };
  }
  render();
}

function firmwareChecks() {
  const fw = st.fw;
  const f = fileFor();
  if (!fw || !f) return [];
  if (fw.error) return [{ s: "fail", label: "Firmware download failed", detail: fw.error }];
  if (!fw.result) return [{ s: "run", label: "Downloading firmware", detail: `${Math.round(fw.progress * 100)}% of ${kb(f.size)}` }];
  return fw.result.checks.map((c) => ({ s: c.ok ? "ok" : "fail", label: c.label, detail: c.detail }));
}

// ---- the board --------------------------------------------------------------------

async function connect() {
  let port;
  try {
    port = await navigator.serial.requestPort();
  } catch (e) {
    if (e.name === "NotFoundError")
      showResult("warn", "No port chosen", "Board not in the list? Use a USB cable that carries data, and install the CH340 driver (link below).");
    else showResult("fail", "Couldn't open the port picker", e.message);
    return;
  }
  hideResult();
  st.installChecks = [];
  st.busy = true;
  st.dev = { connecting: true };
  syncControls();
  render();
  st.port = port;
  try {
    try {
      st.dev = await attach(port, st.slow ? SAFE_BAUD : FAST_BAUD);
    } catch (e) {
      if (st.slow) throw e;
      // Some USB-serial adapters lose data at 921600: start over at the ROM's own speed.
      log(`! ${e.message || e}`);
      dumpTrace();
      await closeLoader();
      st.slow = true;
      log(`Retrying at ${SAFE_BAUD} baud…`);
      st.dev = await attach(port, SAFE_BAUD);
    }
    autoPick();
  } catch (e) {
    log(`! ${e.message || e}`);
    dumpTrace();
    await closeLoader();
    st.dev = null;
    showResult("fail", "Couldn't connect to the board", connectHint(e));
  }
  st.busy = false;
  syncControls();
  render();
  refreshFirmware();
}

// Opens the port, starts the flasher stub at `baud`, and inspects the board.
async function attach(port, baud) {
  st.transport = new Transport(port, TRACE);
  st.loader = new ESPLoader({ transport: st.transport, baudrate: baud, romBaudrate: SAFE_BAUD, terminal });
  const desc = await st.loader.main();
  return inspect(desc);
}

function dumpTrace() {
  const trace = st.transport?.traceLog;
  if (TRACE && trace) log(`--- serial trace (last lines) ---\n${trace.split("\n").slice(-80).join("\n")}\n---`);
}

const le32 = (...words) => {
  const b = new Uint8Array(words.length * 4);
  const v = new DataView(b.buffer);
  words.forEach((w, i) => v.setUint32(i * 4, w, true));
  return b;
};

// Reads flash through the stub. esptool-js 0.7.1's readFlash leaves the stub's closing MD5
// frame unread, where the next command can take it for its reply; this reads it.
async function readFlash(addr, size, what) {
  const L = st.loader;
  const T = st.transport;
  try {
    const res = await L.checkCommand("read flash", L.ESP_READ_FLASH, le32(addr, size, 0x1000, 1));
    if (res !== 0) throw new Error(`status ${res}`);
    const out = new Uint8Array(size);
    let got = 0;
    while (got < size) {
      const p = await T.read(FRAME_TIMEOUT_MS);
      if (!p.length) continue;
      if (got + p.length > size) throw new Error("the board sent more than was asked for");
      out.set(p, got);
      got += p.length;
      await T.write(le32(got));
    }
    const digest = await T.read(FRAME_TIMEOUT_MS);
    if (digest.length !== 16) throw new Error(`expected a 16-byte digest, got ${digest.length} bytes`);
    return out;
  } catch (e) {
    throw new Error(`Reading the ${what}: ${e.message || e}`);
  }
}

// Reads chip details, then the bootloader, partition table and app header from flash.
async function inspect(desc) {
  const L = st.loader;
  const chip = L.chip;
  const d = { name: chip.CHIP_NAME, desc };
  d.rev = chip.getChipRevision ? await chip.getChipRevision(L) : null;
  d.features = (await chip.getChipFeatures(L)).map((s) => s.trim());
  d.mac = await chip.readMac(L);
  d.flash = await L.detectFlashSize();
  if (d.name !== "ESP32") return d;
  log("Reading what's installed…");
  d.bootloader = (await readFlash(BOOTLOADER_OFFSET, 16, "bootloader header"))[0] === 0xe9;
  const pt = parsePartitions(await readFlash(PARTITIONS_OFFSET, PARTITIONS_SIZE, "partition table"));
  d.partitions = pt.ok ? pt.entries : null;
  const head = await readFlash(APP_OFFSET, 0x20 + 256, "app header");
  d.appPresent = head[0] === 0xe9;
  d.app = d.appPresent ? parseAppDesc(head) : null;
  // Same ELF hash as a released app build = we know exactly which version and board it is.
  for (const v of st.versions)
    for (const [board, kinds] of Object.entries(v.boards))
      for (const f of Object.values(kinds))
        if (d.app && f.elf_sha256 === d.app.elfSha256) d.known ??= { tag: v.tag, board };
  log(`Installed: ${d.app ? `${d.app.project} ${d.app.version}` : "nothing"}${d.known ? ` (= ${d.known.tag} ${d.known.board})` : ""}`);
  return d;
}

function canUpdate(d = st.dev, v = current()) {
  return !!(d?.bootloader && d.partitions && v?.partitions && sameLayout(d.partitions, v.partitions) && d.app?.project === "cyd-spotify");
}

// After connecting: preselect the installed board, and Update when it's safe to.
function autoPick() {
  const d = st.dev;
  if (d.known && !st.touched.board && current()?.boards[d.known.board]) st.board = d.known.board;
  if (!st.touched.kind) st.kind = canUpdate() && fileFor(current(), st.board, "app") ? "app" : "full";
}

function deviceChecks() {
  const d = st.dev;
  if (!d) return [];
  if (d.connecting) return [{ s: "run", label: "Connecting to the board", detail: "Looking for the ESP32 bootloader…" }];
  const v = current();
  const out = [];
  if (d.name !== "ESP32") {
    out.push({ s: "fail", label: `This is an ${d.desc}`, detail: "CYD-Spotify needs the classic ESP32 of the ESP32-2432S028R." });
    return out;
  }
  const single = d.features.includes("Single Core");
  out.push({ s: single ? "fail" : "ok", label: `${d.desc}${single ? " is single-core" : ""}`, detail: `${d.features.join(", ")} · MAC ${d.mac}` });

  const need = Math.max(4 << 20, ...(v?.partitions || []).map((p) => p.offset + p.size));
  const have = flashSizeBytes(d.flash);
  if (!have) out.push({ s: "warn", label: "Flash size unknown", detail: "The flash chip didn't report its size." });
  else out.push({ s: have >= need ? "ok" : "fail", label: `${d.flash} flash`, detail: have >= need ? "Enough room" : `The firmware needs ${kb(need)}` });

  const img = st.fw?.result?.image;
  if (img && d.rev !== null && img.minRevFull > d.rev * 100)
    out.push({ s: "fail", label: `Chip revision ${d.rev} is too old`, detail: `This build needs revision ${img.minRevFull / 100} or newer` });

  if (!d.appPresent) out.push({ s: "info", label: "No app installed yet", detail: "Full install sets up everything" });
  else if (d.known) {
    const other = d.known.board !== st.board;
    out.push({
      s: other ? "warn" : "info",
      label: `Installed: CYD-Spotify ${d.known.tag}`,
      detail: other
        ? `It's the ${BOARD_NAMES[d.known.board]} board's build. Pick ${BOARD_NAMES[d.known.board]} unless its colours looked wrong.`
        : `${BOARD_NAMES[d.known.board]} board build`,
    });
  } else if (d.app?.project === "cyd-spotify")
    out.push({ s: "info", label: `Installed: CYD-Spotify ${d.app.version}`, detail: `A build from ${d.app.date}` });
  else out.push({ s: "info", label: `Installed: ${d.app?.project || "other firmware"}`, detail: "Full install replaces it" });

  if (st.kind === "app") {
    if (!d.appPresent || d.app?.project !== "cyd-spotify")
      out.push({ s: "fail", label: "Update needs CYD-Spotify already installed", detail: "Choose Full install" });
    else if (!d.bootloader || !d.partitions)
      out.push({ s: "fail", label: "Bootloader or partition table missing or damaged", detail: "Choose Full install" });
    else if (!v?.partitions)
      out.push({ s: "warn", label: "Can't compare partition layouts", detail: "This release has no full image" });
    else if (!sameLayout(d.partitions, v.partitions))
      out.push({ s: "fail", label: "Partition layout differs from this release", detail: "Choose Full install (it resets Wi-Fi and settings)" });
    else out.push({ s: "ok", label: "Partition layout matches", detail: "Wi-Fi, Spotify login and settings stay" });
  }
  return out;
}

async function closeLoader() {
  try {
    if (st.transport) await st.transport.disconnect();
  } catch (e) {
    log(`(close: ${e.message})`);
  }
  st.transport = null;
  st.loader = null;
}

function connectHint(e) {
  const m = String(e?.message || e);
  if (/open|NetworkError|InvalidState|locked/i.test(m))
    return "The port is busy. Close the Arduino IDE, PlatformIO's serial monitor or other flasher tabs, then try again.";
  if (/connect|timeout|sync|chip/i.test(m))
    return "The board didn't answer. Hold BOOT, press and release RST, let go of BOOT, then connect again. A charge-only USB cable causes this too.";
  if (/stream stopped|noise|corrupt|digest|SLIP/i.test(m))
    return "The board stopped answering part-way, even at the slower speed. Plug it straight into the computer (not a hub) with a short data cable, press RST, then connect again.";
  return m;
}

// ---- install ------------------------------------------------------------------------

async function install() {
  const v = current();
  const fw = st.fw;
  const address = st.kind === "full" ? 0 : APP_OFFSET;
  st.busy = true;
  hideResult();
  st.installChecks = [{ s: "run", label: "Writing firmware", detail: `${kb(fw.bytes.length)} at 0x${address.toString(16)}` }];
  syncControls();
  render();
  progress(0, "Starting…");
  log(`Writing ${fileFor().path} at 0x${address.toString(16)}`);
  try {
    await st.loader.writeFlash({
      fileArray: [{ data: fw.bytes, address }],
      flashMode: "keep",
      flashFreq: "keep",
      flashSize: "keep",
      eraseAll: false,
      compress: true,
      reportProgress: (_, written, total) =>
        written >= total ? progress(1, "Verifying…") : progress(written / total, `Writing ${Math.round((written / total) * 100)}%`),
    });
  } catch (e) {
    log(`! ${e.message || e}`);
    st.slow = true;
    await closeLoader();
    st.dev = null;
    st.installChecks[0] = { s: "fail", label: "Writing failed", detail: e.message || String(e) };
    finish("fail", "The firmware wasn't written", "Connect again and retry: the next try uses a slower, safer speed. The board stays usable for another attempt.");
    return;
  }
  st.installChecks[0] = { s: "ok", label: "Written and verified", detail: `${kb(fw.bytes.length)}, flash MD5 matches the file` };
  st.installChecks.push({ s: "run", label: "Restarting the board", detail: "Waiting for the board…" });
  progress(1, "Restarting…");
  render();

  await closeLoader();
  const boot = await watchBoot(st.port, (r) => {
    st.installChecks[1].detail = r.detail;
    render();
  });
  st.dev = null;
  const name = `CYD-Spotify ${v.tag}`;
  const next =
    st.kind === "full"
      ? "Next: tap the four arrows to calibrate the touch screen, then scan the QR code to join the CYD-Spotify Wi-Fi. Colours inverted or a white screen? Install the other board's build."
      : "Your Wi-Fi, Spotify login and settings were kept.";
  const retry = st.kind === "app" ? "Try Full install, which also replaces the bootloader and settings." : "The log below has the details.";
  // state -> [check, check label, banner title, banner text]
  const outcomes = {
    ok: ["ok", "Board started", `${name} is installed and running.`, next],
    waiting: ["warn", "Start not confirmed", `${name} is installed and verified, but its start-up message didn't arrive.`, "Look at the screen. If it stays dark, press RST."],
    download: ["warn", "Board is in download mode", `${name} is installed.`, boot.detail],
    power: ["fail", "Board lost power", `${name} is installed, but the board browned out while starting.`, boot.detail],
    crash: ["fail", "Firmware crashed on start", `${name} was written, but it crashed while starting.`, retry],
    loop: ["fail", "Board keeps restarting", `${name} was written, but the board keeps restarting.`, retry],
  };
  const [s, label, title, body] = outcomes[boot.state];
  st.installChecks[1] = { s, label, detail: boot.detail };
  finish(s, title, body);
}

// Resets the board into the new firmware and reads its serial output.
async function watchBoot(port, onUpdate) {
  let text = "";
  let result = analyzeBootLog("");
  try {
    await port.open({ baudRate: 115200 });
    await port.setSignals({ dataTerminalReady: false, requestToSend: true }); // EN low: reset
    await sleep(120);
    await port.setSignals({ dataTerminalReady: false, requestToSend: false });
    const reader = port.readable.getReader();
    const dec = new TextDecoder();
    let stopper = setTimeout(() => reader.cancel(), BOOT_WATCH_MS);
    let ending = false;
    try {
      for (;;) {
        const { value, done } = await reader.read();
        if (done) break;
        const chunk = dec.decode(value, { stream: true });
        text += chunk;
        log(chunk, false);
        result = analyzeBootLog(text);
        onUpdate(result);
        if (result.state !== "waiting" && !ending) {
          ending = true; // a little longer for a backtrace, then stop
          clearTimeout(stopper);
          stopper = setTimeout(() => reader.cancel(), result.state === "ok" ? 0 : 1500);
        }
      }
    } finally {
      clearTimeout(stopper);
      reader.releaseLock();
    }
  } catch (e) {
    log(`! boot watch: ${e.message || e}`);
  } finally {
    try {
      await port.close();
    } catch {}
  }
  log("");
  return result;
}

function finish(state, title, body) {
  st.busy = false;
  $("progress").hidden = true;
  showResult(state, title, body);
  syncControls();
  render();
}

function progress(frac, text) {
  $("progress").hidden = false;
  $("progress").querySelector("i").style.width = `${Math.round(frac * 100)}%`;
  $("progress-text").textContent = text;
}

// ---- rendering ----------------------------------------------------------------------

function showResult(state, title, body = "") {
  const el = $("result");
  el.className = `banner ${state}`;
  el.replaceChildren(Object.assign(document.createElement("b"), { textContent: title }));
  if (body) el.append(Object.assign(document.createElement("p"), { textContent: body }));
  el.hidden = false;
}
const hideResult = () => ($("result").hidden = true);

function hint() {
  const d = st.dev;
  if (d && !d.connecting && d.name === "ESP32" && !st.touched.kind) {
    if (st.kind === "app") return ["CYD-Spotify is already on this board, so <b>Update app</b> is selected: it keeps Wi-Fi and settings."];
    if (d.app?.project === "cyd-spotify") return ["<b>Full install</b> is selected because this release's layout differs from the board's: Wi-Fi and settings will reset."];
  }
  return st.kind === "full"
    ? ["Writes bootloader, partitions and app. Wi-Fi, the Spotify login, settings and touch calibration reset; photos stay."]
    : ["Writes only the app. Works on boards already running CYD-Spotify."];
}

function render() {
  const groups = [
    ["Firmware", firmwareChecks()],
    ["Board", deviceChecks()],
    ["Install", st.installChecks],
  ];
  const list = $("checks");
  list.replaceChildren();
  for (const [name, items] of groups) {
    if (!items.length) continue;
    list.append(Object.assign(document.createElement("li"), { className: "group", textContent: name }));
    for (const c of items) {
      const li = document.createElement("li");
      li.className = c.s;
      li.innerHTML = `<span class="dot" aria-hidden="true"></span><div><b></b><small></small></div>`;
      li.querySelector("b").textContent = c.label;
      li.querySelector("small").textContent = c.detail || "";
      list.append(li);
    }
  }

  const h = $("hint");
  h.innerHTML = hint()[0];
  h.hidden = !st.versions.length;

  const connected = !!st.loader && !!st.dev && !st.dev.connecting;
  const blocked = [...firmwareChecks(), ...deviceChecks()].some((c) => c.s === "fail" || c.s === "run");
  $("connect").hidden = connected;
  $("connect").disabled = st.busy || !("serial" in navigator) || !st.versions.length;
  $("connect").textContent = st.busy && !connected ? "Connecting…" : st.installChecks.length ? "Connect again" : "Connect board";
  $("install").hidden = !connected;
  $("install").disabled = st.busy || blocked || !st.fw?.result?.ok;
  $("install").textContent = st.busy ? "Installing…" : `Install ${current()?.tag ?? ""}${st.kind === "app" ? " (update)" : ""}`;
  $("disconnect").hidden = !connected || st.busy;
}

// ---- wiring -------------------------------------------------------------------------

$("version").addEventListener("change", (e) => select({ version: e.target.value }));
for (const r of radios("board"))
  r.addEventListener("change", () => {
    st.touched.board = true;
    localStorage.setItem("board", r.value);
    select({ board: r.value });
  });
for (const r of radios("kind"))
  r.addEventListener("change", () => {
    st.touched.kind = true;
    select({ kind: r.value });
  });
$("connect").addEventListener("click", connect);
$("install").addEventListener("click", install);
$("disconnect").addEventListener("click", async () => {
  await closeLoader();
  st.dev = null;
  render();
});
addEventListener("beforeunload", (e) => {
  if (st.busy) e.preventDefault();
});

if (!("serial" in navigator)) $("unsupported").hidden = false;
else
  navigator.serial.addEventListener("disconnect", async (e) => {
    if (e.target !== st.port) return;
    const wasBusy = st.busy;
    await closeLoader();
    st.dev = null;
    st.busy = false;
    $("progress").hidden = true;
    if (wasBusy) showResult("fail", "Board unplugged", "Plug it back in and connect again. If it no longer starts, use Full install.");
    syncControls();
    render();
  });

syncControls();
render();
loadVersions();
