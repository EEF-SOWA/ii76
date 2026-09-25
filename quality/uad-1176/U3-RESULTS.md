# U3 result: program-dependent release and All Button transition

U3 replaces the single release time path with a deterministic fast/slow
transition. Short compression bursts recover faster; sustained compression
uses the selected release time. All-Buttons-In widens the transition range to
model its stronger bias change.

## DSP evidence

At 48 kHz with a selected 300 ms release:

| condition | measured release |
|---|---:|
| normal, 10 ms burst | 195.04 ms |
| normal, 300 ms burst | 300.02 ms |
| All Button, 10 ms burst | 165.02 ms |
| All Button, 300 ms burst | 359.96 ms |

`dsp-tests/fet1176_program_release_test.cpp` checks finite output, the
normal fast/slow transition, the All Button fast/slow transition, and the
wider All Button slow branch. The full `dsp-tests/run-all.sh` suite passed.

## UAD fixture evidence

The static UAD comparison fixture was rerun after U3 at 48 kHz, stereo, 512
samples per block. It is a static tone set, so it checks deterministic
rendering and transfer behavior; it does not replace a burst timing comparison.

| item | value |
|---|---|
| UAD VST3 SHA256 | `3554ae3ebe602a83afcc7e66d8a1691f5b1e611fb221edaa35af22b208730f03` |
| ii76 VST3 SHA256 | `46766efd01739ed1282e6ae55101b2d76c44bd0f98d47e6612542ed9336fc2ce` |
| host SHA256 | `232a1a0ca093c9ed13365fe1e9db0de91003d9d6a2774fe32254e338a6eb9f8a` |
| UAD run ID | `ef37592ccf9f28ee76ffb4b560bb1b93e0a295c19481af06d372edbe7994999c` |
| ii76 run ID | `a8e76533458686980e6254cff05217a0e2c74ddf2a8bd882f41bd95701abdcbe` |
| scenario result | 7/7 pass; non-finite count 0 |

The comparison remains diagnostic. Level matching and revision-specific UAD
calibration are still open.
