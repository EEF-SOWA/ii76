# DAW host results

These are exact host loading checks for the final deployed VST3. They are
separate from soundcraft, pluginval, and AU validation.

> Historical record note (2026-09-30): the REAPER section below is the result
> of an actual REAPER run performed on 2026-09-22 and is kept verbatim as
> evidence of that run. Host validation stopped using REAPER after that date
> and now uses Ableton Live only. This section is not an Ableton Live result
> and must not be read as one.

## Final deployed binary

| item | value |
| --- | --- |
| ii76 VST3 | $HOME/Library/Audio/Plug-Ins/VST3/Ee1176.vst3 |
| ii76 VST3 SHA256 | 17727c8a0bc4c1a8e2d882a3930444ceceab59acec3aa06f15b78145a184d912 |
| eonqc-host SHA256 | 232a1a0ca093c9ed13365fe1e9db0de91003d9d6a2774fe32254e338a6eb9f8a |
| deterministic render | 48 kHz, stereo, 512-sample blocks |

The SHA256 was checked from the installed VST3 inner executable after the
final build. Both host checks below use that installed copy.

## REAPER

- Host: REAPER 7.79.0_06dd787u, macOS arm64
- Loaded entry: VST3: EE-1176 mkii (EonAudio)
- FX state: active, 2 in+out
- Reported latency: 35 samples
- Sample rate / block size: not separately recorded in this host check;
  the deterministic render fixtures use 48 kHz, 512-sample blocks
- Exposed generic host controls include the final core and extension set,
  including Revision, Headroom, SidechainTilt, and ColorBox.

This confirms discovery, instantiation, active processing state, bus layout,
parameter publication, and final-binary loading in REAPER. The project was
left unsaved so unrelated user files were not changed.

## Ableton Live

- Host: Ableton Live 12.4.5 (2026-08-19_225ce5e356)
- Set: qa-stage2-ableton-recall.als
- Current set sample rate: 44.1 kHz
- Block size: not exposed by this check
- Latency: the plugin reports 35 samples; Live's device latency display was
  not captured in this check
- Loaded device: EE-1176 mkii at TrackView.Device[5]
- Device Activator: on
- Device parameters unfolded: yes
- Exposed parameters: Input, Output, Attack, Release, Ratio, Mix,
  AllButtonsIn, Oversampling, Revision, Headroom, SidechainTilt, ColorBox

This confirms the final installed VST3 is discoverable, insertable, active,
and publishing the expected 12 parameters in Live. The Live set uses 44.1 kHz;
the paired deterministic soundcraft captures use 48 kHz, stereo, and 512
samples per block.

## Boundary

These host checks prove loading and active device state. They do not prove
UAD/ii76 sonic equivalence. Level-matched blind listening remains open.

## 2026-10-09 — Live rescan evidence (device insertion not yet verified)

Host: Ableton Live 12.4.5, launched 12:22 today, plugin scan 12:22:33-12:22:48.

- Live's plugin DB (Live-plugins-1.db, plugin_modules table) records
  ~/Library/Audio/Plug-Ins/VST3/Ee1176.vst3 with fingerprint mtime
  0x6ac85b56 = 2026-10-09 12:11:18 KST — the current 4x-capable binary
  (SHA256 6fe9f75e…74dd8), scanstate=1, enabled=1. This proves the new
  binary was discovered and rescanned successfully by Live at startup.
- Not yet proven: device insertion + parameter publication of this binary.
  The Mac was locked during the check, so no UI-level device check was done.
- WARNING — stale duplicate: /Library/Audio/Plug-Ins/VST3/Ee1176.vst3
  (system-wide, mtime 2026-08-26, SHA256 0ef196b7…03b99) is an old
  pre-Phase-7 build listed in Live under the same vendor/name. Inserting
  "Ee1176" from the Live browser may pick the stale copy. Left in place;
  removal pending user decision.
