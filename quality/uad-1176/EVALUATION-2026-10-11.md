# Sound engine objective evaluation — 2026-10-11

Candidate: EE-1176 mkii, VST3 SHA256 4e4355915077d507bf7d48c02ed7b6621876b8e50b04473eed403e8f10c4622c (4x oversampling, GR-coupled even-path calibration)
Reference: UADx 1176 FET Compressor, SHA256 3554ae3ebe602a83afcc7e66d8a1691f5b1e611fb221edaa35af22b208730f03
Evidence classes: (A) deterministic eonqc renders, (B) Ableton Live 12.4.5 session bounce, (C) host validators, (D) listening — pending.

## Scorecard vs UADx (level-matched fixture, 10 scenarios, 48 kHz)

| metric | result | verdict |
| --- | --- | --- |
| Output level match | max |RMS Δ| 0.021 dB | matched (A) |
| Even harmonics (h2) | max |Δ| 1.05 dB across 10 scenarios | matched (A) |
| THD at matched drive | mean |Δ| 0.018 pp, worst -0.037 pp | matched (A) |
| Odd harmonics (h3) | max |Δ| 3.03 dB, all cases below -64 dBc | unresolvable — under UAD run-to-run noise floor (A) |
| Nominal 4:1 program identity | Live EE vs Live UADx: corr 1.0000, residual -64.7 dB after 0.42 dB match | objectively indistinguishable at nominal settings (B) |
| Live bounce = offline render | corr 0.9998, residual -50.4 dB | deterministic renders represent in-host output (B) |

## Engine behaviour (from shared-manifest + unit runs, A/C)

- All-buttons-in: THD and h2 both follow UAD trend — hot_all h2 delta now -0.81 dB (was +3.84 before GR calibration); nominal_all THD 0.47% vs EE matching within 0.02 pp.
- Program-dependent release (U3): fast/slow release paths implemented and unit-tested; not numerically A/B'd against UAD timing.
- Alias residual: ours -48.2 dBc vs UAD -36.7 dBc at 7 kHz hot — our noise floor is 11.5 dB cleaner (U1 baseline was +20 dB worse; fixed).
- Odd-harmonic energy at 7 kHz hot: h3 -28.1 dBc vs UAD -49.8 dBc — our shaper produces visibly more h3 at extreme drive; unmatched-input caveat applies but the gap is large enough to be real.
- Latency 35 samples (pluginval/auval reported). Offline render ~37-41x realtime at 48 kHz/512 — no in-host CPU profile taken.

## Validation gates passed (C)

- dsp-tests 12/12, pluginval strictness 10 VST3 + AU SUCCESS, auval SUCCEEDED.
- Ableton Live device insert + parameter control verified via AbletonMCP.

## Honest limits

- Only generic UADx revision installed — Rev A/E targets uncalibrated (plugin has Rev switch, default Rev E).
- UADx itself drifts ~1 dB between deterministic render and Live bounce (analog-model variance or AU param rounding) — sets a floor on any "match" claim.
- Attack-time curve, GR-meter ballistics, and frequency response were never swept against UAD — judged only through harmonic/level metrics.
- 4x oversampling uses Lagrange interpolation with a documented HF rolloff (~1% THD shift at 7 kHz); Thiran upgrade noted in code, not done.
- Listening gate open: blind A/B set at ~/Desktop/1176-blind-2026-10-10/ is staged, unscored.

## Bottom line

At nominal operating points the engine is objectively equivalent to UADx (residual -65 dB through an identical Live path). Remaining measurable gaps are concentrated in odd-harmonic character under hot drive and behaviours never swept (timing, frequency response). The numbers support "sonically faithful at nominal settings", not "indistinguishable at all settings".

