// U2 revision profile regression test.
// Rev E preserves the U1 baseline while Rev A exposes a deterministic,
// higher-color profile. The numbers are behavior checks, not UAD calibration.

#include "FET1176Processor.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr double kToneHz = 1000.0;
constexpr int kWarmup = 48000;
constexpr int kAnalyze = 48000;

double Goertzel(const std::vector<float>& samples, double frequency)
{
  const double k = std::round((frequency / kSampleRate) * kAnalyze);
  const double w = 2.0 * M_PI * k / kAnalyze;
  const double coeff = 2.0 * std::cos(w);
  double s0 = 0.0, s1 = 0.0, s2 = 0.0;
  for (int i = 0; i < kAnalyze; ++i)
  {
    s0 = static_cast<double>(samples[static_cast<size_t>(kWarmup + i)]) + coeff * s1 - s2;
    s2 = s1;
    s1 = s0;
  }
  const double real = s1 - s2 * std::cos(w);
  const double imag = s2 * std::sin(w);
  return std::sqrt(real * real + imag * imag) * 2.0 / kAnalyze;
}

double RenderThd(RevisionProfile revision)
{
  FET1176Processor comp;
  comp.setRevision(revision);
  comp.setInputDb(20.0f);
  comp.setOutputDb(-10.0f);
  comp.setRatio(CompRatio::R4_1);
  comp.setAttackSec(300.0e-6f);
  comp.setReleaseSec(300.0e-3f);
  comp.setSatQuality(SatQuality::BaseRate);
  comp.prepare(kSampleRate);

  std::vector<float> samples(static_cast<size_t>(kWarmup + kAnalyze));
  const double amplitude = std::pow(10.0, -18.0 / 20.0);
  for (int i = 0; i < static_cast<int>(samples.size()); ++i)
    samples[static_cast<size_t>(i)] = static_cast<float>(amplitude
      * std::sin(2.0 * M_PI * kToneHz * i / kSampleRate));

  float* channel[1] = {samples.data()};
  comp.process(channel, 1, samples.size());

  const double fundamental = Goertzel(samples, kToneHz);
  double harmonicPower = 0.0;
  for (int harmonic = 2; harmonic <= 9; ++harmonic)
  {
    const double component = Goertzel(samples, kToneHz * harmonic);
    harmonicPower += component * component;
  }
  return 100.0 * std::sqrt(harmonicPower) / fundamental;
}
} // namespace

int main()
{
  const double revEThd = RenderThd(RevisionProfile::RevE);
  const double revAThd = RenderThd(RevisionProfile::RevA);
  const bool finite = std::isfinite(revEThd) && std::isfinite(revAThd);
  const bool revAIsDirtier = revAThd > revEThd + 0.01;

  std::printf("=== Revision profile test ===\n");
  std::printf("Rev E THD: %.5f%%\n", revEThd);
  std::printf("Rev A THD: %.5f%%\n", revAThd);
  std::printf("finite: %s\n", finite ? "OK" : "FAIL");
  std::printf("Rev A higher-color behavior: %s\n", revAIsDirtier ? "OK" : "FAIL");
  return (finite && revAIsDirtier) ? 0 : 1;
}
