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
  {
    std::snprintf(mDumpName, sizeof(mDumpName), "/tmp/ee1176_ui/knob_%d.raw", paramIdx);
  }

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

  void Draw(IGraphics& g) override
  {
    if (DebugDumpActive())
    {
      g.StartLayer(this, mRECT);
      DrawDomeKnobBody(g, mRECT, mSmall);
      DrawDomeKnobPointer(g, mRECT, PointerAngle());
      ILayerPtr dump = g.EndLayer();
      DebugDumpLayer(g, dump, mDumpName);
      g.DrawLayer(dump);
      return;
    }

    // The dome body never changes with the value, so it is cached into a
    // layer and only the engraved pointer is drawn live while dragging.
    if (!g.CheckLayer(mBody))
    {
      g.StartLayer(this, mRECT);
      DrawDomeKnobBody(g, mRECT, mSmall);
      mBody = g.EndLayer();
    }
    g.DrawLayer(mBody);
    DrawDomeKnobPointer(g, mRECT, PointerAngle());
  }

private:
  bool mAttenuationMap;
  bool mSmall;
  ILayerPtr mBody;
  char mDumpName[64];
};

// ---------------------------------------------------------------------------
// Compact live readout, styled as a small ink stamp under the printed scale.
// ---------------------------------------------------------------------------
enum class EKnobReadoutKind
{
  Gain,
  Attack,
  Release
};

class KnobValueReadoutControl : public IControl
{
public:
  KnobValueReadoutControl(const IRECT& bounds, const IRECT& textBounds, int paramIdx,
                          EKnobReadoutKind kind)
  : IControl(bounds, paramIdx), mTextBounds(textBounds), mKind(kind)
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
    }

    g.DrawText(IText(kReadout, kLampAmber, kReadoutFace, EAlign::Center), value, mTextBounds);
  }

private:
  IRECT mTextBounds;
  EKnobReadoutKind mKind;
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
  , mAllRect(buttonBounds.L, buttonBounds.B + 4.f, buttonBounds.R, buttonBounds.B + 22.f)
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

    if (x < mButtonRect.L || x > mButtonRect.R ||
        y < mButtonRect.T || y > mButtonRect.B)
      return;

    const int row = std::clamp(static_cast<int>((y - mButtonRect.T) / (mButtonRect.H() / 4.f)), 0, 3);
    const int paramIndex = 3 - row;
    SetValueFromUserInput(static_cast<double>(paramIndex) / 3.0);
  }

  void OnMouseOver(float x, float y, const IMouseMod& mod) override
  {
    IControl::OnMouseOver(x, y, mod);
    const bool over = AllHit(x, y);
    if (over != mAllHover)
    {
      mAllHover = over;
      SetDirty(false);
    }
    if (over)
      GetUI()->SetMouseCursor(ECursor::HAND);
    else
      GetUI()->SetMouseCursor();
  }

  void OnMouseOut() override
  {
    IControl::OnMouseOut();
    if (mAllHover)
    {
      mAllHover = false;
      SetDirty(false);
    }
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
    if (DebugDumpActive())
    {
      g.StartLayer(this, mRECT);
      DrawRatio(g);
      ILayerPtr dump = g.EndLayer();
      DebugDumpLayer(g, dump, "/tmp/ee1176_ui/ratio.raw");
      g.DrawLayer(dump);
      return;
    }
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
      g.DrawRoundRect(active ? IColor(190, kLampAmber.R, kLampAmber.G, kLampAmber.B) : IColor(255, 76, 78, 84),
                      btn, 1.5f, nullptr, 1.f);

      SilkscreenText(g, IText(kSection, kInk, kPanelBold, EAlign::Center, EVAlign::Middle), labels[row],
                     IRECT(mLabelRect.L, mLabelRect.T + row * labelRowH,
                           mLabelRect.R, mLabelRect.T + (row + 1) * labelRowH));
    }

    // The All-Buttons-In plate — the mode is a permanent labelled button, not
    // a hidden Shift-click.
    const IColor plateFill = mAllButtonsIn ? IColor(235, kLampAmber.R, kLampAmber.G, kLampAmber.B)
                                           : (mAllHover ? IColor(220, 44, 45, 50) : IColor(200, 12, 13, 16));
    g.FillRoundRect(plateFill, mAllRect, 2.f);
    g.DrawRoundRect(mAllButtonsIn ? IColor(255, 244, 196, 118)
                                  : (mAllHover ? IColor(230, kInk.R, kInk.G, kInk.B) : IColor(200, 92, 94, 100)),
                    mAllRect, 2.f, nullptr, 1.f);
    g.DrawText(IText(kMicro, mAllButtonsIn ? IColor(255, 26, 22, 12)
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
  std::function<void(bool)> mOnAllButtonsChanged;
};

// ---------------------------------------------------------------------------
// The GR / VU meter. Geometry is measured off the reference dial (dual
// legend: VU level arc outside, gain-reduction arc inside, red overload bar,
// UA-style diamond above the pivot). The materials are the aged ones: yellowed
// cream stock, dust under glass, a damped needle that rises fast and falls
// slowly like a real movement.
// ---------------------------------------------------------------------------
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
      SetDirty(false);
    }
  }

  void Draw(IGraphics& g) override
  {
    if (DebugDumpActive())
    {
      g.StartLayer(this, mRECT);
      DrawMeter(g);
      ILayerPtr dump = g.EndLayer();
      DebugDumpLayer(g, dump, "/tmp/ee1176_ui/meter.raw");
      g.DrawLayer(dump);
      return;
    }
    DrawMeter(g);
  }

private:
  void DrawMeter(IGraphics& g)
  {
    using namespace color;
    using namespace mat;
    using namespace type;
    const IRECT r = mRECT;

    // Recessed black housing, part of the stripe.
    FillGradient(g, IPattern::CreateLinearGradient(r, EDirection::Vertical,
      {{IColor(255, 34, 35, 39), 0.f}, {IColor(255, 16, 17, 19), 0.50f},
       {IColor(255, 8, 8, 10), 1.f}}), r, 4.f);
    g.DrawLine(IColor(150, 132, 136, 144), r.L + 1.f, r.T + 0.8f, r.R - 1.f, r.T + 0.8f, nullptr, 1.2f);
    g.DrawLine(IColor(120, 92, 95, 102), r.L + 0.8f, r.T + 1.f, r.L + 0.8f, r.B - 1.f, nullptr, 1.f);
    g.DrawLine(IColor(170, 0, 0, 0), r.L + 1.f, r.B - 0.8f, r.R - 1.f, r.B - 0.8f, nullptr, 1.4f);
    g.DrawLine(IColor(170, 0, 0, 0), r.R - 0.8f, r.T + 1.f, r.R - 0.8f, r.B - 1.f, nullptr, 1.4f);

    const IRECT inner = r.GetPadded(5.f);
    g.FillRoundRect(IColor(255, 5, 5, 6), inner, 3.f);
    const IRECT face = inner.GetPadded(2.5f);

    // Aged cream stock, lit from within. The glow is radial and centred on
    // the scale arc; the paper yellows toward the bezel.
    g.PathRoundRect(face, 2.5f);
    g.PathFill(IPattern::CreateRadialGradient(face.MW(), face.MH() - face.H() * 0.06f,
      std::max(face.W(), face.H()) * 0.72f,
      {{kDialHi, 0.f},
       {IColor(255, 238, 210, 156), 0.45f},
       {IColor(255, 216, 176, 120), 0.80f},
       {IColor(255, 172, 130, 82), 1.f}}));

    // Lamp bloom behind the top of the arc, plus age stains and dust.
    g.PathRoundRect(face, 2.5f);
    g.PathFill(IPattern::CreateRadialGradient(face.MW(), face.T + face.H() * 0.16f, face.H() * 0.85f,
      {{IColor(70, kLampAmber.R, kLampAmber.G, kLampAmber.B), 0.f},
       {IColor(0, 0, 0, 0), 1.f}}));
    unsigned seed = 0x5EEDu;
    Patina(g, face, seed, 5, kDialStain);
    Dust(g, face, seed, 40, 30);

    const float cx = face.MW();
    const float cy = face.T + face.H() * 0.84f;
    const float arcR = std::min(face.H() * 0.80f, (cy - face.T) * 0.86f);
    const float rNeedle = arcR * 0.93f;

    const int mode = static_cast<int>(std::round(GetValue() * 3.0));
    const bool grMode = mode == 0;
    const bool meterOff = mode == 3;
    constexpr float kMaxGrDb = 20.f;
    constexpr float kMinAngle = -32.f;
    constexpr float kMaxAngle = 32.f;
    char buf[8];

    const float rVuOuter = arcR * 0.99f;
    const float rVuLabel = arcR * 1.15f;
    const float rGrInner = arcR * 0.44f;
    const float rGrLabel = arcR * 0.72f;

    // Red overload flag, laid ALONG the arc above 0 VU.
    {
      const float t0 = 0.70f, t1 = 0.99f;
      const float a0 = (kMinAngle + t0 * (kMaxAngle - kMinAngle)) * (3.14159265358979323846f / 180.f);
      const float a1 = (kMinAngle + t1 * (kMaxAngle - kMinAngle)) * (3.14159265358979323846f / 180.f);
      const float rOut = arcR * 1.10f;
      const float rIn = arcR * 0.99f;
      g.PathMoveTo(cx + rOut * std::sin(a0), cy - rOut * std::cos(a0));
      g.PathLineTo(cx + rOut * std::sin(a1), cy - rOut * std::cos(a1));
      g.PathLineTo(cx + rIn * std::sin(a1), cy - rIn * std::cos(a1));
      g.PathLineTo(cx + rIn * std::sin(a0), cy - rIn * std::cos(a0));
      g.PathClose();
      g.PathFill(IPattern(IColor(205, kDialRed.R, kDialRed.G, kDialRed.B)));
    }

    // Ticks rising from the GR row up to the VU row: the two legends read as
    // one connected scale, which is what makes this a 1176 dial.
    static constexpr const char* vuLabels[] = {"-20", "-10", "-7", "-5", "-3", "0", "+1", "+2", "+3"};
    constexpr int kNumVu = 9;
    const IText dialNum(kMeterNum, kDialInk, kPanel, EAlign::Center);
    for (int i = 0; i < kNumVu; ++i)
    {
      const float t = static_cast<float>(i) / static_cast<float>(kNumVu - 1);
      const float rad = (kMinAngle + t * (kMaxAngle - kMinAngle)) * (3.14159265358979323846f / 180.f);
      const float s = std::sin(rad);
      const float c = std::cos(rad);
      const bool inRed = t > 0.845f;
      const IColor ink = inRed ? IColor(255, kDialRed.R, kDialRed.G, kDialRed.B) : kDialInk;
      const float rTip = rVuOuter * (inRed ? 0.98f : 1.f);
      g.DrawLine(ink, cx + rGrInner * s, cy - rGrInner * c,
                 cx + rTip * s, cy - rTip * c, nullptr, 1.5f);

      std::snprintf(buf, sizeof(buf), "%s", vuLabels[i]);
      g.DrawText(dialNum, buf,
                 IRECT(cx + rVuLabel * s - 9.f, cy - rVuLabel * c - 9.f,
                       cx + rVuLabel * s + 9.f, cy - rVuLabel * c + 9.f));
    }

    {
      constexpr int kNumGr = 6;
      for (int i = 0; i < kNumGr; ++i)
      {
        const float t = static_cast<float>(i) / static_cast<float>(kNumGr - 1);
        const float rad = (kMinAngle + t * (kMaxAngle - kMinAngle)) * (3.14159265358979323846f / 180.f);
        const float s = std::sin(rad);
        const float c = std::cos(rad);
        std::snprintf(buf, sizeof(buf), "%d", static_cast<int>(std::round((1.f - t) * 100.0f)));
        g.DrawText(dialNum, buf,
                   IRECT(cx + rGrLabel * s - 9.f, cy - rGrLabel * c - 9.f,
                         cx + rGrLabel * s + 9.f, cy - rGrLabel * c + 9.f));
      }
    }

    for (int side = 0; side < 2; ++side)
    {
      const float rad = (side == 0 ? kMinAngle - 9.f : kMaxAngle + 9.f) * (3.14159265358979323846f / 180.f);
      const float vx = cx + rVuLabel * std::sin(rad);
      const float vy = cy - rVuLabel * std::cos(rad);
      g.DrawText(IText(kMicro, IColor(190, 90, 52, 26), kPanel, EAlign::Center), "VU",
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
      const float needleRad = (kMinAngle + frac * (kMaxAngle - kMinAngle)) * (3.14159265358979323846f / 180.f);

      const float tipX = cx + rNeedle * std::sin(needleRad);
      const float tipY = cy - rNeedle * std::cos(needleRad);
      g.DrawLine(IColor(80, 90, 52, 20), cx + 1.4f, cy + 1.2f, tipX + 1.4f, tipY + 1.2f, nullptr, 2.4f);
      g.DrawLine(IColor(255, 26, 24, 22), cx, cy, tipX, tipY, nullptr, 1.9f);
      g.DrawLine(IColor(90, 236, 228, 200), cx - 0.7f, cy - 0.7f, tipX - 0.7f, tipY - 0.7f, nullptr, 0.7f);
      g.FillCircle(IColor(255, 30, 28, 26), cx, cy, 3.2f);
      g.FillCircle(IColor(150, 244, 238, 212), cx - 0.9f, cy - 1.0f, 1.15f);
    }

    {
      const float diaW = face.W() * 0.22f;
      const float diaH = diaW * 0.58f;
      const IRECT dia(cx - diaW * 0.5f, cy - diaH * 1.30f, cx + diaW * 0.5f, cy - diaH * 0.30f);
      g.PathMoveTo(dia.MW(), dia.T);
      g.PathLineTo(dia.R, dia.MH());
      g.PathLineTo(dia.MW(), dia.B);
      g.PathLineTo(dia.L, dia.MH());
      g.PathClose();
      g.PathStroke(IColor(150, 60, 46, 24), 1.2f);
      g.DrawText(IText(kMicro, IColor(150, 60, 46, 24), kPanel, EAlign::Center), "UA", dia);
    }

    std::snprintf(buf, sizeof(buf), "%.1f", static_cast<double>(grMode ? mGrDb : mOutputDb));
    g.DrawText(IText(kReadout, kDialInk, kReadoutFace, EAlign::Far), buf,
               IRECT(face.R - 40.f, face.B - 15.f, face.R - 6.f, face.B - 2.f));

    // Convex glass: a broad sheen across the upper face, a tight catch-light
    // along the upper-left lip, and the dust a 50-year-old window collects.
    {
      g.PathRoundRect(face, 2.5f);
      g.PathFill(IPattern::CreateRadialGradient(face.L + face.W() * 0.24f, face.T - face.H() * 0.10f,
        std::max(face.W(), face.H()) * 0.78f,
        {{IColor(46, 255, 252, 238), 0.f}, {IColor(16, 255, 255, 255), 0.55f},
         {IColor(0, 255, 255, 255), 1.f}}));

      for (int i = 0; i < 12; ++i)
      {
        const float t = static_cast<float>(i) / 11.f;
        const int alpha = static_cast<int>(38.f * (1.f - t)) + 2;
        const float x = face.L + 2.f + t * (face.W() * 0.34f);
        g.DrawLine(IColor(alpha, 255, 255, 255), x, face.T + 1.2f, x + face.W() * 0.10f, face.T + 1.2f, nullptr, 1.1f);
      }

      g.DrawLine(IColor(30, 120, 116, 104), face.L + 2.f, face.B - 1.2f, face.R - 2.f, face.B - 1.2f, nullptr, 1.f);
      g.DrawLine(IColor(26, 120, 116, 104), face.R - 1.2f, face.T + 2.f, face.R - 1.2f, face.B - 2.f, nullptr, 1.f);

      g.FillEllipse(IColor(52, 255, 255, 255), face.L + face.W() * 0.17f, face.T + face.H() * 0.13f,
                    face.W() * 0.13f, face.H() * 0.055f);

      // Dust and hairline scratches on the glass — the wear that separates a
      // real window from a clean gradient.
      Scratches(g, face, seed, 5);
      Dust(g, face, seed, 18, 26);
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
    const float rowH = mSlotRect.H() / static_cast<float>(mLabels.size());
    const int row = std::clamp(static_cast<int>((y - mSlotRect.T) / rowH), 0,
                               static_cast<int>(mLabels.size()) - 1);
    const int n = static_cast<int>(mLabels.size());
    SetValueFromUserInput(static_cast<double>(n - 1 - row) / static_cast<double>(n - 1));
  }

  void Draw(IGraphics& g) override
  {
    if (DebugDumpActive())
    {
      g.StartLayer(this, mRECT);
      DrawSlot(g);
      ILayerPtr dump = g.EndLayer();
      DebugDumpLayer(g, dump, "/tmp/ee1176_ui/meterswitch.raw");
      g.DrawLayer(dump);
      return;
    }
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
        ? IRECT(rowR.L + rowR.W() * 0.22f, rowR.T + rowR.H() * 0.10f,
                rowR.R - rowR.W() * 0.10f, rowR.B - rowR.H() * 0.10f)
        : IRECT(rowR.L + rowR.W() * 0.10f, rowR.T + rowR.H() * 0.10f,
                rowR.R - rowR.W() * 0.22f, rowR.B - rowR.H() * 0.10f);
      const bool active = i == selected;

      ContactShadow(g, btn.MW(), btn.MH() + 1.2f, btn.W() * 0.50f, 2.4f);
      FillGradient(g, IPattern::CreateLinearGradient(btn, EDirection::Vertical,
        {{IColor(255, active ? 52 : 86, active ? 53 : 87, active ? 58 : 94), 0.f},
         {IColor(255, active ? 24 : 34, active ? 25 : 35, active ? 29 : 40), 0.46f},
         {IColor(255, 7, 7, 9), 0.92f}, {IColor(255, 19, 20, 23), 1.f}}),
        btn, 1.5f);
      g.DrawLine(active ? IColor(120, kLampAmber.R, kLampAmber.G, kLampAmber.B) : IColor(130, 148, 152, 161),
                 btn.L + 2.f, btn.T + 0.8f, btn.R - 2.f, btn.T + 0.8f, nullptr, 1.2f);
      g.DrawLine(IColor(170, 0, 0, 0), btn.L + 2.f, btn.B - 0.7f, btn.R - 2.f, btn.B - 0.7f, nullptr, 1.5f);
      g.DrawRoundRect(active ? IColor(190, kLampAmber.R, kLampAmber.G, kLampAmber.B) : IColor(255, 74, 76, 82),
                      btn, 1.5f, nullptr, 1.f);

      SilkscreenText(g, IText(kSection - 0.5f, kInk, kPanel, EAlign::Center, EVAlign::Middle), mLabels[static_cast<size_t>(i)],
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

// ---------------------------------------------------------------------------
// Preset browser button.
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
    if (DebugDumpActive())
    {
      g.StartLayer(this, mRECT);
      DrawPreset(g);
      ILayerPtr dump = g.EndLayer();
      DebugDumpLayer(g, dump, "/tmp/ee1176_ui/preset.raw");
      g.DrawLayer(dump);
      DebugDumpClearSentinel(); // attached last — every control has dumped
      return;
    }
    DrawPreset(g);
  }

private:
  void DrawPreset(IGraphics& g)
  {
    using namespace color;
    using namespace type;
    g.FillRoundRect(mHover ? IColor(255, 26, 44, 84) : IColor(255, 12, 24, 58), mRECT, 3.f);
    g.DrawRoundRect(mHover ? IColor(210, 216, 228, 246) : IColor(150, 255, 255, 255), mRECT, 3.f, nullptr, 1.f);
    std::string label = "PRESETS \xE2\x96\xBE";
    float size = kSection;
    if (mCurrentIdx >= 0 && mCurrentIdx < static_cast<int>(mPresetNames.size()))
    {
      label = mPresetNames[static_cast<size_t>(mCurrentIdx)] + " \xE2\x96\xBE";
      size = kSection - 1.f;
    }
    g.DrawText(IText(size, IColor(255, 224, 232, 248), kPanel, EAlign::Center), label.c_str(), mRECT);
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
