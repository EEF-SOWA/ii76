# U4 result: modern extensions

U4 adds three optional controls outside the UAD generic reference core:

- `ColorBox`: keeps a bounded color path while forcing gain reduction to zero
- `Headroom`: shifts detector reference level from -12 dB to +12 dB around the
  default midpoint
- `SidechainTilt`: adds deterministic transient emphasis to the detector

Their defaults preserve the existing Rev E / flat detector behavior. They are
separate automatable parameters appended after the existing IDs.

## DSP evidence

`dsp-tests/fet1176_color_box_test.cpp` passed:

- Color Box at zero input/output drive produced `0.011873%` THD.
- Color Box reported zero gain reduction after warmup.
- Mix=0 remained dry exact with Color Box enabled.

The full `dsp-tests/run-all.sh` suite passed with 9 tests.

## Loader and fixture evidence

The deployed ii76 VST3 exposes 12 global parameters, with the new extension
IDs after the earlier controls. The final binary was validated at 48 kHz and
512 samples per block.

| item | value |
|---|---|
| UAD VST3 SHA256 | `3554ae3ebe602a83afcc7e66d8a1691f5b1e611fb221edaa35af22b208730f03` |
| ii76 VST3 SHA256 | `2a8744a0a579372713942d6b9e44b760815eb335cafa40c94a53f8b99c818c80` |
| host SHA256 | `232a1a0ca093c9ed13365fe1e9db0de91003d9d6a2774fe32254e338a6eb9f8a` |
| UAD run ID | `04b87275f0b08ad4b7e4ee144f94b66e03dd196def9468b5bee1f272479860ac` |
| ii76 run ID | `7401f36288ea9611bb0d9020f362fe4956fcf28db55c9ea7d748e6404407f5d6` |
| soundcraft scenarios | 7/7 pass for each plugin |
| pluginval | strictness 10 SUCCESS; reported latency 35 samples |
| AU | `AU VALIDATION SUCCEEDED` |

The UAD fixture remains a generic installed UADx reference. It does not expose
revision selection, so Rev A/E calibration and DAW listening remain separate
evidence gates.
