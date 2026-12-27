# ii76 (`EE-1176 mkii`)

[한국어](README.md) | **English**

`EE-1176 mkii` is a FET limiting amplifier plug-in for macOS built with C++20
and iPlug2 by EON Audio. It models classic 1176-style FET gain reduction,
program-dependent two-stage release, All-Buttons-In ("British") circuit
reconfiguration, and oversampled odd/even harmonic saturation alongside modern
parallel mix and sidechain controls.

![EE-1176 mkii panel](docs/ii76-ui.png)

## Download

**[Download the latest release](https://github.com/EEF-SOWA/ii76/releases/latest)**

| Platform | File | Formats |
| --- | --- | --- |
| macOS (Apple silicon, macOS 13 or later) | `EE-1176-mkii-macOS.zip` | VST3, AU, Standalone |

See `INSTALL.txt` in the ZIP for install steps. The macOS build is ad-hoc signed and not notarized, so macOS may block it the first time. This plug-in is macOS only. There is no Windows build.

## Formats and requirements

- macOS (Apple Silicon native by default; Universal 2 `x86_64` + `arm64` via CMake flag)
- VST3 (`Ee1176.vst3`), Audio Unit (`Ee1176.component`), and Standalone (`Ee1176.app`)
- Mono (`1-1`) and Stereo (`2-2`) channel layouts
- C++20 toolchain, CMake 3.14+, Ninja, and [iPlug2](https://github.com/iPlug2/iPlug2)

## DSP architecture

The audio core lives in [plugin/Ee1176/FET1176Processor.hpp](plugin/Ee1176/FET1176Processor.hpp)
and is strictly real-time safe (no audio-thread allocations, locks, or blocking calls,
with denormal flushing via `eon::ScopedDenormalsOff` and atomic parameter smoothing):

- **Envelope & gain computer**: 1st-order detector with 800 µs to 20 µs attack
  and a two-stage program-dependent release (2.171 s to 124 ms exponential-square
  taper) that tracks short bursts faster than sustained holds.
- **Ratio & All-Buttons-In**: 4:1, 8:1, 12:1, and 20:1 ratios with ratio-dependent
  threshold offsets, plus an independent All-Buttons-In state that shifts bias,
  effective ratio, and harmonic balance.
- **Oversampled FET saturation**: GR-coupled odd/even harmonic shaping powered by
  vendored `eon_dsp` half-band FIR oversampling (`1x`, `2x`, `4x`). At `4x`, a
  2nd-order Thiran allpass aligns the fractional half-band delay to an integer
  48 samples.
- **Latency & parallel mix**: Delay-compensated dry path (`0`, `35`, or `48`
  samples for `1x` / `2x` / `4x`) reported via host PDC so `Mix = 0%` is a
  bit-exact dry bypass and `Mix = 50%` blends without comb filtering.
- **Optional circuit-engine build flag**: `-DEE1176_ENABLE_CIRCUIT_ENGINE=ON`
  switches the DSP core to [plugin/Ee1176/FetCircuitEngine.hpp](plugin/Ee1176/FetCircuitEngine.hpp)
  at compile time while keeping the parameter layout and UI unchanged (`HEADROOM`
  and `SC TILT` are inactive on this path).

## Controls

### Main panel

| Control | Range / Options | Function |
| --- | --- | --- |
| `INPUT` | `-20.0` to `+40.0 dB` | Input drive into the detector and FET stage (clockwise = more compression) |
| `OUTPUT` | `-40.0` to `+20.0 dB` | Post-compression makeup gain (wet path only) |
| `ATTACK` | `800 µs` to `20 µs` | Attack time constant (clockwise = faster) |
| `RELEASE` | `2.17 s` to `124 ms` | Two-stage program-dependent release (clockwise = faster) |
| `RATIO` | `20` / `12` / `8` / `4` | Compression ratio selector |
| `ALL` | Toggle (`ALL` key or `Shift`+click on `RATIO`) | All-Buttons-In ("British") mode |
| `METER` | `GR` / `+8` / `+4` / `OFF` | Analog VU/GR meter with peak-hold indicator and clip LED |
| `REVISION` | `REV E` / `REV A` | Blackface (`Rev E`) or Bluestripe (`Rev A`, higher color) profile |

### Toolbar and extension strip

| Control | Range / Options | Function |
| --- | --- | --- |
| `MIX` | `0%` to `100%` | Linear wet/dry parallel blend (`0%` = bit-exact latency-aligned bypass) |
| `HEADROOM` | `-12.0` to `+12.0 dB` | Detector headroom offset |
| `SC TILT` | `0%` to `100%` | High-frequency sidechain tilt for faster transient sensitivity |
| `COLOR BOX` | `OFF` / `ON` | Color-only saturation path with gain reduction bypassed |
| `OVERSAMPLING` | `1x` / `2x` / `4x` | Saturation anti-aliasing (`0` / `35` / `48` samples latency) |
| `PRESETS` | 8 factory presets | `Init`, `Vocal Smooth`, `Vocal British Mode`, `Drum Bus Punch`, `Bass Tighten`, `Master Bus Glue`, `Parallel NY Drums`, `Fast Limiter` |
| Window scale | `75%` / `100%` / `125%` / `150%` | Window size, remembered per user rather than per project |

Values are shown only while a knob is hovered or dragged. The control under the pointer also responds to the scroll wheel and the arrow keys (`Shift` = fine).

## Build and test

### 1. Install iPlug2 and VST3 SDK

`iPlug2/` is not committed directly; bootstrap it once from the repository root:

```sh
./scripts/setup-iplug2.sh
```

### 2. Build VST3, AU, and Standalone

```sh
cmake -S plugin/Ee1176 -B plugin/Ee1176/build-cmake -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build plugin/Ee1176/build-cmake --target Ee1176-app Ee1176-vst3 Ee1176-au --config Release -j4
./scripts/sign-adhoc.sh
```

For a Universal 2 release build, add `-DCMAKE_OSX_ARCHITECTURES="x86_64;arm64"` to
the configure step. Note that Ninja builds leave a linker-only signature that
some macOS DAWs reject; running `./scripts/sign-adhoc.sh` applies a full ad-hoc
bundle signature.

### 3. Run offline DSP and UI tests

```sh
# 15 standalone C++20 regression suites: DSP and UI logic (no iPlug2 required)
./dsp-tests/run-all.sh

# Optional standalone Rust/egui UI prototype tests & lint
cd plugin/ee1176-ui
cargo test
cargo clippy --all-targets --features preview -- -D warnings
```

### 4. Format validation (macOS)

```sh
pluginval --strictness-level 10 --validate-in-process plugin/Ee1176/build-cmake/out/Ee1176.vst3
auval -v aufx Ee11 EEFL
```

## Validation

Verified on the current build (`Ee1176.vst3` and `Ee1176.component`, ad-hoc signed):

- **Offline DSP test suite** (`./dsp-tests/run-all.sh`): 13/13 suites pass (timing, THD, wet/dry mix & PDC group delay, parameter-jump click regression, aliasing `1x`/`2x`/`4x`, amp color, revisions, two-stage program release, Color Box, even harmonics, quality-boundary switching, 50 Hz All-Buttons spectrum, and `FetCircuitEngine`).
- **VST3 validation**: `pluginval --strictness-level 10 --validate-in-process` passes.
- **Audio Unit validation**: `auval -v aufx Ee11 EEFL` passes (`AU VALIDATION SUCCEEDED`).
- **Standalone Rust UI prototype** (`plugin/ee1176-ui`): 24/24 tests pass and `cargo clippy --all-targets --features preview -- -D warnings` passes with 0 warnings.

Automated format checks do not replace live DAW host loading, automation recall,
or blind A/B listening evaluation.

## License and third-party notices

`ii76` (`EE-1176 mkii`) is licensed under the MIT License; see
[LICENSE](LICENSE). See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for
attributions and licenses of bundled or linked components (`fetcomp-dsp`,
`eon_dsp`, Roboto / Roboto Condensed fonts, iPlug2, and Steinberg VST3 SDK).

## Known limitations

- Builds are ad-hoc signed and not notarized with an Apple Developer ID.
- The `Rev A` color profile is provisional pending revision-specific hardware/reference captures.
- Only macOS builds (VST3, AU, Standalone) are currently verified; Windows, Linux, and AAX are untested.
- Live DAW host testing (REAPER) and level-matched blind A/B listening remain separate manual gates.
