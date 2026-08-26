#!/usr/bin/env bash
# ii76 프로젝트의 iPlug2 종속성을 재현 가능하게 설치한다.
# iPlug2 자체는 .gitignore에 의해 이 저장소에 커밋되지 않으므로,
# 새 환경에서 클론 직후 이 스크립트를 한 번 실행해야 한다.
set -eo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
IPLUG2_DIR="${ROOT_DIR}/iPlug2"

if [ -d "${IPLUG2_DIR}" ]; then
  echo "iPlug2/ 가 이미 존재합니다. 재설치하려면 먼저 삭제하세요: rm -rf '${IPLUG2_DIR}'"
  exit 0
fi

echo "==> iPlug2 clone (shallow)"
git clone --depth 1 https://github.com/iPlug2/iPlug2.git "${IPLUG2_DIR}"

echo "==> VST3 SDK 다운로드"
(cd "${IPLUG2_DIR}/Dependencies/IPlug" && bash download-vst3-sdk.sh)

echo "==> 경로-공백 버그 로컬 패치 적용 (patches/iplug2-space-in-path-fix.patch)"
(cd "${IPLUG2_DIR}" && git apply "${ROOT_DIR}/patches/iplug2-space-in-path-fix.patch")

echo "==> 완료. plugin/EonGain 에서 CMake 빌드를 진행하세요:"
echo "    cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release"
echo "    cmake --build build --target EonGain-vst3 -j"
