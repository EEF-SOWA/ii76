// ROADMAP.md Phase 3 완료 기준 검증: All-Buttons-In('British') 모드가 50 Hz
// 사인파에서 정상 모드보다 강한 왜곡 패턴을 만들어야 한다.
//
// 50 Hz는 어택/릴리즈 시정수보다 주기가 길어 사이클 안에서 GR이 펌핑하므로
// 실물 1176 all-buttons 특유의 "grunt" 왜곡이 저차 고조파로 드러난다.
// 입력이 순수 사인파이므로 고조파 에너지는 전부 플러그인이 만든 것이다.
//
// 빌드: run-all.sh 참고

#include "FET1176Processor.hpp"
#include <cstdio>
#include <cmath>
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

    // 게이트: all-buttons 모드는 문서상 정상 모드보다 왜곡이 커야 한다.
    const bool thdOk = allBtn.thdPercent > normal.thdPercent;
    allPass = allPass && thdOk;
    std::printf("  all-buttons THD > normal THD: %s\n\n", thdOk ? "OK" : "FAIL");
  }

  std::printf("%s\n", allPass ? "전체 통과" : "일부 실패");
  return allPass ? 0 : 1;
}
