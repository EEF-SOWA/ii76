# U1 result: separate input/output color stages

U1 adds independent input-amplifier and output-amplifier color stages around
the existing FET gain cell. The stages are low-drive, normalized at zero
control gain, and are intentionally a structural first step rather than a
claim that the UAD transfer curves are already matched.

## Reproduction

Both manifests were run at 48 kHz, stereo, 512 samples per block with the
same `eonqc-host` binary.

| item | value |
|---|---|
| UAD VST3 SHA256 | `3554ae3ebe602a83afcc7e66d8a1691f5b1e611fb221edaa35af22b208730f03` |
| ii76 VST3 SHA256 | `dc0fd83d4f9d548daa0f63519302ef1fc22f448c1f4c3ae7791bd0b3c7a7de1a` |
| host SHA256 | `232a1a0ca093c9ed13365fe1e9db0de91003d9d6a2774fe32254e338a6eb9f8a` |
| UAD run ID | `b38ea1a804d2d156e7d0c85f925b384d05f2917d27a4bbdcfe80c4254b885f70` |
| ii76 run ID | `d713cb93d4b3c7942985f5de549f4b9010b82c25e7a6e3a599e0f3fed55159a1` |
| scenario result | 7/7 pass; non-finite count 0 |

The comparison is diagnostic. The RMS column is an external gain match needed
to compare the different UAD and ii76 knob ranges; it is not a quality score.

| scenario | external RMS match (dB) | THD delta, ii76-UAD (percentage points) | alias residual delta (dB) |
|---|---:|---:|---:|
| r4_tone_minus18 | 15.01 | +0.515 | +13.49 |
| r8_tone_minus18 | 15.27 | +0.514 | +14.44 |
| r12_tone_minus6 | 21.46 | +27.538 | +41.98 |
| r20_tone_minus6 | 21.34 | +27.526 | +40.63 |
| all_button_tone_minus6 | 25.50 | +27.286 | +35.65 |
| alias_7k_hot | 15.12 | +31.265 | +20.10 |

The separate stages preserve the existing deterministic tests and do not yet
close the large hot-level distortion or alias residual gap. The next sound
quality gate is to separate and calibrate the FET gain cell and revision
profiles against level-matched UAD captures.
