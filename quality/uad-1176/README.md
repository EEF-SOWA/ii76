# U0 UAD/ii76 comparison fixtures

These manifests are the first deterministic comparison set for the UAD 1176
sound-quality upgrade. They intentionally keep UAD and ii76 parameter maps
separate because the two plug-ins expose different normalized ranges and
parameter layouts. The current suite uses matched normalized knob positions;
the external RMS match in the reports shows why this is a diagnostic fixture,
not a claim that equal normalized positions mean equal gain reduction.

The manifests are machine-bound to the installed reference and current
deployed ii76 VST3. They are measurement inputs, not final regression
expectations; the current expectation only rejects non-finite output. See
`U0-BASELINE.md` for the pre-U1 capture and `U1-RESULTS.md` for the current
post-U1 capture, `U3-RESULTS.md` for the program-dependent release gate, and
`U4-RESULTS.md` for the optional modern extensions.

Run the pair with:

```sh
soundcraft run quality/uad-1176/uad-reference.json \
  --artifacts /tmp/ii76-u0-uad-artifacts \
  --out /tmp/ii76-u0-uad-report.json

soundcraft run quality/uad-1176/ee1176-current.json \
  --artifacts /tmp/ii76-u0-ee1176-artifacts \
  --out /tmp/ii76-u0-ee1176-report.json
```

The exact VST3 parameter maps were obtained with
`tools/inspect_vst3.cpp` at 48 kHz and 512 samples. The UAD bundle currently
exposes 2088 parameters because it includes MIDI CC entries; only indices
0–7 are used here and their stable IDs are declared in the manifest.
