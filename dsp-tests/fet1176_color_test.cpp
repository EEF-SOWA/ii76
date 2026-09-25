// UAD 1176 레퍼런스의 input/output amplifier color 경로 회귀 테스트.
// GR이 거의 없는 조건에서도 Input/Output drive가 wet 경로에 독립적인
// 비선형성을 만들고, 0 dB 기준점에서는 기존 선형 경로를 유지하는지 확인한다.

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

double RenderThd(float inputDb, float outputDb, float signalDb)
{
  FET1176Processor comp;
  comp.setInputDb(inputDb);
  comp.setOutputDb(outputDb);
  comp.setRatio(CompRatio::R4_1);
  comp.setAttackSec(300.0e-6f);
  comp.setReleaseSec(300.0e-3f);
  comp.setMix(1.0f);
  comp.setSatQuality(SatQuality::BaseRate);
  comp.prepare(kSampleRate);

  std::vector<float> samples(static_cast<size_t>(kWarmup + kAnalyze));
  const double amplitude = std::pow(10.0, static_cast<double>(signalDb) / 20.0);
  for (int i = 0; i < static_cast<int>(samples.size()); ++i)
    samples[static_cast<size_t>(i)] = static_cast<float>(amplitude
      * std::sin(2.0 * M_PI * kToneHz * i / kSampleRate));

  float* channel[1] = { samples.data() };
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
  const double clean = RenderThd(0.0f, 0.0f, -30.0f);
  const double inputColor = RenderThd(24.0f, 0.0f, -50.0f);
  const double outputColor = RenderThd(0.0f, 12.0f, -30.0f);

  const bool cleanOk = clean < 0.01;
  const bool inputOk = inputColor > clean + 0.0001;
  const bool outputOk = outputColor > clean + 0.001;

  std::printf("=== Input/Output amplifier color stage test ===\n");
  std::printf("기준점 Input=0dB, Output=0dB, signal=-30dB: THD %.6f%% %s\n",
              clean, cleanOk ? "OK" : "FAIL");
  std::printf("Input drive +24dB, signal=-50dB (GR 거의 없음): THD %.6f%% %s\n",
              inputColor, inputOk ? "OK" : "FAIL");
  std::printf("Output drive +12dB, signal=-30dB (GR 없음): THD %.6f%% %s\n",
              outputColor, outputOk ? "OK" : "FAIL");

  return (cleanOk && inputOk && outputOk) ? 0 : 1;
}
