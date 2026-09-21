#ifndef FET1176_PROCESSOR_HPP
#define FET1176_PROCESSOR_HPP

#include "Dsp/Oversampling.h"   // eon_dsp: Kaiser-windowed half-band FIR polyphase 2x
#include "Dsp/RtGuard.h"        // eon_dsp: ScopedDenormalsOff
#include "Dsp/Stages.h"         // eon_dsp: double-precision DCBlocker

#include <cstddef>
#include <cmath>
#include <atomic>
#include <algorithm>
#include <vector>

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

// FET 새츄레이션 스테이지의 anti-aliasing 등급.
//
// 배경(측정 근거는 ROADMAP.md "Phase 7" 참고): 비선형 새츄레이션은 7 kHz 사인파를
// 0 dBFS로 드라이브했을 때 aliasing이 -51.7 dBc까지 올라간다. 이걸 줄이는 두 가지
// 방법을 실제로 측정해 비교했다:
//   1) ADAA1(eon::ADAA1) — 레이턴시 0. aliasing은 -67 dBc로 개선되지만, ADAA의
//      정의상 출력이 두 샘플 평균(=(x[n]+x[n-1])/2)을 거치므로 20 kHz에서 -11.7 dB,
//      16 kHz에서 -6 dB의 고역 감쇠가 생긴다. 즉 aliasing 대신 음색이 바뀐다.
//   2) 오버샘플링(eon::Oversampler) — 2x에서 aliasing -71.9 dBc, 기본파/THD는
//      4.603% -> 4.532%로 사실상 불변(음색 보존). 대신 레이턴시가 생긴다.
// 음색 보존이 우선이므로 오버샘플링을 채택했다. 2x는 half-band FIR 왕복 지연이
// 정확히 35 샘플(정수)이라 지연 보상이 샘플 단위로 정확하고, 4x는 46.5 샘플로
// 소수점 지연이 생겨 dry/wet 병렬 정렬이 어긋난다 — 그래서 등급은 1x/2x 두 단계다.
enum class SatQuality
{
  BaseRate = 0,        // 오버샘플링 없음. 레이턴시 0, 기존 동작과 동일한 경로.
  Oversampled2x = 1    // eon_dsp half-band 2x 왕복 + 새츄레이션. 레이턴시는 보고값 참조.
};

// 비헤이비어럴(behavioral) 1176 모델.
// - FET 게인 리덕션을 "정적 특성 곡선(threshold/ratio) + 엔벨로프 스무딩"으로 근사하고,
//   GR 크기에 비례해 tanh 새츄레이션을 블렌드하는 것으로 FET 비선형성을 흉내낸다.
// - 실제 회로는 피드백 토폴로지(압축된 출력을 디텍터가 다시 관측)이지만, 여기서는
//   1차 근사로 입력 신호를 직접 디텍터에 태우는 피드포워드 구조를 사용한다.
// - 스레드 안전 원칙(ROADMAP.md 0.1절)을 그대로 따른다: 오디오 스레드 내 할당/락 없음,
//   파라미터는 atomic으로만 전달, 게인 관련 값은 스무딩으로 지퍼 노이즈 방지.
class FET1176Processor
{
public:
  static constexpr float kAllButtonsRatio = 16.0f;
  static constexpr float kAllButtonsThresholdDropDb = 6.0f;
  static constexpr float kAllButtonsExtraSaturationMix = 0.6f;

  // 새츄레이션 스테이지의 채널 수 상한. PLUG_CHANNEL_IO("1-1 2-2")와 일치한다.
  static constexpr size_t kMaxChannels = 2;

  FET1176Processor() noexcept
    : sampleRate(44100.0)
    , targetInputDb(0.0f)
    , targetOutputDb(0.0f)
    , targetAttackSec(300.0e-6f)
    , targetReleaseSec(300.0e-3f)
    , targetRatio(CompRatio::R4_1)
    , targetAllButtonsIn(false)
    , targetMix(1.0f)
    , targetSatQuality(SatQuality::Oversampled2x)
    , currentInputLinear(1.0f)
    , currentOutputLinear(1.0f)
    , currentMix(1.0f)
    , currentThresholdDb(ratioThresholdDb(CompRatio::R4_1))
    , currentRatioValue(ratioNumericValue(CompRatio::R4_1))
    , envelopeDb(kFloorDb)
    , grDb(0.0f)
  {}

  // 호스트의 prepareToPlay에 대응. 여기서만 메모리를 할당한다(오디오 스레드 금지 원칙).
  //
  // maxBlockSize보다 큰 블록이 들어오면 process()가 내부적으로 청크로 나눠 처리하므로
  // 이 값을 넘겨도 안전하지만, 실제 호스트 블록 크기를 넘기면 청크 루프가 1회로 끝난다.
  void prepare(double newSampleRate, int maxBlockSize = kDefaultMaxBlock) noexcept
  {
    sampleRate = newSampleRate;

    // 호스트가 블록 크기를 아직 모를 때(0)나 아주 작게 보고할 때 매 블록을 잘게 쪼개
    // 처리하지 않도록 최소 용량을 확보한다. 초과분은 process()가 할당 없이 청크로 나눈다.
    const int requested = maxBlockSize > 0 ? maxBlockSize : kDefaultMaxBlock;
    mMaxBlock = static_cast<size_t>(std::clamp(requested, kMinBlockCapacity, kMaxBlockCapacity));

    const size_t cap = mMaxBlock;
    for (size_t c = 0; c < kMaxChannels; ++c)
    {
      mDriven[c].assign(cap, 0.0f);
      mDryIn[c].assign(cap, 0.0f);
      mSaturated[c].assign(cap, 0.0f);
      mUpScratch[c].assign(cap * 2u, 0.0f);   // 2x 등급 기준 최대 배수
    }
    mGrLinear.assign(cap, 1.0f);
    mOutLinear.assign(cap, 1.0f);
    mWetMix.assign(cap, 1.0f);
    mSatMix.assign(cap, 0.0f);

    for (size_t c = 0; c < kMaxChannels; ++c)
    {
      mOversampler[c].setStages(1);           // 2x
      mOversampler[c].prepare(static_cast<int>(cap));
      mDcBlocker[c].prepare(sampleRate, 18.0);
    }

    // 재생 시작 시점에 스무딩 램프가 남아 있지 않도록 목표값으로 맞춘다.
    currentInputLinear = dbToLinear(targetInputDb.load(std::memory_order_relaxed));
    currentOutputLinear = dbToLinear(targetOutputDb.load(std::memory_order_relaxed));
    currentMix = targetMix.load(std::memory_order_relaxed);
    {
      const CompRatio r = targetRatio.load(std::memory_order_relaxed);
      const bool abi = targetAllButtonsIn.load(std::memory_order_relaxed);
      currentThresholdDb = abi ? ratioThresholdDb(r) - kAllButtonsThresholdDropDb : ratioThresholdDb(r);
      currentRatioValue = abi ? kAllButtonsRatio : ratioNumericValue(r);
    }

    resetDspState();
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
  void setSatQuality(SatQuality q) noexcept { targetSatQuality.store(q, std::memory_order_relaxed); }

  // 현재 게인 리덕션량(dB, 양수)을 UI 미터링 등에 쓸 수 있도록 노출.
  float getGainReductionDb() const noexcept { return grDb; }

  // 디텍터 엔벨로프 자체(dB)를 노출 — 오프라인 검증(dsp-tests/)에서 임계값
  // 비선형성과 분리된 순수 시정수를 확인하는 용도. 오디오 동작에는 쓰이지 않는다.
  float getEnvelopeDb() const noexcept { return envelopeDb; }

  // 현재 새츄레이션 등급이 유발하는 지연(샘플). 호스트에는 이 값을 그대로 보고해야
  // dry/wet 정렬과 PDC가 맞는다. BaseRate 등급에서는 0.
  int getLatencySamples() const noexcept
  {
    if (targetSatQuality.load(std::memory_order_relaxed) == SatQuality::BaseRate)
      return 0;
    return static_cast<int>(std::lround(mOversampler[0].latencySamples()));
  }

  // --- 오디오 스레드에서만 호출 ---
  template <typename SampleType>
  void process(SampleType** buffer, size_t numChannels, size_t numSamples) noexcept
  {
    // 감쇠 꼬리에서 denormal이 나타나면 일부 CPU에서 수십~수백 배 느려진다.
    // 스코프 동안 FTZ/DAZ를 켜서 원천 차단한다(eon_dsp RtGuard).
    const eon::ScopedDenormalsOff denormalsOff;

    const size_t nCh = std::min(numChannels, kMaxChannels);

    Controls ctrl;
    ctrl.inLin = dbToLinear(targetInputDb.load(std::memory_order_relaxed));
    ctrl.outLin = dbToLinear(targetOutputDb.load(std::memory_order_relaxed));
    ctrl.mix = targetMix.load(std::memory_order_relaxed);
    ctrl.attackSec = std::max(1.0e-6f, targetAttackSec.load(std::memory_order_relaxed));
    ctrl.releaseSec = std::max(1.0e-6f, targetReleaseSec.load(std::memory_order_relaxed));
    ctrl.allButtonsIn = targetAllButtonsIn.load(std::memory_order_relaxed);

    const CompRatio ratio = targetRatio.load(std::memory_order_relaxed);
    ctrl.thresholdDb = ctrl.allButtonsIn
      ? ratioThresholdDb(ratio) - kAllButtonsThresholdDropDb
      : ratioThresholdDb(ratio);
    ctrl.ratioValue = ctrl.allButtonsIn ? kAllButtonsRatio : ratioNumericValue(ratio);

    const SatQuality quality = targetSatQuality.load(std::memory_order_relaxed);
    if (quality != mActiveQuality)
    {
      // 등급 전환은 지연 구조 자체를 바꾸므로 상태를 초기화한다. 재할당은 없으므로
      // 오디오 스레드에서 수행해도 안전하다(파라미터 전환 시점에만 발생).
      mActiveQuality = quality;
      resetDspState();
    }
    ctrl.latency = (quality == SatQuality::Oversampled2x)
      ? static_cast<int>(std::lround(mOversampler[0].latencySamples()))
      : 0;

    // 호스트가 mMaxBlock보다 큰 블록을 넘겨도 할당 없이 나눠서 처리한다.
    size_t offset = 0;
    while (offset < numSamples)
    {
      const size_t n = std::min(numSamples - offset, mMaxBlock);
      processChunk(buffer, nCh, offset, n, ctrl, quality);
      offset += n;
    }
  }

private:
  static constexpr float kFloorDb = -120.0f;
  static constexpr float kFetSaturationDrive = 0.8f;
  static constexpr float kFetSaturationGrDbForFullMix = 20.0f;
  // tanh(0.8) — 새츄레이션 곡선의 소신호 이득을 1로 정규화하는 상수.
  static constexpr float kFetSaturationNorm = 0.6640367702678489f;

  static constexpr int kDefaultMaxBlock = 4096;
  static constexpr int kMinBlockCapacity = 2048;
  static constexpr int kMaxBlockCapacity = 16384;
  // dry 경로 지연 보상용 링 버퍼. 4x(46.5)까지 감안해 넉넉히 잡는다.
  static constexpr int kDryLineSize = 64;

  struct Controls
  {
    float inLin = 1.0f, outLin = 1.0f, mix = 1.0f;
    float thresholdDb = 0.0f, ratioValue = 4.0f;
    float attackSec = 0.0003f, releaseSec = 0.3f;
    bool allButtonsIn = false;
    int latency = 0;
  };

  // FET 새츄레이션 전달함수. 기존 캐릭터와 드라이브 상수를 그대로 유지한다.
  static float fetShape(float x) noexcept
  {
    return std::tanh(kFetSaturationDrive * x) / kFetSaturationNorm;
  }

  void resetDspState() noexcept
  {
    envelopeDb = kFloorDb;
    grDb = 0.0f;
    mDryPos = 0;
    for (size_t c = 0; c < kMaxChannels; ++c)
    {
      mOversampler[c].reset();
      mDcBlocker[c].reset();
      for (int i = 0; i < kDryLineSize; ++i)
        mDryLine[c][i] = 0.0f;
    }
  }

  template <typename SampleType>
  void processChunk(SampleType** buffer, size_t numChannels, size_t offset, size_t n,
                    const Controls& ctrl, SatQuality quality) noexcept
  {
    // Input/Output 노브 자체의 지퍼 노이즈 방지용 스무딩 (5ms)
    const float gainAlpha = timeConstantToAlpha(0.005f);
    const float attackAlpha = timeConstantToAlpha(ctrl.attackSec);
    const float releaseAlpha = timeConstantToAlpha(ctrl.releaseSec);

    // --- 1단계: 디텍터 + 게인/새츄레이션 계수 (베이스레이트) ---
    for (size_t i = 0; i < n; ++i)
    {
      smoothTowards(currentInputLinear, ctrl.inLin, gainAlpha);
      smoothTowards(currentOutputLinear, ctrl.outLin, gainAlpha);
      smoothTowards(currentMix, ctrl.mix, gainAlpha);

      // Ratio 전환과 All-Buttons-In 토글도 스무딩한다. 이 둘은 threshold와
      // ratio를 동시에 바꾸므로 그대로 두면 grDb가 한 샘플 만에 몇 dB씩 점프해
      // 딸깍 소리가 난다. 파라미터가 고정된 정상 상태에서는 current*가 target*과
      // 같아져 GR 계산식이 완전히 동일해지므로 어택/릴리즈 시정수에는 영향이 없다.
      smoothTowards(currentThresholdDb, ctrl.thresholdDb, gainAlpha);
      smoothTowards(currentRatioValue, ctrl.ratioValue, gainAlpha);

      // 스테레오 링크: 전 채널 중 절대값이 가장 큰 샘플을 디텍터 입력으로 사용
      float peak = 0.0f;
      for (size_t c = 0; c < numChannels; ++c)
      {
        const float dry = static_cast<float>(buffer[c][offset + i]);
        mDryIn[c][i] = dry;
        mDriven[c][i] = dry * currentInputLinear;
        peak = std::max(peak, std::fabs(mDriven[c][i]));
      }
      for (size_t c = numChannels; c < kMaxChannels; ++c)
        mDriven[c][i] = 0.0f;

      const float peakDb = linearToDb(peak);

      // 프로그램-디펜던트 엔벨로프: 레벨이 오르면 attack, 내리면 release 계수로 추종
      const float detAlpha = (peakDb > envelopeDb) ? attackAlpha : releaseAlpha;
      envelopeDb += detAlpha * (peakDb - envelopeDb);

      // 정적 특성 곡선: 임계값 초과분만 ratio 비율로 압축 (하드 니).
      // 어택/릴리즈 시정수는 위의 envelopeDb 스무딩 한 단계에서 전부 반영되므로
      // GR을 여기서 다시 스무딩하지 않는다(2차 캐스케이드 방지).
      const float overDb = envelopeDb - currentThresholdDb;
      grDb = (overDb > 0.0f) ? overDb * (1.0f - 1.0f / currentRatioValue) : 0.0f;

      mGrLinear[i] = dbToLinear(-grDb);
      mOutLinear[i] = currentOutputLinear;
      mWetMix[i] = currentMix;

      // GR이 커질수록 FET 비선형성이 강해진다(0dB면 클린).
      float saturationMix = std::min(grDb / kFetSaturationGrDbForFullMix, 1.0f);
      if (ctrl.allButtonsIn)
        saturationMix = std::min(saturationMix + kAllButtonsExtraSaturationMix, 1.0f);
      mSatMix[i] = saturationMix;
    }

    // --- 2단계: 새츄레이션 (등급에 따라 베이스레이트 또는 2x) ---
    if (quality == SatQuality::Oversampled2x)
    {
      const int factor = mOversampler[0].factor();
      for (size_t c = 0; c < numChannels; ++c)
      {
        mOversampler[c].up(mDriven[c].data(), static_cast<int>(n), mUpScratch[c].data());
        const int hi = static_cast<int>(n) * factor;
        for (int i = 0; i < hi; ++i)
        {
          const float x = mUpScratch[c][i];
          const float m = mSatMix[static_cast<size_t>(i) / static_cast<size_t>(factor)];
          mUpScratch[c][i] = x + m * (fetShape(x) - x);
        }
        mOversampler[c].down(mUpScratch[c].data(), mSaturated[c].data(), static_cast<int>(n));
      }
    }
    else
    {
      for (size_t c = 0; c < numChannels; ++c)
      {
        for (size_t i = 0; i < n; ++i)
        {
          const float x = mDriven[c][i];
          mSaturated[c][i] = x + mSatMix[i] * (fetShape(x) - x);
        }
      }
    }

    // --- 3단계: 게인 + DC 블로킹 + dry/wet 결합 ---
    for (size_t i = 0; i < n; ++i)
    {
      for (size_t c = 0; c < numChannels; ++c)
      {
        // dry 지연 라인: 새츄레이션 등급이 지연을 만들면 dry도 같은 만큼 늦춰
        // 병렬 Mix에서 위상이 어긋나지 않게 한다(콤 필터링 방지).
        mDryLine[c][mDryPos] = mDryIn[c][i]; // 순수 입력 dry (Input 게인 미적용)
        const int readPos = (mDryPos - ctrl.latency + kDryLineSize) % kDryLineSize;
        const float dry = mDryLine[c][readPos];

        // 새츄레이션 뒤에 리덕션을 곱한다 — 감쇠된 출력이 아니라 통과 중인
        // 신호를 FET가 왜곡하는 실제 동작과 순서를 맞춘 것(Phase 2의 THD 역설 수정).
        const float wetRaw = mSaturated[c][i] * mGrLinear[i] * mOutLinear[i];
        // wet 경로에만 DC 블로커를 둔다 — Mix=0일 때 dry가 비트 단위로 그대로
        // 나가야 하는 Phase 4 계약을 깨지 않기 위함(eon_dsp double DCBlocker).
        const float wet = mDcBlocker[c].process(wetRaw);

        // Wet/Dry 믹스(병렬 컴프레션). Input/Output 게인은 wet 경로에만 적용되고
        // dry는 원본 그대로 유지된다 — Mix를 줄였을 때 dry 신호가 Input 드라이브만큼
        // 커지는 부작용이 없도록 한 것(UAD 방식).
        buffer[c][offset + i] = static_cast<SampleType>(dry + mWetMix[i] * (wet - dry));
      }
      mDryPos = (mDryPos + 1) % kDryLineSize;
    }
  }

  float timeConstantToAlpha(float timeSec) const noexcept
  {
    return 1.0f - std::exp(-1.0f / (static_cast<float>(sampleRate) * timeSec));
  }

  static float dbToLinear(float db) noexcept { return std::pow(10.0f, db / 20.0f); }

  // 1차 IIR 스무더. 목표값에 지수적으로 수렴하므로 잔차가 무한히 작아지는데,
  // 그대로 두면 denormal 영역에 진입할 수 있다. 잔차가 충분히 작으면 목표값으로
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
  // 넘겨서 컴프레션을 건다. 문서에 따르면 ratio가 높을수록 유효 임계값도 함께
  // 상승해 강한 피크에만 반응한다. 아래 오프셋은 정성적 사실만 반영한 미검증
  // 근사치이며 실제 하드웨어/UAD 실측으로 보정해야 한다(ROADMAP Phase 2).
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
  std::atomic<SatQuality> targetSatQuality;

  // 오디오 스레드 전용 상태 (블록 간 연속성을 위해 유지)
  float currentInputLinear;
  float currentOutputLinear;
  float currentMix;
  float currentThresholdDb;
  float currentRatioValue;
  float envelopeDb;
  float grDb;

  // 준비 단계에서만 크기가 바뀌는 버퍼들
  size_t mMaxBlock = static_cast<size_t>(kDefaultMaxBlock);
  std::vector<float> mDriven[kMaxChannels];
  std::vector<float> mDryIn[kMaxChannels];
  std::vector<float> mSaturated[kMaxChannels];
  std::vector<float> mUpScratch[kMaxChannels];
  std::vector<float> mGrLinear;
  std::vector<float> mOutLinear;
  std::vector<float> mWetMix;
  std::vector<float> mSatMix;

  eon::Oversampler mOversampler[kMaxChannels];
  eon::DCBlocker mDcBlocker[kMaxChannels];
  float mDryLine[kMaxChannels][kDryLineSize] = {};
  int mDryPos = 0;

  SatQuality mActiveQuality = SatQuality::Oversampled2x;
};

#endif // FET1176_PROCESSOR_HPP
