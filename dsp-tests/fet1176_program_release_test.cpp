// U3 program-dependent release test.
// Short bursts use the fast branch; sustained compression uses the slow branch.
// All-Buttons-In has a wider deterministic fast/slow transition range.

#include "FET1176Processor.hpp"

#include <cmath>
#include <cstdio>

namespace
{
constexpr double kSampleRate = 48000.0;

double MeasureRelease(float burstSeconds, bool allButtonsIn)
{
  FET1176Processor comp;
  comp.setRatio(CompRatio::R4_1);
  comp.setInputDb(0.0f);
  comp.setOutputDb(0.0f);
  comp.setAttackSec(300.0e-6f);
  comp.setReleaseSec(300.0e-3f);
  comp.setAllButtonsIn(allButtonsIn);
  comp.prepare(kSampleRate);

  const float burst = std::pow(10.0f, -6.0f / 20.0f);
  const float releaseLevel = std::pow(10.0f, -30.0f / 20.0f);
  const int burstSamples = static_cast<int>(burstSeconds * kSampleRate);
  for (int i = 0; i < burstSamples; ++i)
  {
    float sample = burst;
    float* channel[1] = {&sample};
    comp.process(channel, 1, 1);
  }

  const float startDb = comp.getEnvelopeDb();
  const float targetDb = startDb + (-30.0f - startDb) * (1.0f - std::exp(-1.0f));
  for (int i = 0; i < static_cast<int>(kSampleRate * 3.0); ++i)
  {
    float sample = releaseLevel;
    float* channel[1] = {&sample};
    comp.process(channel, 1, 1);
    if (comp.getEnvelopeDb() <= targetDb)
      return static_cast<double>(i + 1) / kSampleRate;
  }
  return -1.0;
}
} // namespace

int main()
{
  const double normalShort = MeasureRelease(0.010f, false);
  const double normalLong = MeasureRelease(0.300f, false);
  const double allShort = MeasureRelease(0.010f, true);
  const double allLong = MeasureRelease(0.300f, true);

  const bool finite = normalShort > 0.0 && normalLong > 0.0
    && allShort > 0.0 && allLong > 0.0;
  const bool normalTransition = normalShort < normalLong * 0.85;
  const bool allTransition = allShort < allLong * 0.85;
  const bool allButtonSlowBranch = allLong > normalLong * 1.05;

  std::printf("=== Program-dependent release test ===\n");
  std::printf("normal short/long: %.2f ms / %.2f ms\n", normalShort * 1000.0, normalLong * 1000.0);
  std::printf("all-button short/long: %.2f ms / %.2f ms\n", allShort * 1000.0, allLong * 1000.0);
  std::printf("finite: %s\n", finite ? "OK" : "FAIL");
  std::printf("normal fast/slow transition: %s\n", normalTransition ? "OK" : "FAIL");
  std::printf("all-button fast/slow transition: %s\n", allTransition ? "OK" : "FAIL");
  std::printf("all-button slow branch is wider: %s\n", allButtonSlowBranch ? "OK" : "FAIL");
  return (finite && normalTransition && allTransition && allButtonSlowBranch) ? 0 : 1;
}
