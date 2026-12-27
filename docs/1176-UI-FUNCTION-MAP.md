# EE-1176 UI and function map

This describes the redesigned panel (branch `ui-redesign`, 960x372). The panel
keeps the 1176 control set and reading order but is the project's own design:
no third-party logo, product name or artwork is reproduced. Every visible
control is connected to a stored plug-in parameter.

## How the panel is built

- `plugin/Ee1176/ui/design_tokens.json` is the single source for colours, type
  sizes, knob sizes, layout and meter geometry.
- `tools/render_design_preview.py bake-plugin` renders the faceplate from the
  tokens into `plugin/Ee1176/resources/img/` (1x and @2x) and writes
  `plugin/Ee1176/ui/GeneratedLayout.h`, the rectangles the C++ uses. Do not edit
  either by hand: change the tokens and bake again.
- The plug-in draws four baked images and a little code on top:

| Image | Holds |
| --- | --- |
| `ee-panel` | Whole faceplate at rest: panel, knob bodies without pointers, keys, meter bezel, dial and scale, every printed legend |
| `ee-keys-on` | The same plate with every key lit; a lit key is copied from here |
| `ee-keys-hover` | The same plate with every key hovered |
| `ee-meter-top` | Movement cover, bezel shadow and glass, drawn over the needle |

- Drawn in code: knob pointers, the value bubble, meter needle, meter text, peak
  marker, clip dot, drop-down text and the revision badge.

## Layout

| Zone | Controls |
| --- | --- |
| Toolbar (top) | Presets, `REVISION` E / A, `OVERSAMPLING` 1x / 2x / 4x, window scale |
| Main panel | `INPUT` and `OUTPUT` (large pair in the well), `ATTACK`, `RELEASE`, `RATIO` 20 / 12 / 8 / 4 with `ALL`, meter, `METER` GR / +8 / +4 / OFF, revision badge |
| Strip (bottom) | `MIX`, `HEADROOM`, `SC TILT`, `COLOR BOX` OFF / ON |

The strip holds the extensions that change the sound; the toolbar holds global
switches and menus.

## Main signal path

| UI control | Parameter | DSP mapping | Notes |
| --- | --- | --- | --- |
| Input | `Input` | Input gain and input-amplifier color drive | Drives compression because the internal threshold is fixed |
| Output | `Output` | Output trim and output-amplifier color drive | Makeup gain, wet path only |
| Attack | `Attack` | 800 us to 20 us | Position 1 is slow, position 7 is fast |
| Release | `Release` | 2.171 s to 124 ms tau (exp-square law) plus program-dependent scaling | Position 1 is slow, position 7 is fast |
| Ratio | `Ratio` | 4:1, 8:1, 12:1, 20:1 | Printed 20 / 12 / 8 / 4 top to bottom. The enum order `4:1, 8:1, 12:1, 20:1` is unchanged; the column is mapped in reverse |
| ALL | `AllButtonsIn` | 16:1 approximation, threshold shift, wider release transition, extra odd/even color | The `ALL` key or a Shift-click on the ratio column. All four ratio keys light |
| Meter | `Meter` | UI meter selector | GR, +8, +4, Off |

## Revision and extensions

| UI control | Parameter | Mapping |
| --- | --- | --- |
| Revision E / A | `Revision` | Changes the calibrated color profile. One panel skin; only the badge under the meter keys changes (amber dot for Rev E, blue for Rev A) |
| Mix | `Mix` | Latency-aligned dry/wet parallel compression |
| Headroom | `Headroom` | Maps 0..1 to -12..+12 dB detector reference offset |
| SC Tilt | `SidechainTilt` | Adds fast-content emphasis to the detector; zero preserves the original detector path |
| Color Box | `ColorBox` | Disables gain reduction while retaining amplifier/FET coloration |
| Oversampling | `Oversampling` | 1x, 2x or 4x nonlinear path; reports 0 / 35 / 48 samples of latency |
| Presets | iPlug preset system | Restores all 13 parameters, including meter mode |
| Window scale | none | 75 / 100 / 125 / 150 %. Not a parameter and not in the session |

## Interaction

- Knobs: drag vertically, scroll, or press the arrow keys while the pointer is
  over the knob. Shift is fine control. Double-click returns to the default.
- Keys: click, scroll, or use the arrow keys while the pointer is over the
  group. A click lands on the nearest key, so gaps belong to a key and every
  click target is at least 32 px.
- Values are shown only while a knob is hovered or dragged, in a bubble that
  stays for 0.8 s and then fades.
- There is no Tab traversal and no focus ring; keys go to the control under the
  pointer.
- The window scale is remembered per user, not per project, in
  `~/Library/Application Support/EON Audio/Ee1176/ui-scale.txt`.

## Meter behavior

- One scale, `20 10 7 5 3 0 1 2 3`, with the red zone above 0. GR mode rests at
  0 and swings left with gain reduction. +4 uses -18 dBFS and +8 uses -14 dBFS
  as 0 VU.
- The needle is a standard VU movement: a second-order spring (zeta 0.80,
  omega 13.13 rad/s) that reaches 99 % in 300 ms with about 1.5 % overshoot,
  rising and falling alike. It is stepped by real elapsed time
  (`ui/NeedleSpring.h`), so it moves the same at any frame rate and keeps
  settling after audio stops. `dsp-tests/ui_needle_spring_test.cpp` checks this.
- The peak marker holds for 1.5 s and then falls with a 1 s time constant. A
  red dot in the top-right corner lights while the level modes read above 0 VU.
- Off parks the needle at the left stop and dims the dial.
- The level modes receive post-effect block RMS through the existing lock-free
  UI sender. No allocation or lock is added to the audio callback.

## Known deviations

- Input and Output print the hardware attenuation scale `48 36 30 24 18 12 6 0`,
  which is not evenly spaced, while the pointer follows `attenuation = 20 - gain`
  linearly and stops at 0. The pointer therefore does not line up with the
  printed numbers in between, and it stays on 0 for the top third of the knob
  travel. The value bubble is the accurate reading. This mapping is carried
  over unchanged from v0.1.0.
- At 150 % on a Retina display the 2x images are enlarged.

## Compatibility

Parameter IDs, order and ranges, `PLUG_UNIQUE_ID`, `PLUG_MFR_ID`, the bundle
identifiers and the state format are the same as v0.1.0. Only the host-visible
manufacturer name changed, to `EON Audio`.
