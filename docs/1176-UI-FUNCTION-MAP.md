# EE-1176 hardware-style UI and function map

Reference: the supplied three-model 1176 compressor panel photograph.

The UI follows the control hierarchy and hardware reading order of an 1176,
without copying third-party logos, product names, or bitmap artwork. Every
visible control is connected to a stored plug-in parameter.

## Main signal path

| UI control | Parameter | DSP mapping | Reference behavior |
| --- | --- | --- | --- |
| Input | `Input` | Input gain and input-amplifier color drive | Large left knob; drives compression because the internal threshold is fixed |
| Output | `Output` | Output trim and output-amplifier color drive | Large output/makeup knob |
| Attack | `Attack` | 800 us to 20 us | Position 1 is slow, position 7 is fast |
| Release | `Release` | 1.1 s to 50 ms plus program-dependent scaling | Position 1 is slow, position 7 is fast |
| Ratio | `Ratio` | 4:1, 8:1, 12:1, 20:1 | Physical order is 20/12/8/4 from top to bottom; parameter IDs remain in their original order |
| All Buttons | `AllButtonsIn` | 16:1 approximation, threshold shift, wider release transition, extra odd/even color | Shift-click any ratio button; all four lamps illuminate |
| Meter | `Meter` | UI meter selector | GR, +8, +4, Off in the hardware order |

## Revision and modern extensions

| UI control | Parameter | Mapping |
| --- | --- | --- |
| Rev E / Rev A | `Revision` | Changes the calibrated color profile and panel identity; Rev A remains provisional until a revision-specific reference capture exists |
| Mix | `Mix` | Latency-aligned dry/wet parallel compression |
| Headroom | `Headroom` | Maps 0..1 to -12..+12 dB detector reference offset |
| SC Tilt | `SidechainTilt` | Adds fast-content emphasis to the detector; zero preserves the original detector path |
| Color | `ColorBox` | Disables gain reduction while retaining amplifier/FET coloration |
| Quality | `Oversampling` | Base-rate or 2x FIR nonlinear path; 2x reports 35 samples of latency |
| Presets | iPlug preset system | Restores all 13 parameters, including meter mode |

## Meter behavior

- GR displays 20 dB at the left and 0 dB at the right, matching the physical
  gain-reduction reading direction.
- +4 uses -18 dBFS as the nominal digital 0 VU reference.
- +8 uses -14 dBFS as the nominal digital 0 VU reference.
- Off suppresses the needle while retaining the face and selector state.
- The level modes receive post-effect block RMS through the existing lock-free
  UI sender. No allocation or lock is added to the audio callback.

## Compatibility

The original twelve parameter IDs are unchanged. `Meter` is appended as the
thirteenth parameter, so older sessions keep their existing mappings and load
the new meter selector at its default GR position.
