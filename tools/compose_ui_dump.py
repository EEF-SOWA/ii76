#!/usr/bin/env python3
"""Compose the EE-1176 UI offscreen dump into a single panel image.

The plug-in can render its controls into IGraphics layers and save the raw
RGBA next to a rect list — see ui/DesignSystem.h (DebugDump* helpers) and the
sentinel file /tmp/EE1176_DUMP_UI. This script reassembles those layers at
their layout positions so the faceplate can be inspected even when the app
window is buried under other full-screen apps.

Usage:
    python3 tools/compose_ui_dump.py /tmp/ee1176_ui out.png
"""

import os
import struct
import sys

import numpy as np
from PIL import Image


def read_raw(path):
    with open(path, "rb") as f:
        magic = f.read(4)
        if magic != b"EEL1":
            raise ValueError(f"{path}: bad magic {magic!r}")
        w, h = struct.unpack("<ii", f.read(8))
        (scale,) = struct.unpack("<f", f.read(4))
        data = np.frombuffer(f.read(), dtype=np.uint8)
    px = data.reshape(h, w, 4).astype(np.float32)
    # NanoVG layer pixels are straight (un-premultiplied) RGBA.
    return px, int(scale)


def paste(canvas, px, rect, scale):
    l, t, r, b = rect
    l, t, r, b = int(round(l * scale)), int(round(t * scale)), int(round(r * scale)), int(round(b * scale))
    h, w = px.shape[:2]
    ph, pw = b - t, r - l
    if h != ph or w != pw:  # layer bounds may be padded; centre-crop
        px = px[:ph, :pw]
    alpha = px[:, :, 3:4] / 255.0
    region = canvas[t:b, l:r]
    canvas[t:b, l:r] = px[:, :, :3] * alpha + region * (1.0 - alpha)


def main():
    src = sys.argv[1] if len(sys.argv) > 1 else "/tmp/ee1176_ui"
    out = sys.argv[2] if len(sys.argv) > 2 else "/tmp/ee1176_ui/panel.png"

    rects = {}
    rects_path = os.path.join(src, "rects.txt")
    if os.path.exists(rects_path):
        with open(rects_path) as f:
            for line in f:
                parts = line.split()
                if len(parts) == 5:
                    rects[parts[0]] = tuple(float(v) for v in parts[1:])

    face_path = os.path.join(src, "face.raw")
    if not os.path.exists(face_path):
        print("no face.raw — run the plug-in with /tmp/EE1176_DUMP_UI present")
        return 1

    face_px, scale = read_raw(face_path)
    # The faceplate layer covers the whole plug-in bounds (1180x330 at 1x).
    canvas = np.zeros((face_px.shape[0], face_px.shape[1], 3), dtype=np.float32)
    alpha = face_px[:, :, 3:4] / 255.0
    canvas = face_px[:, :, :3] * alpha

    for name in ("inputKnob", "outputKnob", "attackKnob", "releaseKnob",
                 "mixKnob", "headroomKnob", "tiltKnob", "meter", "ratioSwitch",
                 "meterSwitch", "presetBtn"):
        p = os.path.join(src, f"knob_{name}.raw")
        if name.startswith(("mix", "headroom", "tilt", "input", "output", "attack", "release")):
            p = os.path.join(src, f"knob_{name}.raw")
        if os.path.exists(p) and name in rects:
            px, _ = read_raw(p)
            paste(canvas, px, rects[name], scale)
    # generic pass for the non-knob controls
    for name in ("meter", "ratioSwitch", "meterSwitch", "presetBtn"):
        p = os.path.join(src, f"{name}.raw")
        if os.path.exists(p) and name in rects:
            px, _ = read_raw(p)
            paste(canvas, px, rects[name], scale)

    out_img = Image.fromarray(np.clip(canvas, 0, 255).astype(np.uint8))
    out_img.save(out)
    print(f"wrote {out} ({out_img.size[0]}x{out_img.size[1]})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
