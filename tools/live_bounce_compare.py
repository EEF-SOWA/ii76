#!/usr/bin/env python3
"""Compare a Live-recorded take WAV against a deterministic render WAV.

Reads PCM/float WAVs via stdlib wave + numpy. Reports per-channel gain,
correlation after coarse alignment, residual level, and steady-window
THD/h2/h3 for each file. Usage: live_bounce_compare.py LIVE.wav REF.wav
"""

import struct
import sys
import wave

import numpy as np


def load_float_wav(path):
    """Minimal RIFF parser for IEEE-float WAVs the stdlib wave module rejects."""
    data = open(path, "rb").read()
    pos = 12
    fmt, pcm = None, None
    while pos + 8 <= len(data):
        cid, size = data[pos : pos + 4], struct.unpack("<I", data[pos + 4 : pos + 8])[0]
        body = data[pos + 8 : pos + 8 + size]
        if cid == b"fmt ":
            fmt = struct.unpack("<HHIIHH", body[:16])
        elif cid == b"data":
            pcm = body
        pos += 8 + size + (size & 1)
    if fmt is None or pcm is None or fmt[0] != 3:
        raise ValueError(f"unsupported wav format in {path}")
    n_ch, fs, bits = fmt[1], fmt[2], fmt[5]
    x = np.frombuffer(pcm, dtype="<f4" if bits == 32 else "<f8").astype(np.float64)
    return x.reshape(-1, n_ch).T, fs


def load_wav(path):
    try:
        w = wave.open(path, "rb")
    except wave.Error:
        return load_float_wav(path)
    n_ch, sw, fs, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
    raw = w.readframes(n)
    w.close()
    if sw == 4 and w.getcomptype() == "NONE":
        try:
            x = np.frombuffer(raw, dtype="<f4").astype(np.float64)
        except ValueError:
            x = np.frombuffer(raw, dtype="<i4").astype(np.float64) / 2**31
    elif sw == 2:
        x = np.frombuffer(raw, dtype="<i2").astype(np.float64) / 2**15
    elif sw == 3:
        b = np.frombuffer(raw, dtype=np.uint8).reshape(-1, 3)
        x = (b[:, 0] | b[:, 1] << 8 | b[:, 2] << 16).astype(np.int32)
        x = np.where(x >= 2**23, x - 2**24, x).astype(np.float64) / 2**23
    else:
        x = np.frombuffer(raw, dtype="<f8").astype(np.float64)
    return x.reshape(-1, n_ch).T, fs


def db(v):
    return 20 * np.log10(max(v, 1e-12))


def analyze(x, fs, f0=1000.0):
    """RMS + THD/h2/h3 on the steady second half of the signal (mono-mixed)."""
    m = x.mean(axis=0)
    m = m[len(m) // 2 :] if len(m) > fs else m
    n = 1 << int(np.log2(len(m)))
    m = m[:n] * np.hanning(n)
    sp = np.abs(np.fft.rfft(m))
    freqs = np.fft.rfftfreq(n, 1 / fs)
    i0 = np.argmin(np.abs(freqs - f0))

    def amp(h):
        i = np.argmin(np.abs(freqs - f0 * h))
        lo, hi = max(0, i - 3), min(len(sp), i + 4)
        return sp[lo:hi].max()

    fund, h2, h3 = amp(1), amp(2), amp(3)
    total = np.sqrt((sp[1:] ** 2).sum())
    return {
        "rms_db": db(np.sqrt((x**2).mean())),
        "peak_db": db(np.abs(x).max()),
        "thd_pct": 100 * np.sqrt(h2**2 + h3**2 + amp(4) ** 2 + amp(5) ** 2) / fund,
        "h2_dbc": db(h2 / fund),
        "h3_dbc": db(h3 / fund),
    }


def main():
    live, fs_l = load_wav(sys.argv[1])
    ref, fs_r = load_wav(sys.argv[2])
    print("live:", {k: round(v, 3) for k, v in analyze(live, fs_l).items()}, "fs", fs_l)
    print("ref :", {k: round(v, 3) for k, v in analyze(ref, fs_r).items()}, "fs", fs_r)

    # Align by cross-correlation on the mono mix, restricted to +/-0.5 s.
    a, b = live.mean(axis=0), ref.mean(axis=0)
    n = min(len(a), len(b))
    a, b = a[:n], b[:n]
    max_lag = int(0.5 * fs_l)
    corr = np.correlate(a - a.mean(), b - b.mean(), "full")
    lag = np.argmax(corr[n - 1 - max_lag : n - 1 + max_lag]) - max_lag
    a_al = a[max(0, lag) :] if lag >= 0 else a[: lag or None]
    b_al = b[: len(a_al)] if lag >= 0 else b[-lag : -lag + len(a_al)]
    m = min(len(a_al), len(b_al))
    a_al, b_al = a_al[:m], b_al[:m]
    # Drop the first second (record-trigger ramp) before judging match.
    skip = min(int(fs_l), m // 4)
    a_al, b_al = a_al[skip:], b_al[skip:]
    gain = np.sqrt((a_al**2).sum() / max((b_al**2).sum(), 1e-12))
    resid = a_al / gain - b_al
    r = float(np.corrcoef(a_al, b_al)[0, 1])
    print(f"align lag {lag} samples, gain {db(gain):+.2f} dB, corr {r:.4f}, "
          f"residual {db(np.sqrt((resid**2).mean())/np.sqrt((b_al**2).mean())):.1f} dB")


if __name__ == "__main__":
    main()
