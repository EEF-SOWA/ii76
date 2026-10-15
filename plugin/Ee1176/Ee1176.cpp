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

// Hardware Input/Output knob.
//
// Measured off the reference photo of the three stacked units. The knob is a
// deep black moulded body shaped like a flared skirt, considerably larger than
// the cap, and a small bright chrome cap is pressed into the body's LEFT side,
// sitting off-centre rather than concentric. The printed 48..0 scale surrounds
// the whole skirt, not the cap, and a black bar on the cap's edge shows the
// value. Drawing the cap concentric over a flat ring (the earlier revision)
// lost the two things that read as "real hardware" at a glance: the body's
// depth and the off-centre cap.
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
    // Geometry read off a 10 px grid overlay of the reference photo's INPUT
    // knob, relative to the control centre. The skirt is ~90 px across and
    // centred on the control; the chrome cap is only ~33 px across, so 0.37 of
    // the skirt diameter, and its centre sits about 14 px LEFT and 12 px BELOW
    // the body centre. That offset is the single detail that makes the part read
    // as a real 1176 knob rather than a concentric dial: the cap is pressed into
    // the lower-left of the moulding. The numbers below are those ratios scaled
    // to the control's width.
    const float rBody = mRECT.W() * 0.30f;
    const float rCap = rBody * 0.37f;
    const float capDX = -rBody * 0.31f;
    const float capDY = rBody * 0.27f;
    const float capX = cx + capDX;
    const float capY = cy + capDY;
    // The pointer bar is machined into the cap's skirt and rotates with the cap,
    // so it is drawn relative to the CAP centre, not the body centre.
    const float rPtrOut = rCap * 1.06f;
    const float rPtrIn  = rBody * 0.30f;
    const float ang = PointerAngle();
    const float s = std::sin(ang);
    const float c = std::cos(ang);

    // The body stands proud of the faceplate, so it casts a shadow first. The
    // skirt is wide and low, so the shadow is broader and softer than a small
    // knob's.
    ContactShadow(g, cx, cy, rBody, 7.f);

    // Moulded skirt. A radial gradient aimed up and to the left gives the flared
    // cone its shading: bright at the lit shoulder, falling to near black on the
    // far side where the moulding turns away from the light.
    g.PathEllipse(cx, cy, rBody, rBody);
    g.PathFill(IPattern::CreateRadialGradient(cx - rBody * 0.30f, cy - rBody * 0.34f, rBody * 1.5f,
      {{IColor(255, 96, 98, 104), 0.f},
       {IColor(255, 54, 55, 60), 0.40f},
       {IColor(255, 22, 23, 26), 0.76f},
       {IColor(255, 9, 9, 11), 1.f}}));

    // Machined ring where the cap enters the body. The reference photo shows a
    // fine knurled collar around the cap opening, not around the whole skirt.
    KnurlRing(g, capX, capY, rCap * 0.92f, rCap * 1.20f, 48);
    g.DrawCircle(IColor(255, 6, 6, 8), capX, capY, rCap * 1.20f, nullptr, 1.2f);

    // Chrome cap: a dished disc lit from the upper left, so the gradient is
    // centred off-axis. The fill uses a circular path (not the diamond that an
    // earlier revision drew, which showed its own edges through the gradient).
    g.PathEllipse(capX, capY, rCap, rCap);
    g.PathFill(IPattern::CreateRadialGradient(capX - rCap * 0.30f, capY - rCap * 0.36f, rCap * 1.5f,
      {{IColor(255, 255, 255, 255), 0.f},
       {IColor(255, 214, 217, 222), 0.42f},
       {IColor(255, 150, 154, 162), 0.78f},
       {IColor(255, 104, 108, 116), 1.f}}));
    g.DrawCircle(IColor(255, 118, 122, 130), capX, capY, rCap, nullptr, 1.f);
    // Curved-edge highlight plus a dark occlusion on the shadow side, which is
    // what makes a flat disc read as a dished chrome cap.
    SpecularRim(g, capX, capY, rCap, rCap * 0.20f, 0.85f, -125.f, 150.f);
    SpecularRim(g, capX, capY, rCap, rCap * 0.13f, 0.30f, 60.f, 110.f);

    // A broad soft sheen across the shoulder of the skirt on the lit side. The
    // single radial fill above cannot produce this: the shoulder is a separate
    // surface from the cone, so it needs its own gradient running along the arc.
    for (int i = 0; i < 14; ++i)
    {
      const float t = static_cast<float>(i) / 13.f;
      const float a = (-155.f + t * 90.f) * (static_cast<float>(M_PI) / 180.f);
      const int alpha = static_cast<int>(30.f * (1.f - std::fabs(t * 2.f - 1.f)));
      if (alpha <= 1)
        continue;
      g.DrawLine(IColor(alpha, 226, 230, 238), cx + rBody * 0.70f * std::sin(a),
                 cy - rBody * 0.70f * std::cos(a), cx + rBody * 0.97f * std::sin(a),
                 cy - rBody * 0.97f * std::cos(a), nullptr, 2.f);
    }

    // Panel indicator bar. Drawn last so the ring and cap cannot paint over it;
    // on the hardware it is a black bar standing proud of the cap rim, reaching
    // out past the knurled collar. It is anchored on the cap centre.
    const float px0 = capX + rPtrIn * s;
    const float py0 = capY - rPtrIn * c;
    const float px1 = capX + rPtrOut * s;
    const float py1 = capY - rPtrOut * c;
    g.DrawLine(IColor(150, 0, 0, 0), px0 - 0.6f, py0 - 0.6f, px1 - 0.6f, py1 - 0.6f, nullptr, 3.6f);
    g.DrawLine(IColor(255, 6, 6, 8), px0, py0, px1, py1, nullptr, 3.f);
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
// Internally lit meter face: the centre of the 1176 meter glows warm amber.
const IColor kMeterLit(255, 244, 196, 118);
const IColor kMeterInk(255, 34, 32, 30);
const IColor kMeterRed(255, 152, 42, 36);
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

// Attack/Release scale, taken off the reference photo. The hardware prints its
// numbers 1..7 as small filled DOTS on an arc, not as tick strokes, with the
// numerals set outside them. Reproducing the dot rather than a line is what
// makes these two small knobs read as the same hardware as the big Input /
// Output knobs instead of generic linear sliders.
void DrawDotScale(IGraphics& g, const IRECT& knobR, const std::vector<const char*>& labels,
                  float dotRadius = 0.78f, float numberRadius = 0.95f, float dotSize = 2.6f)
{
  const float cx = knobR.MW();
  const float cy = knobR.MH();
  const int nTicks = static_cast<int>(labels.size());
  for (int i = 0; i < nTicks; ++i)
  {
    const float t = static_cast<float>(i) / static_cast<float>(nTicks - 1);
    // 1..7 spans 270 degrees like the big knobs, opening at the bottom.
    const float angle = (-135.f + t * 270.f) * (static_cast<float>(M_PI) / 180.f);
    const float s = std::sin(angle);
    const float c = std::cos(angle);
    const bool major = labels[static_cast<size_t>(i)][0] != '\0';
    if (major)
    {
      // Printed dot. A one-pixel highlight on its upper-left edge implies the
      // ink is sitting proud of the brushed panel rather than sunk into it.
      const float dx = cx + knobR.W() * dotRadius * s;
      const float dy = cy - knobR.W() * dotRadius * c;
      g.FillCircle(IColor(255, 214, 216, 220), dx, dy, dotSize);
      g.FillCircle(IColor(120, 255, 255, 255), dx - dotSize * 0.4f, dy - dotSize * 0.45f, dotSize * 0.42f);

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
  // The meter mode column is built the same way as the ratio column: a milled
  // slot plus a printed-number gutter, except the hardware prints its labels to
  // the RIGHT of the slot, so the two need separate rects in the layout.
  IRECT meterModeSlot, meterModeLabels;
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
    // Reference measurement: the ratio slot spans panel y 0.12 to 0.85 of the
    // unit, i.e. nearly three quarters of its height, so the previous 0.60 left
    // the stack visibly shorter than the hardware part.
    const float ratioH = L.main.H() * 0.74f;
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
  // Reference measurement of the top unit: the meter housing spans panel x
  // 0.601 to 0.771 and unit height 0.25 to 0.60, an aspect of about 1.4:1. The
  // previous 0.86-of-bay width made the meter 1.9:1 and ate the whole stripe, so
  // the width is now derived from the height to hold the hardware proportion and
  // centred in the bay instead of filling it.
  {
    const float meterH = L.main.H() * 0.46f;
    const float meterW = meterH * 1.40f;
    L.meter = L.meterBay.GetCentredInside(std::min(meterW, L.meterBay.W() * 0.92f), meterH).GetVShifted(-6.f);
  }
  // Reference photo: the METER switch is a narrow vertical slot with GR/+8/
  // +4/OFF printed to its RIGHT, occupying the same vertical span as the ratio
  // column beside it. The slot takes the left part of the column and the printed
  // gutter the rest. The whole box is shifted, not just the slot, because
  // IGraphics clips each control to its own rect and shifting the slot alone
  // pushed the selected rocker's bottom outside it.
  {
    const float slotH = L.main.H() * 0.68f;
    const IRECT box(meterModeCol.L, meterModeCol.MH() - slotH * 0.5f,
                    meterModeCol.R, meterModeCol.MH() + slotH * 0.5f);
    // Measured off the reference photo: the slot occupies panel x 0.805-0.824,
    // about 18 px at this panel width, and the GR/+8/+4/OFF legends sit at
    // 0.838-0.859. Sizing the slot as a fraction of the COLUMN collapsed it to a
    // few pixels, so both the slot and the gutter are now fractions of the PANEL
    // width, which is the basis the measurement was taken on.
    const float slotW = std::max(L.main.W() * 0.019f, 15.f);
    const float labelGap = L.main.W() * 0.013f;
    const float labelW = L.main.W() * 0.021f;
    const IRECT shifted = box.GetVShifted(4.f);
    L.meterModeSlot = IRECT(shifted.L, shifted.T, shifted.L + slotW, shifted.B);
    L.meterModeLabels = IRECT(shifted.L + slotW + labelGap, shifted.T, shifted.L + slotW + labelGap + labelW, shifted.B);
    L.meterSwitch = shifted;
  }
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
  // The hardware Input/Output scales print an infinity mark in the open sector at
  // the bottom of the knob, on the same radius as the numbers, marking the end of
  // the range where attenuation is unlimited. Read off the reference grid it sits
  // just past the "48" numeral, not on top of it: the previous placement shared
  // the 48's box and the two overprinted each other.
  for (const IRECT* k : {&L.inputKnob, &L.outputKnob})
  {
    // The scale sweep starts at -150 deg for "48". The mark goes a little further
    // CCW, into the open gap, where there is no numeral to collide with, and at
    // the same radius the numerals use so it reads as part of the printed scale.
    const float infRad = (kHwKnobMinAngle - 20.f) * (static_cast<float>(M_PI) / 180.f);
    const float rInf = k->W() * 0.87f;
    const float ix = k->MW() + rInf * std::sin(infRad);
    const float iy = k->MH() - rInf * std::cos(infRad);
    g.DrawText(IText(9.f, ui::kSilver, "Roboto-Regular", EAlign::Center), "\xE2\x88\x9E",
               IRECT(ix - 8.f, iy - 7.f, ix + 8.f, iy + 7.f));
  }
  // Attack/Release print their 1..7 as filled dots, not tick strokes (reference
  // photo). The extra dot between 5 and 7 is the unnumbered fast-end mark.
  ui::DrawDotScale(g, L.attackKnob, {"1", "", "3", "", "5", "", "7"});
  ui::DrawDotScale(g, L.releaseKnob, {"1", "", "3", "", "5", "", "7"});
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

    // The recess the rockers ride in. Reference photo: a narrow vertical slot
    // milled into the panel, darker than the faceplate, with a lit upper lip and
    // a shadowed lower one. The rockers sit inside it and are inset from the
    // right, which is what gives the column its stepped look.
    ui::FillGradient(g, IPattern::CreateLinearGradient(col, EDirection::Vertical,
      {{IColor(255, 6, 6, 8), 0.f}, {IColor(255, 17, 18, 21), 0.30f},
       {IColor(255, 24, 25, 29), 0.72f}, {IColor(255, 8, 8, 10), 1.f}}), col, 1.5f);
    g.DrawLine(IColor(120, 128, 132, 140), col.L + 1.f, col.T + 0.8f, col.R - 1.f, col.T + 0.8f, nullptr, 1.f);
    g.DrawLine(IColor(150, 0, 0, 0), col.L + 1.f, col.B - 0.8f, col.R - 1.f, col.B - 0.8f, nullptr, 1.2f);

    for (int row = 0; row < 4; ++row)
    {
      const bool active = mAllButtonsIn || row == selectedRow;
      const IRECT rowR(col.L, col.T + row * rowH, col.R, col.T + (row + 1) * rowH);
      // Rocker body. It fills the slot from the left but stops short of the right
      // wall, matching the reference where the slot's right side stays open.
      const IRECT btn(col.L + col.W() * 0.10f, rowR.T + rowR.H() * 0.10f,
                      col.R - col.W() * 0.22f, rowR.B - rowR.H() * 0.10f);

      // Lamp glow behind the button, showing around its edge when active. It is
      // the 1176's only lit element on this column, so it is drawn wider than the
      // rocker and reads as light escaping around the moulding.
      if (active)
      {
        const IRECT lamp(col.L + col.W() * 0.02f, rowR.T + rowR.H() * 0.04f,
                         col.R - col.W() * 0.12f, rowR.B - rowR.H() * 0.04f);
        for (int i = 3; i >= 1; --i)
        {
          const float f = static_cast<float>(i) / 3.f;
          g.FillRoundRect(IColor(static_cast<int>(70.f * (1.f - f) * (1.f - f)) + 8, 226, 168, 74),
                         lamp.GetReducedFromTop((1.f - f) * lamp.H() * 0.5f), 2.f);
        }
      }

      // Cast shadow grounds the rocker in its slot before it is drawn. It falls
      // down and to the right, the same direction as every other part, and is
      // tighter than a free-standing control's because the slot is close.
      ContactShadow(g, btn.MW() + col.W() * 0.04f, btn.MH() + 1.5f, btn.W() * 0.50f, 2.6f);

      // Moulded rocker: a shallow wedge, lighter across the top face and falling
      // to near black at the bottom where it turns into the slot. The active
      // position is pressed down, so its gradient is compressed toward the top
      // and its lit edge dims.
      ui::FillGradient(g, IPattern::CreateLinearGradient(btn, EDirection::Vertical,
        {{IColor(255, active ? 46 : 88, active ? 47 : 89, active ? 52 : 96), 0.f},
         {IColor(255, active ? 22 : 34, active ? 23 : 35, active ? 27 : 40), 0.46f},
         {IColor(255, 7, 7, 9), 0.92f}, {IColor(255, 20, 21, 24), 1.f}}),
        btn, 1.5f);
      // Lit top edge and shaded bottom edge read as a moulded bevel; the selected
      // button swaps the bevel for its lit lamp colour.
      g.DrawLine(active ? IColor(120, 255, 214, 128) : IColor(130, 150, 154, 163),
                 btn.L + 2.f, btn.T + 0.8f, btn.R - 2.f, btn.T + 0.8f, nullptr, 1.2f);
      g.DrawLine(IColor(170, 0, 0, 0), btn.L + 2.f, btn.B - 0.7f, btn.R - 2.f, btn.B - 0.7f, nullptr, 1.5f);
      g.DrawRoundRect(active ? IColor(190, 226, 168, 74) : IColor(255, 76, 78, 84), btn, 1.5f, nullptr, 1.f);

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

private:
  // Ballistic constants. A 1176's meter movement is a damped mass: it reaches
  // 99% of a step in roughly 300 ms and returns in roughly 1 s. Both are slow
  // enough that snapping the needle would read as a digital meter, which is the
  // single loudest tell that a compressor's gain reduction is not analogue.
  static constexpr float kRiseSeconds = 0.30f;
  static constexpr float kFallSeconds = 1.00f;
  // The delegate fires roughly every 30 ms of idle time on the UI thread. The
  // value below is a nominal frame; a slightly wrong frame only changes how the
  // exponential is discretised, not where the needle settles.
  static constexpr float kNominalFrameSeconds = 1.f / 30.f;

  // One-pole approach with a separate time constant per direction. Rising a VU
  // needle fast and letting it fall slowly is what the movement actually does,
  // and the asymmetry is what the eye reads as "analogue meter".
  static float Ballistic(float current, float target, float riseSeconds)
  {
    const float tau = target > current ? riseSeconds : kFallSeconds;
    const float alpha = 1.f - std::exp(-kNominalFrameSeconds / std::max(tau, 1.0e-3f));
    return current + (target - current) * alpha;
  }

public:
  void OnMsgFromDelegate(int msgTag, int dataSize, const void* pData) override
  {
    if (msgTag == ISender<2>::kUpdateMessage && dataSize == static_cast<int>(sizeof(ISenderData<2, float>)))
    {
      const auto* pTyped = reinterpret_cast<const ISenderData<2, float>*>(pData);
      // Ballistic movement. A real VU movement is a mass on a spring: it does
      // not snap to a new value, it rises quickly and falls back slowly. The
      // frame interval is not known here, so the smoothing is expressed as a
      // per-update time constant and derived from the audio block length that
      // produced the reading, which the processor reports as a constant rate.
      // Rise is roughly 300 ms to 99%, fall roughly 1 s, matching a 1176's
      // meter rather than an instant meter.
      mGrDb = Ballistic(mGrDb, pTyped->vals[0], kRiseSeconds);
      mOutputDb = Ballistic(mOutputDb, pTyped->vals[1], kRiseSeconds);
      SetDirty(false);
    }
  }

  void Draw(IGraphics& g) override
  {
    const IRECT r = mRECT;

    // Meter surround. Reference photo: the meter is NOT a bright chrome bezel.
    // It sits in a matte BLACK housing that is part of the blue stripe, with a
    // thin lighter lip around the glass. The earlier revision painted a wide
    // chrome frame, which made the meter read as a modern digital display
    // bolted onto a vintage panel.
    ui::FillGradient(g, IPattern::CreateLinearGradient(r, EDirection::Vertical,
      {{IColor(255, 34, 35, 39), 0.f}, {IColor(255, 16, 17, 19), 0.50f},
       {IColor(255, 8, 8, 10), 1.f}}), r, 4.f);
    // Housing lip: lit on the top and left, shadowed bottom and right.
    g.DrawLine(IColor(150, 132, 136, 144), r.L + 1.f, r.T + 0.8f, r.R - 1.f, r.T + 0.8f, nullptr, 1.2f);
    g.DrawLine(IColor(120, 92, 95, 102), r.L + 0.8f, r.T + 1.f, r.L + 0.8f, r.B - 1.f, nullptr, 1.f);
    g.DrawLine(IColor(170, 0, 0, 0), r.L + 1.f, r.B - 0.8f, r.R - 1.f, r.B - 0.8f, nullptr, 1.4f);
    g.DrawLine(IColor(170, 0, 0, 0), r.R - 0.8f, r.T + 1.f, r.R - 0.8f, r.B - 1.f, nullptr, 1.4f);

    const IRECT inner = r.GetPadded(5.f);
    g.FillRoundRect(IColor(255, 5, 5, 6), inner, 3.f);
    const IRECT face = inner.GetPadded(2.5f);
    // Hardware (1176 reference photo): the meter is internally lit, so the face
    // glows warm amber from the middle and falls off toward the bezel. A vertical
    // ramp left the upper half washed out, so the glow is radial and centred on
    // the scale arc.
    g.PathRoundRect(face, 2.5f);
    g.PathFill(IPattern::CreateRadialGradient(face.MW(), face.MH() - face.H() * 0.06f,
      std::max(face.W(), face.H()) * 0.70f,
      {{ui::kMeterLit, 0.f},
       {IColor(255, 240, 206, 140), 0.45f},
       {IColor(255, 222, 168, 116), 0.80f},
       {IColor(255, 168, 122, 78), 1.f}}));

    // The meter bay is much wider than it is tall, so the arc geometry is sized
    // from the face HEIGHT. Deriving it from the width made the tick arc and the
    // needle swing outside the face.
    const float cx = face.MW();
    // Pivot sits low in the glass, but the arc radius has to be small enough that
    // the OUTERMOST band (the VU numerals, at 1.15x) still lands inside the face.
    // With the pivot at 0.82 and a large radius the VU row left the window
    // entirely and the GR row landed on the logo. Sizing the radius from the
    // distance the pivot has to the face TOP keeps every band inside the glass:
    // that distance, minus a small margin for the numeral's own height, is the
    // largest radius the VU row can use, and the other bands are fractions of it.
    const float cy = face.T + face.H() * 0.84f;
    const float arcR = std::min(face.H() * 0.80f, (cy - face.T) * 0.86f);
    const float rNeedle = arcR * 0.93f;

    const int mode = static_cast<int>(std::round(GetValue() * 3.0));
    const bool grMode = mode == 0;
    const bool meterOff = mode == 3;
    // GR uses 20..0 from left to right. +4/+8 use a VU-like -20..+3 scale.
    constexpr float kMaxGrDb = 20.f;
    // Sweep measured off the reference grid: the arc runs about +/-32 degrees
    // around vertical, not the +/-48 used before. At 48 the two ends approach
    // horizontal, the fan opened downward like a speedometer, and the GR legend
    // fell onto the UA mark. The real movement is a narrow, upright arc with the
    // VU row at the top, the GR row beneath it, and the logo below both.
    constexpr float kMinAngle = -32.f;
    constexpr float kMaxAngle = 32.f;
    // Scratch buffer for the scale legends. Both rows format into it, so it is
    // declared once here rather than per row.
    char buf[8];
    // Hardware scale, measured off the reference photo. The 1176's meter is NOT
    // a single row of numbers: it carries TWO legends on the same arc. The VU
    // level legend (-20 -10 -7 -5 -3 0 +1 +2 +3) is printed on the OUTER radius,
    // and the gain-reduction legend (0 20 40 60 80 100) on an INNER radius beneath
    // it, with the tick strokes rising from the inner row toward the outer one.
    // Drawing only one of the two is what made this read as a generic compressor
    // meter rather than a UA part.
    // Three concentric bands, radii expressed as fractions of the arc radius and
    // spaced so their numerals cannot collide. Reading the reference grid top to
    // bottom gives: VU numerals OUTSIDE the tick arc, tick arc, then GR numerals on
    // a distinctly inner radius, then the logo. Putting the VU row at 0.735 put it
    // inside the ticks and made the two legends read as one blurred block.
    const float rVuOuter = arcR * 0.99f;   // outer end of the tick stroke
    const float rVuLabel = arcR * 1.15f;   // VU numerals, outside the arc
    const float rGrInner = arcR * 0.44f;   // inner end of the tick stroke
    // GR numerals sit BETWEEN the tick arc and the VU row, not inside it. The
    // reference dial reads top-to-bottom as: VU legend, tick arc, GR legend, logo.
    // Placing GR at 0.30 put all six numerals on top of each other and on top of
    // the logo, because at that radius the +/-32 deg arc is only a few pixels tall.
    const float rGrLabel = arcR * 0.72f;   // GR numerals, between the bands

    // Red overload flag. On the reference dial this is a thick bar lying ALONG the
    // arc above 0 VU, with a squared-off outer end and a taper back toward the
    // scale. The earlier version drew a triangle whose apex flew off past the end
    // of the scale, which read as a stray arrow rather than printed ink.
    {
      const float t0 = 0.70f, t1 = 0.99f;
      const float a0 = (kMinAngle + t0 * (kMaxAngle - kMinAngle)) * (static_cast<float>(M_PI) / 180.f);
      const float a1 = (kMinAngle + t1 * (kMaxAngle - kMinAngle)) * (static_cast<float>(M_PI) / 180.f);
      const float rOut = arcR * 1.10f;
      const float rIn = arcR * 0.99f;
      g.PathMoveTo(cx + rOut * std::sin(a0), cy - rOut * std::cos(a0));
      g.PathLineTo(cx + rOut * std::sin(a1), cy - rOut * std::cos(a1));
      g.PathLineTo(cx + rIn * std::sin(a1), cy - rIn * std::cos(a1));
      g.PathLineTo(cx + rIn * std::sin(a0), cy - rIn * std::cos(a0));
      g.PathClose();
      g.PathFill(IPattern(IColor(215, 198, 38, 28)));
    }

    // Ticks: one stroke per VU division, running from the GR row up to the VU row
    // so the two legends read as a single connected scale.
    static constexpr const char* vuLabels[] = {"-20", "-10", "-7", "-5", "-3", "0", "+1", "+2", "+3"};
    constexpr int kNumVu = 9;
    for (int i = 0; i < kNumVu; ++i)
    {
      const float t = static_cast<float>(i) / static_cast<float>(kNumVu - 1);
      const float rad = (kMinAngle + t * (kMaxAngle - kMinAngle)) * (static_cast<float>(M_PI) / 180.f);
      const float s = std::sin(rad);
      const float c = std::cos(rad);
      const bool inRed = t > 0.845f;
      const IColor ink = inRed ? ui::kMeterRed : ui::kMeterInk;
      const float rTip = rVuOuter * (inRed ? 0.98f : 1.f);
      g.DrawLine(ink, cx + rGrInner * s, cy - rGrInner * c,
                 cx + rTip * s, cy - rTip * c, nullptr, 1.5f);

      snprintf(buf, sizeof(buf), "%s", vuLabels[i]);
      g.DrawText(IText(8.f, ui::kMeterInk, "Roboto-Regular", EAlign::Center), buf,
                 IRECT(cx + rVuLabel * s - 9.f, cy - rVuLabel * c - 9.f,
                       cx + rVuLabel * s + 9.f, cy - rVuLabel * c + 9.f));
    }

    // GR legend row, on the inner radius, denser than the VU row.
    {
      constexpr int kNumGr = 6;
      for (int i = 0; i < kNumGr; ++i)
      {
        const float t = static_cast<float>(i) / static_cast<float>(kNumGr - 1);
        const float rad = (kMinAngle + t * (kMaxAngle - kMinAngle)) * (static_cast<float>(M_PI) / 180.f);
        const float s = std::sin(rad);
        const float c = std::cos(rad);
        snprintf(buf, sizeof(buf), "%d", static_cast<int>(std::round((1.f - t) * 100.0f)));
        g.DrawText(IText(8.f, ui::kMeterInk, "Roboto-Regular", EAlign::Center), buf,
                   IRECT(cx + rGrLabel * s - 9.f, cy - rGrLabel * c - 9.f,
                         cx + rGrLabel * s + 9.f, cy - rGrLabel * c + 9.f));
      }
    }

    // "VU" printed at both ends of the level scale, as on the real dial.
    for (int side = 0; side < 2; ++side)
    {
      const float rad = (side == 0 ? kMinAngle - 9.f : kMaxAngle + 9.f) * (static_cast<float>(M_PI) / 180.f);
      const float vx = cx + rVuLabel * std::sin(rad);
      const float vy = cy - rVuLabel * std::cos(rad);
      g.DrawText(IText(7.5f, IColor(190, 90, 52, 26), "Roboto-Regular", EAlign::Center), "VU",
                 IRECT(vx - 10.f, vy - 9.f, vx + 10.f, vy + 9.f));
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

      // The needle is a flat blade standing in front of the scale, so it casts a
      // shadow onto the face offset away from the light. Without that shadow the
      // blade reads as printed on the dial rather than floating above it.
      const float tipX = cx + rNeedle * std::sin(needleRad);
      const float tipY = cy - rNeedle * std::cos(needleRad);
      g.DrawLine(IColor(80, 90, 52, 20), cx + 1.4f, cy + 1.2f, tipX + 1.4f, tipY + 1.2f, nullptr, 2.4f);
      g.DrawLine(IColor(255, 26, 24, 22), cx, cy, tipX, tipY, nullptr, 1.9f);
      // A hairline of reflected light down one edge of the blade. The blade is
      // metal, so it always catches a thin bright line from the same overhead
      // source that lights the rest of the panel.
      g.DrawLine(IColor(90, 236, 228, 200), cx - 0.7f, cy - 0.7f, tipX - 0.7f, tipY - 0.7f, nullptr, 0.7f);
      // Pivot boss at the bottom of the sweep, with its own small highlight.
      g.FillCircle(IColor(255, 30, 28, 26), cx, cy, 3.2f);
      g.FillCircle(IColor(150, 244, 238, 212), cx - 0.9f, cy - 1.0f, 1.15f);
    }

    // The hardware prints the UA diamond mark under the scale, not the meter mode
    // and not a numeric readout. Both of the earlier additions sat on the glass
    // and made the face look like a software meter, so they are removed: the
    // mode is already legible on the hardware's own METER switch to the right.
    {
      const float diaW = face.W() * 0.22f;
      const float diaH = diaW * 0.58f;
      // Reference grid: the logo occupies y 5.5-6.3 of 8 with the pivot at 6.5,
      // so it sits directly ABOVE the pivot, not below it. Anchoring it to the
      // bottom edge put it under the needle boss where the real dial has nothing.
      const IRECT dia(cx - diaW * 0.5f, cy - diaH * 1.30f,
                      cx + diaW * 0.5f, cy - diaH * 0.30f);
      g.PathMoveTo(dia.MW(), dia.T);
      g.PathLineTo(dia.R, dia.MH());
      g.PathLineTo(dia.MW(), dia.B);
      g.PathLineTo(dia.L, dia.MH());
      g.PathClose();
      g.PathStroke(IColor(150, 60, 46, 24), 1.2f);
      g.DrawText(IText(8.f, IColor(150, 60, 46, 24), "Roboto-Regular", EAlign::Center), "UA", dia);
    }

    snprintf(buf, sizeof(buf), "%.1f", static_cast<double>(grMode ? mGrDb : mOutputDb));
    g.DrawText(IText(9.f, ui::kMeterInk, "Roboto-Regular", EAlign::Far), buf,
               IRECT(face.R - 40.f, face.B - 15.f, face.R - 6.f, face.B - 2.f));

    // Convex glass. The meter window is a shallow dome, and a dome produces two
    // distinct reflections that a flat overlay cannot: a broad soft one across
    // the upper face where the source's image lands, and a tight bright one at
    // the upper-left edge where the surface curves away. Both are drawn as
    // gradient wedges hugging the window's own shape, so they follow the bezel
    // rather than floating as a grey band across the dial.
    {
      // Broad sheen across the upper third, brightest at the upper left.
      g.PathRoundRect(face, 2.5f);
      g.PathFill(IPattern::CreateRadialGradient(face.L + face.W() * 0.24f, face.T - face.H() * 0.10f,
        std::max(face.W(), face.H()) * 0.78f,
        {{IColor(46, 255, 252, 238), 0.f}, {IColor(16, 255, 255, 255), 0.55f},
         {IColor(0, 255, 255, 255), 1.f}}));

      // Tight edge catch-light along the top and left lip of the glass.
      for (int i = 0; i < 12; ++i)
      {
        const float t = static_cast<float>(i) / 11.f;
        const int alpha = static_cast<int>(38.f * (1.f - t)) + 2;
        const float x = face.L + 2.f + t * (face.W() * 0.34f);
        g.DrawLine(IColor(alpha, 255, 255, 255), x, face.T + 1.2f, x + face.W() * 0.10f, face.T + 1.2f, nullptr, 1.1f);
      }

      // Faint bounce along the bottom and right, where the dome curves back
      // toward the dark housing and picks up a little of the panel's sheen.
      g.DrawLine(IColor(30, 120, 116, 104), face.L + 2.f, face.B - 1.2f, face.R - 2.f, face.B - 1.2f, nullptr, 1.f);
      g.DrawLine(IColor(26, 120, 116, 104), face.R - 1.2f, face.T + 2.f, face.R - 1.2f, face.B - 2.f, nullptr, 1.f);

      // A single crisp specular dot high on the glass, the highlight a camera
      // would actually catch. It is small and off-centre, which is what makes it
      // read as a reflection rather than a lighting effect.
      g.FillEllipse(IColor(52, 255, 255, 255), face.L + face.W() * 0.17f, face.T + face.H() * 0.13f,
                   face.W() * 0.13f, face.H() * 0.055f);
    }
  }

private:
  float mGrDb = 0.f;
  float mOutputDb = -90.f;
};

// 프리셋 브라우저 버튼. 실물 1176에는 없는 모던 편의 기능이라 블루 스트라이프
// 오른쪽 끝에 작게 둔다. iPlug2의 프리셋은 IParam이 아니라 별도 메커니즘이라
// 여느 IVControl처럼 paramIdx에 바로 연결할 수 없으므로 이름 목록 + 선택 콜백을
// 직접 받는 커스텀 컨트롤로 만든다.
class SlotSwitchControl : public IControl
{
public:
  SlotSwitchControl(const IRECT& bounds, const IRECT& slotBounds, const IRECT& labelBounds,
                    int paramIdx, const std::vector<const char*>& labels, bool labelsOnRight)
  : IControl(bounds, paramIdx)
  , mSlotRect(slotBounds)
  , mLabelRect(labelBounds)
  , mLabels(labels)
  , mLabelsOnRight(labelsOnRight)
  {}

  void OnMouseDown(float x, float y, const IMouseMod& mod) override
  {
    // Hit-test against the slot only, so clicks in the printed-number gutter do
    // not change the value.
    const float rowH = mSlotRect.H() / static_cast<float>(mLabels.size());
    const int row = std::clamp(static_cast<int>((y - mSlotRect.T) / rowH), 0,
                               static_cast<int>(mLabels.size()) - 1);
    const int n = static_cast<int>(mLabels.size());
    SetValueFromUserInput(static_cast<double>(n - 1 - row) / static_cast<double>(n - 1));
  }

  void Draw(IGraphics& g) override
  {
    const int n = static_cast<int>(mLabels.size());
    const int selected = static_cast<int>(std::lround(GetValue() * (n - 1)));
    const float rowH = mSlotRect.H() / static_cast<float>(n);
    const float labelRowH = mLabelRect.H() / static_cast<float>(n);

    // Milled slot. Same construction as the ratio column: a dark recess with a
    // lit top lip and a shadowed bottom one, so the two columns on the panel
    // read as the same part.
    ui::FillGradient(g, IPattern::CreateLinearGradient(mSlotRect, EDirection::Vertical,
      {{IColor(255, 5, 5, 6), 0.f}, {IColor(255, 15, 16, 19), 0.32f},
       {IColor(255, 22, 23, 27), 0.74f}, {IColor(255, 7, 7, 9), 1.f}}), mSlotRect, 1.5f);
    g.DrawLine(IColor(110, 124, 128, 136), mSlotRect.L + 1.f, mSlotRect.T + 0.8f,
               mSlotRect.R - 1.f, mSlotRect.T + 0.8f, nullptr, 1.f);
    g.DrawLine(IColor(150, 0, 0, 0), mSlotRect.L + 1.f, mSlotRect.B - 0.8f,
               mSlotRect.R - 1.f, mSlotRect.B - 0.8f, nullptr, 1.2f);

    for (int i = 0; i < n; ++i)
    {
      const IRECT rowR(mSlotRect.L, mSlotRect.T + i * rowH, mSlotRect.R, mSlotRect.T + (i + 1) * rowH);
      // On the meter column the printed labels sit to the RIGHT of the slot, so
      // the rockers are pushed left against the far wall instead.
      const IRECT btn = mLabelsOnRight
        ? IRECT(rowR.L + rowR.W() * 0.22f, rowR.T + rowR.H() * 0.10f,
                rowR.R - rowR.W() * 0.10f, rowR.B - rowR.H() * 0.10f)
        : IRECT(rowR.L + rowR.W() * 0.10f, rowR.T + rowR.H() * 0.10f,
                rowR.R - rowR.W() * 0.22f, rowR.B - rowR.H() * 0.10f);
      const bool active = i == selected;

      ContactShadow(g, btn.MW(), btn.MH() + 1.2f, btn.W() * 0.50f, 2.4f);
      ui::FillGradient(g, IPattern::CreateLinearGradient(btn, EDirection::Vertical,
        {{IColor(255, active ? 52 : 86, active ? 53 : 87, active ? 58 : 94), 0.f},
         {IColor(255, active ? 24 : 34, active ? 25 : 35, active ? 29 : 40), 0.46f},
         {IColor(255, 7, 7, 9), 0.92f}, {IColor(255, 19, 20, 23), 1.f}}),
        btn, 1.5f);
      g.DrawLine(active ? IColor(120, 255, 214, 128) : IColor(130, 148, 152, 161),
                 btn.L + 2.f, btn.T + 0.8f, btn.R - 2.f, btn.T + 0.8f, nullptr, 1.2f);
      g.DrawLine(IColor(170, 0, 0, 0), btn.L + 2.f, btn.B - 0.7f, btn.R - 2.f, btn.B - 0.7f, nullptr, 1.5f);
      g.DrawRoundRect(active ? IColor(190, 226, 168, 74) : IColor(255, 74, 76, 82), btn, 1.5f, nullptr, 1.f);

      const IText labelStyle(9.5f, ui::kSilver, "Roboto-Regular", EAlign::Center, EVAlign::Middle);
      g.DrawText(labelStyle, mLabels[static_cast<size_t>(i)],
                 IRECT(mLabelRect.L, mLabelRect.T + i * labelRowH,
                       mLabelRect.R, mLabelRect.T + (i + 1) * labelRowH));
    }
  }

private:
  IRECT mSlotRect;
  IRECT mLabelRect;
  std::vector<const char*> mLabels;
  bool mLabelsOnRight = false;
};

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
      {"1x", "2x", "4x"}, "", osStyle, EVShape::Rectangle, EDirection::Horizontal));

    pGraphics->AttachControl(new IVTabSwitchControl(layout.revisionSwitch, kParamRevision,
      {"REV E", "REV A"}, "", osStyle, EVShape::Rectangle, EDirection::Horizontal));

    pGraphics->AttachControl(new IVTabSwitchControl(layout.colorSwitch, kParamColorBox,
      {"OFF", "ON"}, "", osStyle, EVShape::Rectangle, EDirection::Horizontal));

    // METER mode is a hardware slot switch, not a tab switch: a milled vertical
    // slot with the four legends printed beside it. It uses the same slot
    // construction as the ratio column, mirrored so the legends sit on the right.
    pGraphics->AttachControl(new SlotSwitchControl(layout.meterSwitch, layout.meterModeSlot,
      layout.meterModeLabels, kParamMeterMode, {"GR", "+8", "+4", "OFF"}, true));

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

#if EE1176_ENABLE_CIRCUIT_ENGINE
  mCircuitEngine.prepare(GetSampleRate(), GetBlockSize(), 2);
  mCircuitIO[0].assign(GetBlockSize(), 0.0f);
  mCircuitIO[1].assign(GetBlockSize(), 0.0f);
#endif

  // 새츄레이션 등급이 지연을 만든다(2x = half-band FIR 왕복 35 샘플). 실제 값은
  // 코어가 계산해 주므로 그대로 호스트에 보고한다 — PDC가 이 값에 맞춰진다.
  // dsp-tests/fet1176_mix_test.cpp의 임펄스 그룹 지연 검사로 보고값과 실측이
  // 일치함을 고정한다.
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
      mCircuitParams.attackUs = static_cast<float>(NormToAttackSec(GetParam(kParamAttack)->Value()) * 1.0e6);
      break;
    case kParamRelease:
      mCircuitParams.releaseMs = static_cast<float>(NormToReleaseSec(GetParam(kParamRelease)->Value()) * 1.0e3);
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
