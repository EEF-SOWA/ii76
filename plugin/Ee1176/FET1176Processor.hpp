#ifndef FET1176_PROCESSOR_HPP
#define FET1176_PROCESSOR_HPP

#include <cstddef>
#include <cmath>
#include <atomic>
#include <algorithm>

// 1176 컴프레서의 4가지 표준 비율. All-Buttons-In("British mode")은 이 비율들과
// 무관하게 setAllButtonsIn()으로 켜는 별도 상태 플래그다 — ROADMAP.md Phase 3에서
// 서술한 회로 전체 재구성(바이어스 시프트, IMD 증가 등)의 1차 근사만 구현했다.
enum class CompRatio
{
  R4_1 = 0,
  R8_1,
  R12_1,
  R20_1
};

// 비헤이비어럴(behavioral) 1176 모델.
// - FET 게인 리덕션을 "정적 특성 곡선(threshold/ratio) + 엔벨로프 스무딩"으로 근사하고,
//   GR 크기에 비례해 tanh 새츄레이션을 블렌드하는 것으로 FET 비선형성을 흉내낸다.
// - 실제 회로는 피드백 토폴로지(압축된 출력을 디텍터가 다시 관측)이지만, 여기서는
//   1차 근사로 입력 신호를 직접 디텍터에 태우는 피드포워드 구조를 사용한다.
//   피드백 토폴로지 특유의 프로그램-디펜던시는 이후 반복에서 정교화 대상.
// - 스레드 안전 원칙(ROADMAP.md 0.1절)을 그대로 따른다: 오디오 스레드 내 할당/락 없음,
//   파라미터는 atomic으로만 전달, 게인 관련 값은 스무딩으로 지퍼 노이즈 방지.
class FET1176Processor
{
public:
  // All-Buttons-In("British mode") 상수. process()와 prepare() 양쪽에서
  // 쓰이므로 한 곳에 모아 값이 어긋나지 않게 한다.
  // 실제 회로는 바이어스 포인트 전체가 재구성되며 유효 비율이 12:1~20:1 사이
  // 불안정한 값으로 튀는데, 여기서는 고정 비율 + 임계값 하향 + 새츄레이션
  // 가산이라는 1차 근사만 구현했다(ROADMAP.md Phase 3).
  static constexpr float kAllButtonsRatio = 16.0f;
  static constexpr float kAllButtonsThresholdDropDb = 6.0f;
  static constexpr float kAllButtonsExtraSaturationMix = 0.6f;

  FET1176Processor() noexcept
    : sampleRate(44100.0)
    , targetInputDb(0.0f)
    , targetOutputDb(0.0f)
    , targetAttackSec(300.0e-6f)   // 기본값: 포지션 4 부근
    , targetReleaseSec(300.0e-3f)
    , targetRatio(CompRatio::R4_1)
    , targetAllButtonsIn(false)
    , targetMix(1.0f)
    , currentInputLinear(1.0f)
    , currentOutputLinear(1.0f)
    , currentMix(1.0f)
    , currentThresholdDb(ratioThresholdDb(CompRatio::R4_1))
    , currentRatioValue(ratioNumericValue(CompRatio::R4_1))
    , envelopeDb(kFloorDb)
    , grDb(0.0f)
  {}

  void prepare(double newSampleRate) noexcept
  {
    sampleRate = newSampleRate;
    currentInputLinear = dbToLinear(targetInputDb.load(std::memory_order_relaxed));
    currentOutputLinear = dbToLinear(targetOutputDb.load(std::memory_order_relaxed));
    currentMix = targetMix.load(std::memory_order_relaxed);

    // 재생 시작 시점에 스무딩 램프가 남아 있지 않도록 목표값으로 바로 맞춘다.
    {
      const CompRatio r = targetRatio.load(std::memory_order_relaxed);
      const bool abi = targetAllButtonsIn.load(std::memory_order_relaxed);
      currentThresholdDb = abi ? ratioThresholdDb(r) - kAllButtonsThresholdDropDb : ratioThresholdDb(r);
      currentRatioValue = abi ? kAllButtonsRatio : ratioNumericValue(r);
    }

    envelopeDb = kFloorDb;
    grDb = 0.0f;
  }

  // --- 메시지 스레드(파라미터 변경 콜백)에서만 호출 ---
  void setInputDb(float db) noexcept { targetInputDb.store(db, std::memory_order_relaxed); }
  void setOutputDb(float db) noexcept { targetOutputDb.store(db, std::memory_order_relaxed); }
  void setAttackSec(float sec) noexcept { targetAttackSec.store(sec, std::memory_order_relaxed); }
  void setReleaseSec(float sec) noexcept { targetReleaseSec.store(sec, std::memory_order_relaxed); }
  void setRatio(CompRatio r) noexcept { targetRatio.store(r, std::memory_order_relaxed); }
  void setAllButtonsIn(bool enabled) noexcept { targetAllButtonsIn.store(enabled, std::memory_order_relaxed); }
  // 0.0 = 완전 dry(바이패스), 1.0 = 완전 wet. 병렬(뉴욕) 컴프레션용.
  void setMix(float mix) noexcept { targetMix.store(mix, std::memory_order_relaxed); }

  // 현재 게인 리덕션량(dB, 양수)을 UI 미터링 등에 쓸 수 있도록 노출.
  // 오디오 스레드가 매 블록 갱신하는 값을 다른 스레드가 근사치로 읽는 용도이므로
  // relaxed load/스토어로 충분하다 (정밀 동기화가 필요한 값이 아님).
  float getGainReductionDb() const noexcept { return grDb; }

  // 디텍터 엔벨로프 자체(dB)를 노출 — 오프라인 검증(dsp-tests/)에서 임계값
  // 비선형성과 분리된 순수 시정수를 확인하는 용도. 오디오 동작에는 쓰이지 않는다.
  float getEnvelopeDb() const noexcept { return envelopeDb; }

  // --- 오디오 스레드에서만 호출 ---
  template <typename SampleType>
  void process(SampleType** buffer, size_t numChannels, size_t numSamples) noexcept
  {
    const float targetInLin = dbToLinear(targetInputDb.load(std::memory_order_relaxed));
    const float targetOutLin = dbToLinear(targetOutputDb.load(std::memory_order_relaxed));
    const float targetMixValue = targetMix.load(std::memory_order_relaxed);
    const float attackSec = std::max(1.0e-6f, targetAttackSec.load(std::memory_order_relaxed));
    const float releaseSec = std::max(1.0e-6f, targetReleaseSec.load(std::memory_order_relaxed));
    const CompRatio ratio = targetRatio.load(std::memory_order_relaxed);
    const bool allButtonsIn = targetAllButtonsIn.load(std::memory_order_relaxed);

    // Input/Output 노브 자체의 지퍼 노이즈 방지용 스무딩 (5ms)
    const float gainSmoothSec = 0.005f;
    const float gainSmoothAlpha = timeConstantToAlpha(gainSmoothSec);

    const float attackAlpha = timeConstantToAlpha(attackSec);
    const float releaseAlpha = timeConstantToAlpha(releaseSec);

    // All-Buttons-In: 유효 비율을 올리고 임계값을 낮춰 더 쉽게 걸리게 한다.
    // 배음 증가는 아래 FET saturation 스테이지에서 "항상 최소 이만큼은 섞는다"는
    // 형태로 함께 처리한다(kAllButtonsExtraSaturationMix).
    const float targetThresholdDb = allButtonsIn
      ? ratioThresholdDb(ratio) - kAllButtonsThresholdDropDb
      : ratioThresholdDb(ratio);
    const float targetRatioValue = allButtonsIn ? kAllButtonsRatio : ratioNumericValue(ratio);

    for (size_t i = 0; i < numSamples; ++i)
    {
      smoothTowards(currentInputLinear, targetInLin, gainSmoothAlpha);
      smoothTowards(currentOutputLinear, targetOutLin, gainSmoothAlpha);
      smoothTowards(currentMix, targetMixValue, gainSmoothAlpha);

      // Ratio 전환과 All-Buttons-In 토글도 스무딩한다. 이 둘은 threshold와
      // ratio를 동시에 바꾸므로 그대로 두면 grDb가 한 샘플 만에 몇 dB씩 점프해
      // 딸깍 소리가 난다. 여기서 스무딩해도 어택/릴리즈 시정수에는 영향이
      // 없다 — 파라미터가 고정된 정상 상태에서는 current*가 target*과 같아
      // 아래 GR 계산식이 완전히 동일해지기 때문(타이밍 테스트로 확인).
      smoothTowards(currentThresholdDb, targetThresholdDb, gainSmoothAlpha);
      smoothTowards(currentRatioValue, targetRatioValue, gainSmoothAlpha);

      // 스테레오 링크: 전 채널 중 절대값이 가장 큰 샘플을 디텍터 입력으로 사용
      float peak = 0.0f;
      for (size_t c = 0; c < numChannels; ++c)
      {
        const float driven = static_cast<float>(buffer[c][i]) * currentInputLinear;
        peak = std::max(peak, std::fabs(driven));
      }

      const float peakDb = linearToDb(peak);

      // 프로그램-디펜던트 엔벨로프: 레벨이 오르면 attack, 내리면 release 계수로 추종
      const float detAlpha = (peakDb > envelopeDb) ? attackAlpha : releaseAlpha;
      envelopeDb += detAlpha * (peakDb - envelopeDb);

      // 정적 특성 곡선: 임계값 초과분만 ratio 비율로 압축 (하드 니).
      // 어택/릴리즈 시정수는 이미 위의 envelopeDb 스무딩 한 단계에서 전부
      // 반영되므로, GR을 여기서 다시 스무딩하지 않는다 — 동일 시정수로
      // 두 번 필터링하면(2차 캐스케이드) 스펙보다 명목상 시정수의 2배 이상
      // 느려지는 것을 오프라인 테스트(dsp-tests/fet1176_timing_test.cpp)로
      // 확인했다.
      const float overDb = envelopeDb - currentThresholdDb;
      grDb = (overDb > 0.0f) ? overDb * (1.0f - 1.0f / currentRatioValue) : 0.0f;

      const float grLinear = dbToLinear(-grDb);

      // FET 비선형 전달함수 근사: 실제 FET는 게인 리덕션 스테이지에서 전압
      // 제어 가변 저항으로 동작하는데, 이 저항 변화 자체가 비선형이라
      // 압축이 걸릴수록(=FET가 더 크게 저항을 바꿀수록) 배음이 늘어난다.
      // GR이 0dB면 사실상 클린(mix=0)이고, GR이 커질수록 배음이 증가한다.
      //
      // 중요 — 적용 순서: 새츄레이션은 GR 감쇠를 적용하기 *전*의 driven 신호에
      // 건다. 감쇠 후에 걸면 압축이 셀수록 진폭이 작아져 tanh의 거의 선형인
      // 구간으로 밀려나고, 그 결과 "압축을 세게 걸수록 THD가 오히려 떨어지는"
      // 역설이 생긴다(실제로 All-Buttons-In THD가 정상 모드보다 낮게 측정됐던
      // 원인). 실제 FET도 감쇠된 출력이 아니라 통과 중인 신호 자체를 왜곡하므로
      // 이 순서가 물리적으로도 맞다. 곡선 자체는 실측 보정 전 정성적 근사.
      constexpr float kFetSaturationDrive = 0.8f;
      constexpr float kFetSaturationGrDbForFullMix = 20.0f;
      float saturationMix = std::min(grDb / kFetSaturationGrDbForFullMix, 1.0f);
      if (allButtonsIn)
        saturationMix = std::min(saturationMix + kAllButtonsExtraSaturationMix, 1.0f);

      for (size_t c = 0; c < numChannels; ++c)
      {
        const float dry = static_cast<float>(buffer[c][i]);
        const float driven = dry * currentInputLinear;
        const float saturated = std::tanh(driven * kFetSaturationDrive) / std::tanh(kFetSaturationDrive);
        const float shaped = driven + saturationMix * (saturated - driven);
        const float wet = shaped * grLinear * currentOutputLinear;

        // Wet/Dry 믹스(병렬 컴프레션). Input/Output 게인은 wet 경로에만 적용되고
        // dry는 원본 그대로 유지된다 — UAD 방식과 동일하게, Mix를 줄였을 때
        // dry 신호가 Input 드라이브만큼 커지는 부작용이 없도록 한 것.
        // 별도 dry 버퍼가 필요 없는 이유: process()는 in-place지만 이 시점의
        // buffer[c][i]는 아직 덮어쓰기 전이라 원본 dry 샘플이 그대로 남아 있다.
        // 지연 요소(룩어헤드/오버샘플링)가 없어 dry/wet 위상이 샘플 단위로
        // 정렬되므로 레이턴시 보정도 필요 없다(호스트에 0 보고).
        buffer[c][i] = static_cast<SampleType>(dry + currentMix * (wet - dry));
      }
    }
  }

private:
  static constexpr float kFloorDb = -120.0f;

  float timeConstantToAlpha(float timeSec) const noexcept
  {
    return 1.0f - std::exp(-1.0f / (static_cast<float>(sampleRate) * timeSec));
  }

  static float dbToLinear(float db) noexcept { return std::pow(10.0f, db / 20.0f); }

  // 1차 IIR 스무더. 목표값에 지수적으로 수렴하므로 잔차가 무한히 작아지는데,
  // 그대로 두면 denormal 영역에 진입해 일부 CPU에서 수십~수백 배 느려질 수
  // 있다(오디오 스레드에서는 곧 드롭아웃). 잔차가 충분히 작으면 목표값으로
  // 스냅해 denormal 자체를 만들지 않는다.
  static void smoothTowards(float& current, float target, float alpha) noexcept
  {
    const float delta = target - current;
    if (std::fabs(delta) < 1.0e-20f)
      current = target;
    else
      current += alpha * delta;
  }

  static float linearToDb(float lin) noexcept
  {
    return lin > 1.0e-6f ? 20.0f * std::log10(lin) : kFloorDb;
  }

  static float ratioNumericValue(CompRatio r) noexcept
  {
    switch (r)
    {
      case CompRatio::R4_1:  return 4.0f;
      case CompRatio::R8_1:  return 8.0f;
      case CompRatio::R12_1: return 12.0f;
      case CompRatio::R20_1: return 20.0f;
    }
    return 4.0f;
  }

  // 실제 1176은 별도 Threshold 노브가 없고 Input 드라이브로 내부 고정 레퍼런스를
  // 넘겨서 컴프레션을 건다. 문서(ROADMAP.md 근거 PDF)에 따르면 ratio가 높을수록
  // 유효 임계값도 함께 상승해 강한 피크에만 반응한다.
  //
  // 아래 오프셋 값은 "Ratio가 오를수록 임계값이 올라간다"는 정성적 사실만 반영한
  // 미검증 근사치이며, 실제 하드웨어/UAD 레퍼런스 측정으로 보정해야 한다
  // (ROADMAP.md Phase 2 "완료 기준" 참고). 4:1을 기준으로 -24dBFS를 내부
  // 레퍼런스로 임의 설정했다.
  static float ratioThresholdDb(CompRatio r) noexcept
  {
    constexpr float kBaseThresholdDb = -24.0f;
    switch (r)
    {
      case CompRatio::R4_1:  return kBaseThresholdDb + 0.0f;
      case CompRatio::R8_1:  return kBaseThresholdDb + 3.0f;
      case CompRatio::R12_1: return kBaseThresholdDb + 5.0f;
      case CompRatio::R20_1: return kBaseThresholdDb + 7.0f;
    }
    return kBaseThresholdDb;
  }

  double sampleRate;

  std::atomic<float> targetInputDb;
  std::atomic<float> targetOutputDb;
  std::atomic<float> targetAttackSec;
  std::atomic<float> targetReleaseSec;
  std::atomic<CompRatio> targetRatio;
  std::atomic<bool> targetAllButtonsIn;
  std::atomic<float> targetMix;

  // 오디오 스레드 전용 상태 (블록 간 연속성을 위해 유지)
  float currentInputLinear;
  float currentOutputLinear;
  float currentMix;
  float currentThresholdDb;
  float currentRatioValue;
  float envelopeDb;
  float grDb;
};

#endif // FET1176_PROCESSOR_HPP
