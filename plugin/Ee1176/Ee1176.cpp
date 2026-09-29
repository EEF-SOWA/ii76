#include "Ee1176.h"
#include "IPlug_include_in_plug_src.h"
#include "IControls.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace
{
// Realism toolkit. Flat vector fills read as decals; what makes hardware
// photography look dimensional is a light source. These helpers add the two
// things a flat fill cannot: a cast shadow that grounds a part on the faceplate,
// and a specular rim that implies a curved metal surface. One overhead light,
// up and to the left, is assumed throughout so every part agrees on direction.
constexpr float kLightX = -0.42f;
constexpr float kLightY = -0.78f;

// Soft contact shadow. Three concentric ellipses of decreasing opacity build a
// falloff a single hard-edged shape cannot. `lift` is how far the part stands
// off the panel; a taller part throws a longer, softer shadow.
void ContactShadow(IGraphics& g, float cx, float cy, float r, float lift)
{
  const float dx = -kLightX * lift;
  const float dy = -kLightY * lift;
  const float spread = 1.f + lift * 0.011f;
  for (int i = 3; i >= 1; --i)
  {
    const float f = static_cast<float>(i) / 3.f;
    const float rr = r * spread * (1.f + f * 0.16f);
    const int alpha = static_cast<int>(46.f * (1.f - f) * (1.f - f)) + 4;
    g.FillEllipse(IColor(alpha, 0, 0, 0), cx + dx * f, cy + dy * f, rr, rr * 0.92f);
  }
}

// Specular crescent on a round metal part: a band of light along the edge the
// light source hits, fading out around the far side. This is the single detail
// that most separates a drawn circle from a photographed chrome cap.
void SpecularRim(IGraphics& g, float cx, float cy, float r, float width,
                 float strength, float aCenterDeg = -90.f, float aSpanDeg = 130.f)
{
  if (strength <= 0.f || r <= 0.f)
    return;
  const int steps = 18;
  const float a0 = (aCenterDeg - aSpanDeg * 0.5f) * (static_cast<float>(M_PI) / 180.f);
  const float a1 = (aCenterDeg + aSpanDeg * 0.5f) * (static_cast<float>(M_PI) / 180.f);
  for (int i = 0; i < steps; ++i)
  {
    const float t = static_cast<float>(i) / static_cast<float>(steps - 1);
    // Smooth raised-cosine falloff. A squared falloff put a hard bright core in
    // the middle of the arc that read as a painted stripe rather than a
    // reflection, so the peak is both lower and much softer at the edges.
    const float u = t * 2.f - 1.f;
    const float fall = 0.5f * (1.f + std::cos(u * static_cast<float>(M_PI)));
    const float a = a0 + (a1 - a0) * t;
    const int alpha = static_cast<int>(190.f * strength * fall);
    if (alpha <= 1)
      continue;
    const float s = std::sin(a);
    const float c = std::cos(a);
    g.DrawLine(IColor(alpha, 255, 255, 255),
               cx + (r - width) * s, cy - (r - width) * c,
               cx + r * s, cy - r * c, nullptr, std::max(1.f, width * 0.5f));
  }
}

// Machined knurling on a ring. A Lambert term against the single light makes
// each ridge catch light on one side and fall into shadow on the other, which
// is what gives moulded metal its tooth.
void KnurlRing(IGraphics& g, float cx, float cy, float rInner, float rOuter, int teeth)
{
  for (int i = 0; i < teeth; ++i)
  {
    const float deg = static_cast<float>(i) * 360.f / static_cast<float>(teeth);
    const float rad = deg * (static_cast<float>(M_PI) / 180.f);
    const float s = std::sin(rad);
    const float c = std::cos(rad);
    const float lambert = -(s * kLightX + c * kLightY);
    const int lit = static_cast<int>(std::max(0.f, lambert) * 132.f);
    const int shade = static_cast<int>(std::max(0.f, -lambert) * 96.f);
    // Offset the shaded tooth slightly so lit and shadowed ridges interleave
    // into a continuous machined surface rather than alternating dashes.
    const float off = 0.5f / static_cast<float>(teeth) * (static_cast<float>(M_PI) / 180.f);
    if (shade > 2)
      g.DrawLine(IColor(shade, 3, 3, 5), cx + rInner * std::sin(rad + off), cy - rInner * std::cos(rad + off),
                 cx + rOuter * std::sin(rad + off), cy - rOuter * std::cos(rad + off), nullptr, 1.f);
    if (lit > 2)
      g.DrawLine(IColor(lit, 210, 214, 222), cx + rInner * s, cy - rInner * c,
                 cx + rOuter * s, cy - rOuter * c, nullptr, 1.f);
  }
}

// 1176 hardware knob sweep. The pointer travels 300 degrees; the open sector at
// the bottom is where the hardware prints the infinity mark on Input/Output.
constexpr float kHwKnobMinAngle = -150.f;
constexpr float kHwKnobMaxAngle = 150.f;

// Common behaviour for the hardware knob controls below. These inherit
// IKnobControlBase rather than IControl so they keep the framework's standard
// knob interaction: wheel adjustment, Shift for fine control, cursor hiding
// during drag, and the configured gearing. An earlier revision derived from
// IControl and hand-rolled the drag maths, which silently dropped all of those.
class KnobDragBase : public IKnobControlBase
{
public:
  KnobDragBase(const IRECT& bounds, int paramIdx)
  : IKnobControlBase(bounds, paramIdx, EDirection::Vertical, kGearing)
  {}

protected:
  // 3.5 is iPlug2's default gearing: a full-range sweep over roughly a third of
  // the control height, which suits these small panel knobs.
  static constexpr double kGearing = DEFAULT_GEARING;

  // Double-click returns the knob to its default, matching every other control
  // in the plug-in and the hardware convention of a reset-to-nominal gesture.
  void OnMouseDblClick(float x, float y, const IMouseMod& mod) override
  {
    SetValueToDefault(GetValIdxForPos(x, y));
  }

  virtual float PointerAngle() const
  {
    const float frac = static_cast<float>(Clip(GetValue(), 0.0, 1.0));
    return (kHwKnobMinAngle + frac * (kHwKnobMaxAngle - kHwKnobMinAngle))
         * (static_cast<float>(M_PI) / 180.f);
  }

};

// Hardware Input/Output knob: a chrome cap in front of a black knurled ring,
// with the value read from a separate black pointer bar printed on the panel.
// The stock IVKnobControl draws one black knob with a white line, which loses
// both the cap and the external pointer, so this control replaces it.
class ChromeCapKnobControl : public KnobDragBase
{
public:
  ChromeCapKnobControl(const IRECT& bounds, int paramIdx)
  : KnobDragBase(bounds, paramIdx)
  {}

  // The printed Input/Output scale is ATTENUATION (48 at the CCW end down to 0
  // at the CW end) while the parameter is GAIN, and the two run in opposite
  // directions. Driving the pointer from the raw parameter norm put it on the
  // wrong mark: 0 dB gain landed on the upper left instead of at the printed 0.
  // The hardware law is attenuation = 20 - gain, so the fraction along the
  // printed scale is (48 - attenuation) / 48.
  float PointerAngle() const override
  {
    const IParam* pParam = GetParam();
    // IParam exposes its plain value only via GetDisplay, so recover the gain
    // from the normalized value and the range declared for this knob.
    const float gainDb = pParam ? GainFromNorm(static_cast<float>(pParam->GetNormalized())) : 0.0f;
    const float attenuation = Clip(20.0f - gainDb, 0.0f, 48.0f);
    const float frac = (48.0f - attenuation) / 48.0f;
    return (kHwKnobMinAngle + frac * (kHwKnobMaxAngle - kHwKnobMinAngle))
         * (static_cast<float>(M_PI) / 180.f);
  }

  // Input is -20..+40 dB and Output is -40..+20 dB. The wider range covers both
  // knobs, and the printed attenuation scale saturates at 48 dB either way.
  static float GainFromNorm(float norm)
  {
    return -20.0f + norm * 60.0f;
  }

  void Draw(IGraphics& g) override
  {
    const float cx = mRECT.MW();
    const float cy = mRECT.MH();
    const float rRing = mRECT.W() * 0.46f;
    const float rCap  = mRECT.W() * 0.29f;
    const float rPtrOut = mRECT.W() * 0.70f;
    const float rPtrIn  = mRECT.W() * 0.50f;
    const float ang = PointerAngle();
    const float s = std::sin(ang);
    const float c = std::cos(ang);

    // The part stands proud of the faceplate, so it casts a shadow first.
    ContactShadow(g, cx, cy, rRing, 5.5f);

    // Black knurled ring behind the cap.
    g.FillCircle(IColor(255, 25, 26, 29), cx, cy, rRing);
    KnurlRing(g, cx, cy, rRing * 0.80f, rRing * 0.99f, 64);
    g.DrawCircle(IColor(255, 8, 8, 10), cx, cy, rRing, nullptr, 1.f);

    // Chrome cap: a dished disc lit from the upper left, so the gradient is
    // centred off-axis. The fill uses a circular path (not the diamond that an
    // earlier revision drew, which showed its own edges through the gradient).
    g.PathEllipse(cx, cy, rCap, rCap);
    g.PathFill(IPattern::CreateRadialGradient(cx - rCap * 0.34f, cy - rCap * 0.34f, rCap * 1.6f,
      {{IColor(255, 255, 255, 255), 0.f},
       {IColor(255, 214, 217, 222), 0.42f},
       {IColor(255, 150, 154, 162), 0.78f},
       {IColor(255, 104, 108, 116), 1.f}}));
    g.DrawCircle(IColor(255, 118, 122, 130), cx, cy, rCap, nullptr, 1.f);
    // Curved-edge highlight plus a dark occlusion on the shadow side, which is
    // what makes a flat disc read as a dished chrome cap.
    SpecularRim(g, cx, cy, rCap, rCap * 0.20f, 0.85f, -125.f, 150.f);
    SpecularRim(g, cx, cy, rCap, rCap * 0.13f, 0.30f, 60.f, 110.f);

    // Panel indicator bar. Drawn last so the ring and cap cannot paint over it;
    // on the hardware it is printed on the faceplate and reaches from the cap
    // edge out past the knurling.
    g.DrawLine(IColor(255, 4, 4, 5),
               cx + rPtrIn * s, cy - rPtrIn * c,
               cx + rPtrOut * s, cy - rPtrOut * c, nullptr, 3.2f);
  }
};

// Hardware Attack/Release knob: a small silver dome on a black knurled collar
// with a black dot printed on the dome. Completely different hardware from the
// Input/Output knob, so it gets its own control rather than a shared style.
class SilverDomeKnobControl : public KnobDragBase
{
public:
  SilverDomeKnobControl(const IRECT& bounds, int paramIdx)
  : KnobDragBase(bounds, paramIdx)
  {}

  void Draw(IGraphics& g) override
  {
    const float cx = mRECT.MW();
    const float cy = mRECT.MH();
    const float rRing = mRECT.W() * 0.48f;
    const float rDome = mRECT.W() * 0.33f;
    const float rDot  = mRECT.W() * 0.095f;
    const float rDotR = mRECT.W() * 0.20f;
    const float ang = PointerAngle();

    // Contact shadow first: the collar stands above the faceplate.
    ContactShadow(g, cx, cy, rRing, 4.f);

    // Black knurled collar.
    g.FillCircle(IColor(255, 23, 24, 27), cx, cy, rRing);
    KnurlRing(g, cx, cy, rRing * 0.74f, rRing * 0.98f, 52);
    g.DrawCircle(IColor(255, 8, 8, 10), cx, cy, rRing, nullptr, 1.f);

    // Silver dome, lit from the upper left on a circular path.
    g.PathEllipse(cx, cy, rDome, rDome);
    g.PathFill(IPattern::CreateRadialGradient(cx - rDome * 0.4f, cy - rDome * 0.4f, rDome * 1.4f,
      {{IColor(255, 255, 255, 255), 0.f},
       {IColor(255, 204, 208, 214), 0.6f},
       {IColor(255, 126, 130, 138), 1.f}}));
    g.DrawCircle(IColor(255, 114, 118, 126), cx, cy, rDome, nullptr, 1.f);
    SpecularRim(g, cx, cy, rDome, rDome * 0.24f, 0.90f, -130.f, 140.f);
    // Small secondary catch-light opposite the main source keeps the dome from
    // looking like a flat disc once the primary highlight is in place.
    SpecularRim(g, cx, cy, rDome, rDome * 0.14f, 0.26f, 55.f, 100.f);

    // Black dot indicator, printed on the dome face. A hairline highlight on
    // its lower edge implies it is an ink mark on a curved surface rather than
    // a hole punched through the metal.
    const float dotX = cx + rDotR * std::sin(ang);
    const float dotY = cy - rDotR * std::cos(ang);
    g.FillCircle(IColor(70, 255, 255, 255), dotX - rDot * 0.28f, dotY - rDot * 0.28f, rDot * 0.86f);
    g.FillCircle(IColor(255, 14, 15, 17), dotX, dotY, rDot);
  }
};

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
const IColor kRevAWarm(255, 34, 27, 27);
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
// Internally lit meter face: the centre of the 1176 meter glows warm amber.
const IColor kMeterLit(255, 244, 196, 118);
const IColor kMeterInk(255, 34, 32, 30);
const IColor kMeterRed(255, 152, 42, 36);
const IColor kBezelA(255, 236, 238, 242);
const IColor kBezelB(255, 120, 123, 130);
const IColor kAmber(255, 226, 168, 74);
const IColor kDivider(255, 78, 80, 86);
const IColor kModernFace(255, 15, 16, 19);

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

void Draw1176Scale(IGraphics& g, const IRECT& knobR, const std::vector<const char*>& labels,
                   float tickIn = 0.61f, float tickOut = 0.72f, float numberRadius = 0.83f)
{
  const float cx = knobR.MW();
  const float cy = knobR.MH();
  const int nTicks = static_cast<int>(labels.size());
  for (int i = 0; i < nTicks; ++i)
  {
    const float t = static_cast<float>(i) / static_cast<float>(nTicks - 1);
    const float angle = (-135.f + t * 270.f) * (static_cast<float>(M_PI) / 180.f);
    const float s = std::sin(angle);
    const float c = std::cos(angle);
    const bool major = labels[static_cast<size_t>(i)][0] != '\0';
    g.DrawLine(major ? kTick : kSilverDim,
               cx + knobR.W() * tickIn * s, cy - knobR.W() * tickIn * c,
               cx + knobR.W() * tickOut * s, cy - knobR.W() * tickOut * c,
               nullptr, major ? 1.5f : 0.9f);
    if (major)
    {
      const float rn = knobR.W() * numberRadius;
      g.DrawText(IText(9.f, kSilver, "Roboto-Regular", EAlign::Center), labels[static_cast<size_t>(i)],
                 IRECT(cx + rn * s - 14.f, cy - rn * c - 10.f,
                       cx + rn * s + 14.f, cy - rn * c + 10.f));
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
  IRECT bounds, leftEar, rightEar, face, main, modern, meterBay, badge;
  IRECT inputKnob, outputKnob, attackKnob, releaseKnob, meter, meterSwitch;
  // The ratio selector is the one control with two visually distinct parts: a
  // printed-number gutter and the rocker-button stack. Both rects are computed
  // here, next to every other piece of panel geometry, instead of the control
  // splitting one rect at draw time with a tuned fraction. Doing the split here
  // means the label gutter is sized against the real font metric rather than a
  // guess, which is what previously clipped "20" and "12" to one character.
  IRECT ratioSwitch, ratioLabels, ratioButtons;
  IRECT mixKnob, headroomKnob, tiltKnob, colorSwitch, osSwitch, revisionSwitch, presetBtn;
  IRECT ratioDivider, meterDivider;
  std::string buildInfo;   // 하단에 표시할 빌드 정보(플러그인 멤버 함수에서만 얻을 수 있어 여기로 전달)
};

PanelLayout MakePanelLayout(const IRECT& bounds)
{
  PanelLayout L{};
  L.bounds = bounds;
  const float earW = 36.f;
  L.leftEar = bounds.GetFromLeft(earW);
  L.rightEar = bounds.GetFromRight(earW);
  L.face = bounds.GetReducedFromLeft(earW).GetReducedFromRight(earW);
  L.modern = L.face.GetFromBottom(64.f);
  L.main = L.face.GetReducedFromBottom(64.f);

  auto Col = [&](float a, float b) {
    return IRECT(L.main.L + L.main.W() * a, L.main.T, L.main.L + L.main.W() * b, L.main.B);
  };

  const IRECT inputCol = Col(0.020f, 0.165f);
  const IRECT outputCol = Col(0.165f, 0.310f);
  const IRECT timingCol = Col(0.315f, 0.420f);
  // The ratio column carries both the printed numbers and the rocker stack, so
  // it needs more width than the other single-control columns. At the previous
  // 7.5% span (83 px) the two halves could not both fit their content.
  const IRECT ratioCol = Col(0.430f, 0.530f);
  L.meterBay = Col(0.540f, 0.790f);
  const IRECT meterModeCol = Col(0.792f, 0.860f);
  const IRECT identityCol = Col(0.865f, 0.985f);

  const float bigSize = std::min(inputCol.W() * 0.68f, L.main.H() * 0.50f);
  const float smallSize = std::min(timingCol.W() * 0.62f, L.main.H() * 0.27f);
  L.inputKnob = inputCol.GetCentredInside(bigSize).GetVShifted(-3.f);
  L.outputKnob = outputCol.GetCentredInside(bigSize).GetVShifted(-3.f);
  L.attackKnob = timingCol.GetFromTop(L.main.H() * 0.50f).GetCentredInside(smallSize).GetVShifted(9.f);
  L.releaseKnob = timingCol.GetFromBottom(L.main.H() * 0.50f).GetCentredInside(smallSize).GetVShifted(-9.f);
  // Ratio selector: numbers on the left, rocker buttons on the right, matching
  // the hardware where 20/12/8/4 are printed beside the button stack. The
  // gutter is a fixed fraction of the column, wide enough for two digits at the
  // label size, and both halves share the same vertical extent.
  {
    const float ratioH = L.main.H() * 0.60f;
    const IRECT ratioBox(ratioCol.L, ratioCol.MH() - ratioH * 0.5f,
                         ratioCol.R, ratioCol.MH() + ratioH * 0.5f);
    // Gutter sized for the widest label ("20"/"12") at 10.5 pt plus padding.
    const float labelW = std::max(ratioBox.W() * 0.40f, 30.f);
    // Shift the whole box, not just the button stack. IGraphics::DrawControl
    // clips to the control rect, so shifting the buttons alone pushed their
    // bottom 4 px outside it and the selected button's lamp was cut off.
    const IRECT shiftedBox = ratioBox.GetVShifted(4.f);
    L.ratioLabels = IRECT(shiftedBox.L, shiftedBox.T, shiftedBox.L + labelW, shiftedBox.B);
    L.ratioButtons = shiftedBox.GetReducedFromLeft(labelW);
    L.ratioSwitch = shiftedBox;   // spans both parts so neither is clipped
  }
  L.meter = L.meterBay.GetCentredInside(L.meterBay.W() * 0.86f, L.main.H() * 0.61f).GetVShifted(-13.f);
  L.meterSwitch = meterModeCol.GetCentredInside(meterModeCol.W() * 0.66f, L.main.H() * 0.64f).GetVShifted(4.f);
  L.badge = identityCol.GetCentredInside(identityCol.W() * 0.86f, L.main.H() * 0.48f).GetVShifted(-8.f);
  L.revisionSwitch = identityCol.GetFromBottom(L.main.H() * 0.27f).GetCentredInside(identityCol.W() * 0.76f, 28.f);

  const float modernTop = L.modern.T + 12.f;
  const float modernH = L.modern.H() - 17.f;
  const float modernKnob = 44.f;
  L.mixKnob = IRECT(L.modern.L + 108.f, modernTop, L.modern.L + 108.f + modernKnob, modernTop + modernH).GetCentredInside(modernKnob);
  L.headroomKnob = IRECT(L.modern.L + 240.f, modernTop, L.modern.L + 240.f + modernKnob, modernTop + modernH).GetCentredInside(modernKnob);
  L.tiltKnob = IRECT(L.modern.L + 390.f, modernTop, L.modern.L + 390.f + modernKnob, modernTop + modernH).GetCentredInside(modernKnob);
  L.colorSwitch = IRECT(L.modern.L + 520.f, modernTop + 7.f, L.modern.L + 610.f, modernTop + modernH - 5.f);
  L.osSwitch = IRECT(L.modern.L + 655.f, modernTop + 7.f, L.modern.L + 745.f, modernTop + modernH - 5.f);
  L.presetBtn = IRECT(L.modern.R - 128.f, modernTop + 7.f, L.modern.R - 12.f, modernTop + modernH - 5.f);

  // Dividers are derived from the column edges rather than restating the same
  // fractions, so widening a column cannot leave a divider stranded mid-control.
  L.ratioDivider = IRECT(ratioCol.R + 4.f, L.main.T + 14.f, ratioCol.R + 4.f, L.main.B - 14.f);
  L.meterDivider = IRECT(Col(0.862f, 0.862f).L, L.main.T + 14.f, Col(0.862f, 0.862f).L, L.main.B - 14.f);
  return L;
}

void DrawPanel(IGraphics& g, const PanelLayout& L, bool revA)
{
  ui::DrawRackEar(g, L.leftEar, false);
  ui::DrawRackEar(g, L.rightEar, true);

  // Rev E blackface / Rev A warmer blue-stripe face. The topology stays the
  // same; revision only changes the calibration and the panel identity.
  ui::FillGradient(g, IPattern::CreateLinearGradient(L.face, EDirection::Vertical,
    {{revA ? ui::kRevAWarm : ui::kFaceTop, 0.f}, {ui::kFaceMid, 0.34f}, {ui::kFaceBot, 1.f}}), L.face);

  // Brushed horizontal grain. Each pass varies alpha and length so the texture
  // is irregular, the way real brushed aluminium is, instead of a uniform hatch.
  for (float y = L.face.T + 2.f; y < L.face.B; y += 3.f)
  {
    // Deterministic pseudo-random per row: no allocation, stable frame to frame.
    const int seed = static_cast<int>(y * 37.0) & 0x7F;
    const int alpha = 4 + (seed % 7);
    const float inset = static_cast<float>((seed >> 3) % 5) * 6.f;
    g.DrawLine(IColor(alpha, 255, 255, 255), L.face.L + inset, y, L.face.R - inset * 0.5f, y, nullptr, 1.f);
    if ((seed & 0x10) != 0)
      g.DrawLine(IColor(alpha / 2, 0, 0, 0), L.face.L, y + 1.f, L.face.R, y + 1.f, nullptr, 1.f);
  }
  // Broad specular sheen sweeping across the upper face, as a single light
  // source reflects off the brushed surface.
  ui::FillGradient(g, IPattern::CreateLinearGradient(L.face, EDirection::Vertical,
    {{IColor(0, 255, 255, 255), 0.f}, {IColor(16, 226, 232, 240), 0.22f},
     {IColor(0, 255, 255, 255), 0.48f}}), L.face);

  ui::FillGradient(g, IPattern::CreateLinearGradient(L.meterBay, EDirection::Vertical,
    {{ui::kStripeA, 0.f}, {ui::kStripeB, 1.f}}), L.meterBay);
  g.DrawLine(ui::kStripeEdge, L.meterBay.L, L.meterBay.T, L.meterBay.L, L.meterBay.B, nullptr, 2.f);
  g.DrawLine(ui::kStripeEdge, L.meterBay.R, L.meterBay.T, L.meterBay.R, L.meterBay.B, nullptr, 2.f);

  g.FillRect(ui::kModernFace, L.modern);
  g.DrawLine(ui::kDivider, L.modern.L, L.modern.T, L.modern.R, L.modern.T, nullptr, 1.4f);

  // 구분선
  g.DrawLine(ui::kDivider, L.ratioDivider.L, L.ratioDivider.T, L.ratioDivider.R, L.ratioDivider.B, nullptr, 1.f);
  g.DrawLine(ui::kDivider, L.meterDivider.L, L.meterDivider.T, L.meterDivider.R, L.meterDivider.B, nullptr, 1.f);

  ui::Draw1176Scale(g, L.inputKnob, {"48", "", "36", "", "30", "24", "18", "", "12", "6", "0"});
  ui::Draw1176Scale(g, L.outputKnob, {"48", "", "36", "", "30", "24", "18", "", "12", "6", "0"});
  // The hardware Input/Output scales print an infinity mark at the bottom-left,
  // below and left of "0", indicating unlimited attenuation in that direction.
  for (const IRECT* k : {&L.inputKnob, &L.outputKnob})
  {
    // Just past the "0" end of the printed scale, on the same radius the scale
    // numbers use. Angles beyond the minimum swing the mark under the knob,
    // outside the printed ring, so it is nudged along the arc instead.
    const float infRad = (kHwKnobMinAngle + 16.f) * (static_cast<float>(M_PI) / 180.f);
    const float rInf = k->W() * 0.88f;
    const float ix = k->MW() + rInf * std::sin(infRad);
    const float iy = k->MH() - rInf * std::cos(infRad);
    g.DrawText(IText(10.f, ui::kSilver, "Roboto-Regular", EAlign::Center), "\xE2\x88\x9E",
               IRECT(ix - 9.f, iy - 8.f, ix + 9.f, iy + 8.f));
  }
  ui::Draw1176Scale(g, L.attackKnob, {"1", "", "3", "", "5", "", "7"}, 0.60f, 0.73f, 0.88f);
  ui::Draw1176Scale(g, L.releaseKnob, {"1", "", "3", "", "5", "", "7"}, 0.60f, 0.73f, 0.88f);
  ui::DrawKnobScale(g, L.mixKnob, 5, false, 0.58f, 0.72f, 0.f);
  ui::DrawKnobScale(g, L.headroomKnob, 5, false, 0.58f, 0.72f, 0.f);
  ui::DrawKnobScale(g, L.tiltKnob, 5, false, 0.58f, 0.72f, 0.f);

  // 라벨
  const IText label(12.f, ui::kSilver, "Roboto-Regular", EAlign::Center);
  const IText labelSmall(9.5f, ui::kSilverDim, "Roboto-Regular", EAlign::Center);
  g.DrawText(label, "INPUT", L.inputKnob.GetVShifted(L.inputKnob.H() * 0.5f + 20.f));
  g.DrawText(label, "OUTPUT", L.outputKnob.GetVShifted(L.outputKnob.H() * 0.5f + 20.f));
  g.DrawText(labelSmall, "ATTACK", L.attackKnob.GetVShifted(-(L.attackKnob.H() * 0.5f + 10.f)));
  g.DrawText(labelSmall, "RELEASE", L.releaseKnob.GetVShifted(-(L.releaseKnob.H() * 0.5f + 10.f)));
  // The hardware prints SLO under the Attack knob to mark the slow end of the
  // range. It is a panel marking, not a control, so it is drawn on the faceplate.
  g.DrawText(IText(7.5f, ui::kSilverDim, "Roboto-Regular", EAlign::Center), "SLO",
             L.attackKnob.GetVShifted(static_cast<int>(L.attackKnob.H() * 0.5f) + 4));
  g.DrawText(labelSmall, "RATIO", L.ratioSwitch.GetVShifted(-(L.ratioSwitch.H() * 0.5f + 14.f)));
  g.DrawText(labelSmall, "METER", L.meterSwitch.GetVShifted(-(L.meterSwitch.H() * 0.5f + 14.f)));

  // Brand and revision badge. No third-party logo or trade dress asset is copied.
  const IRECT diamond = L.badge.GetCentredInside(46.f, 30.f);
  g.PathMoveTo(diamond.MW(), diamond.T);
  g.PathLineTo(diamond.R, diamond.MH());
  g.PathLineTo(diamond.MW(), diamond.B);
  g.PathLineTo(diamond.L, diamond.MH());
  g.PathClose();
  g.PathStroke(ui::kSilverDim, 1.5f);
  g.DrawText(IText(16.f, ui::kSilver, "Roboto-Regular", EAlign::Center), "E", L.badge.GetCentredInside(42.f, 28.f));
  g.DrawText(IText(9.f, ui::kSilverDim, "Roboto-Regular", EAlign::Center),
             revA ? "REV A  BLUE STRIPE" : "REV E  BLACKFACE", L.badge.GetFromBottom(30.f));

  g.DrawText(IText(9.f, IColor(255, 188, 205, 240), "Roboto-Regular", EAlign::Center),
             "1176 FET LIMITING AMPLIFIER", L.meterBay.GetFromBottom(45.f).GetFromTop(14.f));
  g.DrawText(IText(18.f, ui::kSilver, "Roboto-Regular", EAlign::Center),
             "EON AUDIO", L.meterBay.GetFromBottom(31.f));

  g.DrawText(IText(8.5f, ui::kSilverDim, "Roboto-Regular", EAlign::Near), "MODERN",
             L.modern.GetFromLeft(78.f).GetReducedFromLeft(13.f));
  g.DrawText(labelSmall, "MIX", L.mixKnob.GetVShifted(-(L.mixKnob.H() * 0.5f + 8.f)));
  g.DrawText(labelSmall, "HEADROOM", L.headroomKnob.GetVShifted(-(L.headroomKnob.H() * 0.5f + 8.f)));
  g.DrawText(labelSmall, "SC TILT", L.tiltKnob.GetVShifted(-(L.tiltKnob.H() * 0.5f + 8.f)));
  g.DrawText(labelSmall, "COLOR", L.colorSwitch.GetVShifted(-(L.colorSwitch.H() + 2.f)));
  g.DrawText(labelSmall, "QUALITY", L.osSwitch.GetVShifted(-(L.osSwitch.H() + 2.f)));
  g.DrawText(IText(8.f, IColor(255, 96, 100, 108), "Roboto-Regular", EAlign::Far), L.buildInfo.c_str(),
             L.modern.GetFromRight(260.f).GetFromBottom(12.f).GetReducedFromRight(10.f));
}

// 페이스 전체를 한 번만 그려 레이어로 캐시하는 배경 컨트롤.
// 매 프레임 눈금/텍스트를 다시 그리면 60fps에서 낭비이므로 캐시한다.
class FaceplateControl : public IControl
{
public:
  FaceplateControl(const IRECT& bounds, PanelLayout layout)
  : IControl(bounds, kParamRevision), mLayout(layout)
  {
    mIgnoreMouse = true;
  }

  void Draw(IGraphics& g) override
  {
    DrawPanel(g, mLayout, GetValue() >= 0.5);
  }

private:
  PanelLayout mLayout;
};

// Hardware order is 20/12/8/4 from top to bottom, while the stable parameter
// order is 4/8/12/20. This control maps the two without changing parameter IDs.
class RatioButtonControl : public IControl
{
public:
  RatioButtonControl(const IRECT& bounds, const IRECT& buttonBounds, const IRECT& labelBounds,
                     std::function<void(bool)> onAllButtonsChanged)
  : IControl(bounds, kParamRatio)
  , mButtonRect(buttonBounds)
  , mLabelRect(labelBounds)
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

    // Hit-testing is against the button stack, not the full control rect, so
    // clicks in the label gutter do not change the ratio.
    const int row = std::clamp(static_cast<int>((y - mButtonRect.T) / (mButtonRect.H() / 4.f)), 0, 3);
    const int paramIndex = 3 - row;
    SetValueFromUserInput(static_cast<double>(paramIndex) / 3.0);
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
    static constexpr const char* labels[] = {"20", "12", "8", "4"};
    const int selectedParam = static_cast<int>(std::round(GetValue() * 3.0));
    const int selectedRow = 3 - selectedParam;
    // IGraphics::DrawControl clips every control to its own GetRECT(), so the
    // control's rect spans BOTH the label gutter and the button stack; the two
    // parts are then drawn inside that rect. Sizing the control to the buttons
    // alone silently discarded the printed numbers.
    const float rowH = mButtonRect.H() / 4.f;
    // The gutter has the same height as the button box, so it lays out its four
    // rows independently and stays aligned with the buttons despite the 4 px
    // vertical shift applied to the stack.
    const float labelRowH = mLabelRect.H() / 4.f;

    // Hardware (1176 reference photo): the ratio selector is a column of four
    // separate rectangular rocker buttons, not one lever riding in a slot. The
    // printed numbers (20/12/8/4) sit to the LEFT of the button column, and the
    // active position is shown by its lamp behind the button. The previous
    // lever-in-a-slot rendering came from a misreading of the photograph.
    // mRECT is the button stack; mLabelRect is the printed-number gutter beside
    // it. Both come from PanelLayout, so neither is derived here.
    const IRECT col = mButtonRect;

    for (int row = 0; row < 4; ++row)
    {
      const bool active = mAllButtonsIn || row == selectedRow;
      const IRECT rowR(col.L, col.T + row * rowH, col.R, col.T + (row + 1) * rowH);
      // Lamp glow behind the button, showing around its edge when active.
      if (active)
      {
        const IRECT lamp(col.L + rowR.W() * 0.04f, rowR.T + rowR.H() * 0.08f,
                         col.R - rowR.W() * 0.04f, rowR.B - rowR.H() * 0.08f);
        g.FillRoundRect(ui::kAmber, lamp, 2.f);
      }
      // Rocker button body: dark, slightly proud, with a lit top edge.
      const IRECT btn(col.L + rowR.W() * 0.16f, rowR.T + rowR.H() * 0.18f,
                      col.R - rowR.W() * 0.16f, rowR.B - rowR.H() * 0.18f);
      // Cast shadow grounds the rocker on the faceplate before it is drawn.
      ContactShadow(g, btn.MW(), btn.MH(), btn.W() * 0.52f, 4.f);
      ui::FillGradient(g, IPattern::CreateLinearGradient(btn, EDirection::Vertical,
        {{IColor(255, 74, 75, 81), 0.f}, {IColor(255, 30, 31, 35), 0.42f},
         {IColor(255, 10, 10, 12), 0.88f}, {IColor(255, 30, 31, 35), 1.f}}),
        btn, 2.f);
      // Lit top edge and shaded bottom edge read as a moulded bevel; the
      // selected button swaps the bevel for its lit lamp colour.
      g.DrawLine(active ? IColor(150, 255, 226, 150) : IColor(120, 128, 132, 140),
                 btn.L + 2.f, btn.T + 0.8f, btn.R - 2.f, btn.T + 0.8f, nullptr, 1.2f);
      g.DrawLine(IColor(150, 0, 0, 0), btn.L + 2.f, btn.B - 0.8f, btn.R - 2.f, btn.B - 0.8f, nullptr, 1.4f);
      g.DrawRoundRect(active ? ui::kAmber : IColor(255, 84, 86, 92), btn, 2.f, nullptr, 1.f);
      // Printed number in its own rect, centred. Right-aligning it against the
      // button edge pushed the text outside the control bounds.
      g.DrawText(IText(10.5f, ui::kSilver, "Roboto-Regular", EAlign::Center, EVAlign::Middle),
                 labels[row], IRECT(mLabelRect.L, mLabelRect.T + row * labelRowH,
                                    mLabelRect.R, mLabelRect.T + (row + 1) * labelRowH));
    }

    if (mAllButtonsIn)
      g.DrawText(IText(8.f, ui::kAmber, "Roboto-Regular", EAlign::Center), "ALL", mRECT.GetFromBottom(11.f));
  }

private:
  IRECT mButtonRect;
  IRECT mLabelRect;
  bool mAllButtonsIn = false;
  std::function<void(bool)> mOnAllButtonsChanged;
};

// 실물 1176의 아날로그 GR(Gain Reduction) VU 미터. 크롬 베젤 + 크림색 페이스 +
// 검은 바늘. ISender<2>를 통해 오디오 스레드의 GR(dB)과 output RMS를 받는다.
class GRMeterControl : public IControl
{
public:
  explicit GRMeterControl(const IRECT& bounds)
  : IControl(bounds, kParamMeterMode)
  {
    mIgnoreMouse = true;
  }

  void OnMsgFromDelegate(int msgTag, int dataSize, const void* pData) override
  {
    if (msgTag == ISender<2>::kUpdateMessage && dataSize == static_cast<int>(sizeof(ISenderData<2, float>)))
    {
      const auto* pTyped = reinterpret_cast<const ISenderData<2, float>*>(pData);
      mGrDb = pTyped->vals[0];
      mOutputDb = pTyped->vals[1];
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
    // Hardware (1176 reference photo): the meter is internally lit, so the face
    // glows warm amber from the middle and falls off toward the bezel. A vertical
    // ramp left the upper half washed out, so the glow is radial and centred on
    // the scale arc.
    g.PathRoundRect(face, 4.f);
    g.PathFill(IPattern::CreateRadialGradient(face.MW(), face.MH() - face.H() * 0.10f,
      std::max(face.W(), face.H()) * 0.62f,
      {{ui::kMeterLit, 0.f},
       {IColor(255, 240, 206, 140), 0.45f},
       {IColor(255, 214, 186, 120), 0.80f},
       {IColor(255, 176, 158, 104), 1.f}}));

    // The meter bay is much wider than it is tall, so the arc geometry is sized
    // from the face HEIGHT. Deriving it from the width made the tick arc and the
    // needle swing outside the face.
    const float arcR = face.H() * 0.78f;
    const float cx = face.MW();
    const float cy = face.B - face.H() * 0.12f;
    const float rOuter = arcR;
    const float rInner = arcR * 0.84f;
    const float rNeedle = arcR * 0.93f;
    const float rNumber = arcR * 0.70f;

    const int mode = static_cast<int>(std::round(GetValue() * 3.0));
    const bool grMode = mode == 0;
    const bool meterOff = mode == 3;
    // GR uses 20..0 from left to right. +4/+8 use a VU-like -20..+3 scale.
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

      // GR mode prints every 2 dB; the +4/+8 level modes print the hardware VU
      // legend (-20 -10 -7 -5 -3 0 +1 +2 +3) with no minors.
      const bool major = grMode ? (i % 2 == 0) : true;
      const float len = major ? 1.0f : 0.94f;
      const bool redZone = !grMode && t > 0.78f;
      const IColor ink = redZone ? ui::kMeterRed : ui::kMeterInk;
      if (redZone)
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
        if (grMode)
          snprintf(buf, sizeof(buf), "%d", static_cast<int>(std::round((1.f - t) * kMaxGrDb)));
        else
        {
          static constexpr const char* vuLabels[] = {"-20", "-10", "-7", "-5", "-3", "0", "+1", "+2", "+3"};
          snprintf(buf, sizeof(buf), "%s", vuLabels[i]);
        }
        g.DrawText(IText(8.5f, ui::kMeterInk, "Roboto-Regular", EAlign::Center), buf,
                   IRECT(cx + rNumber * s - 9.f, cy - rNumber * c - 10.f, cx + rNumber * s + 9.f, cy - rNumber * c + 10.f));
      }
    }

    if (!meterOff)
    {
      float frac = 0.f;
      if (grMode)
        frac = 1.f - Clip(mGrDb / kMaxGrDb, 0.f, 1.f);
      else
      {
        const float referenceDb = mode == 1 ? -14.f : -18.f;
        const float vu = mOutputDb - referenceDb;
        frac = Clip((vu + 20.f) / 23.f, 0.f, 1.f);
      }
      const float needleRad = (kMinAngle + frac * (kMaxAngle - kMinAngle)) * (static_cast<float>(M_PI) / 180.f);
      g.DrawLine(ui::kMeterInk, cx, cy, cx + rNeedle * std::sin(needleRad), cy - rNeedle * std::cos(needleRad), nullptr, 1.8f);
      g.FillCircle(ui::kMeterInk, cx, cy, 3.f);
    }

    const char* modeLabel = grMode ? "GR" : (mode == 1 ? "+8" : (mode == 2 ? "+4" : "OFF"));
    g.DrawText(IText(10.f, ui::kMeterInk, "Roboto-Regular", EAlign::Center), modeLabel,
               IRECT(face.L + 6.f, face.T + 3.f, face.L + 34.f, face.T + 18.f));

    snprintf(buf, sizeof(buf), "%.1f", static_cast<double>(grMode ? mGrDb : mOutputDb));
    g.DrawText(IText(9.f, ui::kMeterInk, "Roboto-Regular", EAlign::Far), buf,
               IRECT(face.R - 40.f, face.B - 15.f, face.R - 6.f, face.B - 2.f));

    // 유리 반사
    g.FillRoundRect(IColor(26, 255, 255, 255), face.GetFromTop(face.H() * 0.35f), 4.f);
  }

private:
  float mGrDb = 0.f;
  float mOutputDb = -90.f;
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
    pGraphics->AttachCornerResizer(EUIResizerMode::Scale, false);
    pGraphics->LoadFont("Roboto-Regular", ROBOTO_FN);

    const IRECT bounds = pGraphics->GetBounds();
    PanelLayout layout = MakePanelLayout(bounds);
    {
      WDL_String buildInfoStr;
      GetBuildInfoStr(buildInfoStr, __DATE__, __TIME__);
      layout.buildInfo = buildInfoStr.Get();
    }

    // Revision 파라미터에 연결된 faceplate가 Rev E/Rev A 명판과 색을 함께 갱신한다.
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

    // Input/Output use the chrome-cap + panel-pointer form; Attack/Release use
    // the smaller silver dome. They are different hardware parts on the real
    // 1176, so they do not share the generic black knob style.
    pGraphics->AttachControl(new ChromeCapKnobControl(layout.inputKnob, kParamInput));
    pGraphics->AttachControl(new ChromeCapKnobControl(layout.outputKnob, kParamOutput));
    pGraphics->AttachControl(new SilverDomeKnobControl(layout.attackKnob, kParamAttack));
    pGraphics->AttachControl(new SilverDomeKnobControl(layout.releaseKnob, kParamRelease));
    pGraphics->AttachControl(new IVKnobControl(layout.mixKnob, kParamMix, "", knobStyle));
    pGraphics->AttachControl(new IVKnobControl(layout.headroomKnob, kParamHeadroom, "", knobStyle));
    pGraphics->AttachControl(new IVKnobControl(layout.tiltKnob, kParamSidechainTilt, "", knobStyle));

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

    pGraphics->AttachControl(new RatioButtonControl(layout.ratioSwitch, layout.ratioButtons, layout.ratioLabels,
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

    pGraphics->AttachControl(new IVTabSwitchControl(layout.revisionSwitch, kParamRevision,
      {"REV E", "REV A"}, "", osStyle, EVShape::Rectangle, EDirection::Horizontal));

    pGraphics->AttachControl(new IVTabSwitchControl(layout.colorSwitch, kParamColorBox,
      {"OFF", "ON"}, "", osStyle, EVShape::Rectangle, EDirection::Horizontal));

    pGraphics->AttachControl(new IVTabSwitchControl(layout.meterSwitch, kParamMeterMode,
      {"GR", "+8", "+4", "OFF"}, "", ratioStyle, EVShape::Rectangle, EDirection::Vertical));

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
      static_cast<RatioButtonControl*>(pControl)->SetAllButtonsIn(GetParam(kParamAllButtonsIn)->Bool());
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
  if (paramIdx != kParamAllButtonsIn)
    return;

  // UI 컨트롤 변경은 실시간 오디오 스레드에서 실행되면 안 된다.
  if (auto* pUI = GetUI())
  {
    if (auto* pControl = pUI->GetControlWithTag(kCtrlTagRatioSwitch))
      static_cast<RatioButtonControl*>(pControl)->SetAllButtonsIn(GetParam(kParamAllButtonsIn)->Bool());
  }
}

void Ee1176::OnIdle()
{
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
  mCompressor.process(outputs, static_cast<size_t>(numOutputs), static_cast<size_t>(nFrames));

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
  ISenderData<2> meterData(kCtrlTagGRMeter, {mCompressor.getGainReductionDb(), outputRmsDb});
  mMeterSender.PushData(meterData);
}
#endif
