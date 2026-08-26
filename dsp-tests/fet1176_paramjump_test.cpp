// ROADMAP.md Phase 5 스레드 안전/오디오 품질 감사에서 나온 항목:
// "파라미터를 재생 중에 바꿨을 때 게인이 한 샘플 만에 점프하면 딸깍 소리가 난다".
//
// Ratio 전환과 All-Buttons-In 토글은 threshold와 ratio를 동시에 바꾸므로
// 스무딩이 없으면 grDb가 순간적으로 몇 dB씩 튄다. 여기서는 샘플 간 최대
// 변화량(1차 차분)을 재서 그 불연속이 실제로 억제되는지 검증한다.
//
// 빌드: clang++ -std=c++17 -O2 -I ../plugin/Ee1176 fet1176_paramjump_test.cpp -o fet1176_paramjump_test

#include "FET1176Processor.hpp"
#include <cstdio>
#include <cmath>
#include <vector>
#include <functional>

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr double kToneFreqHz = 100.0; // 저주파일수록 샘플 간 자연 변화가 작아 점프가 잘 드러난다

// 정상상태에 도달시킨 뒤, 중간에 파라미터를 바꾸고 출력의 샘플 간 최대 변화량을 잰다.
// 사인파 자체의 자연스러운 기울기와 비교하기 위해, 파라미터를 바꾸지 않은
// 경우의 최대 변화량도 함께 반환한다.
struct JumpResult
{
  double withChange;
  double baseline;
};

JumpResult MeasureMaxSampleJump(const std::function<void(FET1176Processor&)>& applyChange)
{
  auto run = [&](bool doChange) {
    FET1176Processor comp;
    comp.setRatio(CompRatio::R4_1);
    comp.setAttackSec(300e-6f);
    comp.setReleaseSec(300e-3f);
    comp.setInputDb(20.0f); // 임계값(-24dBFS)을 확실히 넘겨 GR이 걸리게 한다
    comp.prepare(kSampleRate);

    const float amplitude = 0.3f;
    // 전환 시점이 사인파의 피크 근처에 오도록 1/4 주기를 더한다.
    // 정확히 정수 주기(=0 교차점)에서 전환하면 게인이 아무리 튀어도
    // 0 x 무엇 = 0 이라 불연속이 출력에 전혀 드러나지 않는다.
    const int quarterPeriod = static_cast<int>(kSampleRate / kToneFreqHz) / 4;
    const int warmup = static_cast<int>(kSampleRate * 1.0) + quarterPeriod;
    float lastWarmupOut = 0.0f;
    for (int i = 0; i < warmup; i++)
    {
      float s = amplitude * static_cast<float>(std::sin(2.0 * M_PI * kToneFreqHz * i / kSampleRate));
      float* ch[1] = { &s };
      comp.process(ch, 1, 1);
      lastWarmupOut = s;
    }

    if (doChange)
      applyChange(comp);

    // 전환 직후 50ms 구간에서 샘플 간 최대 변화량 측정.
    // 중요: 비교를 warmup의 *마지막 출력*에서 시작해야 한다. 파라미터 변경으로
    // 인한 불연속은 정확히 그 경계(마지막 warmup 샘플 → 첫 측정 샘플)에서
    // 일어나므로, 측정 구간 내부만 보면 정작 잡아야 할 점프를 놓친다.
    const int N = static_cast<int>(kSampleRate * 0.05);
    double maxJump = 0.0;
    float prev = lastWarmupOut;
    for (int i = 0; i < N; i++)
    {
      float s = amplitude * static_cast<float>(std::sin(2.0 * M_PI * kToneFreqHz * (warmup + i) / kSampleRate));
      float* ch[1] = { &s };
      comp.process(ch, 1, 1);
      maxJump = std::max(maxJump, std::fabs(static_cast<double>(s) - static_cast<double>(prev)));
      prev = s;
    }
    return maxJump;
  };

  return { run(true), run(false) };
}
} // namespace

int main()
{
  std::printf("=== 파라미터 전환 시 게인 불연속(클릭) 검증 ===\n");
  std::printf("샘플 간 최대 변화량을 잰다. 파라미터를 바꾼 경우가 안 바꾼 경우(baseline,\n");
  std::printf("사인파 자체의 자연스러운 기울기)보다 크게 튀지 않아야 클릭이 없는 것이다.\n\n");

  bool allPass = true;

  struct Case
  {
    const char* label;
    std::function<void(FET1176Processor&)> change;
  };

  // 참고: "Ratio 4:1 -> 20:1"은 스무딩이 없어도 점프가 거의 없다. 비율이 오르면
  // 임계값도 함께 올라가는 테이블(ratioThresholdDb) 때문에 GR 변화량이 서로
  // 상쇄되기 때문이다(4:1에서 GR 25.08dB, 20:1에서 25.12dB). 반면
  // All-Buttons-In은 임계값을 6dB *낮추면서* 비율을 16:1로 올려 두 효과가
  // 같은 방향으로 겹치므로 GR이 25dB->37dB로 크게 튄다 — 스무딩을 빼면
  // 이 케이스가 baseline의 20배 이상으로 FAIL하는 것을 확인했다.
  const Case cases[] = {
    { "Ratio 4:1 -> 20:1", [](FET1176Processor& c) { c.setRatio(CompRatio::R20_1); } },
    { "All-Buttons-In ON", [](FET1176Processor& c) { c.setAllButtonsIn(true); } },
    { "Input +20dB -> 0dB", [](FET1176Processor& c) { c.setInputDb(0.0f); } },
    { "Mix 100% -> 0%",     [](FET1176Processor& c) { c.setMix(0.0f); } },
  };

  for (const auto& c : cases)
  {
    const JumpResult r = MeasureMaxSampleJump(c.change);
    // 전환으로 인한 추가 점프가 baseline의 2배를 넘지 않으면 통과로 본다.
    // (스무딩이 없으면 수십 배로 튄다)
    const bool ok = r.withChange <= r.baseline * 2.0 + 1e-6;
    allPass = allPass && ok;

    std::printf("[%s]\n", c.label);
    std::printf("  전환 시 최대 샘플 간 변화 = %.6f (baseline %.6f, 비율 %.2fx)  %s\n\n",
                r.withChange, r.baseline,
                r.baseline > 0.0 ? r.withChange / r.baseline : 0.0,
                ok ? "OK" : "FAIL");
  }

  std::printf("%s\n", allPass ? "전체 통과" : "일부 실패 — 스무딩이 빠진 파라미터가 있는지 확인 필요");
  return allPass ? 0 : 1;
}
