#include "EonGain.h"
#include "IPlug_include_in_plug_src.h"
#include "IControls.h"

EonGain::EonGain(const InstanceInfo& info)
: iplug::Plugin(info, MakeConfig(kNumParams, kNumPresets))
{
  // -96dB ~ +12dB, 기본값 0dB, 0.1dB 스텝
  GetParam(kGain)->InitGain("Gain", 0.0, -96.0, 12.0, 0.1);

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
    const IRECT versionBounds = innerBounds.GetFromTRHC(300, 20);
    pGraphics->AttachControl(new ITextControl(innerBounds.GetMidVPadded(50), "EonGain", IText(50)));
    pGraphics->AttachControl(new IVKnobControl(innerBounds.GetCentredInside(100).GetVShifted(-100), kGain));
    WDL_String buildInfoStr;
    GetBuildInfoStr(buildInfoStr, __DATE__, __TIME__);
    pGraphics->AttachControl(new ITextControl(versionBounds, buildInfoStr.Get(), DEFAULT_TEXT.WithAlign(EAlign::Far)));
  };
#endif
}

#if IPLUG_DSP
void EonGain::OnReset()
{
  // 호스트가 재생을 멈춘 상태에서만 호출된다는 iPlug2 규약을 전제로,
  // ProcessBlock()과 겹치지 않는 시점에 sample rate를 반영한다.
  mGainProcessor.prepare(GetSampleRate());
}

void EonGain::OnParamChange(int paramIdx)
{
  if (paramIdx == kGain)
  {
    // 메시지 스레드에서만 호출됨: atomic store로 오디오 스레드에 값 전달
    mGainProcessor.setGainDb(static_cast<float>(GetParam(kGain)->Value()));
  }
}

void EonGain::ProcessBlock(sample** inputs, sample** outputs, int nFrames)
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

  // DSP 코어에 위임: 오디오 스레드 내 할당/락 없이 스무딩된 게인 적용
  mGainProcessor.process(outputs, static_cast<size_t>(numOutputs), static_cast<size_t>(nFrames));
}
#endif
