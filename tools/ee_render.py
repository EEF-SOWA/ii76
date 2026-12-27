#!/usr/bin/env python3
"""EE-1176 redesign renderer: per-pixel materials for the style tile.

Every colour and size comes from plugin/Ee1176/ui/design_tokens.json. Shapes
are signed-distance fields, and bevels are height maps lit by the one light in
the tokens, so every part shares the same highlight and shadow direction.

Usage (through the front door):
    uv run --with pillow --with numpy python tools/render_design_preview.py tile out.png
"""

import json
import math
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TOKENS = os.path.join(ROOT, "plugin", "Ee1176", "ui", "design_tokens.json")
FONT_DIR = os.path.join(ROOT, "plugin", "Ee1176", "resources", "fonts")
FONTS = {
    "cond": "RobotoCondensed-Regular.ttf",
    "cond_bold": "RobotoCondensed-Bold.ttf",
    "sans": "Roboto-Regular.ttf",
}

WHITE = np.array([1.0, 1.0, 1.0], np.float32)
BLACK = np.array([0.0, 0.0, 0.0], np.float32)


def load_tokens(path=TOKENS):
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def rgb(T, name):
    return np.array(T["color"][name], np.float32) / 255.0


def smooth(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def sd_circle(X, Y, cx, cy, r):
    return np.hypot(X - cx, Y - cy) - r


def sd_rrect(X, Y, x0, y0, x1, y1, rad):
    hx = (x1 - x0) * 0.5 - rad
    hy = (y1 - y0) * 0.5 - rad
    qx = np.abs(X - (x0 + x1) * 0.5) - hx
    qy = np.abs(Y - (y0 + y1) * 0.5) - hy
    return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - rad


def sd_segment(X, Y, ax, ay, bx, by):
    px, py = X - ax, Y - ay
    dx, dy = bx - ax, by - ay
    t = np.clip((px * dx + py * dy) / (dx * dx + dy * dy), 0.0, 1.0)
    return np.hypot(px - dx * t, py - dy * t)


def soft(d, spread):
    """Soft shadow coverage from a signed distance."""
    return 1.0 - smooth(-spread, spread, d)


def blur(a, sigma):
    if sigma < 0.3:
        return a
    r = int(math.ceil(sigma * 3))
    k = np.exp(-0.5 * (np.arange(-r, r + 1) / sigma) ** 2).astype(np.float32)
    k /= k.sum()
    p = np.pad(a, ((r, r), (0, 0)), mode="edge")
    out = np.zeros_like(a)
    for i, w in enumerate(k):
        out += w * p[i:i + a.shape[0], :]
    p = np.pad(out, ((0, 0), (r, r)), mode="edge")
    out2 = np.zeros_like(a)
    for i, w in enumerate(k):
        out2 += w * p[:, i:i + a.shape[1]]
    return out2


def noise(shape, seed):
    return np.random.default_rng(seed).standard_normal(shape).astype(np.float32)


class Canvas:
    """Float RGBA canvas in logical points; `s` is pixels per point."""

    def __init__(self, w, h, scale, T):
        self.s = float(scale)
        self.w, self.h = w, h
        self.W, self.H = int(round(w * scale)), int(round(h * scale))
        self.rgb = np.zeros((self.H, self.W, 3), np.float32)
        self.a = np.zeros((self.H, self.W), np.float32)
        self.T = T
        lx, ly, lz = T["light"]
        n = math.sqrt(lx * lx + ly * ly + lz * lz)
        self.L = (lx / n, ly / n, lz / n)
        self._fonts = {}

    def window(self, x0, y0, x1, y1):
        s = self.s
        ix0, iy0 = max(int(math.floor(x0 * s)), 0), max(int(math.floor(y0 * s)), 0)
        ix1, iy1 = min(int(math.ceil(x1 * s)), self.W), min(int(math.ceil(y1 * s)), self.H)
        xs = (np.arange(ix0, ix1, dtype=np.float32) + 0.5) / s
        ys = (np.arange(iy0, iy1, dtype=np.float32) + 0.5) / s
        X, Y = np.meshgrid(xs, ys)
        return (slice(iy0, iy1), slice(ix0, ix1)), X, Y

    def aa(self, d):
        return np.clip(0.5 - d * self.s, 0.0, 1.0)

    def paint(self, sl, color, cov):
        cov = np.clip(cov, 0.0, 1.0)
        color = np.asarray(color, np.float32)
        if color.ndim == 1:
            color = color[None, None, :]
        a = self.a[sl]
        out_a = cov + a * (1.0 - cov)
        safe = np.maximum(out_a, 1e-6)[..., None]
        self.rgb[sl] = (color * cov[..., None] + self.rgb[sl] * (a * (1.0 - cov))[..., None]) / safe
        self.a[sl] = out_a

    def glow(self, sl, color, amount):
        self.rgb[sl] += np.asarray(color, np.float32)[None, None, :] * amount[..., None]

    def shade(self, h, spec_pow=48.0):
        """Lambert and Blinn terms for a height map in points. Flat = 1.0."""
        gy, gx = np.gradient(h)
        gx *= self.s
        gy *= self.s
        nz = 1.0 / np.sqrt(gx * gx + gy * gy + 1.0)
        nx, ny = -gx * nz, -gy * nz
        lx, ly, lz = self.L
        diff = (nx * lx + ny * ly + nz * lz) / lz
        hn = math.sqrt(lx * lx + ly * ly + (lz + 1.0) ** 2)
        spec = np.clip((nx * lx + ny * ly + nz * (lz + 1.0)) / hn, 0.0, 1.0) ** spec_pow
        return diff, spec

    def font(self, face, size):
        key = (face, round(size * self.s, 2))
        if key not in self._fonts:
            self._fonts[key] = ImageFont.truetype(os.path.join(FONT_DIR, FONTS[face]), key[1])
        return self._fonts[key]

    def text(self, x, y, s, size, color, face="cond_bold", anchor="mm", alpha=1.0, tracking=0.0, glow=0.0):
        """Draw text; anchor is l/m/r + m. Returns the text width in points."""
        f = self.font(face, size)
        track = tracking * size * self.s
        widths = [f.getlength(ch) for ch in s]
        tw = sum(widths) + track * max(len(s) - 1, 0)
        pad = int(math.ceil(8 * self.s))
        th = int(math.ceil(size * self.s * 1.7))
        img = Image.new("L", (int(math.ceil(tw)) + 2 * pad, th + 2 * pad), 0)
        d = ImageDraw.Draw(img)
        cx = float(pad)
        for ch, w in zip(s, widths):
            d.text((cx, pad + th / 2), ch, fill=255, font=f, anchor="lm")
            cx += w + track
        m = np.asarray(img, np.float32) / 255.0
        px = x * self.s - pad - {"l": 0.0, "m": tw / 2, "r": tw}[anchor[0]]
        py = y * self.s - pad - th / 2
        ix, iy = int(round(px)), int(round(py))
        x0, y0 = max(ix, 0), max(iy, 0)
        x1, y1 = min(ix + m.shape[1], self.W), min(iy + m.shape[0], self.H)
        if x1 <= x0 or y1 <= y0:
            return tw / self.s
        sl = (slice(y0, y1), slice(x0, x1))
        msub = m[y0 - iy:y1 - iy, x0 - ix:x1 - ix]
        if glow > 0:
            self.glow(sl, color, blur(msub, 2.2 * self.s) * glow)
        self.paint(sl, color, msub * alpha)
        return tw / self.s

    def save(self, path, opaque=False):
        if opaque:
            Image.fromarray((np.clip(self.rgb, 0, 1) * 255.0 + 0.5).astype(np.uint8), "RGB").save(path, optimize=True)
            return
        out = np.dstack([np.clip(self.rgb, 0, 1), np.clip(self.a, 0, 1)])
        Image.fromarray((out * 255.0 + 0.5).astype(np.uint8), "RGBA").save(path, optimize=True)


# ---------------------------------------------------------------------------
# Materials and parts
# ---------------------------------------------------------------------------
def panel(cv, x0, y0, x1, y1, top, bottom, seed, grain=1.0):
    """Bead-blasted anodised sheet: vertical falloff, fine grain, slow mottling."""
    sl, X, Y = cv.window(x0, y0, x1, y1)
    t = ((Y - y0) / (y1 - y0))[..., None]
    col = top[None, None, :] * (1 - t) + bottom[None, None, :] * t
    fine = noise(X.shape, seed) * 0.011 * grain
    slow = blur(noise(X.shape, seed + 1), 9 * cv.s) * 0.10 * grain
    sheen = np.exp(-(((X - x0) * 0.55 + (Y - y0) - (y1 - y0) * 0.25) / ((y1 - y0) * 0.55)) ** 2) * 0.022
    cv.paint(sl, col + (fine + slow + sheen)[..., None], np.ones_like(X))


def well(cv, x0, y0, x1, y1, rad, color, depth=3.0):
    """Milled pocket: lit walls, lip shadow on the floor, chamfer catching light."""
    sl, X, Y = cv.window(x0 - 6, y0 - 6, x1 + 6, y1 + 6)
    d = sd_rrect(X, Y, x0, y0, x1, y1, rad)
    h = -depth * smooth(0.0, depth * 1.1, -d)
    diff, _ = cv.shade(h)
    lx, ly, _ = cv.L
    # chamfer on the lip: bright where the lip faces the light
    gy, gx = np.gradient(d)
    lip = np.clip(-(gx * lx + gy * ly) / np.maximum(np.hypot(gx, gy), 1e-6), 0, 1)
    cv.paint(sl, WHITE, cv.aa(np.abs(d - 0.5) - 0.55) * lip * 0.20)
    cv.paint(sl, color[None, None, :] * np.clip(diff, 0.15, 2.2)[..., None], cv.aa(d))
    # the top-left lip throws a shadow across the floor
    ds = sd_rrect(X, Y, x0 + depth * 1.3, y0 + depth * 1.6, x1 + 40, y1 + 40, rad)
    cv.paint(sl, BLACK, (1.0 - soft(ds, depth * 1.4)) * cv.aa(d) * 0.55)


def knob(cv, cx, cy, dia, seed, angle_deg=0.0, pointer=True):
    """Fluted anodised skirt, lathe-turned aluminium cap, engraved pointer."""
    T = cv.T
    R = dia * 0.5
    Rc = R * T["knob"]["cap_ratio"]
    sl, X, Y = cv.window(cx - R * 1.6, cy - R * 1.6, cx + R * 1.9, cy + R * 2.0)
    r = np.hypot(X - cx, Y - cy)
    th = np.arctan2(Y - cy, X - cx)
    lx, ly, _ = cv.L

    # long soft shadow away from the light, then a tight contact shadow
    cv.paint(sl, BLACK, soft(sd_circle(X, Y, cx - lx * R * 0.22, cy - ly * R * 0.30, R * 0.96), R * 0.34) * 0.62)
    cv.paint(sl, BLACK, soft(sd_circle(X, Y, cx - lx * 1.5, cy - ly * 2.0, R), 2.2) * 0.70)

    # skirt: rounded shoulder with grip flutes between cap and rim
    edge = R - r
    flutes = max(int(round(dia * 0.42 / 2) * 2), 16)
    band = smooth(Rc + R * 0.02, Rc + R * 0.09, r) * smooth(0.0, R * 0.07, edge)
    h = R * 0.16 * smooth(0.0, R * 0.16, edge)
    h = h - R * 0.030 * band * (0.5 - 0.5 * np.cos(th * flutes)) ** 1.4
    diff, spec = cv.shade(h, 28.0)
    skirt = rgb(T, "knob_skirt")[None, None, :] * np.clip(0.30 + 0.90 * diff, 0.05, 3.0)[..., None]
    skirt = skirt + (spec * 0.42)[..., None]
    cv.paint(sl, skirt, cv.aa(r - R))

    # seat shadow where the cap meets the skirt
    cv.paint(sl, BLACK, soft(np.abs(r - Rc) - 0.6, 1.8) * 0.55 * cv.aa(r - R))

    # cap: spun aluminium. Two bright wedges along the light axis, fine lathe rings.
    a = th - math.atan2(ly, lx)
    lobe = (0.5 + 0.5 * np.cos(2 * a)) ** 2.6
    wedge = 0.34 + 0.58 * lobe * (0.86 + 0.14 * np.cos(a))
    wedge += 0.07 * (0.5 + 0.5 * np.cos(4 * a + 0.9)) ** 5
    rings = noise((4096,), seed)
    rings = np.convolve(rings, np.ones(3, np.float32) / 3, mode="same")
    ring = rings[np.clip((r * cv.s * 1.5).astype(np.int32), 0, 4095)] * 0.030
    streak = noise(X.shape, seed + 7) * 0.012
    hc = R * 0.07 * smooth(0.0, R * 0.075, Rc - r) + R * 0.012 * (1.0 - (r / Rc) ** 2)
    dc, sc = cv.shade(hc, 60.0)
    cap = rgb(T, "knob_cap")[None, None, :] * ((wedge + ring + streak) * np.clip(0.25 + 0.75 * dc, 0.1, 2.4))[..., None]
    cap = cap + (sc * 0.55)[..., None]
    cv.paint(sl, cap, cv.aa(r - Rc))

    if pointer:
        knob_pointer(cv, cx, cy, dia, angle_deg)


POINTER_IN, POINTER_OUT, POINTER_HALF_W = 0.36, 0.90, 0.050  # fractions of cap radius / knob radius


def knob_pointer(cv, cx, cy, dia, angle_deg):
    """Engraved pointer. The plug-in draws the same two strokes in code."""
    R = dia * 0.5
    Rc = R * cv.T["knob"]["cap_ratio"]
    sl, X, Y = cv.window(cx - R, cy - R, cx + R, cy + R)
    ang = math.radians(angle_deg)
    ux, uy = math.sin(ang), -math.cos(ang)
    ax, ay = cx + ux * Rc * POINTER_IN, cy + uy * Rc * POINTER_IN
    bx, by = cx + ux * Rc * POINTER_OUT, cy + uy * Rc * POINTER_OUT
    wdt = max(R * POINTER_HALF_W, 1.1)
    cv.paint(sl, WHITE, cv.aa(sd_segment(X, Y, ax + 0.7, ay + 0.8, bx + 0.7, by + 0.8) - wdt) * 0.55)
    cv.paint(sl, np.array([0.05, 0.05, 0.06], np.float32), cv.aa(sd_segment(X, Y, ax, ay, bx, by) - wdt))


def scale_ring(cv, cx, cy, dia, labels, size, dot_r=1.3, dot_gap=5.0, mark=None):
    """Printed scale: numerals on an arc with dots between them. `mark` is the numeral that gets an accent dot."""
    T = cv.T
    R = dia * 0.5
    a0, a1 = T["knob"]["min_angle"], T["knob"]["max_angle"]
    n = len(labels)
    for i, lab in enumerate(labels):
        ang = math.radians(a0 + (a1 - a0) * i / (n - 1))
        ux, uy = math.sin(ang), -math.cos(ang)
        if lab:
            cv.text(cx + ux * (R + size * 1.75), cy + uy * (R + size * 1.75), lab, size, rgb(T, "text_dim"), "cond_bold")
        px, py = cx + ux * (R + dot_gap), cy + uy * (R + dot_gap)
        sl, X, Y = cv.window(px - 4, py - 4, px + 4, py + 4)
        color = "accent" if mark and lab == mark else "text" if lab else "text_faint"
        cv.paint(sl, rgb(T, color), cv.aa(sd_circle(X, Y, px, py, dot_r if lab else dot_r * 0.75)))


def travel_track(cv, cx, cy, dia):
    """Milled groove the plug-in lights from the counter-clockwise stop to the pointer."""
    T = cv.T
    r = dia * 0.5 + T["knob"]["arc_gap"]
    a0, a1 = math.radians(T["knob"]["min_angle"]), math.radians(T["knob"]["max_angle"])

    def groove(X, Y):
        ang = np.clip(np.arctan2(X, -Y), a0, a1)
        return np.hypot(X - r * np.sin(ang), Y + r * np.cos(ang)) - 1.5

    sl, X, Y = cv.window(cx - r - 4, cy - r - 4, cx + r + 4, cy + r + 4)
    X, Y = X - cx, Y - cy
    cv.paint(sl, WHITE, cv.aa(groove(X - 0.5, Y - 0.6)) * 0.13)
    cv.paint(sl, BLACK, cv.aa(groove(X, Y)) * 0.80)


def keycap(cv, x0, y0, x1, y1, label, state="default", size=None, rad=4.0):
    """Moulded key. States: default, hover, active (latched and backlit), latched (no backlight: OFF), disabled."""
    T = cv.T
    size = size or T["type"]["label"]
    active = state in ("active", "latched")
    dy = 1.0 if active else 0.0
    y0, y1 = y0 + dy, y1 + dy
    sl, X, Y = cv.window(x0 - 8, y0 - 8, x1 + 12, y1 + 14)
    d = sd_rrect(X, Y, x0, y0, x1, y1, rad)
    lift = 1.2 if active else 2.6
    lx, ly, _ = cv.L
    cv.paint(sl, BLACK, soft(sd_rrect(X, Y, x0 - lx * lift, y0 - ly * lift * 1.3, x1 - lx * lift, y1 - ly * lift * 1.3, rad), lift * 1.3) * 0.75)
    h = 2.4 * smooth(0.0, 3.2, -d)
    diff, spec = cv.shade(h, 22.0)
    base = rgb(T, "key") * {"default": 1.0, "hover": 1.22, "active": 0.70, "latched": 0.70, "disabled": 0.80}[state]
    t = ((Y - y0) / (y1 - y0))[..., None]
    col = base[None, None, :] * (1.10 - 0.22 * t) * np.clip(0.25 + 0.75 * diff, 0.05, 3.0)[..., None]
    col = col + (spec * 0.16)[..., None]
    cv.paint(sl, col, cv.aa(d))
    mx, my = (x0 + x1) * 0.5, (y0 + y1) * 0.5
    if state == "active":
        cv.glow(sl, rgb(T, "accent"), np.exp(-(((X - mx) / ((x1 - x0) * 0.55)) ** 2 + ((Y - my) / ((y1 - y0) * 0.75)) ** 2)) * cv.aa(d) * 0.10)
        cv.text(mx, my, label, size, rgb(T, "accent"), "cond_bold", glow=0.55)
    else:
        cv.text(mx, my, label, size, rgb(T, "text"), "cond_bold", alpha={"default": 0.78, "hover": 1.0, "latched": 1.0, "disabled": 0.30}[state])


def segment_rects(x0, y0, x1, y1, n):
    w = (x1 - x0 - 6.0) / n
    return [(x0 + 3 + i * w + 1, y0 + 3, x0 + 3 + (i + 1) * w - 1, y1 - 3) for i in range(n)]


def segmented(cv, x0, y0, x1, y1, labels, active_idx, state=None):
    """Keys sharing one milled track. `state` forces every key into one state."""
    T = cv.T
    well(cv, x0, y0, x1, y1, 6.0, rgb(T, "well"), depth=2.0)
    for i, (lab, r) in enumerate(zip(labels, segment_rects(x0, y0, x1, y1, len(labels)))):
        keycap(cv, *r, lab, "latched" if state == "active" and lab == "OFF" else state or ("active" if i == active_idx else "default"), size=T["type"]["caption"], rad=3.0)


def meter_geometry(T, rect):
    """Dial geometry shared by the renderer and the generated C++ header."""
    x0, y0, x1, y1 = rect
    M = T["meter"]
    ix0, iy0, ix1, iy1 = x0 + M["inset"], y0 + M["inset"], x1 - M["inset"], y1 - M["inset"]
    hh = iy1 - iy0
    return {
        "face": (ix0, iy0, ix1, iy1),
        "pivot": ((ix0 + ix1) * 0.5, iy1 + hh * M["pivot_drop"]),
        "arc_r": hh * M["arc_ratio"],
        "sweep": math.radians(M["sweep_deg"]),
        "needle_len": hh * M["arc_ratio"] + M["needle_over"],
    }


def meter_base(cv, x0, y0, x1, y1):
    """Static part: raised bezel, backlit cream dial, printed scale."""
    T = cv.T
    G = meter_geometry(T, (x0, y0, x1, y1))
    sl, X, Y = cv.window(x0 - 10, y0 - 10, x1 + 16, y1 + 18)
    lx, ly, _ = cv.L
    ix0, iy0, ix1, iy1 = G["face"]
    do = sd_rrect(X, Y, x0, y0, x1, y1, 8.0)
    di = sd_rrect(X, Y, ix0, iy0, ix1, iy1, 3.0)
    cv.paint(sl, BLACK, soft(sd_rrect(X, Y, x0 - lx * 3, y0 - ly * 4, x1 - lx * 3, y1 - ly * 4, 8.0), 5.0) * 0.70)
    h = 3.2 * smooth(0.0, 3.0, -do) - 5.0 * smooth(-1.0, 3.5, -di)
    diff, spec = cv.shade(h, 30.0)
    bez = rgb(T, "meter_bezel")[None, None, :] * np.clip(0.30 + 0.90 * diff, 0.05, 3.2)[..., None] + (spec * 0.28)[..., None]
    cv.paint(sl, bez, cv.aa(do))

    face = cv.aa(di)
    w, hh = ix1 - ix0, iy1 - iy0
    mx = (ix0 + ix1) * 0.5
    lamp = np.exp(-((X - mx) / (w * 0.50)) ** 2 - ((Y - (iy0 + hh * 0.18)) / (hh * 0.95)) ** 2)
    col = rgb(T, "meter_face_lo")[None, None, :] + (rgb(T, "meter_face_hi") - rgb(T, "meter_face_lo"))[None, None, :] * lamp[..., None]
    col = col + (noise(X.shape, 0x5EED) * 0.008)[..., None]
    cv.paint(sl, col, face)

    (px, py), Ra, sweep = G["pivot"], G["arc_r"], G["sweep"]
    ink = rgb(T, "meter_ink")
    red = rgb(T, "danger") * 0.86
    rr = np.hypot(X - px, Y - py)
    ta = np.arctan2(X - px, -(Y - py))
    in_arc = np.clip((sweep - np.abs(ta)) * rr * cv.s + 0.5, 0, 1)
    zero = -sweep + 2 * sweep * 0.625
    cv.paint(sl, ink, cv.aa(np.abs(rr - Ra) - 0.6) * in_arc * np.clip((zero - ta) * rr * cv.s + 0.5, 0, 1) * face)
    cv.paint(sl, red, cv.aa(np.abs(rr - (Ra + 2.2)) - 2.4) * in_arc * np.clip((ta - zero) * rr * cv.s + 0.5, 0, 1) * face)
    labels = ["20", "10", "7", "5", "3", "0", "1", "2", "3"]
    for i, lab in enumerate(labels):
        ang = -sweep + 2 * sweep * i / 8.0
        ux, uy = math.sin(ang), -math.cos(ang)
        hot = i > 5
        seg = sd_segment(X, Y, px + ux * Ra, py + uy * Ra, px + ux * (Ra + 7.0), py + uy * (Ra + 7.0))
        cv.paint(sl, red if hot else ink, cv.aa(seg - 0.65) * face)
        cv.text(px + ux * (Ra + 16.0), py + uy * (Ra + 16.0), lab, T["type"]["caption"], red if hot else ink, "cond_bold")
    for i in range(8):  # minor ticks
        ang = -sweep + 2 * sweep * (i + 0.5) / 8.0
        ux, uy = math.sin(ang), -math.cos(ang)
        seg = sd_segment(X, Y, px + ux * Ra, py + uy * Ra, px + ux * (Ra + 3.5), py + uy * (Ra + 3.5))
        cv.paint(sl, red if i >= 5 else ink, cv.aa(seg - 0.45) * face * 0.8)


def meter_needle(cv, x0, y0, x1, y1, frac, mode="GR"):
    """Mock-up only: the plug-in draws the needle and the mode text in code."""
    T = cv.T
    G = meter_geometry(T, (x0, y0, x1, y1))
    sl, X, Y = cv.window(x0, y0, x1, y1)
    ix0, iy0, ix1, iy1 = G["face"]
    face = cv.aa(sd_rrect(X, Y, ix0, iy0, ix1, iy1, 3.0))
    ink = rgb(T, "meter_ink")
    cv.text(ix0 + 12, iy1 - 12, mode, T["type"]["label"], ink, "cond_bold", anchor="lm")
    cv.text(ix1 - 12, iy1 - 12, "dB", T["type"]["caption"], ink, "cond_bold", anchor="rm", alpha=0.75)
    (px, py) = G["pivot"]
    ang = -G["sweep"] + 2 * G["sweep"] * frac
    ux, uy = math.sin(ang), -math.cos(ang)
    tipx, tipy = px + ux * G["needle_len"], py + uy * G["needle_len"]
    cv.paint(sl, BLACK, soft(sd_segment(X, Y, px + 3, py + 4, tipx + 3, tipy + 4) - 0.6, 1.6) * face * 0.40)
    cv.paint(sl, np.array([0.10, 0.07, 0.05], np.float32), cv.aa(sd_segment(X, Y, px, py, tipx, tipy) - 0.75) * face)


def meter_top(cv, x0, y0, x1, y1):
    """Everything above the needle: movement cover, bezel shadow, glass."""
    T = cv.T
    G = meter_geometry(T, (x0, y0, x1, y1))
    sl, X, Y = cv.window(x0, y0, x1, y1)
    ix0, iy0, ix1, iy1 = G["face"]
    face = cv.aa(sd_rrect(X, Y, ix0, iy0, ix1, iy1, 3.0))
    w, hh = ix1 - ix0, iy1 - iy0
    mx = (ix0 + ix1) * 0.5
    cover = sd_circle(X, Y, mx, iy1 + hh * 0.14, hh * 0.24)
    cv.paint(sl, BLACK, soft(sd_circle(X, Y, mx + 2, iy1 + hh * 0.14 + 3, hh * 0.24), 3.0) * face * 0.45)
    cv.paint(sl, np.array([0.055, 0.055, 0.062], np.float32), cv.aa(cover) * face)
    cv.paint(sl, WHITE, cv.aa(np.abs(cover) - 0.5) * face * np.clip(-(X - mx) * 0.02 + 0.3, 0, 1) * 0.25)
    dsh = sd_rrect(X, Y, ix0 + 3.5, iy0 + 4.5, ix1 + 60, iy1 + 60, 3.0)
    cv.paint(sl, BLACK, (1.0 - soft(dsh, 4.0)) * face * 0.42)
    cv.paint(sl, WHITE, (1.0 - smooth(iy0, iy0 + hh * 0.55, Y)) * face * 0.085)
    band = np.exp(-(((X - ix0) - (Y - iy0) * 0.55 - w * 0.20) / (w * 0.055)) ** 2)
    cv.paint(sl, WHITE, band * face * 0.050)
    cv.paint(sl, BLACK, smooth(hh * 0.25, hh * 0.95, np.hypot((X - mx) * hh / w, Y - (iy0 + hh * 0.4))) * face * 0.16)


def meter(cv, x0, y0, x1, y1, needle=0.56, mode="GR"):
    """Complete meter for the tile and the mock-ups."""
    meter_base(cv, x0, y0, x1, y1)
    meter_needle(cv, x0, y0, x1, y1, needle, mode)
    meter_top(cv, x0, y0, x1, y1)


def readout(cv, cx, cy, s):
    """Value bubble shown only while a control is hovered or dragged."""
    T = cv.T
    size = T["type"]["body"]
    tw = cv.font("sans", size).getlength(s) / cv.s
    w, h = tw + 20, 22.0
    sl, X, Y = cv.window(cx - w / 2 - 8, cy - h / 2 - 8, cx + w / 2 + 10, cy + h / 2 + 12)
    d = sd_rrect(X, Y, cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2, h / 2)
    cv.paint(sl, BLACK, soft(sd_rrect(X, Y, cx - w / 2 + 1, cy - h / 2 + 3, cx + w / 2 + 1, cy + h / 2 + 3, h / 2), 4.0) * 0.6)
    cv.paint(sl, np.array([0.045, 0.047, 0.055], np.float32), cv.aa(d) * 0.96)
    cv.paint(sl, rgb(T, "accent"), cv.aa(np.abs(d + 0.5) - 0.5) * 0.45)
    cv.text(cx, cy, s, size, rgb(T, "accent"), "sans")


def dropdown(cv, x0, y0, x1, y1, label, state="default"):
    T = cv.T
    keycap(cv, x0, y0, x1, y1, "", state, rad=4.0)
    if label:
        cv.text(x0 + 10, (y0 + y1) / 2, label, T["type"]["label"], rgb(T, "text"), "cond_bold", anchor="lm")
    cx, cy = x1 - 12, (y0 + y1) / 2
    sl, X, Y = cv.window(cx - 6, cy - 5, cx + 6, cy + 5)
    tri = np.maximum(np.abs(X - cx) * 0.9 + (Y - cy) * 0.9 - 2.4, -(Y - cy) - 2.0)
    cv.paint(sl, rgb(T, "text_dim"), cv.aa(tri))


# ---------------------------------------------------------------------------
# Style tile
# ---------------------------------------------------------------------------
def tile(out_path, scale=2.0, tokens_path=TOKENS):
    T = load_tokens(tokens_path)
    W, H = 1000, 560
    cv = Canvas(W, H, scale, T)
    ty = T["type"]
    text, dim, faint = rgb(T, "text"), rgb(T, "text_dim"), rgb(T, "text_faint")

    panel(cv, 0, 0, W, H, rgb(T, "surface_top"), rgb(T, "surface_bottom"), 0x1176)

    # toolbar
    panel(cv, 0, 0, W, 36, rgb(T, "toolbar"), rgb(T, "toolbar") * 0.86, 0x70, grain=0.4)
    sl, X, Y = cv.window(0, 34, W, 38)
    cv.paint(sl, BLACK, cv.aa(np.abs(Y - 36.0) - 0.5) * 0.7)
    cv.paint(sl, WHITE, cv.aa(np.abs(Y - 37.0) - 0.5) * 0.07)
    cv.text(20, 18, "EE-1176", ty["body"], text, "cond_bold", anchor="lm", tracking=0.08)
    cv.text(76, 18, "mkii", ty["caption"], dim, "cond", anchor="lm")
    dropdown(cv, 130, 6, 300, 30, "Vocal Smooth")
    cv.text(330, 18, "REVISION", ty["caption"], dim, "cond_bold", anchor="lm", tracking=0.06)
    segmented(cv, 388, 4, 470, 32, ["E", "A"], 0)
    cv.text(496, 18, "OVERSAMPLING", ty["caption"], dim, "cond_bold", anchor="lm", tracking=0.06)
    segmented(cv, 578, 4, 692, 32, ["1x", "2x", "4x"], 1)
    dropdown(cv, 906, 6, 980, 30, "100%")

    # signature: INPUT and OUTPUT share one milled pocket
    hero = T["knob"]["hero"]
    well(cv, 28, 58, 380, 312, 26.0, rgb(T, "well"), depth=3.5)
    gain = ["48", "", "36", "", "30", "", "24", "", "18", "", "12", "", "6", "", "0"]
    for cx, name, ang in ((120, "INPUT", -38.0), (288, "OUTPUT", 64.0)):
        scale_ring(cv, cx, 170, hero, gain, ty["caption"])
        knob(cv, cx, 170, hero, 0xA1 + cx, ang)
        cv.text(cx, 282, name, ty["body"], text, "cond_bold", tracking=0.10)
    readout(cv, 120, 252, "+8.0 dB")

    # standard knobs
    std = T["knob"]["standard"]
    times = ["1", "", "", "3", "", "", "5", "", "", "7"]
    for cy, name, ang in ((120, "ATTACK", 20.0), (246, "RELEASE", -70.0)):
        cv.text(446, cy - 54, name, ty["label"], dim, "cond_bold", tracking=0.08)
        scale_ring(cv, 446, cy, std, times, ty["caption"], dot_r=1.1)
        knob(cv, 446, cy, std, 0xB2 + cy, ang)

    # ratio keys
    kw, kh = T["key"]["ratio"]
    cv.text(548, 66, "RATIO", ty["label"], dim, "cond_bold", tracking=0.08)
    for i, (lab, st) in enumerate((("20", "default"), ("12", "hover"), ("8", "default"), ("4", "active"), ("ALL", "default"))):
        y = 84 + i * (kh + 8) + (8 if i == 4 else 0)
        keycap(cv, 548 - kw / 2, y, 548 + kw / 2, y + kh, lab, st)

    # meter and its mode keys
    meter(cv, 612, 72, 872, 232)
    cv.text(742, 256, "1176 FET LIMITING AMPLIFIER", ty["caption"], dim, "cond_bold", tracking=0.10)
    cv.text(742, 284, "EON Audio", ty["value"], text, "cond_bold", tracking=0.02)
    cv.text(932, 66, "METER", ty["label"], dim, "cond_bold", tracking=0.08)
    for i, (lab, st) in enumerate((("GR", "active"), ("+8", "default"), ("+4", "default"), ("OFF", "disabled"))):
        y = 84 + i * (kh + 8)
        keycap(cv, 932 - kw / 2, y, 932 + kw / 2, y + kh, lab, st)

    # extension strip
    panel(cv, 0, 336, W, 412, rgb(T, "strip"), rgb(T, "strip") * 0.82, 0x51, grain=0.5)
    sl, X, Y = cv.window(0, 334, W, 340)
    cv.paint(sl, BLACK, cv.aa(np.abs(Y - 336.0) - 0.5) * 0.75)
    cv.paint(sl, WHITE, cv.aa(np.abs(Y - 337.0) - 0.5) * 0.06)
    util = T["knob"]["utility"]
    for cx, name, ang in ((80, "MIX", 150.0), (240, "HEADROOM", 0.0), (400, "SC TILT", -150.0)):
        knob(cv, cx, 374, util, 0xC3 + cx, ang)
        cv.text(cx + 30, 374, name, ty["label"], dim, "cond_bold", anchor="lm", tracking=0.08)
    cv.text(560, 374, "COLOR BOX", ty["label"], dim, "cond_bold", anchor="lm", tracking=0.08)
    segmented(cv, 640, 360, 740, 388, ["OFF", "ON"], 0)

    # reference rows: key states, type scale, colour tokens
    cv.text(28, 436, "KEY STATES", ty["caption"], faint, "cond_bold", anchor="lm", tracking=0.10)
    for i, st in enumerate(("default", "hover", "active", "disabled")):
        keycap(cv, 28 + i * 64, 452, 28 + i * 64 + kw, 452 + kh, "20", st)
        cv.text(28 + i * 64 + kw / 2, 498, st, ty["caption"], faint, "cond")
    cv.text(320, 436, "TYPE", ty["caption"], faint, "cond_bold", anchor="lm", tracking=0.10)
    x = 320.0
    for name in ("value", "body", "label", "caption"):
        x += cv.text(x, 468, f"{name} {ty[name]:g}", ty[name], text, "cond_bold", anchor="lm") + 18
    cv.text(320, 498, "Roboto Condensed Bold for panel print, Roboto Regular for values", ty["caption"], faint, "cond", anchor="lm")
    cv.text(28, 524, "COLOR", ty["caption"], faint, "cond_bold", anchor="lm", tracking=0.10)
    for i, name in enumerate(("surface_top", "well", "key", "knob_cap", "text", "text_dim", "accent", "danger", "rev_a", "meter_face_hi")):
        sx = 80 + i * 92
        sl, X, Y = cv.window(sx - 2, 514, sx + 20, 536)
        d = sd_rrect(X, Y, sx, 516, sx + 16, 532, 3.0)
        cv.paint(sl, rgb(T, name), cv.aa(d))
        cv.paint(sl, WHITE, cv.aa(np.abs(d) - 0.5) * 0.18)
        cv.text(sx + 22, 524, name, ty["caption"], faint, "cond", anchor="lm")

    cv.save(out_path)
    return cv.W, cv.H


# ---------------------------------------------------------------------------
# Layout mockups (approval gate 2). Same parts, three canvases.
# ---------------------------------------------------------------------------
GAIN_SCALE = ["48", "", "36", "", "30", "", "24", "", "18", "", "12", "", "6", "", "0"]
TIME_SCALE = ["1", "", "", "3", "", "", "5", "", "", "7"]


def _rule(cv, y, w):
    sl, X, Y = cv.window(0, y - 2, w, y + 3)
    cv.paint(sl, BLACK, cv.aa(np.abs(Y - y) - 0.5) * 0.75)
    cv.paint(sl, WHITE, cv.aa(np.abs(Y - (y + 1.0)) - 0.5) * 0.06)


def _label(cv, x, y, s, anchor="mm"):
    cv.text(x, y, s, cv.T["type"]["label"], rgb(cv.T, "text_dim"), "cond_bold", anchor=anchor, tracking=0.08)


def _hero(cv, cx, cy, name, ang, label_dy=112):
    ty = cv.T["type"]
    scale_ring(cv, cx, cy, cv.T["knob"]["hero"], GAIN_SCALE, ty["caption"])
    knob(cv, cx, cy, cv.T["knob"]["hero"], 0xA1 + int(cx), ang)
    cv.text(cx, cy + label_dy, name, ty["body"], rgb(cv.T, "text"), "cond_bold", tracking=0.10)


def _std(cv, cx, cy, name, ang, label_dy=-54):
    _label(cv, cx, cy + label_dy, name)
    scale_ring(cv, cx, cy, cv.T["knob"]["standard"], TIME_SCALE, cv.T["type"]["caption"], dot_r=1.1)
    knob(cv, cx, cy, cv.T["knob"]["standard"], 0xB2 + int(cy), ang)


def _util(cv, cx, cy, name, ang):
    knob(cv, cx, cy, cv.T["knob"]["utility"], 0xC3 + int(cx), ang)
    _label(cv, cx + 28, cy, name, "lm")


def _keys(cv, x, y, labels, active, kw, kh, gap, horizontal):
    for i, lab in enumerate(labels):
        kx, ky = (x + i * (kw + gap), y) if horizontal else (x, y + i * (kh + gap))
        keycap(cv, kx, ky, kx + kw, ky + kh, lab, "active" if i == active else "default")


def _toolbar(cv, w, items):
    T = cv.T
    ty = T["type"]
    panel(cv, 0, 0, w, 36, rgb(T, "toolbar"), rgb(T, "toolbar") * 0.86, 0x70, grain=0.4)
    _rule(cv, 36.0, w)
    cv.text(16, 18, "EE-1176", ty["body"], rgb(T, "text"), "cond_bold", anchor="lm", tracking=0.08)
    cv.text(72, 18, "mkii", ty["caption"], rgb(T, "text_dim"), "cond", anchor="lm")
    for it in items:
        if it[0] == "drop":
            dropdown(cv, it[1], 6, it[2], 30, it[3])
        else:
            cv.text(it[1], 18, it[3], ty["caption"], rgb(T, "text_dim"), "cond_bold", anchor="rm", tracking=0.06)
            segmented(cv, it[1] + 6, 4, it[2], 32, it[4], it[5])


def _wordmark(cv, cx, y, lines):
    ty = cv.T["type"]
    for i, s in enumerate(lines):
        cv.text(cx, y + i * 14, s, ty["caption"], rgb(cv.T, "text_dim"), "cond_bold", tracking=0.10)
    cv.text(cx, y + len(lines) * 14 + 14, "EON Audio", ty["value"], rgb(cv.T, "text"), "cond_bold", tracking=0.02)


def _base(w, h, scale, T):
    cv = Canvas(w, h, scale, T)
    panel(cv, 0, 0, w, h, rgb(T, "surface_top"), rgb(T, "surface_bottom"), 0x1176)
    return cv


def _strip(cv, w, y0, y1):
    T = cv.T
    panel(cv, 0, y0, w, y1, rgb(T, "strip"), rgb(T, "strip") * 0.82, 0x51, grain=0.5)
    _rule(cv, float(y0), w)


def mockup_a(T, scale):
    """Wide: the rack proportion, narrowed from 1180 to 960."""
    w, h = 960, 372
    cv = _base(w, h, scale, T)
    kw, kh = T["key"]["ratio"]
    _toolbar(cv, w, [("drop", 124, 284, "Vocal Smooth"), ("seg", 362, 438, "REVISION", ["E", "A"], 0),
                     ("seg", 542, 650, "OVERSAMPLING", ["1x", "2x", "4x"], 1), ("drop", 874, 944, "100%")])
    well(cv, 20, 48, 360, 288, 26.0, rgb(T, "well"), depth=3.5)
    _hero(cv, 110, 152, "INPUT", -38.0)
    _hero(cv, 270, 152, "OUTPUT", 64.0)
    _std(cv, 414, 112, "ATTACK", 20.0)
    _std(cv, 414, 228, "RELEASE", -70.0)
    _label(cv, 496, 60, "RATIO")
    _keys(cv, 496 - kw / 2, 76, ["20", "12", "8", "4"], 3, kw, kh, 8, False)
    keycap(cv, 496 - kw / 2, 244, 496 + kw / 2, 276, "ALL")
    meter(cv, 548, 56, 824, 216)
    _wordmark(cv, 686, 236, ["1176 FET LIMITING AMPLIFIER"])
    _label(cv, 892, 60, "METER")
    _keys(cv, 892 - kw / 2, 76, ["GR", "+8", "+4", "OFF"], 0, kw, kh, 8, False)
    _strip(cv, w, 300, h)
    _util(cv, 56, 336, "MIX", 150.0)
    _util(cv, 216, 336, "HEADROOM", 0.0)
    _util(cv, 396, 336, "SC TILT", -150.0)
    _label(cv, 572, 336, "COLOR BOX", "lm")
    segmented(cv, 648, 322, 748, 350, ["OFF", "ON"], 0)
    return cv


def mockup_b(T, scale):
    """Two rows: knobs and meter on top, timing and ratio below."""
    w, h = 760, 476
    cv = _base(w, h, scale, T)
    kw, kh = T["key"]["ratio"]
    _toolbar(cv, w, [("drop", 104, 244, "Vocal Smooth"), ("seg", 312, 380, "REVISION", ["E", "A"], 0),
                     ("seg", 474, 576, "OVERSAMPLING", ["1x", "2x", "4x"], 1), ("drop", 676, 744, "100%")])
    well(cv, 20, 50, 372, 286, 26.0, rgb(T, "well"), depth=3.5)
    _hero(cv, 114, 152, "INPUT", -38.0)
    _hero(cv, 278, 152, "OUTPUT", 64.0)
    meter(cv, 400, 54, 740, 240)
    _keys(cv, 440, 250, ["GR", "+8", "+4", "OFF"], 0, 60, 32, 6, True)
    _rule(cv, 298.0, w)
    _std(cv, 70, 354, "ATTACK", 20.0, label_dy=-46)
    _std(cv, 196, 354, "RELEASE", -70.0, label_dy=-46)
    _label(cv, 280, 310, "RATIO", "lm")
    _keys(cv, 280, 342, ["20", "12", "8", "4"], 3, kw, kh, 6, True)
    keycap(cv, 280 + 4 * (kw + 6) + 8, 342, 280 + 5 * (kw + 6) + 2, 374, "ALL")
    _wordmark(cv, 664, 330, ["1176 FET", "LIMITING AMPLIFIER"])
    _strip(cv, w, 404, h)
    _util(cv, 44, 440, "MIX", 150.0)
    _util(cv, 176, 440, "HEADROOM", 0.0)
    _util(cv, 348, 440, "SC TILT", -150.0)
    _label(cv, 500, 440, "COLOR BOX", "lm")
    segmented(cv, 576, 426, 676, 454, ["OFF", "ON"], 0)
    return cv


def mockup_c(T, scale):
    """Compact module: meter and keys on top, all four knobs in one pocket."""
    w, h = 600, 528
    cv = _base(w, h, scale, T)
    ty = T["type"]
    _toolbar(cv, w, [("drop", 110, 270, "Vocal Smooth"), ("drop", 516, 584, "100%")])
    meter(cv, 20, 48, 300, 208)
    _label(cv, 322, 58, "RATIO", "lm")
    _keys(cv, 322, 70, ["20", "12", "8", "4", "ALL"], 3, 46, 32, 6, True)
    _label(cv, 322, 118, "METER", "lm")
    _keys(cv, 322, 130, ["GR", "+8", "+4", "OFF"], 0, 46, 32, 6, True)
    cv.text(322, 188, "EON Audio", ty["body"], rgb(T, "text"), "cond_bold", anchor="lm", tracking=0.02)
    cv.text(388, 188, "1176 FET LIMITING AMPLIFIER", ty["caption"], rgb(T, "text_dim"), "cond_bold", anchor="lm", tracking=0.06)
    well(cv, 20, 218, 580, 432, 26.0, rgb(T, "well"), depth=3.5)
    _hero(cv, 116, 312, "INPUT", -38.0, label_dy=100)
    _hero(cv, 484, 312, "OUTPUT", 64.0, label_dy=100)
    _std(cv, 300, 276, "ATTACK", 20.0, label_dy=-44)
    _std(cv, 300, 376, "RELEASE", -70.0, label_dy=-44)
    _strip(cv, w, 440, h)
    _util(cv, 38, 464, "MIX", 150.0)
    _util(cv, 146, 464, "HEADROOM", 0.0)
    _util(cv, 290, 464, "SC TILT", -150.0)
    _label(cv, 404, 464, "COLOR BOX", "lm")
    segmented(cv, 478, 450, 578, 478, ["OFF", "ON"], 0)
    _label(cv, 20, 506, "REVISION", "lm")
    segmented(cv, 84, 492, 152, 520, ["E", "A"], 0)
    _label(cv, 186, 506, "OVERSAMPLING", "lm")
    segmented(cv, 276, 492, 378, 520, ["1x", "2x", "4x"], 1)
    return cv


MOCKUPS = {"a": mockup_a, "b": mockup_b, "c": mockup_c}


def mockups(outdir, tokens_path=TOKENS):
    """Write every layout candidate at 1x and 2x."""
    T = load_tokens(tokens_path)
    os.makedirs(outdir, exist_ok=True)
    done = []
    for key, fn in MOCKUPS.items():
        for scale in (1.0, 2.0):
            cv = fn(T, scale)
            name = f"layout-{key}-{cv.w}x{cv.h}@{scale:g}x.png"
            cv.save(os.path.join(outdir, name))
            done.append(name)
    return done


# ---------------------------------------------------------------------------
# Bake (phase 3): the approved layout A as plug-in assets plus a C++ header.
# ---------------------------------------------------------------------------
IMG_DIR = os.path.join(ROOT, "plugin", "Ee1176", "resources", "img")
HEADER = os.path.join(ROOT, "plugin", "Ee1176", "ui", "GeneratedLayout.h")
RUST_LAYOUT = os.path.join(ROOT, "plugin", "ee1176-ui", "src", "generated.rs")
KEY_PAD = (2, 2, 4, 5)   # left, top, right, bottom: room for the key's own shadow
SEG_PAD = (1, 1, 1, 3)
RATIO_LABELS = ["20", "12", "8", "4"]
METER_LABELS = ["GR", "+8", "+4", "OFF"]
REV_LABELS = ["E", "A"]
OS_LABELS = ["1x", "2x", "4x"]
COLOR_LABELS = ["OFF", "ON"]


def control_layout(T):
    """Every rectangle the plug-in needs, derived from the layout tokens."""
    L = T["layout"]
    kw, kh = T["key"]["ratio"]
    pitch = L["key_pitch"]
    hit = T["hit_min"] / 2.0

    def knob_entry(c, size):
        cx, cy = c
        dia = T["knob"][size]
        r = max(dia / 2.0, hit)
        if size == "hero":
            bounds, ro = (cx - 56, cy - 56, cx + 56, cy + 96), (cx - 42, cy + 71, cx + 42, cy + 93)
        elif size == "standard":
            # The bubble covers the title, not the 1 and 7 of the scale.
            bounds, ro = (cx - 44, cy - 66, cx + 44, cy + 30), (cx - 40, cy - 65, cx + 40, cy - 43)
        else:
            bounds, ro = (cx - 18, cy - 18, cx + 112, cy + 18), (cx + 24, cy - 11, cx + 110, cy + 11)
        return {"c": (cx, cy), "dia": dia, "bounds": bounds, "target": (cx - r, cy - r, cx + r, cy + r), "readout": ro}

    def column(origin, n):
        x, y = origin
        return [(x, y + i * pitch, x + kw, y + i * pitch + kh) for i in range(n)]

    ax, ay = L["ratio_all"]
    return {
        "knobs": {
            "Input": knob_entry(L["input"], "hero"), "Output": knob_entry(L["output"], "hero"),
            "Attack": knob_entry(L["attack"], "standard"), "Release": knob_entry(L["release"], "standard"),
            "Mix": knob_entry(L["mix"], "utility"), "Headroom": knob_entry(L["headroom"], "utility"),
            "Tilt": knob_entry(L["tilt"], "utility"),
        },
        "ratio": column(L["ratio_keys"], 4),
        "ratio_all": (ax, ay, ax + kw, ay + kh),
        "meter_keys": column(L["meter_keys"], 4),
        "revision": segment_rects(*L["revision"], 2),
        "oversampling": segment_rects(*L["oversampling"], 3),
        "color_box": segment_rects(*L["color_box"], 2),
        "preset": tuple(L["preset"]),
        "scale_menu": tuple(L["scale_menu"]),
    }


def _padded(r, pad):
    return (r[0] - pad[0], r[1] - pad[1], r[2] + pad[2], r[3] + pad[3])


def key_regions(T):
    """Padded rectangles that the on/hover plates keep; everything else is transparent."""
    C = control_layout(T)
    out = [_padded(r, KEY_PAD) for r in C["ratio"] + [C["ratio_all"]] + C["meter_keys"] + [C["preset"], C["scale_menu"]]]
    out += [_padded(r, SEG_PAD) for r in C["revision"] + C["oversampling"] + C["color_box"]]
    return out


def plate(T, scale, state="default"):
    """The whole static faceplate. `state` puts every key into one state."""
    L = T["layout"]
    C = control_layout(T)
    w, h = L["canvas"]
    ty = T["type"]
    cv = _base(w, h, scale, T)
    kstate = None if state == "default" else state

    panel(cv, 0, 0, w, L["toolbar_h"], rgb(T, "toolbar"), rgb(T, "toolbar") * 0.86, 0x70, grain=0.4)
    _rule(cv, float(L["toolbar_h"]), w)
    cv.text(16, 18, "EE-1176", ty["body"], rgb(T, "text"), "cond_bold", anchor="lm", tracking=0.08)
    cv.text(72, 18, "mkii", ty["caption"], rgb(T, "text_dim"), "cond", anchor="lm")
    dropdown(cv, *L["preset"], "", state)
    dropdown(cv, *L["scale_menu"], "", state)
    for key, name, labels in (("revision", "REVISION", REV_LABELS), ("oversampling", "OVERSAMPLING", OS_LABELS)):
        cv.text(L[key][0] - 6, 18, name, ty["caption"], rgb(T, "text_dim"), "cond_bold", anchor="rm", tracking=0.06)
        segmented(cv, *L[key], labels, -1, state=kstate)

    well(cv, *L["well"], 26.0, rgb(T, "well"), depth=3.5)
    for name in ("Input", "Output"):
        k = C["knobs"][name]
        scale_ring(cv, *k["c"], k["dia"], T["scale"][name.lower()], ty["caption"], dot_gap=7.5, mark="0")
        travel_track(cv, *k["c"], k["dia"])
        knob(cv, *k["c"], k["dia"], 0xA1 + int(k["c"][0]), pointer=False)
        cv.text(k["c"][0], k["c"][1] + 112, name.upper(), ty["body"], rgb(T, "text"), "cond_bold", tracking=0.10)
    for name in ("Attack", "Release"):
        k = C["knobs"][name]
        _label(cv, k["c"][0], k["c"][1] - 54, name.upper())
        scale_ring(cv, *k["c"], k["dia"], TIME_SCALE, ty["caption"], dot_r=1.1)
        knob(cv, *k["c"], k["dia"], 0xB2 + int(k["c"][1]), pointer=False)

    kw = T["key"]["ratio"][0]
    _label(cv, L["ratio_keys"][0] + kw / 2, L["ratio_keys"][1] - 16, "RATIO")
    for r, lab in zip(C["ratio"], RATIO_LABELS):
        keycap(cv, *r, lab, state)
    keycap(cv, *C["ratio_all"], "ALL", state)
    _label(cv, L["meter_keys"][0] + kw / 2, L["meter_keys"][1] - 16, "METER")
    for r, lab in zip(C["meter_keys"], METER_LABELS):
        keycap(cv, *r, lab, "latched" if state == "active" and lab == "OFF" else state)

    meter_base(cv, *L["meter"])
    _wordmark(cv, L["wordmark"][0], L["wordmark"][1], ["1176 FET LIMITING AMPLIFIER"])

    _strip(cv, w, L["strip_top"], h)
    for name, lab in (("Mix", "MIX"), ("Headroom", "HEADROOM"), ("Tilt", "SC TILT")):
        k = C["knobs"][name]
        knob(cv, *k["c"], k["dia"], 0xC3 + int(k["c"][0]), pointer=False)
        _label(cv, k["c"][0] + 28, k["c"][1], lab, "lm")
    cb = L["color_box"]
    _label(cv, cb[0] - 76, (cb[1] + cb[3]) / 2, "COLOR BOX", "lm")
    segmented(cv, *cb, COLOR_LABELS, -1, state=kstate)
    return cv


def _keep_only(cv, rects):
    m = np.zeros_like(cv.a)
    s = cv.s
    for x0, y0, x1, y1 in rects:
        m[int(round(y0 * s)):int(round(y1 * s)), int(round(x0 * s)):int(round(x1 * s))] = 1.0
    cv.a *= m
    cv.rgb *= m[..., None]


def _c(v):
    return f"{float(v):g}f" if float(v) != int(v) else f"{int(v)}.f"


def _rect(r):
    return "{" + ", ".join(_c(v) for v in r) + "}"


def write_header(T, path=HEADER):
    L = T["layout"]
    C = control_layout(T)
    G = meter_geometry(T, L["meter"])
    col = T["color"]
    o = []
    o.append("#pragma once")
    o.append("")
    o.append("// GENERATED by `tools/render_design_preview.py bake-plugin` from ui/design_tokens.json.")
    o.append("// Do not edit: change the tokens and bake again. No iPlug2 types on purpose.")
    o.append("")
    o.append("namespace eon {\nnamespace ds {\nnamespace gen {")
    o.append("")
    o.append("struct Rect { float l, t, r, b; };")
    o.append("struct Point { float x, y; };")
    o.append("struct Rgb { int r, g, b; };")
    o.append("")
    o.append(f"constexpr int kCanvasW = {L['canvas'][0]};")
    o.append(f"constexpr int kCanvasH = {L['canvas'][1]};")
    o.append(f"constexpr float kHitMin = {_c(T['hit_min'])};")
    o.append("")
    for name in ("caption", "label", "body", "value"):
        o.append(f"constexpr float kType{name.capitalize()} = {_c(T['type'][name])};")
    o.append("")
    for name, key in (("Text", "text"), ("TextDim", "text_dim"), ("Accent", "accent"), ("Danger", "danger"),
                      ("RevA", "rev_a"), ("MeterInk", "meter_ink")):
        o.append(f"constexpr Rgb k{name}{{{col[key][0]}, {col[key][1]}, {col[key][2]}}};")
    o.append("")
    o.append(f"constexpr float kKnobCapRatio = {_c(T['knob']['cap_ratio'])};")
    o.append(f"constexpr float kKnobArcGap = {_c(T['knob']['arc_gap'])};")
    o.append(f"constexpr float kKnobMinAngle = {_c(T['knob']['min_angle'])};")
    o.append(f"constexpr float kKnobMaxAngle = {_c(T['knob']['max_angle'])};")
    o.append(f"constexpr float kPointerIn = {_c(POINTER_IN)};    // fraction of the cap radius")
    o.append(f"constexpr float kPointerOut = {_c(POINTER_OUT)};")
    o.append(f"constexpr float kPointerHalfW = {_c(POINTER_HALF_W)}; // fraction of the knob radius")
    o.append("")
    o.append("struct Knob { Point c; float dia; Rect bounds, target, readout; };")
    for name, k in C["knobs"].items():
        o.append(f"constexpr Knob k{name}{{{{{_c(k['c'][0])}, {_c(k['c'][1])}}}, {_c(k['dia'])}, "
                 f"{_rect(k['bounds'])}, {_rect(k['target'])}, {_rect(k['readout'])}}};")
    o.append("")
    o.append("// Key rectangles, in the order the keys are printed.")
    for name, key, note in (("RatioKeys", "ratio", "top to bottom: 20, 12, 8, 4"), ("MeterKeys", "meter_keys", "GR, +8, +4, OFF"),
                            ("RevisionKeys", "revision", "E, A"), ("OversamplingKeys", "oversampling", "1x, 2x, 4x"),
                            ("ColorBoxKeys", "color_box", "OFF, ON")):
        o.append(f"constexpr Rect k{name}[{len(C[key])}] = {{{', '.join(_rect(r) for r in C[key])}}}; // {note}")
    o.append(f"constexpr Rect kRatioAll{_rect(C['ratio_all'])};")
    o.append(f"constexpr Rect kPreset{_rect(C['preset'])};")
    o.append(f"constexpr Rect kScaleMenu{_rect(C['scale_menu'])};")
    o.append(f"constexpr Rect kKeyPad{_rect(KEY_PAD)}; // l, t, r, b grown around a key when blitting its state")
    o.append(f"constexpr Rect kSegPad{_rect(SEG_PAD)};")
    o.append("")
    o.append(f"constexpr Rect kMeter{_rect(L['meter'])};")
    o.append(f"constexpr Rect kMeterFace{_rect(G['face'])};")
    o.append(f"constexpr Point kMeterPivot{{{_c(round(G['pivot'][0], 3))}, {_c(round(G['pivot'][1], 3))}}};")
    o.append(f"constexpr float kMeterArcR = {_c(round(G['arc_r'], 3))};")
    o.append(f"constexpr float kMeterSweepDeg = {_c(T['meter']['sweep_deg'])};")
    o.append(f"constexpr float kMeterNeedleLen = {_c(round(G['needle_len'], 3))};")
    o.append(f"constexpr Point kRevBadge{{{_c(L['rev_badge'][0])}, {_c(L['rev_badge'][1])}}};")
    o.append("")
    o.append(f"constexpr float kNeedleZeta = {_c(T['motion']['needle_zeta'])};")
    o.append(f"constexpr float kNeedleOmega = {_c(T['motion']['needle_omega'])};")
    o.append(f"constexpr float kReadoutHoldSec = {_c(T['motion']['readout_hold_s'])};")
    o.append("")
    o.append("} // namespace gen\n} // namespace ds\n} // namespace eon")
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(o) + "\n")


def write_rust(T, path=RUST_LAYOUT):
    """The same constants as write_header, as egui types for plugin/ee1176-ui."""
    L = T["layout"]
    C = control_layout(T)
    G = meter_geometry(T, L["meter"])

    def f(v):
        return repr(round(float(v), 3))

    def rect(r):
        return f"rect({', '.join(f(v) for v in r)})"

    def point(p):
        return f"pos2({f(p[0])}, {f(p[1])})"

    def pad(r):
        return f"[{', '.join(f(v) for v in r)}]"

    o = ["// GENERATED by `tools/render_design_preview.py bake-plugin` from plugin/Ee1176/ui/design_tokens.json.",
         "// Do not edit: change the tokens and bake again.", "",
         "use egui::{pos2, Color32, Pos2, Rect};", "",
         "const fn rect(l: f32, t: f32, r: f32, b: f32) -> Rect {",
         "    Rect::from_min_max(pos2(l, t), pos2(r, b))", "}", "",
         "pub struct Knob {", "    pub c: Pos2,", "    pub dia: f32,", "    pub target: Rect,", "    pub readout: Rect,", "}", "",
         f"pub const CANVAS: Rect = {rect((0, 0, *L['canvas']))};", f"pub const HIT_MIN: f32 = {f(T['hit_min'])};"]
    for name in ("caption", "label", "body"):
        o.append(f"pub const TYPE_{name.upper()}: f32 = {f(T['type'][name])};")
    for name in ("text", "text_dim", "accent", "danger", "rev_a", "meter_ink"):
        o.append(f"pub const {name.upper()}: Color32 = Color32::from_rgb({', '.join(str(v) for v in T['color'][name])});")
    for name, v in (("KNOB_CAP_RATIO", T["knob"]["cap_ratio"]), ("KNOB_ARC_GAP", T["knob"]["arc_gap"]),
                    ("KNOB_MIN_ANGLE", T["knob"]["min_angle"]), ("KNOB_MAX_ANGLE", T["knob"]["max_angle"]),
                    ("POINTER_IN", POINTER_IN), ("POINTER_OUT", POINTER_OUT), ("POINTER_HALF_W", POINTER_HALF_W),
                    ("METER_ARC_R", G["arc_r"]), ("METER_SWEEP_DEG", T["meter"]["sweep_deg"]),
                    ("METER_NEEDLE_LEN", G["needle_len"]), ("NEEDLE_ZETA", T["motion"]["needle_zeta"]),
                    ("NEEDLE_OMEGA", T["motion"]["needle_omega"]), ("READOUT_HOLD_SEC", T["motion"]["readout_hold_s"])):
        o.append(f"pub const {name}: f32 = {f(v)};")
    for name, k in C["knobs"].items():
        o.append(f"pub const {name.upper()}: Knob = Knob {{ c: {point(k['c'])}, dia: {f(k['dia'])}, "
                 f"target: {rect(k['target'])}, readout: {rect(k['readout'])} }};")
    o.append("// Keys in printed order: 20 12 8 4 ALL / GR +8 +4 OFF / E A / 1x 2x 4x / OFF ON.")
    for name, keys in (("RATIO_KEYS", C["ratio"] + [C["ratio_all"]]), ("METER_KEYS", C["meter_keys"]),
                       ("REVISION_KEYS", C["revision"]), ("OVERSAMPLING_KEYS", C["oversampling"]), ("COLOR_BOX_KEYS", C["color_box"])):
        o.append(f"pub const {name}: [Rect; {len(keys)}] = [{', '.join(rect(r) for r in keys)}];")
    for name, r in (("PRESET", C["preset"]), ("SCALE_MENU", C["scale_menu"]), ("METER", L["meter"]), ("METER_FACE", G["face"])):
        o.append(f"pub const {name}: Rect = {rect(r)};")
    o.append(f"pub const METER_PIVOT: Pos2 = {point(G['pivot'])};")
    o.append(f"pub const REV_BADGE: Pos2 = {point(L['rev_badge'])};")
    o.append("// left, top, right, bottom grown around a key when its state is copied from a plate")
    o.append(f"pub const KEY_PAD: [f32; 4] = {pad(KEY_PAD)};")
    o.append(f"pub const SEG_PAD: [f32; 4] = {pad(SEG_PAD)};")
    with open(path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(o) + "\n")


def bake(outdir=IMG_DIR, header=HEADER, tokens_path=TOKENS, rust_layout=RUST_LAYOUT):
    """Write the PNGs at 1x and 2x and regenerate the C++ and Rust layout constants."""
    T = load_tokens(tokens_path)
    os.makedirs(outdir, exist_ok=True)
    L = T["layout"]
    mx0, my0, mx1, my1 = L["meter"]
    done = []
    for scale, suffix in ((1.0, ""), (2.0, "@2x")):
        plate(T, scale).save(os.path.join(outdir, f"ee-panel{suffix}.png"), opaque=True)
        done.append(f"ee-panel{suffix}.png")
        for state, name in (("active", "ee-keys-on"), ("hover", "ee-keys-hover")):
            cv = plate(T, scale, state)
            _keep_only(cv, key_regions(T))
            cv.save(os.path.join(outdir, f"{name}{suffix}.png"))
            done.append(f"{name}{suffix}.png")
        top = Canvas(mx1 - mx0, my1 - my0, scale, T)
        meter_top(top, 0, 0, mx1 - mx0, my1 - my0)
        top.save(os.path.join(outdir, f"ee-meter-top{suffix}.png"))
        done.append(f"ee-meter-top{suffix}.png")
    write_header(T, header)
    write_rust(T, rust_layout)
    return done


def assembled(out_path, scale=2.0, tokens_path=TOKENS, img_dir=IMG_DIR):
    """Rebuild a frame from the baked files the way the plug-in does, as a check."""
    T = load_tokens(tokens_path)
    L = T["layout"]
    C = control_layout(T)
    suffix = "@2x" if scale == 2.0 else ""
    cv = plate(T, scale)

    def blit(name, r):
        img = np.asarray(Image.open(os.path.join(img_dir, f"{name}{suffix}.png")).convert("RGBA"), np.float32) / 255.0
        y0, y1, x0, x1 = (int(round(v * scale)) for v in (r[1], r[3], r[0], r[2]))
        sl = (slice(y0, y1), slice(x0, x1))
        cv.paint(sl, img[y0:y1, x0:x1, :3], img[y0:y1, x0:x1, 3])

    for r in (C["ratio"][3], C["meter_keys"][0]):
        blit("ee-keys-on", _padded(r, KEY_PAD))
    blit("ee-keys-hover", _padded(C["ratio"][1], KEY_PAD))
    for r in (C["revision"][0], C["oversampling"][1], C["color_box"][0]):
        blit("ee-keys-on", _padded(r, SEG_PAD))
    for name, ang in (("Input", -10.0), ("Output", 64.0), ("Attack", 20.0), ("Release", -70.0),
                      ("Mix", 150.0), ("Headroom", 0.0), ("Tilt", -150.0)):
        k = C["knobs"][name]
        knob_pointer(cv, *k["c"], k["dia"], ang)
    meter_needle(cv, *L["meter"], 0.56)
    top = np.asarray(Image.open(os.path.join(img_dir, f"ee-meter-top{suffix}.png")).convert("RGBA"), np.float32) / 255.0
    sl, _, _ = cv.window(*L["meter"])
    cv.paint(sl, top[..., :3], top[..., 3])
    ty = T["type"]
    cv.text(L["preset"][0] + 10, 18, "Vocal Smooth", ty["label"], rgb(T, "text"), "cond_bold", anchor="lm")
    cv.text(L["scale_menu"][0] + 10, 18, "100%", ty["label"], rgb(T, "text"), "cond_bold", anchor="lm")
    bx, by = L["rev_badge"]  # revision badge, as PanelFace.h draws it
    sl, X, Y = cv.window(bx - 22, by - 5, bx - 12, by + 5)
    cv.paint(sl, rgb(T, "accent"), cv.aa(sd_circle(X, Y, bx - 17, by, 3.0)))
    cv.text(bx - 10, by, "REV E", ty["label"], rgb(T, "text"), "cond_bold", anchor="lm")
    readout(cv, (C["knobs"]["Input"]["readout"][0] + C["knobs"]["Input"]["readout"][2]) / 2,
            (C["knobs"]["Input"]["readout"][1] + C["knobs"]["Input"]["readout"][3]) / 2, "+8.0 dB")
    cv.save(out_path, opaque=True)
    return cv.W, cv.H
