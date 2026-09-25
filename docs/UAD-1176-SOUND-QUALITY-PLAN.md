# UAD 1176 레퍼런스 기반 음질 업그레이드 계획

작성일: 2026-09-22
기준 커밋: `d9178fe`
대상: `EE-1176 mkii` / `ii76`

## 목표

현재 ii76의 2x FIR 오버샘플링과 실시간 안전성을 유지하면서, UAD 1176에서 확인할 수 있는 다음 동작을 정량적으로 비교하고 단계적으로 반영한다.

- 입력·출력 증폭단이 만드는 색채와 드라이브
- 리비전별 압축 곡선과 왜곡 프로파일
- 프로그램 의존적인 attack/release
- All Button에서의 바이어스 변화와 초기 트랜지언트 왜곡
- 컴프레션이 꺼져도 신호 경로의 컬러가 남는 동작

UAD 매뉴얼의 설명은 회로 모델의 내부 수식이 아니다. 따라서 공개된 동작 설명은 테스트 벡터와 비교 항목을 정하는 데 사용하고, 계수와 곡선은 설치된 UADx의 렌더 결과에서 측정한다.

## 현재 기준선

기존 작업에서 다음 게이트는 이미 통과했다.

| 항목 | 현재 결과 |
| --- | --- |
| 비선형 aliasing | 7 kHz, 0 dBFS에서 base-rate `-51.7 dBc` → 2x FIR `-71.9 dBc` |
| 음색 보존 | 2x에서 기본파 `+0.000 dB`, THD `4.603% → 4.532%` |
| 1176 envelope/GR | attack/release 시정수와 정상상태 GR 곡선 테스트 통과 |
| THD 스팟 | 1 kHz 기준 `0.39742%`, 내부 목표 `0.5%` 이내 |
| 병렬 믹스 | Mix=0 비트 정확, Mix=50% 선형 보간, 2x 그룹 지연 35 samples와 보고값 일치 |
| 플러그인 로드 | pluginval strictness 10, AU `auval`, standalone 실행 통과 |

현재 모델의 핵심 근사값은 `GR`에 비례한 하나의 `tanh` 새츄레이션, 고정된 ratio threshold offset, All Button의 `16:1 / -6 dB` 보정이다. 이 값들은 아직 UAD 또는 하드웨어 측정으로 보정되지 않았다.

## 레퍼런스 상태

이 머신에는 다음 UADx VST3가 설치되어 실제 인스턴스화된다.

- Bundle: `/Library/Audio/Plug-Ins/VST3/uaudio_ua_1176.vst3`
- Display name: `UADx 1176 FET Compressor`
- Bundle version: `1.0.3 (305)`
- Plugin binary SHA-256: `3554ae3ebe602a83afcc7e66d8a1691f5b1e611fb221edaa35af22b208730f03`
- Reference host: `eonqc-host 0.2.0; JUCE v9.0.1`
- Reference host SHA-256: `232a1a0ca093c9ed13365fe1e9db0de91003d9d6a2774fe32254e338a6eb9f8a`
- 측정 조건: 48 kHz, block size 512, stereo
- pluginval 확인: strictness 1, reported latency 86 samples, `SUCCESS`
- soundcraft 확인: silence smoke, `PASS`

Bundle 이름만으로 Rev A/Rev E/AE 중 어떤 모델이 선택되었는지 가정하지 않는다. 첫 비교 실행에서 UI 모델명 또는 파라미터 상태를 기록하고, 식별되지 않으면 그 측정은 “UADx generic reference”로만 표시한다.

## UAD 동작에서 가져올 비교 축

UAD 매뉴얼이 명시하는 범위는 다음과 같다.

1. Input은 컴프레션 양과 내부 입력 레벨을 동시에 바꾸며, Output은 최종 레벨을 바꾼다. Limiter Collection 계열에서는 Input과 Output 증가가 각각 왜곡을 늘릴 수 있다.
2. 20 µs–800 µs attack, 50 ms–1.1 s release 범위를 사용한다. 실제 시간은 ratio와 모델에 따라 달라진다.
3. release는 빠른 회복, 느린 회복, 두 동작 사이의 transition을 갖는 프로그램 의존 구조다.
4. Rev A는 더 높은 왜곡과 다른 증폭기 특성을, Rev E는 더 선형적인 압축 응답과 다른 프로그램 의존성을 갖는다.
5. All Button은 단순히 `16:1`로 고정되는 모드가 아니다. 대략 `12:1–20:1` 범위의 ratio와 회로 전체 바이어스 변화, 초기 트랜지언트의 지연성, attack/release 변화가 함께 나타난다.
6. 모든 Ratio 버튼을 해제하면 gain reduction 없이도 증폭기 경로의 색채를 남길 수 있다.
7. Sidechain tilt filter, Headroom, Mix는 현대 플러그인 확장 기능이다. 핵심 회로 모델을 보정한 뒤 별도 기능으로 다룬다.

## 구현 순서

### Phase U0 — 결정적 UAD/ii76 비교 하네스

새 DSP를 쓰기 전에 같은 입력을 양쪽 플러그인에 넣고 출력 WAV와 측정값을 보존한다.

테스트 벡터:

- -30, -18, -12, -6, -3, 0 dBFS의 1 kHz sine
- 50 Hz + 1 kHz two-tone 및 50 Hz sine
- 짧은 transient burst, 반복 burst, sustained tone
- 7 kHz high-level sine for aliasing
- silence, impulse, mono, stereo-linked input

각 벡터는 UAD와 ii76에서 동일한 normalized control position으로 먼저 캡처한다. UAD Input/Output 표시값은 정밀 dB 캘리브레이션이 아니므로, 이후 출력 레벨을 gain-match한 별도 비교도 만든다. 이 두 결과를 섞지 않는다.

측정값:

- static input/output 및 GR 곡선
- attack의 10–90% 도달 시간
- release의 fast/slow/transition 구간
- fundamental, THD, 2차–7차 harmonic, IMD
- GR이 없을 때의 input/output drive 왜곡
- All Button의 초기 트랜지언트와 저주파 왜곡 변화
- aliasing, DC, non-finite, 채널 간 차이

산출물은 `soundcraft` contract, UAD/ii76 binary SHA-256, host SHA-256, sample rate, block size, parameter snapshot, 입력/출력 SHA-256을 함께 가진다.

### Phase U1 — 회로 컬러 경로 분리

현재 `GR → saturationMix → tanh` 구조를 세 개의 wet-stage로 나눈다.

```text
input gain
  -> input amplifier / transformer color
  -> FET gain cell + detector-controlled reduction
  -> output amplifier / transformer color
  -> output gain
```

각 비선형 stage는 현재 2x FIR 경로 안에서 처리해 기존 `-71.9 dBc` aliasing 기준을 유지한다. `GR=0`일 때도 input/output drive에 따라 색채가 생길 수 있어야 하며, Mix=0은 현재처럼 원본 입력을 비트 정확하게 통과시킨다.

첫 구현은 회로도를 가장한 임의의 WDF 모델이 아니라, UAD 렌더에서 측정한 drive curve와 harmonic profile을 맞추는 bounded behavioral stage로 한다. 입력과 출력 stage의 drive, asymmetry, soft knee, DC blocker 위치를 각각 파라미터화하고, 하나의 `tanh` 상수로 세 동작을 동시에 맞추지 않는다.

### Phase U2 — Rev A / Rev E profile

기존 파라미터 인덱스를 바꾸지 않고 마지막에 `Revision` enum을 추가한다.

- `Rev E`: 현재 기본 동작에 가장 가까운 낮은 색채/보다 선형적인 기준 profile로 먼저 보정
- `Rev A`: input/output drive와 harmonic profile을 별도 보정하고, 더 이른 distortion onset을 반영
- `AE`: 2:1과 10 ms SLO attack이 실제 레퍼런스에서 확인될 때 별도 profile로 추가

UI의 blue-stripe 패널은 외관 참고일 뿐, 현재 오디오 모델이 Rev A라는 뜻으로 사용하지 않는다.

### Phase U3 — detector와 All Button 정밀화

현재 단일 1차 envelope를 다음 상태로 확장한다.

- attack: ratio/profile별 실제 도달 시간 보정
- release: fast release, slow release, compression dwell/transition 상태
- All Button: 고정 `16:1` 대신 reference sweep에서 얻은 유효 ratio 범위와 bias/drive 변화를 profile로 반영
- 초기 transient: All Button에서 나타나는 attack lag와 저주파 IMD를 별도 측정

All Button은 GR 숫자만 바꾸는 분기문으로 끝내지 않는다. 다만 첫 단계에서 랜덤 변동을 넣지 않고, 반복 렌더에서 재현 가능한 deterministic profile로 만든다.

### Phase U4 — 선택적 현대 기능

핵심 UAD 음색이 맞은 뒤에만 다음 기능을 추가한다.

- Sidechain tilt filter
- Headroom/reference level
- Ratio 버튼 조합과 “no ratio / color box” 상태
- A/E의 Attack OFF color mode
- meter function 확장

이 기능들은 핵심 모델과 별도 파라미터로 유지하고, 기존 preset/state 인덱스를 보존한다.

## 품질 게이트

초기 UAD 캡처 전에는 숫자 목표를 확정하지 않는다. 첫 baseline 이후 다음 초안 기준을 고정한다.

- static GR/transfer: gain-match 후 샘플 지점별 오차 목표를 정하고, profile별로 기록
- timing: attack와 release의 fast/slow/transition fit을 하나의 평균 release 수치로 축약하지 않음
- tone: fundamental level, THD, harmonic vector를 각각 비교
- aliasing: 현재 2x 기준 `-71.9 dBc`보다 악화되지 않음
- HF preservation: UAD 비교용과 순수 quality regression용을 분리하고, anti-alias stage가 고역을 깎아 오차를 숨기지 않도록 확인
- Mix=0: 입력/출력/All Button/Revision 전환 상태에서도 비트 정확한 dry 보장
- real-time: process 중 allocation, lock, file I/O 없음; parameter/state 변경은 click test로 확인

검증 계층은 다음 순서를 유지한다.

1. `dsp-tests/run-all.sh`
2. `soundcraft` deterministic render와 분석
3. pluginval strictness 10 및 AU `auval`
4. REAPER 실제 로드·자동화·리콜·렌더
5. Ableton Live 실제 로드·자동화·리콜·렌더
6. 레벨 매칭된 UAD/ii76 blind A/B 청취

앞 단계의 통과를 뒤 단계의 증거로 사용하지 않는다. UAD와의 수치 차이가 줄어도 DAW 로드와 청취가 자동으로 통과한 것으로 기록하지 않는다.

## 다음 구현 단위

1. UAD/ii76 control snapshot과 fixture를 저장하는 `soundcraft` 비교 manifest 추가
2. UAD generic reference의 static/drive/timing 캡처 실행
3. 현재 ii76의 동일 fixture 캡처와 차이 리포트 생성
4. 가장 큰 차이가 확인된 input/output color stage부터 수정
5. 매 수정마다 기존 `dsp-tests`, alias, latency, Mix=0 회귀 게이트 재실행

## 현재 구현 결과

- U1: input amplifier / FET gain cell / output amplifier 구조를 분리했고,
  post-U1 UAD fixture는 7/7 통과했다. hot-level THD와 alias residual은 아직
  큰 차이가 있어 계수 보정 게이트가 남아 있다.
- U2: 기존 파라미터 뒤에 `Revision`을 추가했다. Rev E는 U1 값을 보존하고
  Rev A는 provisional higher-color profile로 독립 드라이브를 사용한다. 설치된
  UADx generic reference에는 Rev A/E 선택 파라미터가 없어 revision별 수치
  캘리브레이션은 외부 reference capture가 필요하다.
- U3: 짧은 burst와 sustained compression을 구분하는 deterministic release
  transition 및 All Button fast/slow 범위를 추가했다. timing fixture와 전체
  DSP 회귀 게이트가 통과했다.
- U4: `Color Box`, `Headroom`, `SidechainTilt`를 UAD core와 분리된 modern
  extension으로 추가했다. Color Box의 no-GR/color/dry 계약과 전체 로더 게이트가
  통과했다.

각 결과의 binary/host SHA-256과 run ID는 `quality/uad-1176/` 아래의
`U1-RESULTS.md`, `U3-RESULTS.md`, `U4-RESULTS.md`에 기록한다. REAPER와
Ableton Live 로드 결과는 `DAW-HOST-RESULTS.md`에 따로 기록한다.

이 순서에서는 reference 데이터가 없는 계수를 먼저 고정하지 않는다. UAD 플러그인의 동작을 닮았다는 판단은 코드 구조나 CPU 비용이 아니라, 동일 조건의 렌더·스펙트럼·시간응답·청취 결과로만 판정한다.

## 참고

- Universal Audio: [UA 1176 Classic Limiter Collection Manual](https://help.uaudio.com/hc/en-us/articles/4419447352980-UA-1176-Classic-Limiter-Collection-Manual)
- 현재 ii76 기준 문서: [`ROADMAP.md`](../ROADMAP.md)
- 공용 품질 측정 규칙: `/Users/sungha/Documents/Codex/audio-knowledge/sound-craft/README.md`
