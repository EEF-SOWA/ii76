# EE-1176 mkii

1176 계열 FET 리미팅 앰프 (iPlug2 / VST3 · AU).

- 비헤이비어럴 FET 모델: 프로그램-디펜던트 어택/릴리즈, ratio별 임계값 오프셋, GR에 비례하는 FET 새츄레이션
- 새츄레이션 스테이지에 `eon_dsp`(third_party) 2x half-band FIR 오버샘플링 적용
  — 7 kHz 핫 드라이브에서 aliasing -51.7 → -71.9 dBc, 기본파/THD는 불변(음색 보존)
- All-Buttons-In(Shift+클릭), Wet/Dry Mix, 새츄레이션 등급(1x/2x, 기본 2x), 팩토리 프리셋 8종
- 새츄레이션 2x 등급은 35 샘플 지연을 만들며 호스트에 그대로 보고한다(PDC)

검증: `python3 tools/gate_runner.py --out quality/gates/<날짜>` (dsp-tests + pluginval s10 + auval)
Ableton Live 로드와 blind A/B는 이 스크립트가 닫지 않는다.
Live는 링커 서명만 있는 번들을 거부하므로 `scripts/sign-adhoc.sh`가 필요하다.
게이트 러너는 이 스크립트를 검증 전에 자동 실행한다.
계획과 남은 항목은 `ROADMAP.md` 참고.
