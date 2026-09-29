# ii76 UAD 1176 reference upgrade progress report

작성일: 2026-09-22
대상: EE-1176 mkii / ii76
기준 커밋: d9178fe
상태: 구현, 자동 검증, 최종 바이너리의 REAPER/Ableton Live 로드 확인 완료. UAD와의 level-matched blind listening만 남아 있다.

> 이 보고서는 2026-09-22 시점의 기록이다. REAPER 항목은 당시 실제 실행한
> 결과이며 그대로 보존한다. 2026-09-30부터 호스트 검증은 Ableton Live만
> 사용하며, 이후 작업은 이 REAPER 기록을 Live 증거로 대체할 수 없다.

## 요청 범위

기존 eon_dsp 기반 ii76을 UADx 1176 FET Compressor의 동작과 1176 전면 패널을 참고해 확장하고, 동일 조건의 deterministic render와 DSP 회귀 테스트로 음질 개선 방향을 검증했다.

## 완료된 구현

### UI와 파라미터

- Input, Output, Attack, Release, Ratio, Mix, All Buttons, Oversampling을 1176 패널 구조로 유지했다.
- Rev E / Rev A Revision 스위치를 추가했다. Rev A는 revision-specific UAD 캡처 전까지 provisional profile이다.
- Headroom, SidechainTilt, ColorBox를 UAD core와 분리된 확장 파라미터로 추가했다.
- 기존 파라미터 뒤에 확장 파라미터를 추가해 기존 state 인덱스를 보존했다.
- 8개 factory preset에 확장 파라미터 기본값을 포함했다.

### DSP

- Input amplifier, FET gain cell, Output amplifier를 독립 stage로 분리했다.
- eon_dsp 기반 2x FIR oversampling과 35-sample latency 보상을 유지했다.
- Rev E와 Rev A profile을 분리하고, FET odd harmonic 및 input asymmetry 기반 even harmonic 경로를 조정했다.
- program-dependent release와 All Buttons fast/slow transition을 추가했다.
- All Buttons의 GR-dependent even target과 추가 FET drive를 적용했다.
- ColorBox의 no-GR/color/dry 계약, Headroom detector reference, SidechainTilt를 추가했다.
- 입력, 출력, revision, modern extension 전환에 realtime smoothing을 적용했다.

## 최종 검증 결과

### DSP 회귀

./dsp-tests/run-all.sh 결과는 10/10 통과다.

- 대상 테스트: fet1176_timing_test, fet1176_thd_test, fet1176_mix_test, fet1176_paramjump_test, fet1176_alias_test, fet1176_color_test, fet1176_revision_test, fet1176_program_release_test, fet1176_color_box_test, fet1176_even_harmonic_test
- timing, ratio GR, release, Mix=0 dry exact 통과
- 2x alias 개선과 35-sample latency 통과
- Input/Output color stage 통과
- Rev E/Rev A finite 및 Rev A higher-color 관계 통과
- program-dependent release 통과
- ColorBox no-GR와 Mix=0 dry exact 통과
- even-harmonic 경로 통과: nominal h2 -62.58 dB, hot h2 -50.71 dB, hot-vs-nominal growth +11.87 dB

### Binary와 deterministic render

| 항목 | 값 |
| --- | --- |
| ii76 VST3 SHA256 | 17727c8a0bc4c1a8e2d882a3930444ceceab59acec3aa06f15b78145a184d912 |
| UAD VST3 SHA256 | 3554ae3ebe602a83afcc7e66d8a1691f5b1e611fb221edaa35af22b208730f03 |
| eonqc-host SHA256 | 232a1a0ca093c9ed13365fe1e9db0de91003d9d6a2774fe32254e338a6eb9f8a |
| render 조건 | 48 kHz, stereo, 512-sample block |

최종 run은 다음과 같다.

| 측정 | run ID | 결과 |
| --- | --- | --- |
| UAD ratio/level sweep | 405ab3b41730e4d37c7f1b9c2f7bb05f496d61383e7050515ab28fe28fef966a | 10/10 pass |
| ii76 final level-matched comparison | 98b87893d98167465ef2a70a5b96fe39955abce039d8f0428d650d045cf16110 | 10/10 pass |
| ii76 final ratio/level sweep | 09ed7806c59c0385bee40e18a629031f4cb50835a5746fe67de9908f023b1523 | 10/10 pass |
| ii76 canonical U5 fixture | a03347da2e970231f09fa5d10f08e01fabb7507a1b4557418609fe57386efe77 | 7/7 pass |

### Loader validation

- pluginval VST3 strictness 10: SUCCESS. 44.1/48/96 kHz와 block 64/128/256/512/1024, state, automation, fuzz, editor를 통과했고 reported latency는 35 samples다.
- pluginval AU strictness 10: SUCCESS.
- auval -v aufx Ee11 EonA: AU VALIDATION SUCCEEDED.

## UAD level-matched comparison

10개 scenario에서 output trim 후 RMS 차이를 맞췄다.

| 지표 | 최종 값 |
| --- | ---: |
| max absolute RMS delta | 0.0174 dB |
| max absolute h2 delta | 3.8356 dB |
| max absolute h3 delta | 6.7772 dB |
| mean absolute THD delta | 0.0429% |

남은 수치 차이는 hot_all에서 ii76 h2가 UAD보다 약 3.84 dB 높고, nominal_r20에서 ii76 h3가 약 6.78 dB 낮은 점이다. 이는 정적 분석의 잔여 차이이며 청취 동등성 판정으로 확장하지 않는다.

## DAW host evidence

- REAPER 7.79.0_06dd787u에서 설치된 VST3를 다시 삽입했다. FX row는 VST3: EE-1176 mkii (EonAudio), FX Active=1, 2 in+out, 35-sample latency다. 로드한 파일은 위의 최종 SHA256과 일치한다.
- Ableton Live 12.4.5 (2026-08-19_225ce5e356)의 qa-stage2-ableton-recall 세트에서 EE-1176 mkii가 TrackView.Device[5]로 로드되고 Device Activator=on 상태다. 현재 Live 세트 표시는 44.1 kHz이며, 펼친 파라미터는 Input, Output, Attack, Release, Ratio, Mix, AllButtonsIn, Oversampling, Revision, Headroom, SidechainTilt, ColorBox다. 로드한 파일은 위의 최종 설치본 SHA256과 일치한다.

## 남은 listening gate

최종 남은 게이트는 동일 입력과 level-matched output을 사용한 UAD/ii76 blind A/B listening과 두 DAW에서의 청취 기록이다. 현재 문서는 DSP, deterministic render, loader, REAPER, Ableton Live 증거를 담고 있으며 blind listening을 완료했다고 주장하지 않는다.

## 관련 산출물

- docs/UAD-1176-SOUND-QUALITY-PLAN.md
- quality/uad-1176/DAW-HOST-RESULTS.md
- quality/uad-1176/LEVEL-MATCHED-FINAL-COMPARISON.json
- quality/uad-1176/U5-RESULTS.md
- quality/uad-1176/U4-RESULTS.md
