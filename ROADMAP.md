# 1176-style FET Compressor VST3 — 구현 로드맵

> 근거 문서: `Engineering the 1176_ A Blueprint for a Circuit-Accurate VST3 Emulator on macOS.pdf`
> 현재 상태: Phase 1–7 핵심 DSP·UI·pluginval/auval 검증 구현 완료(`plugin/Ee1176/`, `dsp-tests/`). 실측 보정과 DAW 청취 검증만 남음.

## 0. 전제 결정 사항 (착수 전 확정 필요)

- **모델링 전략**: MNA 기반 WDF(최고 정확도, 고난도) 대신 **비헤이비어럴 모델**(Erick Tarr 'Hack Audio' 방식 + saturation curve)로 1차 착수. WDF는 Phase 5 이후 선택적 고도화 항목으로 분리.
- **프레임워크**: ~~JUCE~~ → **iPlug2**로 전환 확정. VST3 SDK는 iPlug2가 서드파티로 벤더링하는 버전을 그대로 사용.
- **타깃 포맷**: VST3 단독 우선 (AU/AAX는 iPlug2 프로젝트 템플릿 설정만 열어두고 뒤로 미룸).
- **타깃 아키텍처**: 릴리스 빌드는 Universal Binary (x86_64 + arm64), 로컬 빌드는 네이티브(arm64). 릴리스 빌드에서만 `-DCMAKE_OSX_ARCHITECTURES="x86_64;arm64"`를 넘긴다 (2026-11-18 변경).
- **하드웨어 리비전**: 1차 릴리스는 단일 리비전(Blackface/Rev E 특성, 상대적으로 선형)만 구현. Rev A(Bluestripe) 및 All-Buttons-In 왜곡 프로파일은 Phase 3에서 스위처블 옵션으로 추가.

### 0.1 실시간 오디오 스레드 안전 원칙 (모든 Phase에 공통 적용)

프로젝트 전반에서 아래 3대 원칙을 강제한다. 위반 시 크래클/팝/드롭아웃 직결이므로 코드 리뷰 체크리스트에 포함한다.

1. **오디오 스레드 내 동적 할당 금지**: `new`/`malloc`/`std::vector::push_back` 등은 `OnReset()`(=`prepareToPlay` 대응)에서 사전 할당. `ProcessBlock()` 내부는 순수 연산만.
2. **락(Mutex) 금지, atomic/lock-free만 사용**: GUI ↔ 오디오 스레드 파라미터 전달은 `std::atomic<float>`(단순 스칼라) 또는 lock-free 링버퍼(구조화된 메시지)로만 수행.
3. **지퍼 노이즈 방지 스무딩 필수**: 모든 사용자 파라미터(Gain, Attack/Release 시정수, Ratio 전환 등)는 목표값을 즉시 대입하지 않고 1차 IIR 스무더(`α = 1 - exp(-1/(fs·t_smooth))`)로 샘플 단위 보간한다.

→ Phase 1의 `StereoGainProcessor` 참조 구현이 이 3원칙의 기준 패턴이며, Phase 2 이후 모든 DSP 모듈(Attack/Release 계수, Ratio 전환, Mix 등)에 동일 패턴을 재사용한다.

## Phase 1 — 프로젝트 골격 (iPlug2 + CMake/Xcode + VST3 SDK)

**목표**: 빌드 가능한 스테레오 게인 플러그인 (지퍼 노이즈 없는 패스스루 + 게인)

**상태: 대부분 완료 — 실제 VST3 바이너리 빌드/설치 확인됨 (2026-08-26)**

- [x] iPlug2 저장소 clone (`iPlug2/`, shallow clone) — `Dependencies/IPlug/download-vst3-sdk.sh`로 VST3 SDK 확보
- [x] `Examples/duplicate.py IPlugEffect EonGain EonAudio <path>`로 프로젝트 골격 생성 → `plugin/EonGain/`
- [x] `config.h`: `PLUG_UNIQUE_ID 'Ee76'`, `PLUG_MFR_ID 'EonA'`, `PLUG_CHANNEL_IO "1-1 2-2"` 확정
- [x] `EonGain.h`/`.cpp` + `StereoGainProcessor.hpp` 통합 완료:
  - 파라미터: `kGain`(-96~+12dB) `InitGain(...)`
  - DSP 코어(`StereoGainProcessor`)는 별도 헤더로 분리, atomic 파라미터 전달 + 1차 IIR 스무딩(지퍼 노이즈 방지) — 샘플 타입에 대해 템플릿화하여 `iplug::sample`(float/double 가변) 대응
  - `OnReset()`→`prepare()`, `OnParamChange()`→`setGainDb()`, `ProcessBlock()`→`process()` 위임
- [x] CMake(Ninja) 빌드 성공, `EonGain.vst3`가 `~/Library/Audio/Plug-Ins/VST3/`에 자동 설치됨
- [x] **iPlug2 자체 버그 발견/패치**: `Scripts/cmake/{FindiPlug2,APP,AUv3iOS}.cmake`의 `-include ${IPLUG_DIR}/IPlugOBJCPrefix.pch` 플래그가 `SHELL:`/`COMPILE_FLAGS` 컨텍스트에서 따옴표 없이 넘어가, 경로에 공백이 있으면(`.../EON LLM wiki/...`) 토큰이 깨져 컴파일 실패 → 경로를 큰따옴표로 감싸도록 로컬 패치
- [x] **Universal Binary 릴리스 빌드** — 릴리스 빌드에서 `-DCMAKE_OSX_ARCHITECTURES="x86_64;arm64"`를 넘겨 생성하고 `lipo -info`로 확인한다. 2026-11-18부터 로컬 기본값은 네이티브(arm64)라 빌드 시간이 절반이다.
- [x] **Git 저장소 분리 완료** — `ii76/` 하위에 별도 `git init` (홈 디렉토리 저장소와 무관), `iPlug2/`는 `.gitignore`로 제외하고 `scripts/setup-iplug2.sh` + `patches/iplug2-space-in-path-fix.patch`로 재현 가능하게 구성
- [x] **로드 테스트 완료 (pluginval)** — `EonGain.vst3`, `Ee1176.vst3` 둘 다 strictness-level 5(오디오 처리/자동화/스테이트/버스 구성, 샘플레이트 44.1k·48k·96k × 블록 64~1024 전 조합) 및 `Ee1176`은 level 10(파라미터 퍼징 포함)까지 SUCCESS. 실제 DAW 청취 검증(Logic 등)은 여전히 미실시 — 자동화 도구로는 크래시/스레드 안전성/버스 협상까지만 확인 가능
  - Steinberg VST3 SDK의 공식 `validator` 툴은 시도했으나 `Dependencies/IPlug/VST3_SDK/public.sdk/samples/vst-hosting`가 서브모듈 체크아웃에 존재하지 않아 빌드 불가(업스트림 구조 확인 필요) — pluginval로 대체
  - 검증 중 공유 폴더(`~/Library/Audio/Plug-Ins/VST3/`)에서 우리가 만들지 않은 `EE-1073.vst3`/`EE-1176.vst3`(JUCE 빌드, `moduleinfo.json` 존재)를 발견 — 다른 세션/작업의 산물로 추정, 손대지 않고 그대로 둠

**완료 기준**: DAW(Logic 등)에 로드되고, Gain 노브를 움직여도 지퍼 노이즈 없이 스무딩되며 오디오가 통과하는 바이너리 산출 — *빌드·자동설치까지 확인, DAW 로드 검증은 남음*

## Phase 2 — 코어 DSP: 비헤이비어럴 1176 모델

**목표**: 정확한 게인 리덕션 곡선 + 프로그램-디펜던트 어택/릴리즈

**상태: 1차 구현 + 오프라인 검증 완료 (2026-08-26)** — `plugin/Ee1176/`에 별도 iPlug2 프로젝트로 구현 (Phase 1의 `EonGain`은 검증용 레퍼런스로 그대로 유지)

- [x] Envelope detector(`FET1176Processor::process()`): `α = 1-exp(-1/(fs·tr))` 1차 IIR, 레벨 상승 시 attack, 하강 시 release 계수로 전환
  - Attack은 800µs–20µs 선형 보간, Release는 τ=2.171s·exp(-2.862n²)(2171ms→124ms) 지수 제곱 법칙. 0=가장 느림, 1=가장 빠름이 "시계방향=빠름"과 일치해 별도 반전 로직 불필요(`Ee1176.cpp`의 `NormToAttackSec`/`NormToReleaseSec`). Release 법칙 근거는 `quality/reference-1176/timing-law-20261027.json`
  - Release는 2단이다. 0.05–1s dwell 램프가 고속 단 비중을 정하고(짧은 압축일수록 빠름), 1s 이상은 노브 τ×1.07로 고정, 그 뒤는 프로그램 바이어스 램프가 늦춘다. 두 효과 크기는 노브가 빠를수록 커진다. UADx hold 스윕과 비율 6.4% 이내 일치(`quality/reference-1176/release-dwell-adopt-target-20261118.json`)
- [x] 정적 특성 곡선(threshold/ratio) 구현 — 하드 니, `overDb * (1 - 1/ratio)`
- [x] Input 노브 = 임계값 대비 드라이브, Output 노브 = 메이크업 게인 (각각 atomic + 5ms 스무딩으로 지퍼 노이즈 방지)
- [x] Ratio별 임계값 오프셋 테이블 반영 (4:1 기준 -24dBFS, 8/12/20:1로 갈수록 +3/+5/+7dB) — **단, 오프셋 수치 자체는 미검증 근사치**, 실측 보정 전까지는 정성적 경향만 반영
- [x] 오프라인 검증 프로그램(`dsp-tests/fet1176_timing_test.cpp`, iPlug2 불필요, 단독 컴파일) — 전체 통과:
  - 순수 엔벨로프 시정수: attack 1~3%, release 0~0.1% 오차로 `α` 공식 정확성 확인
  - 정상상태 GR: 4/8/12/20:1 전 구간 이론값과 0.0% 오차
- [x] THD 목표치(≤0.5% @ 1.1s release) 대비 스팟 체크 완료(`dsp-tests/fet1176_thd_test.cpp`) — **수치는 통과했지만 그 이유가 중요함**:
  - 1kHz 톤, Ratio 4:1, 임계값+15dB 드라이브, Release 1.1s 조건에서 측정 THD = **0.013%** (스펙 0.5% 대비 여유 있게 통과)
  - 그러나 이건 "실제 1176처럼 잘 만들었다"가 아니라 **"FET 비선형 전달함수가 아직 구현되지 않았다"**는 뜻이다 — 현재 모델은 정적 threshold/ratio 곡선으로 계산한 게인을 신호에 곱하기만 할 뿐 파형 자체를 왜곡하지 않으므로, 수학적으로 THD가 거의 0%에 수렴하는 게 당연함(선형 게인 곱셈은 배음을 만들지 않는다). 실제 하드웨어는 FET 자체의 비선형성으로 상당한(때로 %대) THD를 만들고, 그 캐릭터가 1176 사운드의 핵심이다.
  - All-Buttons-In 모드(tanh soft-clip 적용)는 같은 조건에서 0.042% — 의도적으로 추가한 배음이 정상적으로 측정됨(검증 성공)
  - **결론**: THD 스펙 자체는 "통과"했지만, 이는 Phase 2의 남은 항목("FET 게인 리덕션 요소를 전압 제어 가변 저항으로 모델링 → 비선형 전달 함수 구현")이 여전히 미해결이라는 정량적 증거로 재해석해야 함 — 아래 항목으로 이월
- [x] **FET 비선형 전달함수(saturation) 구현 완료 (2026-08-26)** — `FET1176Processor::process()`에 GR(dB) 크기에 비례해 `tanh` 새츄레이션을 블렌드하는 스테이지 추가 (`saturationMix = min(grDb/20, 1.0)`, GR=0dB면 클린·GR이 커질수록 배음 증가). All-Buttons-In은 최소 블렌드 비중 +0.6을 더해 회로 재구성으로 인한 상시 왜곡을 근사
- [x] **THD 역설 해결 (2026-08-26)** — All-Buttons-In THD가 정상 모드보다 *낮게* 나오던 문제의 원인은 **새츄레이션 적용 순서**였다. GR 감쇠를 적용한 *뒤*에 tanh를 걸고 있어서, 압축이 셀수록 진폭이 작아져 tanh의 거의 선형인 구간으로 밀려났던 것(= 압축을 세게 걸수록 왜곡이 줄어드는 물리적으로 틀린 동작). 감쇠 *전*의 driven 신호에 걸도록 순서를 바로잡아 해결 — 실제 FET도 감쇠된 출력이 아니라 통과 중인 신호를 왜곡하므로 물리적으로도 이쪽이 맞다
  - 순서 수정 후 THD가 정상 4.0% / All-Buttons 5.5%로 관계는 정상화됐으나 스펙(0.5%)을 크게 초과 → 드라이브 상수를 2.5→**0.8**로 스윕해 보정
  - 최종: 정상 모드 **0.397%**(스펙 충족), All-Buttons-In **0.661%**(정상 모드보다 높음 = 의도대로). 회귀 방지를 위해 두 조건 모두 테스트에서 자동 판정(exit code)하도록 추가
  - 드라이브 상수 0.8은 "정상 모드를 0.5% 스펙에 맞춘" 값일 뿐 실측 기반이 아님 — 아래 항목으로 이월
- [ ] 실제 하드웨어/UAD 레퍼런스 대비 임계값 오프셋·GR 곡선·saturation 드라이브 상수 보정 (현재 값은 모두 정성적 근사이거나 스펙에 역산해 맞춘 값)

**개발 중 발견한 버그 2건 (수정 완료)**:
1. **DSP 설계 결함**: 엔벨로프 팔로워와 GR 팔로워를 동일 시정수로 이중 스무딩(2차 캐스케이드)하고 있어, 명목 어택/릴리즈 값보다 실제 반응이 3~4배 느렸음 → GR을 스무딩된 엔벨로프에서 직접 계산하도록 단순화(단일 스무딩 단계로 통합)
2. **테스트 하네스 버그**: preroll 루프에서 입력 버퍼 변수를 루프 밖에서 한 번만 초기화 — `process()`가 in-place로 출력을 덮어쓰므로, GR이 걸리는 순간부터 감쇠된 이전 출력이 다음 반복의 입력으로 재사용되어 결과가 왜곡됨(임계값 아래 레벨에서는 GR=0이라 드러나지 않다가, 임계값 위 레벨에서만 나타나는 재현하기 까다로운 버그였음)

**완료 기준**: 알려진 1176 스펙(어택/릴리즈 시간, GR 곡선)과 오차 허용범위 내 일치 — *시정수·정상상태 곡선·THD 스팟체크(FET saturation 포함)까지 완료, 실제 하드웨어 대비 임계값·드라이브 상수 정밀 보정만 남음*

### Phase 2.5 — UI 재설계: 실물 1176 랙 패널 (2026-08-26, 사용자 제공 UA 1176LN 참고 이미지 기반)

**목표**: 제네릭 5-노브 그리드 대신 실물 하드웨어 배치를 재현

- [x] `config.h` 창 크기를 정사각형(600×600)에서 랙 유닛 비율(980×260, 2U 랙 형태)로 변경
- [x] 레이아웃: INPUT/OUTPUT 큰 노브 → ATTACK/RELEASE 작은 노브(세로 배치) → RATIO 4버튼 → 아날로그 GR 미터 순, 좌우 랙 이어(스크류 포함) 장식
- [x] 다크 메탈 톤 `IVStyle`(브러시드 메탈 그라디언트 배경, 눈금 링을 각 노브에 `ILambdaControl`로 정적 드로잉)
- [x] RATIO 셀렉터: 처음에 `IVRadioButtonControl`(닷+라벨 스타일)로 구현했다가 좁은 폭에서 텍스트가 잘리는 문제 발견 → 실물처럼 "큰 사각 버튼 안에 텍스트 중앙 정렬"이 되는 `IVTabSwitchControl`로 교체해 해결
- [x] `GRMeterControl`(커스텀 `IControl`) — `ISender<1>`로 오디오 스레드의 GR(dB)을 락프리로 UI에 전달, 크림색 아날로그 VU 페이스에 바늘로 표시
- [x] Standalone app 빌드 후 실제 스크린샷으로 시각 검증 + 노브 드래그·RATIO 클릭 인터랙션 확인
- [x] pluginval level 6(퍼징 포함) 재검증 — SUCCESS, UI 변경으로 인한 크래시 없음

**완료 기준**: 실물 1176 패널 구조(큰 INPUT/OUTPUT 노브 + 작은 ATTACK/RELEASE + RATIO 버튼 + GR 미터)를 재현하고, 인터랙션·검증 모두 통과 — *완료*

## Phase 3 — All-Buttons-In('British') 모드 + 리비전 스위치

**목표**: 단순 5번째 비율이 아닌, 회로 전체 상태 전환 로직

**상태: 1차 근사 구현 완료 (2026-08-26, 사용자 요청으로 UI Shift+클릭 트리거와 함께 조기 착수)**

- [x] `FET1176Processor::setAllButtonsIn(bool)` — 전용 상태 플래그(atomic bool), ratio/threshold 계산과 별개로 독립 on/off
- [x] All-Buttons-In 진입 시(1차 근사):
  - 유효 비율을 고정값 16:1로 강제(문서상 "12:1~20:1 사이 불안정한 값" 근사 — 실제로는 튀는 값이지 고정값이 아니므로 추후 랜덤/프로그램-디펜던트 변동 추가 여지 있음)
  - 임계값을 6dB 낮춰 더 쉽게 걸리도록(바이어스 시프트의 거친 근사)
  - 배음 증가는 공용 FET saturation 스테이지에서 처리(`saturationMix`에 +0.6 가산) — 최초엔 All-Buttons 전용 tanh 클립이었으나 Phase 2의 FET saturation 구현 시 하나로 통합
  - **미구현**: 저주파 왜곡 강조, "reverse look-ahead" 지연 특성, 정교한 바이어스 포인트 모델링 — 모두 근사치이며 스펙트럴 분석 기반 보정 필요
- [x] UI 트리거: RATIO 버튼 열에서 **Shift+클릭**으로 토글 (`AllButtonsTabSwitchControl`, `Ee1176.cpp`) — 실물 하드웨어의 "4버튼 동시 누름"을 흉내내어 활성화 시 4개 버튼 전부 눌림 상태로 오버레이 표시. 일반 클릭은 기존 ratio 단일 선택 동작 그대로 유지(로직상 독립적)
- [x] Standalone app에서 Shift+클릭 시 4버튼 전부 하이라이트되는 것 시각 확인, pluginval level 6 재검증 SUCCESS
- [x] Rev A("Bluestripe") vs Rev E("Blackface") 왜곡 프로파일 스위치 파라미터 — `Revision`을 기존 파라미터 뒤에 추가. Rev A 계수는 UAD revision별 캡처 전 provisional
- [x] 참고용 오픈소스 아키텍처 리뷰 (2026-10-10) — 이식할 변경 없음.
  ZeroComp(Jun-Murakami): 비대칭 바이어스 tanh(짝수 고조파용) + dB 도메인
  엔벨로프 + soft-knee 2차 정적 곡선 + Opto 듀얼 엔벨로프 — 우리의
  odd/even 분리 경로와 동일 의도의 더 단순한 근사라, 이미 실측 보정된
  현재 모델을 교체할 이유 없음. CCMKI(bansky0): LevelDetector →
  GainComputer → Gain의 표준 피드포워드 토폴로지, 1176 특화 비선형 없음.
  두 프로젝트 모두 참조 계수 대신 실측 UAD 데이터로 보정한 현 방식이 우위.
- [x] 50Hz 사인파 스펙트럴 분석으로 문서 기술 왜곡 패턴과 비교 검증 (2026-10-09,
  dsp-tests/fet1176_allbuttons_50hz_test) — all-buttons 모드가 정상 모드보다
  THD를 높이는 방향(+4dB: 1.42% vs 1.25%, +16dB: 4.49% vs 4.32%) 확인.
  h3가 지배적이며(+16dB에서 -27.5 dBc), hot 입력에서 짝수 고조파(h2/h4)는
  오히려 억제되는 패턴을 기록. 문서의 정량 값과의 절대 일치가 아닌
  "왜곡 증가 방향" 게이트이므로 하드웨어 실측 보정은 여전히 이월.

**완료 기준**: All-Buttons-In 모드에서 50Hz 사인파에 대해 문서에 기술된 왜곡 증가 패턴 재현, 스펙트럴 분석으로 확인 — *온/오프 토글과 1차 근사 사운드 변화는 동작하나, 스펙트럴 검증과 리비전 스위치는 남음*

## Phase 4 — 모던 기능: Wet/Dry Mix + 레이턴시 보정

**목표**: 패러렐 컴프레션 워크플로우 지원

**상태: 완료 (2026-08-26)**

- [x] 듀얼 패스 라우팅 — 별도 dry 버퍼 없이 구현. `process()`가 in-place지만 블렌드 시점에 `buffer[c][i]`가 아직 덮어쓰기 전이라 원본 dry 샘플이 그대로 남아 있어, 추가 할당 없이(0.1절 원칙 준수) dry/wet을 모두 확보할 수 있다
- [x] `kParamMix` 파라미터(0~100%, 기본 100%) + `FET1176Processor::setMix()` — atomic 전달 + 5ms 스무딩으로 노브 조작 시 지퍼 노이즈 방지
  - 테이퍼는 로그가 아닌 **선형**을 채택: 원안의 로그 테이퍼는 dry/wet 상관관계가 높은 병렬 컴프레션에서 중간 구간이 급격하게 느껴지기 쉽고, 선형이 `Mix=50%`에서 정확히 산술 평균이 되어 테스트로 검증하기도 명확하다
- [x] Input/Output 게인을 **wet 경로 전용**으로 적용(UAD 방식) — Mix를 줄였을 때 dry가 Input 드라이브만큼 커지는 부작용 없음. `Mix=0%`가 Input+20dB/Output-10dB 상태에서도 비트-정확한 바이패스임을 테스트로 확인
- [x] 레이턴시: `OnReset()`에서 `SetLatency(0)` 명시 호출. 룩어헤드/오버샘플링이 없어 dry/wet이 샘플 단위로 정렬되므로 0이 정확한 값이며, `Mix=50%`가 dry/wet 선형 보간과 오차 0.000e+00으로 일치하는 것이 그 근거. pluginval도 `Reported latency: 0` 확인
- [x] 검증(`dsp-tests/fet1176_mix_test.cpp`) 4개 항목 전체 통과: Mix=0% 비트-정확 바이패스 / Mix=100% 순수 wet(dry 누출 없음) / Mix=50% 선형 보간 일치 / All-Buttons-In 상태에서도 동일 동작
- [ ] (선택) 사이드체인 입력 추가 시 wet 경로 전용으로 라우팅 — 미착수

**완료 기준**: Mix 노브가 병렬 컴프레션으로 동작하고 호스트 레이턴시 보고가 정확함 — *완료*

**완료 기준**: Mix 노브를 0↔1로 움직여도 위상 어긋남(콤필터링) 없이 블렌드됨을 오실로스코프/상관관계 분석으로 확인

## Phase 5 — macOS 플랫폼 특화 안정화

**목표**: Apple Silicon에서 지터 없는 실시간 처리

**상태: 코드 감사 완료 (2026-08-26), 실기기 부하 테스트만 남음**

- [x] 실시간 오디오 스레드 할당/락/블로킹 호출 감사 (`ProcessBlock` + `FET1176Processor::process()` 전체 리뷰) — 위반 없음:
  - `ProcessBlock`은 스택 변수만 사용. `ISenderData<1>`는 `std::array` 기반 POD로 스택에 잡히고, `mGRSender.PushData()`는 미리 할당된 lock-free 큐(`IPlugQueue`)에 쓴다
  - `process()`는 in-place로 동작하며 임시 버퍼를 잡지 않는다. Wet/Dry 믹스도 별도 dry 버퍼 없이 구현(블렌드 시점에 원본 샘플이 아직 버퍼에 남아 있음)
- [x] 파라미터 전달 재점검 — 7개 파라미터(Input/Output/Attack/Release/Ratio/Mix/All-Buttons-In) 전부 `std::atomic` 경유. 미적용 항목 없음
- [x] **감사에서 실제 버그 2건 발견·수정**:
  1. **파라미터 전환 시 클릭(가청 결함)** — Ratio/All-Buttons-In 전환이 threshold와 ratio를 동시에 바꿔 `grDb`가 한 샘플 만에 점프했다. All-Buttons-In 토글 시 GR이 25dB→37dB로 튀어 **샘플 간 변화량이 평상시의 23배**. threshold/ratio도 5ms 스무딩을 태워 해결(0.47배로 감소). 어택/릴리즈 시정수에는 영향 없음 — 파라미터 고정 시 스무딩 값이 목표값과 같아져 계산식이 동일해지기 때문(타이밍 테스트로 확인)
     - Ratio 전환만 놓고 보면 스무딩 없이도 점프가 거의 없다: 비율이 오를 때 임계값도 함께 오르는 테이블 때문에 GR 변화가 상쇄되기 때문(4:1에서 25.08dB, 20:1에서 25.12dB). All-Buttons-In은 임계값을 *낮추면서* 비율을 올려 두 효과가 겹치는 게 차이
  2. **스무더의 denormal 진입 가능성** — 1차 IIR은 목표값에 지수적으로 수렴하며 잔차가 무한히 작아져 denormal 영역에 들어갈 수 있고, 일부 CPU에서 수십~수백 배 느려져 오디오 드롭아웃으로 이어진다. 잔차가 1e-20 미만이면 목표값으로 스냅하는 `smoothTowards()`로 통일해 방지
- [x] 회귀 방지 테스트 추가(`dsp-tests/fet1176_paramjump_test.cpp`) — 파라미터 전환 전후 샘플 간 최대 변화량을 baseline(사인파 자체의 기울기)과 비교. **테스트가 실제로 회귀를 잡는지 검증하기 위해 스무딩을 임시 제거해 FAIL이 나오는 것까지 확인**했다
  - 작성 중 테스트 자체의 결함 2건도 발견·수정: (1) 불연속이 발생하는 warmup↔측정 구간 *경계*를 diff에서 빠뜨림 (2) warmup 길이가 정확히 정수 주기라 전환 시점이 사인파의 0 교차점에 걸려, 게인이 아무리 튀어도 `0 x 무엇 = 0`이라 불연속이 드러나지 않음 → 1/4 주기를 더해 피크 근처에서 전환하도록 수정
- [x] 전역/정적 상태 없음 재확인 — `FET1176Processor`의 모든 상태는 인스턴스 멤버. `static constexpr` 상수와 순수 함수(`ratioThresholdDb` 등)만 static이라 멀티 인스턴스 안전
- [x] Universal binary 빌드 검증 — `lipo -info`로 x86_64+arm64 확인, pluginval level 10 SUCCESS (단, **Apple Silicon 상의 Rosetta 아닌 실제 Intel 하드웨어 로드 테스트는 미실시**)
- [ ] (리스크 수용 시) `os_workgroup_join_self` 비공식 API 워크그룹 조인 프로토타입 — 미착수(비공식 API라 리스크 대비 이득 재검토 필요)
- [ ] 실제 DAW에서 다중 인스턴스 + 고부하 크래클/팝 청취 테스트 — 미실시(자동 검증만으로는 확인 불가)

**완료 기준**: 여러 인스턴스 동시 로드 + 고부하 상황에서 크래클/팝 없음 (Intel, Apple Silicon 각각 확인) — *코드 레벨 감사와 자동 회귀 테스트는 완료, 실기기 청취 검증은 남음*

## Phase 6 — 검증, 서명/공증, 배포

**상태: 자동 검증 가능한 항목 완료 (2026-08-27), 서명·청취 검증은 외부 조건 대기**

- [x] **AU(Audio Unit) 포맷 빌드 + Apple 공식 `auval` 검증 통과** — `AU VALIDATION SUCCEEDED`
- [x] **템플릿 식별자 잔재 버그 발견·수정 (배포 블로커였음)** — `duplicate.py`가 `config.h`만 갱신하고 `resources/*.plist`는 손대지 않아, AU가 템플릿 기본값 `aufx Ipef Acme`로 등록되고 있었다. VST3는 `config.h`의 `PLUG_UNIQUE_ID`를 런타임에 쓰지만 **AU는 plist를 읽기 때문에** VST3 검증만으로는 드러나지 않았던 문제. 그대로 배포했다면 이름을 바꾸지 않은 다른 IPlugEffect 파생 플러그인과 AU 등록이 충돌했을 것
  - 전체 plist의 `Ipef`→`Ee11`, `Acme`→`EonA`, 저작권 문자열 `Copyright 2025 Acme Inc`→`Copyright 2026 Eon Audio` 수정
  - `config.h`의 AAX 식별자(`IEF1`/`IEA1`)와 `AAX_PLUG_MFR_STR "Acme"`, 그리고 게인 플러그인 시절 그대로였던 `CLAP_DESCRIPTION`도 함께 정리
  - 수정 후 `aufx Ee11 EonA`로 정상 등록 확인 (2026-10-27 이후 manufacturer는 `EEFL`)
- [x] **다중 인스턴스 동시 부하 테스트** — pluginval level 10(퍼징 포함)을 6개 프로세스 동시 + 랜덤 순서 2회 반복으로 실행, 전부 SUCCESS. 전역/정적 상태 없음(Phase 5)이 실제로도 확인됨
- [x] `~/Library/Audio/Plug-Ins/VST3/` 및 `~/Library/Audio/Plug-Ins/Components/` 설치 검증 — 빌드 시 자동 배포되고 호스트가 정상 인식
- [x] 서명/공증 스크립트 작성(`scripts/sign-and-notarize.sh`) — Developer ID 서명 + Hardened Runtime + timestamp → `ditto` zip → `notarytool submit --wait` → `stapler staple` → `spctl` 확인까지 자동화. 인증서가 없으면 제출 단계까지 가지 않고 즉시 명확한 오류를 내도록 사전 검사 포함(검증 완료)
- [ ] **Developer ID 서명 + 공증 실행 — 사용자 조치 필요(블로커)**. 현재 이 Mac에는 `Apple Development` 인증서만 있고 배포에 필요한 **`Developer ID Application` 인증서가 없다**. 이건 Apple Developer Program 유료 멤버십으로 발급받아야 하는 것이라 대신 처리할 수 없다. 발급 후 `SIGN_IDENTITY`/`NOTARY_PROFILE`을 설정하고 위 스크립트를 실행하면 된다
  - 현재 빌드는 ad-hoc(linker-signed) 상태 — 이 Mac에서는 동작하지만 다른 사람에게 배포하면 Gatekeeper에 막힌다
- [ ] UAD 1176 등 상용 레퍼런스와의 레벨 매칭 A/B 청취 테스트 — 미실시(청취/모니터링 증거 필요)
- [x] Ableton Live VST3 로드 확인 — 실제 호스트 장치·파라미터·레이턴시 표시 확인. DAW 청취 품질은 별도 게이트.
- [x] 사용자 매뉴얼 작성 — `docs/USER-MANUAL.md` (컨트롤·프리셋·확장 기능·
  알려진 제한 정리)
- [x] **팩토리 프리셋 8종 + UI 메뉴 구현** — `Init`, `Vocal Smooth`, `Vocal British Mode`, `Drum Bus Punch`, `Bass Tighten`, `Master Bus Glue`, `Parallel NY Drums`, `Fast Limiter`. VST3 `VST3_PRESET_LIST`를 활성화해 호스트 프로그램 목록에도 노출하고, UI의 `PRESETS` 메뉴에서 `RestorePreset()`으로 호출한다. All-Buttons-In은 정식 파라미터로 저장·복원되며 Shift+클릭 시각 상태도 함께 동기화된다.

## Phase 7 — eon_dsp 도입: 새츄레이션 anti-aliasing + 실시간 안전 (2026-09-22)

**목표**: 공용 DSP 코어 `eon_dsp`를 도입해 비선형 스테이지의 aliasing을 줄이고 실시간 안전성을 보강한다. 방식은 **측정으로 결정**했다 — "CPU를 더 쓰는 것 자체는 음질 결과가 아니다" 원칙에 따라 후보를 실제 수치로 비교한 뒤에만 채택했다.

### 7.1 벤더링

- `third_party/eon_dsp/Dsp/*.h` (11 헤더, 원본 그대로) + `REVISION`(`c8e71f3c826e43f574804ecf63edaea1f34120ad`) + `PROVENANCE.md`
- `plugin/Ee1176/CMakeLists.txt`: `eon::dsp` INTERFACE 타깃 + `IPLUG2_CXX_STANDARD 20` (`Dsp/Stages.h`가 `std::numbers`를 쓰므로 C++20 필수)
- `dsp-tests/run-all.sh`: `-std=c++20` + `-I ../third_party/eon_dsp`

### 7.2 후보 비교 (실측, 7 kHz 사인파 / 48 kHz / Mix 100%)

7 kHz 입력이면 비선형이 만든 고조파(4차 28k, 5차 35k…)가 Nyquist 24k를 넘어 접혀서 7 kHz의 배수가 아닌 1k/6k/13k/20k에 alias로 나타난다. 입력이 순수 사인파이므로 그 위치의 에너지는 전부 aliasing이다(순수 입력만 넣었을 때 바닥은 -287 dBc로 측정 방법 자체를 검증).

| 후보 | alias | 음색(기본파/THD) | 레이턴시 |
| --- | --- | --- | --- |
| 현재(베이스레이트 tanh) | -51.7 dBc (@0 dBFS 7 kHz) | 기준 | 0 |
| ADAA1 (`eon::ADAA1`) | -67.0 dBc | 기본파 유지, **20 kHz -11.7 dB / 16 kHz -6 dB 고역 감쇠** | 0 |
| **2x FIR (`eon::Oversampler`)** | **-71.9 dBc** | **기본파 +0.000 dB, THD 4.603% → 4.532% (사실상 불변)** | **35 샘플(정수)** |
| 4x FIR | -89.5 dBc | 동일 | 46.5 샘플(소수 → 병렬 정렬 불가) |

**채택: 2x FIR.** ADAA는 레이턴시가 0이지만 ADAA의 정의상 출력이 두 샘플 평균(`(x[n]+x[n-1])/2`)을 거치므로 고역이 최대 -11.7 dB 감쇠한다 — aliasing 대신 음색이 바뀌는 거래라서 탈락. 오버샘플링은 음색을 그대로 두고 alias만 줄인다(프로세서 전체 기준 +10 dB 입력에서 59.6 dB, +20 dB에서 28.0 dB 개선). 4x는 half-band FIR 왕복 지연이 46.5 샘플이라 dry/wet을 샘플 단위로 정렬할 수 없어 제외했다.

### 7.3 구현

- 새츄레이션 스테이지를 `eon::Oversampler`(Kaiser half-band, 71 tap) 2x 왕복 안에서 처리
- **dry 경로 지연 보상**: wet이 35 샘플 늦어지므로 dry도 같은 만큼 늦춰 병렬 Mix에서 위상이 어긋나지 않게 한다(콤 필터링 방지). 보고 레이턴시는 `SetLatency()`로 호스트에 전달
- wet 경로에 `eon::DCBlocker`(double, 18 Hz) 추가 — Mix=0일 때 dry가 비트 단위로 그대로 나가는 Phase 4 계약을 깨지 않도록 wet에만 건다
- `process()` 진입 시 `eon::ScopedDenormalsOff`(FTZ/DAZ) — 감쇠 꼬리에서의 denormal 폭주 차단
- 블록 크기가 내부 capacity보다 크면 할당 없이 청크로 분할 처리(오디오 스레드 할당 금지 원칙 유지)
- 새 파라미터 `kParamOversampling`(`Oversampling`, enum `1x`/`2x`, **기본 2x**). 기존 파라미터 인덱스는 그대로 두고 **끝에 추가**했으며 프리셋 8종에 함께 저장된다
- **UI**: 실물 UREI 1176LN 패널 기준으로 재작성(블루 스트라이프 + 검정 페이스 + 알루미늄 랙 이어/나사 + 크림색 GR VU 미터 + 노브 눈금 인쇄). 배경은 레이어로 한 번만 그려 캐시하고, 새츄레이션 등급 스위치는 모던 확장 영역(MIX 옆)에 둔다

### 7.4 검증 (모두 통과)

- `dsp-tests/run-all.sh` 5/5 통과
  - `fet1176_timing_test` — 어택/릴리즈 시정수, 정상상태 GR 곡선(오차 0.0%)
  - `fet1176_thd_test` — 1 kHz THD **0.397%**(2x 적용 후 0.39742%, 스펙 0.5% 이내)
  - `fet1176_mix_test` — **등급별(BaseRate/2x)** Mix=0 일치, Mix=50% 선형 보간 일치, **보고 레이턴시 == 실측 임펄스 그룹 지연**(2x에서 35 == 35)
  - `fet1176_paramjump_test` — 파라미터 전환 시 클릭 없음
  - `fet1176_alias_test` (신규) — 등급별 alias 개선 + 음색 보존 게이트
- pluginval **strictness 10 SUCCESS**
- `auval -v aufx Ee11 EEFL` → **AU VALIDATION SUCCEEDED** (2026-10-27 이후 manufacturer)
- Standalone 앱 실행 + 실제 창 캡처로 UI 시각 확인

### 7.5 함께 수정한 배포 블로커 (rename 커밋 회귀)

커밋 `8334b18`("Rename plugin display name to EE-1176 mkii")이 `resources/*.plist`의 `CFBundleExecutable`까지 표시명(`EE-1176 mkii`)으로 바꿔버려 실제 바이너리 이름(`Ee1176`)과 어긋났다. 그 결과 **Standalone 앱은 실행 불가**, **VST3/AU는 호스트가 로드 실패**(pluginval "Num plugins found: 0")였다.

- `Ee1176-macOS-Info.plist`, `Ee1176-VST3-Info.plist`, `Ee1176-AU-Info.plist`의 `CFBundleExecutable`을 실제 바이너리 이름 `Ee1176`으로 정정(표시명 `CFBundleName`은 유지)
- 정정 후 VST3/AU/Standalone 모두 정상 로드 확인

**완료 기준**: 새츄레이션 aliasing이 실측으로 개선되고 음색(기본파·THD)이 보존되며, 호스트 보고 레이턴시가 실측 그룹 지연과 일치 — *자동 게이트 전부 통과. DAW 청취와 실제 하드웨어 대비 보정은 여전히 미실시(Phase 6 잔여 항목과 동일).*

## Phase 8 — UAD 1176 레퍼런스 기반 음질 업그레이드 (2026-09-22)

**상태**: 구현·자동 검증·최종 바이너리의 Ableton Live 로드 확인 완료. level-matched blind listening만 남아 있다.

**목표**: UADx 1176을 같은 조건에서 캡처해 ii76의 색채·revision·시간응답을 단계적으로 확장한다.

- [x] U0 결정적 fixture와 VST3 parameter inspector 추가
- [x] U1 input amplifier / FET gain cell / output amplifier 경로 분리
- [x] U2 Revision 파라미터와 Rev E/Rev A provisional profile 추가
- [x] U3 program-dependent release와 All Button fast/slow transition 추가
- [x] U4 ColorBox, Headroom, SidechainTilt modern extension 추가
- [x] U5 odd/even harmonic calibration과 All Buttons GR-dependent color pass 완료
- [x] DSP regression ./dsp-tests/run-all.sh 13/13 통과 (2026-11-18)
- [x] 최종 pluginval strictness 10, AU auval, Ableton Live 로드 확인
- [x] ii76 final VST3 SHA256 17727c8a0bc4c1a8e2d882a3930444ceceab59acec3aa06f15b78145a184d912 기록
- [x] 2026-11-18 서명된 VST3로 Live 재확인 — 14 controls(Device On + 13 파라미터), cid `{F2AEE70D-00DE-4F4E-4545-464C45653131}`, VST3 SHA256 `6b16fe44…c05ed7`
- [x] Ninja 빌드의 링커 서명은 Live 스캐너가 거부("code has no resources") — `scripts/sign-adhoc.sh`를 `gate_runner.py`가 검증 전에 실행하도록 수정 (2026-11-18)
- [x] FCE 기본 채택 평가 (2026-11-18) — 기각. 동일 노브에서 GR이 1.8–2.0배 깊고, FCE는 UADx PanelCal 입력/출력 법칙을 전제해 플러그인의 dB 직결과 맞지 않는다. Headroom/SidechainTilt도 대응이 없다. 근거: `quality/uad-1176/FCE-VS-CURRENT-2026-11-18.md`
- [!] manufacturer ID가 EonA에서 EEFL로 바뀌어 VST3/AU class ID가 달라졌다. 이전 바이너리로 저장한 세션은 현재 빌드를 찾지 못한다.
- [ ] Live 자동화·세션 리콜·오프라인 렌더·레벨 매칭 청취는 미실시
- [ ] 설치된 UADx generic에서 분리된 Rev A/Rev E reference capture 확보
- [ ] 레벨 매칭 후 UAD/ii76 blind A/B 청취와 실제 DAW 렌더 비교

최종 deterministic 비교는 10개 scenario에서 RMS 최대 차이 0.0174 dB,
mean THD 차이 0.0429%를 기록했다. 이후 2026-10-10에 even-harmonic 경로를
GR에 연동해 재보정했다(베이스 even mix는 GR<7.2 dB에서 ~0.7 dB/dB 감쇠,
all-buttons extra even drive는 GR>11 dB에서 ~3 dB/dB 감쇠). 그 결과
max |h2 delta|는 3.84 dB(hot_all)에서 1.05 dB로 줄었고, h3 delta
(±1~3 dB)는 UAD 노이즈 플로어 지배 영역이라 별도 보정 대상에서 제외했다.
신규 바이너리 SHA256 4e435591…c4622c, 상세 수치와 run ID는
quality/uad-1176/ 아래 결과 문서와 LEVEL-MATCHED-FINAL-COMPARISON.json
및 LEVEL-MATCHED-2026-10-10.json에 기록한다. generic UAD fixture의 정적
비교 통과는 revision별 음색 일치나 청취 동등성을 의미하지 않는다.

---


---

## Phase 9 — GUI 재디자인: 베이크 에셋 + 독자 디자인 (2026-12-27, 브랜치 `ui-redesign`)

v0.1.0의 코드 그리기 UI(1180x330)를 토큰에서 구운 PNG 기반의 독자 디자인(960x372)으로 바꾼다.
DSP, 파라미터 13개, ID, 상태 형식은 그대로다. 기록은 `quality/ui-redesign-2026-12-27/`.

- [x] 기준선 채점(루브릭 평균 2.67), 스타일 타일 승인, 레이아웃 A(960x372) 승인
- [x] 토큰(`ui/design_tokens.json`) → `resources/img/*.png` + `ui/GeneratedLayout.h` 베이크. 재베이크 golden 비교 일치
- [x] C++ 구현: 비트맵 페이스플레이트, 포인터·값 표시·바늘만 코드, VU 스프링 바늘(실제 경과 시간),
      배율 메뉴(사용자 전역 기억), 마우스 위치 기준 화살표 키, 클릭 영역 32 px, 툴팁
- [x] 오프라인 검증: `dsp-tests/run-all.sh` 15개 통과, Linux에서 iPlug2 헤더 대상 문법·타입 검사 통과
- [x] macOS 빌드(AU/VST3/Standalone), pluginval, auval, REAPER에서 v0.1.0 세션 로드 확인. 메뉴 크래시 수정
- [x] 실제 화면 캡처로 루브릭 재채점, README 스크린샷 교체 — 수정 2회 후 3.92로 기준 4.0에 미달, 사용자가 예외로 승인
- [x] `plugin/ee1176-ui`(Rust)를 새 디자인으로 동기화: C++와 같은 PNG·폰트·토큰을 쓰고, 뒤집혀 있던 RATIO 키 순서를 바로잡음

---

## 남은 작업 요약

**코드로 더 진행할 수 있는 것**
1. UAD revision별 reference capture와 50Hz 사인파 스펙트럴 분석 기반 왜곡 패턴 보정
   (설치된 UADx는 generic `uaudio_ua_1176.vst3`라 revision 선택이 없다 — 외부 캡처 전까지 차단)
2. 프리셋 세트 + 사용자 매뉴얼 작성
3. (선택) 실제 sidechain 입력, `os_workgroup_join_self` 워크그룹 조인 프로토타입
4. (Phase 7 후속) 새츄레이션 등급 확장 — ~~4x(소수 지연 보상 필요)~~ **4x 완료
   (2026-10-09)**: Oversampled4x 등급 추가. 왕복 지연 46.5샘플(소수)을 wet 전용
   대칭 4탭 Lagrange 지연(+1.5샘플)으로 보정해 총 48샘플로 보고 — dry 정수 지연과
   샘플 단위 정렬, Mix=0 비트 단위 바이패스 유지. run-all 11/11 통과, 보고=실측
   지연 48==48 확인, alias 개선 +32~34 dB(구동 조건), pluginval strictness 10
   SUCCESS, auval SUCCEEDED. VST3 SHA256 6fe9f75e…74dd8. Live 디바이스 삽입은
   2026-10-10에 확인 (AbletonMCP 소켓으로 VST3 EE-1176 mkii 로드 +
   파라미터 14개 확인, quality/uad-1176/DAW-HOST-RESULTS.md)
   — 청취만 남음.
   **ADAA 하이브리드 검토 완료 (2026-10-10) — 기각.** 4x 경로의 잔여 alias는
   최악 -68.6 dBc(+20 dB 입력)인데, 이 플로어는 셰이퍼 aliasing이 아니라
   wet 전용 Lagrange 소수 지연 보간기 아티팩트+분석 창 한계다. ADAA는
   셰이퍼 도메인만 개선하므로 ~-90 dBc 근처의 셰이퍼 잔여분을 더 낮춰도
   합성 플로어는 불변 — 실익 없음. 부수 발견이던 4x의 Lagrange 고역 롤오프는
   2026-11-18에 2차 Thiran allpass(D=1.5)로 교체해 해결했다. 4x THD가 2x와
   같아졌고(7 kHz +10 dB에서 2.723% vs 2.723%), alias는 +10 dB에서
   -101.7 dBc, +20 dB에서 -69.4 dBc다. alias 테스트의 4x 음색 게이트도 통과한다.
   등급별 CPU 벤치마크 완료 (2026-10-09, dsp-tests/fet1176_cpu_bench.cpp,
   48 kHz 스테레오 512샘플 블록 20초 렌더×3회 최소값): 1x 211.5x,
   2x 79.5x, 4x 43.9x realtime — 상대 비용 2x=1x의 2.66배, 4x=4.82배로
   모두 실시간 여유 충분
5. **UAD 1176 레퍼런스 기반 음질 업그레이드** — 구현 결과와 남은 캘리브레이션은
   [`docs/UAD-1176-SOUND-QUALITY-PLAN.md`](docs/UAD-1176-SOUND-QUALITY-PLAN.md)와
   [`quality/uad-1176/`](quality/uad-1176/)에 기록

**외부 조건이 필요해 대신 처리할 수 없는 것**
1. **Developer ID Application 인증서** — Apple Developer Program 멤버십 필요. 이것 없이는 배포용 서명·공증 불가
2. **실제 하드웨어/UAD 레퍼런스 측정치** — 현재 임계값 오프셋 테이블, saturation 드라이브 상수(0.8), All-Buttons-In 상수(16:1, -6dB)는 모두 정성적 근사이거나 스펙에 역산해 맞춘 값이다. 실측 없이는 "1176처럼 들린다"를 정량적으로 보장할 수 없다
3. **DAW 레벨 매칭 청취 테스트** — 자동 검증으로 대체 불가
