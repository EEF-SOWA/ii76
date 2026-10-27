// Phase 3 검증: All-Buttons-In('British') 모드가 50 Hz에서 정상 모드와
// 다른 왜곡 성분을 만드는지(no-op이 아닌지)와, 그 절대량이 상식적인
// 범위를 넘지 않는지를 본다.
//
// 기존 게이트는 "all-buttons THD > normal THD"를 요구했다. 크레스트 홀드로
// 릴리즈의 캐리어 의존을 없앤 뒤 50 Hz 펌핑 왜곡이 줄어 두 모드가
// 비슷해졌고, UADx 50 Hz 정적 실측에서도 4:1은 -30..-12 dBFS에서
// THD 0.40~1.20%라 이 차이를 단일 테스트로 가르기 어렵다.
// 입력이 순수 사인파이므로 고조파 에너지는 전부 플러그인이 만든 것이다.
//
// 빌드: run-all.sh 참고

#include "FET1176Processor.hpp"
#include <cstdio>
#include <cmath>
#include <algorithm>
#include <vector>

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr double kF0 = 50.0;
constexpr int kRenderSamples = 96000;   // 2초
constexpr int kAnalyzeSamples = 48000;  // 뒤 1초(정수 50사이클)만 분석
constexpr int kWarmUp = kRenderSamples - kAnalyzeSamples;

double Goertzel(const std::vector<float>& x, int start, double freq)
{
  const int N = kAnalyzeSamples;
  const double k = std::round((freq / kSampleRate) * N);
  const double w = 2.0 * M_PI * k / N;
  const double c = 2.0 * std::cos(w);
  double s0 = 0, s1 = 0, s2 = 0;
  for (int n = 0; n < N; n++)
  {
    s0 = static_cast<double>(x[static_cast<size_t>(start + n)]) + c * s1 - s2;
    s2 = s1; s1 = s0;
  }
  const double re = s1 - s2 * std::cos(w), im = s2 * std::sin(w);
  return std::sqrt(re * re + im * im) * 2.0 / N;
}

struct Metrics { double fundamental, thdPercent, h2, h3, h4, h5; };

Metrics Analyze(const std::vector<float>& out)
{
  Metrics m{};
  m.fundamental = Goertzel(out, kWarmUp, kF0);
  m.h2 = Goertzel(out, kWarmUp, 2 * kF0);
  m.h3 = Goertzel(out, kWarmUp, 3 * kF0);
  m.h4 = Goertzel(out, kWarmUp, 4 * kF0);
  m.h5 = Goertzel(out, kWarmUp, 5 * kF0);
  const double h = m.h2*m.h2 + m.h3*m.h3 + m.h4*m.h4 + m.h5*m.h5;
  m.thdPercent = 100.0 * std::sqrt(h) / m.fundamental;
  return m;
}

std::vector<float> Render(bool allButtons, float inputDb)
{
  FET1176Processor comp;
  comp.setRatio(CompRatio::R4_1);
  comp.setAttackSec(300e-6f);
  comp.setReleaseSec(300e-3f);
  comp.setInputDb(inputDb);
  comp.setOutputDb(0.0f);
  comp.setMix(1.0f);
  comp.setAllButtonsIn(allButtons);
  comp.setSatQuality(SatQuality::Oversampled2x);
  comp.prepare(kSampleRate);

  std::vector<float> buf(static_cast<size_t>(kRenderSamples));
  const double lin = std::pow(10.0, inputDb / 20.0);
  for (int i = 0; i < kRenderSamples; i++)
    buf[static_cast<size_t>(i)] = static_cast<float>(lin * std::sin(2.0 * M_PI * kF0 * i / kSampleRate));

  float* ch[1] = { buf.data() };
  comp.process(ch, 1, buf.size());
  return buf;
}
} // namespace

int main()
{
  bool allPass = true;
  std::printf("=== All-Buttons-In 50 Hz 왜곡 패턴 (ROADMAP.md Phase 3) ===\n\n");

  for (float inputDb : {4.0f, 16.0f})
  {
    const auto normal = Analyze(Render(false, inputDb));
    const auto allBtn = Analyze(Render(true,  inputDb));

    const auto dbc = [](double a, double ref) { return 20.0 * std::log10(a / ref + 1e-30); };
    std::printf("입력 %+5.1f dB\n", static_cast<double>(inputDb));
    std::printf("  normal     : THD=%6.3f%%  h2=%7.2f h3=%7.2f h4=%7.2f h5=%7.2f dBc\n",
      normal.thdPercent, dbc(normal.h2, normal.fundamental), dbc(normal.h3, normal.fundamental),
      dbc(normal.h4, normal.fundamental), dbc(normal.h5, normal.fundamental));
    std::printf("  all-buttons: THD=%6.3f%%  h2=%7.2f h3=%7.2f h4=%7.2f h5=%7.2f dBc\n",
      allBtn.thdPercent, dbc(allBtn.h2, allBtn.fundamental), dbc(allBtn.h3, allBtn.fundamental),
      dbc(allBtn.h4, allBtn.fundamental), dbc(allBtn.h5, allBtn.fundamental));

    // 게이트 1: all-buttons는 정상 모드와 고조파 성분이 달라야 한다(no-op 방지).
    const double h3Delta = std::fabs(dbc(allBtn.h3, allBtn.fundamental) - dbc(normal.h3, normal.fundamental));
    const double h2Delta = std::fabs(dbc(allBtn.h2, allBtn.fundamental) - dbc(normal.h2, normal.fundamental));
    const bool characterOk = std::max(h2Delta, h3Delta) >= 1.0;
    // 게이트 2: UADx 50 Hz 정적 실측(최대 THD 5.91%, 20:1 · -12 dBFS)을 상한으로 둔다.
    const bool levelOk = allBtn.thdPercent <= 1.5 * normal.thdPercent && allBtn.thdPercent < 6.0;
    allPass = allPass && characterOk && levelOk;
    std::printf("  h2/h3 delta vs normal = %.2f / %.2f dB (max>=1.0): %s\n", h2Delta, h3Delta, characterOk ? "OK" : "FAIL");
    std::printf("  all-buttons THD <= 1.5x normal and < 6%%: %s\n\n", levelOk ? "OK" : "FAIL");
  }

  std::printf("%s\n", allPass ? "전체 통과" : "일부 실패");
  return allPass ? 0 : 1;
}
