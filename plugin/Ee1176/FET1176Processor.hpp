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

// UAD 1176 계열의 리비전별 색채를 분리하기 위한 프로파일.
// 현재 설치된 UADx generic 플러그인은 이 선택지를 노출하지 않으므로,
// Rev E는 기존 ii76 동작을 보존하고 Rev A는 공개된 "더 높은 왜곡" 경향을
// 반영한 provisional profile로 둔다. 실제 revision별 UAD 캡처가 확보되면
// 아래 계수를 측정값으로 교체한다.
enum class RevisionProfile
{
  RevE = 0,
  RevA = 1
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
// 정확히 35 샘플(정수)이라 지연 보상이 샘플 단위로 정확하다. 4x는 왕복 지연이
// 46.5 샘플(소수)이라, wet 경로에 대칭 4탭 Lagrange 소수 지연(+1.5샘플)을 얹어
// 총 48 샘플로 맞춘다 — dry 정수 지연과 샘플 단위로 정렬되고, dry 자체는
// 여전히 순수 지연이라 Mix=0 비트 단위 바이패스 계약이 유지된다.
enum class SatQuality
{
  BaseRate = 0,        // 오버샘플링 없음. 레이턴시 0, 기존 동작과 동일한 경로.
  Oversampled2x = 1,   // eon_dsp half-band 2x 왕복 + 새츄레이션. 레이턴시는 보고값 참조.
  Oversampled4x = 2    // 2스테이지 4x 왕복(46.5샘플) + wet 전용 Lagrange 지연 = 48샘플.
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
  // UAD generic ratio-level sweep shows a much smaller hot-level color step
  // than the original provisional value. Keep All Buttons distinct, but do
  // not saturate the FET stage fully at every sustained hot level.
  static constexpr float kAllButtonsExtraSaturationMix = 0.20f;
  // All Buttons In reshapes the circuit bias, which the reference shows as a much
  // stronger even-harmonic (and slightly stronger odd-harmonic) color.
  static constexpr float kAllButtonsEvenMaxMix = 1.0f;
  static constexpr float kAllButtonsEvenGrReferenceDb = 14.0f;
  static constexpr float kAllButtonsEvenGrSlope = 0.075f;
  // All Buttons extra even drive decays with GR: the reference adds ~5 dB of
  // 2nd harmonic at hot (GR~14.5) and ~3.6 dB at nominal (GR~3.3) over the
  // shared even path, so a flat +0.065 boost overshoots hot_all by 3.8 dB.
  static constexpr float kAllButtonsExtraEvenDrive = 0.065f;
  static constexpr float kAllButtonsEvenDriveGrRefDb = 11.0f;
  static constexpr float kAllButtonsEvenDriveGrDbPerDb = 3.0f;
  static constexpr float kAllButtonsExtraFetDrive = 2.20f;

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
    , targetRevision(RevisionProfile::RevE)
    , targetHeadroomDb(0.0f)
    , targetSidechainTilt(0.0f)
    , targetColorBox(false)
    , currentInputLinear(1.0f)
    , currentOutputLinear(1.0f)
    , currentMix(1.0f)
    , currentRevisionMix(0.0f)
    , currentHeadroomDb(0.0f)
    , currentSidechainTilt(0.0f)
    , currentColorBoxMix(0.0f)
    , currentAllButtons(0.0f)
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
      // Oversampler는 최대 3스테이지(8x)까지 허용하므로 그 배수로 잡는다.
      mUpScratch[c].assign(cap * 8u, 0.0f);
    }
    mGrLinear.assign(cap, 1.0f);
    mOutLinear.assign(cap, 1.0f);
    mWetMix.assign(cap, 1.0f);
    mSatMix.assign(cap, 0.0f);
    mInputAmpMix.assign(cap, 0.0f);
    mOutputAmpMix.assign(cap, 0.0f);
    mEvenMix.assign(cap, 0.0f);
    mRevisionMix.assign(cap, 0.0f);

    for (size_t c = 0; c < kMaxChannels; ++c)
    {
      const int stages =
        (targetSatQuality.load(std::memory_order_relaxed) == SatQuality::Oversampled4x) ? 2 : 1;
      mOversampler[c].setStages(stages);
      mOversampler[c].prepare(static_cast<int>(cap));
      // 5 Hz: 20/30 Hz ±1 dB 스펙을 통과시키는 대신 DC 정착이 약 32 ms로 느려진다.
      mDcBlocker[c].prepare(sampleRate, 5.0);
    }

    // 재생 시작 시점에 스무딩 램프가 남아 있지 않도록 목표값으로 맞춘다.
    currentInputLinear = dbToLinear(targetInputDb.load(std::memory_order_relaxed));
    currentOutputLinear = dbToLinear(targetOutputDb.load(std::memory_order_relaxed));
    currentMix = targetMix.load(std::memory_order_relaxed);
    currentRevisionMix = targetRevision.load(std::memory_order_relaxed) == RevisionProfile::RevA ? 1.0f : 0.0f;
    currentHeadroomDb = targetHeadroomDb.load(std::memory_order_relaxed);
    currentSidechainTilt = std::clamp(targetSidechainTilt.load(std::memory_order_relaxed), 0.0f, 1.0f);
    currentColorBoxMix = targetColorBox.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
    currentAllButtons = targetAllButtonsIn.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
    {
      const CompRatio r = targetRatio.load(std::memory_order_relaxed);
      const bool abi = targetAllButtonsIn.load(std::memory_order_relaxed);
      currentThresholdDb = abi ? ratioThresholdDb(r) - kAllButtonsThresholdDropDb : ratioThresholdDb(r);
      currentRatioValue = abi ? kAllButtonsRatio : ratioNumericValue(r);
    }

    // Sync the grade with the target. When they disagree the first process()
    // treats it as a grade change and runs resetDspState() one extra time.
    // prepare() already clears all DSP state below, so the audio result is the
    // same either way; matching the flag here means the process() branch only
    // ever answers "did the grade actually change?".
    // Measured: no audio difference (dsp-tests/fet1176_quality_boundary_test.cpp
    // reports 0.000e+00 for both start-path cases with and without this line).
    // This is a clarity change, not a defect fix.
    mActiveQuality = targetSatQuality.load(std::memory_order_relaxed);

    resetDspState();
  }

  // --- 메시지 스레드(파라미터 변경 콜백)에서만 호출 ---
  void setInputDb(float db) noexcept { targetInputDb.store(db, std::memory_order_relaxed); }
  void setOutputDb(float db) noexcept { targetOutputDb.store(db, std::memory_order_relaxed); }
  void setAttackSec(float sec) noexcept { targetAttackSec.store(sec, std::memory_order_relaxed); }
  void setReleaseSec(float sec) noexcept { targetReleaseSec.store(sec, std::memory_order_relaxed); }
  void setReleaseNorm(float norm) noexcept { targetReleaseNorm.store(norm, std::memory_order_relaxed); }
  void setRatio(CompRatio r) noexcept { targetRatio.store(r, std::memory_order_relaxed); }
  void setAllButtonsIn(bool enabled) noexcept { targetAllButtonsIn.store(enabled, std::memory_order_relaxed); }
  // 0.0 = 완전 dry(바이패스), 1.0 = 완전 wet. 병렬(뉴욕) 컴프레션용.
  void setMix(float mix) noexcept { targetMix.store(mix, std::memory_order_relaxed); }
  void setSatQuality(SatQuality q) noexcept { targetSatQuality.store(q, std::memory_order_relaxed); }
  void setRevision(RevisionProfile revision) noexcept { targetRevision.store(revision, std::memory_order_relaxed); }
  void setHeadroomDb(float db) noexcept { targetHeadroomDb.store(db, std::memory_order_relaxed); }
  void setSidechainTilt(float amount) noexcept { targetSidechainTilt.store(amount, std::memory_order_relaxed); }
  void setColorBox(bool enabled) noexcept { targetColorBox.store(enabled, std::memory_order_relaxed); }

  // 현재 게인 리덕션량(dB, 양수)을 UI 미터링 등에 쓸 수 있도록 노출.
  float getGainReductionDb() const noexcept { return grDb; }

  // 디텍터 엔벨로프 자체(dB)를 노출 — 오프라인 검증(dsp-tests/)에서 임계값
  // 비선형성과 분리된 순수 시정수를 확인하는 용도. 오디오 동작에는 쓰이지 않는다.
  float getEnvelopeDb() const noexcept { return envelopeDb; }

  // 현재 새츄레이션 등급이 유발하는 지연(샘플). 호스트에는 이 값을 그대로 보고해야
  // dry/wet 정렬과 PDC가 맞는다. BaseRate 등급에서는 0.
  int getLatencySamples() const noexcept
  {
    return latencyForQuality(targetSatQuality.load(std::memory_order_relaxed));
  }

  // 등급별 총 왕복 지연(정수 샘플). 2x는 half-band 왕복이 정확히 35, 4x는
  // 46.5에 wet 전용 Lagrange 지연(+1.5)을 더해 정확히 48이 된다.
  static int latencyForQuality(SatQuality q) noexcept
  {
    switch (q)
    {
      case SatQuality::BaseRate:       return 0;
      case SatQuality::Oversampled2x:  return 35;
      case SatQuality::Oversampled4x:  return 48;
    }
    return 0;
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
    ctrl.releaseNorm = targetReleaseNorm.load(std::memory_order_relaxed);
    ctrl.allButtonsIn = targetAllButtonsIn.load(std::memory_order_relaxed);
    ctrl.revision = targetRevision.load(std::memory_order_relaxed);
    ctrl.headroomDb = targetHeadroomDb.load(std::memory_order_relaxed);
    ctrl.sidechainTilt = std::clamp(targetSidechainTilt.load(std::memory_order_relaxed), 0.0f, 1.0f);
    ctrl.colorBox = targetColorBox.load(std::memory_order_relaxed);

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
      const int stages = (quality == SatQuality::Oversampled4x) ? 2 : 1;
      for (size_t c = 0; c < kMaxChannels; ++c)
        mOversampler[c].setStages(stages);
      resetDspState();
    }
    ctrl.latency = latencyForQuality(quality);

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
  // The level-matched UAD comparison shows the odd-harmonic (3rd) content of the
  // reference staying roughly flat as compression increases (-68 dBc nominal,
  // -71 dBc hot), so the GR-proportional FET mix saturates instead of running to
  // full mix the way the earlier provisional value did.
  static constexpr float kFetSaturationGrDbForFullMix = 20.0f;
  static constexpr float kFetSaturationMaxMix = 0.26f;

  // Input-amplifier asymmetry. A symmetric tanh produces odd harmonics only, yet
  // every level-matched reference capture is dominated by the 2nd harmonic
  // (-62 dBc at nominal, -50 dBc hot). This bounded even-harmonic term rides on
  // the Input drive, so it is exactly zero at the 0 dB reference and grows with
  // signal level the way the reference does.
  static constexpr float kEvenStartDb = 0.0f;
  static constexpr float kEvenFullDb = 20.0f;
  // The level-matched UAD sweep shows the reference's 2nd harmonic RISING with
  // gain reduction (~flat -62 dBc ours vs -62.2/-65.7 UAD across nominal
  // r4->r20, matched at hot GR>=13 dB). An input-drive-only even path
  // overshoots by up to +3.2 dB at low GR, so below ~7 dB GR the even mix is
  // attenuated ~0.7 dB per dB of GR deficit. The All Buttons override path
  // already carries its own GR law and stays untouched.
  static constexpr float kEvenGrFullDb = 7.2f;
  static constexpr float kEvenGrSlopeDbPerDb = 0.7f;
  // All-Buttons 짝수 성분의 최소 블렌드. GR이 기준점을 넘어도 0으로 꺼지지 않는다.
  static constexpr float kEvenMinMix = 0.09f;

  // UAD 1176 계열은 FET gain reduction만이 아니라 input/output amplifier
  // 경로도 색채를 만든다. 기존 FET stage보다 낮은 drive의 독립 stage로 두고,
  // 각 노브가 충분히 올라갔을 때만 서서히 섞는다. 0 dB 기준점에서는 mix가
  // 0이므로 기존 timing/THD 회귀와 기본 preset의 선형 동작을 보존한다.
  static constexpr float kInputAmpStartDb = 6.0f;
  static constexpr float kInputAmpFullDb = 30.0f;
  static constexpr float kOutputAmpStartDb = 3.0f;
  static constexpr float kOutputAmpFullDb = 15.0f;
  static constexpr float kColorBoxSaturationMix = 0.12f;

  struct RevisionTuning
  {
    float inputAmpDrive;
    float outputAmpDrive;
    float fetDrive;
    float evenDrive;
  };

  // Rev E는 U1에서 검증한 값을 그대로 유지한다. Rev A는 같은 노브 위치에서
  // amplifier/FET stage의 drive가 더 빨리 색채를 내도록 한 첫 프로파일이다.
  // Calibrated first against the installed generic UADx sweep. Rev A remains
  // provisional until a revision-specific UAD reference is available.
  static constexpr RevisionTuning kRevETuning {0.20f, 0.14f, 0.50f, 0.195f};
  static constexpr RevisionTuning kRevATuning {0.26f, 0.19f, 0.64f, 0.250f};

  static constexpr int kDefaultMaxBlock = 4096;
  static constexpr int kMinBlockCapacity = 2048;
  static constexpr int kMaxBlockCapacity = 16384;
  // dry 경로 지연 보상용 링 버퍼. 4x(46.5)까지 감안해 넉넉히 잡는다.
  static constexpr int kDryLineSize = 64;
  // 4x wet 경로의 Thiran 2차 allpass. D=1.5 샘플(46.5 + 1.5 = 48).
  static constexpr float kThiranA1 = 0.4f;
  static constexpr float kThiranA2 = -1.0f / 35.0f;

  // 디텍터와 릴리스 스케줄러의 시정수. 값은 UADx 대비 보정 결과라 바꾸지 않는다.
  static constexpr float kParamSmoothSec = 0.005f;
  static constexpr float kSidechainSmoothSec = 0.010f;
  static constexpr float kCrestHoldSec = 0.003f;
  static constexpr float kTransitionStartSec = 0.02f;
  static constexpr float kTransitionSpanSec = 0.20f;
  static constexpr float kLongArmStartSec = 0.22f;
  static constexpr float kLongArmSpanSec = 0.78f;
  static constexpr float kProgramStartSec = 1.0f;
  static constexpr float kProgramSpanSec = 3.0f;
  static constexpr float kDwellCapSec = 5.0f;
  static constexpr float kReleaseFastScale = 0.65f;
  static constexpr float kReleaseFastScaleAbi = 0.55f;
  static constexpr float kReleaseSlowScale = 1.0f;
  static constexpr float kReleaseSlowScaleAbi = 1.2f;
  static constexpr float kLongArmGain = 0.07f;
  static constexpr float kProgramGainMin = 0.10f;
  static constexpr float kProgramGainSpan = 0.75f;

  struct Controls
  {
    float inLin = 1.0f, outLin = 1.0f, mix = 1.0f;
    float thresholdDb = 0.0f, ratioValue = 4.0f;
    float attackSec = 0.0003f, releaseSec = 0.3f;
    float releaseNorm = 0.5f;
    bool allButtonsIn = false;
    RevisionProfile revision = RevisionProfile::RevE;
    float headroomDb = 0.0f;
    float sidechainTilt = 0.0f;
    bool colorBox = false;
    int latency = 0;
  };

  // FET 새츄레이션 전달함수. 기존 캐릭터와 드라이브 상수를 그대로 유지한다.
  static RevisionTuning blendRevisionTuning(float revisionMix) noexcept
  {
    return {
      kRevETuning.inputAmpDrive + revisionMix * (kRevATuning.inputAmpDrive - kRevETuning.inputAmpDrive),
      kRevETuning.outputAmpDrive + revisionMix * (kRevATuning.outputAmpDrive - kRevETuning.outputAmpDrive),
      kRevETuning.fetDrive + revisionMix * (kRevATuning.fetDrive - kRevETuning.fetDrive),
      kRevETuning.evenDrive + revisionMix * (kRevATuning.evenDrive - kRevETuning.evenDrive)
    };
  }

  static float fetShape(float x, float drive) noexcept
  {
    // Normalise by drive, not tanh(drive): a drive stage adds curvature, not
    // small-signal gain. tanh(drive) normalisation made +8.7 dB at drive 2.7.
    return drive > 1.0e-6f ? std::tanh(drive * x) / drive : x;
  }

  // Even (asymmetric) component. Squaring the bounded odd shaper yields only
  // even-order harmonics, and its DC offset is removed by the wet-path blocker.
  static float evenShape(float x, float drive) noexcept
  {
    const float t = std::tanh(drive * x);
    return t * t;
  }

  static float ampShape(float x, float drive) noexcept
  {
    const float norm = std::tanh(drive);
    return norm > 1.0e-6f ? std::tanh(drive * x) / norm : x;
  }

  static float controlColorMix(float driveDb, float startDb, float fullDb) noexcept
  {
    return std::clamp((driveDb - startDb) / (fullDb - startDb), 0.0f, 1.0f);
  }

  // FET/even/input-amp colour for one sample. Both grades run this same path so
  // a calibration change cannot land in only one of them.
  float colorSample(float x, size_t idx) const noexcept
  {
    const RevisionTuning tuning = blendRevisionTuning(mRevisionMix[idx]);
    const float inputColored = x + mInputAmpMix[idx] * (ampShape(x, tuning.inputAmpDrive) - x);
    const float grForColor = std::max(0.0f, -linearToDb(mGrLinear[idx]));
    const float allEvenTarget = std::clamp(
      kAllButtonsEvenMaxMix
        - kAllButtonsEvenGrSlope * std::max(0.0f, grForColor - kAllButtonsEvenGrReferenceDb),
      kEvenMinMix, kAllButtonsEvenMaxMix);
    const float baseEvenMix = mEvenMix[idx] * dbToLinear(
      -kEvenGrSlopeDbPerDb * std::max(0.0f, kEvenGrFullDb - grForColor));
    const float evenMix = baseEvenMix
      + currentAllButtons * (allEvenTarget - baseEvenMix);
    const float fetDrive = tuning.fetDrive + currentAllButtons * kAllButtonsExtraFetDrive;
    const float evenDrive = tuning.evenDrive
      + currentAllButtons * kAllButtonsExtraEvenDrive
          * dbToLinear(-kAllButtonsEvenDriveGrDbPerDb
                       * std::max(0.0f, grForColor - kAllButtonsEvenDriveGrRefDb));
    // The reference keeps the odd FET component comparatively stable as
    // compression increases, while the asymmetric even component follows the
    // driven input level. Apply those paths at their respective circuit
    // positions so a hot input does not inflate the 3rd harmonic before GR.
    const float compressed = inputColored * mGrLinear[idx];
    const float oddColored = compressed
      + mSatMix[idx] * (fetShape(compressed, fetDrive) - compressed);
    return oddColored + evenMix * evenShape(inputColored, evenDrive) * mGrLinear[idx];
  }

  void resetDspState() noexcept
  {
    envelopeDb = kFloorDb;
    grDb = 0.0f;
    mCompressionDwellSamples = 0;
    mWasAboveThreshold = false;
    mReleaseScale = 1.0f;
    mEnvLin = 0.0f;
    mSidechainLow = 0.0f;
    mDryPos = 0;
    for (size_t c = 0; c < kMaxChannels; ++c)
    {
      mOversampler[c].reset();
      mDcBlocker[c].reset();
      mApX1[c] = mApX2[c] = mApY1[c] = mApY2[c] = 0.0f;
      for (int i = 0; i < kDryLineSize; ++i)
        mDryLine[c][i] = 0.0f;
    }
  }

  template <typename SampleType>
  void processChunk(SampleType** buffer, size_t numChannels, size_t offset, size_t n,
                    const Controls& ctrl, SatQuality quality) noexcept
  {
    updateDetector(buffer, numChannels, offset, n, ctrl);
    colorStage(numChannels, n, quality);
    mixOutput(buffer, numChannels, offset, n, ctrl, quality);
  }

  // 1단계: 디텍터, 프로그램-디펜던트 엔벨로프, GR과 새츄레이션 계수.
  template <typename SampleType>
  void updateDetector(SampleType** buffer, size_t numChannels, size_t offset, size_t n,
                      const Controls& ctrl) noexcept
  {
    const float gainAlpha = timeConstantToAlpha(kParamSmoothSec);
    const float attackAlpha = timeConstantToAlpha(ctrl.attackSec);
    const float sidechainAlpha = timeConstantToAlpha(kSidechainSmoothSec);
    const float holdDecay = std::exp(-1.0f / (static_cast<float>(sampleRate) * kCrestHoldSec));

    for (size_t i = 0; i < n; ++i)
    {
      smoothTowards(currentInputLinear, ctrl.inLin, gainAlpha);
      smoothTowards(currentOutputLinear, ctrl.outLin, gainAlpha);
      smoothTowards(currentMix, ctrl.mix, gainAlpha);
      smoothTowards(currentRevisionMix,
                    ctrl.revision == RevisionProfile::RevA ? 1.0f : 0.0f,
                    gainAlpha);
      smoothTowards(currentHeadroomDb, ctrl.headroomDb, gainAlpha);
      smoothTowards(currentSidechainTilt, ctrl.sidechainTilt, gainAlpha);
      smoothTowards(currentColorBoxMix, ctrl.colorBox ? 1.0f : 0.0f, gainAlpha);
      smoothTowards(currentAllButtons, ctrl.allButtonsIn ? 1.0f : 0.0f, gainAlpha);

      const RevisionTuning tuning = blendRevisionTuning(currentRevisionMix);
      mRevisionMix[i] = currentRevisionMix;

      // Ratio 전환과 All-Buttons-In 토글도 스무딩한다. 이 둘은 threshold와
      // ratio를 동시에 바꾸므로 그대로 두면 grDb가 한 샘플 만에 몇 dB씩 점프해
      // 딸깍 소리가 난다. 파라미터가 고정된 정상 상태에서는 current*가 target*과
      // 같아져 GR 계산식이 완전히 동일해지므로 어택/릴리즈 시정수에는 영향이 없다.
      smoothTowards(currentThresholdDb, ctrl.thresholdDb, gainAlpha);
      smoothTowards(currentRatioValue, ctrl.ratioValue, gainAlpha);

      const float inputDb = linearToDb(currentInputLinear);
      const float outputDb = linearToDb(currentOutputLinear);
      mInputAmpMix[i] = controlColorMix(inputDb, kInputAmpStartDb, kInputAmpFullDb);
      mOutputAmpMix[i] = controlColorMix(outputDb, kOutputAmpStartDb, kOutputAmpFullDb);
      // The All Buttons contribution is applied after the detector updates GR,
      // because the reference's extra asymmetry falls at the hottest levels.
      mEvenMix[i] = controlColorMix(inputDb, kEvenStartDb, kEvenFullDb);

      // 스테레오 링크: 전 채널 중 절대값이 가장 큰 샘플을 디텍터 입력으로 사용
      float peak = 0.0f;
      for (size_t c = 0; c < numChannels; ++c)
      {
        const float dry = static_cast<float>(buffer[c][offset + i]);
        mDryIn[c][i] = dry;
        mDriven[c][i] = dry * currentInputLinear;
        const float detectorSample = mDriven[c][i]
          + mInputAmpMix[i] * (ampShape(mDriven[c][i], tuning.inputAmpDrive) - mDriven[c][i]);
        peak = std::max(peak, std::fabs(detectorSample));
      }
      for (size_t c = numChannels; c < kMaxChannels; ++c)
        mDriven[c][i] = 0.0f;

      // Modern extension: tilt the detector toward fast-changing content.
      // At zero the original detector path is bit-for-bit unchanged.
      mSidechainLow += sidechainAlpha * (peak - mSidechainLow);
      const float tiltedPeak = peak + currentSidechainTilt * std::max(peak - mSidechainLow, 0.0f);
      // Hold the linear crest across a carrier period: without it the dB
      // one-pole sees the between-crest dips of a sine carrier, which resets
      // the dwell decision below and makes the release time carrier-dependent.
      mEnvLin = std::max(tiltedPeak, mEnvLin * holdDecay);
      const float heldDb = linearToDb(mEnvLin) - currentHeadroomDb;

      // 프로그램-디펜던트 엔벨로프: 짧은 피크는 빠르게, 오래 유지된 압축은
      // 느리게 회복한다. All-Buttons-In은 회로 바이어스 변화가 더 커지는
      // transition을 재현하기 위해 fast/slow 범위를 조금 넓힌다.
      const bool aboveThreshold = heldDb > currentThresholdDb;
      if (aboveThreshold)
      {
        mCompressionDwellSamples = std::min<std::size_t>(
          mCompressionDwellSamples + 1,
          static_cast<std::size_t>(sampleRate * kDwellCapSec));
        mWasAboveThreshold = true;
      }
      else if (mWasAboveThreshold)
      {
        const float dwellSec = static_cast<float>(mCompressionDwellSamples) / static_cast<float>(sampleRate);
        const float transition = std::clamp(
          (dwellSec - kTransitionStartSec) / kTransitionSpanSec, 0.0f, 1.0f);
        // UADx 실측(48k/512, 12 kHz, 0.25-4 s 홀드 6점) 기준으로 1 s 이후를
        // 제곱근 램프로 맞춘다. 0.22-1 s 완만한 상승도 같은 실측에서 나온 값.
        // 노브 0: 1159, 1214, 1288, 1355, 1376, 1389 ms
        // 노브 1:  48.6,  57.4,  75.0, 103.9, 120.1,  127.0 ms
        // shortcut: 1 s 미만의 빠른 노브(실측 48.6 ms)는 단일 배율 모델로 못 맞춘다,
        //           UADx 근처까지 가려면 고정 고속 시정수를 따로 두는 2단 릴리스가 필요하다.
        const float longArm = std::clamp(
          (dwellSec - kLongArmStartSec) / kLongArmSpanSec, 0.0f, 1.0f);
        const float program = std::sqrt(
          std::clamp((dwellSec - kProgramStartSec) / kProgramSpanSec, 0.0f, 1.0f));
        const float fastScale = ctrl.allButtonsIn ? kReleaseFastScaleAbi : kReleaseFastScale;
        const float slowScale = ctrl.allButtonsIn ? kReleaseSlowScaleAbi : kReleaseSlowScale;
        mReleaseScale = (fastScale + transition * (slowScale - fastScale))
                      * (1.0f + kLongArmGain * longArm
                         + program * (kProgramGainMin + kProgramGainSpan * ctrl.releaseNorm));
        mWasAboveThreshold = false;
        mCompressionDwellSamples = 0;
      }

      const float releaseAlpha = timeConstantToAlpha(ctrl.releaseSec * mReleaseScale);
      const float detAlpha = (heldDb > envelopeDb) ? attackAlpha : releaseAlpha;
      envelopeDb += detAlpha * (heldDb - envelopeDb);

      // 정적 특성 곡선: 임계값 초과분만 ratio 비율로 압축 (하드 니).
      // 어택/릴리즈 시정수는 위의 envelopeDb 스무딩 한 단계에서 전부 반영되므로
      // GR을 여기서 다시 스무딩하지 않는다(2차 캐스케이드 방지).
      const float overDb = envelopeDb - currentThresholdDb;
      const float baseGrDb = (overDb > 0.0f)
        ? overDb * (1.0f - 1.0f / currentRatioValue)
        : 0.0f;
      grDb = baseGrDb * (1.0f - currentColorBoxMix);

      mGrLinear[i] = dbToLinear(-grDb);
      mOutLinear[i] = currentOutputLinear;
      mWetMix[i] = currentMix;

      // GR이 커질수록 FET 비선형성이 강해진다(0dB면 클린).
      float saturationMix = std::min(grDb / kFetSaturationGrDbForFullMix, kFetSaturationMaxMix);
      saturationMix = std::min(saturationMix + currentAllButtons * kAllButtonsExtraSaturationMix, 1.0f);
      saturationMix = std::max(saturationMix, kColorBoxSaturationMix * currentColorBoxMix);
      mSatMix[i] = saturationMix;
    }
  }

  // 2단계: FET와 앰프 색채. 등급에 따라 베이스레이트 또는 오버샘플드로 처리한다.
  void colorStage(size_t numChannels, size_t n, SatQuality quality) noexcept
  {
    if (quality != SatQuality::BaseRate)
    {
      const int factor = mOversampler[0].factor();
      for (size_t c = 0; c < numChannels; ++c)
      {
        mOversampler[c].up(mDriven[c].data(), static_cast<int>(n), mUpScratch[c].data());
        const int hi = static_cast<int>(n) * factor;
        for (int i = 0; i < hi; ++i)
          mUpScratch[c][i] = colorSample(
            mUpScratch[c][i], static_cast<size_t>(i) / static_cast<size_t>(factor));
        mOversampler[c].down(mUpScratch[c].data(), mSaturated[c].data(), static_cast<int>(n));
      }
    }
    else
    {
      for (size_t c = 0; c < numChannels; ++c)
        for (size_t i = 0; i < n; ++i)
          mSaturated[c][i] = colorSample(mDriven[c][i], i);
    }
  }

  // 3단계: 출력 게인, DC 블로킹, 지연 보상, dry/wet 결합.
  template <typename SampleType>
  void mixOutput(SampleType** buffer, size_t numChannels, size_t offset, size_t n,
                 const Controls& ctrl, SatQuality quality) noexcept
  {
    for (size_t i = 0; i < n; ++i)
    {
      for (size_t c = 0; c < numChannels; ++c)
      {
        // dry 지연 라인: 새츄레이션 등급이 지연을 만들면 dry도 같은 만큼 늦춰
        // 병렬 Mix에서 위상이 어긋나지 않게 한다(콤 필터링 방지).
        mDryLine[c][mDryPos] = mDryIn[c][i]; // 순수 입력 dry (Input 게인 미적용)
        const int readPos = (mDryPos - ctrl.latency + kDryLineSize) % kDryLineSize;
        const float dry = mDryLine[c][readPos];

        // mSaturated already contains the detector gain reduction. Keeping the
        // output trim here avoids applying the same GR twice after the odd FET
        // path was moved to the post-compression signal position.
        const float wetAfterGain = mSaturated[c][i] * mOutLinear[i];
        const RevisionTuning tuning = blendRevisionTuning(mRevisionMix[i]);
        const float wetRaw = wetAfterGain
          + mOutputAmpMix[i] * (ampShape(wetAfterGain, tuning.outputAmpDrive) - wetAfterGain);
        // wet 경로에만 DC 블로커를 둔다 — Mix=0일 때 dry가 비트 단위로 그대로
        // 나가야 하는 Phase 4 계약을 깨지 않기 위함(eon_dsp double DCBlocker).
        float wet = mDcBlocker[c].process(wetRaw);

        // 4x 등급: 오버샘플러 왕복 지연이 46.5샘플이라 dry의 정수 지연과 맞추려면
        // wet에 1.5샘플이 더 필요하다. 2차 Thiran allpass(D=1.5)는 크기가 1이라
        // 7 kHz에서 THD를 깎지 않는다(구 4탭 Lagrange는 ~1% 낮췄다).
        if (quality == SatQuality::Oversampled4x)
        {
          const float y = kThiranA2 * wet + kThiranA1 * mApX1[c] + mApX2[c]
                        - kThiranA1 * mApY1[c] - kThiranA2 * mApY2[c];
          mApX2[c] = mApX1[c];
          mApX1[c] = wet;
          mApY2[c] = mApY1[c];
          mApY1[c] = y;
          wet = y;
        }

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
  std::atomic<float> targetReleaseNorm{0.5f};
  std::atomic<CompRatio> targetRatio;
  std::atomic<bool> targetAllButtonsIn;
  std::atomic<float> targetMix;
  std::atomic<SatQuality> targetSatQuality;
  std::atomic<RevisionProfile> targetRevision;
  std::atomic<float> targetHeadroomDb;
  std::atomic<float> targetSidechainTilt;
  std::atomic<bool> targetColorBox;

  // 오디오 스레드 전용 상태 (블록 간 연속성을 위해 유지)
  float currentInputLinear;
  float currentOutputLinear;
  float currentMix;
  float currentRevisionMix;
  float currentHeadroomDb;
  float currentSidechainTilt;
  float currentColorBoxMix;
  float currentAllButtons;
  float currentThresholdDb;
  float currentRatioValue;
  float envelopeDb;
  float grDb;
  std::size_t mCompressionDwellSamples = 0;
  bool mWasAboveThreshold = false;
  float mReleaseScale = 1.0f;
  float mEnvLin = 0.0f;
  float mSidechainLow = 0.0f;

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
  std::vector<float> mInputAmpMix;
  std::vector<float> mOutputAmpMix;
  std::vector<float> mEvenMix;
  std::vector<float> mRevisionMix;

  eon::Oversampler mOversampler[kMaxChannels];
  eon::DCBlocker mDcBlocker[kMaxChannels];
  float mDryLine[kMaxChannels][kDryLineSize] = {};
  int mDryPos = 0;
  float mApX1[kMaxChannels] = {};
  float mApX2[kMaxChannels] = {};
  float mApY1[kMaxChannels] = {};
  float mApY2[kMaxChannels] = {};

  SatQuality mActiveQuality = SatQuality::Oversampled2x;
};

#endif // FET1176_PROCESSOR_HPP
