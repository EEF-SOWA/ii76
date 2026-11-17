# ee1176-ui

EE-1176 mkii 하드웨어 페이스플레이트 에디터 (Rust + egui 0.37).

호스트에 종속되지 않는다. 호스트는 `ParamBridge`로 파라미터를 넣고
`EditorContext::meter`로 미터 레벨을 넣으며, 페이스플레이트는 같은 경로로
편집을 되돌려 쓴다. 오디오 스레드는 건드리지 않는다.

## 구성

- `assets/design_tokens.json` — 치수·색·모션의 **단일 출처**.
- `assets/manifest.json` + PNG — `design_tokens.json`에서 구운 산출물.
  런타임은 이 매니페스트만 읽는다.
- `src/layout.rs` — 매니페스트 타입과 로딩.
- `src/params.rs` — 13개 파라미터, 정규화, 어택/릴리즈 시간 법칙, 툴팁 포맷.
- `src/meter.rs` — 2차 스프링 바늘(해석적 해), 미터 모드.
- `src/widgets.rs` — 노브·로커·미터·모드 스위치 렌더링과 인터랙션.
- `src/app.rs` — `Faceplate`, `EditorApp`, `PresetBridge`.
- `src/bin/preview.rs` — 목 파라미터로 단독 실행하는 프리뷰.

## 빌드와 실행

```bash
cargo test                                     # 24 tests
cargo clippy --all-targets --features preview -- -D warnings
cargo run --features preview --bin preview     # 창 띄우기
cargo run --features preview --bin preview -- --snapshot out.png
```

`--snapshot`은 egui 자체 프레임버퍼 읽기로 캡처하므로 화면 녹화 권한이 필요
없고, 앱이 그리는 픽셀만 정확히 나온다.

## 에셋 다시 굽기

디자인을 바꿀 때는 **JSON만 고치고** 다시 굽는다.

```bash
python3 tools/render_design_preview.py bake
```

`bake`는 `design_tokens.json`을 읽어 2x 플레이트 타일(Rev E/A), 파트 PNG,
`manifest.json`을 다시 쓴다. 플레이트는 1400x648 타일 2장으로 나뉜다 —
2800x648 한 장은 일부 GL 컨텍스트의 2048 텍스처 한도를 넘기 때문이다.

## 설계 기준

시각 기준은 실물 사진이 아니라 **UADx 1176과 Waves CLA-76**이다. 실측값과
채택/기각 근거는 `docs/UI-REFERENCE-UAD-1176.md`에 있다. 요약하면:

- 패널은 검정 단색(블루 스트라이프 없음), 비율 4.73:1.
- 큰 노브는 동심 단일 바디 + 밝은 포인터, 숫자는 패널 인쇄.
- RATIO는 CLA-76식 세로 5버튼(20/12/8/4/ALL). `ALL`이 All Buttons In이다.
- METER는 세로 4버튼(GR/+8/+4/OFF), 라벨은 오른쪽.
- 확장 파라미터 6개는 하단 스트립에 남는다(CLA-76도 확장 스트립이 있다).

법적 제약: UA/UREI 워드마크, UA 다이아몬드, `1176LN` 표기는 쓰지 않는다.
`tests/layout_invariants.rs::no_forbidden_marks_are_baked`가 강제한다.

## 검증

- `tests/layout_invariants.rs` — 13개 파라미터 히트 영역, 겹침 없음, 캔버스
  비율, 미터 기하, 텍스처 예산, 금지 문자열, z 순서.
- `tests/needle_step.rs` — 99% 도달 300 ms ±10%, 오버슈트 ≤2%, 프레임레이트
  독립성.
- `tests/interaction.rs` — egui 입력 파이프라인을 통한 실제 드래그/시프트
  드래그/더블클릭/로커 클릭/시프트 토글 검증.
