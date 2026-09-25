# U0 baseline result

실행일: 2026-09-22
조건: 48 kHz, stereo, block size 512, 동일 normalized knob positions
판정 범위: diagnostic baseline only. UAD와 ii76의 음색 일치 합격 판정은 아직 하지 않는다.

## 실행 증거

| DUT | binary SHA-256 | host SHA-256 | run ID | scenarios |
| --- | --- | --- | --- | --- |
| UADx 1176 | `3554ae3ebe602a83afcc7e66d8a1691f5b1e611fb221edaa35af22b208730f03` | `232a1a0ca093c9ed13365fe1e9db0de91003d9d6a2774fe32254e338a6eb9f8a` | `979209fa9cbcb0a00a7fe7e03cda5c199ea58ea5edc210a5e901dc77e6c698d1` | 7/7 pass |
| EE-1176 current | `e929eb0e3a5cb04b8b90128629a6795eacd6746c7316f99654efd35e419fec3a` | `232a1a0ca093c9ed13365fe1e9db0de91003d9d6a2774fe32254e338a6eb9f8a` | `829ddd5dc4b2d538ee6ccd8002628345044410384bb83c3042c38ac9cdb14fda` | 7/7 pass |

두 render 모두 `soundcraft` 계약을 통과했고 non-finite 출력은 0이었다. 이 결과는 호스트 렌더와 안전성 증거이며, 음색 일치 증거는 아니다.

## 관찰된 차이

외부 RMS gain-match에 필요한 보정량은 시나리오별로 `15.0–26.3 dB`였다. 이는 UAD와 ii76의 같은 normalized knob position이 같은 dB gain 또는 같은 compression amount를 뜻하지 않는다는 직접 증거다.

| 시나리오 | RMS match | THD UAD | THD ii76 | ii76-UAD THD | ii76-UAD non-harmonic residual |
| --- | ---: | ---: | ---: | ---: | ---: |
| 4:1, -18 dBFS | +15.0 dB | 0.088% | 0.594% | +0.506%p | +13.49 dB |
| 8:1, -18 dBFS | +15.3 dB | 0.085% | 0.590% | +0.505%p | +14.44 dB |
| 12:1, -6 dBFS | +22.3 dB | 0.580% | 28.238% | +27.658%p | +41.63 dB |
| 20:1, -6 dBFS | +22.2 dB | 0.593% | 28.239% | +27.646%p | +40.28 dB |
| All Button, -6 dBFS | +26.3 dB | 0.833% | 28.239% | +27.406%p | +35.29 dB |
| 7 kHz hot | +20.4 dB | 1.402% | 32.807% | +31.406%p | +20.17 dB |
| 50 Hz + 1 kHz | +16.2 dB | IMD 1.596% | IMD 24.958% | +23.362%p | — |

`non-harmonic residual`은 7 kHz fixture의 alias proxy다. 값이 덜 음수일수록 비조화 성분이 많다.

## 다음 구현 판단

이 결과만으로 UAD를 목표로 하는 계수를 고정하지 않는다. 먼저 다음 두 가지를 측정해야 한다.

1. UAD Input/Output position sweep에서 실제 출력 레벨과 steady-state GR을 분리 기록한다.
2. ii76에서도 같은 target GR과 output level을 맞춘 뒤 harmonic/IMD를 다시 비교한다.

그 후 가장 큰 차이인 hot/all-button의 과도한 현재 THD와 alias residual을 `input amplifier → FET cell → output amplifier` 분리 구조에서 보정한다. 기존 2x FIR 자체는 유지하고, 새 비선형 stage도 같은 anti-alias 경로 안에 둔다.

상세 비교 표는 실행 시 생성한 `/tmp/ii76-u0-comparison.json`에 있으며, 재현 명령은 이 디렉터리의 `README.md`에 있다.
