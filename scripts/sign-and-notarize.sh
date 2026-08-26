#!/usr/bin/env bash
# 배포용 서명 + 공증(notarization). ROADMAP.md Phase 6.
#
# 빌드 산출물은 기본적으로 ad-hoc(linker-signed) 상태라 다른 사람의 Mac에서는
# Gatekeeper에 막힌다. 이 스크립트는 Developer ID로 다시 서명하고 Apple에
# 공증을 제출한 뒤, 결과를 번들에 스테이플한다.
#
# 사용법:
#   scripts/sign-and-notarize.sh <번들경로> [<번들경로> ...]
#
# 필요한 환경변수:
#   SIGN_IDENTITY    "Developer ID Application: <이름> (<TeamID>)"
#   NOTARY_PROFILE   notarytool 키체인 프로파일 이름
#                    (미리 1회: xcrun notarytool store-credentials <이름> \
#                       --apple-id <AppleID> --team-id <TeamID> --password <앱암호>)
#
# 공증을 건너뛰고 서명만 하려면 SKIP_NOTARIZE=1 을 준다.
set -euo pipefail

if [ "$#" -lt 1 ]; then
  echo "사용법: $0 <번들경로> [<번들경로> ...]" >&2
  exit 2
fi

: "${SIGN_IDENTITY:?SIGN_IDENTITY 를 설정하세요 (예: \"Developer ID Application: Someone (ABCDE12345)\")}"
SKIP_NOTARIZE="${SKIP_NOTARIZE:-0}"

if [ "${SKIP_NOTARIZE}" != "1" ]; then
  : "${NOTARY_PROFILE:?NOTARY_PROFILE 을 설정하거나 SKIP_NOTARIZE=1 을 주세요}"
fi

# Developer ID 인증서가 실제로 있는지 먼저 확인한다. "Apple Development"
# 인증서로는 공증이 불가능한데, 그대로 진행하면 한참 뒤 제출 단계에서야
# 실패해 원인을 찾기 어렵다.
if ! security find-identity -v -p codesigning | grep -qF "${SIGN_IDENTITY}"; then
  echo "오류: 코드서명 인증서를 찾을 수 없습니다: ${SIGN_IDENTITY}" >&2
  echo "사용 가능한 인증서:" >&2
  security find-identity -v -p codesigning >&2
  echo "" >&2
  echo "배포에는 'Developer ID Application' 인증서가 필요합니다." >&2
  echo "'Apple Development' 인증서로는 공증이 되지 않습니다." >&2
  exit 1
fi

WORK_DIR="$(mktemp -d)"
trap 'rm -rf "${WORK_DIR}"' EXIT

for BUNDLE in "$@"; do
  if [ ! -d "${BUNDLE}" ]; then
    echo "오류: 번들을 찾을 수 없습니다: ${BUNDLE}" >&2
    exit 1
  fi

  NAME="$(basename "${BUNDLE}")"
  echo "==> 서명: ${NAME}"

  # --timestamp 와 --options runtime(Hardened Runtime)은 공증의 필수 조건이다.
  # --force 는 기존 ad-hoc 서명을 덮어쓰기 위해 필요하다.
  codesign --force --deep --strict --timestamp --options runtime \
    --sign "${SIGN_IDENTITY}" "${BUNDLE}"

  codesign --verify --strict --verbose=2 "${BUNDLE}"

  if [ "${SKIP_NOTARIZE}" = "1" ]; then
    echo "==> SKIP_NOTARIZE=1 이므로 공증 생략: ${NAME}"
    continue
  fi

  # notarytool 은 디렉토리(번들)를 직접 받지 않으므로 zip 으로 감싼다.
  # ditto -c -k --keepParent 가 번들 구조와 심볼릭 링크를 보존하는 표준 방법.
  ZIP_PATH="${WORK_DIR}/${NAME}.zip"
  echo "==> 공증 제출: ${NAME}"
  ditto -c -k --keepParent "${BUNDLE}" "${ZIP_PATH}"

  xcrun notarytool submit "${ZIP_PATH}" \
    --keychain-profile "${NOTARY_PROFILE}" \
    --wait

  # 스테이플은 zip 이 아니라 원본 번들에 해야 오프라인에서도 검증된다.
  echo "==> 스테이플: ${NAME}"
  xcrun stapler staple "${BUNDLE}"
  xcrun stapler validate "${BUNDLE}"

  # Gatekeeper 최종 확인. 플러그인 번들은 실행 파일이 아니라 -t install 로 본다.
  spctl --assess --type install --verbose=2 "${BUNDLE}" || \
    echo "경고: spctl 평가 실패 — 플러그인 번들에서는 정상일 수 있으나 확인 필요" >&2

  echo "==> 완료: ${NAME}"
done

echo "모든 번들 처리 완료."
