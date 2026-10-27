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

## 2026-09-30 오버샘플링 등급 재측정 (수정본)

오버샘플링 등급 전환을 오프라인으로 재측정했다. 이 절은 같은 날 먼저 기록한 내용을
대체한다. 먼저 쓴 판정 세 개가 측정 오류였고, 아래 값으로 교체한다.

| 항목 | 측정 결과 | 판정 |
| --- | --- | --- |
| 2x 왕복 지연 | 2x wet vs 1x wet best lag = 35 samples (잔차 `-32.53 dB`) | 계약과 일치 |
| dry 지연 정렬 | Mix=0 출력 = 입력을 35 지연, 잔차 `-inf dB`(비트 정확) | 정확 |
| dry/wet 상호 정렬 | Mix=0.5 = `0.5*입력(35지연) + 0.5*wet`, 잔차 `-151.27 dB` | 정확. dry와 wet은 35로 맞음 |
| 2x ↔ 1x 전환 클릭 | 양방향 모두 전환 지점 최대 샘플 점프 = 기준선 대비 `1.0x`, 전환 후 차이 `0.000000` | 클릭 없음. 186x 수치는 폐기 |
| 등급 steady state 차이 | 1 kHz는 `-294 dB`(비트 동일), 7 kHz는 최대 `1.98`, 15 kHz는 `2.05` | 1 kHz에서만 겉보기 동일 |
| `prepare()` 위생 | 스트림 중간에 `prepare()` 호출 후 첫 256샘플 peak = `0.00000000` | 이전 dry 라인 누출 없음 |

먼저 기록한 "2x wet가 첫 샘플 4부터 출력되어 지연이 없다"는 판정은 오측이다. 비영 샘플
탐색 임계값 `1e-9`가 half-band FIR의 잔류 테이퍼를 잡은 것이고, 실제 wet 지연은 35다.
"35샘플 정렬 후 잔차 0.0015로 위상 일치"도 wet 대 wet가 아닌 잘못된 비교였다.

`mActiveQuality`가 `prepare()`에서 목표 등급과 동기화되지 않는 것은 여전히 코드 smell이다.
다만 이 비대칭이 만드는 `resetDspState()` 호출 차이는 위 표의 dry/wet 정렬과 클릭 측정에서
**청각적 아티팩트로 나타나지 않았다.** 따라서 아래 U5.1은 결함 수정이 아니라 방어적
일관성 작업으로 기록한다.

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
2. 20 µs–800 µs attack, 124 ms–2.171 s release(tau) 범위를 사용한다. 실제 시간은 ratio와 모델에 따라 달라진다.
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

아래 번호는 U1~U5 / U5.1~U5.3 같은 구현 단계 번호와 별개인 "증거 순서"
목록이다. 두 번호 체계가 겹쳐 보이지 않도록 아래 4번은 U5.3 청취 게이트의
호스트 측 준비 단계이고, 실제 청취 판정은 U5.3에서만 한다.

1. `dsp-tests/run-all.sh`
2. `soundcraft` deterministic render와 분석
3. pluginval strictness 10 및 AU `auval`
4. Ableton Live 실제 로드·자동화·리콜·렌더
5. 레벨 매칭된 UAD/ii76 blind A/B 청취

호스트 로드 게이트는 Ableton Live 하나다. 2026-09-22에 REAPER에서 실행한
기존 로드 기록은 `quality/uad-1176/DAW-HOST-RESULTS.md`에 당시 결과로
보존돼 있으며, 이후의 Live 로드 증거로 대체하거나 재사용하지 않는다.

앞 단계의 통과를 뒤 단계의 증거로 사용하지 않는다. UAD와의 수치 차이가 줄어도 DAW 로드와 청취가 자동으로 통과한 것으로 기록하지 않는다.

## Phase U5 — 오버샘플링 등급 경계 일관성

2026-09-30 재측정 결과, 클릭은 재현되지 않았고 dry/wet 정렬도 정확했다. 따라서 U5는
"결함 수정"이 아니라 검증된 계약을 코드와 테스트로 고정하는 방어적 작업이다. 아래
U5.3 청취 게이트만 실제 음질 개선의 판정 근거가 된다.

### U5.1 prepare()와 mActiveQuality 대칭화 (명료성 변경, 결함 아님)

prepare()에서 mActiveQuality를 targetSatQuality에 맞춰 두는 한 줄을 추가했다. 목표와
어긋나면 첫 process()가 등급 변경으로 오인해 resetDspState()를 한 번 더 호출하는데,
prepare()가 이미 전체 상태를 초기화하므로 오디오 결과는 같다.

**이 항목은 처음 적힌 "시작 경계 결함"이 오측이었음을 확인한 결과다.** 아래 회귀 테스트의
start path 두 항목은 이 줄이 없어도 0.000e+00으로 통과한다. 즉 이 비대칭은 측정 가능한
청각 아티팩트를 만들지 않는다. 코드는 의도 명확성을 위해 남기되 결함 수정이 아니다.

추가한 테스트(fet1176_quality_boundary_test.cpp)가 실제로 고정한 계약:
- 2x 왕복 지연 35 샘플, getLatencySamples() 보고값과 오디오 일치
- dry가 35 샘플 비트 정확히 지연됨(잔차 -300 dB)
- Mix=0.5 = 0.5*지연 입력 + 0.5*wet, 잔차 -181 dB로 위상 정합
- 등급 전환 시 클릭 없음(전환 지점 점프가 기준선 대비 0.13x)
- 스트림 중간 prepare()에서 이전 dry 라인 누출 없음

테스트 신호는 광대역(120 Hz + 1 kHz + 7 kHz + 13 kHz)이다. 1 kHz 단독 톤으로는 두 등급이
-294 dB로 비트 동일해 아무것도 검증되지 않는다는 점이 이번 작업에서 확인됐다.

### U5.2 등급 경계 회귀 테스트 (구현됨)

dsp-tests/fet1176_quality_boundary_test.cpp를 추가했다. 앞선 두 차례 시도는 무효였다.
첫 시도는 결함을 재현하지 못했고, 두 번째는 자기 매개변수를 무시했다. 이번 테스트는
앞서 잘못 쓰였던 조건을 모두 반영한다.

- 광대역 신호 사용(1 kHz 단독으로는 두 등급이 -294 dB로 동일해 검증 불가)
- 실제 등급 전환 분기 태움(setSatQuality를 prepare 이후 호출해 2x -> 1x 수행)
- 포화 경로 발동 조건 유지(Input +12 dB, kInputAmpStartDb = +6)
- 전환 없는 동일 조건 렌더를 기준선으로 삼아 비율 판정

앞선 계획서에 적힌 "1x로 시작 후 2x로 전환" 조건은 삭제했다. 이 조건은 두 렌더가 서로
다른 등급을 타므로 출력 차이를 만들 수 없고, 차이 나는 것은 버그가 아니라 1x와 2x라는
두 필터 자체의 응답 차이이기 때문이다. 현재 테스트는 같은 등급 안에서 호스트 호출 순서
(OnParamChange -> prepareToPlay vs prepareToPlay -> OnParamChange)의 일관성을 검증한다.

### U5.3 레벨 매칭 블라인드 A/B 청취 게이트

U1~U4의 수치 개선이 실제 음색 개선으로 이어졌는지를 판정하는 마지막 게이트다. Ableton Live에서
동일 입력·동일 control position으로 UAD와 ii76를 렌더하고, 출력 RMS를 맞춘 뒤 파일명을
/blind로 무작위 배정해 청취한다.

- 비교 항목: 스펙트럼(1·2·3차 배음), HF 잔존(aliasing 체감), transient 펀치, 리LEASE 감각
- 판정 기준: preference가 한쪽으로 3회 이상 집중되어야 "개선"으로 기록한다
- 현재 수치 격차: 평균 abs THD 0.0429%, h2 최대 3.84 dB(hot_all), h3 최대 6.78 dB
- UAD 재렌더는 신규 호스트의 0 dBFS fail-closed 정책으로 차단된 상태이므로, 기존 캐시
  캡처와 비트 재현된 ii76 렌더를 비교한 값임을 함께 기록한다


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
`U1-RESULTS.md`, `U3-RESULTS.md`, `U4-RESULTS.md`에 기록한다. Ableton Live
로드 결과는 `DAW-HOST-RESULTS.md`에 따로 기록한다.

이 순서에서는 reference 데이터가 없는 계수를 먼저 고정하지 않는다. UAD 플러그인의 동작을 닮았다는 판단은 코드 구조나 CPU 비용이 아니라, 동일 조건의 렌더·스펙트럼·시간응답·청취 결과로만 판정한다.

## 참고

- Universal Audio: [UA 1176 Classic Limiter Collection Manual](https://help.uaudio.com/hc/en-us/articles/4419447352980-UA-1176-Classic-Limiter-Collection-Manual)
- 현재 ii76 기준 문서: [`ROADMAP.md`](../ROADMAP.md)
- 공용 품질 측정 규칙: `/Users/sungha/Documents/Codex/audio-knowledge/sound-craft/README.md`
