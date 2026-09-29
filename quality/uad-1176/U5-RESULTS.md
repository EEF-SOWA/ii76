# U5 — Final odd/even harmonic calibration and host evidence

Date: 2026-09-22
Target: EE-1176 mkii / ii76

> Historical record note (2026-09-30): the REAPER subsection below records a
> real REAPER run from 2026-09-22 and is kept verbatim. Host validation now
> uses Ableton Live only; this subsection is not Ableton Live evidence.

U5 completed the final odd/even harmonic calibration pass for the UAD 1176
reference upgrade. The normal FET path keeps the 2x FIR oversampled odd path,
while input asymmetry and GR-dependent All Buttons behavior provide the bounded
even-harmonic path. The final build is the installed binary identified below.

## Binary and render identity

| item | value |
| --- | --- |
| ii76 VST3 SHA256 | 17727c8a0bc4c1a8e2d882a3930444ceceab59acec3aa06f15b78145a184d912 |
| UAD VST3 SHA256 | 3554ae3ebe602a83afcc7e66d8a1691f5b1e611fb221edaa35af22b208730f03 |
| eonqc-host SHA256 | 232a1a0ca093c9ed13365fe1e9db0de91003d9d6a2774fe32254e338a6eb9f8a |
| deterministic render | 48 kHz, stereo, 512-sample block |

## Final run IDs

| run | ID | result |
| --- | --- | --- |
| UAD ratio/level reference | 405ab3b41730e4d37c7f1b9c2f7bb05f496d61383e7050515ab28fe28fef966a | 10/10 pass |
| level-matched final comparison | 98b87893d98167465ef2a70a5b96fe39955abce039d8f0428d650d045cf16110 | 10/10 pass |
| final ratio/level sweep | 09ed7806c59c0385bee40e18a629031f4cb50835a5746fe67de9908f023b1523 | 10/10 pass |
| canonical U5 fixture | a03347da2e970231f09fa5d10f08e01fabb7507a1b4557418609fe57386efe77 | 7/7 pass |

## U5 calibration arc

The even-harmonic path was calibrated iteratively against the canonical
7-scenario fixture (`all_button_tone_minus6` shown; every run passed 7/7):

| run | run ID | binary (prefix) | all_button h2 (dBc) | all_button THD |
| --- | --- | --- | ---: | ---: |
| u5 | 06e18f0f5b45bd8dc3095604e13e277bed0396388b1372abdd1a5e34a7db610c | 877c70c5c8b0 | -213.68 | 12.412% |
| u5b | ae0a33d262453c252023e5b51cf90522b71628a4e627be2885a41dea1466e2fc | 0cf112cde869 | -23.86 | 14.004% |
| u5c | ab18dddba1cede8ea5e72c83660f666ef9aa25ac4595aa7217567cee35f13427 | cc2542c0b770 | -24.84 | 8.776% |
| u5d | 68cceece305494214a0f9ee637b05d0f30f9825b86c2e9ee2f321dc5b2b89600 | f3223562e308 | -25.97 | 5.607% |
| u5e | 9b1a6e089d56b08ac6d0a218d68851643395a599fbdf8eeb9cfb973faa4ce8ee | 38c39f7517db | -25.96 | 5.561% |
| u5 final | a03347da2e970231f09fa5d10f08e01fabb7507a1b4557418609fe57386efe77 | 17727c8a0bc4 | -48.82 | 2.679% |

## Automated validation

- DSP suite: 10/10 tests passed.
- The even-harmonic test measured nominal h2 at -62.58 dB and hot h2 at
  -50.71 dB, with +11.87 dB growth across the drive change.
- pluginval VST3 strictness 10: SUCCESS, including parameter fuzzing,
  automation, state, editor, sample-rate, and block-size checks.
- pluginval AU strictness 10: SUCCESS.
- auval -v aufx Ee11 EonA: AU VALIDATION SUCCEEDED.

## Level-matched result

The final 10-scenario comparison is in
LEVEL-MATCHED-FINAL-COMPARISON.json.

| metric | result |
| --- | ---: |
| max absolute RMS delta | 0.0174 dB |
| max absolute h2 delta | 3.8356 dB |
| max absolute h3 delta | 6.7772 dB |
| mean absolute THD delta | 0.0429% |

The known residual is hot_all h2, where ii76 is about 3.84 dB above UAD.
Nominal r20 also has a lower ii76 h3 by about 6.78 dB. These are static
measurement differences and are not presented as listening equivalence.

## Final decision

The remaining hot All Buttons h2 residual (+3.84 dB vs UAD in the
level-matched fixture) is accepted as a documented known difference rather
than closed by further coefficient changes. The canonical fixture, DSP
regression, pluginval, and auval gates all pass on the final binary, and the
residual is bounded to the hot All Buttons scenario. Sonic equivalence is
not claimed from these numbers; it remains with the blind-listening gate
below.

## DAW host evidence

### REAPER

REAPER 7.79.0_06dd787u on macOS arm64 loaded VST3: EE-1176 mkii (EonAudio)
from the installed final binary. The FX row was active, reported 2 in+out,
and showed 35-sample latency. The generic host view exposed the final
Revision, Headroom, SidechainTilt, and ColorBox parameters.

### Ableton Live

Ableton Live 12.4.5 (2026-08-19_225ce5e356) loaded EE-1176 mkii in the
qa-stage2-ableton-recall.als set at TrackView.Device[5]. The device activator
was on and its parameters were unfolded. Live exposed Input, Output, Attack,
Release, Ratio, Mix, AllButtonsIn, Oversampling, Revision, Headroom,
SidechainTilt, and ColorBox. The current Live set displayed 44.1 kHz; the
paired deterministic captures remain 48 kHz.

## Remaining gate

The implementation and automated/host checks are complete. The remaining gate
is a level-matched blind A/B listening pass using UAD and ii76 in a DAW,
followed by a listening record. No blind listening result is claimed here.
