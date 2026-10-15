# FCE Phase C — our-UADx calibration result (2026-10-15)

Verdict: **채택 후보 통과 (bench 수준)**. Phase B에서 "캘리브레이션 불일치로
채택 불가"였던 upstream shipped 값을 우리 UADx 측정으로 재보정한 결과,
statics와 h2/THD 레벨 프로파일이 모두 실측 범위 안으로 들어옴.

## 증거 (eonqc renders, VST3 uaudio_ua_1176)

- binary sha256 `3554ae3e…0f03`, eonqc-host `2f9a07e7…7940`, 48 kHz / block 512.
- runs: statics-level-sweep `…133301-b6aac5f8` (in .5), `-in25 …134007-48faeb63`,
  `-in75 …134018-1d0c3dc3`, `-in100 …134029-44bbd85f`, in0 `…133701-e0c4b64e`,
  input-law `…133908-99049c62`, input/output `…133120-9e3f91a5`.
- FCE renders: `dsp-tests/fet_circuit_render` (raw inputDb/outputDb/iron/lin
  override args added for calibration), mono 1 kHz sine grid −36..−3 dBFS.

## 발견 → 조치

1. PanelCal upstream 값이 우리 UADx와 불일치: input drive가 norm .25~.5에서
   +4~6.5 dB 부족, output law 기울기 불일치. → `PanelCal::mapInput/mapOutput`
   dp[] 테이블을 측정치로 재작성 (값 근거는 위 run 세트의 shift-fit).
2. UADx h2는 입력 레벨 함수로 상승(−18 dBFS 이상 ~1 dB/dB, ratio 무관) —
   upstream 입력단은 HP 필터뿐이라 해당 포화가 없었음. → cell 앞에
   `x += 0.0588·x·tanh(0.1·x)` pre-cell even-order stage 추가
   (FetCircuitEngine.hpp, PreCellB/PreCellC).
3. ironAmount 1.0 + linearisation 0.47 조합의 h2 floor(−59.6 dBc)가 UADx
   floor보다 높아 pre-cell이 가려졌음. → 기본값 iron 0.3 / lin 0.5로 변경
   (floor −71.5 dBc, pre-cell h2가 지배).
4. outG가 transformer 앞에 있어 output knob이 iron을 구동 — UADx는 output
   설정과 무관하게 h2/THD 동일(순수 trim). 구조 차이로 잔존.

## 결과 — statics 잔차 (UADx − FCE, dB; rms / max|Δ|)

| inNorm | r4 | r8 | r12 | r20 | all |
|---|---|---|---|---|---|
| 0.25 | 0.60/1.17 | 0.43/0.67 | 0.49/0.67 | 0.57/0.67 | 1.33/1.87 |
| 0.50 | 0.36/0.98 | 0.25/0.63 | 0.23/0.30 | 0.40/0.53 | 0.54/1.33 |
| 0.75 | 0.34/0.73 | 0.20/0.46 | 0.14/0.22 | 0.37/0.41 | 0.25/0.29 |
| 1.00 | 0.15/0.31 | 0.10/0.16 | 0.17/0.24 | 0.39/0.42 | 0.28/0.36 |

4개 정규 ratio는 전역 rms ≤0.60 dB, max ≤1.17 dB.

## 결과 — h2/THD vs 레벨 (in .5, r4, 1 kHz)

| in dBFS | UADx h2/THD | FCE h2/THD |
|---|---|---|
| −36 | −64.5 / 0.060% | −72.6 / 0.026% |
| −24 | −69.3 / 0.052% | −64.3 / 0.071% |
| −18 | −62.4 / 0.089% | −60.2 / 0.110% |
| −12 | −55.8 / 0.169% | −55.3 / 0.183% |
| −6 | −49.7 / 0.329% | −50.0 / 0.326% |
| −3 | −46.4 / 0.482% | −47.2 / 0.443% |

상승 커브 형상 일치(레벨 비례 h2) — Phase B의 "pinned flat −54 dBc" 해소.

## 보충 — all-buttons 재적합 (2026-10-15 후반)

all-mode 잔차 원인 분해 결과, drive/bias 스케일 문제가 아니라
**선형 게인 스테이징**이었다: UADx all은 니 아래에서 r20 대비 +1.2 dB
(in .25~.5 서브스레숄드 측정), FCE는 all이 r20 스테이징을 공유해 상대적으로
저열. 여기에 in .25에서 FCE 공통 체인 자체가 ~1 dB 낮은 잔차가 겹쳐
표면상 −2.18 dB 플로어로 나타났다 (dm/bm 전 구간 불변으로 확인).

추가 파라미터 allGainDb(allButtons 시 outputDb에 가산) 도입 후
3차원 그리드 피트 (dm/bm/g, 32셀 = 4 inNorm × 8 레벨):

- 채택값: allGainDb +2.0 dB, allDriveMul 1.10, allBiasMul 0.90
- 결과: 전체 rms 0.154 dB, mean −0.007, max |Δ| 0.36 dB
  (적합 전 rms 0.91 / 플로어 −2.18)

남은 형상: in .25 서브스레숄드에 −0.18 dB 고정 잔차(공통 체인의 ~1 dB
스테이징 잔차가 allGainDb로 상쇄된 뒤의 나머지), 그 외 ±0.1~0.3 dB 산포.

all-buttons release 재적합 (all_a5r5 level_step, 0.95–1.45 s 구간 GR(t)
형상 rms): 기존 네트워크는 >1 s 크립(rms 12.7 dB)이었고, releaseSec 스케일은
relR 하한(270k)에 막혀 도달 불가. release+reservoir tau 직접 스케일
allRelScale 도입 — k=0.07 채택으로 ~150 ms 착지 형상 재현(rms 1.02,
잔차는 allGainDb +2.0 기인 플래토 −1.1 dB, 타이밍은 일치). relNorm .5
단일 시나리오 근거 — 다른 relNorm/all-mode 조합은 미검증.

## 잔존 한계

- 저레벨(≤−24) h2 floor 위치가 ±수 dB 어긋남 (청감상 무시 수준).
- all-buttons release는 allRelScale 0.07로 ~150 ms 착지 형상 재현(위),
  플래토 오프셋 ~1.1 dB 잔존. relNorm .5 외 포인트 미검증.
- attack/release 타이밍, release 네트워크, iron mode-B는 upstream 캘리브레이션
  그대로 — 우리 UADx 대비 미검증. transient fixture로 별도 게이트 필요.
- pluginval s10 / auval / Live 바운스는 Phase D 통합 이후 게이트.

## 보충 — 다이내믹스 (level_step fixture, 2026-10-15)

새 신호 `level_step`(soundcraft eonqc/signals.py)으로 −30→−6 dBFS 스텝에서
GR(t) 포락선을 비교 (runs …135052-4015ebe4, …135205-1033c5aa).

- attack: UADx 노브가 norm .75까지 느린 구간에 머물다 급격히 빨라지는
  테이퍼 — `attackUsNorm(n) = attackUs(1+6·n^5)` 워프 추가로
  atk90 오차 ~0.6–1.2 ms 이내로 일치.
- release tau: norm 0~.5에서 UADx ~165ms / FCE ~160ms 일치,
  norm .75~1.0에서 UADx 72–84 vs FCE 71–134ms — 빠른 끝에서 FCE가
  약간 느림 (release 네트워크 상수 영역, 후속 조정 후보).
- all-buttons release는 UADx가 명백히 더 빠름 — all-mode drive/bias와
  함께 후속 재적합 항목.
