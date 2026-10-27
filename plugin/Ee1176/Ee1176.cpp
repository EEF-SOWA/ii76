#include "Ee1176.h"
#include "IPlug_include_in_plug_src.h"
#include "IControls.h"
#include "ui/DesignSystem.h"
#include "ui/PanelFace.h"
#include "ui/HardwareParts.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#ifdef OS_MAC
#include <objc/message.h>
#include <objc/runtime.h>
// Debug aid: EE1176_FLOAT_UI=1 floats the editor above every other window so
// the faceplate can be inspected while other kiosk-style apps hold the screen.
// Purely opt-in through the environment; normal launches are unaffected.
static void FloatEditorWindow(void* pView)
{
  if (!pView)
    return;
  // IGraphicsMac::GetWindow() hands back the platform NSView; the window lives
  // one `-window` hop above it.
  using WindowFn = id (*)(id, SEL);
  id win = reinterpret_cast<WindowFn>(objc_msgSend)(static_cast<id>(pView), sel_registerName("window"));
  if (!win)
    return;
  using SetLevelFn = void (*)(id, SEL, long);
  reinterpret_cast<SetLevelFn>(objc_msgSend)(win, sel_registerName("setLevel:"), 3); // NSFloatingWindowLevel
  using OrderFrontFn = void (*)(id, SEL, id);
  reinterpret_cast<OrderFrontFn>(objc_msgSend)(win, sel_registerName("makeKeyAndOrderFront:"), nil);
}
#endif

Ee1176::Ee1176(const InstanceInfo& info)
: iplug::Plugin(info, MakeConfig(kNumParams, kNumPresets))
{
  GetParam(kParamInput)->InitGain("Input", 0.0, -20.0, 40.0, 0.1);
  GetParam(kParamOutput)->InitGain("Output", 0.0, -40.0, 20.0, 0.1);
  GetParam(kParamAttack)->InitDouble("Attack", 0.5, 0.0, 1.0, 0.001, "");
  GetParam(kParamRelease)->InitDouble("Release", 0.5, 0.0, 1.0, 0.001, "");
  GetParam(kParamRatio)->InitEnum("Ratio", 0, {"4:1", "8:1", "12:1", "20:1"});
  GetParam(kParamMix)->InitPercentage("Mix", 100.0);
  GetParam(kParamAllButtonsIn)->InitBool("AllButtonsIn", false);
  // 새츄레이션 anti-aliasing 등급. 기본 2x — 음색을 바꾸지 않고 aliasing만
  // 줄이므로(ROADMAP Phase 7 측정 참고) 켜둔 상태가 기본이다.
  GetParam(kParamOversampling)->InitEnum("Oversampling", 1, {"1x", "2x", "4x"});
  GetParam(kParamRevision)->InitEnum("Revision", 0, {"Rev E", "Rev A"});
  GetParam(kParamHeadroom)->InitDouble("Headroom", 0.5, 0.0, 1.0, 0.001, "");
  GetParam(kParamSidechainTilt)->InitDouble("SidechainTilt", 0.0, 0.0, 1.0, 0.001, "");
  GetParam(kParamColorBox)->InitBool("ColorBox", false);
  GetParam(kParamMeterMode)->InitEnum("Meter", 0, {"GR", "+8", "+4", "Off"});

  // 팩토리 프리셋 — 1176의 전형적인 용도별 출발점. Attack/Release는 0(느림)~
  // 1(빠름) 노멀라이즈 값(Ee1176.h 참고), Ratio는 인덱스(0=4:1..3=20:1).
  MakePresetFromNamedParams("Init", 13,
    kParamInput, 0.0, kParamOutput, 0.0, kParamAttack, 0.5, kParamRelease, 0.5,
    kParamRatio, 0, kParamMix, 100.0, kParamAllButtonsIn, 0, kParamOversampling, 1, kParamRevision, 0,
    kParamHeadroom, 0.5, kParamSidechainTilt, 0.0, kParamColorBox, 0, kParamMeterMode, 0);
  MakePresetFromNamedParams("Vocal Smooth", 13,
    kParamInput, 8.0, kParamOutput, -4.0, kParamAttack, 0.35, kParamRelease, 0.45,
    kParamRatio, 0, kParamMix, 100.0, kParamAllButtonsIn, 0, kParamOversampling, 1, kParamRevision, 0,
    kParamHeadroom, 0.5, kParamSidechainTilt, 0.0, kParamColorBox, 0, kParamMeterMode, 0);
  MakePresetFromNamedParams("Vocal British Mode", 13,
    kParamInput, 14.0, kParamOutput, -8.0, kParamAttack, 0.6, kParamRelease, 0.5,
    kParamRatio, 0, kParamMix, 100.0, kParamAllButtonsIn, 1, kParamOversampling, 1, kParamRevision, 1,
    kParamHeadroom, 0.5, kParamSidechainTilt, 0.0, kParamColorBox, 0, kParamMeterMode, 0);
  MakePresetFromNamedParams("Drum Bus Punch", 13,
    // 느린 어택으로 트랜지언트를 통과시킨 뒤 압축 → 펀치감 유지
    kParamInput, 10.0, kParamOutput, -5.0, kParamAttack, 0.1, kParamRelease, 0.85,
    kParamRatio, 0, kParamMix, 100.0, kParamAllButtonsIn, 0, kParamOversampling, 1, kParamRevision, 0,
    kParamHeadroom, 0.5, kParamSidechainTilt, 0.0, kParamColorBox, 0, kParamMeterMode, 0);
  MakePresetFromNamedParams("Bass Tighten", 13,
    kParamInput, 12.0, kParamOutput, -6.0, kParamAttack, 0.05, kParamRelease, 0.6,
    kParamRatio, 1, kParamMix, 100.0, kParamAllButtonsIn, 0, kParamOversampling, 1, kParamRevision, 0,
    kParamHeadroom, 0.5, kParamSidechainTilt, 0.0, kParamColorBox, 0, kParamMeterMode, 0);
  MakePresetFromNamedParams("Master Bus Glue", 13,
    // 얕은 드라이브 + 느린 어택/릴리즈 = 눈에 띄지 않는 접착 컴프레션
    kParamInput, 4.0, kParamOutput, -2.0, kParamAttack, 0.2, kParamRelease, 0.3,
    kParamRatio, 0, kParamMix, 100.0, kParamAllButtonsIn, 0, kParamOversampling, 1, kParamRevision, 0,
    kParamHeadroom, 0.5, kParamSidechainTilt, 0.0, kParamColorBox, 0, kParamMeterMode, 0);
  MakePresetFromNamedParams("Parallel NY Drums", 13,
    // 세게 눌러놓고 Mix로 원본과 섞는 병렬 컴프레션 (Phase 4 기능 활용)
    kParamInput, 20.0, kParamOutput, -12.0, kParamAttack, 0.9, kParamRelease, 0.9,
    kParamRatio, 3, kParamMix, 45.0, kParamAllButtonsIn, 0, kParamOversampling, 1, kParamRevision, 0,
    kParamHeadroom, 0.5, kParamSidechainTilt, 0.0, kParamColorBox, 0, kParamMeterMode, 0);
  MakePresetFromNamedParams("Fast Limiter", 13,
    kParamInput, 25.0, kParamOutput, -14.0, kParamAttack, 1.0, kParamRelease, 0.95,
    kParamRatio, 3, kParamMix, 100.0, kParamAllButtonsIn, 0, kParamOversampling, 1, kParamRevision, 0,
    kParamHeadroom, 0.5, kParamSidechainTilt, 0.0, kParamColorBox, 0, kParamMeterMode, 0);

#if IPLUG_EDITOR // http://bit.ly/2S64BDd
  mMakeGraphicsFunc = [&]() {
    return MakeGraphics(*this, PLUG_WIDTH, PLUG_HEIGHT, PLUG_FPS, GetScaleForScreen(PLUG_WIDTH, PLUG_HEIGHT));
  };

  mLayoutFunc = [&](IGraphics* pGraphics) {
    using namespace eon::ds;
    pGraphics->AttachCornerResizer(EUIResizerMode::Scale, false);
    // IGraphics only routes OnMouseOver()/OnMouseOut() when mouse-over tracking is
    // switched on. Without this line the All-Buttons-In plate never lights up and
    // the hand cursor never appears.
    pGraphics->EnableMouseOver(true);
    pGraphics->LoadFont(type::kPanel, ROBOTO_CONDENSED_FN);
    pGraphics->LoadFont(type::kPanelBold, ROBOTO_CONDENSED_BOLD_FN);
    pGraphics->LoadFont(type::kReadoutFace, ROBOTO_FN);

    const IRECT bounds = pGraphics->GetBounds();
    PanelLayout layout = MakePanelLayout(bounds);
    {
      WDL_String buildInfoStr;
      GetBuildInfoStr(buildInfoStr, __DATE__, __TIME__);
      layout.buildInfo = buildInfoStr.Get();
    }

    // Revision 파라미터에 연결된 faceplate가 Rev E/Rev A 명판과 색을 함께 갱신한다.
    pGraphics->AttachControl(new FaceplateControl(bounds, layout, kParamRevision));

    // --- 노브: 실물 1176처럼 연마 알루미늄 돔에 새겨진 포인터 ---
    pGraphics->AttachControl(new DomeKnobControl(layout.inputKnob, kParamInput, true, false));
    pGraphics->AttachControl(new DomeKnobControl(layout.outputKnob, kParamOutput, true, false));
    pGraphics->AttachControl(new DomeKnobControl(layout.attackKnob, kParamAttack, false, true));
    pGraphics->AttachControl(new DomeKnobControl(layout.releaseKnob, kParamRelease, false, true));

    // Live value readouts. The hardware faceplate prints no numeric display, so
    // the readout is kept small and amber and sits where a service label would
    // go. The control spans the faceplate because IGraphics::DrawControl clips
    // to the control rect, but it ignores the mouse so hit areas stay untouched.
    auto AttachKnobReadout = [&](const IRECT& knob, int paramIdx, EKnobReadoutKind kind, float below)
    {
      const IRECT textRect(knob.L, knob.B + below, knob.R, knob.B + below + 13.f);
      pGraphics->AttachControl(new KnobValueReadoutControl(layout.face, textRect, paramIdx, kind));
    };
    AttachKnobReadout(layout.inputKnob, kParamInput, EKnobReadoutKind::Gain, 30.f);
    AttachKnobReadout(layout.outputKnob, kParamOutput, EKnobReadoutKind::Gain, 30.f);
    AttachKnobReadout(layout.attackKnob, kParamAttack, EKnobReadoutKind::Attack, 12.f);
    AttachKnobReadout(layout.releaseKnob, kParamRelease, EKnobReadoutKind::Release, 12.f);

    // Modern extension knobs share the hardware dome form so the strip reads
    // as the same piece of chassis rather than a web footer.
    pGraphics->AttachControl(new DomeKnobControl(layout.mixKnob, kParamMix, false, true));
    pGraphics->AttachControl(new DomeKnobControl(layout.headroomKnob, kParamHeadroom, false, true));
    pGraphics->AttachControl(new DomeKnobControl(layout.tiltKnob, kParamSidechainTilt, false, true));

    // --- RATIO 버튼: 검정 바탕 + 흰 글씨, 눌림은 앰버 ---
    pGraphics->AttachControl(new RatioButtonControl(layout.ratioSwitch, layout.ratioButtons, layout.ratioLabels,
      kParamRatio,
      [this](bool enabled) {
        // 이 컨트롤은 kParamRatio에 연결돼 있으므로, kParamAllButtonsIn 변경은
        // 일반 노브 드래그와 동일한 경로(SendParameterValueFromUI)로 직접
        // 보내야 호스트 오토메이션·프리셋 저장·상태 복원에 실린다.
        BeginInformHostOfParamChangeFromUI(kParamAllButtonsIn);
        SendParameterValueFromUI(kParamAllButtonsIn, enabled ? 1.0 : 0.0);
        EndInformHostOfParamChangeFromUI(kParamAllButtonsIn);
      }), kCtrlTagRatioSwitch);

    pGraphics->AttachControl(new GRMeterControl(layout.meter, kParamMeterMode), kCtrlTagGRMeter);

    // --- 모던 확장: 스위치들 ---
    const IVColorSpec switchColors {
      color::kFaceMid, IColor(255, 24, 24, 27), color::kLampAmber, IColor(255, 70, 72, 78),
      IColor(255, 255, 255, 255), IColor(130, 0, 0, 0), color::kLampAmber, color::kInkDim, color::kInkFaint
    };
    const IVStyle switchStyle = IVStyle()
      .WithColors(switchColors)
      .WithShowLabel(false)
      .WithLabelText(IText(type::kSection, color::kInk))
      .WithValueText(IText(type::kSection, color::kInk))
      .WithFrameThickness(1.f)
      .WithRoundness(0.12f);

    pGraphics->AttachControl(new IVTabSwitchControl(layout.osSwitch, kParamOversampling,
      {"1x", "2x", "4x"}, "", switchStyle, EVShape::Rectangle, EDirection::Horizontal));

    pGraphics->AttachControl(new IVTabSwitchControl(layout.revisionSwitch, kParamRevision,
      {"REV E", "REV A"}, "", switchStyle, EVShape::Rectangle, EDirection::Horizontal));

    pGraphics->AttachControl(new IVTabSwitchControl(layout.colorSwitch, kParamColorBox,
      {"OFF", "ON"}, "", switchStyle, EVShape::Rectangle, EDirection::Horizontal));

    // METER mode is a hardware slot switch, not a tab switch: a milled vertical
    // slot with the four legends printed beside it.
    pGraphics->AttachControl(new SlotSwitchControl(layout.meterSwitch, layout.meterModeSlot,
      layout.meterModeLabels, kParamMeterMode, {"GR", "+8", "+4", "OFF"}, true));

    std::vector<std::string> presetNames;
    for (int i = 0; i < NPresets(); i++)
      presetNames.emplace_back(GetPresetName(i));

    pGraphics->AttachControl(new PresetMenuControl(layout.presetBtn, std::move(presetNames),
      [this](int idx)
      {
        RestorePreset(idx);
        if (auto* pUI = GetUI())
        {
          if (auto* pControl = pUI->GetControlWithTag(kCtrlTagPresetMenu))
            static_cast<PresetMenuControl*>(pControl)->SetCurrentPreset(idx);
        }
      }), kCtrlTagPresetMenu);
  };
#endif
}

void Ee1176::OnUIOpen()
{
  Plugin::OnUIOpen();

#ifdef OS_MAC
  // TEMPORARY visual-verification aid — NOT for commit. Floats the editor above
  // other windows when /tmp/EE1176_FLOAT_UI exists, so the faceplate can be
  // screen-captured while the IDE holds the screen.
  if (std::fopen("/tmp/EE1176_FLOAT_UI", "rb") != nullptr)
    FloatEditorWindow(GetUI() ? GetUI()->GetWindow() : nullptr);
#endif

  if (auto* pUI = GetUI())
  {
    if (auto* pControl = pUI->GetControlWithTag(kCtrlTagRatioSwitch))
      static_cast<eon::ds::RatioButtonControl*>(pControl)->SetAllButtonsIn(GetParam(kParamAllButtonsIn)->Bool());

    if (auto* pControl = pUI->GetControlWithTag(kCtrlTagPresetMenu))
      static_cast<eon::ds::PresetMenuControl*>(pControl)->SetCurrentPreset(GetCurrentPresetIdx());
  }
}

#if IPLUG_DSP
void Ee1176::OnReset()
{
  // 호스트가 재생을 멈춘 상태에서만 호출된다는 iPlug2 규약을 전제로,
  // ProcessBlock()과 겹치지 않는 시점에 sample rate/블록 크기를 반영한다.
  mCompressor.prepare(GetSampleRate(), GetBlockSize());

#if EE1176_ENABLE_CIRCUIT_ENGINE
  mCircuitEngine.prepare(GetSampleRate(), GetBlockSize(), 2);
  mCircuitIO[0].assign(GetBlockSize(), 0.0f);
  mCircuitIO[1].assign(GetBlockSize(), 0.0f);
#endif

  // 새츄레이션 등급이 지연을 만든다(2x = half-band FIR 왕복 35 샘플). 실제 값은
  // 코어가 계산해 주므로 그대로 호스트에 보고한다 — PDC가 이 값에 맞춰진다.
  SetLatency(mCompressor.getLatencySamples());
}

void Ee1176::OnParamChange(int paramIdx)
{
#if EE1176_ENABLE_CIRCUIT_ENGINE
  // Circuit-engine path (Phase D flag): same host params mapped onto
  // FetCircuitEngine::Parameters. Headroom/SidechainTilt/Revision have no
  // circuit counterpart on this path (RevA -> linearisation 0 approx).
  switch (paramIdx)
  {
    case kParamInput:
      mCircuitParams.inputDb = static_cast<float>(GetParam(kParamInput)->Value());
      break;
    case kParamOutput:
      mCircuitParams.outputDb = static_cast<float>(GetParam(kParamOutput)->Value());
      break;
    case kParamAttack:
      mCircuitParams.attackUs = static_cast<float>(eon::ds::time::NormToAttackSec(GetParam(kParamAttack)->Value()) * 1.0e6);
      break;
    case kParamRelease:
      mCircuitParams.releaseMs = static_cast<float>(eon::ds::time::NormToReleaseSec(GetParam(kParamRelease)->Value()) * 1.0e3);
      break;
    case kParamRatio:
      mCircuitParams.ratio = static_cast<eon1176::FetCircuitEngine::Ratio>(GetParam(kParamRatio)->Int());
      break;
    case kParamMix:
      mCircuitParams.mix = static_cast<float>(GetParam(kParamMix)->Value() / 100.0);
      break;
    case kParamAllButtonsIn:
      mCircuitParams.allButtons = GetParam(kParamAllButtonsIn)->Bool();
      break;
    case kParamOversampling:
      mCircuitEngine.setOversamplingLog2(GetParam(kParamOversampling)->Int());
      SetLatency(mCircuitEngine.getLatencySamples());
      break;
    case kParamRevision:
      mCircuitParams.linearisation = (GetParam(kParamRevision)->Int() == 0) ? 0.5f : 0.0f;
      break;
    case kParamColorBox:
      mCircuitParams.limiting = ! GetParam(kParamColorBox)->Bool();
      break;
    default:
      break;
  }
  mCircuitEngine.setParameters(mCircuitParams);
  return;
#endif
  // 모두 메시지 스레드에서만 호출됨: atomic store로 오디오 스레드에 값 전달
  switch (paramIdx)
  {
    case kParamInput:
      mCompressor.setInputDb(static_cast<float>(GetParam(kParamInput)->Value()));
      break;
    case kParamOutput:
      mCompressor.setOutputDb(static_cast<float>(GetParam(kParamOutput)->Value()));
      break;
    case kParamAttack:
      mCompressor.setAttackSec(static_cast<float>(eon::ds::time::NormToAttackSec(GetParam(kParamAttack)->Value())));
      break;
    case kParamRelease:
      mCompressor.setReleaseSec(static_cast<float>(eon::ds::time::NormToReleaseSec(GetParam(kParamRelease)->Value())));
      mCompressor.setReleaseNorm(static_cast<float>(GetParam(kParamRelease)->Value()));
      break;
    case kParamRatio:
      mCompressor.setRatio(static_cast<CompRatio>(GetParam(kParamRatio)->Int()));
      break;
    case kParamMix:
      mCompressor.setMix(static_cast<float>(GetParam(kParamMix)->Value() / 100.0));
      break;
    case kParamAllButtonsIn:
      mCompressor.setAllButtonsIn(GetParam(kParamAllButtonsIn)->Bool());
      break;
    case kParamOversampling:
    {
      const int q = GetParam(kParamOversampling)->Int();
      mCompressor.setSatQuality(q == 0 ? SatQuality::BaseRate
                              : q == 1 ? SatQuality::Oversampled2x
                                       : SatQuality::Oversampled4x);
      // 등급이 바뀌면 지연이 바뀐다 — 즉시 다시 보고해야 호스트 정렬이 유지된다.
      SetLatency(mCompressor.getLatencySamples());
      break;
    }
    case kParamRevision:
      mCompressor.setRevision(GetParam(kParamRevision)->Int() == 0
                                ? RevisionProfile::RevE
                                : RevisionProfile::RevA);
      break;
    case kParamHeadroom:
      mCompressor.setHeadroomDb(static_cast<float>(-12.0 + GetParam(kParamHeadroom)->Value() * 24.0));
      break;
    case kParamSidechainTilt:
      mCompressor.setSidechainTilt(static_cast<float>(GetParam(kParamSidechainTilt)->Value()));
      break;
    case kParamColorBox:
      mCompressor.setColorBox(GetParam(kParamColorBox)->Bool());
      break;
    default:
      break;
  }
}

void Ee1176::OnParamChangeUI(int paramIdx, EParamSource /*source*/)
{
  // 호스트가 프리셋/세션 상태를 복원하면 파라미터별로 이 함수가 불린다.
  // 프리셋 라벨도 현재 인덱스에 맞춰 갱신한다(SetCurrentPreset은 값이 같으면 무시).
  if (auto* pUI = GetUI())
  {
    if (auto* pControl = pUI->GetControlWithTag(kCtrlTagPresetMenu))
      static_cast<eon::ds::PresetMenuControl*>(pControl)->SetCurrentPreset(GetCurrentPresetIdx());
  }

  if (paramIdx != kParamAllButtonsIn)
    return;

  // UI 컨트롤 변경은 실시간 오디오 스레드에서 실행되면 안 된다.
  if (auto* pUI = GetUI())
  {
    if (auto* pControl = pUI->GetControlWithTag(kCtrlTagRatioSwitch))
      static_cast<eon::ds::RatioButtonControl*>(pControl)->SetAllButtonsIn(GetParam(kParamAllButtonsIn)->Bool());
  }
}

void Ee1176::OnIdle()
{
#ifdef OS_MAC
  // Debug aid, off by default: touching /tmp/EE1176_FLOAT_UI (or setting
  // EE1176_FLOAT_UI=1) floats the editor above every other window so the
  // faceplate can be inspected while other apps hold the screen. Attempted
  // from OnIdle because the platform view is not attached to its window yet
  // when OnUIOpen fires.
  if (!mFloatedUI)
  {
    bool wantFloat = std::getenv("EE1176_FLOAT_UI") != nullptr;
    if (!wantFloat)
    {
      std::FILE* f = std::fopen("/tmp/EE1176_FLOAT_UI", "rb");
      if (f) { wantFloat = true; std::fclose(f); }
    }
    if (wantFloat)
    {
      if (auto* pUI = GetUI())
      {
        if (pUI->GetWindow())
        {
          FloatEditorWindow(pUI->GetWindow());
          mFloatedUI = true;
        }
      }
    }
  }
#endif

  mMeterSender.TransmitData(*this);
}

void Ee1176::ProcessBlock(sample** inputs, sample** outputs, int nFrames)
{
  const int numInputs = NInChansConnected();
  const int numOutputs = NOutChansConnected();

  // 출력 채널 수 기준으로 입력 복사 (입력이 모자란 채널은 무음 처리)
  for (int c = 0; c < numOutputs; c++)
  {
    for (int s = 0; s < nFrames; s++)
    {
      outputs[c][s] = (c < numInputs) ? inputs[c][s] : 0.0;
    }
  }

  // DSP 코어에 위임: 오디오 스레드 내 할당/락 없이 FET 게인 리덕션 적용
#if EE1176_ENABLE_CIRCUIT_ENGINE
  // FCE는 float 코어 — preparedBlock까지 확보된 스크래치로 double<->float 변환.
  // nFrames > GetBlockSize()인 호스트는 없다고 가정한다(iPlug2 계약상 블록 상한).
  const int useN = std::min(nFrames, (int) mCircuitIO[0].size());
  const int nCh = numOutputs > 1 ? 2 : 1;
  for (int c = 0; c < nCh; ++c)
    for (int s = 0; s < useN; ++s)
      mCircuitIO[c][s] = static_cast<float>(outputs[c][s]);
  float* chans[2] = { mCircuitIO[0].data(), mCircuitIO[1].data() };
  mCircuitEngine.process(chans, nCh, useN);
  for (int c = 0; c < numOutputs; ++c)
  {
    const float* src = mCircuitIO[std::min(c, nCh - 1)].data();
    for (int s = 0; s < useN; ++s)
      outputs[c][s] = static_cast<sample>(src[s]);
    for (int s = useN; s < nFrames; ++s)
      outputs[c][s] = 0.0;
  }
#else
  mCompressor.process(outputs, static_cast<size_t>(numOutputs), static_cast<size_t>(nFrames));
#endif

  // GR and post-effect RMS feed the hardware-style GR/+8/+4 meter modes.
  // The scan is bounded by the host block and performs no allocation or locking.
  double sumSquares = 0.0;
  const int sampleCount = std::max(1, numOutputs * nFrames);
  for (int c = 0; c < numOutputs; ++c)
    for (int s = 0; s < nFrames; ++s)
    {
      const double value = static_cast<double>(outputs[c][s]);
      sumSquares += value * value;
    }
  const float outputRmsDb = static_cast<float>(10.0 * std::log10(std::max(sumSquares / sampleCount, 1.0e-12)));
  ISenderData<2> meterData(kCtrlTagGRMeter, {
#if EE1176_ENABLE_CIRCUIT_ENGINE
    mCircuitEngine.getGainReductionDb(),
#else
    mCompressor.getGainReductionDb(),
#endif
    outputRmsDb});
  mMeterSender.PushData(meterData);
}
#endif
