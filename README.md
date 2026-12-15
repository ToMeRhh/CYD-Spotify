# CYD-Spotify

A Spotify remote with album art for the **ESP32-2432S028 "Cheap Yellow Display"** (CYD).
It runs on the board on its own: Wi-Fi straight to the Spotify Web API, with no PC app or bridge.

- **Now Playing**: album art, an album-tinted background, title and artist, a seek bar, and play/pause, previous and next.
- **Quick toggles**: shuffle, repeat (off, all, one), like/unlike, and device picker with volume.
- **Library**: *For you* (Liked Songs, an "On Repeat" mix of your top tracks, the mixes, radios, playlists, albums and artists you played recently, and your top artists), *Playlists* and *Albums*. Tap one to play it.
- **Spotify Connect**: move playback to any of your devices. If nothing is playing, it wakes the device you last used.
- **Setup from your phone**: scan a QR code to join the setup hotspot, then scan another to link your account. No passwords or tokens are compiled into the firmware.
- **Modern auth**: Authorization Code with PKCE. There's no client secret on the device, and redirect URIs follow Spotify's 2025 rules.
- **Photo screensaver**: upload photos from your phone (cropped to the screen in the browser). They're stored on the SD card, or in flash if there's no card. While music plays, a small album-art card with moving equalizer bars sits in the bottom-right corner.
- **Quiet hours**: the screen turns fully off at night (for example 23:00–07:00), in your time zone via NTP. A tap still wakes it.
- Inter typeface with Latin-extended and Hebrew glyphs (RTL aware) and Material Icons.

```
┌───────────────────────────────────────────┐
│ ┌──────────────┐  🔈 Living Room          │
│ │              │  Song Title That         │
│ │  album art   │  Wraps To Two Lines      │
│ │   150×150    │  Artist Name             │
│ │              │                          │
│ │              │    ⏮    ( ▶ )    ⏭       │
│ └──────────────┘                          │
│ ━━━━━━━━━━━━━━━━━━━━━━━━━━━━──────────────│
│ 1:42                                -2:13 │
│   🔀       🔁       ♡       📱       ♫     │
└───────────────────────────────────────────┘
```

## Why not Spotify-Diy-Thing?

[witnessmenow/Spotify-Diy-Thing](https://github.com/witnessmenow/Spotify-Diy-Thing) registers an
`http://<device-ip>/callback` redirect URI. Since 2025 Spotify only accepts **HTTPS** redirect URIs, or
**loopback** ones (`http://127.0.0.1:PORT/...`), so you can't finish its setup. CYD-Spotify uses a loopback
redirect with PKCE, and the device page walks you through a single copy-and-paste step.
(Want no copy and paste at all? See [Optional: one-tap login](#optional-one-tap-login).)

## What you need

- An ESP32-2432S028R ("CYD"). Both the classic one (micro-USB only) and the newer variant with two USB ports work.
- **Spotify Premium.** The Web API's player controls need it, and since February 2026 so does a development-mode app.
- [PlatformIO](https://platformio.org/) (VS Code extension or CLI).

## 1. Create a Spotify app (2 minutes)

1. Go to <https://developer.spotify.com/dashboard> and click **Create app**.
2. Enter any name and description.
3. **Redirect URI**: add exactly `http://127.0.0.1:8888/callback`.
4. Under *Which API/SDKs are you planning to use?*, tick **Web API**, then save.
5. Open the app's **Settings** and copy the **Client ID**. You don't need the client secret.

> Development-mode apps allow up to 5 users. You're automatically one of them. To let someone else in your
> household use the display with *their* account, add their email under **User Management**.

## 2. Flash the firmware

```bash
git clone https://github.com/ToMeRhh/CYD-Spotify.git
cd CYD-Spotify
pio run -e cyd -t upload      # classic CYD (ILI9341)
# pio run -e cyd2usb -t upload  # 2-USB variant (ST7789); use this if colours look inverted
```

The first build takes a few minutes: Arduino-ESP32 is compiled together with ESP-IDF from source
(see *Why ESP-IDF* below). Later builds only recompile what changed.

On first boot the screen asks you to **tap four arrows** to calibrate touch.

## 3. Connect to Wi-Fi

The display shows a QR code. Scan it to join the **CYD-Spotify** hotspot. A setup page opens; if it
doesn't, browse to `192.168.4.1`. Pick your Wi-Fi (2.4 GHz), paste the **Client ID**, and save. The display restarts.

## 4. Link your Spotify account

The display now shows a second QR code with its local address, such as `http://192.168.1.42/` or
`http://cyd-spotify.local/`. Open it on a phone or computer on the same Wi-Fi, then:

1. Tap **Log in with Spotify** and approve.
2. Spotify redirects to `http://127.0.0.1:8888/callback?code=…`, which **fails to load. That's expected.**
3. Copy that page's full address from the address bar, paste it into the device page, and tap **Finish**.

That's it. The refresh token is kept in flash, so you only do this once.

## Using it

| Where | Action |
|---|---|
| Now Playing | Tap ⏮ ⏯ ⏭; drag the progress bar to seek; ♡ likes the song |
| ⋯ menu | 🔀 shuffle · 🔁 repeat (all → one → off) · 📱 devices & volume · ♫ library, and which device is playing. Tap outside or drag it down to close |
| Library | Switch tabs at the top; tap the active tab again to refresh; tap an item to play it |
| Devices | Volume slider and ± buttons; tap a device to move playback there |

After a few minutes without touches the **photo screensaver** starts, whether or not music is playing. Tap anywhere to go back to Now Playing.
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
  - With no photos at all, the screensaver shows a clock that moves to a new spot every minute.
  - Up to 200 photos. To delete one, tap its ×; if it's on screen right now, the slideshow moves on to the next photo.
- **Screensaver settings.** Choose how long to wait before it starts (30 s to 30 min) and how long each photo stays up (5 s to 10 min).
- **Music indicator.** While Spotify is playing, a card in the bottom-right corner shows the album art with
  moving equalizer bars next to it (just the bars if the art hasn't loaded). It disappears when playback pauses.
- **Quiet hours.** Set a range such as 23:00 → 07:00 and your time zone. During quiet hours the backlight and panel
  switch fully off. A tap wakes the screen as normal; after the same idle time as the screensaver it goes dark again instead of showing photos.
  Quiet hours also apply while the display is waiting for Wi-Fi or for you to re-link Spotify. When quiet hours end,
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

## Web page & maintenance

The device runs a small web page at its IP address and at `http://cyd-spotify.local/`. From it you can unlink
your account, change the Spotify app, recalibrate touch, change Wi-Fi, or factory-reset.

**Hardware shortcuts:** hold **BOOT** while powering on:
- ~1 s: recalibrate touch
- 6 s: factory reset (erases Wi-Fi, Spotify link and calibration)

## Optional: one-tap login

Spotify accepts any **HTTPS** redirect URI. [`docs/callback.html`](docs/callback.html) is a tiny static page
that forwards the login result to the display on your LAN. Host it on any HTTPS static host
(GitHub Pages, Cloudflare Pages, Netlify, and so on), register its URL as an extra Redirect URI in the Spotify dashboard,
and enter the same URL under **Advanced: redirect URI** on the device page. Logging in then brings you straight back
to the display. The page holds no secrets: the code it forwards can't be used without the PKCE verifier,
which never leaves the device.

## Troubleshooting

| Symptom | Fix |
|---|---|
| White screen or inverted colours | Flash the other environment (`cyd` ↔ `cyd2usb`) |
| Taps land in the wrong place | Hold BOOT for ~1 s at power-on, or use *Recalibrate touch* on the web page |
| "No active Spotify device" | Open Spotify on a phone, computer or speaker once; afterwards the display can wake it |
| "Spotify: Check settings on developer.spotify.com/dashboard…" (403) | The account isn't allowed in your development-mode app: add its email under **User Management** in the dashboard |
| Photos don't show up / "no storage available" | Insert the SD card before powering on (hot-plug isn't detected); FAT32-formatted cards work best |
| Quiet hours never start | Check the time zone and *Device time* on the Screen & photos page; the clock needs internet access (NTP) |
| "Spotify Premium is required" | Player control needs Premium (and so does the owner of a dev-mode app) |
| `INVALID_CLIENT: Invalid redirect URI` | The dashboard's Redirect URI must match the device's exactly (default `http://127.0.0.1:8888/callback`) |
| Linking failed / `invalid_grant` | Codes expire within minutes and work once. Tap *Log in* again and paste the new address |

> **Upgrading from an earlier build:** the partition table changed (a photo area was added). Flash over USB as usual;
> your Wi-Fi, Spotify link and settings are kept.

Serial logs are at 115200 baud (`pio device monitor`). For more detail, build with `-DCORE_DEBUG_LEVEL=3` in `platformio.ini`; the log then shows free heap after linking and any album-art failures.

## Development

To see UI changes without flashing the board, draw the screens on your computer:

```bash
pio run -e cyd          # once, so PlatformIO downloads LVGL
tools/sim/sim.sh render # build the native renderer and draw the Now Playing scenarios
```

The images land in `tools/sim/out/`. `tools/sim/sim.sh test` runs the UI unit tests. It needs only gcc/g++.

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
  It uses the post-February-2026 endpoints (`/me/library`, `/playlists/{id}/items` and so on).
- `src/net.cpp`: polling every 2 s (8 s when dimmed, and early at the end of a track), optimistic UI updates,
  device fallback when nothing is active, and rate-limit back-off.
- `src/ui/*`: the LVGL screens (Now Playing, Library, Devices, Setup).
- `src/screensaver.cpp`: slideshow, music indicator and quiet hours. A 320×240 frame buffer won't fit in RAM, so while
  it runs LVGL is paused and JPEGs are streamed from storage straight to the panel.
- `src/photos.cpp`, `src/portal_display.cpp`: photo storage and the *Screen & photos* page. The ESP32 has two general-purpose
  SPI buses and the CYD wires display, touch and SD card to three different sets of pins, so touch (XPT2046) is read with
  bit-banged SPI, the same approach the CYD community repo recommends (XPT2046_Bitbang).
- `src/fonts/*`: generated by `tools/gen_fonts.sh` (Inter + Noto Sans Hebrew + Material Icons Round).

## Credits & licences

- Code: MIT (see `LICENSE`).
- [Inter](https://rsms.me/inter/) and [Noto Sans Hebrew](https://fonts.google.com/noto/specimen/Noto+Sans+Hebrew): SIL Open Font License 1.1.
- [Material Icons](https://github.com/google/material-design-icons): Apache License 2.0.
- [LVGL](https://lvgl.io) (MIT), [LovyanGFX](https://github.com/lovyan03/LovyanGFX) (FreeBSD), [ArduinoJson](https://arduinojson.org) (MIT).

Not affiliated with or endorsed by Spotify.
