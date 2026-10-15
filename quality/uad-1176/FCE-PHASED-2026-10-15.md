# FCE Phase D — 플래그 통합 + 호스트 게이트 (2026-10-15)

`EE1176_ENABLE_CIRCUIT_ENGINE` 빌드 플래그로 FetCircuitEngine을 플러그인
DSP 코어에 통합 (CMake option, 기본 OFF = 검증된 FET1176Processor 유지).
플러그인 파라미터 → FCE Parameters 매핑: Input/Output dB 직결,
Attack/Release는 플러그인 자체 선형 맵(NormToAttackSec/ReleaseSec),
Ratio/AllButtons/Mix/ColorBox(→limiting 반전) 대응. Revision은
linearisation 근사(RevE .5 / RevA 0), Headroom/SidechainTilt는 이 경로에
대응 없음. iPlug2 sample=double → pre-allocated float 스크래치 변환
(ProcessBlock 내 할당 없음).

## 게이트 결과

| 게이트 | 결과 | 증거 |
|---|---|---|
| dsp-tests run-all | PASS 13/13 | fet_circuit_engine_test 포함 |
| eonqc 호스트 렌더 (자사 VST3) | PASS 7/7 | run `ee1176-current-20261015-142436-fb4033c7` |
| pluginval s10 (VST3) | SUCCESS | /tmp/pv_fce |
| auval (AU aufx Ee11 EonA) | PASS | 2026-10-15 |
| Live 바운스 | 보류 | Live 중단 상태(사용자 명시 close) — 재실행 시 수행 |

설치된 바이너리(플래그 빌드): VST3 `057dd238e4a0…`, AU `57f3dff24245…`
(~/Library/Audio/Plug-Ins 아래). 기본(비플래그) 재빌드 시 이전 엔진으로 복귀.

## 메모

- FCE는 아날로그 방식으로 >0 dBFS 어택 오버슛을 냄(−6 dBFS+Input+10dB에서
  +8.9 dBFS, 수십 샘플). `ee1176-current.json`에 allow_out_of_range 추가.
  출력 상한이 없는 것은 레퍼런스와 동일하지만 다운스트림 클립 주의 —
  필요시 후속으로 출력 안전장치 검토.
- oversampling 파라미터 → FCE setOversamplingLog2 (0/1/2 = 1x/2x/4x),
  지연은 oversampler 왕복 보고값 사용.
