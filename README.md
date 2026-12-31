# ii76 (`EE-1176 mkii`)

**한국어** | [English](README.en.md)

`EE-1176 mkii`는 EON Audio가 C++20과 iPlug2로 개발한 macOS용 FET 리미팅 앰플리파이어(limiting amplifier) 플러그인입니다. 클래식 1176 스타일의 FET 게인 리덕션, 프로그램 의존형 2단계 릴리스, All-Buttons-In("British") 회로 재구성, 오버샘플링 기반 홀수/짝수 배음 새추레이션에 더해 현대적인 패럴렐 믹스 및 사이드체인 컨트롤을 제공합니다.

![EE-1176 mkii 패널](docs/ii76-ui.png)

## 다운로드

**[최신 릴리스 다운로드](https://github.com/EEF-SOWA/ii76/releases/latest)**

| 플랫폼 | 파일 | 포맷 |
| --- | --- | --- |
| macOS (Apple silicon, macOS 13 이상) | `EE-1176-mkii-macOS.zip` | VST3, AU, Standalone |

설치 방법은 ZIP에 들어 있는 `INSTALL.txt`를 참고하세요. macOS 빌드는 ad-hoc 서명만 되어 있고 공증되지 않아 처음 실행할 때 차단될 수 있습니다. macOS 전용이며 Windows 빌드는 제공하지 않습니다.

## 포맷 및 요구 사항

- macOS (기본값 Apple Silicon 네이티브; CMake 플래그로 Universal 2 `x86_64` + `arm64` 빌드 지원)
- VST3 (`Ee1176.vst3`), Audio Unit (`Ee1176.component`), Standalone (`Ee1176.app`)
- Mono (`1-1`) 및 Stereo (`2-2`) 채널 레이아웃
- C++20 툴체인, CMake 3.14+, Ninja, [iPlug2](https://github.com/iPlug2/iPlug2)

## DSP 아키텍처

오디오 코어는 [plugin/Ee1176/FET1176Processor.hpp](plugin/Ee1176/FET1176Processor.hpp)에 구현되어 있으며 엄격하게 실시간 안전(real-time safe)을 준수합니다(오디오 스레드 내 메모리 할당, 락, 블로킹 호출 없음; `eon::ScopedDenormalsOff`를 통한 디노멀 플러싱 및 atomic 파라미터 스무딩 적용).

- **엔벨로프 & 게인 컴퓨터**: 800 µs ~ 20 µs 어택의 1차 디텍터와 짧은 트랜지언트를 지속음보다 빠르게 추적하는 2단계 프로그램 의존형 릴리스(2.171 s ~ 124 ms 지수-제곱 테이퍼)를 사용합니다.
- **레이시오 & All-Buttons-In**: 레이시오별 스레시홀드 오프셋이 적용된 4:1, 8:1, 12:1, 20:1 비율과 함께 바이어스, 실효 레이시오, 배음 밸런스를 변화시키는 독립적인 All-Buttons-In 상태를 제공합니다.
- **오버샘플링 FET 새추레이션**: 내장(vendored) `eon_dsp` 하프밴드 FIR 오버샘플링(`1x`, `2x`, `4x`) 기반의 GR 연동 홀수/짝수 배음 셰이핑을 수행합니다. `4x`에서는 2차 Thiran 올패스 필터로 소수 샘플 하프밴드 지연을 정수 48 샘플로 정렬합니다.
- **레이턴시 & 패럴렐 믹스**: 호스트 PDC로 보고되는 지연 보상 드라이 경로(`1x` / `2x` / `4x` 각각 `0`, `35`, `48` 샘플)를 통해 `Mix = 0%`에서는 비트 단위로 동일한 드라이 바이패스를, `Mix = 50%`에서는 콤 필터링 없는 자연스러운 블렌딩을 보장합니다.
- **선택적 회로 엔진 빌드 플래그**: `-DEE1176_ENABLE_CIRCUIT_ENGINE=ON`을 지정하면 파라미터 레이아웃과 UI는 유지한 채 컴파일 타임에 DSP 코어를 [plugin/Ee1176/FetCircuitEngine.hpp](plugin/Ee1176/FetCircuitEngine.hpp)로 전환합니다(이 경로에서는 `HEADROOM`과 `SC TILT`가 비활성화됩니다).

## 컨트롤

### 메인 패널

| 컨트롤 | 범위 / 옵션 | 기능 |
| --- | --- | --- |
| `INPUT` | `-20.0` ~ `+40.0 dB` | 디텍터 및 FET 스테이지 입력 드라이브 (시계 방향 = 더 강한 컴프레션) |
| `OUTPUT` | `-40.0` ~ `+20.0 dB` | 포스트 컴프레션 메이크업 게인 (wet 경로에만 적용) |
| `ATTACK` | `800 µs` ~ `20 µs` | 어택 타임 상수 (시계 방향 = 더 빠름) |
| `RELEASE` | `2.17 s` ~ `124 ms` | 2단계 프로그램 의존형 릴리스 (시계 방향 = 더 빠름) |
| `RATIO` | `20` / `12` / `8` / `4` | 컴프레션 비율 선택 |
| `ALL` | 토글 (`ALL` 키 또는 `Shift`+`RATIO` 클릭) | All-Buttons-In("British") 모드 |
| `METER` | `GR` / `+8` / `+4` / `OFF` | 피크 홀드 인디케이터 및 클립 LED가 포함된 아날로그 VU/GR 미터 |
| `REVISION` | `REV E` / `REV A` | Blackface(`Rev E`) 또는 Bluestripe(`Rev A`, 더 강한 컬러감) 프로필 |

### 툴바와 확장 스트립

| 컨트롤 | 범위 / 옵션 | 기능 |
| --- | --- | --- |
| `MIX` | `0%` ~ `100%` | 선형 wet/dry 패럴렐 블렌드 (`0%` = 비트 단위로 동일한 레이턴시 정렬 바이패스) |
| `HEADROOM` | `-12.0` ~ `+12.0 dB` | 디텍터 헤드룸 오프셋 |
| `SC TILT` | `0%` ~ `100%` | 빠른 트랜지언트 감도를 위한 고주파 사이드체인 틸트 |
| `COLOR BOX` | `OFF` / `ON` | 게인 리덕션을 바이패스한 컬러 전용 새추레이션 경로 |
| `OVERSAMPLING` | `1x` / `2x` / `4x` | 새추레이션 안티앨리어싱 (`0` / `35` / `48` 샘플 레이턴시) |
| `PRESETS` | 팩토리 프리셋 8종 | `Init`, `Vocal Smooth`, `Vocal British Mode`, `Drum Bus Punch`, `Bass Tighten`, `Master Bus Glue`, `Parallel NY Drums`, `Fast Limiter` |
| 창 배율 | `75%` / `100%` / `125%` / `150%` | 창 크기. 프로젝트가 아니라 사용자 설정에 기억됨 |

값은 노브에 마우스를 올리거나 드래그하는 동안에만 표시됩니다. 마우스를 올린 컨트롤은 휠과 화살표 키로도 조작할 수 있습니다(`Shift` = 미세 조정).

## 빌드 및 테스트

### 1. iPlug2 및 VST3 SDK 설치

`iPlug2/`는 저장소에 직접 커밋되어 있지 않으므로 저장소 루트에서 최초 1회 부트스트랩합니다.

```sh
./scripts/setup-iplug2.sh
```

### 2. VST3, AU, Standalone 빌드

```sh
cmake -S plugin/Ee1176 -B plugin/Ee1176/build-cmake -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build plugin/Ee1176/build-cmake --target Ee1176-app Ee1176-vst3 Ee1176-au --config Release -j4
./scripts/sign-adhoc.sh
```

Universal 2 릴리스 빌드가 필요하면 configure 단계에 `-DCMAKE_OSX_ARCHITECTURES="x86_64;arm64"`를 추가합니다. Ninja 빌드는 일부 macOS DAW에서 거부되는 링커 전용 서명만 남기므로 `./scripts/sign-adhoc.sh`를 실행해 전체 ad-hoc 번들 서명을 적용해야 합니다.

### 3. 오프라인 DSP 및 UI 테스트 실행

```sh
# 15 standalone C++20 regression suites: DSP and UI logic (no iPlug2 required)
./dsp-tests/run-all.sh

# Optional standalone Rust/egui UI prototype tests & lint
cd plugin/ee1176-ui
cargo test
cargo clippy --all-targets --features preview -- -D warnings
```

### 4. 포맷 검증 (macOS)

```sh
pluginval --strictness-level 10 --validate-in-process plugin/Ee1176/build-cmake/out/Ee1176.vst3
auval -v aufx Ee11 EONA
```

## 검증

현재 빌드(`Ee1176.vst3` 및 `Ee1176.component`, ad-hoc 서명 적용)에서 확인한 결과입니다.

- **오프라인 DSP 테스트 스위트** (`./dsp-tests/run-all.sh`): 13/13 스위트 통과 (타이밍, THD, wet/dry 믹스 및 PDC 그룹 딜레이, 파라미터 급변 클릭 회귀, `1x`/`2x`/`4x` 앨리어싱, 앰프 컬러, 리비전, 2단계 프로그램 릴리스, Color Box, 짝수 배음, 품질 경계 전환, 50 Hz All-Buttons 스펙트럼, `FetCircuitEngine`).
- **VST3 검증**: `pluginval --strictness-level 10 --validate-in-process` 통과.
- **Audio Unit 검증**: `auval -v aufx Ee11 EONA` 통과 (`AU VALIDATION SUCCEEDED`).
- **독립형 Rust UI 프로토타입** (`plugin/ee1176-ui`): 23/23 테스트 통과, `cargo clippy --all-targets --features preview -- -D warnings` 경고 0건 통과.

자동 포맷 검증은 실제 DAW 호스트 로딩, 오토메이션 리콜, 블라인드 A/B 청음 평가를 대체하지 않습니다.

## 라이선스 및 서드파티 고지

`ii76` (`EE-1176 mkii`)는 MIT 라이선스를 따릅니다([LICENSE](LICENSE) 참고). 번들링되거나 링크된 구성 요소(`fetcomp-dsp`, `eon_dsp`, Roboto / Roboto Condensed 폰트, iPlug2, Steinberg VST3 SDK)의 저작권 표기 및 라이선스는 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)를 참고하시기 바랍니다.

## 알려진 제한 사항

- 빌드는 ad-hoc 서명만 적용되어 있으며 Apple Developer ID 공증은 되어 있지 않습니다.
- `Rev A` 컬러 프로필은 리비전별 하드웨어/레퍼런스 캡처 전까지의 잠정 프로필입니다.
- 현재는 macOS 빌드(VST3, AU, Standalone)만 검증되었으며 Windows, Linux, AAX는 테스트되지 않았습니다.
- 실제 DAW 호스트 테스트(REAPER)와 레벨 매칭 블라인드 A/B 청음은 별도의 수동 검증 단계로 남아 있습니다.
