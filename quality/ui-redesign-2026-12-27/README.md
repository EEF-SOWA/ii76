# UI 재디자인 2026-12-27

계획: C++ iPlug2 UI를 베이크 PNG 기반의 "재질감 있는 독자 디자인"으로 바꾼다.
게이트: 스타일 타일 승인 → 레이아웃 시안 승인 → 구현, 구현 뒤 수정은 2회까지.

## Before (v0.1.0, `before-v0.1.0-2x.png`)

`docs/ii76-ui.png`(Standalone 2x 캡처, 2360x660)를 루브릭 6항목으로 채점했다.
채점자는 구현 에이전트이며 사용자 승인 점수가 아니다.

| Item | Score | Reason | Next fix |
|---|---|---|---|
| Hierarchy | 3 | INPUT/OUTPUT이 가장 크지만 RATIO 버튼, 미터, METER 스위치가 비슷한 무게로 경쟁하고 오른쪽 배지 열은 비어 있다 | 노브 쌍을 하나의 구역으로 묶어 주인공으로 만든다 |
| Legibility | 3 | 미터 안쪽 눈금 숫자가 겹치고 SLO·빌드 정보가 8 px다 | 핵심 라벨 10.5 px 이상, 타입 5단계 이하 |
| Consistency | 3 | 토큰은 있지만 `MakePanelLayout`에 매직 픽셀이 많고 타입이 8단계다 | 토큰 JSON에서 레이아웃 헤더를 생성한다 |
| Material and detail | 2 | 구형 3D 노브와 평평한 버튼·스위치가 섞여 있다 | 한 광원으로 구운 부품 텍스처로 통일한다 |
| State feedback | 3 | 호버와 선택 상태만 있다 | 조작 중 값 표시, 눌림, 비활성 상태 추가 |
| Identity | 2 | 실물 1176 모사다 | 구조적 시그니처 하나를 만든다 |

평균 2.67. 릴리스 후보 기준(평균 4.0, 3 미만 항목 없음)에 못 미친다.

## 게이트 1: 스타일 타일 (`style-tile-r1.png`, 승인 대기)

토큰 `plugin/Ee1176/ui/design_tokens.json`(schema 3)에서 `tools/ee_render.py`가 굽는다.
부품은 부호 거리 함수와 높이맵 조명으로 그리며 광원은 토큰의 `light` 하나다.

```sh
uv run --with pillow --with numpy python tools/render_design_preview.py tile quality/ui-redesign-2026-12-27/style-tile-r1.png
```

같은 토큰으로 다시 구운 결과는 `tools/golden_compare.py --max-delta=3 --max-percent=0`에서
`differing=0`이었다(Linux x86_64, Pillow·numpy는 uv가 고른 버전).

## 게이트 2: 레이아웃 시안 (승인 대기)

| 시안 | 캔버스 | 구성 |
|---|---|---|
| A `layout-a-960x372` | 960x372 (2.58:1) | 가로형. 툴바 / 노브 우물·타이밍·RATIO·미터·METER / 확장 띠 |
| B `layout-b-760x476` | 760x476 (1.60:1) | 2단. 위에 노브 우물과 큰 미터, 아래에 타이밍·RATIO 가로 키 |
| C `layout-c-600x528` | 600x528 (1.14:1) | 컴팩트. 위에 미터와 키, 가운데 우물에 노브 4개, 확장 2줄 |

각각 `@1x`와 `@2x`가 있다. 시안의 노브 각도, 프리셋 이름, 미터 눈금은 자리 표시다.

```sh
uv run --with pillow --with numpy python tools/render_design_preview.py mockup quality/ui-redesign-2026-12-27
```
