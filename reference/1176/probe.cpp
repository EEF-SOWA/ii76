// ii76 reference probe: measures the two things the existing dsp-tests do not —
// the static curve per ratio (slope and near-threshold boost) and the frequency
// response. Prints JSON on stdout; check.py builds it, runs it and gates it
// against spec.json.
//
// Build:
//   clang++ -std=c++20 -O2 -I ../../plugin/Ee1176 -I ../../third_party/eon_dsp \
//     probe.cpp -o ../../build/reference-1176/probe

#include "FET1176Processor.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr int kBlock = 512;
constexpr double kToneHz = 1000.0;

// Settable from the command line so a fit loop can render any point in the
// timing space. Defaults are the committed reference values.
double gAttackSec = 300e-6;
double gReleaseSec = 300e-3;
// dB 도메인 검출기는 같은 시정수라도 스텝이 깊을수록 63 % 지점이 늦다.
// 호스트 렌더와 비교하려면 같은 레벨에서 재야 한다.
double gStepDb = -12.0;
double gRestDb = -30.0;
// 플러그인의 Input 노브가 만드는 드라이브. 0 dB로 두면 같은 입력 레벨에서도
// GR 깊이가 달라져 63 % 지점이 2배 이상 움직인다(호스트 렌더와 비교가 안 된다).
double gInputDb = 0.0;

const CompRatio kRatios[] = { CompRatio::R4_1, CompRatio::R8_1, CompRatio::R12_1, CompRatio::R20_1 };
const char* const kRatioNames[] = { "4:1", "8:1", "12:1", "20:1" };

double Db(double linear) { return 20.0 * std::log10(std::max(linear, 1.0e-12)); }

// 정적 커브는 attack/release에 무감각하다 — 20 us/50 ms와 800 us/1.1 s가
// 0.04 dB 안에서 같은 곡선을 낸다. 스텝 응답 63% 도달 시간만이 타이밍을 드러낸다.
struct Timing
{
  double attack63Ms;
  double release63Ms;
  double peakGrDb;
};

Timing MeasureTiming()
{
  FET1176Processor comp;
  comp.prepare(kSampleRate);
  comp.setRatio(CompRatio::R4_1);
  comp.setAttackSec(static_cast<float>(gAttackSec));
  comp.setReleaseSec(static_cast<float>(gReleaseSec));
  comp.setInputDb(static_cast<float>(gInputDb));

  // 4:1 문턱(-24 dB)에서 12 dB 초과하는 스텝. 아래 레벨로 떨어뜨리면 GR이 풀린다.
  const double stepAmp = std::pow(10.0, gStepDb / 20.0);
  const double restAmp = std::pow(10.0, gRestDb / 20.0);

  // process()는 버퍼를 덮어쓰므로 매 호출 입력을 새로 세팅한다.
  auto push = [&comp](double amp, int count)
  {
    for (int i = 0; i < count; ++i)
    {
      float sample = static_cast<float>(amp);
      float* ch[1] = { &sample };
      comp.process(ch, 1, 1);
    }
  };

  push(restAmp, static_cast<int>(kSampleRate * 0.2)); // 문턱 아래에서 GR~0으로 안정화

  const int attackWindow = static_cast<int>(kSampleRate * 0.05);
  std::vector<float> attack(static_cast<size_t>(attackWindow));
  for (int i = 0; i < attackWindow; ++i)
  {
    push(stepAmp, 1);
    attack[static_cast<size_t>(i)] = comp.getGainReductionDb();
  }

  push(stepAmp, static_cast<int>(kSampleRate * 1.5)); // 정상상태까지
  const double peakGrDb = comp.getGainReductionDb();

  const int releaseWindow = static_cast<int>(kSampleRate * 3.0);
  std::vector<float> release(static_cast<size_t>(releaseWindow));
  for (int i = 0; i < releaseWindow; ++i)
  {
    push(restAmp, 1);
    release[static_cast<size_t>(i)] = comp.getGainReductionDb();
  }

  const double attackTarget = peakGrDb * (1.0 - std::exp(-1.0));
  const double releaseTarget = peakGrDb * std::exp(-1.0);
  auto firstAtOrAbove = [](const std::vector<float>& trace, double target)
  {
    for (size_t i = 0; i < trace.size(); ++i)
      if (trace[i] >= target) return static_cast<double>(i);
    return -1.0;
  };
  auto firstAtOrBelow = [](const std::vector<float>& trace, double target)
  {
    for (size_t i = 0; i < trace.size(); ++i)
      if (trace[i] <= target) return static_cast<double>(i);
    return -1.0;
  };

  return { firstAtOrAbove(attack, attackTarget) * 1000.0 / kSampleRate,
           firstAtOrBelow(release, releaseTarget) * 1000.0 / kSampleRate,
           peakGrDb };
}

struct Point
{
  double inPeakDb;
  double inDb;
  double outDb;
  double outRmsDb;
  double dcDbfs;
  double grMeterDb;
};

// Renders a steady sine through a freshly prepared processor. The tone phase is
// driven by the absolute sample index so blocks stay continuous.
Point MeasureSteady(CompRatio ratio, bool allButtons, double inputDb, double freqHz,
                    double settleSec)
{
  FET1176Processor comp;
  comp.prepare(kSampleRate, kBlock);
  comp.setRatio(ratio);
  comp.setAllButtonsIn(allButtons);
  comp.setAttackSec(static_cast<float>(gAttackSec));
  comp.setReleaseSec(static_cast<float>(gReleaseSec));
  comp.setInputDb(0.0f);
  comp.setOutputDb(0.0f);

  const double amp = std::pow(10.0, inputDb / 20.0);
  const double phaseStep = 2.0 * M_PI * freqHz / kSampleRate;
  // Whole cycles keep the Goertzel bin exact; RMS also stays leakage free.
  const long windowSamples = std::max<long>(1, static_cast<long>(std::llround(30.0 * kSampleRate / freqHz)));
  const double bin = 30.0;
  const double coeff = 2.0 * std::cos(2.0 * M_PI * bin / static_cast<double>(windowSamples));

  // Returns the aggregate of a render pass: sumSquares, sum and the Goertzel
  // state needed for the fundamental at freqHz.
  struct Aggregate { double sumSquares = 0.0; double sum = 0.0; double s1 = 0.0; double s2 = 0.0; };
  auto render = [&](long samples, Aggregate* aggregate)
  {
    std::vector<float> buf(static_cast<size_t>(kBlock));
    for (long done = 0; done < samples; done += kBlock)
    {
      const int n = static_cast<int>(std::min<long>(kBlock, samples - done));
      for (int i = 0; i < n; ++i)
      {
        const long idx = done + i;
        buf[static_cast<size_t>(i)] = static_cast<float>(amp * std::sin(phaseStep * static_cast<double>(idx)));
      }
      float* ch[1] = { buf.data() };
      comp.process(ch, 1, static_cast<size_t>(n));
      if (aggregate != nullptr)
      {
        for (int i = 0; i < n; ++i)
        {
          const double v = buf[static_cast<size_t>(i)];
          aggregate->sumSquares += v * v;
          aggregate->sum += v;
          const double s0 = v + coeff * aggregate->s1 - aggregate->s2;
          aggregate->s2 = aggregate->s1;
          aggregate->s1 = s0;
        }
      }
    }
  };

  render(static_cast<long>(std::llround(settleSec * kSampleRate)), nullptr);

  Aggregate measured;
  render(windowSamples, &measured);

  const double real = measured.s1 - measured.s2 * std::cos(2.0 * M_PI * bin / static_cast<double>(windowSamples));
  const double imag = measured.s2 * std::sin(2.0 * M_PI * bin / static_cast<double>(windowSamples));
  const double fundamental = std::sqrt(real * real + imag * imag) * 2.0 / static_cast<double>(windowSamples);

  // in_db is the sine's RMS level, because out_db is an RMS reading. Comparing a
  // peak level with an RMS level invents 3.01 dB of "gain reduction".
  // out_db follows the fundamental so added DC or harmonics do not read as level.
  return { inputDb, Db(amp * M_SQRT1_2), Db(fundamental * M_SQRT1_2),
           Db(std::sqrt(measured.sumSquares / static_cast<double>(windowSamples))),
           Db(std::fabs(measured.sum / static_cast<double>(windowSamples))),
           static_cast<double>(comp.getGainReductionDb()) };
}

void PrintStaticGroup(const char* name, CompRatio ratio, bool allButtons, bool trailingComma)
{
  // 1 kHz, 30 ms window = 30 whole cycles, so RMS is leakage free.
  const double levels[] = { -30.0, -24.0, -18.0, -12.0, -6.0, 0.0 };
  std::printf("    {\"ratio\": \"%s\", \"all_buttons\": %s, \"points\": [", name,
              allButtons ? "true" : "false");
  for (size_t i = 0; i < sizeof(levels) / sizeof(levels[0]); ++i)
  {
    const Point p = MeasureSteady(ratio, allButtons, levels[i], kToneHz, 1.5);
    std::printf("%s\n      {\"in_peak_db\": %.2f, \"in_db\": %.4f, \"out_db\": %.4f, "
                "\"out_rms_db\": %.4f, \"dc_dbfs\": %.2f, \"gr_db\": %.4f, \"gr_meter_db\": %.4f}",
                i == 0 ? "" : ",", p.inPeakDb, p.inDb, p.outDb, p.outRmsDb, p.dcDbfs,
                p.inDb - p.outDb, p.grMeterDb);
  }
  std::printf("\n    ]}%s\n", trailingComma ? "," : "");
}
} // namespace

int main(int argc, char** argv)
{
  for (int i = 1; i < argc; ++i)
  {
    const char* a = argv[i];
    if (std::strncmp(a, "--attack-us=", 12) == 0)
      gAttackSec = std::atof(a + 12) * 1e-6;
    else if (std::strncmp(a, "--release-ms=", 13) == 0)
      gReleaseSec = std::atof(a + 13) * 1e-3;
    else if (std::strncmp(a, "--step-db=", 10) == 0)
      gStepDb = std::atof(a + 10);
    else if (std::strncmp(a, "--rest-db=", 10) == 0)
      gRestDb = std::atof(a + 10);
    else if (std::strncmp(a, "--input-db=", 11) == 0)
      gInputDb = std::atof(a + 11);
    else
    {
      std::fprintf(stderr, "unknown argument: %s\n", a);
      return 64;
    }
  }
  if (!(gAttackSec > 0.0) || !(gReleaseSec > 0.0))
  {
    std::fprintf(stderr, "attack and release must be positive\n");
    return 65;
  }

  FET1176Processor latencyProbe;
  latencyProbe.prepare(kSampleRate, kBlock);

  std::printf("{\n");
  std::printf("  \"probe\": \"ii76-reference-1176\",\n");
  std::printf("  \"sample_rate\": %.0f,\n", kSampleRate);
  std::printf("  \"block_size\": %d,\n", kBlock);
  std::printf("  \"attack_sec\": %.6f,\n", gAttackSec);
  std::printf("  \"release_sec\": %.6f,\n", gReleaseSec);
  std::printf("  \"input_db\": %.2f,\n", gInputDb);
  std::printf("  \"latency_samples\": %d,\n", latencyProbe.getLatencySamples());

  const Timing timing = MeasureTiming();
  // 스텝 깊이를 함께 남긴다: dB 도메인 검출기는 같은 시정수라도 스텝이 깊을수록
  // 63% 지점이 늦어지므로, 이 값은 그 스텝에서만 비교할 수 있다.
  std::printf("  \"transient\": {\"step_from_db\": %.1f, \"step_to_db\": %.1f, "
              "\"attack_63pct_ms\": %.3f, \"release_63pct_ms\": %.3f, \"peak_gr_db\": %.4f},\n",
              gRestDb, gStepDb, timing.attack63Ms, timing.release63Ms, timing.peakGrDb);

  std::printf("  \"static_curve\": [\n");
  for (size_t i = 0; i < 4; ++i)
    PrintStaticGroup(kRatioNames[i], kRatios[i], false, true);
  PrintStaticGroup("all-buttons", CompRatio::R4_1, true, false);
  std::printf("  ],\n");

  // -30 dBFS sits below every ratio threshold, so this is the linear path:
  // saturation mix is zero and the reading shows the audio path itself.
  const double freqs[] = { 20.0, 30.0, 50.0, 100.0, 1000.0, 5000.0, 10000.0, 20000.0 };
  std::printf("  \"frequency_response\": [\n");
  for (size_t i = 0; i < sizeof(freqs) / sizeof(freqs[0]); ++i)
  {
    const double f = freqs[i];
    const double settle = std::max(1.0, 20.0 / f);
    const Point p = MeasureSteady(CompRatio::R4_1, false, -30.0, f, settle);
    std::printf("%s\n    {\"hz\": %.0f, \"out_db\": %.4f}", i == 0 ? "" : ",", f, p.outDb);
  }
  std::printf("\n  ]\n}\n");
  return 0;
}
