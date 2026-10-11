# Live-bounce A/B evidence — 2026-10-11 (run-20261010-uad set, Live 12.4.5)

Pilot for strict host-bounce comparison (U5.3): session resampling path in Ableton
Live via bridge socket 127.0.0.1:9877. Input `nominal_r4_input.wav` (-18 dBFS
1 kHz sine, 2 s, 48 kHz) played as a looping clip; armed "4-Audio" track records
master via Resampling input.

## Method

- Track "3-nominal_r4_input" (audio): clip `nominal_r4_input.wav`, looping, warping off.
- Chain A: EE-1176 mkii on, params per `quality/ee1176-level-matched.json` nominal_r4
  (Input 0.4, Output 0.79407, Attack/Release 0.5, 4:1, 4x oversampling, Rev E).
- Chain B: EE-1176 mkii Device On = 0 (bypass), UADx 1176 FET Compressor (AUv2,
  browser URI `query:Plugins#AUv2:Universal Audio (UADx):UADx 1176 FET Compressor`),
  params per `quality/uad-1176-ratio-level-sweep.json` nominal_r4
  (Input 0.5, Output 0.625, Attack/Release 0.5, Ratio 0.0 = "4:1", Meter "+4").
- Record: `trigger_session_record record_length=8` (8 beats = 4 s at 120 BPM);
  clip_trigger_quantization 4 — source clip must be looping or the take starts
  after the clip ends (first silent take).

## Takes (4-Audio track, recorded to ~/Music/Ableton/Live Recordings/)

- 0002/0003: EE-1176 bounce (duplicate triggers, identical)
- 0006: UADx bounce
- 0001/0004/0005: silent/aborted (pre-fix or empty-clip triggers)

## Results

| comparison | corr | gain | resid |
|---|---|---|---|
| Live EE vs deterministic EE render | 0.9998 | -0.01 dB | -50.4 dB |
| Live UADx vs deterministic UADx render | 0.9961 | +1.05 dB | -37.0 dB |
| **Live EE vs Live UADx (same path)** | 1.0000 | +0.42 dB | **-64.7 dB** |

Spectral (steady-state window): EE h2 -62.6 dBc / h3 -69.5 dBc,
UADx h2 -62.3 dBc / h3 -69.3 dBc.

The two live bounces are closer to each other than either is to its
deterministic render — for nominal 4:1 the plugins are effectively
indistinguishable at this level (-18 dBFS, low GR), and the UADx deterministic
render is the outlier (~1 dB level drift vs live, likely AU param rounding
"0.62" or analog-model variance).

## Binary provenance

- EE-1176 mkii installed binaries: VST3 SHA256 4e435591…c4622c, AU e33b0adc…
- Deterministic refs: runs/ee1176-level-matched-20261010-163357-b9ec2dc1,
  runs/uadx-1176-ratio-level-sweep-20261010-154902-a61f2d0a

