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

// 실물 UREI 1176LN 패널에서 따온 팔레트. 검정 페이스 + 블루 스트라이프(Bluestripe)
// + 알루미늄 랙 이어 + 크림색 VU 미터 조합으로, 1176 계열의 인상을 그대로 재현한다.
namespace ui
{
const IColor kFaceTop(255, 30, 30, 32);
const IColor kFaceMid(255, 20, 20, 22);
const IColor kFaceBot(255, 11, 11, 13);
const IColor kStripeA(255, 34, 68, 156);
const IColor kStripeB(255, 17, 38, 100);
const IColor kStripeEdge(255, 9, 20, 58);
const IColor kSilver(255, 231, 233, 237);
const IColor kSilverDim(255, 156, 160, 167);
const IColor kTick(255, 198, 201, 206);
const IColor kEarA(255, 86, 87, 92);
const IColor kEarB(255, 40, 41, 45);
const IColor kScrew(255, 26, 26, 29);
const IColor kScrewHi(255, 120, 122, 128);
const IColor kMeterFace(255, 236, 229, 205);
const IColor kMeterInk(255, 34, 32, 30);
const IColor kMeterRed(255, 152, 42, 36);
const IColor kBezelA(255, 236, 238, 242);
const IColor kBezelB(255, 120, 123, 130);
const IColor kAmber(255, 226, 168, 74);
const IColor kDivider(255, 78, 80, 86);

// 노브 주위 눈금 + (선택) 숫자. 1176은 눈금이 패널에 인쇄돼 있고 노브 자체에는
// 표시선만 있다.
void DrawKnobScale(IGraphics& g, const IRECT& knobR, int nTicks, bool withNumbers,
                   float tickIn, float tickOut, float numberRadius)
{
  const float cx = knobR.MW();
  const float cy = knobR.MH();
  const float rIn = knobR.W() * tickIn;
  const float rOut = knobR.W() * tickOut;

  char buf[8];
  for (int i = 0; i < nTicks; i++)
  {
    const float t = static_cast<float>(i) / static_cast<float>(nTicks - 1);
    const float angleDeg = -135.f + t * 270.f;
    const float rad = angleDeg * (static_cast<float>(M_PI) / 180.f);
    const float s = std::sin(rad);
    const float c = std::cos(rad);

    const bool major = (nTicks <= 8) || (i % 2 == 0);
    g.DrawLine(major ? ui::kTick : ui::kSilverDim,
               cx + rIn * s, cy - rIn * c, cx + rOut * s, cy - rOut * c, nullptr, major ? 1.6f : 1.f);

    if (withNumbers && major)
    {
      const float rn = knobR.W() * numberRadius;
      snprintf(buf, sizeof(buf), "%d", static_cast<int>(std::round(t * 10.f)));
      g.DrawText(IText(9.f, ui::kSilverDim, "Roboto-Regular", EAlign::Center), buf,
                 IRECT(cx + rn * s - 8.f, cy - rn * c - 11.f, cx + rn * s + 8.f, cy - rn * c + 11.f));
    }
  }
}

// 랙 이어 + 나사. 실물 2U 랙 유닛의 알루미늄 플랜지와 십자/일자 나사를 흉내낸다.
void DrawRackEar(IGraphics& g, const IRECT& ear, bool rightSide)
{
  g.PathRect(ear);
  g.PathFill(IPattern::CreateLinearGradient(ear, EDirection::Horizontal,
    {{ui::kEarA, 0.f}, {ui::kEarB, 1.f}}));
  // 안쪽 모서리 그림자
  g.DrawLine(IColor(255, 0, 0, 0), rightSide ? ear.L : ear.R, ear.T, rightSide ? ear.L : ear.R, ear.B, nullptr, 2.f);

  const float cx = ear.MW();
  const float rr = std::min(ear.W(), ear.H()) * 0.13f;
  for (float cy : {ear.T + ear.H() * 0.20f, ear.B - ear.H() * 0.20f})
  {
    g.FillCircle(ui::kScrew, cx, cy, rr);
    g.DrawCircle(ui::kScrewHi, cx, cy, rr, nullptr, 1.f);
    g.DrawLine(ui::kScrewHi, cx - rr * 0.7f, cy, cx + rr * 0.7f, cy, nullptr, 1.f);
  }
}

// IGraphics에는 FillRect(IPattern) 오버로드가 없어 path로 채운다.
void FillGradient(IGraphics& g, const IPattern& pattern, const IRECT& r, float roundness = 0.f)
{
  if (roundness > 0.f)
    g.PathRoundRect(r, roundness);
  else
    g.PathRect(r);
  g.PathFill(pattern);
}
} // namespace ui

// 패널 전체 기하. 컨트롤 배치와 배경 드로잉이 같은 값을 공유하도록 한 곳에서 계산한다.
struct PanelLayout
{
  IRECT bounds, leftEar, rightEar, face, stripe, body;
  IRECT inputKnob, outputKnob, attackKnob, releaseKnob, ratioSwitch, meter, mixKnob, osSwitch, presetBtn;
  IRECT ratioDivider, extrasDivider;
  std::string buildInfo;   // 하단에 표시할 빌드 정보(플러그인 멤버 함수에서만 얻을 수 있어 여기로 전달)
};

PanelLayout MakePanelLayout(const IRECT& bounds)
{
  PanelLayout L{};
  L.bounds = bounds;
  const float earW = 40.f;
  L.leftEar = bounds.GetFromLeft(earW);
  L.rightEar = bounds.GetFromRight(earW);
  L.face = bounds.GetReducedFromLeft(earW).GetReducedFromRight(earW);
  L.stripe = L.face.GetFromTop(36.f);
  L.body = L.face.GetReducedFromTop(36.f);

  auto Col = [&](float a, float b) {
    return IRECT(L.body.L + L.body.W() * a, L.body.T, L.body.L + L.body.W() * b, L.body.B);
  };

  const IRECT inputCol = Col(0.010f, 0.135f);
  const IRECT outputCol = Col(0.135f, 0.260f);
  const IRECT attackCol = Col(0.275f, 0.360f);
  const IRECT releaseCol = Col(0.360f, 0.445f);
  const IRECT ratioCol = Col(0.462f, 0.545f);
  const IRECT meterCol = Col(0.562f, 0.800f);
  const IRECT extrasCol = Col(0.828f, 0.995f);

  const float bigSize = std::min(inputCol.W() * 0.94f, L.body.H() * 0.58f);
  const float smallSize = std::min(attackCol.W() * 0.94f, L.body.H() * 0.42f);

  // 라벨 자리를 남기기 위해 노브를 살짝 위로 올린다.
  L.inputKnob = inputCol.GetCentredInside(bigSize).GetVShifted(-L.body.H() * 0.05f);
  L.outputKnob = outputCol.GetCentredInside(bigSize).GetVShifted(-L.body.H() * 0.05f);
  L.attackKnob = attackCol.GetCentredInside(smallSize).GetVShifted(-L.body.H() * 0.05f);
  L.releaseKnob = releaseCol.GetCentredInside(smallSize).GetVShifted(-L.body.H() * 0.05f);
  L.ratioSwitch = ratioCol.GetCentredInside(ratioCol.W() * 0.80f, L.body.H() * 0.74f);
  L.meter = meterCol.GetCentredInside(meterCol.W() * 0.97f, L.body.H() * 0.72f);

  L.mixKnob = extrasCol.GetFromTop(L.body.H() * 0.60f).GetCentredInside(smallSize * 0.90f);
  L.osSwitch = extrasCol.GetFromBottom(L.body.H() * 0.30f).GetCentredInside(extrasCol.W() * 0.70f, L.body.H() * 0.20f);

  L.presetBtn = L.stripe.GetFromRight(104.f).GetPadded(-7.f);
  L.ratioDivider = IRECT(Col(0.552f, 0.552f).L, L.body.T + 8.f, Col(0.552f, 0.552f).L, L.body.B - 8.f);
  L.extrasDivider = IRECT(Col(0.812f, 0.812f).L, L.body.T + 8.f, Col(0.812f, 0.812f).L, L.body.B - 8.f);
  return L;
}

void DrawPanel(IGraphics& g, const PanelLayout& L)
{
  ui::DrawRackEar(g, L.leftEar, false);
  ui::DrawRackEar(g, L.rightEar, true);

  // 검정 페이스: 위에서 아래로 살짝 밝아지는 브러시드 메탈 느낌
  ui::FillGradient(g, IPattern::CreateLinearGradient(L.face, EDirection::Vertical,
    {{ui::kFaceTop, 0.f}, {ui::kFaceMid, 0.22f}, {ui::kFaceBot, 1.f}}), L.face);

  // 브러시드 세로 결 (은은하게)
  for (float x = L.face.L + 2.f; x < L.face.R; x += 3.f)
    g.DrawLine(IColor(9, 255, 255, 255), x, L.face.T, x, L.face.B, nullptr, 1.f);

  // 블루 스트라이프(Bluestripe 계열 오마주)
  ui::FillGradient(g, IPattern::CreateLinearGradient(L.stripe, EDirection::Vertical,
    {{ui::kStripeA, 0.f}, {ui::kStripeB, 1.f}}), L.stripe);
  g.DrawLine(ui::kStripeEdge, L.stripe.L, L.stripe.B, L.stripe.R, L.stripe.B, nullptr, 1.f);
  g.DrawLine(IColor(70, 255, 255, 255), L.stripe.L, L.stripe.T, L.stripe.R, L.stripe.T, nullptr, 1.f);

  // 브랜드 블록 (스트라이프 안)
  const IRECT brandR = L.stripe.GetReducedFromLeft(14.f).GetReducedFromRight(120.f);
  g.DrawText(IText(9.f, IColor(255, 190, 205, 240), "Roboto-Regular", EAlign::Near),
             "EON AUDIO", brandR.GetFromTop(brandR.H() * 0.42f));
  g.DrawText(IText(19.f, ui::kSilver, "Roboto-Regular", EAlign::Near),
             "EE-1176 mkii", brandR.GetReducedFromTop(brandR.H() * 0.34f));
  g.DrawText(IText(8.5f, IColor(255, 176, 192, 232), "Roboto-Regular", EAlign::Far),
             "LIMITING AMPLIFIER \xB7 FET", L.stripe.GetReducedFromRight(118.f).GetFromTop(L.stripe.H() * 0.62f));

  // 구분선
  g.DrawLine(ui::kDivider, L.ratioDivider.L, L.ratioDivider.T, L.ratioDivider.R, L.ratioDivider.B, nullptr, 1.f);
  g.DrawLine(ui::kDivider, L.extrasDivider.L, L.extrasDivider.T, L.extrasDivider.R, L.extrasDivider.B, nullptr, 1.f);

  // 노브 눈금 (실물처럼 패널에 인쇄)
  ui::DrawKnobScale(g, L.inputKnob, 11, true, 0.62f, 0.72f, 0.80f);
  ui::DrawKnobScale(g, L.outputKnob, 11, true, 0.62f, 0.72f, 0.80f);
  ui::DrawKnobScale(g, L.attackKnob, 7, false, 0.62f, 0.74f, 0.f);
  ui::DrawKnobScale(g, L.releaseKnob, 7, false, 0.62f, 0.74f, 0.f);
  ui::DrawKnobScale(g, L.mixKnob, 7, false, 0.62f, 0.74f, 0.f);

  // 라벨
  const IText label(11.f, ui::kSilver, "Roboto-Regular", EAlign::Center);
  const IText labelSmall(9.5f, ui::kSilverDim, "Roboto-Regular", EAlign::Center);
  g.DrawText(label, "INPUT", L.inputKnob.GetVShifted(L.inputKnob.H() * 0.5f + 15.f));
  g.DrawText(label, "OUTPUT", L.outputKnob.GetVShifted(L.outputKnob.H() * 0.5f + 15.f));
  g.DrawText(labelSmall, "ATTACK", L.attackKnob.GetVShifted(L.attackKnob.H() * 0.5f + 13.f));
  g.DrawText(labelSmall, "RELEASE", L.releaseKnob.GetVShifted(L.releaseKnob.H() * 0.5f + 13.f));
  g.DrawText(labelSmall, "RATIO", L.ratioSwitch.GetVShifted(-(L.ratioSwitch.H() * 0.5f + 13.f)));
  g.DrawText(labelSmall, "MIX", L.mixKnob.GetVShifted(L.mixKnob.H() * 0.5f + 12.f));
  g.DrawText(labelSmall, "SAT", L.osSwitch.GetVShifted(-(L.osSwitch.H() * 0.5f + 10.f)));

  // 하단 명판
  g.DrawText(IText(8.5f, IColor(255, 120, 124, 132), "Roboto-Regular", EAlign::Near),
             "MADE IN SEOUL", L.face.GetFromBLHC(L.face.W() * 0.35f, 14.f).GetReducedFromLeft(14.f));

  g.DrawText(IText(8.5f, IColor(255, 104, 108, 116), "Roboto-Regular", EAlign::Far), L.buildInfo.c_str(),
             L.face.GetFromBRHC(260.f, 14.f).GetReducedFromRight(14.f));
}

// 페이스 전체를 한 번만 그려 레이어로 캐시하는 배경 컨트롤.
// 매 프레임 눈금/텍스트를 다시 그리면 60fps에서 낭비이므로 캐시한다.
class FaceplateControl : public IControl
{
public:
  FaceplateControl(const IRECT& bounds, PanelLayout layout)
  : IControl(bounds), mLayout(layout)
  {
    mIgnoreMouse = true;
  }

  void Draw(IGraphics& g) override
  {
    // CheckLayer가 컨트롤 RECT 변화(창 스케일 변경)까지 감지해 캐시를 무효화한다.
    if (!g.CheckLayer(mLayer))
    {
      g.StartLayer(this, mRECT, true);
      DrawPanel(g, mLayout);
      mLayer = g.EndLayer();
    }

    // 레이어를 만든 프레임에도 반드시 부모로 blit해야 화면에 나타난다
    // (EndLayer는 레이어를 pop할 뿐 화면에 그리지 않는다).
    if (mLayer)
      g.DrawLayer(mLayer);
  }

private:
  PanelLayout mLayout;
  ILayerPtr mLayer;
};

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

// 실물 1176의 아날로그 GR(Gain Reduction) VU 미터. 크롬 베젤 + 크림색 페이스 +
// 검은 바늘. ISender<1>를 통해 오디오 스레드의 GR(dB)을 메시지 스레드로 전달받는다.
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

    // 크롬 베젤
    ui::FillGradient(g, IPattern::CreateLinearGradient(r, EDirection::Vertical,
      {{ui::kBezelA, 0.f}, {ui::kBezelB, 0.55f}, {ui::kBezelA, 1.f}}), r, 7.f);
    const IRECT inner = r.GetPadded(4.f);
    g.FillRoundRect(ui::kMeterInk, inner, 5.f);
    const IRECT face = inner.GetPadded(3.f);
    g.FillRoundRect(ui::kMeterFace, face, 4.f);

    const float cx = face.MW() + face.W() * 0.06f;
    const float cy = face.B - face.H() * 0.10f;
    const float rOuter = face.W() * 0.44f;
    const float rInner = face.W() * 0.37f;
    const float rNeedle = face.W() * 0.41f;
    const float rNumber = face.W() * 0.31f;

    // 1176 GR 스케일: 0dB(정지) ~ 20dB 리덕션. 실물처럼 오른쪽 끝 구간을 적색으로.
    constexpr float kMaxGrDb = 20.f;
    constexpr float kMinAngle = -48.f;
    constexpr float kMaxAngle = 48.f;
    constexpr int kNumTicks = 9;

    char buf[8];
    for (int i = 0; i < kNumTicks; i++)
    {
      const float t = static_cast<float>(i) / static_cast<float>(kNumTicks - 1);
      const float angleDeg = kMinAngle + t * (kMaxAngle - kMinAngle);
      const float rad = angleDeg * (static_cast<float>(M_PI) / 180.f);
      const float s = std::sin(rad);
      const float c = std::cos(rad);

      const bool major = (i % 2 == 0);
      const float len = major ? 1.0f : 0.94f;
      const IColor ink = (t > 0.72f) ? ui::kMeterRed : ui::kMeterInk;
      if (t > 0.72f)
      {
        // 적색 구간은 눈금을 굵게
        g.DrawLine(ui::kMeterRed, cx + rInner * s, cy - rInner * c,
                   cx + (rInner + (rOuter - rInner) * 1.15f) * s, cy - (rInner + (rOuter - rInner) * 1.15f) * c,
                   nullptr, 2.f);
      }
      else
      {
        g.DrawLine(ink, cx + rInner * s, cy - rInner * c, cx + rOuter * len * s, cy - rOuter * len * c,
                   nullptr, major ? 1.4f : 1.f);
      }

      if (major)
      {
        snprintf(buf, sizeof(buf), "%d", static_cast<int>(std::round(t * kMaxGrDb)));
        g.DrawText(IText(8.5f, ui::kMeterInk, "Roboto-Regular", EAlign::Center), buf,
                   IRECT(cx + rNumber * s - 9.f, cy - rNumber * c - 10.f, cx + rNumber * s + 9.f, cy - rNumber * c + 10.f));
      }
    }

    // 바늘
    const float frac = Clip(mGrDb / kMaxGrDb, 0.f, 1.f);
    const float needleRad = (kMinAngle + frac * (kMaxAngle - kMinAngle)) * (static_cast<float>(M_PI) / 180.f);
    g.DrawLine(ui::kMeterInk, cx, cy, cx + rNeedle * std::sin(needleRad), cy - rNeedle * std::cos(needleRad), nullptr, 1.8f);
    g.FillCircle(ui::kMeterInk, cx, cy, 3.f);

    g.DrawText(IText(10.f, ui::kMeterInk, "Roboto-Regular", EAlign::Center), "GR",
               IRECT(face.L + 6.f, face.T + 3.f, face.L + 34.f, face.T + 18.f));

    snprintf(buf, sizeof(buf), "%.1f", static_cast<double>(mGrDb));
    g.DrawText(IText(9.f, ui::kMeterInk, "Roboto-Regular", EAlign::Far), buf,
               IRECT(face.R - 40.f, face.B - 15.f, face.R - 6.f, face.B - 2.f));

    // 유리 반사
    g.FillRoundRect(IColor(26, 255, 255, 255), face.GetFromTop(face.H() * 0.35f), 4.f);
  }

private:
  float mGrDb = 0.f;
};

// 프리셋 브라우저 버튼. 실물 1176에는 없는 모던 편의 기능이라 블루 스트라이프
// 오른쪽 끝에 작게 둔다. iPlug2의 프리셋은 IParam이 아니라 별도 메커니즘이라
// 여느 IVControl처럼 paramIdx에 바로 연결할 수 없으므로 이름 목록 + 선택 콜백을
// 직접 받는 커스텀 컨트롤로 만든다.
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
    g.FillRoundRect(IColor(255, 12, 24, 58), mRECT, 3.f);
    g.DrawRoundRect(IColor(150, 255, 255, 255), mRECT, 3.f, nullptr, 1.f);
    g.DrawText(IText(10.5f, IColor(255, 224, 232, 248), "Roboto-Regular", EAlign::Center),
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
  // 새츄레이션 anti-aliasing 등급. 기본 2x — 음색을 바꾸지 않고 aliasing만
  // 줄이므로(ROADMAP Phase 7 측정 참고) 켜둔 상태가 기본이다.
  GetParam(kParamOversampling)->InitEnum("Oversampling", 1, {"1x", "2x"});

  // 팩토리 프리셋 — 1176의 전형적인 용도별 출발점. Attack/Release는 0(느림)~
  // 1(빠름) 노멀라이즈 값(Ee1176.h 참고), Ratio는 인덱스(0=4:1..3=20:1).
  MakePresetFromNamedParams("Init", 8,
    kParamInput, 0.0, kParamOutput, 0.0, kParamAttack, 0.5, kParamRelease, 0.5,
    kParamRatio, 0, kParamMix, 100.0, kParamAllButtonsIn, 0, kParamOversampling, 1);
  MakePresetFromNamedParams("Vocal Smooth", 8,
    kParamInput, 8.0, kParamOutput, -4.0, kParamAttack, 0.35, kParamRelease, 0.45,
    kParamRatio, 0, kParamMix, 100.0, kParamAllButtonsIn, 0, kParamOversampling, 1);
  MakePresetFromNamedParams("Vocal British Mode", 8,
    kParamInput, 14.0, kParamOutput, -8.0, kParamAttack, 0.6, kParamRelease, 0.5,
    kParamRatio, 0, kParamMix, 100.0, kParamAllButtonsIn, 1, kParamOversampling, 1);
  MakePresetFromNamedParams("Drum Bus Punch", 8,
    // 느린 어택으로 트랜지언트를 통과시킨 뒤 압축 → 펀치감 유지
    kParamInput, 10.0, kParamOutput, -5.0, kParamAttack, 0.1, kParamRelease, 0.85,
    kParamRatio, 0, kParamMix, 100.0, kParamAllButtonsIn, 0, kParamOversampling, 1);
  MakePresetFromNamedParams("Bass Tighten", 8,
    kParamInput, 12.0, kParamOutput, -6.0, kParamAttack, 0.05, kParamRelease, 0.6,
    kParamRatio, 1, kParamMix, 100.0, kParamAllButtonsIn, 0, kParamOversampling, 1);
  MakePresetFromNamedParams("Master Bus Glue", 8,
    // 얕은 드라이브 + 느린 어택/릴리즈 = 눈에 띄지 않는 접착 컴프레션
    kParamInput, 4.0, kParamOutput, -2.0, kParamAttack, 0.2, kParamRelease, 0.3,
    kParamRatio, 0, kParamMix, 100.0, kParamAllButtonsIn, 0, kParamOversampling, 1);
  MakePresetFromNamedParams("Parallel NY Drums", 8,
    // 세게 눌러놓고 Mix로 원본과 섞는 병렬 컴프레션 (Phase 4 기능 활용)
    kParamInput, 20.0, kParamOutput, -12.0, kParamAttack, 0.9, kParamRelease, 0.9,
    kParamRatio, 3, kParamMix, 45.0, kParamAllButtonsIn, 0, kParamOversampling, 1);
  MakePresetFromNamedParams("Fast Limiter", 8,
    kParamInput, 25.0, kParamOutput, -14.0, kParamAttack, 1.0, kParamRelease, 0.95,
    kParamRatio, 3, kParamMix, 100.0, kParamAllButtonsIn, 0, kParamOversampling, 1);

#if IPLUG_EDITOR // http://bit.ly/2S64BDd
  mMakeGraphicsFunc = [&]() {
    return MakeGraphics(*this, PLUG_WIDTH, PLUG_HEIGHT, PLUG_FPS, GetScaleForScreen(PLUG_WIDTH, PLUG_HEIGHT));
  };

  mLayoutFunc = [&](IGraphics* pGraphics) {
    pGraphics->AttachCornerResizer(EUIResizerMode::Scale, false);
    pGraphics->LoadFont("Roboto-Regular", ROBOTO_FN);

    const IRECT bounds = pGraphics->GetBounds();
    PanelLayout layout = MakePanelLayout(bounds);
    {
      WDL_String buildInfoStr;
      GetBuildInfoStr(buildInfoStr, __DATE__, __TIME__);
      layout.buildInfo = buildInfoStr.Get();
    }

    // 정적 배경(랙 이어, 블루 스트라이프, 노브 눈금, 명판)은 레이어로 캐시한다.
    pGraphics->AttachControl(new FaceplateControl(bounds, layout));

    // --- 노브 스타일: 검정 노브 + 실버 프레임 + 흰 표시선 (1176 계열) ---
    const IVColorSpec knobColors {
      ui::kFaceMid,               // kBG
      IColor(255, 30, 30, 33),    // kFG (노브 바디)
      IColor(255, 238, 240, 244), // kPR (표시선)
      IColor(255, 150, 153, 160), // kFR (프레임 = 실버)
      IColor(255, 255, 255, 255), // kHL
      IColor(130, 0, 0, 0),       // kSH
      // kX1은 노브의 값을 따라가는 트랙 아크 색이다. 실물 1176 노브에는
      // 아크가 없으므로 패널과 거의 같은 톤으로 죽인다(포인터만 남긴다).
      IColor(255, 58, 60, 66), ui::kSilverDim, ui::kDivider
    };
    const IVStyle knobStyle = IVStyle()
      .WithColors(knobColors)
      .WithShowLabel(false)
      .WithShowValue(false)
      .WithDrawShadows(true)
      .WithFrameThickness(2.f);

    pGraphics->AttachControl(new IVKnobControl(layout.inputKnob, kParamInput, "", knobStyle));
    pGraphics->AttachControl(new IVKnobControl(layout.outputKnob, kParamOutput, "", knobStyle));
    pGraphics->AttachControl(new IVKnobControl(layout.attackKnob, kParamAttack, "", knobStyle));
    pGraphics->AttachControl(new IVKnobControl(layout.releaseKnob, kParamRelease, "", knobStyle));
    pGraphics->AttachControl(new IVKnobControl(layout.mixKnob, kParamMix, "", knobStyle));

    // --- RATIO 버튼: 검정 바탕 + 흰 글씨, 눌림은 앰버 ---
    const IVStyle ratioStyle = IVStyle()
      .WithColors(IVColorSpec{
        ui::kFaceMid,
        IColor(255, 26, 26, 29),
        ui::kAmber,
        IColor(255, 70, 72, 78),
        IColor(255, 255, 255, 255),
        IColor(130, 0, 0, 0),
        ui::kAmber,
        ui::kSilverDim,
        ui::kDivider
      })
      .WithShowLabel(false)
      .WithLabelText(IText(11.f, ui::kSilver))
      .WithValueText(IText(11.f, ui::kSilver))
      .WithFrameThickness(1.f)
      .WithRoundness(0.08f);

    pGraphics->AttachControl(new AllButtonsTabSwitchControl(layout.ratioSwitch, kParamRatio,
      {"4:1", "8:1", "12:1", "20:1"}, ratioStyle,
      [this](bool enabled) {
        // 이 컨트롤은 kParamRatio에 연결돼 있으므로, kParamAllButtonsIn 변경은
        // 일반 노브 드래그와 동일한 경로(SendParameterValueFromUI)로 직접
        // 보내야 호스트 오토메이션·프리셋 저장·상태 복원에 실린다.
        BeginInformHostOfParamChangeFromUI(kParamAllButtonsIn);
        SendParameterValueFromUI(kParamAllButtonsIn, enabled ? 1.0 : 0.0);
        EndInformHostOfParamChangeFromUI(kParamAllButtonsIn);
      }), kCtrlTagRatioSwitch);

    pGraphics->AttachControl(new GRMeterControl(layout.meter), kCtrlTagGRMeter);

    // --- 모던 확장: 새츄레이션 등급 스위치 ---
    const IVStyle osStyle = IVStyle()
      .WithColors(IVColorSpec{
        ui::kFaceMid, IColor(255, 24, 24, 27), ui::kAmber, IColor(255, 70, 72, 78),
        IColor(255, 255, 255, 255), IColor(130, 0, 0, 0), ui::kAmber, ui::kSilverDim, ui::kDivider
      })
      .WithShowLabel(false)
      .WithLabelText(IText(10.f, ui::kSilver))
      .WithValueText(IText(10.f, ui::kSilver))
      .WithFrameThickness(1.f)
      .WithRoundness(0.12f);

    pGraphics->AttachControl(new IVTabSwitchControl(layout.osSwitch, kParamOversampling,
      {"1x", "2x"}, "", osStyle, EVShape::Rectangle, EDirection::Horizontal));

    std::vector<std::string> presetNames;
    for (int i = 0; i < NPresets(); i++)
      presetNames.emplace_back(GetPresetName(i));

    pGraphics->AttachControl(new PresetMenuControl(layout.presetBtn, std::move(presetNames),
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
  // ProcessBlock()과 겹치지 않는 시점에 sample rate/블록 크기를 반영한다.
  mCompressor.prepare(GetSampleRate(), GetBlockSize());

  // 새츄레이션 등급이 지연을 만든다(2x = half-band FIR 왕복 35 샘플). 실제 값은
  // 코어가 계산해 주므로 그대로 호스트에 보고한다 — PDC가 이 값에 맞춰진다.
  // dsp-tests/fet1176_mix_test.cpp의 임펄스 그룹 지연 검사로 보고값과 실측이
  // 일치함을 고정한다.
  SetLatency(mCompressor.getLatencySamples());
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
      mCompressor.setAllButtonsIn(GetParam(kParamAllButtonsIn)->Bool());
      break;
    case kParamOversampling:
      mCompressor.setSatQuality(GetParam(kParamOversampling)->Int() == 0
                                  ? SatQuality::BaseRate
                                  : SatQuality::Oversampled2x);
      // 등급이 바뀌면 지연이 바뀐다 — 즉시 다시 보고해야 호스트 정렬이 유지된다.
      SetLatency(mCompressor.getLatencySamples());
      break;
    default:
      break;
  }
}

void Ee1176::OnParamChangeUI(int paramIdx, EParamSource /*source*/)
{
  if (paramIdx != kParamAllButtonsIn)
    return;

  // UI 컨트롤 변경은 실시간 오디오 스레드에서 실행되면 안 된다.
  if (auto* pUI = GetUI())
  {
    if (auto* pControl = pUI->GetControlWithTag(kCtrlTagRatioSwitch))
      static_cast<AllButtonsTabSwitchControl*>(pControl)->SetAllButtonsIn(GetParam(kParamAllButtonsIn)->Bool());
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
