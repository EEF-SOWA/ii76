// ROADMAP.md Phase 4 "Wet/Dry Mix + 레이턴시 보정" 검증.
// - Mix=0%가 진짜 비트-정확한 바이패스인지 (dry 경로가 Input/Output 게인에
//   오염되지 않는지)
// - Mix=100%가 기존 wet 출력과 동일한지
// - 중간값이 dry/wet의 선형 보간과 일치하는지
// - 보고하는 레이턴시가 실제 그룹 지연과 일치하는지
//
// Phase 7(eon_dsp 도입)에서 새츄레이션 스테이지에 2x 오버샘플링 등급이 생기면서
// wet 경로에 지연이 생겼다. dry도 같은 만큼 늦춰 정렬하므로 혼합은 여전히 선형
// 보간이지만, "Mix=0 == 즉시 바이패스"는 BaseRate 등급에서만 성립한다. 2x 등급에서는
// "Mix=0 == 보고된 레이턴시만큼 지연된 입력"이 정확한 계약이다. 두 등급 모두 검증한다.
//
// 빌드: clang++ -std=c++20 -O2 -I ../plugin/Ee1176 -I ../third_party/eon_dsp fet1176_mix_test.cpp -o fet1176_mix_test

#include "FET1176Processor.hpp"
#include <cstdio>
#include <cmath>
#include <vector>

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr int kNumSamples = 4096;

// 컴프레션이 확실히 걸리도록 임계값(-24dBFS) 위로 드라이브되는 신호를 만든다.
std::vector<float> MakeTestSignal()
{
  std::vector<float> sig(static_cast<size_t>(kNumSamples));
  for (int i = 0; i < kNumSamples; i++)
  {
    const double t = static_cast<double>(i) / kSampleRate;
    // 1kHz + 진폭 변화를 주는 저주파 성분 → GR이 시간에 따라 변하는 상황 재현
    const double env = 0.5 + 0.5 * std::sin(2.0 * M_PI * 3.0 * t);
    sig[static_cast<size_t>(i)] = static_cast<float>(0.5 * env * std::sin(2.0 * M_PI * 1000.0 * t));
  }
  return sig;
}

// mix 값을 적용해 신호를 통과시킨 결과를 반환.
// 스무딩(5ms)이 목표값에 수렴한 뒤를 보기 위해 prepare() 직후 상태에서 시작한다
// (prepare()가 currentMix를 target으로 바로 세팅하므로 램프 없이 안정 상태).
std::vector<float> RunWithMix(const std::vector<float>& input, float mix,
                              float inputDb, float outputDb, bool allButtonsIn,
                              SatQuality quality)
{
  FET1176Processor comp;
  comp.setMix(mix);
  comp.setInputDb(inputDb);
  comp.setOutputDb(outputDb);
  comp.setRatio(CompRatio::R4_1);
  comp.setAttackSec(300e-6f);
  comp.setReleaseSec(300e-3f);
  comp.setAllButtonsIn(allButtonsIn);
  comp.setSatQuality(quality);
  comp.prepare(kSampleRate);

  std::vector<float> buf = input;
  float* ch[1] = { buf.data() };
  comp.process(ch, 1, buf.size());
  return buf;
}

int ReportedLatency(SatQuality quality)
{
  FET1176Processor comp;
  comp.setSatQuality(quality);
  comp.prepare(kSampleRate);
  return comp.getLatencySamples();
}

// 입력을 latency 샘플만큼 지연시킨(앞은 0) 기대 신호. 병렬 Mix의 dry 기준이다.
std::vector<float> Delayed(const std::vector<float>& input, int latency)
{
  std::vector<float> out(input.size(), 0.0f);
  for (size_t i = 0; i < input.size(); i++)
    if (static_cast<int>(i) >= latency)
      out[i] = input[i - static_cast<size_t>(latency)];
  return out;
}

double MaxAbsDiff(const std::vector<float>& a, const std::vector<float>& b)
{
  double worst = 0.0;
  for (size_t i = 0; i < a.size(); i++)
    worst = std::max(worst, std::fabs(static_cast<double>(a[i]) - static_cast<double>(b[i])));
  return worst;
}

// 임펄스를 넣어 실제 그룹 지연(샘플)을 측정한다. 컴프레션이 걸리지 않도록
// 아주 작은 임펄스를 쓰면 새츄레이션 mix가 0이라 경로가 항등 + 지연이 된다.
int MeasureGroupDelay(SatQuality quality)
{
  std::vector<float> imp(static_cast<size_t>(kNumSamples), 0.0f);
  imp[64] = 1.0e-4f;
  const auto out = RunWithMix(imp, 1.0f, 0.0f, 0.0f, false, quality);
  int peak = 0;
  double best = 0.0;
  for (size_t i = 0; i < out.size(); i++)
  {
    const double a = std::fabs(static_cast<double>(out[i]));
    if (a > best) { best = a; peak = static_cast<int>(i); }
  }
  return peak - 64;
}
} // namespace

int main()
{
  const std::vector<float> input = MakeTestSignal();
  bool allPass = true;

  std::printf("=== Wet/Dry Mix + 레이턴시 검증 (ROADMAP.md Phase 4 / Phase 7) ===\n\n");

  const SatQuality grades[] = { SatQuality::BaseRate, SatQuality::Oversampled2x, SatQuality::Oversampled4x };
  const char* gradeNames[] = { "BaseRate(1x)", "Oversampled2x", "Oversampled4x" };

  for (int g = 0; g < 3; g++)
  {
    const SatQuality quality = grades[g];
    const int latency = ReportedLatency(quality);
    const auto dryRef = Delayed(input, latency);

    std::printf("--- 등급: %s (보고 레이턴시 %d 샘플) ---\n\n", gradeNames[g], latency);

    // 1) Mix=0%는 dry 그대로. Input +20dB / Output -10dB를 걸어도 dry 경로가
    //    오염되지 않아야 한다(게인은 wet 전용).
    {
      const auto out = RunWithMix(input, 0.0f, 20.0f, -10.0f, false, quality);
      const double diff = MaxAbsDiff(out, dryRef);
      const bool ok = diff < 1e-6;
      allPass = allPass && ok;
      std::printf("[1] Mix=0%%가 dry와 비트 단위로 일치 (Input+20dB/Output-10dB에서도)\n");
      std::printf("    기대(dry, %d샘플 지연) 대비 최대 오차 = %.3e  %s\n\n", latency, diff, ok ? "OK" : "FAIL");
    }

    // 2) Mix=100%는 순수 wet — dry가 전혀 섞이지 않아야 한다.
    {
      const auto out = RunWithMix(input, 1.0f, 0.0f, -60.0f, false, quality);
      double peak = 0.0;
      for (float v : out) peak = std::max(peak, std::fabs(static_cast<double>(v)));
      const bool ok = peak < 0.01;
      allPass = allPass && ok;
      std::printf("[2] Mix=100%%가 순수 wet (Output-60dB면 거의 무음이어야 함)\n");
      std::printf("    출력 피크 = %.5f  %s\n\n", peak, ok ? "OK" : "FAIL");
    }

    // 3) Mix=50%가 dry/wet의 정확한 선형 보간인지 — dry/wet 위상이 샘플 단위로
    //    정렬되어 있다는 뜻이고, 따라서 보고하는 레이턴시가 정확하다는 근거다.
    {
      const auto wet = RunWithMix(input, 1.0f, 12.0f, 0.0f, false, quality);
      const auto half = RunWithMix(input, 0.5f, 12.0f, 0.0f, false, quality);

      std::vector<float> expected(input.size());
      for (size_t i = 0; i < input.size(); i++)
        expected[i] = dryRef[i] + 0.5f * (wet[i] - dryRef[i]);

      const double diff = MaxAbsDiff(half, expected);
      const bool ok = diff < 1e-6;
      allPass = allPass && ok;
      std::printf("[3] Mix=50%%가 dry/wet 선형 보간과 일치 (샘플 단위 정렬)\n");
      std::printf("    이론값 대비 최대 오차 = %.3e  %s\n\n", diff, ok ? "OK" : "FAIL");
    }

    // 4) All-Buttons-In 상태에서도 Mix가 동일하게 동작하는지 (경로 누락 방지)
    {
      const auto out = RunWithMix(input, 0.0f, 20.0f, 0.0f, true, quality);
      const double diff = MaxAbsDiff(out, dryRef);
      const bool ok = diff < 1e-6;
      allPass = allPass && ok;
      std::printf("[4] All-Buttons-In 상태에서도 Mix=0%%가 dry와 일치\n");
      std::printf("    최대 오차 = %.3e  %s\n\n", diff, ok ? "OK" : "FAIL");
    }

    // 5) 보고한 레이턴시가 실제 그룹 지연과 일치하는지 (호스트 PDC 정확성)
    {
      const int measured = MeasureGroupDelay(quality);
      const bool ok = measured == latency;
      allPass = allPass && ok;
      std::printf("[5] 보고 레이턴시 == 실측 임펄스 그룹 지연\n");
      std::printf("    보고 %d, 실측 %d  %s\n\n", latency, measured, ok ? "OK" : "FAIL");
    }
  }

  std::printf("%s\n", allPass ? "전체 통과" : "일부 실패 — 위 FAIL 항목 확인 필요");
  return allPass ? 0 : 1;
}
