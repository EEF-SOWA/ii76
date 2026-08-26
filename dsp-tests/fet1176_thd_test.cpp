// ROADMAP.md Phase 2 "THD 목표치(<=0.5% @ 1.1s release) 대비 스팟 체크" 항목.
// 1kHz 사인파를 임계값 위로 드라이브해 정상상태 압축 상태에서 THD(%)를 측정한다.
// iPlug2 불필요, FET1176Processor.hpp만 있으면 단독 컴파일된다.
//
// 빌드: clang++ -std=c++17 -O2 -I ../plugin/Ee1176 fet1176_thd_test.cpp -o fet1176_thd_test
// 실행: ./fet1176_thd_test

#include "FET1176Processor.hpp"
#include <cstdio>
#include <cmath>
#include <vector>

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr double kToneFreqHz = 1000.0;

// Goertzel 알고리즘으로 특정 고조파 성분의 진폭을 구한다.
// N을 (fs/f0)의 정수배로 잡으면 모든 하모닉 bin이 정수 인덱스에 정확히 맞아
// 스펙트럴 누설(leakage) 없이 정확한 값을 얻을 수 있다.
double GoertzelAmplitude(const std::vector<float>& x, int N, double freq, double fs)
{
  const double k = std::round((freq / fs) * N);
  const double w = 2.0 * M_PI * k / N;
  const double coeff = 2.0 * std::cos(w);
  double s0 = 0.0, s1 = 0.0, s2 = 0.0;
  for (int n = 0; n < N; n++)
  {
    s0 = static_cast<double>(x[n]) + coeff * s1 - s2;
    s2 = s1;
    s1 = s0;
  }
  const double real = s1 - s2 * std::cos(w);
  const double imag = s2 * std::sin(w);
  return std::sqrt(real * real + imag * imag) * 2.0 / N;
}

double RatioThresholdDb(CompRatio r)
{
  constexpr double kBase = -24.0;
  switch (r)
  {
    case CompRatio::R4_1:  return kBase + 0.0;
    case CompRatio::R8_1:  return kBase + 3.0;
    case CompRatio::R12_1: return kBase + 5.0;
    case CompRatio::R20_1: return kBase + 7.0;
  }
  return kBase;
}

// 1kHz 사인파를 임계값 위 overshootDb 만큼 드라이브해 정상상태에 도달시킨 뒤,
// 이후 정수 주기 구간을 캡처해 THD(%)를 반환한다.
double MeasureThdPercent(CompRatio ratio, float releaseSec, double overshootDb, bool allButtonsIn)
{
  FET1176Processor comp;
  comp.prepare(kSampleRate);
  comp.setRatio(ratio);
  comp.setAttackSec(300e-6f);
  comp.setReleaseSec(releaseSec);
  comp.setInputDb(0.0f);
  comp.setAllButtonsIn(allButtonsIn);

  const double targetPeakDb = RatioThresholdDb(ratio) + overshootDb;
  const float amplitude = static_cast<float>(std::pow(10.0, targetPeakDb / 20.0));

  // 정상상태 도달: release 시정수의 5배만큼 흘려보낸다 (release=1.1s면 5.5초)
  const int warmupSamples = static_cast<int>(kSampleRate * releaseSec * 5.0);
  for (int i = 0; i < warmupSamples; i++)
  {
    float sample = amplitude * static_cast<float>(std::sin(2.0 * M_PI * kToneFreqHz * i / kSampleRate));
    float* ch[1] = { &sample };
    comp.process(ch, 1, 1);
  }

  // 분석 구간: 1kHz 기준 정확히 100주기(=4800샘플)를 캡처해 하모닉 bin이
  // 정수 인덱스에 정렬되도록 한다 (leakage 없는 정확한 Goertzel 측정).
  constexpr int kCyclesToCapture = 100;
  const int N = static_cast<int>(kSampleRate / kToneFreqHz) * kCyclesToCapture;
  std::vector<float> captured(static_cast<size_t>(N));
  for (int i = 0; i < N; i++)
  {
    const int globalIdx = warmupSamples + i;
    float sample = amplitude * static_cast<float>(std::sin(2.0 * M_PI * kToneFreqHz * globalIdx / kSampleRate));
    float* ch[1] = { &sample };
    comp.process(ch, 1, 1);
    captured[static_cast<size_t>(i)] = sample;
  }

  const double fundamental = GoertzelAmplitude(captured, N, kToneFreqHz, kSampleRate);

  double harmonicPowerSum = 0.0;
  for (int h = 2; h <= 9; h++)
  {
    const double mag = GoertzelAmplitude(captured, N, kToneFreqHz * h, kSampleRate);
    harmonicPowerSum += mag * mag;
  }

  return 100.0 * std::sqrt(harmonicPowerSum) / fundamental;
}
} // namespace

int main()
{
  std::printf("=== FET1176Processor THD 스팟 체크 (1kHz, ROADMAP.md Phase 2 완료 기준) ===\n");
  std::printf("스펙: THD <= 0.5%% @ release 1.1s (문서 기준 하드웨어 스펙)\n\n");

  const double thdNormal = MeasureThdPercent(CompRatio::R4_1, 1.1f, 15.0, false);
  std::printf("[일반 모드] Ratio 4:1, 임계값 +15dB 드라이브, Release 1.1s\n");
  std::printf("  측정 THD = %.5f%%  (%s 0.5%% 스펙)\n\n", thdNormal, thdNormal <= 0.5 ? "충족" : "초과");

  const double thdAllButtons = MeasureThdPercent(CompRatio::R4_1, 1.1f, 15.0, true);
  std::printf("[All-Buttons-In] 동일 조건, 강제 16:1 + saturation mix 상향\n");
  std::printf("  측정 THD = %.5f%%\n\n", thdAllButtons);

  // 회귀 방지용 자동 판정 2가지.
  const bool normalWithinSpec = thdNormal <= 0.5;
  // All-Buttons-In이 정상 모드보다 반드시 더 왜곡되어야 한다. 예전에 saturation을
  // GR 감쇠 '이후'에 적용했을 때는 압축이 셀수록 tanh의 선형 구간으로 밀려나
  // 이 관계가 뒤집혔었다(THD 역설). 그 회귀를 잡기 위한 검사.
  const bool allButtonsIsDirtier = thdAllButtons > thdNormal;

  std::printf("[판정]\n");
  std::printf("  정상 모드가 0.5%% 스펙 이내: %s\n", normalWithinSpec ? "OK" : "FAIL");
  std::printf("  All-Buttons-In이 정상 모드보다 왜곡 큼: %s (%.3f%% > %.3f%%)\n",
              allButtonsIsDirtier ? "OK" : "FAIL", thdAllButtons, thdNormal);

  std::printf("\n해석: 두 수치 모두 tanh 새츄레이션 스테이지에서 나온다. 이 스테이지는\n");
  std::printf("GR 감쇠를 적용하기 *전*의 신호에 걸어야 한다 — 감쇠 후에 걸면 압축이\n");
  std::printf("셀수록 진폭이 작아져 tanh의 거의 선형인 구간으로 밀려나고, 그 결과\n");
  std::printf("All-Buttons-In이 정상 모드보다 THD가 낮게 나오는 역설이 생긴다.\n");
  std::printf("드라이브 상수는 정상 모드가 0.5%% 스펙에 들어오도록 맞춘 값이며,\n");
  std::printf("실제 하드웨어 THD 측정치로 재보정하는 것이 남아 있다(ROADMAP.md Phase 2).\n");

  return (normalWithinSpec && allButtonsIsDirtier) ? 0 : 1;
}
