// ROADMAP.md Phase 7 후속 — 새츄레이션 등급별 CPU 벤치마크.
//
// 1x/2x/4x 각 등급이 실시간 대비 얼마나 여유 있는지 측정한다. 입력은 1 kHz
// 사인파 + Input +12 dB로 새츄레이션 경로가 실제 발동하는 조건을 쓴다
// (kInputAmpStartDb = +6 dB). 게이트가 아니라 측정 도구이므로 run-all.sh에
// 넣지 않는다.
//
// 빌드: clang++ -std=c++20 -O2 -I ../plugin/Ee1176 -I ../third_party/eon_dsp fet1176_cpu_bench.cpp -o fet1176_cpu_bench

#include "FET1176Processor.hpp"
#include <chrono>
#include <cstdio>
#include <cmath>
#include <vector>

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr int kBlock = 512;
constexpr int kChannels = 2;
constexpr int kRenderSeconds = 20;
constexpr int kReps = 3;

double benchGrade(SatQuality q)
{
  FET1176Processor proc;
  proc.prepare(kSampleRate, kBlock);
  proc.setInputDb(12.0f);
  proc.setMix(1.0f);
  proc.setSatQuality(q);

  std::vector<std::vector<float>> ch(kChannels, std::vector<float>(kBlock));
  std::vector<float*> ptrs = {ch[0].data(), ch[1].data()};

  const int totalBlocks = static_cast<int>(kSampleRate * kRenderSeconds) / kBlock;
  const auto t0 = std::chrono::steady_clock::now();
  for (int b = 0; b < totalBlocks; ++b)
  {
    for (int c = 0; c < kChannels; ++c)
      for (int i = 0; i < kBlock; ++i)
        ch[c][i] = 0.5f * std::sin(2.0f * 3.14159265f * 1000.0f *
                                   (b * kBlock + i) / static_cast<float>(kSampleRate));
    proc.process(ptrs.data(), kChannels, kBlock);
  }
  const auto t1 = std::chrono::steady_clock::now();
  return std::chrono::duration<double>(t1 - t0).count();
}
} // namespace

int main()
{
  const char* names[] = {"1x (BaseRate)", "2x", "4x"};
  const SatQuality grades[] = {SatQuality::BaseRate, SatQuality::Oversampled2x, SatQuality::Oversampled4x};

  double best[3] = {0, 0, 0};
  for (int g = 0; g < 3; ++g)
  {
    best[g] = 1e9;
    for (int r = 0; r < kReps; ++r)
    {
      const double w = benchGrade(grades[g]);
      if (w < best[g]) best[g] = w;
    }
    const double headroom = kRenderSeconds / best[g]; // 실시간 배수(클수록 여유)
    std::printf("%-14s : %8.1f ms / %d s audio  ->  %6.1fx realtime\n",
                names[g], best[g] * 1000.0, kRenderSeconds, headroom);
  }
  std::printf("relative cost: 2x = %.2fx of 1x, 4x = %.2fx of 1x\n",
              best[1] / best[0], best[2] / best[0]);
  return 0;
}
