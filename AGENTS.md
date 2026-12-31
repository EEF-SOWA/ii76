# ii76 / Ee1176

- `ROADMAP.md`와 `plugin/Ee1176/README.md`를 읽고 현재 단계와 빌드 방식을 확인한다. 플러그인 코드는 `plugin/Ee1176/`, DSP 검사는 `dsp-tests/`, 비교 자료는 `quality/`에 있다.
- `iPlug2/`는 별도 의존성 저장소다. 플러그인 변경 때문에 의존성 소스를 함께 수정하지 않는다.
- 오버샘플링 전환·지연 보상·상태 복원은 실제 설치 바이너리로 검증한다. DSP 테스트, 포맷 검사, 호스트 로드, UI, 청취 결과를 각각 기록한다.
- 비교 결과에는 테스트 신호·레벨 매칭 조건과 플러그인 SHA256을 남기며, 기존 `quality/` 증거를 덮어쓰지 않는다.
- 호스트 검증은 **`linecheck`**로 한다(`~/dev/audio/knowledge/plugin-rules.md`). REAPER와 Ableton Live는 쓰지 않는다. 기존 증거 파일의 호스트 기록은 고치지 않는다.
