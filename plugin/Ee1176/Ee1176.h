#pragma once

#include "IPlug_include_in_plug_hdr.h"
#include "FET1176Processor.hpp"

const int kNumPresets = 1;

enum EParams
{
  kParamInput = 0,
  kParamOutput,
  kAttack,   // 0(=800us, 가장 느림/포지션1) .. 1(=20us, 가장 빠름/포지션7). 실물 노브처럼 시계방향=빠름
  kRelease,  // 0(=1.1s, 가장 느림) .. 1(=50ms, 가장 빠름)
  kRatio,    // 4:1 / 8:1 / 12:1 / 20:1
  kNumParams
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

private:
  FET1176Processor mCompressor;
#endif
};
