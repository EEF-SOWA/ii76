# Live bounce — FCE flag build (2026-10-16)

Phase D pending gate "Live 바운스" executed. Host: Ableton Live 12.4.5,
driven via AbletonMCP remote script (127.0.0.1:9877) + UI (Bounce Track
in Place). Result: **FCE 엔진이 Live에서 실제 오디오를 렌더함을 확인**.

## Method

- Fresh Live launch, default temp set (2 MIDI + 2 audio, 120 BPM, 48 kHz).
- Track "r4_fce_src" (audio): clip `r4_tone_minus18_input.wav`
  (−18 dBFS 1 kHz sine, 3 s, 48 kHz, looping), warp off.
- Device: `query:Plugins#AUv2:EonAudio:EE-1176%20mkii` — the AU subtype
  Ee11/EonA resolves to exactly one file on disk,
  `~/Library/Audio/Plug-Ins/Components/Ee1176.component`
  (SHA256 57f3dff24245…, the EE1176_ENABLE_CIRCUIT_ENGINE flag build per
  FCE-PHASED-2026-10-15).
- Params (Live confirmed display): Input +10.00 dB, Output −10.00 dB,
  Attack 0.50, Release 1.00, Ratio 4:1, Mix 100 %, AllButtonsIn Off,
  Oversampling 4x, Revision Rev E — identical effective settings to the
  deterministic fixture `ee1176-current.json` scenario r4_tone_minus18.
- Render: **Bounce Track in Place** (offline render through the device,
  pre-mixer) → `Bounce r4_fce_src [2026-10-16 195221].wav` (32-bit float
  stereo 48 kHz), copied to `live-bounce-fce-r4-20261016.wav`
  (SHA256 36d12d1ec9c6…).

## Result vs deterministic render

Reference: soundcraft run `ee1176-current-20261015-142436-fb4033c7`
(same binary config, eonqc-host offline render, same input file).

| metric | Live bounce | deterministic | note |
|---|---|---|---|
| rms dB | −31.06 | −30.95 | gain align −0.01 dB |
| THD % | 0.567 | 0.567 | steady window |
| h2 dBc | −54.7 | −54.7 | |
| h3 dBc | −48.7 | −48.7 | |
| corr | 0.9877 | — | lag −35 samples |
| residual | −16.1 dB | — | loop-edge/fade differences |

Steady-state THD/h2/h3 identical; the FCE engine path produces the same
processed output inside a real DAW session as in the offline host.

Processing sanity (live meters): device ON peak 0.565 (L/R asymmetric)
vs bypass 0.684 — clear wet/dry delta, direction consistent with
GR pulling output below dry at these settings.

## Blockers hit (and why AU + Bounce-in-Place)

- **Session/arrangement record returns digital-zero**: Input Device is
  "No Device" — this machine currently has zero CoreAudio input devices
  (no Audient, no Jump Desktop virtual mic, no built-in input). Armed
  Resampling and track-input records verified running (is_recording,
  live meters 0.55–0.57 on source and record tracks) but wrote 4 s of
  zeros ×4 takes + 1 arrangement take. Live's record path appears to need
  a configured input driver even for internal taps. → File-based record
  replaced by **Bounce Track in Place** (offline render, no input needed).
- **VST3 path unusable in Live**: stale `/Library/Audio/Plug-Ins/VST3/
  Ee1176.vst3` (SHA256 0ef196b7…, Aug-26 display name "Ee1176") shares
  the plugin class id with our build; Live dedups and shows only the
  stale entry, so the FCE VST3 cannot be addressed unambiguously
  (root-owned, needs sudo to remove). A second stale JUCE copy
  `EE-1176.vst3` (moduleinfo.json) also present. → Used the AU build,
  which has no identity collision (Ee11/EonA vs JUCE Ev76/Eone).
- First silent-take lesson re-confirmed: `set_clip_loop` must be
  re-verified with `get_clip_info` (a later `set_clip_audio` call
  reverted looping to false once).

## Repro

    python3 tools/live_mcp.py get_session_info '{}'
    # build tracks/clip/device as above, then UI: right-click track
    # header -> "Bounce Track in Place" -> OK
    .venv-python tools/live_bounce_compare.py <live.wav> <ref.wav>

`tools/live_mcp.py` = minimal AbletonMCP socket client;
`tools/live_bounce_compare.py` = WAV compare (stdlib wave + numpy,
handles 16/24/32-bit PCM and IEEE float).

