#!/usr/bin/env python3
"""Render the EE-1176 design system as a static preview image.

This mirrors ui/DesignSystem.h + ui/PanelFace.h token-for-token and
geometry-for-geometry so the intended faceplate can be reviewed without a
live host window. It is a specification artefact: the authoritative render is
always the plug-in itself.

Usage:
    python3 tools/render_design_preview.py out.png [scale]
"""

import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FONT_DIR = os.path.join(ROOT, "plugin", "Ee1176", "resources", "fonts")

W, H = 1180, 330
EAR_W = 36.0
MODERN_H = 64.0


# ---------------------------------------------------------------------------
# Tokens (mirror of ds::color / ds::type / ds::knob)
# ---------------------------------------------------------------------------
C = dict(
    face_top=(37, 37, 40), face_mid=(24, 24, 26), face_bot=(13, 13, 15),
    stripe_hi=(41, 76, 160), stripe_lo=(15, 32, 90), stripe_edge=(7, 16, 46),
    alu_hi=(216, 212, 202), alu_mid=(170, 165, 156), alu_lo=(90, 87, 82),
    screw=(92, 90, 86), screw_hi=(196, 194, 186),
    ink=(228, 226, 216), ink_dim=(154, 152, 144), ink_faint=(102, 100, 94),
    knob_hi=(252, 251, 248), knob_mid=(202, 199, 192), knob_lo=(112, 109, 104),
    knob_deep=(44, 43, 41),
    dial_hi=(246, 226, 180), dial_mid=(228, 198, 144), dial_lo=(178, 140, 92),
    dial_ink=(44, 37, 28), dial_red=(156, 44, 32),
    amber=(234, 182, 100),
)
KNOB_MIN, KNOB_MAX = -150.0, 150.0
LIGHT = (-0.42, -0.78)  # direction toward the light, matches ds::light


def rng(seed):
    state = seed & 0xFFFFFFFF
    while True:
        state = (state ^ (state << 13)) & 0xFFFFFFFF
        state ^= state >> 17
        state = (state ^ (state << 5)) & 0xFFFFFFFF
        yield ((state & 0xFFFFFF) / 0xFFFFFF)


# ---------------------------------------------------------------------------
# image-space helpers (all coordinates are panel points; canvas is scaled)
# ---------------------------------------------------------------------------
class Canvas:
    def __init__(self, scale, size=None, alpha=False):
        self.s = scale
        self.alpha = alpha
        w, h = (W, H) if size is None else size
        self.iw, self.ih = int(round(w * scale)), int(round(h * scale))
        self.mode = "RGBA" if alpha else "RGB"
        self.fill = (0, 0, 0, 0) if alpha else (0, 0, 0)
        self.img = Image.new(self.mode, (self.iw, self.ih), self.fill)
        ch = 4 if alpha else 3
        self.px = np.zeros((self.ih, self.iw, ch), dtype=np.float32)
        self.draw = ImageDraw.Draw(self.img)

    def _c(self, color):
        """Normalise a colour tuple for the canvas mode."""
        color = tuple(color)
        if self.alpha:
            return color + (255,) if len(color) == 3 else color
        return color[:3] if len(color) == 4 else color

    def burn(self):
        """Composite pending vector-layer draws into the pixel buffer."""
        arr = np.asarray(self.img.convert(self.mode), dtype=np.float32)
        if self.alpha:
            mask = arr[..., 3:4] > 0
        else:
            mask = arr.sum(2, keepdims=True) > 0
        self.px = np.where(mask, arr, self.px)
        self.img = Image.new(self.mode, self.img.size, self.fill)
        self.draw = ImageDraw.Draw(self.img)

    def rect_fill(self, l, t, r, b, color):
        self.burn()
        self.px[int(t * self.s):int(b * self.s), int(l * self.s):int(r * self.s)] = self._c(color)

    def v_gradient(self, l, t, r, b, top, bottom):
        self.burn()
        y0 = max(0, int(t * self.s))
        y1 = min(self.px.shape[0], int(b * self.s))
        x0 = max(0, int(l * self.s))
        x1 = min(self.px.shape[1], int(r * self.s))
        if y1 <= y0 or x1 <= x0:
            return
        ys = np.linspace(0, 1, max(1, y1 - y0))
        top_a = np.array(top, np.float32)
        bot_a = np.array(bottom, np.float32)
        if self.alpha:
            if top_a.shape[0] == 3:
                top_a = np.concatenate([top_a, [255.0]])
            if bot_a.shape[0] == 3:
                bot_a = np.concatenate([bot_a, [255.0]])
        ramp = np.linspace(top_a, bot_a, len(ys))[:, None, :]
        self.px[y0:y1, x0:x1] = ramp

    def radial(self, cx, cy, radius, stops):
        self.burn()
        s = self.s
        x0, x1 = int((cx - radius) * s), int((cx + radius) * s)
        y0, y1 = int((cy - radius) * s), int((cy + radius) * s)
        x0c, y0c = max(0, x0), max(0, y0)
        x1c, y1c = min(self.px.shape[1], x1), min(self.px.shape[0], y1)
        if x1c <= x0c or y1c <= y0c:
            return
        yy, xx = np.mgrid[y0c:y1c, x0c:x1c]
        d = np.sqrt((xx / s - cx) ** 2 + (yy / s - cy) ** 2) / max(radius, 1e-3)
        pos = np.clip(d, 0, 1)
        flat = []
        for st in stops:
            p = st[0]
            col = st[1] if len(st) == 2 else st[1:]
            a = col[3] if len(col) == 4 else 255
            flat.append([p, col[0], col[1], col[2], a])
        cs = np.array(flat, np.float32)
        out = np.zeros((pos.shape[0], pos.shape[1], 3), np.float32)
        alpha = np.interp(pos, cs[:, 0], cs[:, 4]) / 255.0
        for ch in range(3):
            out[:, :, ch] = np.interp(pos, cs[:, 0], cs[:, 1 + ch])
        base = self.px[y0c:y1c, x0c:x1c]
        blended = out * alpha[:, :, None] + base[:, :, :3] * (1.0 - alpha[:, :, None])
        if self.alpha:
            base_a = base[:, :, 3:4] / 255.0
            new_a = alpha[:, :, None] + base_a * (1.0 - alpha[:, :, None])
            self.px[y0c:y1c, x0c:x1c, :3] = blended
            self.px[y0c:y1c, x0c:x1c, 3:4] = np.clip(new_a * 255.0, 0.0, 255.0)
        else:
            self.px[y0c:y1c, x0c:x1c] = blended

    def v_stops(self, l, t, r, b, stops):
        """Rect-bounded vertical gradient with N colour stops (mirror of
        FillGradient(CreateLinearGradient(rect, Vertical, stops)))."""
        self.burn()
        y0 = max(0, int(t * self.s))
        y1 = min(self.px.shape[0], int(b * self.s))
        x0 = max(0, int(l * self.s))
        x1 = min(self.px.shape[1], int(r * self.s))
        if y1 <= y0 or x1 <= x0:
            return
        ys = np.linspace(0, 1, max(1, y1 - y0))
        flat = []
        for st in stops:
            col = st[1] if len(st) == 2 else st[1:]
            flat.append([st[0], col[0], col[1], col[2]])
        cs = np.array(flat, np.float32)
        ramp = np.zeros((len(ys), 3), np.float32)
        for ch in range(3):
            ramp[:, ch] = np.interp(ys, cs[:, 0], cs[:, 1 + ch])
        if self.alpha:
            ramp = np.concatenate([ramp, np.full((len(ys), 1), 255.0, np.float32)], axis=1)
        self.px[y0:y1, x0:x1] = ramp[:, None, :]

    def line(self, x1, y1, x2, y2, color, width=1.0):
        self.draw.line([(x1 * self.s, y1 * self.s), (x2 * self.s, y2 * self.s)],
                       fill=self._c(tuple(int(v) for v in color)), width=max(1, int(round(width * self.s))))

    def circle(self, cx, cy, r, color, outline=None, width=1):
        s = self.s
        box = [(cx - r) * s, (cy - r) * s, (cx + r) * s, (cy + r) * s]
        self.draw.ellipse(box, fill=self._c(tuple(int(v) for v in color)) if color else None,
                          outline=self._c(tuple(int(v) for v in outline)) if outline else None,
                          width=max(1, int(width * s)))

    def ellipse(self, cx, cy, rx, ry, color):
        s = self.s
        self.draw.ellipse([(cx - rx) * s, (cy - ry) * s, (cx + rx) * s, (cy + ry) * s],
                          fill=self._c(tuple(int(v) for v in color)))

    def text(self, x, y, size, color, s, bold=False, anchor="mm"):
        f = get_font(size, bold)
        self.draw.text((x * self.s, y * self.s), s, font=f,
                       fill=self._c(tuple(int(v) for v in color)), anchor=anchor)

    def composite_draw_layer(self):
        """Burn the vector layer (text/lines) into the pixel buffer."""
        self.burn()


_FONT_CACHE = {}


def get_font(size, bold=False):
    key = (round(size, 1), bold)
    if key not in _FONT_CACHE:
        name = "RobotoCondensed-Bold.ttf" if bold else "RobotoCondensed-Regular.ttf"
        path = os.path.join(FONT_DIR, name)
        _FONT_CACHE[key] = ImageFont.truetype(path, max(6, int(round(size * PREVIEW_SCALE))))
    return _FONT_CACHE[key]


PREVIEW_SCALE = 2.0


# ---------------------------------------------------------------------------
# materials (mirror of ds::mat)
# ---------------------------------------------------------------------------
def crackle(cv, l, t, r, b, seed, strokes=620, specks=340):
    g = rng(seed)
    for _ in range(strokes):
        x = l + next(g) * (r - l)
        y = t + next(g) * (b - t)
        ln = 2 + next(g) * 7
        ang = next(g) * math.tau
        a = int(8 + next(g) * 22)
        col = (0, 0, 0) if next(g) < 0.62 else (255, 255, 255)
        cv.line(x, y, x + math.cos(ang) * ln, y + math.sin(ang) * ln,
                (a, col[0], col[1], col[2]) if False else blend_px(col, a), 0.9)
    for _ in range(specks):
        a = int(6 + next(g) * 16)
        cv.circle(l + next(g) * (r - l), t + next(g) * (b - t), 0.5, blend_px((255, 255, 255), a))


def blend_over(base, color, alpha):
    return tuple(int(b + (c - b) * alpha) for b, c in zip(base, color))


def blend_px(color, alpha):
    """Blend a colour over the current pixel buffer is costly per dot; instead
    return a colour pre-mixed toward mid gray so additive draws stay subtle."""
    base = 24
    return tuple(int(base + (c - base) * alpha / 255.0) for c in color)


def dust(cv, l, t, r, b, seed, count=240, alpha_max=40):
    g = rng(seed)
    for _ in range(count):
        x = l + next(g) * (r - l)
        y = t + (next(g) ** 2) * (b - t)
        a = 6 + next(g) * alpha_max
        cv.circle(x, y, 0.4 + next(g) * 0.7, blend_px((210, 202, 186), a))


def scratches(cv, l, t, r, b, seed, count=70):
    g = rng(seed)
    for _ in range(count):
        x = l + next(g) * (r - l)
        y = t + next(g) * (b - t)
        ln = 6 + next(g) * 28
        slope = (next(g) - 0.5) * 0.12
        a = 8 + next(g) * 22
        cv.line(x, y, x + ln, y + ln * slope, blend_px((255, 255, 255), a), 0.8)


def patina(cv, l, t, r, b, seed, count=16):
    g = rng(seed)
    for _ in range(count):
        cx = l + next(g) * (r - l)
        cy = t + next(g) * (b - t)
        rr = (r - l) * (0.05 + next(g) * 0.11)
        a = 8 + next(g) * 18
        cv.radial(cx, cy, rr, [(0, blend_px((26, 22, 18), a)), (1, (0, 0, 0, 0))])


def edge_wear(cv, l, t, r, b, seed, count=90):
    g = rng(seed)
    for _ in range(count):
        u = next(g)
        along = next(g)
        if u < 0.35:
            x, y = l + along * (r - l), t + next(g) * 3
        elif u < 0.7:
            x, y = l + along * (r - l), b - next(g) * 3
        elif u < 0.85:
            x, y = l + next(g) * 3, t + along * (b - t)
        else:
            x, y = r - next(g) * 3, t + along * (b - t)
        cv.circle(x, y, 0.4 + next(g) * 0.8, blend_px(C["alu_mid"], 10 + next(g) * 24))


def knurl(cv, cx, cy, r_in, r_out, teeth):
    for i in range(teeth):
        deg = i * 360.0 / teeth
        rad = math.radians(deg)
        s, c = math.sin(rad), math.cos(rad)
        lambert = -(s * LIGHT[0] + (-c) * LIGHT[1])
        lit = int(max(0.0, lambert) * 138)
        shade = int(max(0.0, -lambert) * 104)
        off = math.radians(0.5 / teeth)
        if shade > 2:
            cv.line(cx + r_in * math.sin(rad + off), cy - r_in * math.cos(rad + off),
                    cx + r_out * math.sin(rad + off), cy - r_out * math.cos(rad + off),
                    (shade // 3, shade // 3, shade // 3), 1.0)
        if lit > 2:
            cv.line(cx + r_in * s, cy - r_in * c, cx + r_out * s, cy - r_out * c,
                    (lit, lit * 214 // 255 + 40, lit * 210 // 255 + 40, lit * 202 // 255 + 40), 1.0)


def contact_shadow(cv, cx, cy, r, lift):
    dx, dy = -LIGHT[0] * lift, -LIGHT[1] * lift
    for i in (3, 2, 1):
        f = i / 3.0
        rr = r * (1.0 + lift * 0.010) * (1.0 + f * 0.17)
        a = int(50 * (1 - f) ** 2) + 4
        cv.ellipse(cx + dx * f, cy + dy * f, rr, rr * 0.9, (a // 2, a // 2, a // 2))


def specular(cv, cx, cy, r, width, strength, center_deg=-125, span=130):
    steps = 24
    for i in range(steps):
        t = i / (steps - 1)
        u = t * 2 - 1
        fall = 0.5 * (1 + math.cos(u * math.pi))
        a = math.radians(center_deg - span / 2 + span * t)
        alpha = int(195 * strength * fall)
        if alpha <= 1:
            continue
        s, c = math.sin(a), math.cos(a)
        col = blend_px((255, 255, 255), alpha)
        cv.line(cx + (r - width) * s, cy - (r - width) * c,
                cx + r * s, cy - r * c, col, max(1.0, width * 0.5))


# ---------------------------------------------------------------------------
# panel geometry (mirror of MakePanelLayout)
# ---------------------------------------------------------------------------
def layout():
    L = {}
    L["face"] = (EAR_W, 0, W - EAR_W, H)
    L["modern"] = (EAR_W, H - MODERN_H, W - EAR_W, H)
    L["main"] = (EAR_W, 0, W - EAR_W, H - MODERN_H)
    ml, mt, mr, mb = L["main"]

    def col(a, b):
        return (ml + (mr - ml) * a, mt, ml + (mr - ml) * b, mb)

    input_col, output_col = col(0.020, 0.165), col(0.165, 0.310)
    timing_col, ratio_col = col(0.315, 0.420), col(0.430, 0.530)
    L["meterBay"] = col(0.540, 0.790)
    meter_mode_col, identity_col = col(0.792, 0.860), col(0.865, 0.985)

    big = min((input_col[2] - input_col[0]) * 0.92, (mb - mt) * 0.58)
    small = min((timing_col[2] - timing_col[0]) * 0.85, (mb - mt) * 0.30)
    L["inputKnob"] = centre(input_col, big, big, -2)
    L["outputKnob"] = centre(output_col, big, big, -2)
    L["attackKnob"] = centre((timing_col[0], mt, timing_col[2], mt + (mb - mt) * 0.5), small, small, 6)
    L["releaseKnob"] = centre((timing_col[0], mt + (mb - mt) * 0.5, timing_col[2], mb), small, small, -6)

    ratio_h = (mb - mt) * 0.74
    box = (ratio_col[0], (mt + mb) / 2 - ratio_h / 2 + 4, ratio_col[2], (mt + mb) / 2 + ratio_h / 2 + 4)
    label_w = max((box[2] - box[0]) * 0.40, 30)
    L["ratioLabels"] = (box[0], box[1], box[0] + label_w, box[3])
    L["ratioButtons"] = (box[0] + label_w, box[1], box[2], box[3])
    L["ratioSwitch"] = (box[0], box[1], box[2], box[3] + 24)

    meter_h = (mb - mt) * 0.46
    meter_w = min(meter_h * 1.40, (L["meterBay"][2] - L["meterBay"][0]) * 0.92)
    L["meter"] = centre(L["meterBay"], meter_w, meter_h, -6)

    slot_h = (mb - mt) * 0.68
    mbox = (meter_mode_col[0], (mt + mb) / 2 - slot_h / 2 + 4, meter_mode_col[2], (mt + mb) / 2 + slot_h / 2 + 4)
    slot_w = max((mr - ml) * 0.019, 15)
    gap = (mr - ml) * 0.013
    lab_w = (mr - ml) * 0.021
    L["meterModeSlot"] = (mbox[0], mbox[1], mbox[0] + slot_w, mbox[3])
    L["meterModeLabels"] = (mbox[0] + slot_w + gap, mbox[1], mbox[0] + slot_w + gap + lab_w, mbox[3])
    L["meterSwitch"] = mbox

    L["badge"] = centre(identity_col, (identity_col[2] - identity_col[0]) * 0.86, (mb - mt) * 0.48, -8)
    L["revisionSwitch"] = centre((identity_col[0], mb - (mb - mt) * 0.27, identity_col[2], mb),
                                 (identity_col[2] - identity_col[0]) * 0.76, 28, 0)

    mtop, mh = L["modern"][1] + 12, MODERN_H - 17
    mk = 44.0
    pitch, mx = 141.0, L["modern"][0] + 108
    L["mixKnob"] = centre((mx, mtop, mx + mk, mtop + mh), mk, mk, 0)
    L["headroomKnob"] = centre((mx + pitch, mtop, mx + pitch + mk, mtop + mh), mk, mk, 0)
    L["tiltKnob"] = centre((mx + pitch * 2, mtop, mx + pitch * 2 + mk, mtop + mh), mk, mk, 0)
    L["colorSwitch"] = (L["modern"][0] + 520, mtop + 7, L["modern"][0] + 610, mtop + mh - 5)
    L["osSwitch"] = (L["modern"][0] + 655, mtop + 7, L["modern"][0] + 745, mtop + mh - 5)
    L["presetBtn"] = (L["modern"][2] - 128, mtop + 7, L["modern"][2] - 12, mtop + mh - 5)
    return L


def centre(rect, w, h, dy):
    l, t, r, b = rect
    return (l + (r - l - w) / 2, t + (b - t - h) / 2 + dy, l + (r - l + w) / 2, t + (b - t + h) / 2 + dy)


# ---------------------------------------------------------------------------
# parts
# ---------------------------------------------------------------------------
def draw_rack_ear(cv, rect, right, seed, grain=1.0):
    l, t, r, b = rect
    g = rng(seed)
    # vertical aluminium gradient
    ys = np.linspace(0, 1, max(1, int((b - t) * cv.s)))
    ramp = np.linspace(np.array(C["alu_hi"], np.float32), np.array(C["alu_lo"], np.float32), len(ys))[:, None, :]
    cv.px[int(t * cv.s):int(b * cv.s), int(l * cv.s):int(r * cv.s)] = ramp
    # brushed grain
    for _ in range(int((b - t) / 2.5)):
        y = t + next(g) * (b - t)
        a = (5 + next(g) * 21) * grain
        col = blend_px(C["alu_hi"], a) if next(g) < 0.6 else blend_px(C["alu_lo"], a)
        inset = next(g) * 5
        cv.line(l + inset, y, r - inset * 0.5, y, col, 0.8)
    occl = l if right else r - 1
    cv.line(occl, t, occl, b, (0, 0, 0), 2)
    for cy in (t + (b - t) * 0.2, b - (b - t) * 0.2):
        cx, rr = (l + r) / 2, min(r - l, b - t) * 0.13
        contact_shadow(cv, cx, cy, rr, 1.6)
        cv.circle(cx, cy, rr, C["screw"], C["screw_hi"], 1)
        cv.line(cx - rr * 0.66, cy, cx + rr * 0.66, cy, (26, 25, 23), 1.1)
        cv.line(cx, cy - rr * 0.66, cx, cy + rr * 0.66, (26, 25, 23), 1.1)
        specular(cv, cx, cy, rr * 0.9, rr * 0.24, 0.5)
        cv.circle(cx + rr * 0.5, cy + rr * 0.3, rr * 0.18, blend_px((96, 66, 52), 90))


def draw_dome_knob(cv, rect, angle_deg, small, seed):
    l, t, r, b = rect
    cx, cy = (l + r) / 2, (t + b) / 2
    r_body = (r - l) * 0.34
    contact_shadow(cv, cx, cy, r_body, 5 if small else 7)
    cv.circle(cx, cy + r_body * 0.06, r_body * 1.045, C["knob_deep"])
    knurl(cv, cx, cy, r_body * 0.90, r_body * 1.02, 44 if small else 60)
    cv.radial(cx - r_body * 0.34, cy - r_body * 0.40, r_body * 1.55,
              [(0, C["knob_hi"]), (0.40, C["knob_mid"]), (0.78, C["knob_lo"]), (1, C["knob_deep"])])
    cv.circle(cx, cy, r_body, None, (74, 72, 68), 1)
    for i in range(10 if small else 14):
        tt = i / (float(10 if small else 14) - 1)
        a = math.radians(-155 + tt * 95)
        alpha = int(34 * (1 - abs(tt * 2 - 1)))
        if alpha <= 1:
            continue
        col = blend_px((240, 238, 232), alpha)
        cv.line(cx + r_body * 0.72 * math.sin(a), cy - r_body * 0.72 * math.cos(a),
                cx + r_body * 0.97 * math.sin(a), cy - r_body * 0.97 * math.cos(a), col, 2)
    specular(cv, cx, cy, r_body * 0.985, r_body * 0.10, 0.75)
    specular(cv, cx, cy, r_body * 0.985, r_body * 0.08, 0.20, 70, 70)
    g = rng(seed)
    for _ in range(3 if small else 5):
        a0 = next(g) * math.tau
        r0 = r_body * (0.25 + next(g) * 0.65)
        ln = r_body * (0.10 + next(g) * 0.20)
        cv.line(cx + r0 * math.sin(a0), cy - r0 * math.cos(a0),
                cx + (r0 + ln) * math.sin(a0), cy - (r0 + ln) * math.cos(a0), (30, 255, 252, 250), 0.7)
    # engraved pointer
    a = math.radians(angle_deg)
    s, c = math.sin(a), math.cos(a)
    r_in, r_out = r_body * 0.30, r_body * 0.92
    cv.line(cx + r_in * s, cy - r_in * c, cx + r_out * s, cy - r_out * c, (34, 32, 28), 2.4)
    cv.line(cx + r_in * s - c * 0.9, cy - r_in * c - s * 0.9,
            cx + r_out * s - c * 0.9, cy - r_out * c - s * 0.9, (160, 160, 156), 0.7)
    cv.circle(cx + r_in * s * 0.9, cy - r_in * c * 0.9, r_body * 0.05, (38, 36, 32))


def draw_scale_ring(cv, rect, labels, small):
    l, t, r, b = rect
    cx, cy = (l + r) / 2, (t + b) / 2
    wd = r - l
    r_dot, r_num = wd * 0.42, wd * 0.54
    n = len(labels)
    size = 9.5 if small else 10.0
    for i in range(n):
        tt = i / (n - 1)
        ang = math.radians(KNOB_MIN + tt * (KNOB_MAX - KNOB_MIN))
        s, c = math.sin(ang), math.cos(ang)
        if labels[i]:
            dx, dy = cx + r_num * s, cy - r_num * c
            cv.text(dx, dy, size, C["ink_dim"], labels[i])
        else:
            dx, dy = cx + r_dot * s, cy - r_dot * c
            cv.circle(dx + 0.4, dy + 0.6, 1.6, (0, 0, 0))
            cv.circle(dx, dy, 1.5, C["ink_dim"])
            cv.circle(dx - 0.4, dy - 0.5, 0.6, (90, 90, 90))


def draw_infinity(cv, rect):
    l, t, r, b = rect
    cx, cy = (l + r) / 2, (t + b) / 2
    rad = math.radians(KNOB_MIN - 14)
    r_inf = (r - l) * 0.54
    cv.text(cx + r_inf * math.sin(rad), cy - r_inf * math.cos(rad), 9.5, C["ink_dim"], "∞")


def draw_silkscreen(cv, x, y, size, color, s, bold=False, anchor="mm"):
    # ink shadow pass, then the ink
    cv.text(x + 0.8, y + 1.0, size, (60, 58, 54), s, bold, anchor)
    cv.text(x, y, size, color, s, bold, anchor)


def draw_meter(cv, rect):
    l, t, r, b = rect
    cv.v_stops(l, t, r, b, [(0, (34, 35, 39)), (0.5, (16, 17, 19)), (1, (8, 8, 10))])
    for (x1, y1, x2, y2, col, wd) in [
        (l + 1, t + 0.8, r - 1, t + 0.8, (132, 136, 144), 1.2),
        (l + 0.8, t + 1, l + 0.8, b - 1, (92, 95, 102), 1.0),
        (l + 1, b - 0.8, r - 1, b - 0.8, (0, 0, 0), 1.4),
        (r - 0.8, t + 1, r - 0.8, b - 1, (0, 0, 0), 1.4),
    ]:
        cv.line(x1, y1, x2, y2, col, wd)
    inner = (l + 5, t + 5, r - 5, b - 5)
    cv.rect_fill(inner[0], inner[1], inner[2], inner[3], (5, 5, 6))
    face = (inner[0] + 2.5, inner[1] + 2.5, inner[2] - 2.5, inner[3] - 2.5)
    cv.radial((face[0] + face[2]) / 2, (face[1] + face[3]) / 2 - (face[3] - face[1]) * 0.06,
              max(face[2] - face[0], face[3] - face[1]) * 0.72,
              [(0, C["dial_hi"]), (0.45, (238, 210, 156)), (0.80, (216, 176, 120)), (1, (172, 130, 82))])
    cv.radial((face[0] + face[2]) / 2, face[1] + (face[3] - face[1]) * 0.16, (face[3] - face[1]) * 0.85,
              [(0, blend_over(C["dial_hi"], C["amber"], 0.28)), (1, (0, 0, 0, 0))])
    dial_stain = blend_over(C["dial_mid"], (120, 88, 56), 0.16)
    dial_dust = blend_over(C["dial_mid"], (210, 202, 186), 0.10)
    g = rng(0x5EED)
    for _ in range(5):
        cx2 = face[0] + next(g) * (face[2] - face[0])
        cy2 = face[1] + next(g) * (face[3] - face[1])
        rr = (face[2] - face[0]) * (0.05 + next(g) * 0.11)
        cv.radial(cx2, cy2, rr, [(0, dial_stain), (1, (0, 0, 0, 0))])
    for _ in range(40):
        x2 = face[0] + next(g) * (face[2] - face[0])
        y2 = face[1] + (next(g) ** 2) * (face[3] - face[1])
        cv.circle(x2, y2, 0.4 + next(g) * 0.7, dial_dust)

    cx = (face[0] + face[2]) / 2
    cy = face[1] + (face[3] - face[1]) * 0.84
    fh = face[3] - face[1]
    arc_r = min(fh * 0.80, (cy - face[1]) * 0.86)
    r_needle = arc_r * 0.93
    a0, a1 = -32.0, 32.0

    # red overload bar along the arc
    steps = 40
    for i in range(steps):
        tt = 0.70 + (0.99 - 0.70) * i / (steps - 1)
        rad = math.radians(a0 + tt * (a1 - a0))
        s, c = math.sin(rad), math.cos(rad)
        col = blend_px(C["dial_red"], 205)
        cv.line(cx + arc_r * 0.99 * s, cy - arc_r * 0.99 * c,
                cx + arc_r * 1.10 * s, cy - arc_r * 1.10 * c, col, 2.0)

    vu = ["-20", "-10", "-7", "-5", "-3", "0", "+1", "+2", "+3"]
    for i, lab in enumerate(vu):
        tt = i / (len(vu) - 1)
        rad = math.radians(a0 + tt * (a1 - a0))
        s, c = math.sin(rad), math.cos(rad)
        in_red = tt > 0.845
        ink = C["dial_red"] if in_red else C["dial_ink"]
        r_tip = arc_r * 0.99 * (0.98 if in_red else 1.0)
        cv.line(cx + arc_r * 0.44 * s, cy - arc_r * 0.44 * c,
                cx + r_tip * s, cy - r_tip * c, ink, 1.5)
        cv.text(cx + arc_r * 1.15 * s, cy - arc_r * 1.15 * c, 8.5, C["dial_ink"], lab)
    for i in range(6):
        tt = i / 5
        rad = math.radians(a0 + tt * (a1 - a0))
        s, c = math.sin(rad), math.cos(rad)
        cv.text(cx + arc_r * 0.72 * s, cy - arc_r * 0.72 * c, 8.5, C["dial_ink"],
                str(int(round((1 - tt) * 100))))
    for side in (0, 1):
        rad = math.radians((a0 - 9) if side == 0 else (a1 + 9))
        cv.text(cx + arc_r * 1.15 * math.sin(rad), cy - arc_r * 1.15 * math.cos(rad),
                7.5, (90, 52, 26), "VU")

    # needle at a typical GR, with shadow
    frac = 0.62
    rad = math.radians(a0 + frac * (a1 - a0))
    s, c = math.sin(rad), math.cos(rad)
    cv.line(cx + 1.4, cy + 1.2, cx + r_needle * s + 1.4, cy - r_needle * c + 1.2, (45, 26, 20), 2.4)
    cv.line(cx, cy, cx + r_needle * s, cy - r_needle * c, (26, 24, 22), 1.9)
    cv.line(cx - 0.7, cy - 0.7, cx + r_needle * s - 0.7, cy - r_needle * c - 0.7, (236, 228, 200), 0.7)
    cv.circle(cx, cy, 3.2, (30, 28, 26))
    cv.circle(cx - 0.9, cy - 1.0, 1.15, (244, 238, 212))

    # UA diamond above the pivot
    dia_w = (face[2] - face[0]) * 0.22
    dia_h = dia_w * 0.58
    dia = (cx - dia_w / 2, cy - dia_h * 1.3, cx + dia_w / 2, cy - dia_h * 0.3)
    pts = [((dia[0] + dia[2]) / 2, dia[1]), (dia[2], (dia[1] + dia[3]) / 2),
           ((dia[0] + dia[2]) / 2, dia[3]), (dia[0], (dia[1] + dia[3]) / 2)]
    for i in range(4):
        cv.line(pts[i][0], pts[i][1], pts[(i + 1) % 4][0], pts[(i + 1) % 4][1], (60, 46, 24), 1.2)
    cv.text((dia[0] + dia[2]) / 2, (dia[1] + dia[3]) / 2, 7.5, (60, 46, 24), "UA")

    cv.text(face[2] - 40, face[3] - 8, 10, C["dial_ink"], "4.7", anchor="rm")

    # glass
    glass_hi = blend_over(C["dial_hi"], (255, 252, 238), 0.18)
    glass_lo = blend_over(C["dial_mid"], (255, 255, 255), 0.06)
    cv.radial(face[0] + (face[2] - face[0]) * 0.24, face[1] - (face[3] - face[1]) * 0.10,
              max(face[2] - face[0], face[3] - face[1]) * 0.78,
              [(0, glass_hi), (0.55, glass_lo), (1, (0, 0, 0, 0))])
    for i in range(12):
        tt = i / 11
        alpha = int(38 * (1 - tt)) + 2
        x = face[0] + 2 + tt * (face[2] - face[0]) * 0.34
        cv.line(x, face[1] + 1.2, x + (face[2] - face[0]) * 0.10, face[1] + 1.2,
                blend_px((255, 255, 255), alpha), 1.1)
    cv.ellipse(face[0] + (face[2] - face[0]) * 0.17, face[1] + (face[3] - face[1]) * 0.13,
               (face[2] - face[0]) * 0.13, (face[3] - face[1]) * 0.055,
               blend_over(C["dial_hi"], (255, 255, 255), 0.20))


def draw_ratio(cv, rect):
    bl, bt, br, bb = rect["ratioButtons"]
    ll, lt, lr, lb = rect["ratioLabels"]
    cv.v_stops(bl, bt, br, bb,
               [(0, (6, 6, 8)), (0.30, (17, 18, 21)), (0.72, (24, 25, 29)), (1, (8, 8, 10))])
    cv.line(bl + 1, bt + 0.8, br - 1, bt + 0.8, (128, 132, 140), 1.0)
    cv.line(bl + 1, bb - 0.8, br - 1, bb - 0.8, (0, 0, 0), 1.2)
    labels = ["20", "12", "8", "4"]
    row_h = (bb - bt) / 4
    for row, lab in enumerate(labels):
        active = row == 2  # 8:1 selected for the preview
        rt = (bl, bt + row * row_h, br, bt + (row + 1) * row_h)
        btn = (bl + (br - bl) * 0.10, rt[1] + row_h * 0.10, br - (br - bl) * 0.22, rt[3] - row_h * 0.10)
        if active:
            for i in (3, 2, 1):
                f = i / 3.0
                a = int(70 * (1 - f) ** 2) + 8
                cv.rect_fill(btn[0] - (br - bl) * 0.08 * (1 - f * 0.4), btn[1] - 1,
                             btn[2] + 2, btn[3] + 1, blend_px(C["amber"], a))
        contact_shadow(cv, (btn[0] + btn[2]) / 2 + (br - bl) * 0.04, (btn[1] + btn[3]) / 2 + 1.5,
                       (btn[2] - btn[0]) * 0.5, 2.6)
        top = (46, 47, 52) if active else (88, 89, 96)
        mid = (22, 23, 27) if active else (34, 35, 40)
        cv.v_stops(btn[0], btn[1], btn[2], btn[3],
                   [(0, top), (0.46, mid), (0.92, (7, 7, 9)), (1, (20, 21, 24))])
        cv.line(btn[0] + 2, btn[1] + 0.8, btn[2] - 2, btn[1] + 0.8,
                blend_px(C["amber"], 120) if active else (150, 154, 163), 1.2)
        cv.line(btn[0] + 2, btn[3] - 0.7, btn[2] - 2, btn[3] - 0.7, (0, 0, 0), 1.5)
        edge = blend_px(C["amber"], 190) if active else (76, 78, 84)
        cv.line(btn[0] + 1.5, btn[1] + 1.5, btn[2] - 1.5, btn[1] + 1.5, edge, 1.0)
        cv.line(btn[2] - 1.5, btn[1] + 1.5, btn[2] - 1.5, btn[3] - 1.5, edge, 1.0)
        cv.line(btn[0] + 1.5, btn[3] - 1.5, btn[2] - 1.5, btn[3] - 1.5, edge, 1.0)
        cv.line(btn[0] + 1.5, btn[1] + 1.5, btn[0] + 1.5, btn[3] - 1.5, edge, 1.0)
        draw_silkscreen(cv, (ll + lr) / 2, lt + row * row_h + row_h / 2, 10, C["ink"], lab, bold=True)
    # ALL IN plate
    ar = (bl, bb + 4, br, bb + 22)
    cv.rect_fill(ar[0], ar[1], ar[2], ar[3], (12, 13, 16))
    cv.line(ar[0] + 1.5, ar[1] + 1.5, ar[2] - 1.5, ar[1] + 1.5, (92, 94, 100), 1.0)
    cv.line(ar[0] + 1.5, ar[3] - 1.5, ar[2] - 1.5, ar[3] - 1.5, (92, 94, 100), 1.0)
    cv.line(ar[0] + 1.5, ar[1] + 1.5, ar[0] + 1.5, ar[3] - 1.5, (92, 94, 100), 1.0)
    cv.line(ar[2] - 1.5, ar[1] + 1.5, ar[2] - 1.5, ar[3] - 1.5, (92, 94, 100), 1.0)
    cv.text((ar[0] + ar[2]) / 2, (ar[1] + ar[3]) / 2, 7.5, C["ink_dim"], "ALL IN")


def draw_slot_switch(cv, rect, labels, selected=0):
    sl = rect["meterModeSlot"]
    ll = rect["meterModeLabels"]
    sl_, st_, sr_, sb_ = sl
    cv.v_stops(sl_, st_, sr_, sb_,
               [(0, (5, 5, 6)), (0.32, (15, 16, 19)), (0.74, (22, 23, 27)), (1, (7, 7, 9))])
    cv.line(sl_ + 1, st_ + 0.8, sr_ - 1, st_ + 0.8, (124, 128, 136), 1.0)
    cv.line(sl_ + 1, sb_ - 0.8, sr_ - 1, sb_ - 0.8, (0, 0, 0), 1.2)
    n = len(labels)
    row_h = (sb_ - st_) / n
    for i, lab in enumerate(labels):
        row = (sl_, st_ + i * row_h, sr_, st_ + (i + 1) * row_h)
        btn = (row[0] + (row[2] - row[0]) * 0.22, row[1] + row_h * 0.10,
               row[2] - (row[2] - row[0]) * 0.10, row[3] - row_h * 0.10)
        active = i == selected
        contact_shadow(cv, (btn[0] + btn[2]) / 2, (btn[1] + btn[3]) / 2 + 1.2, (btn[2] - btn[0]) * 0.5, 2.4)
        top = (52, 53, 58) if active else (86, 87, 94)
        mid = (24, 25, 29) if active else (34, 35, 40)
        cv.v_stops(btn[0], btn[1], btn[2], btn[3],
                   [(0, top), (0.46, mid), (0.92, (7, 7, 9)), (1, (19, 20, 23))])
        cv.line(btn[0] + 2, btn[1] + 0.8, btn[2] - 2, btn[1] + 0.8,
                blend_px(C["amber"], 120) if active else (148, 152, 161), 1.2)
        cv.line(btn[0] + 2, btn[3] - 0.7, btn[2] - 2, btn[3] - 0.7, (0, 0, 0), 1.5)
        edge = blend_px(C["amber"], 190) if active else (74, 76, 82)
        for (x1, y1, x2, y2) in [(btn[0] + 1.5, btn[1] + 1.5, btn[2] - 1.5, btn[1] + 1.5),
                                 (btn[2] - 1.5, btn[1] + 1.5, btn[2] - 1.5, btn[3] - 1.5),
                                 (btn[0] + 1.5, btn[3] - 1.5, btn[2] - 1.5, btn[3] - 1.5),
                                 (btn[0] + 1.5, btn[1] + 1.5, btn[0] + 1.5, btn[3] - 1.5)]:
            cv.line(x1, y1, x2, y2, edge, 1.0)
        draw_silkscreen(cv, (ll[0] + ll[2]) / 2, ll[1] + i * row_h + row_h / 2, 9.5, C["ink"], lab)


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "design-preview.png"
    cv = Canvas(PREVIEW_SCALE)
    L = layout()

    # rack ears
    draw_rack_ear(cv, (0, 0, EAR_W, H), False, 0xA17C)
    draw_rack_ear(cv, (W - EAR_W, 0, W, H), True, 0xB33D)

    # face stock
    cv.v_gradient(EAR_W, 0, W - EAR_W, H, C["face_top"], C["face_bot"])
    crackle(cv, EAR_W, 0, W - EAR_W, H, 0x1176)
    patina(cv, EAR_W, 0, W - EAR_W, H, 0x1176, 16)
    scratches(cv, EAR_W, 0, W - EAR_W, H, 0x1176, 70)
    dust(cv, EAR_W, 0, W - EAR_W, H, 0x1176, 240)
    edge_wear(cv, EAR_W, 0, W - EAR_W, H, 0x1176, 90)
    # sheen
    cv.radial(W / 2 - 200, -100, 900, [(0, blend_px((226, 232, 240), 14)), (1, (0, 0, 0, 0))])

    # blue stripe
    mb = L["meterBay"]
    cv.v_gradient(mb[0], mb[1], mb[2], mb[3], C["stripe_hi"], C["stripe_lo"])
    patina(cv, mb[0], mb[1], mb[2], mb[3], 0x1176, 6)
    scratches(cv, mb[0], mb[1], mb[2], mb[3], 0x1176, 18)
    cv.line(mb[0], mb[1], mb[0], mb[3], C["stripe_edge"], 2)
    cv.line(mb[2], mb[1], mb[2], mb[3], C["stripe_edge"], 2)
    dust(cv, mb[0], mb[1], mb[2], mb[3], 0x1176, 70, 30)

    # modern strip
    md = L["modern"]
    cv.v_gradient(md[0], md[1], md[2], md[3], (15, 16, 19), (8, 9, 12))
    cv.line(md[0], md[1], md[2], md[1], (50, 50, 50), 1)
    cv.line(md[0], md[1] + 1, md[2], md[1] + 1, (0, 0, 0), 1)
    dust(cv, md[0], md[1], md[2], md[3], 0x1176, 60, 26)

    # dividers
    ml, mt, mr, mb2 = L["main"]
    rd_x = mr - (mr - ml) * 0.470
    cv.line(rd_x, mt + 14, rd_x, mb2 - 14, C["ink_faint"], 1)
    cv.line(ml + (mr - ml) * 0.862, mt + 14, ml + (mr - ml) * 0.862, mb2 - 14, C["ink_faint"], 1)

    # scales + knobs
    in_labels = ["48", "", "36", "", "30", "", "24", "", "18", "", "12", "", "6", "", "0"]
    draw_scale_ring(cv, L["inputKnob"], in_labels, False)
    draw_scale_ring(cv, L["outputKnob"], in_labels, False)
    draw_infinity(cv, L["inputKnob"])
    draw_infinity(cv, L["outputKnob"])
    dot_labels = ["1", "", "", "3", "", "", "5", "", "", "7"]
    draw_scale_ring(cv, L["attackKnob"], dot_labels, True)
    draw_scale_ring(cv, L["releaseKnob"], dot_labels, True)

    draw_dome_knob(cv, L["inputKnob"], 25.0, False, 0xC0DE)
    draw_dome_knob(cv, L["outputKnob"], 115.0, False, 0xC0DF)
    draw_dome_knob(cv, L["attackKnob"], 40.0, True, 0x51AB)
    draw_dome_knob(cv, L["releaseKnob"], 160.0, True, 0x51AC)
    draw_dome_knob(cv, L["mixKnob"], 90.0, True, 0x21AB)
    draw_dome_knob(cv, L["headroomKnob"], 90.0, True, 0x22AB)
    draw_dome_knob(cv, L["tiltKnob"], 90.0, True, 0x23AB)

    draw_meter(cv, L["meter"])
    draw_ratio(cv, L)
    draw_slot_switch(cv, L, ["GR", "+8", "+4", "OFF"], 0)

    # legends
    kn = L["inputKnob"]
    draw_silkscreen(cv, (kn[0] + kn[2]) / 2, kn[3] + 14, 11.5, C["ink"], "INPUT", bold=True)
    kn = L["outputKnob"]
    draw_silkscreen(cv, (kn[0] + kn[2]) / 2, kn[3] + 14, 11.5, C["ink"], "OUTPUT", bold=True)
    for name, lab in (("attackKnob", "ATTACK"), ("releaseKnob", "RELEASE")):
        kn = L[name]
        draw_silkscreen(cv, (kn[0] + kn[2]) / 2, kn[1] - kn[2] * 0.0 - (kn[3] - kn[1]) * 0.28 - 6,
                        10, C["ink_dim"], lab)
    draw_silkscreen(cv, (L["attackKnob"][0] + L["attackKnob"][2]) / 2,
                    L["attackKnob"][3] + L["attackKnob"][2] * 0.52 + 2, 7.5, C["ink_faint"], "SLO")
    rs = L["ratioSwitch"]
    draw_silkscreen(cv, (rs[0] + rs[2]) / 2, rs[1] - rs[3] * 0.0 - 14 + 0, 10, C["ink_dim"], "RATIO")
    ms = L["meterSwitch"]
    draw_silkscreen(cv, (ms[0] + ms[2]) / 2, ms[1] - 14, 10, C["ink_dim"], "METER")

    # badge
    bd = L["badge"]
    bcx, bcy = (bd[0] + bd[2]) / 2, (bd[1] + bd[3]) / 2
    dw, dh = 23.0, 15.0
    pts = [(bcx, bcy - dh), (bcx + dw, bcy), (bcx, bcy + dh), (bcx - dw, bcy)]
    for i in range(4):
        cv.line(pts[i][0], pts[i][1], pts[(i + 1) % 4][0], pts[(i + 1) % 4][1], C["ink_dim"], 1.5)
    cv.text(bcx, bcy - 1, 17, C["ink"], "E", bold=True)
    draw_silkscreen(cv, bcx, bd[3] - 12, 7.5, C["ink_faint"], "REV E  BLACKFACE")
    draw_silkscreen(cv, (mb[0] + mb[2]) / 2, mb[3] - 38, 9.5, (196, 210, 238), "1176 FET LIMITING AMPLIFIER")
    draw_silkscreen(cv, (mb[0] + mb[2]) / 2, mb[3] - 22, 19, C["ink"], "EEF LABs", bold=True)
    draw_silkscreen(cv, md[0] + 13, (md[1] + md[3]) / 2, 7.5, C["ink_faint"], "MODERN")
    for name, lab in (("mixKnob", "MIX"), ("headroomKnob", "HEADROOM"), ("tiltKnob", "SC TILT")):
        kn = L[name]
        draw_silkscreen(cv, (kn[0] + kn[2]) / 2, kn[1] - (kn[3] - kn[1]) / 2 - 4, 10, C["ink_dim"], lab)
    for key, lab in (("colorSwitch", "COLOR"), ("osSwitch", "QUALITY")):
        sw = L[key]
        draw_silkscreen(cv, (sw[0] + sw[2]) / 2, sw[1] - 6, 10, C["ink_dim"], lab)
    # switch bodies (simplified tab switches)
    for key in ("colorSwitch", "osSwitch"):
        sw = L[key]
        cv.rect_fill(sw[0], sw[1], sw[2], sw[3], (24, 24, 27))
        cv.line(sw[0] + 1, sw[1] + 1, sw[2] - 1, sw[1] + 1, (70, 72, 78), 1)
    pb = L["presetBtn"]
    cv.rect_fill(pb[0], pb[1], pb[2], pb[3], (12, 24, 58))
    cv.text((pb[0] + pb[2]) / 2, (pb[1] + pb[3]) / 2, 10, (224, 232, 248), "Init ▾")
    cv.text(md[2] - 10, md[3] - 6, 7.5, C["ink_faint"], "Nov  1 2026", anchor="rm")

    # burn the vector layer over the pixel layer
    cv.burn()
    img = Image.fromarray(np.clip(cv.px, 0, 255).astype(np.uint8))
    img.save(out)
    print(f"wrote {out} ({img.size[0]}x{img.size[1]})")


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "tile":
        # 2026-12-27 redesign: style tile from plugin/Ee1176/ui/design_tokens.json
        import ee_render
        print("%dx%d" % ee_render.tile(sys.argv[2] if len(sys.argv) > 2 else "style-tile.png"))
    elif len(sys.argv) > 1 and sys.argv[1] == "mockup":
        import ee_render
        print("\n".join(ee_render.mockups(sys.argv[2] if len(sys.argv) > 2 else ".")))
    elif len(sys.argv) > 1 and sys.argv[1] == "bake-plugin":
        # 2026-12-27 redesign: PNGs, ui/GeneratedLayout.h and the Rust editor constants
        import ee_render
        print("\n".join(ee_render.bake()))
    elif len(sys.argv) > 1 and sys.argv[1] == "assembled":
        import ee_render
        print("%dx%d" % ee_render.assembled(sys.argv[2] if len(sys.argv) > 2 else "assembled.png"))
    else:
        main()
