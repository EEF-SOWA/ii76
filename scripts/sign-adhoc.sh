#!/usr/bin/env bash
# Ad-hoc sign the built and deployed macOS bundles. Ninja builds leave a
# linker-only signature, and Live's plug-in scanner rejects that copy.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT_DIR="${ROOT_DIR}/plugin/Ee1176/build-cmake/out"
BUILT=(
  "${OUT_DIR}/Ee1176.vst3"
  "${OUT_DIR}/Ee1176.component"
  "${OUT_DIR}/Ee1176.app"
)
DEPLOYED=(
  "${HOME}/Library/Audio/Plug-Ins/VST3/Ee1176.vst3"
  "${HOME}/Library/Audio/Plug-Ins/Components/Ee1176.component"
  "${HOME}/Applications/Ee1176.app"
)

for bundle in "${BUILT[@]}" "${DEPLOYED[@]}"; do
  if [ -d "${bundle}" ]; then
    codesign --force --deep --sign - "${bundle}"
  fi
done

codesign -v "${OUT_DIR}/Ee1176.vst3"
