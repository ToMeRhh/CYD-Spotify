#!/usr/bin/env python3
"""Assembles the web flasher site: the page, esptool-js, and every release's firmware.

GitHub release downloads don't allow cross-origin fetches, so the firmware files are
copied into the site and listed in firmware/index.json for the page.

  python3 flasher/build_site.py --out _site                  # all releases (needs gh + GH_TOKEN)
  python3 flasher/build_site.py --out _site --local dist     # one local build, for testing

Run `npm ci` in flasher/ first (it provides esptool-js).
"""
import argparse
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
PAGE_FILES = ["index.html", "style.css", "app.js", "image.js", "icon.svg"]
BOARDS = ["cyd", "cyd2usb"]
KINDS = ["full", "app"]
FILE_RE = re.compile(r"^cyd-spotify-(\w+)-(full|app)\.bin$")
LICENSES = "THIRD-PARTY-LICENSES.txt"  # licences of what the firmware contains, served next to it


def gh(*args):
    return subprocess.run(["gh", *args], check=True, capture_output=True, text=True).stdout


def cstr(b):
    return b.split(b"\0")[0].decode(errors="replace")


def app_desc(data, off):
    d = data[off + 0x20 : off + 0x20 + 256]
    if len(d) < 256 or struct.unpack_from("<I", d)[0] != 0xABCD5432:
        sys.exit(f"no app description at {off:#x}")
    return {
        "version": cstr(d[16:48]),
        "project": cstr(d[48:80]),
        "built": f"{cstr(d[96:112])} {cstr(d[80:96])}",
        "idf": cstr(d[112:144]),
        "elf_sha256": d[144:176].hex(),
    }


def partitions(data):
    out = []
    for p in range(0x8000, 0x8000 + 0xC00, 32):
        e = data[p : p + 32]
        if e[:2] != b"\xaa\x50":
            break
        off, size = struct.unpack_from("<II", e, 4)
        out.append({"label": cstr(e[12:28]), "type": e[2], "subtype": e[3], "offset": off, "size": size})
    return out


def describe(tag_dir, rel_dir, sums):
    """Manifest entry for the boards found in tag_dir, or None if it holds no firmware."""
    boards, layout = {}, None
    for f in sorted(tag_dir.iterdir()):
        m = FILE_RE.match(f.name)
        if not m:
            continue
        board, kind = m.groups()
        data = f.read_bytes()
        digest = hashlib.sha256(data).hexdigest()
        if f.name in sums and sums[f.name] != digest:
            sys.exit(f"{f}: SHA-256 differs from the release's SHA256SUMS.txt")
        entry = {"path": f"{rel_dir}/{f.name}", "size": len(data), "sha256": digest}
        entry.update(app_desc(data, 0x10000 if kind == "full" else 0))
        if kind == "full":
            layout = layout or partitions(data)
        boards.setdefault(board, {})[kind] = entry
    if not boards:
        return None
    order = sorted(boards, key=lambda b: BOARDS.index(b) if b in BOARDS else len(BOARDS))
    info = {"boards": {b: boards[b] for b in order}, "partitions": layout}
    if (tag_dir / LICENSES).exists():
        info["licenses"] = f"{rel_dir}/{LICENSES}"
    return info


def read_sums(d):
    p = d / "SHA256SUMS.txt"
    if not p.exists():
        return {}
    pairs = (line.split() for line in p.read_text().splitlines() if line.strip())
    return {name.lstrip("*"): h for h, name in pairs}


def from_releases(out, repo):
    releases = json.loads(gh("release", "list", "--repo", repo, "--limit", "100",
                             "--json", "tagName,name,isDraft,isPrerelease,isLatest,publishedAt"))
    versions = []
    for r in releases:
        if r["isDraft"]:
            continue
        tag = r["tagName"]
        d = out / "firmware" / tag
        d.mkdir(parents=True, exist_ok=True)
        gh("release", "download", tag, "--repo", repo, "--dir", str(d), "--clobber",
           "--pattern", "cyd-spotify-*.bin", "--pattern", "SHA256SUMS.txt", "--pattern", LICENSES)
        info = describe(d, f"firmware/{tag}", read_sums(d))
        if not info:
            shutil.rmtree(d)
            print(f"{tag}: no firmware files, skipped")
            continue
        (d / "SHA256SUMS.txt").unlink(missing_ok=True)
        versions.append({"tag": tag, "name": r["name"] or tag, "published": r["publishedAt"],
                         "prerelease": r["isPrerelease"], "latest": r["isLatest"],
                         "url": f"https://github.com/{repo}/releases/tag/{tag}", **info})
        print(f"{tag}: {', '.join(f'{b} {sorted(k)}' for b, k in info['boards'].items())}")
    # Latest release first, then newest stable, then pre-releases.
    def age(v):
        p = v["published"]
        return -datetime.fromisoformat(p.replace("Z", "+00:00")).timestamp() if p else 0
    versions.sort(key=lambda v: (not v["latest"], v["prerelease"], age(v)))
    return versions


def from_local(out, src, tag):
    d = out / "firmware" / tag
    d.mkdir(parents=True, exist_ok=True)
    for f in Path(src).iterdir():
        if FILE_RE.match(f.name) or f.name == LICENSES:
            shutil.copy2(f, d / f.name)
    info = describe(d, f"firmware/{tag}", {})
    if not info:
        sys.exit(f"no cyd-spotify-<board>-<kind>.bin files in {src}")
    now = datetime.now(timezone.utc).isoformat(timespec="seconds").replace("+00:00", "Z")
    return [{"tag": tag, "name": f"Local build ({tag})", "published": now, "prerelease": False,
             "latest": True, "url": "", **info}]


# (file, text in it, what that text becomes) for every reference to a page file
STAMPED = [
    ("index.html", 'href="style.css"', 'href="style.css?v={v}"'),
    ("index.html", 'src="app.js"', 'src="app.js?v={v}"'),
    ("app.js", 'from "./vendor/esptool.js"', 'from "./vendor/esptool.js?v={v}"'),
    ("app.js", 'from "./image.js"', 'from "./image.js?v={v}"'),
]


def stamp_urls(out, sources):
    """Version the page's own URLs. Pages lets browsers cache files for 10 minutes, so a reload
    after a deploy could otherwise run the new index.html with the old app.js, or the old one."""
    v = hashlib.sha256(b"".join(p.read_bytes() for p in sources)).hexdigest()[:10]
    for name, old, new in STAMPED:
        path = out / name
        text = path.read_text()
        if text.count(old) != 1:
            sys.exit(f"{name}: expected one {old!r} to version, found {text.count(old)}")
        path.write_text(text.replace(old, new.format(v=v)))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", required=True, type=Path)
    ap.add_argument("--repo", default=os.environ.get("GITHUB_REPOSITORY"))
    ap.add_argument("--local", help="folder with cyd-spotify-<board>-<kind>.bin files, instead of releases")
    ap.add_argument("--tag", default="dev", help="version name for --local")
    a = ap.parse_args()

    bundle = HERE / "node_modules/esptool-js/bundle.js"
    if not bundle.exists():
        sys.exit("esptool-js is missing: run `npm ci` in flasher/")
    if a.out.exists():
        shutil.rmtree(a.out)
    (a.out / "vendor").mkdir(parents=True)
    for f in PAGE_FILES:
        shutil.copy2(HERE / f, a.out / f)
    shutil.copy2(bundle, a.out / "vendor/esptool.js")
    stamp_urls(a.out, [HERE / f for f in PAGE_FILES] + [bundle])
    shutil.copy2(HERE / "node_modules/esptool-js/LICENSE", a.out / "vendor/esptool-js-LICENSE")
    shutil.copy2(ROOT / "docs/callback.html", a.out / "callback.html")  # optional HTTPS redirect page
    (a.out / ".nojekyll").touch()

    if a.local:
        versions = from_local(a.out, a.local, a.tag)
    else:
        repo = a.repo or json.loads(gh("repo", "view", "--json", "nameWithOwner"))["nameWithOwner"]
        versions = from_releases(a.out, repo)
    if not versions:
        print("warning: no releases with firmware yet; the page will say so")
    manifest = {"generated": datetime.now(timezone.utc).isoformat(timespec="seconds"), "versions": versions}
    (a.out / "firmware").mkdir(exist_ok=True)
    (a.out / "firmware/index.json").write_text(json.dumps(manifest, indent=1))
    print(f"site written to {a.out} ({len(versions)} version(s))")


if __name__ == "__main__":
    main()
