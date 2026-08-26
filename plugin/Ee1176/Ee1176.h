#pragma once

#include "IPlug_include_in_plug_hdr.h"
#include "ISender.h"
#include "FET1176Processor.hpp"

const int kNumPresets = 1;

enum EParams
{
  kParamInput = 0,
  kParamOutput,
  kParamAttack,   // 0(=800us, 가장 느림) .. 1(=20us, 가장 빠름). 시계방향=빠름과 자연스럽게 일치
  kParamRelease,  // 0(=1.1s, 가장 느림) .. 1(=50ms, 가장 빠름)
  kParamRatio,    // 4:1 / 8:1 / 12:1 / 20:1
  kParamMix,      // 0% = dry(바이패스) .. 100% = 완전 wet. 병렬 컴프레션용
  kNumParams
};

enum EControlTags
{
  kCtrlTagGRMeter = 0,
  kNumCtrlTags
};

using namespace iplug;
using namespace igraphics;

class Ee1176 final : public Plugin
{
public:
  Ee1176(const InstanceInfo& info);

#if IPLUG_DSP // http://bit.ly/2S64BDd
  void ProcessBlock(sample** inputs, sample** outputs, int nFrames) override;
  void OnReset() override;
  void OnParamChange(int paramIdx) override;
  void OnIdle() override;

private:
  FET1176Processor mCompressor;
  ISender<1> mGRSender;
#endif
};
