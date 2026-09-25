# ii76 measurement tools

## `inspect_vst3`

Enumerates the VST3 descriptions, parameter order, normalized values, text
labels, and stable hosted parameter IDs. It is used to author the U0
UAD/ii76 comparison manifests without guessing vendor parameter indices.

Build it with the JUCE checkout already used by `soundcraft`:

```sh
cmake -S tools -B /tmp/ii76-tools-build -G Ninja \
  -DEONQC_JUCE_DIR='/Users/sungha/Desktop/EON LLM wiki/EON Audio Plugin/EEVE1073/ThirdParty/JUCE'
cmake --build /tmp/ii76-tools-build --parallel 4
```

Run:

```sh
/tmp/ii76-tools-build/inspect_vst3 \
  /Library/Audio/Plug-Ins/VST3/uaudio_ua_1176.vst3 48000 512
/tmp/ii76-tools-build/inspect_vst3 \
  "$HOME/Library/Audio/Plug-Ins/VST3/Ee1176.vst3" 48000 512
```
