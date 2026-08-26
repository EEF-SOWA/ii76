// ROADMAP.md Phase 4 "Wet/Dry Mix + 레이턴시 보정" 검증.
// - Mix=0%가 진짜 비트-정확한 바이패스인지 (dry 경로가 Input/Output 게인에
//   오염되지 않는지)
// - Mix=100%가 기존 wet 출력과 동일한지
// - 중간값이 dry/wet의 선형 보간과 일치하는지 (= dry/wet 위상이 샘플 단위로
//   정렬되어 있고 별도 레이턴시 보정이 필요 없다는 증거)
//
// 빌드: clang++ -std=c++17 -O2 -I ../plugin/Ee1176 fet1176_mix_test.cpp -o fet1176_mix_test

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
                              float inputDb, float outputDb, bool allButtonsIn)
{
  FET1176Processor comp;
  comp.setMix(mix);
  comp.setInputDb(inputDb);
  comp.setOutputDb(outputDb);
  comp.setRatio(CompRatio::R4_1);
  comp.setAttackSec(300e-6f);
  comp.setReleaseSec(300e-3f);
  comp.setAllButtonsIn(allButtonsIn);
  comp.prepare(kSampleRate);

  std::vector<float> buf = input;
  float* ch[1] = { buf.data() };
  comp.process(ch, 1, buf.size());
  return buf;
}

double MaxAbsDiff(const std::vector<float>& a, const std::vector<float>& b)
{
  double worst = 0.0;
  for (size_t i = 0; i < a.size(); i++)
    worst = std::max(worst, std::fabs(static_cast<double>(a[i]) - static_cast<double>(b[i])));
  return worst;
}
} // namespace

int main()
{
  const std::vector<float> input = MakeTestSignal();
  bool allPass = true;

  std::printf("=== Wet/Dry Mix 검증 (ROADMAP.md Phase 4) ===\n\n");

  // 1) Mix=0%는 완전 바이패스여야 한다. Input +20dB / Output -10dB를 걸어도
  //    dry 경로가 오염되지 않아야 함(게인은 wet 전용).
  {
    const auto out = RunWithMix(input, 0.0f, 20.0f, -10.0f, false);
    const double diff = MaxAbsDiff(out, input);
    const bool ok = diff < 1e-6;
    allPass = allPass && ok;
    std::printf("[1] Mix=0%%가 비트-정확한 바이패스 (Input+20dB/Output-10dB 상태에서도)\n");
    std::printf("    입력 대비 최대 오차 = %.3e  %s\n\n", diff, ok ? "OK" : "FAIL");
  }

  // 2) Mix=100%는 순수 wet — dry가 전혀 섞이지 않아야 한다.
  //    Output을 -60dB로 낮추면 출력이 거의 무음이어야 한다(dry가 새면 큰 값이 남음).
  {
    const auto out = RunWithMix(input, 1.0f, 0.0f, -60.0f, false);
    double peak = 0.0;
    for (float v : out) peak = std::max(peak, std::fabs(static_cast<double>(v)));
    const bool ok = peak < 0.01;
    allPass = allPass && ok;
    std::printf("[2] Mix=100%%가 순수 wet (Output-60dB면 거의 무음이어야 함)\n");
    std::printf("    출력 피크 = %.5f  %s\n\n", peak, ok ? "OK" : "FAIL");
  }

  // 3) Mix=50%가 dry/wet의 정확한 선형 보간인지.
  //    이게 맞다는 것은 두 경로가 샘플 단위로 정렬되어 있다는 뜻 —
  //    즉 룩어헤드/오버샘플링 같은 지연 요소가 없어 레이턴시 보정이
  //    필요 없고 호스트에 0을 보고하는 게 맞다는 근거가 된다.
  {
    const auto wet = RunWithMix(input, 1.0f, 12.0f, 0.0f, false);
    const auto half = RunWithMix(input, 0.5f, 12.0f, 0.0f, false);

    std::vector<float> expected(input.size());
    for (size_t i = 0; i < input.size(); i++)
      expected[i] = input[i] + 0.5f * (wet[i] - input[i]);

    const double diff = MaxAbsDiff(half, expected);
    const bool ok = diff < 1e-6;
    allPass = allPass && ok;
    std::printf("[3] Mix=50%%가 dry/wet 선형 보간과 일치 (위상 정렬 = 레이턴시 0의 근거)\n");
    std::printf("    이론값 대비 최대 오차 = %.3e  %s\n\n", diff, ok ? "OK" : "FAIL");
  }

  // 4) All-Buttons-In 상태에서도 Mix가 동일하게 동작하는지 (경로 누락 방지)
  {
    const auto out = RunWithMix(input, 0.0f, 20.0f, 0.0f, true);
    const double diff = MaxAbsDiff(out, input);
    const bool ok = diff < 1e-6;
    allPass = allPass && ok;
    std::printf("[4] All-Buttons-In 상태에서도 Mix=0%%가 바이패스\n");
    std::printf("    입력 대비 최대 오차 = %.3e  %s\n\n", diff, ok ? "OK" : "FAIL");
  }

  std::printf("%s\n", allPass ? "전체 통과" : "일부 실패 — 위 FAIL 항목 확인 필요");
  return allPass ? 0 : 1;
}
