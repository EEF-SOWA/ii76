# EE-1176 UI 캡처·골든 검증 (2026-12-31)

`linecheck`는 에디터를 실제 창으로 열어 VST3·AU 캡처를 만들고, 저장된
골든과 비교한다. 이전 `linecheck` 캡처는 iPlug2의 NanoVG Metal 레이어를
`NSView` 캐시로 읽지 못해 단색(WARN)으로 남았었다. 이번에 Metal 에디터에서
단색이 나오면 `screencapture -l`로 실제 창을 찍어 view 영역만 자르는
폴백을 `~/dev/audio/linecheck`에 넣고 selftest로 고정했다.

## 환경·바이너리

- macOS 15.8.5 (arm64), `linecheck 0.2.0`, 48 kHz / 512 samples, endurance 10초
- VST3 실행 파일 SHA-256: `4931d5fa74ffec1c1359eed3cd06eaaf54baa333b7d3932cf901f5d6ec110fec`
- AU 실행 파일 SHA-256: `2a3a457557f41ff161a627b403601ae0cdd8d184fb60d7580f5569b80499e20b`
- 캡처 대상: `~/Library/Audio/Plug-Ins/VST3/Ee1176.vst3`,
  `~/Library/Audio/Plug-Ins/Components/Ee1176.component` (ad-hoc 서명)

## 결과

| 게이트 | 결과 |
| --- | --- |
| `ui editor` | PASS, VST3·AU 모두 1180x330 fixed |
| `ui capture` | PASS, 두 번들 각각 `default`/`changed` 2360x660 PNG 2장 |
| `ui golden` | PASS 4/4, `differing 0.000%`, `worst_delta 0` |
| 전체 `linecheck` | exit 0, `LINECHECK PASSED (0 failed, 0 not verified)` |

상세 로그는 `linecheck-ui-golden.log`, JSON은 `linecheck-ui-golden.json`에 있다.
골든 생성 로그와 JSON은 `linecheck-ui-baseline.*`에 있다. `linecheck`를 두
번들에 한 프로세스로 실행하면 stderr에 NanoVG Objective-C 클래스 중복 경고가
나오지만 체크 실패나 WARN은 아니다.

## 캡처와 골든

`golden/`과 `captured/`의 PNG는 각각 같은 SHA-256이다.

| 파일 | SHA-256 | 내용 |
| --- | --- | --- |
| `Ee1176-vst3-default.png` | `e906b9db5af6c80e4c36691b535feb734c45048c929c2970d723ab86be810330` | Rev E, 기본값, GR 미터 |
| `Ee1176-vst3-changed.png` | `a9a1f91a324639245b6417fec6ecc07d05d68968abda56d0ad2647ad19774e1b` | Rev A, All-Buttons-In, VU/+4, 4x, Color ON 등 변경 상태 |
| `Ee1176-au-default.png` | `7656b826bb2bd86a885fdc540980c966a505df138e6dec5a00a382754ac211e0` | VST3 default와 같은 패널, 하단 AU 빌드 표기 |
| `Ee1176-au-changed.png` | `096f90b5bd33b71280a094d5a0cf2b180a5e8638c5a36b0237313a0ccd273903` | VST3 changed와 같은 변경 상태, 하단 AU 빌드 표기 |

네 장 모두 패널 하단의 `EON Audio`와 제어기 표시를 실제 에디터에서 보여 준다.
`changed` 캡처는 `linecheck`가 13개 파라미터를 같은 해시 기반 값으로 바꾼
뒤 찍는다. 고정 크기 에디터라 min/max 리사이즈는 해당 없다.

## 재현

```sh
./scripts/check-ui-golden.sh
```

스크립트는 `linecheck --ui-capture <임시 폴더> --ui-golden
docs/evidence/2026-12-31-ee1176-ui/golden --ui-max-delta 3 --ui-max-percent
0.1`을 실행한다. Metal 폴백은 캡처 중 에디터 창을 포커스 없이 잠깐 앞으로
올리고 `screencapture`를 쓰므로, 터미널에 화면 기록(Screen Recording) 권한이
필요하다. UI 구조 쪽은 별도로 `plugin/ee1176-ui`의 `layout_invariants`
9개와 전체 Rust UI 테스트 24개를 통과했지만, 그 테스트는 Rust 프로토타입
레이아웃용이며 이 C++ 패널의 픽셀 골든을 대신하지 않는다. Rust 테스트와
clippy 실행 로그는 `rust-ui-tests.log`에 있다.

## 하지 않은 검증

- DAW 프로젝트 저장·재열기, CLAP, 실제 청취는 `linecheck`가 다루지 않는다.
- 이 골든은 같은 커밋에서 새로 만든 기준선이므로 회귀(바뀐 점)는 잡지만,
  디자인 품질 자체나 다른 macOS/Retina 스케일에서의 동일성은 증명하지 않는다.
