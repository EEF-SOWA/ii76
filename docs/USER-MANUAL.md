# EE-1176 mkii 사용자 매뉴얼

1176 FET 리미팅 앰프 스타일의 비헤이비어럴 모델 컴프레서. VST3 / AU,
macOS (Universal Binary: Apple Silicon + Intel).

## 설치

- VST3: `~/Library/Audio/Plug-Ins/VST3/Ee1176.vst3`
- AU: `~/Library/Audio/Plug-Ins/Components/Ee1176.component`
- 호스트에서 "EON Audio" 벤더 아래 "EE-1176 mkii"로 나타난다. v0.1.0에서는 "EEF LABs"였다.
  호스트 목록에 옛 이름이 남아 있으면 플러그인을 다시 스캔한다.
- 현재 빌드는 ad-hoc 서명 — 이 Mac에서는 동작하지만, 다른 Mac에 배포하려면
  Gatekeeper 우회(우클릭 → 열기) 또는 Developer ID 서명 빌드가 필요하다.
- 주의: `/Library/Audio/Plug-Ins/VST3/Ee1176.vst3`(시스템 전역)에
  "Ee1176"라는 이름의 구 버전이 남아 있을 수 있다. 호스트 브라우저에서
  "EE-1176 mkii"가 아닌 "Ee1176"을 선택하면 그쪽이 로드된다.

## 컨트롤 (메인 패널)

| 컨트롤 | 범위 | 설명 |
| --- | --- | --- |
| INPUT | -20 ~ +40 dB | 입력 드라이브. 올릴수록 압축이 깊고 색채가 진해진다. |
| OUTPUT | -40 ~ +20 dB | 출력 게인(wet 경로 전용). 압축량과 무관하게 레벨만 조정. |
| ATTACK | 0(=800 µs, 느림) ~ 1(=20 µs, 빠름) | 시계방향이 빠름 — 실물과 동일한 방향. |
| RELEASE | 0(=2.171 s, 느림) ~ 1(=124 ms, 빠름) | τ 기준. 짧은 버스트와 지속 압축에 따라 프로그램-디펜던트로 동작. |
| RATIO | 4:1 / 8:1 / 12:1 / 20:1 | 버튼식 단일 선택. |
| ALL | `ALL` 키 또는 Shift+클릭 (RATIO 열) | All-Buttons-In("British") 모드. 4버튼 전부 켜진 상태로 표시. |
| METER | GR / +8 / +4 / OFF | 게인 리덕션 또는 출력 레벨 표시. 바늘은 표준 VU 움직임(300 ms). 피크 표시는 1.5초 유지. OFF는 바늘을 왼쪽에 세우고 다이얼을 어둡게 한다. |

## 조작

- 노브: 위아래로 드래그하거나, 휠을 돌리거나, 마우스를 올린 채 화살표 키를 누른다.
  Shift는 미세 조정, 더블클릭은 기본값.
- 키(RATIO, METER, REVISION, OVERSAMPLING, COLOR BOX): 클릭, 휠, 또는 마우스를 올린 채 화살표 키.
- 값은 노브에 마우스를 올리거나 드래그하는 동안에만 보이고, 0.8초 뒤 사라진다.
- 창 크기: 상단 툴바 오른쪽 메뉴에서 75 / 100 / 125 / 150%를 고른다. 이 값은 프로젝트가 아니라
  사용자 설정(`~/Library/Application Support/EON Audio/Ee1176/ui-scale.txt`)에 기억된다.

## 모던 확장 (상단 툴바와 하단 띠)

| 컨트롤 | 설명 |
| --- | --- |
| MIX | 0~100% wet/dry. 0%는 비트 단위 바이패스. 병렬 컴프레션용. |
| OVERSAMPLING | 1x / 2x(기본) / 4x 새츄레이션 등급. 높을수록 aliasing 감소, 레이턴시 증가(0/35/48 샘플 — 호스트 PDC가 보상). |
| REVISION | Rev E(기본, Blackface 계열 특성) / Rev A(Bluestripe, 더 강한 색채 — 프로비저널 프로파일). |
| HEADROOM | -12 ~ +12 dB 디텍터 헤드룸 오프셋. |
| SIDECHAIN TILT | 디텍터를 빠르게 변하는 성분 쪽으로 기울여 어택 반응을 앞당긴다. |
| COLOR BOX | UAD 코어와 분리된 컬러 전용 패스(Mix와 무관한 색채 실험용). |

## 팩토리 프리셋 (툴바 프리셋 메뉴 / 호스트 프로그램 목록)

| 프리셋 | 용도 |
| --- | --- |
| Init | 기본 상태 — 모든 컬러 확장 off, 2x. |
| Vocal Smooth | 보컬 정리용 중간 강도 (4:1, +8/-4). |
| Vocal British Mode | All-Buttons + Rev A — 강한 억제와 색채. |
| Drum Bus Punch | 느린 어택으로 트랜지언트 통과 후 압축. |
| Bass Tighten | 베이스 결 묶기 (8:1). |
| Master Bus Glue | 얕은 드라이브, 느린 시정수 — 무색에 가까운 접착. |
| Parallel NY Drums | Mix 45% 병렬 — 세게 눌러 원본과 블렌드. |
| Fast Limiter | 리미터 용도 (20:1, 최고속 어택/릴리즈). |

## 사용 팁

- 병렬 컴프레션: Input을 세게 올려 깊게 누른 뒤 MIX를 40~60%로 낮추면
  원본 트랜지언트가 살아난다. dry는 비트 단위로 정렬되어 콤 필터링이 없다.
- Oversampling은 음색을 바꾸지 않는다(기본파·THD 동일) — 고역 신호나
  깊은 드라이브에서 aliasing 잔향이 들리면 4x로 올린다. CPU 비용은
  1x 대비 2x가 약 2.7배, 4x가 약 4.8배.
- All-Buttons 모드는 단순 비율이 아니라 회로 상태 전환이다 — GR 거동과
  짝수/홀수 고조파 밸런스가 함께 바뀐다.

## 알려진 제한

- Rev A 프로파일은 리비전별 UAD 레퍼런스 캡처가 없어 프로비저널 수치다.
- 실물 하드웨어 대비 시간응답·왜곡 절대값은 미보정(정성 근사).
- 레벨 매칭 UAD 대비 청취 게이트는 아직 통과 전이다.
