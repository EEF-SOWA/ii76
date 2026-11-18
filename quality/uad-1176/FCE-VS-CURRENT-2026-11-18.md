# FCE vs current engine — adoption evaluation (2026-11-18)

Scope: decide whether `FetCircuitEngine` (EE1176_ENABLE_CIRCUIT_ENGINE) replaces
`FET1176Processor` as the default DSP path. Evidence class: DSP headers only,
48 kHz, 512-block, 2 s renders, 2x oversampling, Rev E, Headroom 0 dB, Tilt 0.

## Method

One-off A/B renderer (`/tmp/ab/engine_ab.cpp`, sha256
`7da7bec7fe28fe854774f5904eef19b8bf902bd1ab477b9de5cb7dfb2aa2379d`) renders
both headers with the same faceplate positions. FCE was also bisected on its
Input dB to match the current engine's GR per scenario, so the harmonic
comparison is at equal gain reduction. WAVs in `/tmp/ab/out`; key hashes:
`current_r4_hot.wav` `c2c30e78…d12889`, `fcem_r4_hot.wav` `39efb512…215d54`.

## Same knob, different compression

| scenario | current GR dB | FCE GR dB | FCE/current |
| --- | ---: | ---: | ---: |
| r4_nom | 4.50 | 8.29 | 1.84x |
| r8_nom | 2.62 | 7.21 | 2.75x |
| r12_nom | 0.91 | 6.47 | 7.1x |
| r20_nom | 0.00 | 5.43 | — |
| r4_hot | 22.44 | 28.23 | 1.26x |
| r20_hot | 21.77 | 28.48 | 1.31x |
| all_hot | 33.67 | 29.59 | 0.88x |
| r4_50 | 13.49 | 18.32 | 1.36x |
| all_50 | 22.48 | 17.26 | 0.77x |
| r4_7k | 18.00 | 23.30 | 1.29x |
| r4_burst | 14.18 | 25.80 | 1.82x |
| r4_mix50 | 22.44 | 28.23 | 1.26x |

At Input 0 dB, FCE needs about -4.3 dB to produce the current engine's 4.5 dB
GR (r4_nom); at the hot point it needs +4.9 dB instead of the current +12 dB.
FCE's Input/Output law is a UADx faceplate mapping (`PanelCal`), while the
plugin passes the dB parameter straight through. A drop-in replacement would
change what the Input and Output knobs mean for existing presets and sessions.

## Equal-GR colour

FCE Input was bisected to the current engine's GR. Values are h2 dBc / THD %.

| scenario | current | FCE at matched GR | FCE input dB |
| --- | --- | --- | ---: |
| r4_nom | -214.2 / 0.002 | -70.1 / 0.034 | -4.30 |
| r4_hot | -33.8 / 2.068 | -51.3 / 0.275 | +4.91 |
| r20_hot | -33.8 / 2.069 | -50.9 / 0.286 | +5.03 |
| all_hot | -50.3 / 0.472 | -40.1 / 1.171 | +16.36 |
| r4_50 | -44.9 / 0.586 | -59.0 / 0.474 | +6.17 |
| all_50 | -49.1 / 0.393 | -54.4 / 7.909 | +17.81 |
| r4_7k | -39.1 / 1.115 | -56.2 / 0.155 | +5.53 |

The hot 1 kHz deltas mostly reflect the drive difference created by matching GR
with a different Input law, not a better or worse emulation. At All Buttons and
50 Hz FCE moves the other way (much higher THD).

## What the UADx fixture says

The current engine is already calibrated on the level-matched fixture
(`LEVEL-MATCHED-2026-10-10.json`): max |h2 delta| 1.05 dB, max |h3 delta|
3.03 dB, mean |THD delta| 0.018%. FCE Phase C, with its PanelCal faceplate
mapping applied, also lands close to UADx (hot 1 kHz h2 -50.0 vs -49.7 dBc,
THD 0.326% vs 0.329%). Both engines can match the reference. The difference is
the parameter contract and feature coverage, not the ceiling.

## Decision

Do not switch the default engine to FCE.

- FCE needs a new Input/Output law to keep the knob meaning, which rewrites
  preset behaviour and needs a migration plan.
- FCE has no mapping for Headroom or SidechainTilt; both are shipped parameters.
- All Buttons behaviour at 50 Hz differs strongly (7.9% vs 0.39% THD at matched
  GR), so the all-buttons fit is not ready for the product.
- The current engine already sits inside 1.05 dB h2 and 0.018% THD of UADx on
  the canonical fixture.

FCE stays behind `EE1176_ENABLE_CIRCUIT_ENGINE` as a bench engine. If its
feedback detector is wanted, port one stage at a time into the current engine
and re-run the fixtures; do not replace the parameter law.

## Blocked follow-ups

- Rev A / Rev E separated captures: the installed UADx is the generic
  `uaudio_ua_1176.vst3`; it exposes no revision model selector. A 1176
  Collection licence with model selection is required.
- 50 Hz two-tone IMD against UADx: needs a fresh UADx host render with the
  current fixture, because the U0 baseline predates U1-U5 calibration.
