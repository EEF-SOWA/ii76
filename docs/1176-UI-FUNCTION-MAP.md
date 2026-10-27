# EE-1176 hardware-style UI and function map

Reference: the supplied photograph of three stacked 1176-family units. The
**1176LN (middle, blackface)** is the panel reference for this plug-in; the
1176AE (top) is used only to confirm that the ratio order and meter legend are
shared across revisions, and the silver 1176 (bottom) is ignored for styling.

The UI follows the control hierarchy, reading order, and mechanism forms of the
hardware: stepped slot rockers for ratio and meter mode, an internally lit
meter, and the printed knob scales. Third-party logos, product names, and bitmap
artwork are not copied; the identity badge is the project's own mark. Every
visible control is connected to a stored plug-in parameter.

Component geometry is measured rather than eyeballed. The reference photograph
was overlaid with a 20-column panel grid and then a 10 px grid on each part;
the resulting coordinates are the layout constants in the code. The measurement
record and the grid overlays live in `quality/ui-hardware-2026-09-30/`.

## Panel reading order (left to right, as on the hardware)

1. `INPUT` - a deep black moulded skirt with a small chrome cap pressed into its
   lower LEFT, not a concentric cap. The cap measures 0.37 of the skirt diameter
   and is offset left and down; a knurled collar rings the cap opening. The value
   is read from a black bar standing proud of the cap rim. Printed scale
   `48 36 30 24 18 12 6 0` on the skirt's outer circle, plus the hardware
   infinity mark in the open sector at the bottom
2. `OUTPUT` - same assembly, same printed scale
3. `ATTACK` (small, upper) and `RELEASE` (small, lower), positions 1-7 printed as
   filled DOTS on an arc with the numerals set outside them, with `SLO` printed
   under Attack
4. `RATIO` - a narrow milled slot holding four rockers, printed `20 12 8 4` to
   the left of the slot. The rockers fill the slot from the left and stop short
   of the right wall, which is what produces the stepped silhouette
5. Meter bay - internally lit meter with the `GR / +8 / +4 / OFF` slot switch
   selector on its right and the identity badge on the blue stripe

The modern extension row (Mix, Headroom, SC Tilt, Color, Quality, Presets) sits
below the faceplate, separated by a divider, because none of these controls
exist on the hardware.

## Main signal path

| UI control | Parameter | DSP mapping | Reference behavior |
| --- | --- | --- | --- |
| Input | `Input` | Input gain and input-amplifier color drive | Large left knob; drives compression because the internal threshold is fixed |
| Output | `Output` | Output trim and output-amplifier color drive | Large output/makeup knob |
| Attack | `Attack` | 800 us to 20 us | Position 1 is slow, position 7 is fast |
| Release | `Release` | 2.171 s to 124 ms tau (exp-square law) plus program-dependent scaling | Position 1 is slow, position 7 is fast |
| Ratio | `Ratio` | 4:1, 8:1, 12:1, 20:1 | Hardware prints 20/12/8/4 from top to bottom as four separate rocker buttons, each with its own lamp. Parameter IDs and the `4:1, 8:1, 12:1, 20:1` enum order are unchanged, and the control maps row to parameter without touching either |
| All Buttons | `AllButtonsIn` | 16:1 approximation, threshold shift, wider release transition, extra odd/even color | Shift-click the ratio column; all four lamps illuminate, approximating pressing every button at once on the hardware |
| Meter | `Meter` | UI meter selector | GR, +8, +4, Off in the hardware order, drawn as a four-position column to the right of the meter bay |

## Revision and modern extensions

| UI control | Parameter | Mapping |
| --- | --- | --- |
| Rev E / Rev A | `Revision` | Changes the calibrated color profile and panel identity. Rev E (blackface, the reference photo) is the default; Rev A remains provisional until a revision-specific reference capture exists |
| Mix | `Mix` | Latency-aligned dry/wet parallel compression |
| Headroom | `Headroom` | Maps 0..1 to -12..+12 dB detector reference offset |
| SC Tilt | `SidechainTilt` | Adds fast-content emphasis to the detector; zero preserves the original detector path |
| Color | `ColorBox` | Disables gain reduction while retaining amplifier/FET coloration |
| Quality | `Oversampling` | Base-rate or 2x FIR nonlinear path; 2x reports 35 samples of latency |
| Presets | iPlug preset system | Restores all 13 parameters, including meter mode |

## Meter behavior

- The meter face is drawn as internally lit (warm amber centre, cooler edges),
  matching the reference hardware rather than a flat cream face.
- The dial carries BOTH legends on the same arc, which is the structural fact
  that separates a real 1176 meter from a generic compressor meter. The VU level
  legend `-20 -10 -7 -5 -3 0 +1 +2 +3` is printed OUTSIDE the tick arc, and the
  gain-reduction legend `0 20 40 60 80 100` is printed on an inner radius
  between the ticks and the UA diamond. A thick red overload bar lies along the
  arc above 0 VU, and `VU` is printed at both ends of the level scale.
- GR displays 20 dB at the left and 0 dB at the right, matching the physical
  gain-reduction reading direction. +4 uses -18 dBFS and +8 uses -14 dBFS as the
  nominal digital 0 VU reference.
- The needle sweeps about +/-32 degrees around vertical. The earlier +/-48 made
  the arc approach horizontal and read as a speedometer rather than a VU
  movement.
- The needle is ballistically filtered: a one-pole approach with a 300 ms rise
  and a 1.0 s fall, matching a real VU movement's mass on a spring. Rising fast
  and falling slowly is what the eye reads as an analogue meter. iPlug2's
  `IControl` has no `OnTimer` hook, so the filtering is applied to the measured
  value rather than to the frame, which keeps it independent of host jitter.
- The glass is drawn as a shallow dome: a broad upper sheen, a tight catch-light
  along the top-left lip, a faint bounce along the bottom and right, and one
  small off-centre specular dot. A single flat overlay cannot produce any of
  these, and without them the window reads as a printed panel rather than glass.
- Off suppresses the needle while retaining the face and selector state. On the
  hardware this position also unlights the meter bulb; the plug-in keeps the
  internally lit face so the control stays readable, which is a documented
  deviation rather than a hardware match.
- The level modes receive post-effect block RMS through the existing lock-free
  UI sender. No allocation or lock is added to the audio callback.

## Documented deviations from the hardware

- The knob assemblies are drawn procedurally. Input/Output reproduce the chrome
  cap, the moulded skirt, the cap's knurled collar, and the cap-rim pointer;
  Attack/Release reproduce the smaller silver dome with a dot indicator and the
  hardware's dot scale. Neither is a bitmap of the original part, so highlights
  and knurling are approximations of the measured geometry.
- The ratio and meter-mode selectors are drawn as milled slots with stepped
  rockers rather than photographed 3D parts.
- The identity badge is the project's own mark; no UAD or UREI logo, name, or
  certification badge is reproduced.
- `Quality`, `Mix`, `Headroom`, `SC Tilt`, and `Color` are modern extensions
  with no hardware counterpart and are kept off the faceplate proper.

## Compatibility

The original twelve parameter IDs are unchanged. `Meter` is appended as the
thirteenth parameter, so older sessions keep their existing mappings and load
the new meter selector at its default GR position.
