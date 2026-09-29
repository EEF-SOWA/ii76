# 1176 하드웨어 기준 UI 재현 — 2026-09-30

이 폴더는 `53c3e6b` 이후의 UI 변경에 대한 증거다. 기존 `quality/` 증거는
덮어쓰지 않았고, 이 검증은 별도 폴더로 분리했다.

## 검증한 바이너리

    SHA256  e174b713fd64bdce3d405635cbf0a0331e0980da8ffdf845f259a528544698c9
    arch    x86_64 + arm64 (universal)
    path    ~/Library/Audio/Plug-Ins/VST3/Ee1176.vst3/Contents/MacOS/Ee1176
    build   plugin/Ee1176/build-mac, Release, CMake + Ninja
    date    2026-09-30

## 통과한 게이트

| 게이트 | 명령 | 결과 |
| --- | --- | --- |
| DSP 회귀 | `./dsp-tests/run-all.sh` | 11/11 통과 |
| pluginval | `pluginval --strictness-level 10` | SUCCESS |
| UI 캡처 | `tools/window_snapshot.swift` + `screencapture -l` | `panel-full.png` |

UI 캡처는 창 서버에서 창 ID를 직접 조회한 뒤 해당 창만 캡처했다. 다른 앱이
권한 다이얼로그를 띄워 창이 포커스를 얻지 못하는 상황에서도 동작한다.

## 하지 않은 게이트

- REAPER / Ableton Live 실제 로드·조작·자동화·렌더 — 미수행
- auval (AU 타깃) — 미수행
- 청각 검증 (UAD/ii76 blind A/B) — 미수행

위 항목은 이 문서의 증거로 대체되지 않는다. 실제 호스트에서 최종 바이너리를
로드해 확인해야 한다.

## 레퍼런스 실측값

패널을 20분할한 뒤 부품을 10px 그리드로 덮어 좌표를 직접 읽었다. 이 값들이
코드의 레이아웃 상수가 된다.

### Input/Output 노브 (`reference-knob-grid.png`)

컨트롤 중심을 (0,0)으로 놓았을 때:

- 스커트 몸통 지름 약 90px, 중심은 컨트롤 중심에 일치
- 크롬 캡 지름 약 33px — 스커트의 0.37배
- 캡 중심이 바디에서 좌 14px, 하 12px 오프셋 (좌하단에 파묻힌 형상)
- 캡 둘레에 미세 노면 collar, 스커트 바깥에 인쇄 눈금
- 코드: `rBody = W*0.30`, `rCap = rBody*0.37`, `capDX = -rBody*0.31`, `capDY = rBody*0.27`

### Ratio 셀렉터 (`reference-ratio-grid.png`)

- 슬롯 패널 x 0.558-0.585 (폭 0.027), y 0.12-0.85
- 4단 로커가 위에서부터 20 / 12 / 8 / 4
- 숫자는 슬롯 왼쪽(0.545 부근)에 인쇄
- 코드: 슬롯 높이 `L.main.H() * 0.74`

### Meter 모드 스위치 (`reference-meter-switch-grid.png`)

- 슬롯 패널 x 0.805-0.824 (폭 0.019, 이 폭에서 약 18px)
- GR / +8 / +4 / OFF 는 x 0.838-0.859에 인쇄
- 슬롯 세로 0.17-0.83
- 코드: `slotW = main.W()*0.019`, gap `*0.013`, label `*0.021`
- 열 폭 비율로 계산하면 몇 px로 붕괴하므로 반드시 패널 폭 절대 비율을 쓴다

### 미터 다이얼 (`reference-meter-grid.png`)

창을 10x8 격자로 나누어 읽은 값:

- 피벗 (5.5, 6.5) — 창 중앙보다 약간 좌측, 하단
- VU 숫자: y 1.0-1.5, -20(x0.5) 부터 +3(x9)
- 눈금 호: y 2.3-3.2, 위로 볼록
- GR 숫자: y 3.8-4.3, 0(x1.5) 부터 100(x6)
- 적색 오버로드 바: x 6.3-8.5, y 2.0-2.8 (호 위에 얹힌 두꺼운 바)
- UA 다이아몬드: x 5, y 5.5-6.3 (피벗 바로 위)

1176 미터의 핵심은 VU 레벨 눈금과 GR 눈금이 같은 호를 공유하는 이중 레전드
라는 점이다. 한 행만 그리는 일반적인 컴프레서 미터와는 구조가 다르다.

코드: 스윕각 ±32도, 피벗 `face.T + face.H()*0.84`, VU 숫자 `arcR*1.15`,
GR 숫자 `arcR*0.72`, UA 로고는 피벗 위.

## 바늘 베스틱

실제 VU 무브먼트는 질량이 붙은 스프링이라 값이 튀지 않는다. 상승 약 300ms,
하강 약 1.0s 단일폴을 적용했다 (`GRMeterControl::Ballistic`). 상승과 하강의
시상수가 다른 것이 눈으로 읽히는 아날로그 미터의 결정적 특징이다.

`IControl`에는 `OnTimer` 훅이 없어 프레임 기반 보간 대신 측정값 자체를
필터링한다. 프레임 레이트에 의존하지 않으므로 호스트 지터에 흔들리지 않는다.
