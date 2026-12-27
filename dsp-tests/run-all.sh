#!/usr/bin/env bash
# DSP 오프라인 검증 전체 실행. iPlug2/VST3 SDK 없이 헤더만으로 컴파일되므로
# 플러그인을 빌드하지 않고도 DSP 회귀를 빠르게 잡을 수 있다.
#
#   ./dsp-tests/run-all.sh
#
# 하나라도 실패하면 0이 아닌 코드로 종료한다.
set -uo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")"

INCLUDE_DIR="../plugin/Ee1176"
# eon_dsp 공용 DSP 코어(third_party) — FET1176Processor.hpp가 Dsp/*.h를 include한다.
# Dsp/Stages.h가 std::numbers를 쓰므로 C++20이 필요하다.
EON_DSP_DIR="../third_party/eon_dsp"
TESTS=(fet1176_timing_test fet1176_thd_test fet1176_mix_test fet1176_paramjump_test fet1176_alias_test fet1176_color_test fet1176_revision_test fet1176_program_release_test fet1176_color_box_test fet1176_even_harmonic_test fet1176_quality_boundary_test fet1176_allbuttons_50hz_test fet_circuit_engine_test ui_needle_spring_test ui_scale_test)

failed=0

for t in "${TESTS[@]}"; do
  echo "=============================================="
  echo "  ${t}"
  echo "=============================================="

  if ! clang++ -std=c++20 -O2 -Wall -I "${INCLUDE_DIR}" -I "${EON_DSP_DIR}" "${t}.cpp" -o "${t}"; then
    echo ">>> ${t}: 컴파일 실패"
    failed=1
    continue
  fi

  if ! "./${t}"; then
    echo ">>> ${t}: 검증 실패"
    failed=1
  fi
  echo ""
done

if [ "${failed}" -ne 0 ]; then
  echo "결과: 일부 테스트 실패"
  exit 1
fi

echo "결과: 전체 통과"
