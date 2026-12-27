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


# ===========================================================================
# Bake mode - 2x hardware assets for the Rust egui editor (ee1176-ui)
# ===========================================================================
#
# The legacy renderer above draws the shipped C++ panel at 1180x330 and stays
# frozen as the reference implementation. This section bakes the new 2U
# faceplate described in docs/UI-UX-HARDWARE-REFACTOR-PLAN.md:
#
#   * two plate PNGs (Rev E, Rev A) at 2x
#   * one PNG per moving part (skirt, cap, dome, rocker, lamp, meter)
#   * manifest.json with every rect, pivot, z-order entry and hit region
#
# Everything is driven by plugin/ee1176-ui/assets/design_tokens.json, which is
# the single source of truth for dimensions, colours and motion. The Rust
# crate reads the manifest at build time; no Python is needed to build it.

import json

BAKE_TOKENS = os.path.join(ROOT, "plugin", "ee1176-ui", "assets", "design_tokens.json")
BAKE_OUTDIR = os.path.join(ROOT, "plugin", "ee1176-ui", "assets")


def load_tokens(path=None):
    with open(path or BAKE_TOKENS, "r", encoding="utf-8") as fh:
        return json.load(fh)


def _c3(rgb):
    return (int(rgb[0]), int(rgb[1]), int(rgb[2]))


def bake_layout(T):
    """Compute every rectangle on the 1400x324 faceplate, in logical pixels."""
    rack = T["rack"]
    panel = rack["panel"]
    modern = rack["modern_strip"]
    pl = float(panel["x"])
    pr = pl + float(panel["w"])
    pt = float(panel["y"])
    pb = pt + float(panel["h"])
    ml, mt, mr, mb = pl, pt, pr, pb
    cols = T["columns"]

    def col(a, b):
        return (ml + (mr - ml) * a, mt, ml + (mr - ml) * b, mb)

    L = {"panel": (ml, mt, mr, mb),
         "modern": (float(modern["x"]), float(modern["y"]),
                    float(modern["x"]) + float(modern["w"]),
                    float(modern["y"]) + float(modern["h"]))}
    input_col = col(*cols["input"])
    output_col = col(*cols["output"])
    timing_col = col(*cols["timing"])
    ratio_col = col(*cols["ratio"])
    meter_bay = col(*cols["meter"])
    meter_mode_col = col(*cols["meter_switch"])
    identity_col = col(*cols["identity"])

    parts = T["parts"]
    big = float(parts["big_knob"]["control_size"])
    small = float(parts["small_knob"]["control_size"])

    L["inputKnob"] = centre(input_col, big, big, -2)
    L["outputKnob"] = centre(output_col, big, big, -2)
    L["attackKnob"] = centre((timing_col[0], mt + (mb - mt) * 0.27, timing_col[2], mt + (mb - mt) * 0.27), small, small, 0)
    L["releaseKnob"] = centre((timing_col[0], mt + (mb - mt) * 0.72, timing_col[2], mt + (mb - mt) * 0.72), small, small, 0)

    # Ratio: a narrow milled slot with the numerals printed to its left.
    rsw = parts["ratio_switch"]
    slot_w = (mr - ml) * float(rsw["slot_width_ratio"])
    lab_w = float(rsw["label_width"])
    group_w = lab_w + slot_w
    gx = ratio_col[0] + (ratio_col[2] - ratio_col[0] - group_w) * 0.5
    ratio_h = (mb - mt) * 0.74
    gy = mt + (mb - mt) * 0.5 - ratio_h * 0.5
    L["ratioLabels"] = (gx, gy, gx + lab_w, gy + ratio_h)
    L["ratioSlot"] = (gx + lab_w, gy, gx + lab_w + slot_w, gy + ratio_h)

    # Meter mode: a vertical slot with the legend to its right.
    msw = parts["meter_mode_switch"]
    m_slot_w = (mr - ml) * float(msw["slot_width_ratio"])
    m_lab_w = float(msw["label_width"])
    slot_h = (mb - mt) * 0.68
    sx = meter_mode_col[0]
    sy = mt + (mb - mt) * 0.5 - slot_h * 0.5
    L["meterModeSlot"] = (sx, sy, sx + m_slot_w, sy + slot_h)
    L["meterModeLabels"] = (sx + m_slot_w + 6.0, sy, sx + m_slot_w + 6.0 + m_lab_w, sy + slot_h)

    # Meter assembly: housing -> face -> glass.
    mspec = parts["meter"]
    mw, mh = float(mspec["width"]), float(mspec["height"])
    L["meter"] = centre(meter_bay, mw, mh, -6)
    inset = float(mspec["face_inset"])
    L["meterFace"] = (L["meter"][0] + inset, L["meter"][1] + inset,
                      L["meter"][2] - inset, L["meter"][3] - inset)
    # UADx and CLA-76 both use a single dark panel with no blue band.
    L["stripe"] = (ml, mt, mr, mb)

    # the diamond sits above the meter on both references
    mx = (L["meter"][0] + L["meter"][2]) * 0.5
    bw = float(parts["badge"]["diamond_width"])
    bh = float(parts["badge"]["diamond_height"])
    L["badge"] = (mx - bw, 16.0, mx + bw, 16.0 + bh * 2.0)

    # Modern strip: explicit pixel positions, relative to the panel's left edge.
    mstrip = parts["modern_strip"]
    mtop = L["modern"][1] + 12.0
    mh = (L["modern"][3] - L["modern"][1]) - 17.0
    mk = float(mstrip["modern_knob_diameter"])
    for i, key in enumerate(("mixKnob", "headroomKnob", "tiltKnob")):
        x = ml + float(mstrip["knob_first_x"]) + i * float(mstrip["knob_pitch"])
        L[key] = centre((x, mtop, x + mk, mtop + mh), mk, mk, 0)
    rw = float(mstrip["rocker_size"]["w"])
    rh = float(mstrip["rocker_size"]["h"])
    for key, ox in zip(("colorRocker", "qualityRocker", "revisionRocker"), mstrip["rocker_x"]):
        x = ml + float(ox)
        L[key] = centre((x, mtop, x + rw, mtop + rh), rw, rh, 0)
    pb_x = ml + float(mstrip["preset_button"]["x"])
    L["presetBtn"] = centre((pb_x, mtop, pb_x + float(mstrip["preset_button"]["w"]), mtop + rh), rw, rh, 0)
    return L


def _rect(r):
    return [round(float(v), 3) for v in r]


def _centre(r):
    return [round((r[0] + r[2]) * 0.5, 3), round((r[1] + r[3]) * 0.5, 3)]


# ---------------------------------------------------------------------------
# plate
# ---------------------------------------------------------------------------
def draw_scale_ring_abs(cv, cx, cy, dot_r, num_r, labels, size=9.5):
    """Printed scale ring: numerals sit outside the fixed skirt, tick dots
    just inside them. Radii are absolute panel pixels."""
    n = len(labels)
    for i in range(n):
        tt = i / (n - 1)
        ang = math.radians(KNOB_MIN + tt * (KNOB_MAX - KNOB_MIN))
        s, c = math.sin(ang), math.cos(ang)
        if labels[i]:
            cv.text(cx + num_r * s, cy - num_r * c, size, C["ink_dim"], labels[i])
        else:
            dx, dy = cx + dot_r * s, cy - dot_r * c
            cv.circle(dx + 0.4, dy + 0.6, 1.6, (0, 0, 0))
            cv.circle(dx, dy, 1.5, C["ink_dim"])
            cv.circle(dx - 0.4, dy - 0.5, 0.6, (90, 90, 90))


def draw_infinity_abs(cv, cx, cy, radius, offset_deg):
    ang = math.radians(KNOB_MIN + offset_deg)
    cv.text(cx + radius * math.sin(ang), cy - radius * math.cos(ang), 9.5, C["ink_dim"], "\u221e")


def bake_plate(T, L, variant, scale, out_path):
    """Render one faceplate variant to a PNG."""
    plate = T["plates"][variant]
    colors = dict(C)
    colors["face_top"] = tuple(plate["face_top"])
    colors["face_mid"] = tuple(plate["face_mid"])
    colors["face_bot"] = tuple(plate["face_bot"])
    colors["stripe_hi"] = tuple(plate["stripe_hi"])
    colors["stripe_lo"] = tuple(plate["stripe_lo"])
    colors["stripe_edge"] = tuple(plate["stripe_edge"])

    cv = Canvas(scale, size=(T["canvas"]["width"], T["canvas"]["height"]))
    ml, mt, mr, mb = L["panel"]
    ear = float(T["rack"]["ear_width"])
    cw = float(T["canvas"]["width"])
    ch = float(T["canvas"]["height"])

    # rack ears
    draw_rack_ear(cv, (0, 0, ear, ch), False, 0xA17C, grain=0.28)
    draw_rack_ear(cv, (cw - ear, 0, cw, ch), True, 0xB33D, grain=0.28)

    # face stock
    cv.v_gradient(ml, mt, mr, mb, colors["face_top"], colors["face_bot"])
    crackle(cv, ml, mt, mr, mb, 0x1176)
    patina(cv, ml, mt, mr, mb, 0x1176, 16)
    scratches(cv, ml, mt, mr, mb, 0x1176, 70)
    dust(cv, ml, mt, mr, mb, 0x1176, 240)
    edge_wear(cv, ml, mt, mr, mb, 0x1176, 90)
    cv.radial(cw * 0.5 - 240, -120, 980,
              [(0, blend_px((226, 232, 240), 14)), (1, (0, 0, 0, 0))])

    # UADx and CLA-76 both use a single dark panel: no blue band, so the
    # plate is just the face stock and the wear layers above.
    mtr = L["meter"]

    # modern strip
    md = L["modern"]
    cv.v_gradient(md[0], md[1], md[2], md[3], (15, 16, 19), (8, 9, 12))
    cv.line(md[0], md[1], md[2], md[1], (50, 50, 50), 1)
    cv.line(md[0], md[1] + 1, md[2], md[1] + 1, (0, 0, 0), 1)
    dust(cv, md[0], md[1], md[2], md[3], 0x1176, 60, 26)


    # printed scale rings
    big = T["parts"]["big_knob"]
    small = T["parts"]["small_knob"]
    for key in ("inputKnob", "outputKnob"):
        r = L[key]
        cx, cy = (r[0] + r[2]) * 0.5, (r[1] + r[3]) * 0.5
        draw_scale_ring_abs(cv, cx, cy, float(big["scale_dot_radius"]),
                            float(big["scale_numeral_radius"]), big["scale_labels"], 10.0)
        draw_infinity_abs(cv, cx, cy, float(big["scale_numeral_radius"]),
                          float(big["infinity_offset_deg"]))
    for key in ("attackKnob", "releaseKnob"):
        r = L[key]
        cx, cy = (r[0] + r[2]) * 0.5, (r[1] + r[3]) * 0.5
        draw_scale_ring_abs(cv, cx, cy, float(small["scale_dot_radius"]),
                            float(small["scale_numeral_radius"]), small["scale_labels"], 8.0)

    # legends
    ik = L["inputKnob"]
    draw_silkscreen(cv, (ik[0] + ik[2]) / 2, ik[3] + 16, 11.5, C["ink"], "INPUT", bold=True)
    ok = L["outputKnob"]
    draw_silkscreen(cv, (ok[0] + ok[2]) / 2, ok[3] + 16, 11.5, C["ink"], "OUTPUT", bold=True)
    ak = L["attackKnob"]
    rk = L["releaseKnob"]
    draw_silkscreen(cv, (ak[0] + ak[2]) / 2, ak[1] - 16, 10.0, C["ink_dim"], "ATTACK")
    draw_silkscreen(cv, (rk[0] + rk[2]) / 2, rk[1] - 24, 10.0, C["ink_dim"], "RELEASE")
    draw_silkscreen(cv, (ak[0] + ak[2]) / 2, ak[3] - 2, 6.5, C["ink_faint"], "SLO")
    rs = L["ratioSlot"]
    draw_silkscreen(cv, (rs[0] + rs[2]) / 2, rs[1] - 16, 10.0, C["ink_dim"], "RATIO")

    # ratio numerals, printed to the left of the milled slot
    rlab = L["ratioLabels"]
    positions = T["parts"]["ratio_switch"]["positions_top_to_bottom"]
    rcell = (rlab[3] - rlab[1]) / float(len(positions))
    for i, num in enumerate(positions):
        draw_silkscreen(cv, (rlab[0] + rlab[2]) * 0.5, rlab[1] + rcell * (i + 0.5), 9.5,
                        C["ink_dim"], num)
    ms = L["meterModeSlot"]
    draw_silkscreen(cv, (ms[0] + ms[2]) / 2, ms[1] - 16, 10.0, C["ink_dim"], "METER")

    # diamond mark above the meter
    bd = L["badge"]
    bcx, bcy = (bd[0] + bd[2]) / 2, (bd[1] + bd[3]) / 2
    dw = float(T["parts"]["badge"]["diamond_width"])
    dh = float(T["parts"]["badge"]["diamond_height"])
    pts = [(bcx, bcy - dh), (bcx + dw, bcy), (bcx, bcy + dh), (bcx - dw, bcy)]
    for i in range(4):
        cv.line(pts[i][0], pts[i][1], pts[(i + 1) % 4][0], pts[(i + 1) % 4][1], C["ink_dim"], 1.4)
    cv.text(bcx, bcy - 1, 12, C["ink"], "EE", bold=True)

    # model wordmark under the meter, the way both references print it
    mcx = (mtr[0] + mtr[2]) * 0.5
    draw_silkscreen(cv, mcx, mtr[3] + 24, 9.5, C["ink_dim"], T["branding"]["model_line"])
    draw_silkscreen(cv, mcx, mtr[3] + 46, 22.0, C["ink"],
                    T["branding"]["model_wordmark"], bold=True)
    draw_silkscreen(cv, mcx, mtr[3] + 62, 8.0, C["ink_faint"],
                    T["branding"]["manufacturer"], bold=True)
    draw_silkscreen(cv, mcx, mtr[3] + 74, 7.0, C["ink_faint"], plate["revision_text"])

    # modern strip legends
    draw_silkscreen(cv, md[0] + 13, (md[1] + md[3]) / 2, 7.5, C["ink_faint"], "MODERN")
    for key, lab in (("mixKnob", "MIX"), ("headroomKnob", "HEADROOM"), ("tiltKnob", "SC TILT")):
        r = L[key]
        draw_silkscreen(cv, (r[0] + r[2]) / 2, r[1] - 8, 10.0, C["ink_dim"], lab)
    for key, lab in (("colorRocker", "COLOR"), ("qualityRocker", "QUALITY"),
                     ("revisionRocker", "REVISION")):
        r = L[key]
        draw_silkscreen(cv, (r[0] + r[2]) / 2, r[1] - 8, 10.0, C["ink_dim"], lab)
    draw_silkscreen(cv, md[2] - 12, md[3] - 7, 7.5, C["ink_faint"], "EEF LABs  v1.0.0", anchor="rm")

    cv.burn()
    img = Image.fromarray(np.clip(cv.px, 0, 255).astype(np.uint8), "RGB")
    img.save(out_path)
    return img.size


def bake_plate_tiles(T, L, variant, scale, outdir, tiles=2):
    """Render a faceplate and write it as horizontal tiles.

    A 2800x648 plate is wider than the 2048 px texture limit some GL contexts
    report, so the plate is split into equal tiles. The renderer draws them
    side by side; the pixels are identical.
    """
    cw = float(T["canvas"]["width"])
    ch = float(T["canvas"]["height"])
    tmp = os.path.join(outdir, f"_plate-{variant}.png")
    bake_plate(T, L, variant, scale, tmp)
    img = Image.open(tmp)
    os.remove(tmp)

    tile_w = cw / tiles
    out = []
    for i in range(tiles):
        l = int(round(i * tile_w * scale))
        r = int(round((i + 1) * tile_w * scale))
        name = f"plate-{variant}-{i}.png"
        img.crop((l, 0, r, img.size[1])).save(os.path.join(outdir, name))
        out.append({
            "tex": f"plate_{variant}_{i}",
            "file": name,
            "rect": [round(i * tile_w, 3), 0.0, round((i + 1) * tile_w, 3), ch],
            "w": round(tile_w, 3),
            "h": ch,
        })
    return out


# ---------------------------------------------------------------------------
# parts
# ---------------------------------------------------------------------------
def mask_circle(cv, cx, cy, r):
    """Multiply the alpha channel by an antialiased circular mask.

    `Canvas.radial` fills its whole bounding box with the outermost stop, which
    would leave an opaque square around every round part. This cuts the part
    back to its real silhouette.
    """
    if not cv.alpha:
        raise ValueError("mask_circle needs an RGBA canvas")
    h, w = cv.px.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w]
    d = np.sqrt((xx / cv.s - cx) ** 2 + (yy / cv.s - cy) ** 2)
    cov = np.clip((r - d) * cv.s + 0.5, 0.0, 1.0)
    cv.px[..., 3] *= cov


def bake_big_skirt(T, scale, out_path):
    """Fixed black plastic skirt under the INPUT/OUTPUT knobs."""
    spec = T["parts"]["big_knob"]
    d = float(spec["skirt_diameter"])
    cv = Canvas(scale, size=(d, d), alpha=True)
    cx = cy = d * 0.5
    r = d * 0.5
    contact_shadow(cv, cx, cy, r, 6)
    cv.circle(cx, cy, r, None, (58, 58, 62), 1)
    cv.radial(cx - r * 0.34, cy - r * 0.40, r * 1.55,
              [(0, (44, 44, 48)), (0.45, (30, 30, 33)), (1, (14, 14, 16))])
    # moulding seam highlight along the lit edge
    specular(cv, cx, cy, r * 0.97, r * 0.07, 0.55)
    specular(cv, cx, cy, r * 0.97, r * 0.05, 0.18, 65, 60)
    # edge chips
    g = rng(0x51AB)
    for _ in range(9):
        a0 = next(g) * math.tau
        rr = r * (0.94 + next(g) * 0.06)
        ln = r * (0.03 + next(g) * 0.06)
        cv.line(cx + rr * math.sin(a0), cy - rr * math.cos(a0),
                cx + (rr + ln) * math.sin(a0), cy - (rr + ln) * math.cos(a0),
                (92, 92, 96), 1.0)
    cv.burn()
    mask_circle(cv, cx, cy, r - 0.5)
    img = Image.fromarray(np.clip(cv.px, 0, 255).astype(np.uint8), "RGBA")
    img.save(out_path)
    return img.size


def bake_big_cap(T, scale, out_path):
    """Rotating chrome cap with its black pointer bar.

    The cap is eccentric (offset down-left) exactly like the hardware. The
    pointer is engraved on the cap and points at 12 o'clock in texture space,
    so the renderer rotates the whole texture by the knob angle.
    """
    spec = T["parts"]["big_knob"]
    d = float(spec["skirt_diameter"])
    cv = Canvas(scale, size=(d, d), alpha=True)
    cx = cy = d * 0.5
    cap_r = float(spec["cap_diameter"]) * 0.5
    off_x = float(spec["cap_offset"]["x"])
    off_y = float(spec["cap_offset"]["y"])
    ccx, ccy = cx + off_x, cy + off_y
    collar_r = float(spec["collar_outer_diameter"]) * 0.5

    # Dark knob body, concentric like the UADx and CLA-76 knobs. The gradient
    # is concentric on purpose: a directional highlight would rotate with the
    # texture. The renderer adds the fixed specular live.
    cv.circle(ccx, ccy, collar_r, (44, 44, 48))
    cv.radial(ccx, ccy, collar_r * 1.02,
              [(0.0, (74, 74, 79)), (0.55, (52, 52, 57)),
               (0.85, (32, 32, 36)), (1.0, (20, 20, 23))])
    # knurled collar around the cap
    teeth = int(spec["collar_teeth"])
    for i in range(teeth):
        a = i * math.tau / teeth
        s, c = math.sin(a), math.cos(a)
        lit = 0.5 + 0.5 * (s * LIGHT[0] * -1 + c * LIGHT[1] * -1)
        g = int(120 + 100 * lit)
        cv.line(ccx + cap_r * 0.99 * s, ccy - cap_r * 0.99 * c,
                ccx + collar_r * s, ccy - collar_r * c, (g, g, g + 4), 0.6)
    cv.circle(ccx, ccy, collar_r, None, (44, 44, 48), 0.8)
    cv.burn()

    # cut the rotating assembly back to its real silhouette before adding the
    # pointer, which is allowed to reach past the collar
    mask_circle(cv, ccx, ccy, collar_r)

    # pointer: a light bar from the knob axis outward, pointing at 12 o'clock
    # in texture space, the way both references mark the knob position
    r_in, r_out = d * 0.16, d * 0.455
    cv.line(cx, cy - r_in, cx, cy - r_out, (16, 16, 18), 5.2)
    cv.line(cx, cy - r_in, cx, cy - r_out, (206, 204, 196), 3.0)
    cv.burn()
    img = Image.fromarray(np.clip(cv.px, 0, 255).astype(np.uint8), "RGBA")
    img.save(out_path)
    return img.size


def bake_small_dome(T, scale, out_path):
    """Rotating dark knob for ATTACK / RELEASE and the modern strip.

    UADx and CLA-76 both draw these as dark knobs with a light pointer and no
    separate skirt, so the whole knob is one rotating part.
    """
    spec = T["parts"]["small_knob"]
    d = float(spec["skirt_diameter"])
    cv = Canvas(scale, size=(d, d), alpha=True)
    cx = cy = d * 0.5
    r = float(spec["cap_diameter"]) * 0.5
    contact_shadow(cv, cx, cy, r, 4)
    cv.circle(cx, cy, r, None, (58, 58, 62), 1)
    cv.radial(cx, cy, r * 1.02,
              [(0, (86, 86, 91)), (0.45, (60, 60, 65)), (0.82, (38, 38, 42)),
               (1.0, (22, 22, 25))])
    # knurled rim
    knurl(cv, cx, cy, r * 0.86, r * 1.0, 40)
    cv.burn()
    mask_circle(cv, cx, cy, r - 0.5)
    # light pointer at 12 o'clock in texture space, matching the big knobs
    cv.line(cx, cy - r * 0.18, cx, cy - r * 0.86, (14, 14, 16), 4.6)
    cv.line(cx, cy - r * 0.18, cx, cy - r * 0.86, (208, 206, 198), 2.6)
    cv.burn()
    img = Image.fromarray(np.clip(cv.px, 0, 255).astype(np.uint8), "RGBA")
    img.save(out_path)
    return img.size


def bake_rocker(T, scale, out_path, pressed):
    """Ratio rocker switch, up (released) or down (pressed).

    The two states have to be told apart at 1x without relying on the lamp, so
    the pressed cap sits 1.5 px lower, loses its top bevel and picks up a
    shadow along the top edge.
    """
    spec = T["parts"]["ratio_switch"]
    w = float(spec["rocker_width"])
    h = float(spec["rocker_height"])
    cv = Canvas(scale, size=(w, h), alpha=True)
    travel = float(spec["rocker_travel"]) if pressed else 0.0
    top = 1.0 + travel
    bot = h - 1.0 + travel

    # the cap face: a shallow vertical ramp so the moulding reads
    cv.v_stops(0, top, w, bot, [(0.0, (46, 46, 50)), (0.45, (34, 34, 38)),
                                (1.0, (22, 22, 25))] if not pressed else
               [(0.0, (26, 26, 29)), (0.5, (20, 20, 23)), (1.0, (16, 16, 18))])
    # side bevels
    cv.line(0.8, top + 1.0, 0.8, bot - 1.0, (58, 58, 63), 1.0)
    cv.line(w - 0.8, top + 1.0, w - 0.8, bot - 1.0, (12, 12, 14), 1.0)
    if pressed:
        # shadow along the top edge where the cap has dropped into the slot
        cv.line(1.0, top + 0.6, w - 1.0, top + 0.6, (8, 8, 10), 1.4)
        cv.line(1.0, bot - 0.8, w - 1.0, bot - 0.8, (64, 64, 68), 1.0)
    else:
        cv.line(1.0, top + 0.8, w - 1.0, top + 0.8, (92, 92, 98), 1.0)
        cv.line(1.0, bot - 0.8, w - 1.0, bot - 0.8, (10, 10, 12), 1.4)
    # a single horizontal groove across the face
    gy = top + (bot - top) * 0.52
    cv.line(3.0, gy - 0.6, w - 3.0, gy - 0.6, (74, 74, 79), 0.8)
    cv.line(3.0, gy + 0.6, w - 3.0, gy + 0.6, (12, 12, 14), 0.8)

    cv.burn()
    mask_rect = np.zeros_like(cv.px[..., 3])
    y0, y1 = int(round(top * scale)), int(round(bot * scale))
    mask_rect[max(0, y0):min(cv.px.shape[0], y1), :] = 1.0
    cv.px[..., 3] *= mask_rect
    img = Image.fromarray(np.clip(cv.px, 0, 255).astype(np.uint8), "RGBA")
    img.save(out_path)
    return img.size


def bake_lamp(T, scale, out_path):
    """Amber indicator lens."""
    d = 14.0
    cv = Canvas(scale, size=(d, d), alpha=True)
    cx = cy = d * 0.5
    r = d * 0.5
    cv.circle(cx, cy, r, None, (90, 58, 26), 0.8)
    cv.radial(cx, cy, r * 1.05,
              [(0.0, (255, 236, 190, 255)), (0.35, (255, 179, 92, 235)),
               (0.72, (206, 118, 42, 120)), (1.0, (120, 64, 22, 0))])
    cv.burn()
    img = Image.fromarray(np.clip(cv.px, 0, 255).astype(np.uint8), "RGBA")
    img.save(out_path)
    return img.size


def bake_meter_housing(T, scale, out_path):
    """Recessed black housing the meter dial sits in."""
    mspec = T["parts"]["meter"]
    w, h = float(mspec["width"]), float(mspec["height"])
    cv = Canvas(scale, size=(w, h), alpha=True)
    cv.v_stops(0, 0, w, h, [(0, (34, 35, 39)), (0.5, (16, 17, 19)), (1, (8, 8, 10))])
    cv.line(1, 0.8, w - 1, 0.8, (150, 132, 136), 1.2)
    cv.line(0.8, 1, 0.8, h - 1, (120, 92, 95), 1.0)
    cv.line(1, h - 0.8, w - 1, h - 0.8, (0, 0, 0), 1.4)
    cv.line(w - 0.8, 1, w - 0.8, h - 1, (0, 0, 0), 1.4)
    inset = float(mspec["bezel_inset"])
    cv.rect_fill(inset, inset, w - inset, h - inset, (5, 5, 6))
    cv.burn()
    img = Image.fromarray(np.clip(cv.px, 0, 255).astype(np.uint8), "RGBA")
    img.save(out_path)
    return img.size


def meter_face_geometry(T, face_rect):
    """Pivot and arc radii for the dual-scale VU dial, in face-local pixels."""
    mspec = T["parts"]["meter"]
    fl, ft, fr, fb = face_rect
    fw, fh = fr - fl, fb - ft
    pivot = (fw * 0.5, fh * float(mspec["pivot_y_ratio"]))
    arc_r = min(fh * float(mspec["arc_radius_ratio"]),
                (pivot[1]) * float(mspec["arc_radius_pivot_ratio"]))
    radii = mspec["radii"]
    return {
        "pivot": [round(pivot[0], 3), round(pivot[1], 3)],
        "arc_radius": round(arc_r, 3),
        "needle": round(arc_r * float(radii["needle"]), 3),
        "vu_outer": round(arc_r * float(radii["vu_outer"]), 3),
        "vu_label": round(arc_r * float(radii["vu_label"]), 3),
        "gr_inner": round(arc_r * float(radii["gr_inner"]), 3),
        "gr_label": round(arc_r * float(radii["gr_label"]), 3),
        "overload_outer": round(arc_r * float(radii["overload_outer"]), 3),
    }


def bake_meter_face(T, scale, out_path):
    """Aged cream dial with the printed dual scale.

    Note on colour: `blend_px` premixes toward a dark base so that additive
    vector strokes stay subtle, which is right for scratches but wrong for a
    radial wash - it turns a lamp glow into a smudge. Everything soft on this
    dial therefore uses explicit RGBA stops.
    """
    mspec = T["parts"]["meter"]
    inset = float(mspec["face_inset"])
    w = float(mspec["width"]) - inset * 2.0
    h = float(mspec["height"]) - inset * 2.0
    cv = Canvas(scale, size=(w, h))

    # aged cream stock
    cv.v_stops(0, 0, w, h, [(0.0, (238, 193, 133)), (0.45, (226, 172, 108)),
                            (1.0, (206, 150, 88))])
    # lamp bloom behind the top of the arc
    cv.radial(w * 0.5, h * 0.08, h * 1.05,
              [(0.0, (255, 218, 158, 84)), (0.55, (255, 204, 134, 30)),
               (1.0, (255, 196, 124, 0))])
    # the paper yellows toward the bezel
    cv.radial(w * 0.5, h * 0.46, max(w, h) * 0.80,
              [(0.0, (120, 70, 30, 0)), (0.62, (120, 70, 30, 0)), (1.0, (92, 50, 20, 58))])

    geo = meter_face_geometry(T, (0, 0, w, h))
    px_, py_ = geo["pivot"]
    mscale = T["meter_scale"]
    a_min = float(mscale["sweep_min_deg"])
    a_max = float(mscale["sweep_max_deg"])
    ink = tuple(T["colors"]["meter_ink"])
    red = tuple(T["colors"]["overload"])
    paper = (214, 158, 94)

    # red overload flag laid along the arc above 0 VU, between the tick tips
    # and the VU numerals
    t0, t1 = 0.70, 0.995
    a0 = math.radians(a_min + t0 * (a_max - a_min))
    a1 = math.radians(a_min + t1 * (a_max - a_min))
    r_out = geo["vu_outer"] * 1.07
    r_in = geo["vu_outer"] * 0.99
    pts = [(px_ + r_out * math.sin(a0), py_ - r_out * math.cos(a0)),
           (px_ + r_out * math.sin(a1), py_ - r_out * math.cos(a1)),
           (px_ + r_in * math.sin(a1), py_ - r_in * math.cos(a1)),
           (px_ + r_in * math.sin(a0), py_ - r_in * math.cos(a0))]
    cv.draw.polygon([(x * scale, y * scale) for x, y in pts], fill=red)

    # ticks rise from the GR row to the VU row: the two legends read as one
    # connected scale, which is what makes this a 1176 dial
    vu = mscale["vu_labels"]
    n_vu = int(mscale["vu_slots"])
    for i in range(n_vu):
        t = i / (n_vu - 1)
        rad = math.radians(a_min + t * (a_max - a_min))
        s_, c_ = math.sin(rad), math.cos(rad)
        in_red = t > float(mscale["red_zone_t"])
        col = red if in_red else ink
        r_tip = geo["vu_outer"] * (0.97 if in_red else 1.0)
        gap = geo["gr_label"]
        cv.line(px_ + geo["gr_inner"] * s_, py_ - geo["gr_inner"] * c_,
                px_ + (gap - 6.0) * s_, py_ - (gap - 6.0) * c_, col, 1.3)
        cv.line(px_ + (gap + 6.0) * s_, py_ - (gap + 6.0) * c_,
                px_ + r_tip * s_, py_ - r_tip * c_, col, 1.3)
        lx, ly = px_ + geo["vu_label"] * s_, py_ - geo["vu_label"] * c_
        cv.text(lx, ly, 9.6, paper, vu[i])
        cv.text(lx, ly, 8.2, col, vu[i])

    # inner GR legend: 100 on the left, 0 on the right. The numerals sit in
    # the tick band, so they get a paper-coloured halo first.
    gr = mscale["gr_labels"]
    n_gr = int(mscale["gr_slots"])
    for i in range(n_gr):
        t = i / (n_gr - 1)
        rad = math.radians(a_min + t * (a_max - a_min))
        s_, c_ = math.sin(rad), math.cos(rad)
        lx, ly = px_ + geo["gr_label"] * s_, py_ - geo["gr_label"] * c_
        cv.text(lx, ly, 10.2, paper, gr[i])
        cv.text(lx, ly, 8.6, ink, gr[i])

    # VU legends at both ends of the arc
    for side in (0, 1):
        rad = math.radians((a_min - 10.0) if side == 0 else (a_max + 10.0))
        cv.text(px_ + geo["vu_label"] * math.sin(rad), py_ - geo["vu_label"] * math.cos(rad),
                7.0, (128, 78, 40), "VU")

    # the project's own EE diamond, above the pivot
    dw = w * 0.19
    dh = dw * 0.56
    dcx, dcy = px_, py_ - dh * 1.15
    pts = [(dcx, dcy - dh), (dcx + dw, dcy), (dcx, dcy + dh), (dcx - dw, dcy)]
    for i in range(4):
        cv.line(pts[i][0], pts[i][1], pts[(i + 1) % 4][0], pts[(i + 1) % 4][1], (104, 64, 34), 1.1)
    cv.text(dcx, dcy - 1, 7.5, (104, 64, 34), "EE")

    cv.burn()
    img = Image.fromarray(np.clip(cv.px, 0, 255).astype(np.uint8), "RGB")
    img.save(out_path)
    return img.size


def bake_meter_glass(T, scale, out_path):
    """Convex glass overlay: sheen, catch-light and fifty years of dust."""
    mspec = T["parts"]["meter"]
    inset = float(mspec["face_inset"])
    w = float(mspec["width"]) - inset * 2.0
    h = float(mspec["height"]) - inset * 2.0
    cv = Canvas(scale, size=(w, h), alpha=True)
    # broad sheen across the upper face
    cv.radial(w * 0.24, -h * 0.10, max(w, h) * 0.78,
              [(0.0, (255, 252, 238, 30)), (0.55, (255, 255, 255, 10)), (1.0, (0, 0, 0, 0))])
    # tight catch-light in the upper-left lip
    cv.radial(w * 0.17, h * 0.13, w * 0.13,
              [(0.0, (255, 255, 255, 34)), (1.0, (255, 255, 255, 0))])
    # reflected band along the bottom edge
    cv.radial(w * 0.78, h * 1.02, w * 0.45,
              [(0.0, (255, 244, 224, 16)), (1.0, (255, 255, 255, 0))])
    g = rng(0x5EED)
    for _ in range(26):
        x = next(g) * w
        y = next(g) * h
        r = 0.4 + next(g) * 1.4
        a = 18 + next(g) * 26
        cv.circle(x, y, r, (255, 255, 255, int(a)))
    cv.burn()
    img = Image.fromarray(np.clip(cv.px, 0, 255).astype(np.uint8), "RGBA")
    img.save(out_path)
    return img.size


# ---------------------------------------------------------------------------
# manifest
# ---------------------------------------------------------------------------
def strip_notes(value):
    """Drop authoring comments (`_note` keys) before baking.

    The manifest is a runtime artefact: it should carry geometry and colours,
    not prose. Keeping the notes out also keeps the legal string scan in the
    test suite meaningful.
    """
    if isinstance(value, dict):
        return {k: strip_notes(v) for k, v in value.items() if not k.startswith("_")}
    if isinstance(value, list):
        return [strip_notes(v) for v in value]
    return value


def write_manifest(T, L, sizes, out_path, plate_tiles):
    mspec = T["parts"]["meter"]
    face = L["meterFace"]
    geo = meter_face_geometry(T, (0, 0, face[2] - face[0], face[3] - face[1]))
    scale = float(T["assets"]["bake_scale"])
    big = T["parts"]["big_knob"]
    small = T["parts"]["small_knob"]
    rsw = T["parts"]["ratio_switch"]
    msw = T["parts"]["meter_mode_switch"]

    # ratio rockers: four positions, top to bottom. Each cell holds an amber
    # indicator lens on the left and the rocker button on the right.
    slot = L["ratioSlot"]
    n = len(rsw["positions_top_to_bottom"])
    cell = (slot[3] - slot[1]) / n
    lamp_w = 11.0
    rockers = []
    lamps = []
    for i in range(n):
        cy = slot[1] + cell * (i + 0.5)
        lamps.append([round(slot[0] + 2.0, 3), round(cy - lamp_w * 0.5, 3),
                      round(slot[0] + 2.0 + lamp_w, 3), round(cy + lamp_w * 0.5, 3)])
        rockers.append([round(slot[0] + 2.0 + lamp_w + 2.0, 3), round(cy - 17.0, 3),
                        round(slot[2] - 2.0, 3), round(cy + 17.0, 3)])

    # meter mode levers: four positions, top to bottom
    mslot = L["meterModeSlot"]
    mn = len(msw["labels"])
    mcell = (mslot[3] - mslot[1]) / mn
    levers = []
    for i in range(mn):
        levers.append([round(mslot[0] + 2.0, 3), round(mslot[1] + i * mcell + 2.0, 3),
                       round(mslot[2] - 2.0, 3), round(mslot[1] + (i + 1) * mcell - 2.0, 3)])

    def knob_part(rect, skirt_tex, cap_tex, skirt_d, cap_d, cap_off, control):
        cx, cy = _centre(rect)
        skirt = None
        if skirt_tex:
            skirt = {
                "tex": skirt_tex,
                "rect": _rect((cx - skirt_d / 2, cy - skirt_d / 2,
                               cx + skirt_d / 2, cy + skirt_d / 2)),
            }
        return {
            "rect": _rect(rect),
            "control": _rect((rect[0] - (control - (rect[2] - rect[0])) * 0.5,
                              rect[1] - (control - (rect[3] - rect[1])) * 0.5,
                              rect[2] + (control - (rect[2] - rect[0])) * 0.5,
                              rect[3] + (control - (rect[3] - rect[1])) * 0.5)),
            "centre": [cx, cy],
            "skirt": skirt,
            "cap": {"tex": cap_tex, "pivot": [cx, cy],
                    "cap_centre": [round(cx + cap_off[0], 3), round(cy + cap_off[1], 3)],
                    "cap_radius": cap_d / 2},
        }

    manifest = {
        "schema_version": 1,
        "canvas": {"width": T["canvas"]["width"], "height": T["canvas"]["height"]},
        "bake_scale": scale,
        "panel": _rect(L["panel"]),
        "modern_strip": _rect(L["modern"]),
        "stripe": _rect(L["stripe"]),
        "colors": strip_notes(T["colors"]),
        "plates": strip_notes(T["plates"]),
        "meter_scale": strip_notes(T["meter_scale"]),
        "meter_needle": strip_notes(T["meter_needle"]),
        "interaction": strip_notes(T["interaction"]),
        "branding": strip_notes(T["branding"]),
        "textures": {

            "big_skirt": {"file": "part-big-skirt.png", "w": big["skirt_diameter"],
                          "h": big["skirt_diameter"], "scale": scale},
            "big_cap": {"file": "part-big-cap.png", "w": big["skirt_diameter"],
                        "h": big["skirt_diameter"], "scale": scale},
            "small_dome": {"file": "part-small-dome.png", "w": small["skirt_diameter"],
                           "h": small["skirt_diameter"], "scale": scale},
            "rocker_up": {"file": "part-rocker-up.png", "w": rsw["rocker_width"],
                          "h": rsw["rocker_height"], "scale": scale},
            "rocker_down": {"file": "part-rocker-down.png", "w": rsw["rocker_width"],
                            "h": rsw["rocker_height"], "scale": scale},
            "lamp": {"file": "part-lamp.png", "w": 14.0, "h": 14.0, "scale": scale},
            "meter_housing": {"file": "part-meter-housing.png", "w": mspec["width"],
                              "h": mspec["height"], "scale": scale},
            "meter_face": {"file": "part-meter-face.png",
                           "w": face[2] - face[0], "h": face[3] - face[1], "scale": scale},
            "meter_glass": {"file": "part-meter-glass.png",
                            "w": face[2] - face[0], "h": face[3] - face[1], "scale": scale},
        },
        "meter_face": {
            "rect": _rect(face),
            "pivot": [round(face[0] + geo["pivot"][0], 3), round(face[1] + geo["pivot"][1], 3)],
            "pivot_local": geo["pivot"],
            "arc_radius": geo["arc_radius"],
            "needle_radius": geo["needle"],
            "vu_outer_radius": geo["vu_outer"],
            "vu_label_radius": geo["vu_label"],
            "gr_inner_radius": geo["gr_inner"],
            "gr_label_radius": geo["gr_label"],
            "overload_outer_radius": geo["overload_outer"],
        },
        "parts": {
            "input_knob": knob_part(L["inputKnob"], "big_skirt", "big_cap",
                                    big["skirt_diameter"], big["cap_diameter"],
                                    [big["cap_offset"]["x"], big["cap_offset"]["y"]],
                                    big["control_size"]),
            "output_knob": knob_part(L["outputKnob"], "big_skirt", "big_cap",
                                     big["skirt_diameter"], big["cap_diameter"],
                                     [big["cap_offset"]["x"], big["cap_offset"]["y"]],
                                     big["control_size"]),
            "attack_knob": knob_part(L["attackKnob"], None, "small_dome",
                                     small["skirt_diameter"], small["cap_diameter"],
                                     [0.0, 0.0], small["control_size"]),
            "release_knob": knob_part(L["releaseKnob"], None, "small_dome",
                                      small["skirt_diameter"], small["cap_diameter"],
                                      [0.0, 0.0], small["control_size"]),
            "mix_knob": knob_part(L["mixKnob"], None, "small_dome",
                                  small["skirt_diameter"], small["cap_diameter"],
                                  [0.0, 0.0], small["control_size"]),
            "headroom_knob": knob_part(L["headroomKnob"], None, "small_dome",
                                       small["skirt_diameter"], small["cap_diameter"],
                                       [0.0, 0.0], small["control_size"]),
            "tilt_knob": knob_part(L["tiltKnob"], None, "small_dome",
                                   small["skirt_diameter"], small["cap_diameter"],
                                   [0.0, 0.0], small["control_size"]),
            "ratio_slot": {"rect": _rect(slot), "rockers": rockers, "lamps": lamps,
                           "labels": rsw["positions_top_to_bottom"],
                           "label_rect": _rect(L["ratioLabels"])},
            "meter_mode_slot": {"rect": _rect(mslot), "levers": levers,
                                "labels": msw["labels"],
                                "label_rect": _rect(L["meterModeLabels"])},
            "meter": {"housing_rect": _rect(L["meter"]), "face_rect": _rect(face)},
            "badge": {"rect": _rect(L["badge"])},
            "color_rocker": {"rect": _rect(L["colorRocker"])},
            "quality_rocker": {"rect": _rect(L["qualityRocker"])},
            "revision_rocker": {"rect": _rect(L["revisionRocker"])},
            "preset_button": {"rect": _rect(L["presetBtn"])},
        },
        "plate_tiles": {v: [{"tex": t["tex"], "rect": t["rect"]} for t in tiles]
                        for v, tiles in plate_tiles.items()},
        "z_order": ["plate", "skirt", "cap", "pointer", "rocker", "lamp",
                     "meter_housing", "meter_face", "needle", "glass", "focus_ring"],
    }
    with open(out_path, "w", encoding="utf-8") as fh:
        json.dump(manifest, fh, indent=2, sort_keys=False)
        fh.write("\n")
    return manifest


def bake_all(tokens_path=None, outdir=None):
    T = load_tokens(tokens_path)
    outdir = outdir or BAKE_OUTDIR
    os.makedirs(outdir, exist_ok=True)
    scale = float(T["assets"]["bake_scale"])

    L = bake_layout(T)
    L["meterBay"] = (L["panel"][0] + (L["panel"][2] - L["panel"][0]) * T["columns"]["meter"][0],
                     L["panel"][1],
                     L["panel"][0] + (L["panel"][2] - L["panel"][0]) * T["columns"]["meter"][1],
                     L["panel"][3])

    sizes = {}
    plate_tiles = {}
    for variant in ("reve", "reva"):
        plate_tiles[variant] = bake_plate_tiles(T, L, variant, scale, outdir)
        for tile in plate_tiles[variant]:
            print(f"  {tile['file']}: {int(tile['w'] * scale)}x{int(tile['h'] * scale)}")

    parts = [
        ("part-big-skirt.png", lambda p: bake_big_skirt(T, scale, p)),
        ("part-big-cap.png", lambda p: bake_big_cap(T, scale, p)),
        ("part-small-dome.png", lambda p: bake_small_dome(T, scale, p)),
        ("part-rocker-up.png", lambda p: bake_rocker(T, scale, p, False)),
        ("part-rocker-down.png", lambda p: bake_rocker(T, scale, p, True)),
        ("part-lamp.png", lambda p: bake_lamp(T, scale, p)),
        ("part-meter-housing.png", lambda p: bake_meter_housing(T, scale, p)),
        ("part-meter-face.png", lambda p: bake_meter_face(T, scale, p)),
        ("part-meter-glass.png", lambda p: bake_meter_glass(T, scale, p)),
    ]
    for name, fn in parts:
        sizes[name] = fn(os.path.join(outdir, name))
        print(f"  {name}: {sizes[name][0]}x{sizes[name][1]}")

    manifest = write_manifest(T, L, sizes, os.path.join(outdir, "manifest.json"), plate_tiles)
    total = 0
    for name in os.listdir(outdir):
        if name.endswith(".png"):
            total += os.path.getsize(os.path.join(outdir, name))
    print(f"  manifest.json written")
    print(f"  total PNG bytes: {total} ({total / 1048576.0:.2f} MiB)")
    return manifest


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "tile":
        # 2026-12-27 redesign: style tile from plugin/Ee1176/ui/design_tokens.json
        import ee_render
        print("%dx%d" % ee_render.tile(sys.argv[2] if len(sys.argv) > 2 else "style-tile.png"))
    elif len(sys.argv) > 1 and sys.argv[1] == "mockup":
        import ee_render
        print("\n".join(ee_render.mockups(sys.argv[2] if len(sys.argv) > 2 else ".")))
    elif len(sys.argv) > 1 and sys.argv[1] == "bake-plugin":
        # 2026-12-27 redesign: plug-in PNGs and ui/GeneratedLayout.h
        import ee_render
        print("\n".join(ee_render.bake()))
    elif len(sys.argv) > 1 and sys.argv[1] == "assembled":
        import ee_render
        print("%dx%d" % ee_render.assembled(sys.argv[2] if len(sys.argv) > 2 else "assembled.png"))
    elif len(sys.argv) > 1 and sys.argv[1] == "bake":
        bake_all(*sys.argv[2:])
    else:
        main()
