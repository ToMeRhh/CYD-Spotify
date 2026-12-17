#!/usr/bin/env python3
"""Writes the licence notices for a firmware build: every third-party component linked into it.

    python3 tools/collect_licenses.py --env cyd --out dist/THIRD-PARTY-LICENSES.txt [--tag v1.2.0]

Run it after `pio run -e <env>`. It reads the build's link map to see what was linked, and takes
each licence from the sources that build used (ESP-IDF, Arduino-ESP32, the PlatformIO libraries
and the ESP-IDF managed components), so the notices match the versions in the .bin files.
It stops with an error if the map shows code that no entry below covers: add an entry for it.
"""
import argparse
import hashlib
import json
import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
REPO_URL = "https://github.com/ToMeRhh/CYD-Spotify"


def read(p):
    return Path(p).read_text(encoding="utf-8", errors="replace").strip("\n")


def comment_block(path, start, end):
    """The lines of a source file's header comment from the one matching `start` to `end`."""
    lines = read(path).splitlines()
    i = next(n for n, l in enumerate(lines) if re.search(start, l))
    j = next(n for n in range(i, len(lines)) if re.search(end, lines[n]))
    return "\n".join(lines[i : j + 1])


def version_of(d):
    # version.txt first: ESP-IDF's package.json holds PlatformIO's own number for the package.
    for name, pat in (("version.txt", r"^(\S+)"), ("library.json", r'"version"\s*:\s*"([^"]+)"'),
                      ("package.json", r'"version"\s*:\s*"([^"]+)"'), ("idf_component.yml", r"^version:\s*['\"]?([^'\"\s]+)")):
        f = Path(d) / name
        if f.exists():
            m = re.search(pat, read(f), re.M)
            if m:
                return m.group(1)
    return ""


def linked_inputs(map_file):
    """Archives and object files that put at least one byte into the image."""
    text = map_file.read_text(errors="replace")
    text = text[text.find("Linker script and memory map"):]
    found = set()
    for m in re.finditer(r"\s0x[0-9a-f]+\s+0x([0-9a-f]+)\s+(\S+?\.(?:a|o|obj))(?:\(|\s)", text):
        if int(m.group(1), 16):
            found.add(os.path.normpath(m.group(2)))
    # Linker-generated stubs (e.g. ".text.o") aren't code from anywhere.
    return sorted(f for f in found if not re.fullmatch(r"\.\w+\.o", f))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--env", required=True)
    ap.add_argument("--out", required=True, type=Path)
    ap.add_argument("--tag", default="", help="release tag, for the link to this build's source")
    a = ap.parse_args()

    build = ROOT / ".pio/build" / a.env
    libdeps = ROOT / ".pio/libdeps" / a.env
    managed = ROOT / "managed_components"
    pkgs = Path(os.environ.get("PLATFORMIO_CORE_DIR", Path.home() / ".platformio")) / "packages"
    idf, arduino = pkgs / "framework-espidf", pkgs / "framework-arduinoespressif32"
    comps = idf / "components"
    inputs = linked_inputs(build / "firmware.map")

    idf_ver, ard_ver = version_of(idf), version_of(arduino)
    ard_libs = "|".join(sorted(p.name for p in (arduino / "libraries").iterdir() if p.is_dir()))
    source = f"{REPO_URL}/tree/{a.tag}" if a.tag else REPO_URL

    # name, version, licence, url, licence texts [(title, text)], what it covers (regex on linked paths)
    E = []
    def add(name, ver, lic, url, texts, match=None):
        E.append({"name": name, "version": ver, "license": lic, "url": url, "texts": texts, "match": match})

    add("CYD-Spotify", a.tag, "MIT", source, [("LICENSE", read(ROOT / "LICENSE"))], r"(^|/)src/")
    add("Inter (UI and clock fonts)", "4.1", "SIL Open Font License 1.1", "https://rsms.me/inter/",
        [("licenses/Inter-OFL-1.1.txt", read(ROOT / "licenses/Inter-OFL-1.1.txt"))])
    add("Noto Sans Hebrew (UI fonts)", "", "SIL Open Font License 1.1", "https://fonts.google.com/noto/specimen/Noto+Sans+Hebrew",
        [("licenses/NotoSansHebrew-OFL-1.1.txt", read(ROOT / "licenses/NotoSansHebrew-OFL-1.1.txt"))])
    add("Material Icons Round (icon fonts)", "", "Apache License 2.0", "https://github.com/google/material-design-icons",
        [("licenses/MaterialIcons-Apache-2.0.txt", read(ROOT / "licenses/MaterialIcons-Apache-2.0.txt"))])

    add("LVGL", version_of(libdeps / "lvgl"), "MIT", "https://lvgl.io",
        [("LICENCE.txt", read(libdeps / "lvgl/LICENCE.txt"))], r"/lvgl/(?!src/libs/qrcode/|libs/qrcode/)")
    add("QR Code generator library (bundled with LVGL)", "", "MIT", "https://www.nayuki.io/page/qr-code-generator-library",
        [("qrcodegen.c", comment_block(libdeps / "lvgl/src/libs/qrcode/qrcodegen.c", r"QR Code generator", r"\*/"))],
        r"/lvgl/(src/)?libs/qrcode/")
    add("LovyanGFX (with code from Adafruit GFX, Adafruit ILI9341 and TFT_eSPI)", version_of(libdeps / "LovyanGFX"),
        "FreeBSD (BSD-2-Clause), BSD, MIT", "https://github.com/lovyan03/LovyanGFX",
        [("license.txt", read(libdeps / "LovyanGFX/license.txt"))], r"/LovyanGFX/(?!.*tjpgd)")
    add("TJpgDec (bundled with LovyanGFX)", "R0.01c", "TJpgDec licence (permissive)", "http://elm-chan.org/fsw/tjpgd/",
        [("lgfx_tjpgd.c", comment_block(libdeps / "LovyanGFX/src/lgfx/utility/lgfx_tjpgd.c", r"TJpgDec", r"Redistributions of source"))],
        r"/LovyanGFX/.*tjpgd")
    add("ArduinoJson (header-only, compiled into CYD-Spotify's own code)", version_of(libdeps / "ArduinoJson"), "MIT",
        "https://arduinojson.org", [("LICENSE.txt", read(libdeps / "ArduinoJson/LICENSE.txt"))])

    add("Arduino-ESP32 (core and its WiFi, Network, WebServer, FS, SD, LittleFS, Preferences and other libraries)",
        ard_ver, "GNU LGPL 2.1", f"https://github.com/espressif/arduino-esp32/tree/{ard_ver}",
        [("licenses/Arduino-ESP32-LGPL-2.1.txt", read(ROOT / "licenses/Arduino-ESP32-LGPL-2.1.txt"))],
        rf"framework-arduinoespressif32|/lib[0-9a-f]{{3}}/({ard_libs})/")

    add("ESP-IDF", idf_ver, "Apache License 2.0", f"https://github.com/espressif/esp-idf/tree/v{idf_ver}",
        [("LICENSE", read(idf / "LICENSE"))],
        r"(/esp-idf/(?!framework-arduino)(?!\w+__)[\w.-]+/.*\.a$)|framework-espidf/components/")
    add("Espressif Wi-Fi, PHY and coexistence libraries (binary, part of ESP-IDF)", idf_ver, "Apache License 2.0",
        "https://github.com/espressif/esp32-wifi-lib",
        [("esp_wifi/lib/LICENSE", read(comps / "esp_wifi/lib/LICENSE")), ("esp_phy/lib/LICENSE", read(comps / "esp_phy/lib/LICENSE")),
         ("esp_coex/lib/LICENSE", read(comps / "esp_coex/lib/LICENSE"))],
        r"/(esp_wifi|esp_phy|esp_coex)/")
    add("lwIP (part of ESP-IDF)", "", "BSD-3-Clause", "https://savannah.nongnu.org/projects/lwip/",
        [("COPYING", read(comps / "lwip/lwip/COPYING"))], r"/liblwip\.a$")
    add("Mbed TLS (part of ESP-IDF)", "", "Apache License 2.0 (dual-licensed Apache-2.0 OR GPL-2.0-or-later)", "https://github.com/Mbed-TLS/mbedtls",
        [("LICENSE", read(comps / "mbedtls/mbedtls/LICENSE"))], r"/libmbed\w+\.a$")
    add("FreeRTOS kernel (part of ESP-IDF)", "", "MIT", "https://www.freertos.org",
        [("LICENSE.md", read(comps / "freertos/FreeRTOS-Kernel/LICENSE.md"))], r"/libfreertos\.a$")
    add("wpa_supplicant (part of ESP-IDF)", "", "BSD-3-Clause", "https://w1.fi/wpa_supplicant/",
        [("COPYING", read(comps / "wpa_supplicant/COPYING"))], r"/libwpa_supplicant\.a$")
    add("FatFs (part of ESP-IDF)", "", "FatFs licence (BSD-1-Clause)", "http://elm-chan.org/fsw/ff/",
        [("00readme.txt", read(comps / "fatfs/src/00readme.txt"))], r"/libfatfs\.a$")
    add("cJSON (part of ESP-IDF)", "", "MIT", "https://github.com/DaveGamble/cJSON",
        [("LICENSE", read(comps / "json/cJSON/LICENSE"))], r"/libjson\.a$")
    add("protobuf-c (part of ESP-IDF, used by protocomm)", "", "BSD-2-Clause", "https://github.com/protobuf-c/protobuf-c",
        [("LICENSE", read(comps / "protobuf-c/protobuf-c/LICENSE"))], r"/libprotocomm\.a$")
    add("Xtensa HAL (part of ESP-IDF)", "", "MIT", "https://github.com/espressif/esp-idf/tree/master/components/xtensa",
        [("xtensa/hal.h", comment_block(comps / "xtensa/include/xtensa/hal.h", r"Copyright \(c\)", r"SOFTWARE\.$"))],
        r"/(libxt_hal|libxtensa)\.a$")
    add("Newlib C library (from the toolchain; ESP-IDF's newlib component)", "", "Various BSD-style licences",
        "https://sourceware.org/newlib/", [("COPYING.NEWLIB", read(comps / "newlib/COPYING.NEWLIB"))],
        r"/(libc|libm|libnewlib)\.a$")
    add("GCC runtime libraries (libgcc, libstdc++)", "", "GPL-3.0 with the GCC Runtime Library Exception",
        "https://www.gnu.org/licenses/gcc-exception-3.1.html",
        [("note", "Linked under the GCC Runtime Library Exception 3.1, which places no conditions on the resulting firmware.")],
        r"/(libgcc|libstdc\+\+)\.a$")

    # ESP-IDF managed components that were linked: each brings its own licence file(s).
    for name in sorted({m.group(1) for f in inputs if (m := re.search(r"/esp-idf/(\w+__[\w-]+)/", f))}):
        d = managed / name
        files = sorted(p for p in d.rglob("*") if p.is_file() and re.match(r"(LICEN[CS]E|COPYING)", p.name, re.I)
                       and not re.search(r"/(test|tests|examples?|docs?)/", str(p.relative_to(d))))
        if not files:
            sys.exit(f"{name}: no licence file found in {d}")
        pretty = name.replace("__", "/")
        add(f"{pretty} (ESP-IDF component)", version_of(d), "see below", f"https://components.espressif.com/components/{pretty}",
            [(str(p.relative_to(d)), read(p)) for p in files], rf"/esp-idf/{re.escape(name)}/")

    uncovered = [f for f in inputs if not any(e["match"] and re.search(e["match"], f) for e in E)]
    if uncovered:
        sys.exit("No licence entry covers these linked inputs:\n  " + "\n  ".join(uncovered))

    out = [
        "CYD-Spotify firmware: licences of the software it contains",
        "=" * 60,
        "",
        f"This firmware{' (' + a.tag + ')' if a.tag else ''} is built from CYD-Spotify's source code, {source}",
        "and contains the third-party components listed below, each under its own licence.",
        "",
        "Arduino-ESP32 is licensed under the GNU LGPL 2.1. Its source code is available at the URL listed",
        "for it below. The complete source code of CYD-Spotify for this firmware, with the build",
        "configuration, is available at the URL above, so you can rebuild the firmware with a modified",
        "Arduino-ESP32 (see 'Building from source' in docs/guide.md).",
        "",
        "Contents:",
    ]
    for e in E:
        out.append(f"  - {e['name']}{' ' + e['version'] if e['version'] else ''}: {e['license']}")
    seen = {}
    for e in E:
        out += ["", "", "=" * 78, f"{e['name']}{' ' + e['version'] if e['version'] else ''}",
                f"Licence: {e['license']}", f"Source: {e['url']}", "=" * 78]
        for title, text in e["texts"]:
            h = hashlib.sha256(re.sub(r"\s+", " ", text).encode()).hexdigest()
            out.append("")
            if h in seen:
                out.append(f"[{title}: identical to the text under \"{seen[h]}\" above.]")
            else:
                seen[h] = e["name"]
                out += [f"--- {title} ---", "", text]
    a.out.parent.mkdir(parents=True, exist_ok=True)
    a.out.write_text("\n".join(out) + "\n")
    print(f"{a.out}: {len(E)} components, {len(inputs)} linked inputs covered")


if __name__ == "__main__":
    main()
