// VU 바늘 스프링 검증: 99% 도달 300 ms ±10%, 오버슈트 2% 이하, 프레임레이트 독립.
// plugin/ee1176-ui/tests/needle_step.rs 와 같은 기준이다.
#include "ui/NeedleSpring.h"

#include <cmath>
#include <cstdio>

using eon::ds::NeedleSpring;

static int failures = 0;

static void Check(bool ok, const char* what, double got)
{
  std::printf("  [%s] %s (%.5f)\n", ok ? "PASS" : "FAIL", what, got);
  if (!ok)
    ++failures;
}

struct Trace
{
  float t99 = -1.f;
  float peak = 0.f;
  float last = 0.f;
};

// from -> to 계단 응답을 진행률(0..1)로 정규화해 잰다.
static Trace Run(float from, float to, float dt, float seconds)
{
  NeedleSpring s;
  s.Snap(from);
  Trace tr;
  const int steps = static_cast<int>(std::lround(seconds / dt));
  for (int i = 0; i < steps; ++i)
  {
    s.Step(to, dt);
    const float p = (s.position - from) / (to - from);
    if (tr.t99 < 0.f && p >= 0.99f)
      tr.t99 = static_cast<float>(i + 1) * dt;
    tr.peak = std::fmax(tr.peak, p);
  }
  tr.last = s.position;
  return tr;
}

int main()
{
  std::printf("ui_needle_spring_test\n");

  const Trace rise = Run(0.f, 1.f, 1.f / 240.f, 1.2f);
  Check(std::fabs(rise.t99 - 0.300f) <= 0.030f, "rise reaches 99% in 300 ms +/-10%", rise.t99);
  Check(rise.peak - 1.f <= 0.02f, "rise overshoot <= 2%", rise.peak - 1.f);

  const Trace fall = Run(1.f, 0.f, 1.f / 240.f, 1.2f);
  Check(std::fabs(fall.t99 - 0.300f) <= 0.030f, "fall reaches 99% in 300 ms +/-10%", fall.t99);
  Check(fall.peak - 1.f <= 0.02f, "fall overshoot <= 2%", fall.peak - 1.f);

  // 같은 0.5초를 서로 다른 프레임 간격으로 진행해도 같은 위치여야 한다.
  const float ref = Run(0.f, 1.f, 1.f / 120.f, 0.5f).last;
  for (const float fps : {30.f, 60.f})
  {
    const float got = Run(0.f, 1.f, 1.f / fps, 0.5f).last;
    Check(std::fabs(got - ref) < 1.0e-4f, "frame-rate independent position", got);
  }

  // 임계 감쇠 분기도 목표로 수렴한다.
  NeedleSpring crit;
  crit.zeta = 1.f;
  for (int i = 0; i < 240; ++i)
    crit.Step(1.f, 1.f / 120.f);
  Check(std::fabs(crit.position - 1.f) < 1.0e-3f, "critically damped branch settles", crit.position);

  // 피크 홀드: 1.5초 유지 뒤 떨어지고, 프레임 간격과 무관하다.
  for (const float fps : {30.f, 120.f})
  {
    eon::ds::PeakHold peak;
    peak.Step(6.f, 1.f / fps);
    const int holdSteps = static_cast<int>(std::lround(1.4f * fps));
    for (int i = 0; i < holdSteps; ++i)
      peak.Step(0.f, 1.f / fps);
    Check(peak.value == 6.f, "peak held for 1.4 s", peak.value);
    const int fallSteps = static_cast<int>(std::lround(1.2f * fps));
    for (int i = 0; i < fallSteps; ++i)
      peak.Step(0.f, 1.f / fps);
    // 유지 1.5초 + 낙하 약 1.1초(tau 1초) 뒤: 6 * exp(-1.1) = 2.0
    Check(std::fabs(peak.value - 2.0f) < 0.25f, "peak falls with a 1 s time constant", peak.value);
  }

  std::printf(failures == 0 ? "PASS\n" : "FAIL (%d)\n", failures);
  return failures == 0 ? 0 : 1;
}
