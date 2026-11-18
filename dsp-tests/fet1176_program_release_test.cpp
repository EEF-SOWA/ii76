// UADx 2단 릴리스 게이트. 홀드(압축 유지) 시간에 따른 63 % 회복 시간이
// 느린 노브와 빠른 노브에서 각각 UADx 실측 비율을 따라가는지 본다.
// 기준: quality/reference-1176/timing-law-20261027.json (1 s 홀드 5점)
//       + 0.25-4 s 홀드 스윕(plugin/Ee1176/FET1176Processor.hpp 주석).

#include "FET1176Processor.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace
{
constexpr double kSampleRate = 48000.0;

// 노브 위치 -> tau (DesignSystem.h NormToReleaseSec).
double TauSec(double norm) { return 2.171 * std::exp(-2.862 * norm * norm); }

double MeasureRelease(double holdSec, double norm, bool allButtonsIn)
{
  FET1176Processor comp;
  comp.setRatio(CompRatio::R4_1);
  comp.setInputDb(0.0f);
  comp.setOutputDb(0.0f);
  comp.setAttackSec(300.0e-6f);
  comp.setReleaseSec((float) TauSec(norm));
  comp.setReleaseNorm((float) norm);
  comp.setAllButtonsIn(allButtonsIn);
  comp.prepare(kSampleRate);

  const float burst = std::pow(10.0f, -6.0f / 20.0f);
  const float releaseLevel = std::pow(10.0f, -30.0f / 20.0f);
  for (int i = 0; i < static_cast<int>(holdSec * kSampleRate); ++i)
  {
    float sample = burst;
    float* channel[1] = {&sample};
    comp.process(channel, 1, 1);
  }

  const float startDb = comp.getEnvelopeDb();
  const float targetDb = startDb + (-30.0f - startDb) * (1.0f - std::exp(-1.0f));
  for (int i = 0; i < static_cast<int>(kSampleRate * 8.0); ++i)
  {
    float sample = releaseLevel;
    float* channel[1] = {&sample};
    comp.process(channel, 1, 1);
    if (comp.getEnvelopeDb() <= targetDb)
      return static_cast<double>(i + 1) / kSampleRate;
  }
  return -1.0;
}

bool Within(double value, double target, double pct)
{
  return std::fabs(value - target) <= target * pct;
}
} // namespace

int main()
{
  // UADx 실측 비율: 0.25 s / 1 s, 4 s / 1 s.
  const double slowShort = MeasureRelease(0.25, 0.0, false) / MeasureRelease(1.0, 0.0, false);
  const double slowLong = MeasureRelease(4.0, 0.0, false) / MeasureRelease(1.0, 0.0, false);
  const double fastShort = MeasureRelease(0.25, 1.0, false) / MeasureRelease(1.0, 1.0, false);
  const double fastLong = MeasureRelease(4.0, 1.0, false) / MeasureRelease(1.0, 1.0, false);
  const double allShort = MeasureRelease(0.01, 0.5, true);
  const double allLong = MeasureRelease(0.30, 0.5, true);
  const double normalShort = MeasureRelease(0.01, 0.5, false);
  const double normalLong = MeasureRelease(0.30, 0.5, false);

  const bool slowOk = Within(slowShort, 0.900, 0.10) && Within(slowLong, 1.078, 0.10);
  const bool fastOk = Within(fastShort, 0.648, 0.10) && Within(fastLong, 1.693, 0.10);
  const bool finite = allShort > 0.0 && allLong > 0.0 && normalShort > 0.0 && normalLong > 0.0;
  const bool transition = normalShort < normalLong * 0.95 && allShort < allLong * 0.95;

  std::printf("=== 2단 릴리스 (UADx 홀드 스윕) ===\n");
  std::printf("느린 노브 0.25 s/1 s: %.3f (UADx 0.900) %s\n", slowShort, Within(slowShort, 0.900, 0.10) ? "OK" : "FAIL");
  std::printf("느린 노브 4 s/1 s  : %.3f (UADx 1.078) %s\n", slowLong, Within(slowLong, 1.078, 0.10) ? "OK" : "FAIL");
  std::printf("빠른 노브 0.25 s/1 s: %.3f (UADx 0.648) %s\n", fastShort, Within(fastShort, 0.648, 0.10) ? "OK" : "FAIL");
  std::printf("빠른 노브 4 s/1 s  : %.3f (UADx 1.693) %s\n", fastLong, Within(fastLong, 1.693, 0.10) ? "OK" : "FAIL");
  std::printf("짧은 burst 가 더 빠름: normal %.1f/%.1f ms, all-button %.1f/%.1f ms %s\n",
              normalShort * 1000.0, normalLong * 1000.0, allShort * 1000.0, allLong * 1000.0,
              transition ? "OK" : "FAIL");
  std::printf("finite: %s\n", finite ? "OK" : "FAIL");
  std::printf("%s\n", (slowOk && fastOk && finite && transition) ? "전체 통과" : "일부 실패");
  return (slowOk && fastOk && finite && transition) ? 0 : 1;
}

