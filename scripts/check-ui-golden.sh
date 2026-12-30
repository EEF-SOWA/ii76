#!/usr/bin/env bash
# Capture the installed VST3/AU editors and compare them with the checked-in UI golden.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
GOLDEN="${ROOT}/docs/evidence/2026-12-31-ee1176-ui/golden"
OUT="$(mktemp -d "${TMPDIR:-/tmp}/ee1176-ui-golden.XXXXXX")"
VST="${HOME}/Library/Audio/Plug-Ins/VST3/Ee1176.vst3"
AU="${HOME}/Library/Audio/Plug-Ins/Components/Ee1176.component"

check_hash() {
  local actual
  actual="$(shasum -a 256 "$1" | awk '{print $1}')"
  if [ "${actual}" != "$2" ]; then
    echo "hash mismatch: $1" >&2
    echo "  expected $2" >&2
    echo "  actual   ${actual}" >&2
    exit 1
  fi
}

check_hash "${VST}/Contents/MacOS/Ee1176" 4931d5fa74ffec1c1359eed3cd06eaaf54baa333b7d3932cf901f5d6ec110fec
check_hash "${AU}/Contents/MacOS/Ee1176" 2a3a457557f41ff161a627b403601ae0cdd8d184fb60d7580f5569b80499e20b

linecheck --seconds 10 \
  --ui-capture "${OUT}" \
  --ui-golden "${GOLDEN}" \
  --ui-max-delta 3 \
  --ui-max-percent 0.1 \
  "${VST}" \
  "${AU}"

printf 'captures: %s\n' "${OUT}"
