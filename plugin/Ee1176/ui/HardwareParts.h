#pragma once

/*
============================================================================
 EE-1176 hardware parts — the interactive controls, drawn entirely from the
 design system in ui/DesignSystem.h and the face geometry in ui/PanelFace.h.

 Every control here keeps the interaction contract of the build it replaces:
 wheel adjustment, Shift for fine control, double-click to default, and the
 same parameter indices. Only the rendering changed.
============================================================================
*/

#include "ui/DesignSystem.h"
#include "ui/PanelFace.h"

namespace eon {
namespace ds {

// ---------------------------------------------------------------------------
// Knob interaction base. Inherits IKnobControlBase so the framework's
// standard knob behaviour (wheel, Shift-fine, cursor hiding, gearing) is
// preserved; an earlier revision hand-rolled the drag maths and silently
// dropped all of it.
// ---------------------------------------------------------------------------
class KnobDragBase : public IKnobControlBase
{
public:
  KnobDragBase(const IRECT& bounds, int paramIdx)
  : IKnobControlBase(bounds, paramIdx, EDirection::Vertical, DEFAULT_GEARING)
  {}

protected:
  void OnMouseDblClick(float x, float y, const IMouseMod& mod) override
  {
    SetValueToDefault(GetValIdxForPos(x, y));
  }

  virtual float PointerAngle() const
  {
    return knob::AngleFromNorm(static_cast<float>(Clip(GetValue(), 0.0, 1.0)));
  }
};

// ---------------------------------------------------------------------------
// The polished-aluminium dome knob. One control serves both sizes: Input and
// Output are the large domes, Attack and Release the small ones, exactly as
// on the hardware. Input/Output additionally map their printed ATTENUATION
// scale (48 down to 0) against the GAIN parameter.
// ---------------------------------------------------------------------------
class DomeKnobControl : public KnobDragBase
{
public:
  DomeKnobControl(const IRECT& bounds, int paramIdx, bool attenuationMap, bool small)
  : KnobDragBase(bounds, paramIdx), mAttenuationMap(attenuationMap), mSmall(small)
  {}

  float PointerAngle() const override
  {
    if (!mAttenuationMap)
      return KnobDragBase::PointerAngle();

    // The printed Input/Output scale is ATTENUATION (48 at the CCW end down
    // to 0 at the CW end) while the parameter is GAIN, so the two run in
    // opposite directions: attenuation = 20 - gain.
    const IParam* pParam = GetParam();
    const float gainDb = pParam ? -20.0f + static_cast<float>(pParam->GetNormalized()) * 60.0f : 0.0f;
    const float attenuation = Clip(20.0f - gainDb, 0.0f, 48.0f);
    return knob::AngleFromNorm((48.0f - attenuation) / 48.0f);
  }

  void OnMouseOver(float x, float y, const IMouseMod& mod) override
  {
    KnobDragBase::OnMouseOver(x, y, mod);
    if (!mHover)
    {
      mHover = true;
      SetDirty(false);
    }
    if (GetUI())
      GetUI()->SetMouseCursor(ECursor::SIZENS);
  }

  void OnMouseOut() override
  {
    KnobDragBase::OnMouseOut();
    if (mHover)
    {
      mHover = false;
      SetDirty(false);
    }
    if (GetUI())
      GetUI()->SetMouseCursor();
  }

  void Draw(IGraphics& g) override
  {
    // The dome body never changes with the value, so it is cached into a
    // layer and only the engraved pointer is drawn live while dragging.
    if (!g.CheckLayer(mBody))
    {
      g.StartLayer(this, mRECT);
      DrawDomeKnobBody(g, mRECT, mSmall);
      mBody = g.EndLayer();
    }
    g.DrawLayer(mBody);
    DrawDomeKnobPointer(g, mRECT, PointerAngle(), mSmall, mHover);
  }

private:
  bool mAttenuationMap;
  bool mSmall;
  bool mHover = false;
  ILayerPtr mBody;
};

// ---------------------------------------------------------------------------
// Compact live readout, styled as a small ink stamp under the printed scale.
// ---------------------------------------------------------------------------
enum class EKnobReadoutKind
{
  Gain,
  Attack,
  Release,
  MixPercent,
  HeadroomDb,
  TiltPercent
};

class KnobValueReadoutControl : public IControl
{
public:
  KnobValueReadoutControl(const IRECT& bounds, const IRECT& textBounds, int paramIdx,
                          EKnobReadoutKind kind, EAlign align = EAlign::Center)
  : IControl(bounds, paramIdx), mTextBounds(textBounds), mKind(kind), mAlign(align)
  {
    mIgnoreMouse = true;
  }

  void Draw(IGraphics& g) override
  {
    using namespace color;
    using namespace type;
    const IParam* pParam = GetParam();
    if (!pParam)
      return;

    char value[32] = {};
    IColor fg = kLampAmber;
    switch (mKind)
    {
      case EKnobReadoutKind::Gain:
      {
        WDL_String display;
        pParam->GetDisplayWithLabel(display);
        std::snprintf(value, sizeof(value), "%s", display.Get());
        break;
      }
      case EKnobReadoutKind::Attack:
      {
        const double us = time::NormToAttackSec(pParam->GetNormalized()) * 1000000.0;
        std::snprintf(value, sizeof(value), "%.0f us", us);
        break;
      }
      case EKnobReadoutKind::Release:
      {
        const double ms = time::NormToReleaseSec(pParam->GetNormalized()) * 1000.0;
        if (ms >= 1000.0)
          std::snprintf(value, sizeof(value), "%.2f s", ms / 1000.0);
        else
          std::snprintf(value, sizeof(value), "%.0f ms", ms);
        break;
      }
      case EKnobReadoutKind::MixPercent:
      {
        const double pct = pParam->Value();
        if (pct < 0.5)
        {
          std::snprintf(value, sizeof(value), "BYP");
          fg = kInkDim;
        }
        else
        {
          std::snprintf(value, sizeof(value), "%.0f%%", pct);
        }
        break;
      }
      case EKnobReadoutKind::HeadroomDb:
      {
        const double db = -12.0 + pParam->GetNormalized() * 24.0;
        std::snprintf(value, sizeof(value), "%+.1f dB", db);
        break;
      }
      case EKnobReadoutKind::TiltPercent:
      {
        const double pct = pParam->GetNormalized() * 100.0;
        std::snprintf(value, sizeof(value), "%.0f%%", pct);
        break;
      }
    }

    g.DrawText(IText(kReadout, fg, kReadoutFace, mAlign, EVAlign::Middle), value, mTextBounds);
  }

private:
  IRECT mTextBounds;
  EKnobReadoutKind mKind;
  EAlign mAlign;
};

// ---------------------------------------------------------------------------
// Ratio selector: a column of four rockers in a milled slot, printed numbers
// to the LEFT, active position shown by its lamp — the hardware mechanism.
// Hardware order is 20/12/8/4 top to bottom; the stable parameter order is
// 4/8/12/20, mapped here without changing parameter IDs.
// ---------------------------------------------------------------------------
class RatioButtonControl : public IControl
{
public:
  RatioButtonControl(const IRECT& bounds, const IRECT& buttonBounds, const IRECT& labelBounds,
                     int paramIdx, std::function<void(bool)> onAllButtonsChanged)
  : IControl(bounds, paramIdx)
  , mButtonRect(buttonBounds)
  , mLabelRect(labelBounds)
  , mAllRect(buttonBounds.L, buttonBounds.B + 8.f, buttonBounds.R, buttonBounds.B + 32.f)
  , mOnAllButtonsChanged(std::move(onAllButtonsChanged))
  {}

  void OnMouseDown(float x, float y, const IMouseMod& mod) override
  {
    const bool allHit = AllHit(x, y);
    if (mod.S || allHit)
    {
      mAllButtonsIn = !mAllButtonsIn;
      if (mOnAllButtonsChanged)
        mOnAllButtonsChanged(mAllButtonsIn);
      SetDirty(false);
      return;
    }

    if (y < mButtonRect.T || y > mButtonRect.B ||
        x < mLabelRect.L || x > mButtonRect.R)
      return;

    const int row = std::clamp(static_cast<int>((y - mButtonRect.T) / (mButtonRect.H() / 4.f)), 0, 3);
    const int paramIndex = 3 - row;
    SetValueFromUserInput(static_cast<double>(paramIndex) / 3.0);
  }

  void OnMouseOver(float x, float y, const IMouseMod& mod) override
  {
    IControl::OnMouseOver(x, y, mod);
    const bool overAll = AllHit(x, y);
    int overRow = -1;
    if (!overAll && y >= mButtonRect.T && y <= mButtonRect.B &&
        x >= mLabelRect.L && x <= mButtonRect.R)
    {
      overRow = std::clamp(static_cast<int>((y - mButtonRect.T) / (mButtonRect.H() / 4.f)), 0, 3);
    }
    if (overAll != mAllHover || overRow != mHoverRow)
    {
      mAllHover = overAll;
      mHoverRow = overRow;
      SetDirty(false);
    }
    if (GetUI())
      GetUI()->SetMouseCursor((overAll || overRow >= 0) ? ECursor::HAND : ECursor::ARROW);
  }

  void OnMouseOut() override
  {
    IControl::OnMouseOut();
    if (mAllHover || mHoverRow >= 0)
    {
      mAllHover = false;
      mHoverRow = -1;
      SetDirty(false);
    }
    if (GetUI())
      GetUI()->SetMouseCursor();
  }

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
    DrawRatio(g);
  }

private:
  void DrawRatio(IGraphics& g)
  {
    using namespace color;
    using namespace mat;
    using namespace type;
    static constexpr const char* labels[] = {"20", "12", "8", "4"};
    const int selectedParam = static_cast<int>(std::round(GetValue() * 3.0));
    const int selectedRow = 3 - selectedParam;
    const float rowH = mButtonRect.H() / 4.f;
    const float labelRowH = mLabelRect.H() / 4.f;
    const IRECT col = mButtonRect;

    // The milled recess the rockers ride in.
    FillGradient(g, IPattern::CreateLinearGradient(col, EDirection::Vertical,
      {{IColor(255, 6, 6, 8), 0.f}, {IColor(255, 17, 18, 21), 0.30f},
       {IColor(255, 24, 25, 29), 0.72f}, {IColor(255, 8, 8, 10), 1.f}}), col, 1.5f);
    g.DrawLine(IColor(120, 128, 132, 140), col.L + 1.f, col.T + 0.8f, col.R - 1.f, col.T + 0.8f, nullptr, 1.f);
    g.DrawLine(IColor(150, 0, 0, 0), col.L + 1.f, col.B - 0.8f, col.R - 1.f, col.B - 0.8f, nullptr, 1.2f);

    for (int row = 0; row < 4; ++row)
    {
      const bool active = mAllButtonsIn || row == selectedRow;
      const IRECT rowR(col.L, col.T + row * rowH, col.R, col.T + (row + 1) * rowH);
      const IRECT btn(col.L + col.W() * 0.10f, rowR.T + rowR.H() * 0.10f,
                      col.R - col.W() * 0.22f, rowR.B - rowR.H() * 0.10f);

      if (active)
      {
        const IRECT lamp(col.L + col.W() * 0.02f, rowR.T + rowR.H() * 0.04f,
                         col.R - col.W() * 0.12f, rowR.B - rowR.H() * 0.04f);
        for (int i = 3; i >= 1; --i)
        {
          const float f = static_cast<float>(i) / 3.f;
          g.FillRoundRect(IColor(static_cast<int>(70.f * (1.f - f) * (1.f - f)) + 8, kLampAmber.R, kLampAmber.G, kLampAmber.B),
                          lamp.GetReducedFromTop((1.f - f) * lamp.H() * 0.5f), 2.f);
        }
      }

      ContactShadow(g, btn.MW() + col.W() * 0.04f, btn.MH() + 1.5f, btn.W() * 0.50f, 2.6f);

      FillGradient(g, IPattern::CreateLinearGradient(btn, EDirection::Vertical,
        {{IColor(255, active ? 46 : 88, active ? 47 : 89, active ? 52 : 96), 0.f},
         {IColor(255, active ? 22 : 34, active ? 23 : 35, active ? 27 : 40), 0.46f},
         {IColor(255, 7, 7, 9), 0.92f}, {IColor(255, 20, 21, 24), 1.f}}),
        btn, 1.5f);
      g.DrawLine(active ? IColor(120, kLampAmber.R, kLampAmber.G, kLampAmber.B) : IColor(130, 150, 154, 163),
                 btn.L + 2.f, btn.T + 0.8f, btn.R - 2.f, btn.T + 0.8f, nullptr, 1.2f);
      g.DrawLine(IColor(170, 0, 0, 0), btn.L + 2.f, btn.B - 0.7f, btn.R - 2.f, btn.B - 0.7f, nullptr, 1.5f);
      g.DrawRoundRect(active ? IColor(200, kLampAmber.R, kLampAmber.G, kLampAmber.B)
                             : (row == mHoverRow ? IColor(190, kInk.R, kInk.G, kInk.B) : IColor(255, 76, 78, 84)),
                      btn, 1.5f, nullptr, 1.f);

      SilkscreenText(g, IText(kSection, active ? kInk : kInkDim, kPanelBold, EAlign::Center, EVAlign::Middle), labels[row],
                     IRECT(mLabelRect.L, mLabelRect.T + row * labelRowH,
                           mLabelRect.R, mLabelRect.T + (row + 1) * labelRowH));
    }

    // The All-Buttons-In plate — the mode is a permanent labelled button, not
    // a hidden Shift-click.
    const IColor plateFill = mAllButtonsIn ? IColor(240, kLampAmber.R, kLampAmber.G, kLampAmber.B)
                                           : (mAllHover ? IColor(225, 44, 46, 52) : IColor(210, 14, 15, 18));
    g.FillRoundRect(plateFill, mAllRect, 2.5f);
    g.DrawRoundRect(mAllButtonsIn ? IColor(255, 244, 196, 118)
                                  : (mAllHover ? IColor(230, kInk.R, kInk.G, kInk.B) : IColor(200, 92, 94, 100)),
                    mAllRect, 2.5f, nullptr, 1.f);
    g.DrawText(IText(kScaleNum, mAllButtonsIn ? IColor(255, 22, 18, 10)
                                              : (mAllHover ? kInk : kInkDim),
                    kPanelBold, EAlign::Center, EVAlign::Middle),
               "ALL IN", mAllRect);
  }

private:
  bool AllHit(float x, float y) const
  {
    return x >= mAllRect.L && x <= mAllRect.R && y >= mAllRect.T && y <= mAllRect.B;
  }

  IRECT mButtonRect;
  IRECT mLabelRect;
  IRECT mAllRect;
  bool mAllButtonsIn = false;
  bool mAllHover = false;
  int mHoverRow = -1;
  std::function<void(bool)> mOnAllButtonsChanged;
};

// ---------------------------------------------------------------------------
// The GR / VU meter. Geometry is measured off the reference dial (dual
// legend: VU level arc outside, gain-reduction arc inside, red overload bar,
// UA-style diamond above the pivot). The materials are the aged ones: yellowed
// cream stock, dust under glass, a damped needle that rises fast and falls
// slowly like a real movement.
// ---------------------------------------------------------------------------
// Piecewise-linear map from dB on the printed VU/GR scale {-20,-10,-7,-5,-3,0,+1,+2,+3}
// to normalized arc position t = i / 8.0f so needle and peak-hold align with every tick.
inline constexpr float VuScaleToFrac(float db)
{
  constexpr float kTicks[9] = {-20.f, -10.f, -7.f, -5.f, -3.f, 0.f, 1.f, 2.f, 3.f};
  if (db <= kTicks[0])
    return 0.f;
  if (db >= kTicks[8])
    return 1.f;
  for (int i = 0; i < 8; ++i)
  {
    if (db <= kTicks[i + 1])
    {
      const float local = (db - kTicks[i]) / (kTicks[i + 1] - kTicks[i]);
      return (static_cast<float>(i) + local) / 8.f;
    }
  }
  return 1.f;
}

static_assert(VuScaleToFrac(-20.f) == 0.f);
static_assert(VuScaleToFrac(-10.f) == 0.125f);
static_assert(VuScaleToFrac(-7.f) == 0.25f);
static_assert(VuScaleToFrac(-5.f) == 0.375f);
static_assert(VuScaleToFrac(-3.f) == 0.5f);
static_assert(VuScaleToFrac(0.f) == 0.625f);
static_assert(VuScaleToFrac(1.f) == 0.75f);
static_assert(VuScaleToFrac(2.f) == 0.875f);
static_assert(VuScaleToFrac(3.f) == 1.f);

class GRMeterControl : public IControl
{
public:
  explicit GRMeterControl(const IRECT& bounds, int meterModeParamIdx)
  : IControl(bounds, meterModeParamIdx)
  {
    mIgnoreMouse = true;
  }

  void OnMsgFromDelegate(int msgTag, int dataSize, const void* pData) override
  {
    if (msgTag == ISender<2>::kUpdateMessage && dataSize == static_cast<int>(sizeof(ISenderData<2, float>)))
    {
      const auto* pTyped = reinterpret_cast<const ISenderData<2, float>*>(pData);
      mGrDb = Ballistic(mGrDb, pTyped->vals[0], kRiseSeconds);
      mOutputDb = Ballistic(mOutputDb, pTyped->vals[1], kRiseSeconds);

      if (mGrDb >= mPeakGrDb)
      {
        mPeakGrDb = mGrDb;
        mPeakHoldFrames = 45;
      }
      else if (mPeakHoldFrames > 0)
      {
        --mPeakHoldFrames;
      }
      else
      {
        mPeakGrDb = Ballistic(mPeakGrDb, mGrDb, kFallSeconds);
      }

      if (mOutputDb >= mPeakOutputDb)
      {
        mPeakOutputDb = mOutputDb;
        mOutPeakHoldFrames = 45;
      }
      else if (mOutPeakHoldFrames > 0)
      {
        --mOutPeakHoldFrames;
      }
      else
      {
        mPeakOutputDb = Ballistic(mPeakOutputDb, mOutputDb, kFallSeconds);
      }

      SetDirty(false);
    }
  }

  void Draw(IGraphics& g) override
  {
    DrawMeter(g);
  }

private:
  void DrawMeter(IGraphics& g)
  {
    using namespace color;
    using namespace mat;
    using namespace type;
    const IRECT r = mRECT;

    // Recessed black machined bezel. Negative padding insets inside mRECT so
    // the bezel and dial stay cleanly inside the control's clip bounds.
    FillGradient(g, IPattern::CreateLinearGradient(r, EDirection::Vertical,
      {{IColor(255, 42, 44, 49), 0.f}, {IColor(255, 18, 19, 22), 0.50f},
       {IColor(255, 9, 9, 11), 1.f}}), r, 4.5f);
    g.DrawLine(IColor(145, 140, 144, 152), r.L + 2.f, r.T + 0.8f, r.R - 2.f, r.T + 0.8f, nullptr, 1.2f);
    g.DrawLine(IColor(110, 96, 99, 106), r.L + 0.8f, r.T + 2.f, r.L + 0.8f, r.B - 2.f, nullptr, 1.f);
    g.DrawLine(IColor(180, 0, 0, 0), r.L + 2.f, r.B - 0.8f, r.R - 2.f, r.B - 0.8f, nullptr, 1.4f);
    g.DrawLine(IColor(180, 0, 0, 0), r.R - 0.8f, r.T + 2.f, r.R - 0.8f, r.B - 2.f, nullptr, 1.4f);

    const IRECT inner = r.GetPadded(-5.f);
    g.FillRoundRect(IColor(255, 5, 5, 6), inner, 3.f);
    const IRECT face = inner.GetPadded(-2.5f);

    const int mode = static_cast<int>(std::round(GetValue() * 3.0));
    const bool grMode = mode == 0;
    const bool meterOff = mode == 3;

    // Aged cream stock, lit from within. When Meter mode is OFF the lamp dims.
    g.PathRoundRect(face, 2.5f);
    g.PathFill(IPattern::CreateRadialGradient(face.MW(), face.MH() - face.H() * 0.06f,
      std::max(face.W(), face.H()) * 0.72f,
      {{kDialHi, 0.f},
       {IColor(255, 238, 210, 156), 0.45f},
       {IColor(255, 216, 176, 120), 0.80f},
       {IColor(255, 172, 130, 82), 1.f}}));

    if (!meterOff)
    {
      g.PathRoundRect(face, 2.5f);
      g.PathFill(IPattern::CreateRadialGradient(face.MW(), face.T + face.H() * 0.16f, face.H() * 0.85f,
        {{IColor(70, kLampAmber.R, kLampAmber.G, kLampAmber.B), 0.f},
         {IColor(0, 0, 0, 0), 1.f}}));
    }
    unsigned seed = 0x5EEDu;
    Patina(g, face, seed, 4, kDialStain);
    Dust(g, face, seed, 28, 24);

    const float cx = face.MW();
    const float cy = face.T + face.H() * 0.88f;
    const float arcR = std::min(face.H() * 0.65f, (cy - face.T) * 0.75f);
    const float rNeedle = arcR * 0.94f;

    constexpr float kMinAngle = -35.f;
    constexpr float kMaxAngle = 35.f;
    constexpr float kPi = 3.14159265358979323846f;
    char buf[16];

    const float rVuOuter = arcR * 0.98f;
    const float rVuLabel = arcR * 1.13f;
    const float rTickIn  = arcR * 0.74f;
    const float rGrLabel = arcR * 0.59f;

    // Red overload bar along the arc above 0 VU.
    {
      const float t0 = 0.625f, t1 = 1.00f;
      const float a0 = (kMinAngle + t0 * (kMaxAngle - kMinAngle)) * (kPi / 180.f);
      const float a1 = (kMinAngle + t1 * (kMaxAngle - kMinAngle)) * (kPi / 180.f);
      const float rOut = arcR * 1.03f;
      const float rIn  = arcR * 0.94f;
      g.PathMoveTo(cx + rOut * std::sin(a0), cy - rOut * std::cos(a0));
      g.PathLineTo(cx + rOut * std::sin(a1), cy - rOut * std::cos(a1));
      g.PathLineTo(cx + rIn * std::sin(a1), cy - rIn * std::cos(a1));
      g.PathLineTo(cx + rIn * std::sin(a0), cy - rIn * std::cos(a0));
      g.PathClose();
      g.PathFill(IPattern(IColor(210, kDialRed.R, kDialRed.G, kDialRed.B)));
    }

    // Main arc spine connecting the VU scale.
    {
      constexpr int kSegs = 24;
      for (int i = 0; i < kSegs; ++i)
      {
        const float t0 = static_cast<float>(i) / static_cast<float>(kSegs);
        const float t1 = static_cast<float>(i + 1) / static_cast<float>(kSegs);
        const float a0 = (kMinAngle + t0 * (kMaxAngle - kMinAngle)) * (kPi / 180.f);
        const float a1 = (kMinAngle + t1 * (kMaxAngle - kMinAngle)) * (kPi / 180.f);
        const IColor col = (t0 >= 0.625f) ? IColor(235, kDialRed.R, kDialRed.G, kDialRed.B) : kDialInk;
        g.DrawLine(col, cx + rTickIn * std::sin(a0), cy - rTickIn * std::cos(a0),
                   cx + rTickIn * std::sin(a1), cy - rTickIn * std::cos(a1), nullptr, 1.0f);
      }
    }

    // VU scale ticks & numerals above the arc; GR scale numerals cleanly below.
    static constexpr const char* vuLabels[] = {"-20", "-10", "-7", "-5", "-3", "0", "+1", "+2", "+3"};
    constexpr int kNumVu = 9;
    const IText dialNum(kMeterNum, kDialInk, kPanelBold, EAlign::Center, EVAlign::Middle);
    const IText dialRedNum(kMeterNum, IColor(255, kDialRed.R, kDialRed.G, kDialRed.B), kPanelBold, EAlign::Center, EVAlign::Middle);
    for (int i = 0; i < kNumVu; ++i)
    {
      const float t = static_cast<float>(i) / static_cast<float>(kNumVu - 1);
      const float rad = (kMinAngle + t * (kMaxAngle - kMinAngle)) * (kPi / 180.f);
      const float s = std::sin(rad);
      const float c = std::cos(rad);
      const bool inRed = i >= 6;
      const IColor ink = inRed ? IColor(255, kDialRed.R, kDialRed.G, kDialRed.B) : kDialInk;
      g.DrawLine(ink, cx + rTickIn * s, cy - rTickIn * c,
                 cx + rVuOuter * s, cy - rVuOuter * c, nullptr, 1.4f);

      std::snprintf(buf, sizeof(buf), "%s", vuLabels[i]);
      g.DrawText(inRed ? dialRedNum : dialNum, buf,
                 IRECT(cx + rVuLabel * s - 12.f, cy - rVuLabel * c - 7.f,
                       cx + rVuLabel * s + 12.f, cy - rVuLabel * c + 7.f));
    }

    {
      // Classic VU modulation % scale (0..100%) aligned under -20..0 VU (t = 0..0.625).
      constexpr int kNumPct = 5;
      const IText grNum(8.f, IColor(220, kDialInk.R, kDialInk.G, kDialInk.B), kPanel, EAlign::Center, EVAlign::Middle);
      for (int i = 0; i < kNumPct; ++i)
      {
        const float t = (static_cast<float>(i) / static_cast<float>(kNumPct - 1)) * 0.625f;
        const float rad = (kMinAngle + t * (kMaxAngle - kMinAngle)) * (kPi / 180.f);
        const float s = std::sin(rad);
        const float c = std::cos(rad);
        std::snprintf(buf, sizeof(buf), "%d", i * 25);
        g.DrawText(grNum, buf,
                   IRECT(cx + rGrLabel * s - 11.f, cy - rGrLabel * c - 6.f,
                         cx + rGrLabel * s + 11.f, cy - rGrLabel * c + 6.f));
      }
    }

    // Mode tag ("GR" / "VU") in bottom-left of dial when active (OFF is shown once at bottom-right).
    if (!meterOff)
    {
      g.DrawText(IText(kScaleNum, IColor(210, 82, 54, 28), kPanelBold, EAlign::Near, EVAlign::Middle),
                 grMode ? "GR" : "VU",
                 IRECT(face.L + 7.f, face.B - 18.f, face.L + 42.f, face.B - 4.f));
    }

    // Project's own EON diamond emblem above pivot (no third-party UA mark).
    {
      const float diaW = face.W() * 0.21f;
      const float diaH = diaW * 0.46f;
      const IRECT dia(cx - diaW * 0.5f, cy - diaH * 1.45f, cx + diaW * 0.5f, cy - diaH * 0.45f);
      g.PathMoveTo(dia.MW(), dia.T);
      g.PathLineTo(dia.R, dia.MH());
      g.PathLineTo(dia.MW(), dia.B);
      g.PathLineTo(dia.L, dia.MH());
      g.PathClose();
      g.PathStroke(IColor(150, 68, 50, 26), 1.1f);
      g.DrawText(IText(8.f, IColor(165, 68, 50, 26), kPanelBold, EAlign::Center, EVAlign::Middle), "EON", dia);
    }

    if (!meterOff)
    {
      float frac = 0.f;
      float peakFrac = 0.f;
      bool clip = false;
      if (grMode)
      {
        // Both GR and VU share the printed -20..0 dB scale: 0 dB GR rests at 0 (t=0.625).
        frac = VuScaleToFrac(-std::fabs(mGrDb));
        peakFrac = VuScaleToFrac(-std::fabs(mPeakGrDb));
      }
      else
      {
        const float referenceDb = mode == 1 ? -14.f : -18.f;
        const float vu = mOutputDb - referenceDb;
        const float peakVu = mPeakOutputDb - referenceDb;
        frac = VuScaleToFrac(vu);
        peakFrac = VuScaleToFrac(peakVu);
        clip = vu > 0.f;
      }

      // Peak-hold pip along the arc when compression or signal is present.
      if ((grMode && mPeakGrDb > 0.2f) || (!grMode && mPeakOutputDb > -60.f))
      {
        const float pRad = (kMinAngle + peakFrac * (kMaxAngle - kMinAngle)) * (kPi / 180.f);
        const float px = cx + (rVuOuter + 1.5f) * std::sin(pRad);
        const float py = cy - (rVuOuter + 1.5f) * std::cos(pRad);
        g.FillCircle(IColor(220, kDialRed.R, kDialRed.G, kDialRed.B), px, py, 2.2f);
      }

      // Clip indicator dot in upper-right corner when output exceeds 0 VU.
      if (clip)
        g.FillCircle(IColor(245, 224, 48, 36), face.R - 10.f, face.T + 10.f, 3.2f);

      const float needleRad = (kMinAngle + frac * (kMaxAngle - kMinAngle)) * (kPi / 180.f);
      const float tipX = cx + rNeedle * std::sin(needleRad);
      const float tipY = cy - rNeedle * std::cos(needleRad);
      g.DrawLine(IColor(80, 90, 52, 20), cx + 1.4f, cy + 1.2f, tipX + 1.4f, tipY + 1.2f, nullptr, 2.3f);
      g.DrawLine(IColor(255, 26, 24, 22), cx, cy, tipX, tipY, nullptr, 1.8f);
      g.DrawLine(IColor(90, 236, 228, 200), cx - 0.7f, cy - 0.7f, tipX - 0.7f, tipY - 0.7f, nullptr, 0.7f);
      g.FillCircle(IColor(255, 30, 28, 26), cx, cy, 3.2f);
      g.FillCircle(IColor(150, 244, 238, 212), cx - 0.9f, cy - 1.0f, 1.15f);
    }

    if (meterOff)
    {
      g.FillRoundRect(IColor(125, 16, 14, 12), face, 2.5f);
      g.DrawText(IText(kReadout, IColor(220, 220, 210, 195), kPanelBold, EAlign::Far, EVAlign::Middle), "OFF",
                 IRECT(face.R - 64.f, face.B - 18.f, face.R - 6.f, face.B - 4.f));
    }
    else
    {
      if (grMode)
      {
        const double gr = static_cast<double>(std::fabs(mGrDb));
        if (gr < 0.05)
          std::snprintf(buf, sizeof(buf), "0.0 dB");
        else
          std::snprintf(buf, sizeof(buf), "-%.1f dB", gr);
      }
      else
        std::snprintf(buf, sizeof(buf), "%.1f dB", static_cast<double>(mOutputDb));
      g.DrawText(IText(kReadout, kDialInk, kReadoutFace, EAlign::Far, EVAlign::Middle), buf,
                 IRECT(face.R - 64.f, face.B - 18.f, face.R - 6.f, face.B - 4.f));
    }

    // Convex glass: soft upper catch-light and subtle aged window grain.
    {
      g.PathRoundRect(face, 2.5f);
      g.PathFill(IPattern::CreateRadialGradient(face.L + face.W() * 0.24f, face.T - face.H() * 0.10f,
        std::max(face.W(), face.H()) * 0.78f,
        {{IColor(42, 255, 252, 238), 0.f}, {IColor(14, 255, 255, 255), 0.55f},
         {IColor(0, 255, 255, 255), 1.f}}));

      for (int i = 0; i < 12; ++i)
      {
        const float t = static_cast<float>(i) / 11.f;
        const int alpha = static_cast<int>(34.f * (1.f - t)) + 2;
        const float x = face.L + 2.f + t * (face.W() * 0.34f);
        g.DrawLine(IColor(alpha, 255, 255, 255), x, face.T + 1.2f, x + face.W() * 0.10f, face.T + 1.2f, nullptr, 1.1f);
      }

      g.DrawLine(IColor(30, 120, 116, 104), face.L + 2.f, face.B - 1.2f, face.R - 2.f, face.B - 1.2f, nullptr, 1.f);
      g.DrawLine(IColor(26, 120, 116, 104), face.R - 1.2f, face.T + 2.f, face.R - 1.2f, face.B - 2.f, nullptr, 1.f);

      Scratches(g, face, seed, 4);
      Dust(g, face, seed, 14, 22);
    }
  }

private:
  static constexpr float kRiseSeconds = 0.30f;
  static constexpr float kFallSeconds = 1.00f;
  static constexpr float kNominalFrameSeconds = 1.f / 30.f;

  static float Ballistic(float current, float target, float riseSeconds)
  {
    const float tau = target > current ? riseSeconds : kFallSeconds;
    const float alpha = 1.f - std::exp(-kNominalFrameSeconds / std::max(tau, 1.0e-3f));
    return current + (target - current) * alpha;
  }

  float mGrDb = 0.f;
  float mOutputDb = -90.f;
  float mPeakGrDb = 0.f;
  float mPeakOutputDb = -90.f;
  int mPeakHoldFrames = 0;
  int mOutPeakHoldFrames = 0;
};

// ---------------------------------------------------------------------------
// Milled slot switch (meter mode), labels printed to the right.
// ---------------------------------------------------------------------------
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
    const int n = static_cast<int>(mLabels.size());
    const float rowH = mSlotRect.H() / static_cast<float>(n);
    const int row = std::clamp(static_cast<int>((y - mSlotRect.T) / rowH), 0, n - 1);
    SetValueFromUserInput(static_cast<double>(row) / static_cast<double>(n - 1));
  }

  void OnMouseOver(float x, float y, const IMouseMod& mod) override
  {
    IControl::OnMouseOver(x, y, mod);
    const int n = static_cast<int>(mLabels.size());
    const float rowH = mSlotRect.H() / static_cast<float>(n);
    const int row = std::clamp(static_cast<int>((y - mSlotRect.T) / rowH), 0, n - 1);
    if (row != mHoverRow)
    {
      mHoverRow = row;
      SetDirty(false);
    }
    if (GetUI())
      GetUI()->SetMouseCursor(ECursor::HAND);
  }

  void OnMouseOut() override
  {
    IControl::OnMouseOut();
    if (mHoverRow >= 0)
    {
      mHoverRow = -1;
      SetDirty(false);
    }
    if (GetUI())
      GetUI()->SetMouseCursor();
  }

  void Draw(IGraphics& g) override
  {
    DrawSlot(g);
  }

private:
  void DrawSlot(IGraphics& g)
  {
    using namespace color;
    using namespace mat;
    using namespace type;
    const int n = static_cast<int>(mLabels.size());
    const int selected = static_cast<int>(std::lround(GetValue() * (n - 1)));
    const float rowH = mSlotRect.H() / static_cast<float>(n);
    const float labelRowH = mLabelRect.H() / static_cast<float>(n);

    FillGradient(g, IPattern::CreateLinearGradient(mSlotRect, EDirection::Vertical,
      {{IColor(255, 5, 5, 6), 0.f}, {IColor(255, 15, 16, 19), 0.32f},
       {IColor(255, 22, 23, 27), 0.74f}, {IColor(255, 7, 7, 9), 1.f}}), mSlotRect, 1.5f);
    g.DrawLine(IColor(110, 124, 128, 136), mSlotRect.L + 1.f, mSlotRect.T + 0.8f,
               mSlotRect.R - 1.f, mSlotRect.T + 0.8f, nullptr, 1.f);
    g.DrawLine(IColor(150, 0, 0, 0), mSlotRect.L + 1.f, mSlotRect.B - 0.8f,
               mSlotRect.R - 1.f, mSlotRect.B - 0.8f, nullptr, 1.2f);

    for (int i = 0; i < n; ++i)
    {
      const IRECT rowR(mSlotRect.L, mSlotRect.T + i * rowH, mSlotRect.R, mSlotRect.T + (i + 1) * rowH);
      const IRECT btn = mLabelsOnRight
        ? IRECT(rowR.L + rowR.W() * 0.16f, rowR.T + rowR.H() * 0.10f,
                rowR.R - rowR.W() * 0.10f, rowR.B - rowR.H() * 0.10f)
        : IRECT(rowR.L + rowR.W() * 0.10f, rowR.T + rowR.H() * 0.10f,
                rowR.R - rowR.W() * 0.16f, rowR.B - rowR.H() * 0.10f);
      const bool active = i == selected;
      const bool hovered = i == mHoverRow;

      ContactShadow(g, btn.MW(), btn.MH() + 1.2f, btn.W() * 0.50f, 2.4f);
      FillGradient(g, IPattern::CreateLinearGradient(btn, EDirection::Vertical,
        {{IColor(255, active ? 52 : (hovered ? 98 : 86), active ? 53 : (hovered ? 100 : 87), active ? 58 : (hovered ? 108 : 94)), 0.f},
         {IColor(255, active ? 24 : 34, active ? 25 : 35, active ? 29 : 40), 0.46f},
         {IColor(255, 7, 7, 9), 0.92f}, {IColor(255, 19, 20, 23), 1.f}}),
        btn, 1.5f);
      g.DrawLine(active ? IColor(145, kLampAmber.R, kLampAmber.G, kLampAmber.B) : IColor(130, 148, 152, 161),
                 btn.L + 2.f, btn.T + 0.8f, btn.R - 2.f, btn.T + 0.8f, nullptr, 1.2f);
      g.DrawLine(IColor(170, 0, 0, 0), btn.L + 2.f, btn.B - 0.7f, btn.R - 2.f, btn.B - 0.7f, nullptr, 1.5f);
      g.DrawRoundRect(active ? IColor(205, kLampAmber.R, kLampAmber.G, kLampAmber.B)
                             : (hovered ? IColor(190, kInk.R, kInk.G, kInk.B) : IColor(255, 74, 76, 82)),
                      btn, 1.5f, nullptr, 1.f);

      SilkscreenText(g, IText(kSection - 0.5f, active ? kInk : kInkDim, active ? kPanelBold : kPanel, EAlign::Near, EVAlign::Middle),
                     mLabels[static_cast<size_t>(i)],
                     IRECT(mLabelRect.L, mLabelRect.T + i * labelRowH,
                           mLabelRect.R, mLabelRect.T + (i + 1) * labelRowH));
    }
  }

private:
  IRECT mSlotRect;
  IRECT mLabelRect;
  std::vector<const char*> mLabels;
  bool mLabelsOnRight = false;
  int mHoverRow = -1;
};

// ---------------------------------------------------------------------------
// Hardware-styled segmented switch (REV E/A, COLOR BOX, OVERSAMPLING).
// Keeps accent area minimal (< 10% screen) and enforces >= 9:1 text contrast.
// When `amberOnIndex >= 0`, only that index fills solid amber with dark ink;
// other active options use a lifted dark graphite cap with a 2.5px amber LED bar.
// ---------------------------------------------------------------------------
class HardwareSegmentedControl : public IControl
{
public:
  HardwareSegmentedControl(const IRECT& bounds, int paramIdx,
                           std::vector<const char*> labels, int amberOnIndex = -1)
  : IControl(bounds, paramIdx)
  , mLabels(std::move(labels))
  , mAmberOnIndex(amberOnIndex)
  {}

  void OnMouseDown(float x, float y, const IMouseMod& mod) override
  {
    const int n = static_cast<int>(mLabels.size());
    if (n <= 1)
      return;
    const int idx = std::clamp(static_cast<int>((x - mRECT.L) / (mRECT.W() / static_cast<float>(n))), 0, n - 1);
    SetValueFromUserInput(static_cast<double>(idx) / static_cast<double>(n - 1));
  }

  void OnMouseOver(float x, float y, const IMouseMod& mod) override
  {
    IControl::OnMouseOver(x, y, mod);
    const int n = static_cast<int>(mLabels.size());
    const int idx = std::clamp(static_cast<int>((x - mRECT.L) / (mRECT.W() / static_cast<float>(n))), 0, n - 1);
    if (idx != mHoverIdx)
    {
      mHoverIdx = idx;
      SetDirty(false);
    }
    if (GetUI())
      GetUI()->SetMouseCursor(ECursor::HAND);
  }

  void OnMouseOut() override
  {
    IControl::OnMouseOut();
    if (mHoverIdx >= 0)
    {
      mHoverIdx = -1;
      SetDirty(false);
    }
    if (GetUI())
      GetUI()->SetMouseCursor();
  }

  void Draw(IGraphics& g) override
  {
    using namespace color;
    using namespace type;
    const int n = static_cast<int>(mLabels.size());
    const int selected = n > 1 ? static_cast<int>(std::lround(GetValue() * (n - 1))) : 0;

    // Recessed milled tray.
    g.FillRoundRect(IColor(255, 10, 11, 14), mRECT, 3.f);
    g.DrawRoundRect(IColor(255, 62, 64, 70), mRECT, 3.f, nullptr, 1.f);

    const float segW = (mRECT.W() - 4.f) / static_cast<float>(n);
    for (int i = 0; i < n; ++i)
    {
      const IRECT seg(mRECT.L + 2.f + i * segW, mRECT.T + 2.f,
                      mRECT.L + 2.f + (i + 1) * segW, mRECT.B - 2.f);
      const IRECT cap = seg.GetPadded(-1.f);
      const bool active = i == selected;
      const bool hovered = i == mHoverIdx;
      const bool solidAmber = active && (i == mAmberOnIndex);

      if (solidAmber)
      {
        g.FillRoundRect(kLampAmber, cap, 2.f);
        g.DrawRoundRect(IColor(255, 248, 210, 140), cap, 2.f, nullptr, 1.f);
        g.DrawText(IText(kScaleNum, IColor(255, 20, 17, 11), kPanelBold, EAlign::Center, EVAlign::Middle),
                   mLabels[static_cast<size_t>(i)], cap);
      }
      else if (active)
      {
        const bool neutralOff = (mAmberOnIndex >= 0 && i != mAmberOnIndex);
        FillGradient(g, IPattern::CreateLinearGradient(cap, EDirection::Vertical,
          {{IColor(255, 58, 60, 66), 0.f}, {IColor(255, 36, 38, 43), 1.f}}), cap, 2.f);
        g.DrawRoundRect(neutralOff ? IColor(255, 110, 112, 118) : IColor(210, kLampAmber.R, kLampAmber.G, kLampAmber.B),
                        cap, 2.f, nullptr, 1.f);
        if (!neutralOff)
        {
          // Subtle amber LED bar along bottom edge — unmistakably active without flooding accent.
          g.FillRect(kLampAmber, IRECT(cap.L + 4.f, cap.B - 2.5f, cap.R - 4.f, cap.B - 0.5f));
        }
        g.DrawText(IText(kScaleNum, kInk, kPanelBold, EAlign::Center, EVAlign::Middle),
                   mLabels[static_cast<size_t>(i)], cap.GetVShifted(neutralOff ? 0.f : -1.f));
      }
      else
      {
        if (hovered)
          g.FillRoundRect(IColor(255, 30, 32, 37), cap, 2.f);
        g.DrawText(IText(kScaleNum, hovered ? kInk : kInkDim, kPanel, EAlign::Center, EVAlign::Middle),
                   mLabels[static_cast<size_t>(i)], cap);
      }
    }
  }

private:
  std::vector<const char*> mLabels;
  int mAmberOnIndex = -1;
  int mHoverIdx = -1;
};

// ---------------------------------------------------------------------------
// Preset browser button — hardware charcoal palette + drawn vector chevron.
// ---------------------------------------------------------------------------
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
    DrawPreset(g);
  }

private:
  void DrawPreset(IGraphics& g)
  {
    using namespace color;
    using namespace type;
    FillGradient(g, IPattern::CreateLinearGradient(mRECT, EDirection::Vertical,
      {{mHover ? IColor(255, 44, 46, 52) : IColor(255, 32, 34, 39), 0.f},
       {mHover ? IColor(255, 24, 26, 31) : IColor(255, 17, 18, 22), 1.f}}), mRECT, 3.f);
    g.DrawRoundRect(mHover ? IColor(225, kLampAmber.R, kLampAmber.G, kLampAmber.B)
                           : IColor(255, 86, 88, 95), mRECT, 3.f, nullptr, 1.f);

    std::string label = "PRESETS";
    if (mCurrentIdx >= 0 && mCurrentIdx < static_cast<int>(mPresetNames.size()))
      label = mPresetNames[static_cast<size_t>(mCurrentIdx)];

    const IRECT textR(mRECT.L + 10.f, mRECT.T, mRECT.R - 22.f, mRECT.B);
    g.DrawText(IText(kScaleNum + 0.5f, kInk, kPanelBold, EAlign::Near, EVAlign::Middle), label.c_str(), textR);

    // Drawn vector downward triangle (avoids missing-glyph tofu in RobotoCondensed).
    const float cx = mRECT.R - 12.f;
    const float cy = mRECT.MH();
    g.PathMoveTo(cx - 4.f, cy - 2.f);
    g.PathLineTo(cx + 4.f, cy - 2.f);
    g.PathLineTo(cx, cy + 3.f);
    g.PathClose();
    g.PathFill(IPattern(mHover ? kLampAmber : kInkDim));
  }

public:
  void OnMouseOver(float x, float y, const IMouseMod& mod) override
  {
    IControl::OnMouseOver(x, y, mod);
    if (!mHover)
    {
      mHover = true;
      SetDirty(false);
    }
    if (GetUI())
      GetUI()->SetMouseCursor(ECursor::HAND);
  }

  void OnMouseOut() override
  {
    IControl::OnMouseOut();
    mHover = false;
    if (GetUI())
      GetUI()->SetMouseCursor();
    SetDirty(false);
  }

  void SetCurrentPreset(int idx)
  {
    if (idx == mCurrentIdx)
      return;
    mCurrentIdx = idx;
    SetDirty(false);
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
  int mCurrentIdx = -1;
  bool mHover = false;
};

} // namespace ds
} // namespace eon
