# ii76 reference gate

The 1176LN numbers this repo is aiming at, plus the measurement that checks them.
Run it with `python3 reference/1176/check.py`; it writes a run record under
`quality/reference-1176/` and exits non-zero on any failed gate.

Content comes from page 3 of the local research brief, which quotes the 1176LN
manual. The manual itself is not in the repo, so `spec.json` records the quote and
page for every number. Frequency response is listed as pending because the brief
does not state it; the probe measures it anyway, without a pass/fail gate, so a
future verified spec can gate an existing record.

Attack/release time constants and the 0.5% THD target are already gated by
`dsp-tests/fet1176_timing_test.cpp` and `dsp-tests/fet1176_thd_test.cpp`; this
harness adds the static curve per ratio, the near-threshold boost invariant and
the meter-versus-audio check, which nothing else covers.

Evidence class is the DSP core compiled from headers. It says nothing about the
built or installed plugin, a DAW host, the UI or listening. Those stay separate
gates with their own binary SHA256 and host versions.

Current status (2026-10-27): 88/88 gates pass. The all-buttons failures were the
small-signal gain of `fetShape` (drive/tanh(drive) ~ 2.7 at drive 2.7) blended in
at 20%, which added a flat +2.57 dB below threshold and +5.18 dB once compression
started, both outside the meter. Normalising by drive instead of tanh(drive)
removes it; the meter now tracks the audio to within 0.01 dB and normal mode moves
by at most 0.28 dB. Host renders agree (48 kHz / 512, in/out unity, 4:1).

The reference does not explain the removed boost. UADx all-buttons sits 0.48-0.87
dB below its own 20:1 at the same knob across 33 dB of level, so it carries no
level-dependent static gain. EE all-buttons is a lower-threshold 16:1 curve, which
is a voicing difference to settle by listening, not by this gate.
