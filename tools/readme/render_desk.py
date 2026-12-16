#!/usr/bin/env python3
"""Renders docs/img/desk.jpg: the display in a 3D-printed case on a desk.

    python3 tools/readme/render_desk.py [--preview]

A small signed-distance-field ray marcher in numpy (no 3D software needed):
soft shadows, ambient occlusion, sunlight through blinds, a desk lamp, the
real Now Playing screen (docs/img/screen-now.png) as the display, then
layered depth of field, bloom and a filmic tone curve. Units are centimetres.
Takes a few minutes; --preview renders a small, quick version.
"""
import sys
import time
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

ROOT = Path(__file__).resolve().parents[2]
PREVIEW = "--preview" in sys.argv
OUT_W, OUT_H = (640, 400) if PREVIEW else (1600, 1000)
SS = 1.0 if PREVIEW else 1.5  # supersampling per axis
F = np.float32

# ---------------------------------------------------------------------------
# helpers
# ---------------------------------------------------------------------------


def length3(x, y, z):
    return np.sqrt(x * x + y * y + z * z)


def roundbox(x, y, z, bx, by, bz, r):
    qx, qy, qz = np.abs(x) - bx + r, np.abs(y) - by + r, np.abs(z) - bz + r
    out = length3(np.maximum(qx, 0), np.maximum(qy, 0), np.maximum(qz, 0))
    return out + np.minimum(np.maximum(qx, np.maximum(qy, qz)), 0) - r


def cyl_y(x, y, z, r, h, rr=0.0):
    """Capped vertical cylinder centred on the origin, half height h, edge radius rr."""
    dx = np.sqrt(x * x + z * z) - r + rr
    dy = np.abs(y) - h + rr
    return np.minimum(np.maximum(dx, dy), 0) + np.sqrt(np.maximum(dx, 0) ** 2 + np.maximum(dy, 0) ** 2) - rr


def capsule(x, y, z, a, b, r):
    bax, bay, baz = b[0] - a[0], b[1] - a[1], b[2] - a[2]
    pax, pay, paz = x - a[0], y - a[1], z - a[2]
    h = np.clip((pax * bax + pay * bay + paz * baz) / (bax * bax + bay * bay + baz * baz), 0, 1)
    return length3(pax - bax * h, pay - bay * h, paz - baz * h) - r


def yaw(x, z, a):
    c, s = np.cos(a), np.sin(a)
    return c * x - s * z, s * x + c * z


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def hash2(ix, iy):
    n = (ix.astype(np.int64) * 374761393 + iy.astype(np.int64) * 668265263) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((n ^ (n >> 16)) & 0xFFFF).astype(F) / F(65535)


def vnoise(x, y):
    ix, iy = np.floor(x), np.floor(y)
    fx, fy = x - ix, y - iy
    ux, uy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    a, b = hash2(ix, iy), hash2(ix + 1, iy)
    c, d = hash2(ix, iy + 1), hash2(ix + 1, iy + 1)
    return a + (b - a) * ux + (c - a) * uy + (a - b - c + d) * ux * uy


def fbm(x, y, oct=4):
    s, amp = 0, 0.5
    for _ in range(oct):
        s = s + amp * vnoise(x, y)
        x, y, amp = x * 2.03 + 17.1, y * 2.03 + 3.7, amp * 0.5
    return s


# ---------------------------------------------------------------------------
# scene
# ---------------------------------------------------------------------------
WALL_Z = -40.0

# The device: case leaning back on a kickstand, turned towards the camera.
TILT, YAW = np.radians(13), np.radians(-14)
CASE = (4.7, 2.9, 1.1, 0.55)  # half sizes and edge radius
OPEN_X, OPEN = -0.75, (3.15, 2.42, 0.28)  # screen opening (centre x, half sizes, depth)
ACTIVE = (2.88, 2.16)  # 320x240 active area, half sizes
DEV_C = np.array([0.0, (CASE[1] - CASE[3]) * np.cos(TILT) + (CASE[2] - CASE[3]) * np.sin(TILT) + CASE[3], 0.0], F)


def to_device(x, y, z):
    x, y, z = x - DEV_C[0], y - DEV_C[1], z - DEV_C[2]
    x, z = yaw(x, z, -YAW)
    c, s = np.cos(TILT), np.sin(TILT)
    return x, y * c - z * s, y * s + z * c


def from_device(lx, ly, lz):
    c, s = np.cos(TILT), np.sin(TILT)
    y, z = ly * c + lz * s, -ly * s + lz * c
    x, z = yaw(np.float32(lx), np.float32(z), YAW)
    return np.array([x + DEV_C[0], y + DEV_C[1], z + DEV_C[2]], F)


def sd_case(lx, ly, lz):
    d = roundbox(lx, ly, lz, CASE[0], CASE[1], CASE[2], CASE[3])
    rec = roundbox(lx - OPEN_X, ly, lz - CASE[2], OPEN[0], OPEN[1], OPEN[2], 0.18)
    d = np.maximum(d, -rec)
    for vx in (3.25, 3.62, 3.99):  # vent slots
        d = np.maximum(d, -roundbox(lx - vx, ly - 0.2, lz - CASE[2], 0.1, 1.05, 0.25, 0.09))
    # kickstand: a plate hinged near the top of the back, reaching down to the desk
    a = np.radians(-30)
    kx, ky, kz = lx, ly - 1.6, lz + CASE[2] - 0.2
    ry, rz = ky * np.cos(a) - kz * np.sin(a), ky * np.sin(a) + kz * np.cos(a)
    leg = roundbox(kx, ry + 2.6, rz + 0.25, 2.6, 2.6, 0.24, 0.2)
    return np.minimum(d, leg)


# USB-C cable leaving the right side of the case and curling off across the desk.
_p0 = from_device(CASE[0] + 0.6, -1.6, -0.2)
_ctrl = np.array([_p0, [8.2, 0.9, 1.0], [10.5, 0.32, 4.0], [13.0, 0.32, 8.5], [19.0, 0.32, 12.0], [30.0, 0.32, 13.5],
                  [50.0, 0.32, 16.0]], F)


def catmull(pts, n):
    out = []
    p = np.vstack([pts[0], pts, pts[-1]])
    for i in range(1, len(p) - 2):
        for t in np.linspace(0, 1, n, endpoint=False):
            t2, t3 = t * t, t * t * t
            out.append(0.5 * ((2 * p[i]) + (-p[i - 1] + p[i + 1]) * t + (2 * p[i - 1] - 5 * p[i] + 4 * p[i + 1] - p[i + 2]) * t2
                              + (-p[i - 1] + 3 * p[i] - 3 * p[i + 1] + p[i + 2]) * t3))
    out.append(pts[-1])
    return np.array(out, F)


CABLE = catmull(_ctrl, 4)
PLUG_A, PLUG_B = from_device(CASE[0] - 0.1, -1.6, -0.2), from_device(CASE[0] + 0.9, -1.6, -0.2)


def sd_cable(x, y, z):
    d = capsule(x, y, z, PLUG_A, PLUG_B, 0.34)
    for a, b in zip(CABLE[:-1], CABLE[1:]):
        d = np.minimum(d, capsule(x, y, z, a, b, 0.22))
    return d


MUG = (12.5, -11.0)


def sd_mug(x, y, z):
    mx, mz = x - MUG[0], z - MUG[1]
    outer = cyl_y(mx, y - 4.5, mz, 3.5, 4.5, 0.35)
    inner = cyl_y(mx, y - 5.4, mz, 3.08, 4.5, 0.3)
    body = np.maximum(outer, -inner)
    hx, hy = mx - 3.6, y - 4.6  # handle: a torus in the x-y plane
    q = np.sqrt(hx * hx + hy * hy) - 1.9
    handle = np.maximum(np.sqrt(q * q + mz * mz) - 0.42, -(mx - 3.2))
    return np.minimum(body, handle)


def sd_coffee(x, y, z):
    return cyl_y(x - MUG[0], y - 7.4, z - MUG[1], 3.1, 0.05)


POT = (-16.0, -15.0)


def sd_pot(x, y, z):
    px, pz = x - POT[0], z - POT[1]
    r = 4.4 + 0.08 * y  # slightly flared
    body = cyl_y(px, y - 4.5, pz, 1.0, 4.5, 0.3) + 0 * r
    body = np.maximum(np.sqrt(px * px + pz * pz) - r, np.abs(y - 4.5) - 4.5)
    rim = cyl_y(px, y - 8.6, pz, 5.4, 0.7, 0.3)
    body = np.minimum(body, rim)
    return np.maximum(body, -cyl_y(px, y - 10.0, pz, 4.7, 1.2))


def sd_soil(x, y, z):
    return cyl_y(x - POT[0], y - 8.4, z - POT[1], 4.8, 0.1)


rng = np.random.default_rng(7)
LEAVES = []
for i in range(15):
    ang = i * 2.39996 + rng.uniform(-0.3, 0.3)
    up = rng.uniform(0.25, 1.15)
    reach = rng.uniform(3.5, 8.5)
    base = np.array([POT[0], 9.0, POT[1]], F)
    tip = base + np.array([np.cos(ang) * reach, 4 + up * 10, np.sin(ang) * reach], F)
    d = np.array([np.cos(ang) * 0.8, 0.35 + 0.2 * up, np.sin(ang) * 0.8], F)
    d /= np.linalg.norm(d)
    side = np.cross(d, [0, 1, 0]).astype(F)
    side /= np.linalg.norm(side)
    nrm = np.cross(side, d).astype(F)
    size = rng.uniform(2.4, 3.6)
    LEAVES.append((base, tip, d, side, nrm, size, rng.uniform(0, 1)))


def sd_leaves(x, y, z, want_shade=False):
    d = np.full(x.shape, 1e9, F)
    shade = np.zeros(x.shape, F)
    for base, tip, dr, side, nrm, size, tone in LEAVES:
        c = tip + dr * size * 0.6
        px, py, pz = x - c[0], y - c[1], z - c[2]
        u = px * dr[0] + py * dr[1] + pz * dr[2]
        v = px * side[0] + py * side[1] + pz * side[2]
        w = px * nrm[0] + py * nrm[1] + pz * nrm[2]
        w = w + 0.04 * u * u  # a gentle curl
        rx, ry, rz = size, size * 0.58, 0.12
        k0 = np.sqrt((u / rx) ** 2 + (v / ry) ** 2 + (w / rz) ** 2)
        k1 = np.sqrt((u / rx ** 2) ** 2 + (v / ry ** 2) ** 2 + (w / rz ** 2) ** 2)
        leaf = k0 * (k0 - 1) / np.maximum(k1, 1e-6)
        stem = capsule(x, y, z, base, tip + dr * 0.3, 0.13)
        e = np.minimum(leaf, stem)
        if want_shade:
            shade = np.where(e < d, tone, shade)
        d = np.minimum(d, e)
    return (d, shade) if want_shade else d


BOOKS = [((25.0, 1.3, -21.0), (9.5, 1.3, 6.6), np.radians(4), (0.55, 0.38, 0.12)),
         ((24.6, 3.65, -21.4), (8.8, 1.05, 6.1), np.radians(-7), (0.12, 0.2, 0.33)),
         ((25.4, 5.9, -21.0), (8.2, 1.2, 6.0), np.radians(10), (0.5, 0.2, 0.14))]


def sd_books(x, y, z, want_idx=False):
    d = np.full(x.shape, 1e9, F)
    idx = np.zeros(x.shape, np.int8)
    for i, (c, h, a, _) in enumerate(BOOKS):
        bx, bz = yaw(x - c[0], z - c[2], -a)
        e = roundbox(bx, y - c[1], bz, h[0], h[1], h[2], 0.25)
        if want_idx:
            idx = np.where(e < d, i, idx)
        d = np.minimum(d, e)
    return (d, idx) if want_idx else d


NOTE_C, NOTE_A = (-14.5, 0.42, 3.0), np.radians(18)


def note_local(x, y, z):
    nx, nz = yaw(x - NOTE_C[0], z - NOTE_C[2], -NOTE_A)
    return nx, y - NOTE_C[1], nz


def sd_notebook(x, y, z):
    nx, ny, nz = note_local(x, y, z)
    return roundbox(nx, ny, nz, 6.0, 0.42, 8.4, 0.3)


PENCIL_A, PENCIL_B = np.array([-7.0, 0.36, 1.5], F), np.array([-9.5, 0.36, 9.5], F)


def sd_pencil(x, y, z):
    return capsule(x, y, z, PENCIL_A, PENCIL_B, 0.36)


FRAME_C, FRAME_H = (9.0, 25.0, WALL_Z + 0.7), (8.0, 6.2, 0.7)


def sd_frame(x, y, z):
    d = roundbox(x - FRAME_C[0], y - FRAME_C[1], z - FRAME_C[2], *FRAME_H, 0.15)
    inner = roundbox(x - FRAME_C[0], y - FRAME_C[1], z - FRAME_C[2] - 0.7, FRAME_H[0] - 1.1, FRAME_H[1] - 1.1, 0.5, 0.05)
    return np.maximum(d, -inner)


BULBS = []
for i in range(22):
    t = i / 21
    bx = -46 + 100 * t
    by = 21.0 - 6.5 * (1 - (2 * t - 1) ** 2) + 0.6 * np.sin(i * 1.7)
    BULBS.append((bx, by, WALL_Z + 1.2))
BULBS = np.array(BULBS, F)


def sd_bulbs(x, y, z):
    d = np.full(x.shape, 1e9, F)
    for b in BULBS:
        d = np.minimum(d, length3(x - b[0], y - b[1], z - b[2]) - 0.42)
    return d


def sd_desk(x, y, z):
    return roundbox(x, y + 2.0, z + 8.0, 90.0, 2.0, 48.0, 0.4)


def sd_wall(x, y, z):
    return z - WALL_Z


# (name, sdf, bounding box centre, half size) - the box skips costly shapes far from a ray.
OBJECTS = [
    ("desk", sd_desk, None, None),
    ("wall", sd_wall, None, None),
    ("case", lambda x, y, z: sd_case(*to_device(x, y, z)), (0.0, 3.5, -1.0), (6.5, 4.5, 4.5)),
    ("cable", sd_cable, (25.0, 1.5, 8.0), (26.0, 2.5, 10.0)),
    ("mug", sd_mug, (MUG[0] + 1.0, 4.5, MUG[1]), (6.0, 5.2, 4.2)),
    ("coffee", sd_coffee, (MUG[0], 7.4, MUG[1]), (3.5, 0.5, 3.5)),
    ("pot", sd_pot, (POT[0], 5.0, POT[1]), (6.0, 5.5, 6.0)),
    ("soil", sd_soil, (POT[0], 8.4, POT[1]), (5.0, 0.5, 5.0)),
    ("leaves", sd_leaves, (POT[0], 19.0, POT[1]), (14.0, 12.0, 14.0)),
    ("books", sd_books, (25.0, 4.0, -21.0), (11.5, 4.0, 9.0)),
    ("notebook", sd_notebook, NOTE_C, (10.0, 1.0, 10.0)),
    ("pencil", sd_pencil, (-8.2, 0.4, 5.5), (2.0, 0.8, 5.0)),
    ("frame", sd_frame, FRAME_C, (8.5, 6.7, 1.2)),
    ("bulbs", sd_bulbs, (4.0, 18.0, WALL_Z + 1.2), (52.0, 6.0, 1.0)),
]
NAMES = [o[0] for o in OBJECTS]
ID = {n: i for i, n in enumerate(NAMES)}


def box_dist(x, y, z, c, h):
    qx, qy, qz = np.abs(x - c[0]) - h[0], np.abs(y - c[1]) - h[1], np.abs(z - c[2]) - h[2]
    return length3(np.maximum(qx, 0), np.maximum(qy, 0), np.maximum(qz, 0)) + np.minimum(
        np.maximum(qx, np.maximum(qy, qz)), 0)


def eval_obj(o, x, y, z):
    _, fn, c, h = o
    if c is None:
        return fn(x, y, z)
    bd = box_dist(x, y, z, c, h)
    near = bd < 1.0
    out = np.maximum(bd, 0.5).astype(F)
    if near.any():
        out[near] = fn(x[near], y[near], z[near])
    return out


def scene(x, y, z):
    d = None
    for o in OBJECTS:
        e = eval_obj(o, x, y, z)
        d = e if d is None else np.minimum(d, e)
    return d


def scene_id(x, y, z):
    ds = np.stack([eval_obj(o, x, y, z) for o in OBJECTS])
    return ds.argmin(0)


# ---------------------------------------------------------------------------
# camera & marching
# ---------------------------------------------------------------------------
W, H = int(OUT_W * SS), int(OUT_H * SS)
CAM = np.array([7.0, 9.0, 21.5], F)
TARGET = np.array([1.2, 4.3, -1.0], F)
FOV = np.radians(36)
if "--side" in sys.argv:  # debugging view of the device from its right
    CAM, TARGET, FOV = np.array([30.0, 4.0, -1.0], F), np.array([0.0, 3.0, -1.0], F), np.radians(25)


def camera_rays():
    fw = TARGET - CAM
    fw /= np.linalg.norm(fw)
    rt = np.cross(fw, [0, 1, 0])
    rt /= np.linalg.norm(rt)
    up = np.cross(rt, fw)
    j, i = np.mgrid[0:H, 0:W].astype(F)
    sx = (2 * (i + 0.5) / W - 1) * np.tan(FOV / 2) * W / H
    sy = (1 - 2 * (j + 0.5) / H) * np.tan(FOV / 2)
    d = fw[None, None] + sx[..., None] * rt[None, None] + sy[..., None] * up[None, None]
    d /= np.linalg.norm(d, axis=-1, keepdims=True)
    return d.reshape(-1, 3).astype(F), fw


def march(ox, oy, oz, dx, dy, dz, tmax=260.0, steps=220):
    n = dx.shape[0]
    t = np.zeros(n, F)
    hit = np.zeros(n, bool)
    alive = np.arange(n)
    for _ in range(steps):
        if alive.size == 0:
            break
        ta = t[alive]
        px = ox[alive] + dx[alive] * ta
        py = oy[alive] + dy[alive] * ta
        pz = oz[alive] + dz[alive] * ta
        d = scene(px, py, pz)
        done = d < 0.0012 * ta + 0.002
        hit[alive[done]] = True
        t[alive] = ta + d * 0.9
        keep = ~done & (t[alive] < tmax)
        alive = alive[keep]
    return t, hit


def normals(px, py, pz):
    e = F(0.004)
    k = [(1, -1, -1), (-1, -1, 1), (-1, 1, -1), (1, 1, 1)]
    nx = ny = nz = 0
    for a, b, c in k:
        d = scene(px + a * e, py + b * e, pz + c * e)
        nx, ny, nz = nx + a * d, ny + b * d, nz + c * d
    ln = np.maximum(length3(nx, ny, nz), 1e-8)
    return nx / ln, ny / ln, nz / ln


def soft_shadow(px, py, pz, lx, ly, lz, tmax, k=10.0, steps=48):
    """lx.. are per-point unit directions towards the light; tmax per point."""
    n = px.shape[0]
    res = np.ones(n, F)
    t = np.full(n, 0.05, F)
    alive = np.arange(n)
    for _ in range(steps):
        if alive.size == 0:
            break
        ta = t[alive]
        d = scene(px[alive] + lx[alive] * ta, py[alive] + ly[alive] * ta, pz[alive] + lz[alive] * ta)
        res[alive] = np.minimum(res[alive], k * d / ta)
        t[alive] = ta + np.clip(d, 0.04, 3.0)
        keep = (res[alive] > 0.01) & (t[alive] < tmax[alive])
        alive = alive[keep]
    return np.clip(res, 0, 1)


def ambient_occlusion(px, py, pz, nx, ny, nz):
    occ, sca = 0, 1.0
    for i in range(5):
        h = 0.05 + 0.5 * i
        d = scene(px + nx * h, py + ny * h, pz + nz * h)
        occ = occ + (h - d) * sca
        sca *= 0.7
    return np.clip(1 - 0.55 * occ, 0, 1)


# ---------------------------------------------------------------------------
# lights & materials
# ---------------------------------------------------------------------------
SUN_DIR = np.array([-0.78, 0.42, 0.46], F)
SUN_DIR /= np.linalg.norm(SUN_DIR)
SUN_COL = np.array([1.0, 0.62, 0.34], F) * 2.4
LAMP_POS = np.array([30.0, 36.0, 14.0], F)
LAMP_COL = np.array([1.0, 0.72, 0.45], F) * 900.0
AMB_TOP = np.array([0.11, 0.09, 0.08], F)
AMB_LOW = np.array([0.05, 0.035, 0.025], F)

screen_img = np.asarray(Image.open(ROOT / "docs/img/screen-now.png").convert("RGB"), F) / 255.0
screen_lin = screen_img ** 2.2
SCREEN_MEAN = screen_lin.mean((0, 1))
SCREEN_POS = from_device(OPEN_X, 0, CASE[2] + 0.8)


def blinds(px, py, pz):
    """How much sunlight passes the window blinds (window in a plane x = -70)."""
    t = (-70.0 - px) / SUN_DIR[0]
    qy, qz = py + SUN_DIR[1] * t, pz + SUN_DIR[2] * t
    soft = 0.02 + 0.004 * np.abs(t)
    win = smoothstep(-soft, soft, qy - 14) * smoothstep(-soft, soft, 70 - qy)
    win *= smoothstep(-soft, soft, qz + 45) * smoothstep(-soft, soft, 30 - qz)
    win *= smoothstep(0.0, soft * 2, np.abs(qz + 8) - 1.4)  # the middle frame
    slat = np.mod(qy, 3.2) / 3.2
    win *= 1 - 0.85 * (smoothstep(0.62 - soft * 0.1, 0.72 + soft * 0.1, slat))
    return win


def wood(px, pz):
    w = fbm(px * 0.035, pz * 0.6)
    ring = np.sin((pz * 2.3 + 9.0 * fbm(px * 0.012 + 3, pz * 0.09)) * 2.0) * 0.5 + 0.5
    fine = fbm(px * 0.9, pz * 14.0, 3)
    t = np.clip(0.35 * ring + 0.45 * w + 0.25 * fine, 0, 1)
    dark, light = np.array([0.16, 0.075, 0.035], F), np.array([0.42, 0.22, 0.11], F)
    col = dark + (light - dark) * t[:, None]
    seam = np.abs(np.mod(pz + 8.0, 19.0) - 9.5) > 9.38
    return np.where(seam[:, None], col * 0.35, col)


def shade(px, py, pz, dx, dy, dz, ids):
    n = px.shape[0]
    nx, ny, nz = normals(px, py, pz)
    alb = np.zeros((n, 3), F)
    rough = np.full(n, 0.7, F)
    spec = np.full(n, 0.04, F)
    emit = np.zeros((n, 3), F)

    def setc(mask, col):
        alb[mask] = col

    m = ids == ID["desk"]
    alb[m] = wood(px[m], pz[m])
    rough[m], spec[m] = 0.35, 0.05
    m = ids == ID["wall"]
    g = fbm(px[m] * 0.6, py[m] * 0.6, 3)
    alb[m] = np.array([0.5, 0.43, 0.37], F) * (0.9 + 0.15 * g)[:, None]

    # the case: sage PLA with visible layer lines
    m = ids == ID["case"]
    lx, ly, lz = to_device(px[m], py[m], pz[m])
    layer = 0.5 + 0.5 * np.sin(ly * 2 * np.pi / 0.06)
    base = np.array([0.36, 0.46, 0.37], F)
    alb[m] = base * (0.93 + 0.07 * layer)[:, None]
    rough[m], spec[m] = 0.55, 0.035
    # bump the normal along the layers
    bump = np.cos(ly * 2 * np.pi / 0.06) * 0.08
    upx, upy, upz = from_device(0, 1, 0) - from_device(0, 0, 0)
    side_face = np.abs(nx[m] * upx + ny[m] * upy + nz[m] * upz) < 0.7
    nx[m] += np.where(side_face, bump * upx, 0)
    ny[m] += np.where(side_face, bump * upy, 0)
    nz[m] += np.where(side_face, bump * upz, 0)
    # the display behind the opening
    in_open = (np.abs(lx - OPEN_X) < OPEN[0] - 0.02) & (np.abs(ly) < OPEN[1] - 0.02) & (lz > CASE[2] - OPEN[2] - 0.05)
    in_open &= lz < CASE[2] - OPEN[2] + 0.05
    idx = np.nonzero(m)[0]
    si = idx[in_open]
    u = (lx[in_open] - OPEN_X + ACTIVE[0]) / (2 * ACTIVE[0])
    v = (ACTIVE[1] - ly[in_open]) / (2 * ACTIVE[1])
    active = (u >= 0) & (u < 1) & (v >= 0) & (v < 1)
    th, tw = screen_lin.shape[:2]
    tx = np.clip((u * tw).astype(int), 0, tw - 1)
    ty = np.clip((v * th).astype(int), 0, th - 1)
    glow = np.where(active[:, None], screen_lin[ty, tx] * 1.9, 0.004)
    emit[si] = glow
    alb[si] = 0.01
    rough[si], spec[si] = 0.08, 0.05

    m = ids == ID["cable"]
    alb[m], rough[m], spec[m] = np.array([0.82, 0.8, 0.76], F), 0.45, 0.04
    m = ids == ID["mug"]
    alb[m], rough[m], spec[m] = np.array([0.80, 0.42, 0.22], F), 0.15, 0.06
    m = ids == ID["coffee"]
    alb[m], rough[m], spec[m] = np.array([0.06, 0.03, 0.015], F), 0.05, 0.05
    m = ids == ID["pot"]
    alb[m] = np.array([0.62, 0.36, 0.24], F) * (0.85 + 0.2 * fbm(px[m] * 2, py[m] * 2, 3))[:, None]
    m = ids == ID["soil"]
    alb[m] = np.array([0.08, 0.05, 0.03], F)
    m = ids == ID["leaves"]
    _, tone = sd_leaves(px[m], py[m], pz[m], want_shade=True)
    alb[m] = np.array([0.07, 0.2, 0.06], F) + np.outer(tone, np.array([0.08, 0.12, 0.03], F))
    rough[m], spec[m] = 0.35, 0.05
    m = ids == ID["books"]
    _, bi = sd_books(px[m], py[m], pz[m], want_idx=True)
    cols = np.array([b[3] for b in BOOKS], F)
    alb[m] = cols[bi]
    # page edges on the sides that aren't the cover or the spine
    pages = np.abs(ny[m]) < 0.5
    for i, (c, h, a, _) in enumerate(BOOKS):
        bx, bz = yaw(px[m] - c[0], pz[m] - c[2], -a)
        sel = pages & (bi == i) & (np.abs(py[m] - c[1]) < h[1] - 0.18) & (bz < h[2] - 0.3)
        alb[np.nonzero(m)[0][sel]] = np.array([0.8, 0.74, 0.62], F)
    m = ids == ID["notebook"]
    nlx, nly, nlz = note_local(px[m], py[m], pz[m])
    col = np.where((np.abs(nlx - 4.6) < 0.35)[:, None], np.array([0.03, 0.03, 0.03], F), np.array([0.16, 0.1, 0.07], F))
    edge = (np.abs(nly) < 0.3) & (nlx > -5.7)
    alb[m] = np.where(edge[:, None], np.array([0.78, 0.74, 0.65], F), col)
    rough[m] = 0.6
    m = ids == ID["pencil"]
    tpos = ((px[m] - PENCIL_A[0]) * (PENCIL_B[0] - PENCIL_A[0]) + (pz[m] - PENCIL_A[2]) * (PENCIL_B[2] - PENCIL_A[2])) / np.sum(
        (PENCIL_B - PENCIL_A) ** 2)
    alb[m] = np.where((tpos < 0.06)[:, None], np.array([0.45, 0.3, 0.2], F), np.array([0.85, 0.58, 0.08], F))
    m = ids == ID["frame"]
    fx, fy = px[m] - FRAME_C[0], py[m] - FRAME_C[1]
    inner = (np.abs(fx) < FRAME_H[0] - 1.1) & (np.abs(fy) < FRAME_H[1] - 1.1)
    # the print: warm hills and a pale sun
    sky = np.array([0.85, 0.66, 0.5], F)
    hill = (fy < -1.2 + 1.6 * np.sin(fx * 0.45 + 1.0)) | (fy < -2.6 + 0.8 * np.sin(fx * 0.8))
    sun = (fx + 2.5) ** 2 + (fy - 1.4) ** 2 < 2.2
    pcol = np.where(hill[:, None], np.array([0.35, 0.4, 0.3], F), np.where(sun[:, None], np.array([0.95, 0.85, 0.7], F), sky))
    alb[m] = np.where(inner[:, None], pcol, np.array([0.12, 0.08, 0.05], F))
    m = ids == ID["bulbs"]
    emit[m] = np.array([1.0, 0.62, 0.28], F) * 9.0
    alb[m] = 0.1

    ln = np.maximum(length3(nx, ny, nz), 1e-8)
    nx, ny, nz = nx / ln, ny / ln, nz / ln
    ao = ambient_occlusion(px, py, pz, nx, ny, nz)

    vx, vy, vz = -dx, -dy, -dz
    col = np.zeros((n, 3), F)

    def add_light(lxd, lyd, lzd, lcol, shadow):
        ndl = np.clip(nx * lxd + ny * lyd + nz * lzd, 0, 1)
        hx, hy, hz = lxd + vx, lyd + vy, lzd + vz
        hl = np.maximum(length3(hx, hy, hz), 1e-6)
        ndh = np.clip((nx * hx + ny * hy + nz * hz) / hl, 0, 1)
        power = 2.0 / np.maximum(rough ** 4, 1e-4)
        fres = spec + (1 - spec) * (1 - np.clip(vx * hx / hl + vy * hy / hl + vz * hz / hl, 0, 1)) ** 5
        sp = fres * (power + 8) / (8 * np.pi) * ndh ** power
        return (alb * ndl[:, None] + (sp * ndl)[:, None]) * lcol * shadow[:, None]

    # sun through the blinds
    sx = np.full(n, SUN_DIR[0], F)
    sy = np.full(n, SUN_DIR[1], F)
    sz = np.full(n, SUN_DIR[2], F)
    ox, oy, oz = px + nx * 0.02, py + ny * 0.02, pz + nz * 0.02
    win = blinds(px, py, pz)
    lit = win > 0.01
    sh = np.zeros(n, F)
    if lit.any():
        sh[lit] = soft_shadow(ox[lit], oy[lit], oz[lit], sx[lit], sy[lit], sz[lit], np.full(lit.sum(), 120.0, F), k=14)
    col += add_light(sx, sy, sz, SUN_COL, sh * win)

    # desk lamp (off frame, upper right)
    lxv, lyv, lzv = LAMP_POS[0] - px, LAMP_POS[1] - py, LAMP_POS[2] - pz
    dist = length3(lxv, lyv, lzv)
    lxv, lyv, lzv = lxv / dist, lyv / dist, lzv / dist
    sh = soft_shadow(ox, oy, oz, lxv, lyv, lzv, dist - 0.5, k=9)
    col += add_light(lxv, lyv, lzv, LAMP_COL, sh / (dist * dist))

    # light from the screen itself
    qx, qy, qz = SCREEN_POS[0] - px, SCREEN_POS[1] - py, SCREEN_POS[2] - pz
    sd = length3(qx, qy, qz)
    ndl = np.clip((nx * qx + ny * qy + nz * qz) / sd, 0, 1)
    col += alb * (ndl * 14.0 / (sd * sd + 4.0))[:, None] * SCREEN_MEAN

    # warm ambient, darker near the floor and in creases
    hemi = 0.5 + 0.5 * ny
    amb = AMB_LOW + (AMB_TOP - AMB_LOW) * hemi[:, None]
    col += alb * amb * ao[:, None]
    # glossy reflection of the warm room on shiny things
    fres = spec + (1 - spec) * (1 - np.clip(nx * vx + ny * vy + nz * vz, 0, 1)) ** 5
    col += (fres * (1 - rough) * 0.25)[:, None] * np.array([0.5, 0.35, 0.22], F) * ao[:, None]
    col += emit
    return col


# ---------------------------------------------------------------------------
# post: depth of field, bloom, tone mapping
# ---------------------------------------------------------------------------


def disc_kernel(r):
    k = int(np.ceil(r))
    y, x = np.mgrid[-k:k + 1, -k:k + 1]
    d = np.sqrt(x * x + y * y)
    ker = np.clip(r + 0.5 - d, 0, 1)
    return ker / ker.sum()


def convolve(img, ker):
    """2-D convolution of each channel with ker (FFT, same size, zero padded)."""
    h, w = img.shape[:2]
    kh, kw = ker.shape
    sh, sw = h + kh, w + kw
    kf = np.fft.rfft2(ker, (sh, sw))
    out = np.empty_like(img)
    chans = img.shape[2] if img.ndim == 3 else 1
    src = img.reshape(h, w, chans)
    res = out.reshape(h, w, chans)
    for c in range(chans):
        f = np.fft.irfft2(np.fft.rfft2(src[..., c], (sh, sw)) * kf, (sh, sw))
        res[..., c] = f[kh // 2:kh // 2 + h, kw // 2:kw // 2 + w]
    return out


def depth_of_field(img, depth, focus, aperture_px):
    """Layered lens blur: slices by depth, each blurred by its circle of confusion, composited back to front."""
    inv = 1.0 / np.maximum(depth, 1e-3)
    edges = np.quantile(inv, np.linspace(0, 1, 33))
    edges[-1] += 1e-6
    out = np.zeros_like(img)
    cover = np.zeros(img.shape[:2], F)
    for a, b in zip(edges[:-1], edges[1:]):
        mask = ((inv >= a) & (inv < b)).astype(F)
        if mask.sum() == 0:
            continue
        zmid = 2.0 / (a + b)
        r = aperture_px * abs(zmid - focus) / zmid
        layer = img * mask[..., None]
        if r > 0.6:
            ker = disc_kernel(r).astype(F)
            layer = convolve(layer, ker)
            mask = convolve(mask[..., None], ker)[..., 0]
        alpha = np.clip(mask, 0, 1)
        out = layer + out * (1 - alpha)[..., None]
        cover = alpha + cover * (1 - alpha)
    # where a blurred slice thins out at its edge, nothing behind fills the gap: renormalise
    return out / np.maximum(cover, 1e-3)[..., None]


def aces(x):
    a, b, c, d, e = 2.51, 0.03, 2.43, 0.59, 0.14
    return np.clip((x * (a * x + b)) / (x * (c * x + d) + e), 0, 1)


def main():
    t0 = time.time()
    rays, fw = camera_rays()
    dx, dy, dz = rays[:, 0].copy(), rays[:, 1].copy(), rays[:, 2].copy()
    n = dx.shape[0]
    ox, oy, oz = np.full(n, CAM[0], F), np.full(n, CAM[1], F), np.full(n, CAM[2], F)
    t, hit = march(ox, oy, oz, dx, dy, dz)
    print(f"march {time.time() - t0:.0f}s, {hit.mean() * 100:.1f}% hit")
    px, py, pz = ox + dx * t, oy + dy * t, oz + dz * t
    col = np.zeros((n, 3), F)
    hi = np.nonzero(hit)[0]
    chunk = 400_000
    for s in range(0, hi.size, chunk):
        sel = hi[s:s + chunk]
        ids = scene_id(px[sel], py[sel], pz[sel])
        col[sel] = shade(px[sel], py[sel], pz[sel], dx[sel], dy[sel], dz[sel], ids)
        print(f"  shaded {min(s + chunk, hi.size)}/{hi.size} ({time.time() - t0:.0f}s)")
    col[~hit] = np.array([0.05, 0.035, 0.025], F)
    depth = (t * (dx * fw[0] + dy * fw[1] + dz * fw[2])).reshape(H, W)
    img = col.reshape(H, W, 3)

    # downsample (supersampling), then lens effects at the output size
    if SS != 1.0:
        img = np.stack([np.asarray(Image.fromarray(img[..., c]).resize((OUT_W, OUT_H), Image.BOX)) for c in range(3)], -1)
        depth = np.asarray(Image.fromarray(depth).resize((OUT_W, OUT_H), Image.NEAREST))
    focus = float(np.linalg.norm(DEV_C + np.array([0, 0.5, 1.0], F) - CAM))
    img = depth_of_field(img.astype(F), depth.astype(F), focus, aperture_px=OUT_W * 0.028)
    print(f"dof {time.time() - t0:.0f}s")

    # bloom from the bright bits (screen, bulbs, sun patches)
    bright = np.clip(img - 0.9, 0, None)
    b8 = Image.fromarray((np.clip(bright / 4.0, 0, 1) * 255).astype(np.uint8))
    bloom = sum(np.asarray(b8.filter(ImageFilter.GaussianBlur(r)), F) / 255.0 * 4.0 * w
                for r, w in ((OUT_W * 0.006, 0.5), (OUT_W * 0.02, 0.35), (OUT_W * 0.05, 0.25)))
    img = img + bloom * 0.6

    # exposure, tone curve, warm grade, vignette, grain
    img = aces(img * 1.1)
    yy, xx = np.mgrid[0:OUT_H, 0:OUT_W].astype(F)
    vig = 1 - 0.38 * (((xx / OUT_W - 0.5) * 1.1) ** 2 + ((yy / OUT_H - 0.5) * 1.3) ** 2)
    img = img * vig[..., None]
    img = np.clip(img, 0, 1) ** (1 / 2.2)
    img = img * np.array([1.02, 1.0, 0.95], F) + np.array([0.012, 0.006, 0.0], F)
    img = img + (np.random.default_rng(1).standard_normal(img.shape[:2]).astype(F) * 0.012)[..., None]
    out = Image.fromarray((np.clip(img, 0, 1) * 255 + 0.5).astype(np.uint8))
    name = "desk-preview.jpg" if PREVIEW else "desk.jpg"
    dest = (ROOT / "tools/sim/out" / name) if PREVIEW else (ROOT / "docs/img" / name)
    dest.parent.mkdir(parents=True, exist_ok=True)
    out.save(dest, quality=88, optimize=True, progressive=True)
    print(f"{dest.relative_to(ROOT)} ({time.time() - t0:.0f}s)")


if __name__ == "__main__":
    main()
