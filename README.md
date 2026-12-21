<p align="center"><img src="docs/img/logo.svg" alt="CYD-Spotify" width="560"></p>

<p align="center">
A Spotify remote with album art for the <b>ESP32-2432S028 "Cheap Yellow Display"</b>, a ~$15 board with a 2.8" touch screen.<br>
It talks to the Spotify Web API on its own over Wi-Fi: no PC app, no bridge, no secrets in the firmware.
</p>

<p align="center"><img src="docs/img/photo.jpg" alt="CYD-Spotify in a 3D-printed case on a desk, playing People Are Strange by The Doors" width="100%"></p>

## Features

- **Now Playing**: album art, an album-tinted background, seek bar, play/pause, skip and like, with the time in the corner.
- **Library & devices**: your mixes, playlists, albums and artists; move playback to any Spotify Connect device and set its volume.
- **Photo screensaver**: upload photos from your phone; a large clock with the date and a small album-art card showing what's playing sit on top. Quiet hours turn the screen off at night.
- **Set up from your phone**: scan a QR code, pick your Wi-Fi, log in to Spotify. Secure PKCE login with no client secret.
- **On-device settings**: flip the screen 180°, see the IP, turn the web settings page on or off.

<table>
  <tr>
    <td><img src="docs/img/screen-now.png" alt="Now Playing"></td>
    <td><img src="docs/img/screen-menu.png" alt="Menu with shuffle, repeat, devices and library"></td>
    <td><img src="docs/img/screen-library.png" alt="Library"></td>
  </tr>
  <tr>
    <td><img src="docs/img/screen-devices.png" alt="Spotify Connect devices and volume"></td>
    <td><img src="docs/img/screen-settings.png" alt="Settings"></td>
    <td><img src="docs/img/screen-setup.png" alt="First-time setup with a QR code"></td>
  </tr>
</table>

## Setup

You need a **CYD** (ESP32-2432S028R, classic or the 2-USB variant), **Spotify Premium**, and **Chrome or Edge** on a computer.

**1. Create a Spotify app.** On the [Spotify developer dashboard](https://developer.spotify.com/dashboard), click **Create app**, add
the Redirect URI `http://127.0.0.1:8888/callback`, tick **Web API** and save. Copy the **Client ID** (you don't need the secret).

**2. Install the firmware from your browser.** Plug the board in and open the
**[CYD-Spotify web flasher](https://tomerhh.github.io/CYD-Spotify/)** in Chrome or Edge. Pick your board
(*Classic*: one micro-USB port; *2-USB*: micro-USB and USB-C), click **Connect board**, choose its serial port, then **Install**.
The flasher checks the firmware and the board before writing, and watches the board start afterwards.

**3. Calibrate and connect.** Tap the four arrows on screen. Then scan the QR code to join the **CYD-Spotify** hotspot,
pick your Wi-Fi (2.4 GHz), paste the Client ID and save.

**4. Link your account.** Scan the next QR code (it opens the device's IP address; `http://cyd-spotify.local/` works too), tap **Log in with Spotify**
and approve. The browser lands on a `127.0.0.1` page that doesn't load: **that's expected**. Copy its full address,
paste it into the device page and tap **Finish**. Done.

> **Updating later?** Open the flasher again: it recognises CYD-Spotify on the board and picks **Update app**,
> which keeps your Wi-Fi, Spotify link and settings.
>
> **Colours inverted or a white screen?** Install the other board's build.
>
> **Rather do it by hand?** The files are on [Releases](../../releases/latest) (`-full.bin` at `0x0`, `-app.bin` at `0x10000`),
> or build it with [PlatformIO](https://platformio.org/): `pio run -e cyd -t upload` (or `-e cyd2usb`).

## Using it

Tap **⋯** on Now Playing for shuffle, repeat, devices and your library; the **⚙** in its corner opens Settings.
The device's web page (its IP, or `http://cyd-spotify.local/`) has photos, the screensaver, quiet hours and maintenance.

More in the **[guide](docs/guide.md)**: the photo screensaver, quiet hours, troubleshooting, one-tap login, and how it works.

## Credits

MIT licensed; the fonts keep their own licences (see [`licenses/`](licenses)), and each release's `THIRD-PARTY-LICENSES.txt` covers everything built into the firmware. Built with [LVGL](https://lvgl.io), [LovyanGFX](https://github.com/lovyan03/LovyanGFX) and [ArduinoJson](https://arduinojson.org);
[Inter](https://rsms.me/inter/), [Noto Sans Hebrew](https://fonts.google.com/noto/specimen/Noto+Sans+Hebrew) and [Material Icons](https://github.com/google/material-design-icons).
The screenshots are rendered from the firmware's own UI (`tools/sim`, `tools/readme`) with made-up songs and cover art; the photo at the top is real.
Not affiliated with or endorsed by Spotify.
