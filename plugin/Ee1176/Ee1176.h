#pragma once

#include "IPlug_include_in_plug_hdr.h"
#include "ISender.h"
#include <string>
#include "FET1176Processor.hpp"
#if EE1176_ENABLE_CIRCUIT_ENGINE
#include "FetCircuitEngine.hpp"
#endif

const int kNumPresets = 8;

enum EParams
{
  kParamInput = 0,
  kParamOutput,
  kParamAttack,   // 0(=800us, 가장 느림) .. 1(=20us, 가장 빠름). 시계방향=빠름과 자연스럽게 일치
  kParamRelease,  // 0(=2.171s, 가장 느림) .. 1(=124ms, 가장 빠름) — DesignSystem.h 의 지수 제곱 법칙
  kParamRatio,    // 4:1 / 8:1 / 12:1 / 20:1
  kParamMix,      // 0% = dry(바이패스) .. 100% = 완전 wet. 병렬 컴프레션용
  // 실물에는 없는 파라미터(노브가 아니라 RATIO 열 Shift+클릭으로만 조작)지만,
  // 정식 IParam으로 만들어야 프리셋/세션 상태 저장과 호스트 오토메이션에
  // 실린다 — 이전에는 오디오 스레드 플래그로만 존재해서 DAW 프로젝트를
  // 닫았다 열면 British mode 활성화 여부가 사라지는 문제가 있었다.
  kParamAllButtonsIn,
  // 새츄레이션 anti-aliasing 등급(0=BaseRate, 1=2x 오버샘플링). 실물 1176에는
  // 없는 모던 확장이라 노브가 아니라 우측 모던 영역의 작은 스위치로 노출한다.
  // 등급이 지연을 바꾸므로 변경 시 SetLatency()로 호스트에 다시 보고한다.
  kParamOversampling,
  // UAD 1176 revision color profile. Rev E is the default/reference-safe
  // profile; Rev A exposes the provisional higher-color profile.
  kParamRevision,
  // Modern extensions kept separate from the UAD reference core.
  kParamHeadroom,
  kParamSidechainTilt,
  kParamColorBox,
  // 1176-style meter selector. Appended to preserve every existing parameter ID.
  // 0=GR, 1=+8, 2=+4, 3=Off.
  kParamMeterMode,
  kNumParams
};

enum EControlTags
{
  kCtrlTagGRMeter = 0,
  kCtrlTagRatioSwitch,
  kCtrlTagPresetMenu,
  kNumCtrlTags
};

using namespace iplug;
using namespace igraphics;

class Ee1176 final : public Plugin
{
public:
  Ee1176(const InstanceInfo& info);

  // kParamAllButtonsIn은 노브가 없어 다른 파라미터처럼 자동으로 UI에 반영되지
  // 않으므로, 에디터가 열릴 때(프리셋을 이미 로드한 상태로 열리는 경우 포함)
  // RATIO 스위치의 시각 오버레이를 현재 파라미터 값에 맞춰 동기화한다.
  void OnUIOpen() override;
  void OnParamChangeUI(int paramIdx, EParamSource source = kUnknown) override;

#if IPLUG_EDITOR
  // 창 배율은 세션 상태가 아니라 사용자 전역 설정 파일에 기억한다.
  static std::string UiScaleFile();
#endif

#if IPLUG_DSP // http://bit.ly/2S64BDd
  void ProcessBlock(sample** inputs, sample** outputs, int nFrames) override;
  void OnReset() override;
  void OnParamChange(int paramIdx) override;
  void OnIdle() override;

private:
  FET1176Processor mCompressor;
#if EE1176_ENABLE_CIRCUIT_ENGINE
  eon1176::FetCircuitEngine mCircuitEngine;
  eon1176::FetCircuitEngine::Parameters mCircuitParams;
  // FCE runs float; iPlug2 sample is double — pre-allocated conversion IO.
  std::vector<float> mCircuitIO[2];
#endif
  ISender<2> mMeterSender;
#endif
};
