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
\n## 2026-10-10 — device-insertion attempt + AbletonMCP discovery\n\n- Attempted headless insertion: generated a minimal test set\n  /tmp/ee1176-device-check.als (template + Vst3PluginDevice, cid\n  F2AEE70D-00DE-4F4E-456F-6E4145653131 -> Live uid fields\n  [-223418611, 14569294, 1164930625, 1164259633]) and opened it in the\n  running Live instance.\n- First build was rejected by Live: corrupt, NextPointeeId too low\n  (ids must stay below the document's NextPointeeId 22182). Fixed ids to\n  500/501; second open produced no new log lines because the main thread\n  is now inside runModalForWindow — a corrupt-document alert is pending\n  on the locked screen and blocks further document opens.\n- DISCOVERED: AbletonMCP remote script is installed and serving on\n  127.0.0.1:9877 (Control Surface "AbletonMCP" initialized at 01:31:46).\n  It accepts TCP connections but returns nothing while the main thread is\n  modal. Once the alert is dismissed, device insertion and parameter\n  enumeration can be done over this socket — no crafted .als needed.\n- Pending manual step: unlock the Mac, dismiss the alert(s) in Live, then\n  either drive AbletonMCP (load_device/get_track_info) or retry the .als.\n  Stale /Library/Audio/Plug-Ins/VST3/Ee1176.vst3 copy still present\n  (needs sudo to remove).\n\n## 2026-10-10 — Ableton Live device insertion verified via AbletonMCP\n\nHost: Ableton Live 12.4.5 (fresh launch 01:39, crash-recovery state moved\naside to Preferences/Ableton/Live 12.4.5/crash-holding-20261010/).\nMethod: AbletonMCP remote script on 127.0.0.1:9877 — no UI needed.\n\n- search_browser("1176", plugins): our plugin listed as\n  query:Plugins#VST3:EonAudio:EE-1176%20mkii\n- load_browser_item(track_index=0) -> loaded: true, device\n  "EE-1176 mkii" (class PluginDevice) on track 1-MIDI.\n- Log confirms binary identity: "VST3: plugin processor successfully\n  loaded: EonAudio 'EE-1176 mkii' v1.0.0 (cid: F2AEE70D-00DE-4F4E-456F-\n  6E4145653131)" at 01:44:10 — matches the installed bundle\n  ~/Library/Audio/Plug-Ins/VST3/Ee1176.vst3 (SHA256 6fe9f75e…74dd8).\n- get_device_parameters: 14 controls — Device On + Input, Output,\n  Attack, Release, Ratio(4:1), Mix(100%), AllButtonsIn(off),\n  Oversampling(default 2x — proves the Phase 7+ 4x-capable binary),\n  Revision(Rev E), Headroom, SidechainTilt, ColorBox, Meter.\n  The stale Aug-26 build cannot publish Oversampling/Revision/Headroom/\n  SidechainTilt/ColorBox, so this is evidence the CURRENT binary loaded.\n- The stale system copy still appears separately in the browser as\n  "VST3: EonAudio: Ee1176" (old display name) — it was not the one\n  loaded here. Removal still pending (needs sudo).\n- Left state: Live running, default set unsaved, device left inserted.\n
## 2026-10-10 — Live load re-verified for calibrated binary (SHA256 4e435591…c4622c)

Host: Ableton Live 12.4.5, AbletonMCP socket 127.0.0.1:9877.

- load_browser_item(track_index=2, uri query:Plugins#VST3:EonAudio:EE-1176%20mkii)
  -> loaded: true, device "EE-1176 mkii" on track 3-Audio. Fresh instantiate
  from the on-disk bundle, so this covers the post-calibration binary
  (VST3 SHA256 4e4355915077…c4622c; the track-1 device remains the earlier
  in-memory instance, unsaved set).
- Same-day gates for this binary: dsp-tests 12/12, pluginval strictness 10
  SUCCESS, auval SUCCEEDED (component SHA256 e33b0adc…f42f3 differs from VST3
  because it is a separate Mach-O).

## 2026-11-18 — signed build, 13-parameter check (current)

- Host: Ableton Live 12.4.6, launched fresh at 03:00 (Asia/Seoul)
- Method: AbletonMCP remote script on 127.0.0.1:9877
- Binary: `~/Library/Audio/Plug-Ins/VST3/Ee1176.vst3`
- SHA256: `6b16fe443ec8597e49f609b4d8f2514b3ee210446f577a3b4340a92c24c05ed7`
- VST3 cid: `{F2AEE70D-00DE-4F4E-4545-464C45653131}`, vendor EEF LABs
- Load: created track `5-MIDI`, loaded
  `query:Plugins#VST3:EEF%20LABs:EE-1176%20mkii` -> loaded true
- Log: "VST3: plugin processor successfully loaded: EEF LABs
  'EE-1176 mkii' v1.0.0"
- Controls: 14 = Device On + 13 parameters. Input, Output, Attack, Release,
  Ratio(4:1), Mix(100%), AllButtonsIn(off), Oversampling(2x), Revision(Rev E),
  Headroom(0.500), SidechainTilt(0.000), ColorBox(off), Meter(GR)
- Signing: the first scan rejected the Ninja-built bundle with "Failed to load
  plugin: code has no resources but signature indicates they must be present".
  Ad-hoc deep signing fixed it. `scripts/sign-adhoc.sh` now runs before every
  gate.
- Class-ID note: this cid differs from the 2026-10-10 record
  (`...456F-6E4145653131`) because the manufacturer ID changed from EonA to
  EEFL in `fcf9e8d`. Live sets saved with the older binary do not resolve to
  this one.
- Not covered: automation, session recall, offline render, listening. The set
  was left unsaved and the device exists only in the running session.

## 2026-11-18 — DSP refactor build re-check

- Host: Ableton Live 12.4.6, AbletonMCP on 127.0.0.1:9877
- Binary: `~/Library/Audio/Plug-Ins/VST3/Ee1176.vst3`,
  SHA256 `e47e5de03d624655ce9b154fa9c34660026aa0ad090abc3994dcd7f9e279c8b6`
- Load: created a temporary MIDI track and loaded
  `query:Plugins#VST3:EEF%20LABs:EE-1176%20mkii` -> loaded true
- Controls: 14 = Device On + 13 parameters, Oversampling 2x
- The device was removed and the temporary track deleted. The set was left
  unsaved and Live was closed.
- Gates for this binary: dsp-tests 13/13, pluginval strictness 10, auval
  (`quality/gates/2026-11-18-refactor/gates.json`)
