# ee1176-ui

EE-1176 mkii 에디터의 Rust + egui 0.37 판. `plugin/Ee1176/ui`(C++)와 같은 화면, 같은 조작이다.

호스트에 종속되지 않는다. 호스트는 `ParamBridge`로 파라미터를 넣고
`EditorContext::meter`로 미터 레벨을 넣으며, 페이스플레이트는 같은 경로로
편집을 되돌려 쓴다. 오디오 스레드는 건드리지 않는다. 프리셋 로드는
`PresetBridge`, 창 배율은 `WindowBridge`로 호스트가 처리한다.

## 구성

- 그림과 폰트: `plugin/Ee1176/resources/`의 파일을 그대로 바이너리에 넣는다. 이 크레이트에 복사본은 없다.
- `src/generated.rs` — 좌표·색·모션 상수. 베이크 산출물이므로 손으로 고치지 않는다.
- `src/app.rs` — `Faceplate`. 포인터, 진행 아크, 값 표시, 켜진 키, 바늘, 메뉴.
- `src/meter.rs` — 2차 스프링 바늘, 눈금 보간, 피크 홀드.
- `src/params.rs` — 13개 파라미터, 정규화, 어택/릴리즈 시간 법칙, 값 문자열.
- `src/assets.rs` — 텍스처와 폰트 로딩.
- `src/bin/preview.rs` — 목 파라미터로 단독 실행하는 프리뷰.

## 빌드와 실행

```bash
cargo test
cargo clippy --all-targets --features preview -- -D warnings
cargo run --features preview --bin preview     # 창 띄우기
cargo run --features preview --bin preview -- --snapshot out.png
```

`--snapshot`은 기본값 화면을 egui 프레임버퍼에서 읽으므로 화면 녹화 권한이 필요 없다.

## 디자인 바꾸기

`plugin/Ee1176/ui/design_tokens.json`을 고치고 저장소 루트에서 다시 굽는다.
PNG, C++ 헤더, `src/generated.rs`가 한 번에 나온다.

```bash
uv run --with pillow --with numpy python tools/render_design_preview.py bake-plugin
```

동작을 바꿀 때는 `plugin/Ee1176/ui/HardwareParts.h`와 `src/app.rs`를 함께 고친다.
