# FetComp-dsp 레퍼런스 우선 설계 — EE-1176 mkii 엔진 v2 (2026-10-11)

목적: Paulllux/fetcomp-dsp (MIT, 회로-유도 1176 모델, UADx 벤치 캘리브레이션)를
레퍼런스로 한 엔진 교체 설계. 근거 조사는 quality/uad-1176/RESEARCH-2026-10-11.md.

## 1. 결정 사항

- 병행 엔진 전략: 기존 FET1176Processor는 그대로 두고, 새 회로 엔진을 별도
  헤더로 포팅해 오프라인 측정에서 먼저 대결시킨다. 채택은 측정 개선이 확인된
  뒤이며, 전환은 빌드 플래그 → 파라미터 노출 순으로 단계화한다.
- 포팅 vs 재구현: 라이선스가 MIT이므로 코드 포팅 허용. 단 JUCE 의존을 제거하고
  eon_dsp 프리미티브로 치환한다. 소스 상단에 원 저작권 표기 유지, 저장소에
  THIRD_PARTY_NOTICES 추가.
- 수용 기준은 우리 측정: fetcomp 측 수치(plateau ratio, poleB trims, knob
  law)는 그들의 UADx 실측. 우리 설치본에서 재측정해 맞으면 채택하고, 다르면
  우리 측정을 따른다.

## 2. 포팅 범위 (FetLimiterDsp.h → plugin/Ee1176/FetCircuitEngine.hpp)

| 블록 | 가져올 것 | eon_dsp/로컬 치환 |
| --- | --- | --- |
| Gain cell | solveCell 2차 폐형식 (R5=27k, k=β(2a−1)) | 그대로 |
| Sidechain | post-cell 탭 + 1샘플 루프 딜레이 + max(L,R) | 그대로 (우리도 max 링크) |
| Detector law | 다이오드 K·(exp(drive·env − bias) − 1) | std::exp → 필요시 fast 근사 |
| Attack | slew-limited 충전 + 지수 랜딩 | 그대로 |
| Release | 2노드 네트워크(envRes 리저버 + bias 노드) + 측정 팟 테이퍼 | 그대로 |
| Ratio bank | poleA fit {drive,biasR} × poleB trims [4,8,12,20,ALL] | 그대로 |
| Output stage | Class A 비대칭 tanh → Output 노브 → J-A 철심 | eon::JilesAtherton 또는 mode-B 방정식 포팅 (둘 비교) |
| Input HPF | 8 Hz TPT 1극 | eon 필터 또는 그대로 |
| Oversampling | JUCE half-band IIR | eon::Oversampler setStages(1)=2x, 지연 보고 연동 |
| Knob law | PanelCal 17점 INCAL/OUTCAL | "UADx faceplate" 매핑 레이어로 분리 |
| Meter | cell gain → dB | getGainReductionDb 그대로 |

제외: JUCE AudioBuffer/Oversampling/스무더(우리 atomic+IIR 패턴 유지),
GUI 코드, 플러그 래퍼.

## 3. 파라미터 매핑 (기존 14개 파라미터 ID 전부 유지)

| 기존 파라미터 | v2 매핑 |
| --- | --- |
| Input/Output (dB) | 내부적으로 PanelCal형 비선형 곡선 적용 — 매니페스트는 "UADx faceplate 위치"도 지정 가능하게 확장 |
| Attack/Release (초) | 그대로 µs/ms → 내부 팟 테이퍼 법칙은 엔진이 처리 |
| Ratio | enum 유지 → poleA/poleB fit 테이블 |
| AllButtonsIn | 그대로 → shorted-bank fit |
| Oversampling | 1x/2x/4x 유지 → 엔진은 2x 필수(20µs 어택), 1x는 비추천 경고 |
| Revision | RevA→a=0.0, RevE→a=0.47 (LN 잔차), 향후 연속 linearisation 승격 가능 |
| ColorBox | limiting=false(어택 OFF 디텐트)와 동일 의미로 매핑 |
| Headroom | 디텍터 레퍼런스 오프셋으로 유지 (fetcomp에 없음, 우리 확장) |
| SidechainTilt | detector 입력 앞 tilt 필터로 유지 (기본 0 = 미적용) |
| Mix | 그대로 |
| Meter | GR 표시 |

상태 복원 호환: 파라미터 ID/개수/기본값은 동일 — 저장 세트가 깨지지 않는다.
내부 의미(노브→dB)만 바뀌므로 기존 프리셋 소리는 달라질 수 있음을 문서화.

## 4. 검증 계획 (게이트 순서, 각각 독립 증거)

1. 스모크: 컴파일, finite 출력, 무음 입력→무음 출력, limiting=false→GR 0,
   dsp-tests 신규 fet_circuit_engine_test.cpp (비유한계/리셋/파라미터 폭주).
2. 기존 픽스처 재현: uad-1176-ratio-level-sweep.json 10시나리오를 PanelCal
   매핑으로 UADx와 같은 faceplate 설정에서 렌더 → LEVEL-MATCHED 메트릭 비교.
   현 엔진 baseline: max |h2Δ| 1.05 dB, mean |thdΔ| 0.018pp, nominal resid −65 dB.
3. 신규 측정 픽스처(soundcraft 매니페스트 추가):
   - statics: 입력 스윕 → 전달곡선 → plateau ratio (목표 ~5.4/9.1/13.4/25.6)
   - attack 궤적: 스텝 응답 t90/궤적 (slew vs exp 판정)
   - release 커브: dial 1/4/7 침묵 t63 (레퍼런스 2070/…/110 ms)
   - 트랜션트 프로그램(드럼 트레인 대용 펄스열) + 올버튼 오버슈트
   - 7kHz alias + THD-vs-level U자 곡선 (철심 검증)
4. 판정: level-matched 지표가 현 엔진 대비 악화 없이 신규 지표(스태틱
   곡선/어택 궤적/릴리즈)가 UADx와 정합하면 채택. 지표 개선 없거나 후퇴면
   엔진은 벤치에 두고 델타만 역이식.
5. 통합: EE1176_ENABLE_CIRCUIT_ENGINE 빌드 플래그로 시작 → dsp-tests 12+
   신규 → pluginval s10 → auval → Live 바운스(LIVE-BOUNCE 방식) → 기본 전환.

## 5. 비용/리스크

- 성능: 샘플당 2차 해 + exp + J-A ODE — 현 37x realtime 대비 하락 예상.
  게이트: eonqc ≥15x realtime 유지(48k stereo), 아니면 fast 근사 적용.
- ALL 버튼 fit은 원저자도 "own RATCAL pending" — 우리가 다시 풀어야 할 수 있음.
- J-A 모델 두 구현(eon::JilesAtherton vs mode-B) 비교가 추가 비용 — 철심 THD
  U자/저역 응답으로 둘 중 하나만 선택.
- fetcomp-dsp 자체에도 벤치 노트상 미해결 잔차(24-tail 바닥 등)가 문서화되어
  있음 — 완벽한 참조가 아니라 "가장 앞선 공개 참조"로 취급.

## 6. 단계 추정

Phase A 포팅+스모크 ~1일 / B 기존 픽스처 비교 ~0.5일 / C 신규 측정 픽스처
~1일 / D 판정+통합 ~0.5–1일. A~B를 먼저 끝내고 측정 결과로 C~D 착수 여부 결정.
