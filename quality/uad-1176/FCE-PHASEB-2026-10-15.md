# FetCircuitEngine Phase B — fixture replay vs UADx (2026-10-15)

Engine: plugin/Ee1176/FetCircuitEngine.hpp (fetcomp-dsp port, commit 146b877).
Renderer: dsp-tests/fet_circuit_render (PanelCal faceplate mapping, 48 kHz,
512-block, 2x default). Reference: runs/uadx-1176-ratio-level-sweep-…-a61f2d0a,
same input WAVs, UADx params {In .5, Out .625, Atk/Rel .5, ratio enum}.

## Result: port is mechanically correct, shipped calibration does NOT match our UADx

Level: needed a constant +2.4 dB-equivalent output trim (outNorm 0.625 -> ~0.683)
in all 10 scenarios — absorbable as a calibration constant, but signals the
PanelCal/normalised-faceplate assumption is off for our UADx.

Level-matched harmonic deltas (FCE - UADx, steady window):

| scenario | h2 delta | h3 delta | THD delta | FCE h2/h3/THD | UAD h2/h3/THD |
| --- | --- | --- | --- | --- | --- |
| nominal_r4 | +8.2 | -1.2 | +0.39 | -54.2 / -69.2 / 0.48 | -62.4 / -68.0 / 0.089 |
| nominal_r20 | +12.3 | -6.8 | +0.40 | -53.3 / -71.3 / 0.49 | -65.6 / -64.5 / 0.083 |
| nominal_all | -4.9 | -19.7 | 0.00 | -53.3 / -71.2 / 0.49 | -48.4 / -51.5 / 0.486 |
| hot_r4 | -4.3 | +6.3 | +0.16 | -54.0 / -64.2 / 0.49 | -49.7 / -70.5 / 0.329 |
| hot_r20 | -3.4 | +3.0 | +0.18 | -54.0 / -65.2 / 0.48 | -50.6 / -68.2 / 0.301 |
| hot_all | -9.0 | -13.4 | -0.15 | -54.0 / -64.9 / 0.48 | -45.0 / -51.6 / 0.638 |

Structural finding: FCE h2/THD are nearly flat (-53.3..-54.3 dBc, ~0.48%)
across every scenario — the post-cell iron+Class-A asymmetry saturates at
operating point instead of tracking drive the way the UAD's h2 does
(-66 nominal -> -45 hot). Upstream's own notes flag the same residual
("the rest lives in the iron — next calibration pass") and mark the
all-buttons fit as unsolved ("own RATCAL pending").

What matched: engine is finite/deterministic, compression/release direction
and stereo behaviour are right, GR peak scales sensibly with drive
(-8.95 dB nominal, -19 dB hot).

## Gate verdict

NOT adopted — per docs/FET-CIRCUIT-ENGINE-DESIGN.md §4 ("수용 기준은 우리
측정"), the shipped fit is not portable to our UADx reference. Next is a
real Phase C calibration pass against our captures, not blind adoption:

1. Statics capture (in->out transfer at multiple levels per ratio) ->
   re-solve poleB against OUR UADx (incl. all-buttons).
2. Drive-vs-h2 law: UAD h2 rises ~1 dB/dB with post-cell level; ours is
   pinned. Probe which stage contributes (ironAmount=0 isolates cell+amp;
   linearisation sweep isolates cell k term).
3. PanelCal validity: verify our UADx normalised<->faceplate mapping on the
   installed build (Live device display showed real-unit strings — capture
   them per normalized value via get_device_parameters).
4. If the flat-h2 floor is structural (upstream's known residual), options:
   fit a level-dependent asym law, or keep v1 iron, or hybrid (circuit GR
   + our calibrated colour stages).

Renders: /tmp/fce_runs/*_fce.wav (raw params), *_lm.wav (level-matched).
Metric script: same analysis window 48000..96000 as the fixture.
