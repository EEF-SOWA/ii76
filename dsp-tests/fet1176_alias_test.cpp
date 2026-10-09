// ROADMAP.md Phase 7 "eon_dsp 기반 새츄레이션 anti-aliasing" 검증.
//
// FET 새츄레이션 스테이지의 aliasing을 등급별로 비교한다. 7 kHz 사인파를 쓰면
// 비선형이 만든 고조파(4차 28k, 5차 35k ...)가 Nyquist(24k)를 넘어 접혀서
// 7 kHz의 배수가 아닌 주파수(1k, 6k, 13k, 20k)에 alias로 나타난다. 입력이 순수
// 사인파이므로 그 위치의 에너지는 전부 aliasing이다.
//
// 2x 오버샘플링 등급은 기본파와 THD를 그대로 보존하면서 alias만 줄여야 한다
// (음색 보존이 ADAA 대신 오버샘플링을 택한 이유 — ROADMAP.md Phase 7 참고).
//
// 빌드: clang++ -std=c++20 -O2 -I ../plugin/Ee1176 -I ../third_party/eon_dsp fet1176_alias_test.cpp -o fet1176_alias_test

#include "FET1176Processor.hpp"
#include <cstdio>
#include <cmath>
#include <vector>

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr double kF0 = 7000.0;
constexpr int kRenderSamples = 96000;   // 2초
constexpr int kAnalyzeSamples = 48000;  // 뒤 1초만 분석(앞은 워밍업)
constexpr int kWarmUp = kRenderSamples - kAnalyzeSamples;

// Goertzel: 분석 구간이 정확히 정수 주기면 스펙트럴 누설 없이 진폭을 얻는다.
// 7 kHz @ 48 kHz → 7000 사이클/초이므로 1초 구간이 정수 주기다.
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

struct Metrics { double fundamental, thdPercent, aliasDbc; };

Metrics Analyze(const std::vector<float>& out)
{
  Metrics m{};
  m.fundamental = Goertzel(out, kWarmUp, kF0);
  double h = 0.0;
  for (int n = 2; n <= 3; n++) { const double a = Goertzel(out, kWarmUp, n * kF0); h += a * a; }
  m.thdPercent = 100.0 * std::sqrt(h) / m.fundamental;

  // 7 kHz의 배수가 아닌 곳 = alias. 4차/5차/6차/7차 고조파의 접힘 위치.
  double alias = 0.0;
  for (double f : {1000.0, 6000.0, 13000.0, 20000.0})
  {
    const double a = Goertzel(out, kWarmUp, f);
    alias += a * a;
  }
  alias = std::sqrt(alias);
  m.aliasDbc = 20.0 * std::log10(alias / m.fundamental + 1e-30);
  return m;
}

std::vector<float> Render(SatQuality quality, float inputDb)
{
  FET1176Processor comp;
  comp.setRatio(CompRatio::R4_1);
  comp.setAttackSec(300e-6f);
  comp.setReleaseSec(300e-3f);
  comp.setInputDb(inputDb);
  comp.setOutputDb(0.0f);
  comp.setMix(1.0f);
  comp.setSatQuality(quality);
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
  std::printf("=== 새츄레이션 aliasing 등급 비교 (ROADMAP.md Phase 7) ===\n");
  std::printf("입력: 7 kHz 사인파, Ratio 4:1, Mix 100%%. alias bin = 1k/6k/13k/20k (7 kHz의 배수 아님)\n\n");

  for (float inputDb : {10.0f, 20.0f})
  {
    const auto base = Analyze(Render(SatQuality::BaseRate, inputDb));
    const auto os2x = Analyze(Render(SatQuality::Oversampled2x, inputDb));
    const auto os4x = Analyze(Render(SatQuality::Oversampled4x, inputDb));
    const double improvementDb = base.aliasDbc - os2x.aliasDbc;
    const double improvement4xDb = base.aliasDbc - os4x.aliasDbc;
    const double fundDeltaDb = 20.0 * std::log10(os2x.fundamental / base.fundamental);
    const double thdDelta = std::fabs(os2x.thdPercent - base.thdPercent);

    const bool aliasOk = improvementDb >= 15.0;
    const bool alias4xOk = improvement4xDb >= 30.0;   // 4x는 2x보다 높은 등급 — 최소 30 dB 개선
    const bool fundOk = std::fabs(fundDeltaDb) < 0.5;     // 기본파 = 음색 보존
    const bool thdOk = thdDelta < 0.5;                    // THD(%) 절대 변화 < 0.5
    allPass = allPass && aliasOk && alias4xOk && fundOk && thdOk;

    std::printf("입력 %+5.1f dB\n", static_cast<double>(inputDb));
    std::printf("  BaseRate     : fund=%9.6f  THD=%6.3f%%  alias=%8.2f dBc\n",
                base.fundamental, base.thdPercent, base.aliasDbc);
    std::printf("  Oversampled2x: fund=%9.6f  THD=%6.3f%%  alias=%8.2f dBc\n",
                os2x.fundamental, os2x.thdPercent, os2x.aliasDbc);
    std::printf("  Oversampled4x: fund=%9.6f  THD=%6.3f%%  alias=%8.2f dBc\n",
                os4x.fundamental, os4x.thdPercent, os4x.aliasDbc);
    std::printf("  개선: alias %+.2f dB (>=15 필요) %s\n", improvementDb, aliasOk ? "OK" : "FAIL");
    std::printf("  개선(4x): alias %+.2f dB (>=30 필요) %s\n", improvement4xDb, alias4xOk ? "OK" : "FAIL");
    std::printf("  보존: 기본파 %+.3f dB (<0.5), THD 차 %.3f%% (<0.5) %s\n\n",
                fundDeltaDb, thdDelta, (fundOk && thdOk) ? "OK" : "FAIL");
  }

  std::printf("%s\n", allPass ? "전체 통과" : "일부 실패 — 위 FAIL 항목 확인 필요");
  return allPass ? 0 : 1;
}
