// Even-harmonic (input-amplifier asymmetry) regression test.
//
// The level-matched UAD reference capture is dominated by the 2nd harmonic at
// every level (-62 dBc nominal, -50 dBc hot). A symmetric tanh shaper can only
// produce odd harmonics, so this test pins the properties the asymmetry term
// must have:
//   1. exactly absent at the 0 dB Input reference (the clean contract)
//   2. present and 2nd-harmonic dominant once Input is pushed
//   3. growing with signal level, roughly matching the measured 12 dB step
//
// Build: clang++ -std=c++17 -O2 -I ../plugin/Ee1176 fet1176_even_harmonic_test.cpp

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

// Returns {h2_dbc, h3_dbc} for the given Input knob and tone level.
struct Harmonics { double h2; double h3; };

Harmonics Measure(float inputDb, float signalDb)
{
  FET1176Processor comp;
  comp.setInputDb(inputDb);
  comp.setOutputDb(0.0f);
  comp.setRatio(CompRatio::R4_1);
  comp.setAttackSec(300.0e-6f);
  comp.setReleaseSec(300.0e-3f);
  comp.setMix(1.0f);
  comp.prepare(kSampleRate);

  std::vector<float> samples(static_cast<size_t>(kWarmup + kAnalyze));
  const double amplitude = std::pow(10.0, static_cast<double>(signalDb) / 20.0);
  for (int i = 0; i < static_cast<int>(samples.size()); ++i)
    samples[static_cast<size_t>(i)] = static_cast<float>(amplitude
      * std::sin(2.0 * M_PI * kToneHz * i / kSampleRate));

  float* channel[1] = { samples.data() };
  comp.process(channel, 1, samples.size());

  const double fundamental = Goertzel(samples, kToneHz);
  const double h2 = Goertzel(samples, kToneHz * 2.0);
  const double h3 = Goertzel(samples, kToneHz * 3.0);
  const double toDbc = 20.0 * std::log10(std::max(h2 / fundamental, 1.0e-12));
  const double toDbc3 = 20.0 * std::log10(std::max(h3 / fundamental, 1.0e-12));
  return { toDbc, toDbc3 };
}
} // namespace

int main()
{
  const Harmonics reference = Measure(0.0f, -18.0f);
  const Harmonics nominal = Measure(4.0f, -18.0f);
  const Harmonics hot = Measure(4.0f, -6.0f);

  const bool cleanAtReference = reference.h2 < -100.0;
  const bool evenPresent = nominal.h2 > -80.0 && nominal.h2 < -50.0;
  const bool evenDominant = nominal.h2 > nominal.h3;
  const bool growsWithLevel = (hot.h2 - nominal.h2) > 8.0;

  std::printf("=== Even-harmonic (input asymmetry) test ===\n");
  std::printf("reference  Input 0dB, -18 dBFS: h2=%8.2f dBc  h3=%8.2f dBc  %s\n",
              reference.h2, reference.h3, cleanAtReference ? "OK" : "FAIL");
  std::printf("nominal    Input +4dB, -18 dBFS: h2=%8.2f dBc  h3=%8.2f dBc  %s\n",
              nominal.h2, nominal.h3, (evenPresent && evenDominant) ? "OK" : "FAIL");
  std::printf("hot        Input +4dB,  -6 dBFS: h2=%8.2f dBc  h3=%8.2f dBc  %s\n",
              hot.h2, hot.h3, growsWithLevel ? "OK" : "FAIL");
  std::printf("h2 growth nominal->hot: %+.2f dB (reference step is about +12 dB)\n", hot.h2 - nominal.h2);

  return (cleanAtReference && evenPresent && evenDominant && growsWithLevel) ? 0 : 1;
}
