# CYD-Spotify guide

The [README](../README.md) gets you running. This page has the details.

## Using it

| Where | Action |
|---|---|
| Now Playing | Tap ⏮ ⏯ ⏭; drag the progress bar to seek; ♡ likes the song |
| ⋯ menu | 🔀 shuffle · 🔁 repeat (all → one → off) · 📱 devices & volume · ♫ library, and which device is playing. Tap outside or drag it down to close |
| Library | Switch tabs at the top; tap the active tab again to refresh; tap an item to play it |
| Devices | Volume slider and ± buttons; tap a device to move playback there |
| Settings (⚙ in the ⋯ menu) | Flip the screen 180° (for a case with the USB port on the other side), turn the web settings page on or off, and see the device's IP address |

After a short idle time (5 s to 1 min, 30 s by default) the **photo screensaver** starts, whether or not music is playing. Tap anywhere to go back to Now Playing.
(If you turn the screensaver off, the screen instead dims after 90 s when nothing is playing.)

## Photo screensaver & quiet hours

Open the device page and tap **Screen & photos**.

- **Photos.** Tap **Add photos** and pick (or drag in, or paste) any number of photos, in any size, shape or format your
  browser can open. Each is fitted to the screen for you: landscape photos fill it, portrait photos are shown whole over a
  blurred backdrop. Tap a photo to adjust it (drag, pinch or scroll to zoom, rotate, or switch between filling the screen and
  showing the whole photo), then **Upload**. The browser does the resizing and sends each one as a small JPEG.
  - HEIC photos from an iPhone are converted automatically when picked on the phone itself. On a computer whose browser
    can't open HEIC, the page tells you which files to save as JPEG first.
  - With a **microSD card** in the slot *at power-on*, photos go to `/photos` on the card. Use FAT32 (cards up to 32 GB);
    exFAT cards (64 GB and up, as shipped) aren't supported, and the device falls back to flash.
  - Without one, they're stored in the board's flash (about 1.5 MB, roughly 30–40 photos).
  - With no photos at all, the screensaver shows the clock and date on black.
  - Up to 200 photos. To delete one, tap its ×; if it's on screen right now, the slideshow moves on to the next photo.
- **Screensaver settings.** Choose how long to wait before it starts (5 s, 15 s, 30 s or 1 min) and how long each photo stays up (5 s to 10 min).
- **Clock.** Once the device has the time (over NTP), the clock and date sit in the bottom-left corner of every photo.
  Untick **Show the clock on photos** to hide them. Now Playing also shows the time, top right.
- **Music indicator.** While Spotify is playing, a card in the bottom-right corner shows the album art with
  moving equalizer bars next to it (just the bars if the art hasn't loaded). It disappears when playback pauses.
- **Quiet hours.** Set a range such as 23:00 → 07:00 and your time zone. During quiet hours the backlight and panel
  switch fully off. A tap wakes the screen as normal; after the same idle time as the screensaver it goes dark again instead of showing photos.
  Quiet hours also apply while the display is reconnecting or waiting for you to re-link Spotify (not in the setup hotspot,
  where the clock isn't set yet). When quiet hours end,
  the slideshow resumes. The device sets its clock over NTP; the page shows the device's current time so you can check the time zone.

### About "recommended stations"

Spotify has shut its recommendation, related-artist and editorial endpoints, and development-mode apps can't
read Spotify-made playlists. So the *For you* tab is built from what the API still provides:

- **Recently played contexts.** Daily Mixes, artist/song radios, Discover Weekly and so on show up here
  once you've played them anywhere. They're still *playable*; they're just labelled e.g. "Artist Mix · Made for you by Spotify"
  because their names can't be read.
- **On Repeat Mix.** Your 50 most played tracks of the last ~4 weeks, shuffled.
- **Top artists.** Starting an artist gives an endless mix of their catalogue, and Spotify's autoplay continues with similar music.
- **Liked Songs**, shuffled.

## The Spotify app

1. Go to <https://developer.spotify.com/dashboard> and click **Create app**.
2. Enter any name and description.
3. **Redirect URI**: add exactly `http://127.0.0.1:8888/callback`.
4. Under *Which API/SDKs are you planning to use?*, tick **Web API**, then save.
5. Open the app's **Settings** and copy the **Client ID**. You don't need the client secret.

> Development-mode apps allow up to 5 users. You're automatically one of them. To let someone else in your
> household use the display with *their* account, add their email under **User Management**.

## Linking your account

The display now shows a second QR code with its local address, such as `http://192.168.1.42/`
(`http://cyd-spotify.local/` also works on most devices). Open it on a phone or computer on the same Wi-Fi, then:

1. Tap **Log in with Spotify** and approve.
2. Spotify redirects to `http://127.0.0.1:8888/callback?code=…`, which **fails to load. That's expected.**
3. Copy that page's full address from the address bar, paste it into the device page, and tap **Finish**.

That's it. The refresh token is kept in flash, so you only do this once.

## Web page & maintenance

The device runs a small web page at its IP address and at `http://cyd-spotify.local/`. From it you can unlink
your account (after which you can change the Spotify app), and under **Device** recalibrate touch, restart, change Wi-Fi, or factory-reset.

You can switch the page off on the device (⋯ menu → ⚙ → **Web settings page**), for example on a shared network.
It still comes on while it's needed: in the setup hotspot and until Spotify is linked. Turn it back on from the same switch.

**Hardware shortcuts:** hold **BOOT** while powering on:
- ~1 s (anything under 6 s): recalibrate touch
- 6 s: factory reset (erases Wi-Fi, the Spotify link, calibration and all settings; photos are kept)

## Why not Spotify-Diy-Thing?

[witnessmenow/Spotify-Diy-Thing](https://github.com/witnessmenow/Spotify-Diy-Thing) registers an
`http://<device-ip>/callback` redirect URI. Since 2025 Spotify only accepts **HTTPS** redirect URIs, or
**loopback** ones (`http://127.0.0.1:PORT/...`), so you can't finish its setup. CYD-Spotify uses a loopback
redirect with PKCE, and the device page walks you through a single copy-and-paste step.
(Want no copy and paste at all? See [Optional: one-tap login](#optional-one-tap-login).)

## Optional: one-tap login

Spotify accepts any **HTTPS** redirect URI. [`docs/callback.html`](callback.html) is a tiny static page
that forwards the login result to the display on your LAN. It's published with the web flasher at
`https://tomerhh.github.io/CYD-Spotify/callback.html`, or host your own copy on any HTTPS static host.
Register its URL as an extra Redirect URI in the Spotify dashboard,
and enter the same URL under **Advanced: redirect URI** on the device page. Logging in then brings you straight back
to the display. The page holds no secrets: the code it forwards can't be used without the PKCE verifier,
which never leaves the device.

## Troubleshooting

| Symptom | Fix |
|---|---|
| White screen or inverted colours | Flash the other board's firmware (`cyd` ↔ `cyd2usb`) |
| The web flasher can't connect | Use Chrome or Edge; close anything else using the port (Arduino IDE, `pio device monitor`); try another USB cable (some are charge-only); hold **BOOT**, tap **RST**, release **BOOT**, then connect |
| No serial port in the flasher's list | Install the [CH340 driver](https://www.wch-ic.com/downloads/CH341SER_EXE.html) (Windows) and use a data cable |
| The page at the device's IP doesn't load | It may be switched off: ⋯ menu → ⚙ → **Web settings page** |
| Upside down in your case | ⋯ menu → ⚙ → **Flip screen** |
| Taps land in the wrong place | Hold BOOT for ~1 s at power-on, or use *Recalibrate touch* on the web page |
| "No active Spotify device" | Open Spotify on a phone, computer or speaker once; afterwards the display can wake it |
| "Spotify: Check settings on developer.spotify.com/dashboard…" (403) | The account isn't allowed in your development-mode app: add its email under **User Management** in the dashboard |
| Photos don't show up / "no storage available" | Insert the SD card before powering on (hot-plug isn't detected); only FAT32 cards work, exFAT cards are ignored and photos go to flash |
| Setup hotspot appears after a power cut | The saved Wi-Fi wasn't reachable at boot. The device retries it every minute and restarts once it's back; or join the hotspot and pick a network |
| Quiet hours never start | Check the time zone and *Device time* on the Screen & photos page; the clock needs internet access (NTP) |
| "Spotify Premium is required" | Player control needs Premium (and so does the owner of a dev-mode app) |
| `INVALID_CLIENT: Invalid redirect URI` | The dashboard's Redirect URI must match the device's exactly (default `http://127.0.0.1:8888/callback`) |
| Linking failed / `invalid_grant` | Codes expire within minutes and work once. Tap *Log in* again and paste the new address |

> **Updating:** in the [web flasher](https://tomerhh.github.io/CYD-Spotify/) choose **Update app** (it does so by itself when
> CYD-Spotify is already installed and the release's partition layout matches the board's). That writes the `-app.bin` at `0x10000`,
> like `pio run -t upload`: your Wi-Fi, Spotify link and settings are kept. **Full install** writes the `-full.bin` at `0x0`: it also
> covers the settings area, so you set up Wi-Fi and Spotify again (touch calibration too). Photos stored in flash are kept either way.

Serial logs are at 115200 baud (`pio device monitor`). The log always shows free memory at each stage and any album-art failures.
For more detail, build with `-DCORE_DEBUG_LEVEL=3` in `platformio.ini`: that adds Spotify API errors, JSON parse failures and the like.

## Building from source

```bash
git clone https://github.com/ToMeRhh/CYD-Spotify.git
cd CYD-Spotify
pio run -e cyd -t upload      # classic CYD (ILI9341)
# pio run -e cyd2usb -t upload  # 2-USB variant (ST7789); use this if colours look inverted
```

The first build takes up to ~10 minutes: Arduino-ESP32 is compiled together with ESP-IDF from source
(see *Why ESP-IDF* below). Later builds only recompile what changed.

`pio run -e cyd` writes `.pio/build/cyd/firmware.factory.bin` (the `-full.bin` of a release, flashed at `0x0`)
and `firmware.bin` (the `-app.bin`, flashed at `0x10000`).

### Making a release

Push a version tag and the **Release** workflow does the rest:

```bash
git tag v1.1.0 && git push origin v1.1.0   # v1.1.0-rc1 and the like become pre-releases
```

It builds both boards from scratch, with the tag as the app's version (the `CYD_VERSION` variable in `CMakeLists.txt`;
local builds use `git describe` from when PlatformIO last configured the build). It then checks the images with the web flasher's tests
and publishes the release with the four `.bin` files, `SHA256SUMS.txt` and `THIRD-PARTY-LICENSES.txt`
(the licences of everything linked into the firmware, collected by `tools/collect_licenses.py` from the build's link map;
it fails the release if something linked has no licence entry, so add one there when you add a library). Finally it starts the **Web flasher** workflow,
so the new version appears in the flasher. Running **Release** by hand with an existing tag rebuilds that release's files.

## Development

To see UI changes without flashing the board, draw the screens on your computer:

```bash
pio run -e cyd          # once, so PlatformIO downloads LVGL
tools/sim/sim.sh render # build the native renderer and draw the Now Playing scenarios
```

The images land in `tools/sim/out/`. `tools/sim/sim.sh test` runs the UI unit tests. It needs only gcc/g++.

The README screenshots come from the same renderer: `tools/sim/sim.sh shots && python3 tools/readme/make_images.py`
draws every screen with made-up music. The photo at the top is real (`docs/img/photo.jpg`).
`python3 tools/readme/render_desk.py` ray-marches a rendered desk scene into `docs/img/desk.jpg`, if you'd rather have a render
than a photo; that file isn't kept in the repo (numpy and Pillow; a few minutes, or `--preview` for a quick look).

### The web flasher

[`flasher/`](../flasher) is a static page built on [esptool-js](https://github.com/espressif/esptool-js).
The **Web flasher** workflow publishes it to GitHub Pages together with every release's firmware, whenever
`flasher/` changes on `main` or a release is published, edited or deleted. (Release downloads can't be fetched
cross-origin, so the files are copied into the site.)

Before writing, it checks the download's SHA-256 against the release, walks each ESP image (segments, checksum,
appended SHA-256, chip type), the partition table's MD5, and that the app fits its partition. Then it checks the board:
the chip is a dual-core ESP32 with enough flash, and, for **Update app**, that CYD-Spotify is installed and its partition layout
matches the release's. A released build on the board is recognised by its ELF hash, which also preselects the board.
It talks to the stub at 921600 baud. A failed connection is retried at once at 115200, and after a failed write the next
connection uses 115200. Add `?trace` to the page's URL
to get esptool-js's serial trace in the log when something fails.
esptool-js compares the flash MD5 after writing. Then the page resets the board and reads its serial log until the app reports
its UI is up, or a crash, boot loop or brownout shows. That's the `[mem] ui` line in `setup()`: keep it, or update `analyzeBootLog`
in `flasher/image.js`.

To try it locally:

To check real firmware too, copy a build into `dist/` under the release names, as the Release workflow does:
`.pio/build/cyd/firmware.factory.bin` → `dist/cyd-spotify-cyd-full.bin` and `firmware.bin` → `dist/cyd-spotify-cyd-app.bin`.

```bash
cd flasher && npm ci && npm test        # esptool-js, then the image checks (also of any files in ../dist; FIRMWARE_DIR overrides)
python3 build_site.py --out _site --local ../dist && python3 -m http.server -d _site 8000
```

Then open `http://localhost:8000` (Web Serial needs `localhost` or HTTPS). Without `--local`, the script downloads every
release with `gh`. To turn the site on, set **Settings → Pages → Source** to **GitHub Actions** (Pages needs a public repository
on GitHub's free plan).

## How it works

```
core 1  Arduino loop ── LVGL 9 ── LovyanGFX (ILI9341/ST7789 + XPT2046)
          │           └─ screensaver: photos (SD / LittleFS) drawn straight to the panel
          ▲ versioned shared model (mutex)        │ command queue
          │                                       ▼
core 0  net task ── Wi-Fi / mDNS / web portal ── Spotify Web API (TLS keep-alive)
                                             └── i.scdn.co album art (plain HTTP) → JPEG decode → dominant colour
```

- `src/https_client.*`: a small HTTP/1.1 client with keep-alive and chunked decoding. JSON is parsed as it
  streams, through ArduinoJson filters, so large responses never sit in RAM. TLS is checked against the Mozilla CA bundle built into ESP-IDF.
  Album art is fetched from Spotify's image CDN over plain HTTP and decoded as it arrives, into one buffer
  reserved for the first cover and then kept: a second TLS session would cost ~40 KB of the ~100 KB this chip has free, and a
  5 s handshake per cover. The images are public; your Spotify token never goes over plain HTTP.
- **Why ESP-IDF.** The firmware is Arduino code, but it is built as an ESP-IDF project with Arduino-ESP32
  as a component (`framework = arduino, espidf`), configured by `sdkconfig.defaults`. Arduino's prebuilt
  libraries keep two 16 KB mbedTLS record buffers for the life of every TLS connection (~42 KB), and this
  board has no PSRAM. Building from source turns on mbedTLS dynamic buffers, which size them per record and
  free them between records (~22 KB per handshake per ESP-IDF's measurements, much less while idle).
  It also leaves out Bluetooth and PSRAM support. To change a setting, edit `sdkconfig.defaults` and delete
  `sdkconfig.cyd*` so the next build re-reads it.
- `src/spotify.*`: PKCE auth, token refresh (rotating refresh tokens are saved), player and library calls.
  It uses the endpoints that still work after Spotify's February 2026 changes: `/me/library` to like and check songs, plus
  `/me/player/*`, `/me/playlists`, `/me/albums`, `/me/top/*` and `/me/player/recently-played`.
- `src/net.cpp`: polling every 2 s (8 s while dimmed or showing the screensaver, and early at the end of a track), optimistic UI updates,
  device fallback when nothing is active, and rate-limit back-off.
- `src/ui/*`: the LVGL screens (Now Playing, Library, Devices, Settings, Setup).
- `src/screensaver.cpp`: slideshow, music indicator and quiet hours. A 320×240 frame buffer won't fit in RAM, so while
  it runs LVGL is paused and JPEGs are streamed from storage straight to the panel.
- `src/photos.cpp`, `src/portal_display.cpp`: photo storage and the *Screen & photos* page. The ESP32 has two general-purpose
  SPI buses and the CYD wires display, touch and SD card to three different sets of pins, so touch (XPT2046) is read with
  bit-banged SPI, the same approach the CYD community repo recommends (XPT2046_Bitbang).
- `src/fonts/*`: generated by `tools/gen_fonts.sh` (Inter + Noto Sans Hebrew + Material Icons Round; the screensaver
  clock's `font_clock.h` comes from Inter via `tools/gen_clock_font.py`).

## Credits & licences

- Code: MIT (see [`LICENSE`](../LICENSE)).
- [Inter](https://rsms.me/inter/) and [Noto Sans Hebrew](https://fonts.google.com/noto/specimen/Noto+Sans+Hebrew): SIL Open Font License 1.1.
- [Material Icons](https://github.com/google/material-design-icons): Apache License 2.0.
- The full texts of the font licences are in [`licenses/`](../licenses).
- [LVGL](https://lvgl.io) (MIT), [LovyanGFX](https://github.com/lovyan03/LovyanGFX) (FreeBSD), [ArduinoJson](https://arduinojson.org) (MIT).
- [Arduino-ESP32](https://github.com/espressif/arduino-esp32) (LGPL-2.1) and [ESP-IDF](https://github.com/espressif/esp-idf) (Apache-2.0,
  with lwIP, Mbed TLS, FreeRTOS and other components under their own licences) are built into the firmware.
- Each release's `THIRD-PARTY-LICENSES.txt` (also linked from the web flasher) has the full licence texts of everything
  built into that firmware. Arduino-ESP32 is LGPL: to rebuild with a modified copy, build this repository's source at the release's tag.
- The web flasher uses [esptool-js](https://github.com/espressif/esptool-js) (Apache-2.0); its licence is served with the page.

Not affiliated with or endorsed by Spotify.
