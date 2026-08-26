#include "Ee1176.h"
#include "IPlug_include_in_plug_src.h"
#include "IControls.h"
#include <cmath>
#include <string>
#include <vector>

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

// RATIO 버튼 열: 일반 클릭은 기존 IVTabSwitchControl 동작(4:1/8:1/12:1/20:1 중 선택)
// 그대로 두고, Shift+클릭만 가로채서 All-Buttons-In("British mode")을 토글한다.
// 실물 1176에서 네 버튼을 동시에 누르는 동작을 흉내낸 것 — 활성화되면 버튼 4개를
// 전부 눌림 상태로 오버레이해서 시각적으로도 명확히 표시한다.
class AllButtonsTabSwitchControl : public IVTabSwitchControl
{
public:
  AllButtonsTabSwitchControl(const IRECT& bounds, int paramIdx, const std::vector<const char*>& options,
                             const IVStyle& style, std::function<void(bool)> onAllButtonsChanged)
  : IVTabSwitchControl(bounds, paramIdx, options, "", style, EVShape::Rectangle, EDirection::Vertical)
  , mOnAllButtonsChanged(std::move(onAllButtonsChanged))
  {}

  void OnMouseDown(float x, float y, const IMouseMod& mod) override
  {
    if (mod.S)
    {
      mAllButtonsIn = !mAllButtonsIn;
      if (mOnAllButtonsChanged)
        mOnAllButtonsChanged(mAllButtonsIn);
      SetDirty(false);
      return;
    }
    IVTabSwitchControl::OnMouseDown(x, y, mod);
  }

  // 프리셋 로드/호스트 오토메이션/세션 복원처럼 이 컨트롤을 거치지 않고
  // kParamAllButtonsIn이 바뀌었을 때, 시각 상태(오버레이)를 맞추기 위한
  // 외부 동기화용 setter. Shift+클릭 자체 로직과는 분리돼 있다.
  void SetAllButtonsIn(bool enabled)
  {
    if (mAllButtonsIn != enabled)
    {
      mAllButtonsIn = enabled;
      SetDirty(false);
    }
  }

  void Draw(IGraphics& g) override
  {
    IVTabSwitchControl::Draw(g);

    if (mAllButtonsIn)
    {
      for (int i = 0; i < mNumStates; i++)
      {
        const IRECT r = mButtons.Get()[i];
        DrawButton(g, r, true, false, ETabSegment::Mid, false);
        if (mTabLabels.Get(i))
          DrawButtonText(g, r, true, false, ETabSegment::Mid, false, mTabLabels.Get(i)->Get());
      }
    }
  }

private:
  bool mAllButtonsIn = false;
  std::function<void(bool)> mOnAllButtonsChanged;
};

// 실물 1176의 아날로그 GR(Gain Reduction) VU 미터를 흉내낸 커스텀 컨트롤.
// ISender<1>를 통해 오디오 스레드의 GR(dB)을 메시지 스레드로 전달받아 바늘을 그린다.
class GRMeterControl : public IControl
{
public:
  explicit GRMeterControl(const IRECT& bounds)
  : IControl(bounds)
  {
    mIgnoreMouse = true;
  }

  void OnMsgFromDelegate(int msgTag, int dataSize, const void* pData) override
  {
    if (msgTag == ISender<1>::kUpdateMessage && dataSize == static_cast<int>(sizeof(ISenderData<1, float>)))
    {
      const auto* pTyped = reinterpret_cast<const ISenderData<1, float>*>(pData);
      mGrDb = pTyped->vals[0];
      SetDirty(false);
    }
  }

  void Draw(IGraphics& g) override
  {
    const IRECT r = mRECT;

    // 크림색 미터 페이스
    g.FillRoundRect(IColor(255, 226, 218, 196), r, 6.f);
    g.DrawRoundRect(IColor(255, 20, 20, 20), r, 6.f, nullptr, 2.f);

    g.DrawText(IText(11.f, IColor(255, 40, 40, 40), "Roboto-Regular", EAlign::Center), "GR", r.GetFromTop(16.f));

    const float cx = r.MW();
    const float cy = r.B - r.H() * 0.12f;
    const float rOuter = r.W() * 0.42f;
    const float rInner = r.W() * 0.34f;
    const float rNeedle = r.W() * 0.40f;

    // 스케일: -45deg(0dB, 정지) ~ +45deg(20dB 리덕션, 풀스윙)
    constexpr float kMaxGrDb = 20.f;
    constexpr float kMinAngle = -45.f;
    constexpr float kMaxAngle = 45.f;

    constexpr int kNumTicks = 6;
    for (int i = 0; i < kNumTicks; i++)
    {
      const float t = static_cast<float>(i) / static_cast<float>(kNumTicks - 1);
      const float angleDeg = kMinAngle + t * (kMaxAngle - kMinAngle);
      const float rad = angleDeg * (static_cast<float>(M_PI) / 180.f);
      const float x1 = cx + rInner * std::sin(rad);
      const float y1 = cy - rInner * std::cos(rad);
      const float x2 = cx + rOuter * std::sin(rad);
      const float y2 = cy - rOuter * std::cos(rad);
      g.DrawLine(IColor(255, 40, 40, 40), x1, y1, x2, y2, nullptr, 1.5f);
    }

    const float frac = Clip(mGrDb / kMaxGrDb, 0.f, 1.f);
    const float needleAngleDeg = kMinAngle + frac * (kMaxAngle - kMinAngle);
    const float needleRad = needleAngleDeg * (static_cast<float>(M_PI) / 180.f);
    const float needleX = cx + rNeedle * std::sin(needleRad);
    const float needleY = cy - rNeedle * std::cos(needleRad);
    g.DrawLine(IColor(255, 30, 30, 30), cx, cy, needleX, needleY, nullptr, 2.f);
    g.FillCircle(IColor(255, 30, 30, 30), cx, cy, 3.f);

    char buf[16];
    snprintf(buf, sizeof(buf), "-%.1f dB", static_cast<double>(mGrDb));
    g.DrawText(IText(11.f, IColor(255, 60, 60, 60), "Roboto-Regular", EAlign::Center), buf, r.GetFromBottom(16.f));
  }

private:
  float mGrDb = 0.f;
};

// 프리셋 브라우저 버튼. 실물 1176에는 당연히 없는 모던 편의 기능이라 브랜드
// 명판 옆 구석에 작게 둔다. iPlug2의 프리셋(IPluginBase::NPresets 등)은
// IParam이 아니라 별도 메커니즘이라 여느 IVControl처럼 paramIdx에 바로
// 연결할 수 없으므로, 이름 목록 + 선택 콜백을 직접 받는 커스텀 컨트롤로 만든다.
class PresetMenuControl : public IControl
{
public:
  PresetMenuControl(const IRECT& bounds, std::vector<std::string> presetNames, std::function<void(int)> onSelect)
  : IControl(bounds)
  , mPresetNames(std::move(presetNames))
  , mOnSelect(std::move(onSelect))
  {}

  void Draw(IGraphics& g) override
  {
    g.FillRoundRect(IColor(255, 35, 35, 38), mRECT, 3.f);
    g.DrawRoundRect(IColor(255, 90, 90, 93), mRECT, 3.f, nullptr, 1.f);
    g.DrawText(IText(11.f, IColor(255, 205, 205, 208), "Roboto-Regular", EAlign::Center),
               "PRESETS \xE2\x96\xBE", mRECT);
  }

  void OnMouseDown(float x, float y, const IMouseMod& mod) override
  {
    IPopupMenu menu("Presets");
    for (const auto& name : mPresetNames)
      menu.AddItem(name.c_str());

    if (auto* pUI = GetUI())
      pUI->CreatePopupMenu(*this, menu, mRECT);
  }

  void OnPopupMenuSelection(IPopupMenu* pSelectedMenu, int /*valIdx*/) override
  {
    if (!pSelectedMenu)
      return;

    const int idx = pSelectedMenu->GetChosenItemIdx();
    if (idx >= 0 && mOnSelect)
      mOnSelect(idx);
  }

private:
  std::vector<std::string> mPresetNames;
  std::function<void(int)> mOnSelect;
};
} // namespace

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

  // 팩토리 프리셋 — 1176의 전형적인 용도별 출발점. Attack/Release는 0(느림)~
  // 1(빠름) 노멀라이즈 값(Ee1176.h 참고), Ratio는 인덱스(0=4:1..3=20:1).
  MakePresetFromNamedParams("Init", 7,
    kParamInput, 0.0, kParamOutput, 0.0, kParamAttack, 0.5, kParamRelease, 0.5,
    kParamRatio, 0, kParamMix, 100.0, kParamAllButtonsIn, 0);
  MakePresetFromNamedParams("Vocal Smooth", 7,
    kParamInput, 8.0, kParamOutput, -4.0, kParamAttack, 0.35, kParamRelease, 0.45,
    kParamRatio, 0, kParamMix, 100.0, kParamAllButtonsIn, 0);
  MakePresetFromNamedParams("Vocal British Mode", 7,
    kParamInput, 14.0, kParamOutput, -8.0, kParamAttack, 0.6, kParamRelease, 0.5,
    kParamRatio, 0, kParamMix, 100.0, kParamAllButtonsIn, 1);
  MakePresetFromNamedParams("Drum Bus Punch", 7,
    // 느린 어택으로 트랜지언트를 통과시킨 뒤 압축 → 펀치감 유지
    kParamInput, 10.0, kParamOutput, -5.0, kParamAttack, 0.1, kParamRelease, 0.85,
    kParamRatio, 0, kParamMix, 100.0, kParamAllButtonsIn, 0);
  MakePresetFromNamedParams("Bass Tighten", 7,
    kParamInput, 12.0, kParamOutput, -6.0, kParamAttack, 0.05, kParamRelease, 0.6,
    kParamRatio, 1, kParamMix, 100.0, kParamAllButtonsIn, 0);
  MakePresetFromNamedParams("Master Bus Glue", 7,
    // 얕은 드라이브 + 느린 어택/릴리즈 = 눈에 띄지 않는 접착 컴프레션
    kParamInput, 4.0, kParamOutput, -2.0, kParamAttack, 0.2, kParamRelease, 0.3,
    kParamRatio, 0, kParamMix, 100.0, kParamAllButtonsIn, 0);
  MakePresetFromNamedParams("Parallel NY Drums", 7,
    // 세게 눌러놓고 Mix로 원본과 섞는 병렬 컴프레션 (Phase 4 기능 활용)
    kParamInput, 20.0, kParamOutput, -12.0, kParamAttack, 0.9, kParamRelease, 0.9,
    kParamRatio, 3, kParamMix, 45.0, kParamAllButtonsIn, 0);
  MakePresetFromNamedParams("Fast Limiter", 7,
    kParamInput, 25.0, kParamOutput, -14.0, kParamAttack, 1.0, kParamRelease, 0.95,
    kParamRatio, 3, kParamMix, 100.0, kParamAllButtonsIn, 0);

#if IPLUG_EDITOR // http://bit.ly/2S64BDd
  mMakeGraphicsFunc = [&]() {
    return MakeGraphics(*this, PLUG_WIDTH, PLUG_HEIGHT, PLUG_FPS, GetScaleForScreen(PLUG_WIDTH, PLUG_HEIGHT));
  };

  mLayoutFunc = [&](IGraphics* pGraphics) {
    pGraphics->AttachCornerResizer(EUIResizerMode::Scale, false);
    pGraphics->LoadFont("Roboto-Regular", ROBOTO_FN);

    const IRECT bounds = pGraphics->GetBounds();

    // 브러시드 메탈 느낌의 어두운 세로 그라디언트 패널
    pGraphics->AttachPanelBackground(IPattern::CreateLinearGradient(bounds, EDirection::Vertical,
      {
        {IColor(255, 40, 40, 43), 0.f},
        {IColor(255, 20, 20, 22), 0.18f},
        {IColor(255, 26, 26, 29), 0.55f},
        {IColor(255, 15, 15, 17), 1.f}
      }));

    constexpr float earW = 44.f;
    const IRECT leftEar = bounds.GetFromLeft(earW);
    const IRECT rightEar = bounds.GetFromRight(earW);
    const IRECT mainPanel = bounds.GetReducedFromLeft(earW).GetReducedFromRight(earW).GetPadded(-6.f);

    auto Column = [&](float f0, float f1) {
      return IRECT(mainPanel.L + mainPanel.W() * f0, mainPanel.T, mainPanel.L + mainPanel.W() * f1, mainPanel.B);
    };

    const IRECT inputCol = Column(0.00f, 0.17f);
    const IRECT outputCol = Column(0.17f, 0.34f);
    const IRECT arCol = Column(0.34f, 0.49f);
    const IRECT ratioCol = Column(0.49f, 0.62f);
    const IRECT meterCol = Column(0.64f, 0.88f);
    // MIX는 실물 1176에 없는 모던 확장(병렬 컴프레션)이므로, 오리지널 컨트롤
    // 영역과 섞이지 않게 미터 오른쪽 끝에 따로 둔다.
    const IRECT mixCol = Column(0.88f, 1.00f);

    constexpr float kBigKnob = 100.f;
    constexpr float kSmallKnob = 56.f;

    const IRECT inputKnobR = inputCol.GetCentredInside(kBigKnob).GetVShifted(-6.f);
    const IRECT outputKnobR = outputCol.GetCentredInside(kBigKnob).GetVShifted(-6.f);
    const IRECT attackKnobR = arCol.GetFromTop(arCol.H() * 0.5f).GetCentredInside(kSmallKnob);
    const IRECT releaseKnobR = arCol.GetFromBottom(arCol.H() * 0.5f).GetCentredInside(kSmallKnob);
    const IRECT ratioSwitchR = ratioCol.GetCentredInside(ratioCol.W() * 0.62f, ratioCol.H() * 0.7f);
    const IRECT mixKnobR = mixCol.GetCentredInside(kSmallKnob).GetVShifted(-6.f);
    const IRECT meterR = meterCol.GetCentredInside(meterCol.W() * 0.95f, meterCol.H() * 0.78f);
    const IRECT presetBtnR(mainPanel.L, mainPanel.T, mainPanel.L + 84.f, mainPanel.T + 16.f);

    // 정적 장식(랙 이어, 노브 눈금, 라벨, 브랜드 명판) — 한 번만 계산해 캡처하고
    // ILambdaControl로 매 프레임 그린다. 실물 하드웨어의 브러시드 메탈 패널 느낌.
    auto backgroundDraw = [=](ILambdaControl* /*pCaller*/, IGraphics& g, IRECT& r) {
      auto drawEar = [&](const IRECT& ear) {
        g.FillRect(IColor(255, 56, 56, 59), ear);
        g.DrawLine(IColor(255, 8, 8, 8), ear.R, ear.T, ear.R, ear.B);
        const float cx = ear.MW();
        g.FillCircle(IColor(255, 18, 18, 18), cx, ear.T + 24.f, 6.f);
        g.FillCircle(IColor(255, 18, 18, 18), cx, ear.B - 24.f, 6.f);
        g.FillCircle(IColor(255, 90, 90, 93), cx, ear.T + 24.f, 2.f);
        g.FillCircle(IColor(255, 90, 90, 93), cx, ear.B - 24.f, 2.f);
      };
      drawEar(leftEar);
      drawEar(rightEar);

      auto drawTicks = [&](const IRECT& knobR, int nTicks) {
        const float cx = knobR.MW();
        const float cy = knobR.MH();
        const float rOuter = knobR.W() * 0.64f;
        const float rInner = knobR.W() * 0.54f;
        for (int i = 0; i < nTicks; i++)
        {
          const float t = static_cast<float>(i) / static_cast<float>(nTicks - 1);
          const float angleDeg = -135.f + t * 270.f;
          const float rad = angleDeg * (static_cast<float>(M_PI) / 180.f);
          const float x1 = cx + rInner * std::sin(rad);
          const float y1 = cy - rInner * std::cos(rad);
          const float x2 = cx + rOuter * std::sin(rad);
          const float y2 = cy - rOuter * std::cos(rad);
          g.DrawLine(IColor(255, 150, 150, 155), x1, y1, x2, y2, nullptr, 1.5f);
        }
      };
      drawTicks(inputKnobR, 11);
      drawTicks(outputKnobR, 11);
      drawTicks(attackKnobR, 8);
      drawTicks(releaseKnobR, 8);
      drawTicks(mixKnobR, 8);

      const IText label(12.f, IColor(255, 195, 195, 198), "Roboto-Regular", EAlign::Center);
      g.DrawText(label, "INPUT", inputKnobR.GetVShifted(inputKnobR.H() * 0.5f + 16.f));
      g.DrawText(label, "OUTPUT", outputKnobR.GetVShifted(outputKnobR.H() * 0.5f + 16.f));
      g.DrawText(label.WithSize(10.f), "ATTACK", attackKnobR.GetVShifted(attackKnobR.H() * 0.5f + 11.f));
      g.DrawText(label.WithSize(10.f), "RELEASE", releaseKnobR.GetVShifted(releaseKnobR.H() * 0.5f + 11.f));
      g.DrawText(label.WithSize(10.f), "RATIO", ratioSwitchR.GetVShifted(-(ratioSwitchR.H() * 0.5f + 14.f)));
      g.DrawText(label.WithSize(10.f), "MIX", mixKnobR.GetVShifted(mixKnobR.H() * 0.5f + 11.f));

      const IText brand(22.f, IColor(255, 228, 228, 230), "Roboto-Regular", EAlign::Near);
      g.DrawText(brand, "EE-1176 mkii", r.GetFromBottom(30.f).GetReducedFromLeft(r.W() * 0.02f));
      const IText brandSub(10.f, IColor(255, 150, 150, 154), "Roboto-Regular", EAlign::Near);
      g.DrawText(brandSub, "LIMITING AMPLIFIER", r.GetFromBottom(14.f).GetReducedFromLeft(r.W() * 0.02f + 92.f));
      const IText mfr(12.f, IColor(255, 180, 180, 184), "Roboto-Regular", EAlign::Far);
      g.DrawText(mfr, "EON AUDIO", r.GetFromBottom(22.f).GetReducedFromRight(r.W() * 0.02f));

      WDL_String buildInfoStr;
      GetBuildInfoStr(buildInfoStr, __DATE__, __TIME__);
      g.DrawText(IText(9.f, IColor(255, 120, 120, 124), "Roboto-Regular", EAlign::Far), buildInfoStr.Get(),
                 r.GetFromTRHC(260.f, 14.f));
    };
    pGraphics->AttachControl(new ILambdaControl(bounds, backgroundDraw, 0, false, false, kNoParameter, true));

    // 다크 메탈 톤의 IVStyle — 노브/스위치 공통
    const IVColorSpec metalColors {
      IColor(255, 15, 15, 16),   // kBG
      IColor(255, 48, 48, 51),   // kFG (노브 바디)
      IColor(255, 232, 232, 235),// kPR (포인터/눌림)
      IColor(255, 8, 8, 9),      // kFR (프레임)
      IColor(255, 255, 255, 255),// kHL (하이라이트)
      IColor(100, 0, 0, 0),      // kSH (그림자)
      IColor(255, 214, 160, 70), // kX1 (래시오 버튼 눌림 색 - 앰버)
      IColor(255, 90, 90, 93),   // kX2
      IColor(255, 60, 60, 63)    // kX3
    };
    const IVStyle knobStyle = IVStyle()
      .WithColors(metalColors)
      .WithShowLabel(false)
      .WithShowValue(false)
      .WithDrawShadows(true)
      .WithFrameThickness(1.5f);

    pGraphics->AttachControl(new IVKnobControl(inputKnobR, kParamInput, "", knobStyle));
    pGraphics->AttachControl(new IVKnobControl(outputKnobR, kParamOutput, "", knobStyle));
    pGraphics->AttachControl(new IVKnobControl(attackKnobR, kParamAttack, "", knobStyle));
    pGraphics->AttachControl(new IVKnobControl(releaseKnobR, kParamRelease, "", knobStyle));
    pGraphics->AttachControl(new IVKnobControl(mixKnobR, kParamMix, "", knobStyle));

    const IVStyle ratioStyle = IVStyle()
      .WithColors(IVColorSpec{
        IColor(255, 15, 15, 16),
        IColor(255, 40, 40, 43),
        IColor(255, 214, 160, 70), // 눌림 = 앰버
        IColor(255, 8, 8, 9),
        IColor(255, 255, 255, 255),
        IColor(100, 0, 0, 0),
        IColor(255, 214, 160, 70),
        IColor(255, 90, 90, 93),
        IColor(255, 60, 60, 63)
      })
      .WithShowLabel(false)
      .WithLabelText(IText(10.f, IColor(255, 200, 200, 200)))
      .WithValueText(IText(11.f, IColor(255, 225, 225, 228)))
      .WithFrameThickness(1.f)
      .WithRoundness(0.15f);

    pGraphics->AttachControl(new AllButtonsTabSwitchControl(ratioSwitchR, kParamRatio,
      {"4:1", "8:1", "12:1", "20:1"}, ratioStyle,
      [this](bool enabled) {
        // 이 컨트롤은 kParamRatio에 연결돼 있으므로, kParamAllButtonsIn 변경은
        // 일반 노브 드래그와 동일한 경로(SendParameterValueFromUI)로 직접
        // 보내야 호스트 오토메이션·프리셋 저장·상태 복원에 실린다.
        BeginInformHostOfParamChangeFromUI(kParamAllButtonsIn);
        SendParameterValueFromUI(kParamAllButtonsIn, enabled ? 1.0 : 0.0);
        EndInformHostOfParamChangeFromUI(kParamAllButtonsIn);
      }), kCtrlTagRatioSwitch);

    pGraphics->AttachControl(new GRMeterControl(meterR), kCtrlTagGRMeter);

    std::vector<std::string> presetNames;
    for (int i = 0; i < NPresets(); i++)
      presetNames.emplace_back(GetPresetName(i));

    pGraphics->AttachControl(new PresetMenuControl(presetBtnR, std::move(presetNames),
      [this](int idx) { RestorePreset(idx); }));
  };
#endif
}

void Ee1176::OnUIOpen()
{
  Plugin::OnUIOpen();

  if (auto* pUI = GetUI())
  {
    if (auto* pControl = pUI->GetControlWithTag(kCtrlTagRatioSwitch))
      static_cast<AllButtonsTabSwitchControl*>(pControl)->SetAllButtonsIn(GetParam(kParamAllButtonsIn)->Bool());
  }
}

#if IPLUG_DSP
void Ee1176::OnReset()
{
  // 호스트가 재생을 멈춘 상태에서만 호출된다는 iPlug2 규약을 전제로,
  // ProcessBlock()과 겹치지 않는 시점에 sample rate를 반영한다.
  mCompressor.prepare(GetSampleRate());

  // 레이턴시 0을 명시적으로 보고한다. 이 DSP에는 룩어헤드도 오버샘플링도
  // 없어 dry/wet이 샘플 단위로 정렬되어 있다(dsp-tests/fet1176_mix_test.cpp의
  // "Mix=50%가 선형 보간과 정확히 일치" 검사로 확인). 나중에 지연 요소를
  // 추가하면 반드시 이 값을 갱신해야 호스트의 PDC가 어긋나지 않는다.
  SetLatency(0);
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
    case kParamAttack:
      mCompressor.setAttackSec(static_cast<float>(NormToAttackSec(GetParam(kParamAttack)->Value())));
      break;
    case kParamRelease:
      mCompressor.setReleaseSec(static_cast<float>(NormToReleaseSec(GetParam(kParamRelease)->Value())));
      break;
    case kParamRatio:
      mCompressor.setRatio(static_cast<CompRatio>(GetParam(kParamRatio)->Int()));
      break;
    case kParamMix:
      mCompressor.setMix(static_cast<float>(GetParam(kParamMix)->Value() / 100.0));
      break;
    case kParamAllButtonsIn:
    {
      const bool enabled = GetParam(kParamAllButtonsIn)->Bool();
      mCompressor.setAllButtonsIn(enabled);
      // 이 파라미터가 Shift+클릭이 아닌 다른 경로(프리셋 로드, 호스트 오토메이션,
      // 세션 복원)로 바뀐 경우 RATIO 스위치의 시각 오버레이를 맞춰준다.
      // OnParamChange는 DSP측 콜백이라 에디터가 열려 있지 않을 수도 있으므로
      // GetUI() 널 체크가 필요하다.
      if (auto* pUI = GetUI())
      {
        if (auto* pControl = pUI->GetControlWithTag(kCtrlTagRatioSwitch))
          static_cast<AllButtonsTabSwitchControl*>(pControl)->SetAllButtonsIn(enabled);
      }
      break;
    }
    default:
      break;
  }
}

void Ee1176::OnIdle()
{
  mGRSender.TransmitData(*this);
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

  // GR 미터 값을 UI로 전달 (lock-free 큐, OnIdle()에서 메시지 스레드로 전송)
  ISenderData<1> grData(kCtrlTagGRMeter, {mCompressor.getGainReductionDb()});
  mGRSender.PushData(grData);
}
#endif
