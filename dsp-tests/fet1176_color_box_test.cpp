// U4 modern extension test: Color Box keeps the amplifier/FET color path while
// suppressing gain reduction. Mix=0 must still preserve the dry contract.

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

double RenderColorBoxThd(float inputDb, float outputDb)
{
  FET1176Processor comp;
  comp.setInputDb(inputDb);
  comp.setOutputDb(outputDb);
  comp.setMix(1.0f);
  comp.setColorBox(true);
  comp.setSatQuality(SatQuality::BaseRate);
  comp.prepare(kSampleRate);

  std::vector<float> samples(static_cast<size_t>(kWarmup + kAnalyze));
  const float amplitude = std::pow(10.0f, -18.0f / 20.0f);
  for (int i = 0; i < static_cast<int>(samples.size()); ++i)
    samples[static_cast<size_t>(i)] = amplitude
      * static_cast<float>(std::sin(2.0 * M_PI * kToneHz * i / kSampleRate));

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
  const double colorThd = RenderColorBoxThd(0.0f, 0.0f);

  FET1176Processor bypass;
  bypass.setInputDb(20.0f);
  bypass.setOutputDb(-10.0f);
  bypass.setMix(0.0f);
  bypass.setColorBox(true);
  bypass.setSatQuality(SatQuality::BaseRate);
  bypass.prepare(kSampleRate);
  float sample = 0.1234567f;
  const float original = sample;
  float* channel[1] = {&sample};
  bypass.process(channel, 1, 1);
  const bool dryExact = sample == original;

  // Color Box explicitly disables GR, so this isolated mode must report none.
  FET1176Processor meter;
  meter.setColorBox(true);
  meter.prepare(kSampleRate);
  for (int i = 0; i < static_cast<int>(kSampleRate * 0.2); ++i)
  {
    float hot = 0.5f;
    float* hotChannel[1] = {&hot};
    meter.process(hotChannel, 1, 1);
  }
  const bool noGainReduction = std::fabs(meter.getGainReductionDb()) < 1.0e-5f;
  const bool colorPresent = std::isfinite(colorThd) && colorThd > 0.0001;

  std::printf("=== Color Box extension test ===\n");
  std::printf("color-only THD: %.6f%% %s\n", colorThd, colorPresent ? "OK" : "FAIL");
  std::printf("gain reduction disabled: %s\n", noGainReduction ? "OK" : "FAIL");
  std::printf("Mix=0 dry exact: %s\n", dryExact ? "OK" : "FAIL");
  return (colorPresent && noGainReduction && dryExact) ? 0 : 1;
}
