#include "Ee1176.h"
#include "IPlug_include_in_plug_src.h"
#include "IControls.h"

namespace
{
// 노브 노멀라이즈(0..1) <-> 실제 시간(초) 매핑.
// norm=0이 가장 느림(포지션1), norm=1이 가장 빠름(포지션7) — 실물 1176처럼
// 시계방향(값 증가)이 "더 빠름"에 대응하므로 별도 반전 로직이 필요 없다.
constexpr double kAttackSlowSec = 800.0e-6;
constexpr double kAttackFastSec = 20.0e-6;
constexpr double kReleaseSlowSec = 1.1;
constexpr double kReleaseFastSec = 0.05;

double NormToAttackSec(double norm) { return kAttackSlowSec + (kAttackFastSec - kAttackSlowSec) * norm; }
double NormToReleaseSec(double norm) { return kReleaseSlowSec + (kReleaseFastSec - kReleaseSlowSec) * norm; }
} // namespace

Ee1176::Ee1176(const InstanceInfo& info)
: iplug::Plugin(info, MakeConfig(kNumParams, kNumPresets))
{
  GetParam(kParamInput)->InitGain("Input", 0.0, -20.0, 40.0, 0.1);
  GetParam(kParamOutput)->InitGain("Output", 0.0, -40.0, 20.0, 0.1);
  GetParam(kAttack)->InitDouble("Attack", 0.5, 0.0, 1.0, 0.001, "");
  GetParam(kRelease)->InitDouble("Release", 0.5, 0.0, 1.0, 0.001, "");
  GetParam(kRatio)->InitEnum("Ratio", 0, {"4:1", "8:1", "12:1", "20:1"});

#if IPLUG_EDITOR // http://bit.ly/2S64BDd
  mMakeGraphicsFunc = [&]() {
    return MakeGraphics(*this, PLUG_WIDTH, PLUG_HEIGHT, PLUG_FPS, GetScaleForScreen(PLUG_WIDTH, PLUG_HEIGHT));
  };

  mLayoutFunc = [&](IGraphics* pGraphics) {
    pGraphics->AttachCornerResizer(EUIResizerMode::Scale, false);
    pGraphics->AttachPanelBackground(COLOR_GRAY);
    pGraphics->LoadFont("Roboto-Regular", ROBOTO_FN);
    const IRECT bounds = pGraphics->GetBounds();
    const IRECT innerBounds = bounds.GetPadded(-10.f);
    const IRECT titleBounds = innerBounds.GetFromTop(40.f);
    const IRECT versionBounds = innerBounds.GetFromTRHC(300, 20);

    pGraphics->AttachControl(new ITextControl(titleBounds, "Ee1176", IText(36)));

    const IRECT knobRow = innerBounds.GetMidVPadded(90.f).GetVShifted(20.f);
    const int nKnobs = 5;
    for (int i = 0; i < nKnobs; i++)
    {
      const IRECT cell = knobRow.GetGridCell(0, i, 1, nKnobs);
      pGraphics->AttachControl(new IVKnobControl(cell.GetCentredInside(90.f), kParamInput + i));
    }

    WDL_String buildInfoStr;
    GetBuildInfoStr(buildInfoStr, __DATE__, __TIME__);
    pGraphics->AttachControl(new ITextControl(versionBounds, buildInfoStr.Get(), DEFAULT_TEXT.WithAlign(EAlign::Far)));
  };
#endif
}

#if IPLUG_DSP
void Ee1176::OnReset()
{
  // 호스트가 재생을 멈춘 상태에서만 호출된다는 iPlug2 규약을 전제로,
  // ProcessBlock()과 겹치지 않는 시점에 sample rate를 반영한다.
  mCompressor.prepare(GetSampleRate());
}

void Ee1176::OnParamChange(int paramIdx)
{
  // 모두 메시지 스레드에서만 호출됨: atomic store로 오디오 스레드에 값 전달
  switch (paramIdx)
  {
    case kParamInput:
      mCompressor.setInputDb(static_cast<float>(GetParam(kParamInput)->Value()));
      break;
    case kParamOutput:
      mCompressor.setOutputDb(static_cast<float>(GetParam(kParamOutput)->Value()));
      break;
    case kAttack:
      mCompressor.setAttackSec(static_cast<float>(NormToAttackSec(GetParam(kAttack)->Value())));
      break;
    case kRelease:
      mCompressor.setReleaseSec(static_cast<float>(NormToReleaseSec(GetParam(kRelease)->Value())));
      break;
    case kRatio:
      mCompressor.setRatio(static_cast<CompRatio>(GetParam(kRatio)->Int()));
      break;
    default:
      break;
  }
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
  mCompressor.process(outputs, static_cast<size_t>(numOutputs), static_cast<size_t>(nFrames));
}
#endif
