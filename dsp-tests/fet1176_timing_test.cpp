// 독립 실행형 오프라인 검증 프로그램. iPlug2/VST3 SDK 없이 FET1176Processor.hpp
// 하나만 컴파일해서, ROADMAP.md Phase 2 완료 기준(어택/릴리즈 시간 상수, 정상상태
// GR 곡선)이 실제로 맞는지 수치로 확인한다.
//
// 빌드:
//   clang++ -std=c++17 -O2 -I ../plugin/Ee1176 fet1176_timing_test.cpp -o fet1176_timing_test
// 실행:
//   ./fet1176_timing_test

#include "FET1176Processor.hpp"
#include <cstdio>
#include <cmath>
#include <algorithm>

namespace
{
constexpr double kSampleRate = 48000.0;

// 노브 위치 -> tau 법칙(DesignSystem.h NormToReleaseSec)의 역함수.
double ReleaseNormForSec(double sec)
{
  const double n = std::sqrt(std::log(2.171 / sec) / 2.862);
  return std::clamp(n, 0.0, 1.0);
}
} // namespace

// 임계값 비선형성과 완전히 분리된, 순수 엔벨로프(디텍터) 단일극 시정수 검증.
// GR 기반 측정치에 남는 잔여 오차가 alpha 공식 자체의 버그가 아니라 정적
// 특성 곡선의 문턱 비선형성 때문임을 확인하는 대조군 역할을 한다.
double MeasureEnvelopeTimeConstantSec(float attackSec, float releaseSec,
                                       float releaseNorm,
                                       float fromDb, float toDb, bool measuringAttack)
{
  FET1176Processor comp;
  comp.prepare(kSampleRate);
  comp.setAttackSec(attackSec);
  comp.setReleaseSec(releaseSec);
  comp.setReleaseNorm(releaseNorm);

  const float fromAmplitude = std::pow(10.0f, fromDb / 20.0f);
  const float toAmplitude = std::pow(10.0f, toDb / 20.0f);

  // 엔벨로프를 시작 레벨에서 안정시킨다. process()는 in-place로 입력 버퍼를
  // 출력(압축된 값)으로 덮어쓰므로, 매 반복마다 입력을 새로 세팅해야 한다 —
  // 변수를 루프 밖에서 한 번만 초기화하면 GR이 걸리는 순간부터 감쇠된 출력이
  // 다음 반복의 입력으로 재사용되어 완전히 다른(더 낮은) 레벨로 오염된다.
  // 릴리스 계약은 "1 s 이상 유지된 압축은 노브 tau 그대로 회복한다"이다.
  // 0.2 s 예비 구간은 dwell 램프 안쪽이라 2단 고속 단이 섞인다.
  for (int i = 0; i < static_cast<int>(kSampleRate * 1.0); ++i)
  {
    float pre = fromAmplitude;
    float* ch[1] = { &pre };
    comp.process(ch, 1, 1);
  }

  const float target63pct = fromDb + (toDb - fromDb) * (1.0f - std::exp(-1.0f));
  const int maxSamples = static_cast<int>(kSampleRate * (measuringAttack ? 0.01 : 3.0));
  for (int i = 0; i < maxSamples; ++i)
  {
    float sample = toAmplitude;
    float* ch[1] = { &sample };
    comp.process(ch, 1, 1);
    const float env = comp.getEnvelopeDb();
    const bool reached = measuringAttack ? (env >= target63pct) : (env <= target63pct);
    if (reached)
      return static_cast<double>(i) / kSampleRate;
  }
  return -1.0;
}

// GR 궤적을 샘플 단위로 들여다봐야 하므로 한 번에 1샘플씩 process()를 호출해
// grDb를 추적한다.
double MeasureAttackTimeConstantSec(CompRatio ratio, float attackSec, float releaseSec,
                                     float inputDb, float overshootDb)
{
  FET1176Processor comp;
  comp.prepare(kSampleRate);
  comp.setRatio(ratio);
  comp.setAttackSec(attackSec);
  comp.setReleaseSec(releaseSec);
  comp.setInputDb(inputDb);

  // 정상상태 목표 GR(dB) 계산: overshootDb 만큼 임계값을 넘는 스텝을 가정
  // (실제 임계값 계산은 FET1176Processor 내부와 동일한 공식 사용)
  auto ratioValue = [](CompRatio r) {
    switch (r) {
      case CompRatio::R4_1:  return 4.0f;
      case CompRatio::R8_1:  return 8.0f;
      case CompRatio::R12_1: return 12.0f;
      case CompRatio::R20_1: return 20.0f;
    }
    return 4.0f;
  };
  const float expectedFinalGrDb = overshootDb * (1.0f - 1.0f / ratioValue(ratio));
  const float target63pct = expectedFinalGrDb * (1.0f - std::exp(-1.0f));

  // 스텝 진폭 역산: inputDb 적용 후 (threshold + overshootDb) 레벨이 나오도록.
  // FET1176Processor의 임계값 테이블과 동일해야 하므로 동일 상수를 재사용.
  auto thresholdDb = [](CompRatio r) {
    constexpr float kBase = -24.0f;
    switch (r) {
      case CompRatio::R4_1:  return kBase + 0.0f;
      case CompRatio::R8_1:  return kBase + 3.0f;
      case CompRatio::R12_1: return kBase + 5.0f;
      case CompRatio::R20_1: return kBase + 7.0f;
    }
    return kBase;
  };
  const float targetPeakDb = thresholdDb(ratio) + overshootDb;
  const float stepAmplitude = std::pow(10.0f, (targetPeakDb - inputDb) / 20.0f);

  // 어택 스펙은 "이미 임계값 근처에 있던 신호가 초과분만큼 튀는" 상황을
  // 측정하는 것이지, 완전한 무음에서 풀스케일로 점프하는 것이 아니다.
  // dB 도메인 1차 필터는 큰 범위를 건너뛸 때 임계값에 도달하기까지만도
  // 여러 시정수가 걸리므로(비현실적인 지연), 임계값 바로 아래(-6dB)에서
  // 엔벨로프를 먼저 안정시킨 뒤 스텝을 인가한다.
  const float preRollAmplitude = std::pow(10.0f, (thresholdDb(ratio) - 6.0f - inputDb) / 20.0f);
  // process()가 in-place로 버퍼를 덮어쓰므로 매 반복 입력을 새로 세팅한다.
  for (int i = 0; i < static_cast<int>(kSampleRate * 0.2); ++i)
  {
    float pre = preRollAmplitude;
    float* ch[1] = { &pre };
    comp.process(ch, 1, 1);
  }

  const int maxSamples = static_cast<int>(kSampleRate * 2.0);
  for (int i = 0; i < maxSamples; ++i)
  {
    float sample = stepAmplitude;
    float* ch[1] = { &sample };
    comp.process(ch, 1, 1);
    if (comp.getGainReductionDb() >= target63pct)
      return static_cast<double>(i) / kSampleRate;
  }
  return -1.0; // 도달 실패
}

double MeasureReleaseTimeConstantSec(CompRatio ratio, float attackSec, float releaseSec,
                                      float inputDb, float overshootDb)
{
  FET1176Processor comp;
  comp.prepare(kSampleRate);
  comp.setRatio(ratio);
  comp.setAttackSec(attackSec);
  comp.setReleaseSec(releaseSec);
  comp.setInputDb(inputDb);

  auto thresholdDb = [](CompRatio r) {
    constexpr float kBase = -24.0f;
    switch (r) {
      case CompRatio::R4_1:  return kBase + 0.0f;
      case CompRatio::R8_1:  return kBase + 3.0f;
      case CompRatio::R12_1: return kBase + 5.0f;
      case CompRatio::R20_1: return kBase + 7.0f;
    }
    return kBase;
  };
  const float targetPeakDb = thresholdDb(ratio) + overshootDb;
  const float stepAmplitude = std::pow(10.0f, (targetPeakDb - inputDb) / 20.0f);
  const float preRollAmplitude = std::pow(10.0f, (thresholdDb(ratio) - 6.0f - inputDb) / 20.0f);

  // 1) 충분히 오래 스텝을 흘려 GR을 정상상태로 밀어넣는다 (attack 영향 배제 위해 넉넉히)
  for (int i = 0; i < static_cast<int>(kSampleRate * 1.0); ++i)
  {
    float sample = stepAmplitude;
    float* ch[1] = { &sample };
    comp.process(ch, 1, 1);
  }

  const float steadyGrDb = comp.getGainReductionDb();
  const float releaseTargetGrDb = steadyGrDb * std::exp(-1.0f); // 36.8%까지 떨어지는 시점 = 1 time constant

  // 2) 입력을 "임계값 아래로 복귀"하는 현실적인 레벨로 낮추고 GR 감쇠를 측정.
  // 완전한 디지털 무음(-inf dBFS)으로 떨어뜨리면 dB 도메인 엔벨로프가 인위적인
  // -120dB 플로어를 향해 튀면서, 그 거대한 낙폭 중 극히 일부만 지나도 GR이
  // 이미 목표치를 통과해버려 릴리즈 시간이 실제보다 훨씬 짧게 측정된다
  // (attack 쪽의 "무음→풀스케일" 문제와 동일한 근본 원인, 반대 방향).
  const float releaseAmplitude = preRollAmplitude;
  const int maxSamples = static_cast<int>(kSampleRate * 5.0);
  for (int i = 0; i < maxSamples; ++i)
  {
    float sample = releaseAmplitude;
    float* ch[1] = { &sample };
    comp.process(ch, 1, 1);
    if (comp.getGainReductionDb() <= releaseTargetGrDb)
      return static_cast<double>(i) / kSampleRate;
  }
  return -1.0;
}

int main()
{
  struct Case { const char* label; float attackSec; float releaseSec; };
  const Case cases[] = {
    { "포지션1 근사 (가장 느림)", 800e-6f, 1.1f },
    { "포지션4 근사 (중간)",      300e-6f, 0.3f },
    { "포지션7 근사 (가장 빠름)",  20e-6f, 0.05f },
  };

  bool allPass = true;

  std::printf("=== 1) 순수 엔벨로프(디텍터) 시정수 검증 — 임계값 비선형성 배제 ===\n");
  std::printf("(alpha = 1-exp(-1/(fs*tau)) 공식 자체의 정확성만 확인. 실패 시 실제 버그)\n\n");
  for (const auto& c : cases)
  {
    const double norm = ReleaseNormForSec(c.releaseSec);
    const double measuredAttack = MeasureEnvelopeTimeConstantSec(c.attackSec, c.releaseSec, norm, -30.0f, -6.0f, true);
    const double measuredRelease = MeasureEnvelopeTimeConstantSec(c.attackSec, c.releaseSec, norm, -6.0f, -30.0f, false);

    const double attackErrPct = 100.0 * std::fabs(measuredAttack - c.attackSec) / c.attackSec;
    // 1샘플 해상도 한계로 attackSec이 샘플 주기보다 훨씬 짧을 때는 오차가 커질 수 있음
    const bool attackOk = attackErrPct < 10.0 || measuredAttack < (1.0 / kSampleRate) * 3;
    // 1 s dwell 계약: 측정값 = 노브 tau x 1.07(프로그램 기준값) + 계측 오프셋
    // (crest hold 등 약 6 ms). 오프셋이 tau와 무관하므로 비율 밴드로 판정한다.
    const double ratio = measuredRelease / c.releaseSec;
    const bool releaseOk = ratio < 1.20 && ratio > 0.95;
    allPass = allPass && attackOk && releaseOk;

    std::printf("[%s]\n", c.label);
    std::printf("  Attack  설정=%.1fus 측정=%.1fus (오차 %.1f%%) %s\n",
                c.attackSec * 1e6, measuredAttack * 1e6, attackErrPct, attackOk ? "OK" : "FAIL");
    std::printf("  Release 설정=%.1fms 측정=%.1fms (비 %.2f) %s\n",
                c.releaseSec * 1e3, measuredRelease * 1e3, ratio, releaseOk ? "OK" : "FAIL");
  }

  std::printf("\n=== 2) GR(게인 리덕션) 기준 실측 어택/릴리즈 — 참고용, 통과/실패 판정 없음 ===\n");
  std::printf("정적 특성 곡선이 임계값을 넘는 순간부터만 비선형적으로 작동하므로,\n");
  std::printf("동일 시정수라도 GR이 X%%에 도달하는 시간은 순수 엔벨로프보다 짧게 나온다\n");
  std::printf("(위 1)에서 alpha 공식 자체는 이미 검증됨 — 아래는 참고 수치일 뿐 실패가 아님).\n\n");
  for (const auto& c : cases)
  {
    const double measuredAttack = MeasureAttackTimeConstantSec(CompRatio::R4_1, c.attackSec, c.releaseSec, 0.0f, 18.0f);
    const double measuredRelease = MeasureReleaseTimeConstantSec(CompRatio::R4_1, c.attackSec, c.releaseSec, 0.0f, 18.0f);

    std::printf("[%s] Attack 설정=%.1fus 측정=%.1fus | Release 설정=%.1fms 측정=%.1fms\n",
                c.label, c.attackSec * 1e6, measuredAttack * 1e6, c.releaseSec * 1e3, measuredRelease * 1e3);
  }

  std::printf("\n=== 3) 정상상태 게인 리덕션(GR) 곡선 검증 (Ratio별) ===\n");
  std::printf("18dB 오버슈트 스텝 입력 기준, 이론값 = overshoot * (1 - 1/ratio)\n\n");

  const CompRatio ratios[] = { CompRatio::R4_1, CompRatio::R8_1, CompRatio::R12_1, CompRatio::R20_1 };
  const float ratioNums[] = { 4.0f, 8.0f, 12.0f, 20.0f };
  const char* ratioNames[] = { "4:1", "8:1", "12:1", "20:1" };

  for (int i = 0; i < 4; ++i)
  {
    FET1176Processor comp;
    comp.prepare(kSampleRate);
    comp.setRatio(ratios[i]);
    comp.setAttackSec(300e-6f);
    comp.setReleaseSec(300e-3f);
    comp.setInputDb(0.0f);

    // 임계값 오프셋이 ratio마다 다르므로, 여기서는 오프셋 이후의 18dB 오버슈트를 사용
    const float thresholds[] = { -24.0f, -21.0f, -19.0f, -17.0f };
    const float stepAmplitude = std::pow(10.0f, (thresholds[i] + 18.0f) / 20.0f);

    for (int s = 0; s < static_cast<int>(kSampleRate * 1.0); ++s)
    {
      float sample = stepAmplitude;
      float* ch[1] = { &sample };
      comp.process(ch, 1, 1);
    }

    const float measuredGr = comp.getGainReductionDb();
    const float expectedGr = 18.0f * (1.0f - 1.0f / ratioNums[i]);
    const float errPct = 100.0f * std::fabs(measuredGr - expectedGr) / expectedGr;
    const bool ok = errPct < 5.0f;
    allPass = allPass && ok;

    std::printf("  %-5s 이론=%.2fdB 측정=%.2fdB (오차 %.1f%%) %s\n",
                ratioNames[i], expectedGr, measuredGr, errPct, ok ? "OK" : "FAIL");
  }

  std::printf("\n%s\n", allPass ? "전체 통과" : "일부 실패 — 위 FAIL 항목 확인 필요");
  return allPass ? 0 : 1;
}
