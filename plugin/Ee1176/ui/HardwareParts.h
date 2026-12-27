#pragma once

/*
============================================================================
 EE-1176 hardware parts — the interactive controls.

 The faceplate bitmap already shows every part at rest, so a control here
 draws only what changes: a knob draws its pointer and its value bubble, a key
 copies its lit or hovered picture out of the matching baked plate, and the
 meter draws the needle between the dial and the glass.

 Interaction contract: drag, wheel, Shift for fine control, double-click to
 default, and arrow keys on the control under the mouse. Parameter indices
 are unchanged from v0.1.0.
============================================================================
*/

#include "ui/DesignSystem.h"
#include "ui/NeedleSpring.h"
#include <chrono>
#include <functional>
#include <string>
#include <vector>

namespace eon {
namespace ds {

// Keyboard edits happen outside a mouse gesture, so they open and close the
// host's edit bracket themselves; without it some hosts drop the automation.
inline void SetValueFromKeyboard(IControl& control, double normalized)
{
  const int paramIdx = control.GetParamIdx();
  if (paramIdx > kNoParameter)
    control.GetDelegate()->BeginInformHostOfParamChangeFromUI(paramIdx);
  control.SetValueFromUserInput(Clip(normalized, 0.0, 1.0));
  if (paramIdx > kNoParameter)
    control.GetDelegate()->EndInformHostOfParamChangeFromUI(paramIdx);
}

// ---------------------------------------------------------------------------
// Knob value text.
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

// Returns false when the value means "bypassed" and should be shown dimmed.
inline bool FormatKnobValue(EKnobReadoutKind kind, const IParam& param, char* value, size_t size)
{
  switch (kind)
  {
    case EKnobReadoutKind::Gain:
    {
      // Normalized 0 dB can come back as a tiny negative; do not print "-0.0 dB".
      const double db = param.Value();
      std::snprintf(value, size, "%.1f dB", std::fabs(db) < 0.05 ? 0.0 : db);
      break;
    }
    case EKnobReadoutKind::Attack:
      std::snprintf(value, size, "%.0f us", time::NormToAttackSec(param.GetNormalized()) * 1000000.0);
      break;
    case EKnobReadoutKind::Release:
    {
      const double ms = time::NormToReleaseSec(param.GetNormalized()) * 1000.0;
      if (ms >= 1000.0)
        std::snprintf(value, size, "%.2f s", ms / 1000.0);
      else
        std::snprintf(value, size, "%.0f ms", ms);
      break;
    }
    case EKnobReadoutKind::MixPercent:
      if (param.Value() < 0.5)
      {
        std::snprintf(value, size, "BYP");
        return false;
      }
      std::snprintf(value, size, "%.0f%%", param.Value());
      break;
    case EKnobReadoutKind::HeadroomDb:
      std::snprintf(value, size, "%+.1f dB", -12.0 + param.GetNormalized() * 24.0);
      break;
    case EKnobReadoutKind::TiltPercent:
      std::snprintf(value, size, "%.0f%%", param.GetNormalized() * 100.0);
      break;
  }
  return true;
}

// ---------------------------------------------------------------------------
// Knob. The body is in the faceplate bitmap; this draws the engraved pointer
// and, while the knob is hovered or dragged, its value in a small bubble that
// lingers briefly and fades. Inherits IKnobControlBase so the framework's
// wheel, Shift-fine, cursor hiding and gearing behaviour is kept.
// ---------------------------------------------------------------------------
class PointerKnobControl : public IKnobControlBase
{
public:
  // `travelArc`: light the travel from the counter-clockwise stop to the pointer.
  // `wideReadout`: the bubble covers the whole title instead of hugging the text.
  PointerKnobControl(const gen::Knob& knob, int paramIdx, EKnobReadoutKind kind, bool travelArc, bool wideReadout)
  : IKnobControlBase(ToIRECT(knob.bounds), paramIdx, EDirection::Vertical, DEFAULT_GEARING)
  , mKnob(knob)
  , mKind(kind)
  , mTravelArc(travelArc)
  , mWideReadout(wideReadout)
  {
    mTargetRECT = ToIRECT(knob.target);
    SetTooltip("Drag, scroll or use the arrow keys. Shift: fine. Double-click: default.");
  }

  // Same drag distance for every knob size.
  IRECT GetKnobDragBounds() override
  {
    return IRECT(mKnob.c.x - kDragTravel * 0.5f, mKnob.c.y - kDragTravel * 0.5f,
                 mKnob.c.x + kDragTravel * 0.5f, mKnob.c.y + kDragTravel * 0.5f);
  }

  void OnMouseDblClick(float x, float y, const IMouseMod& mod) override
  {
    SetValueToDefault(GetValIdxForPos(x, y));
  }

  void OnMouseOver(float x, float y, const IMouseMod& mod) override
  {
    if (GetAnimationFunction())
      SetAnimation(nullptr);
    IKnobControlBase::OnMouseOver(x, y, mod);
    if (GetUI())
      GetUI()->SetMouseCursor(ECursor::SIZENS);
  }

  void OnMouseOut() override
  {
    // IGraphics sends this to every control when the pointer leaves the window.
    const bool wasOver = mMouseIsOver;
    IKnobControlBase::OnMouseOut();
    if (wasOver && !mMouseDown)
      StartLinger();
    if (GetUI())
      GetUI()->SetMouseCursor();
  }

  bool OnKeyDown(float x, float y, const IKeyPress& key) override
  {
    double direction = 0.0;
    if (key.VK == kVK_UP || key.VK == kVK_RIGHT)
      direction = 1.0;
    else if (key.VK == kVK_DOWN || key.VK == kVK_LEFT)
      direction = -1.0;
    else
      return false;

    SetValueFromKeyboard(*this, GetValue() + direction * (key.S ? 0.001 : 0.01));
    return true;
  }

  void Draw(IGraphics& g) override
  {
    if (mTravelArc)
      g.DrawArc(ToIColor(gen::kAccent, 220), mKnob.c.x, mKnob.c.y, mKnob.dia * 0.5f + gen::kKnobArcGap, knob::kMinAngle, PointerAngle(),
                nullptr, 2.f);
    DrawPointer(g);
    const float alpha = ReadoutAlpha();
    if (alpha > 0.f)
      DrawReadout(g, alpha);
  }

private:
  static constexpr float kDragTravel = 104.f;
  static constexpr int kFadeMs = 200;

  float PointerAngle() const
  {
    return knob::AngleFromNorm(static_cast<float>(Clip(GetValue(), 0.0, 1.0)));
  }

  void StartLinger()
  {
    const int holdMs = static_cast<int>(gen::kReadoutHoldSec * 1000.f);
    SetAnimation([](IControl* pCaller) {
      if (pCaller->GetAnimationProgress() > 1.0)
        pCaller->OnEndAnimation();
    }, holdMs + kFadeMs);
  }

  float ReadoutAlpha()
  {
    if (mMouseDown || mMouseIsOver)
      return 1.f;
    if (!GetAnimationFunction())
      return 0.f;
    const float holdMs = gen::kReadoutHoldSec * 1000.f;
    const float elapsedMs = static_cast<float>(GetAnimationProgress()) * (holdMs + kFadeMs);
    return Clip(1.f - (elapsedMs - holdMs) / static_cast<float>(kFadeMs), 0.f, 1.f);
  }

  void DrawPointer(IGraphics& g)
  {
    constexpr float kPi = 3.14159265358979323846f;
    const float radius = mKnob.dia * 0.5f;
    const float cap = radius * gen::kKnobCapRatio;
    const float rad = PointerAngle() * (kPi / 180.f);
    const float ux = std::sin(rad);
    const float uy = -std::cos(rad);
    const float ax = mKnob.c.x + ux * cap * gen::kPointerIn;
    const float ay = mKnob.c.y + uy * cap * gen::kPointerIn;
    const float bx = mKnob.c.x + ux * cap * gen::kPointerOut;
    const float by = mKnob.c.y + uy * cap * gen::kPointerOut;
    const float width = 2.f * std::max(radius * gen::kPointerHalfW, 1.1f);

    IStrokeOptions round;
    round.mCapOption = ELineCap::Round;

    // Lit lower edge first, then the dark groove: reads as engraved under the panel light.
    g.PathClear();
    g.PathMoveTo(ax + 0.7f, ay + 0.8f);
    g.PathLineTo(bx + 0.7f, by + 0.8f);
    g.PathStroke(IPattern(IColor(140, 255, 255, 255)), width, round);
    g.PathClear();
    g.PathMoveTo(ax, ay);
    g.PathLineTo(bx, by);
    g.PathStroke(IPattern(IColor(255, 13, 13, 15)), width, round);
  }

  void DrawReadout(IGraphics& g, float alpha)
  {
    const IParam* pParam = GetParam();
    if (!pParam)
      return;

    char value[32] = {};
    const bool live = FormatKnobValue(mKind, *pParam, value, sizeof(value));
    const IText text(gen::kTypeBody, ToIColor(live ? gen::kAccent : gen::kTextDim), type::kReadoutFace,
                     EAlign::Center, EVAlign::Middle);

    IRECT pill = ToIRECT(mKnob.readout);
    if (!mWideReadout)
    {
      IRECT measured = pill;
      g.MeasureText(text, value, measured);
      pill = pill.GetMidHPadded(std::min(pill.W(), measured.W() + 20.f) * 0.5f);
    }

    const IBlend blend(EBlend::Default, alpha);
    g.FillRoundRect(IColor(255, 11, 12, 14), pill, pill.H() * 0.5f, &blend);
    g.DrawRoundRect(ToIColor(gen::kAccent, 115), pill.GetPadded(-0.5f), pill.H() * 0.5f - 0.5f, &blend, 1.f);
    g.DrawText(text, value, pill, &blend);
  }

  gen::Knob mKnob;
  EKnobReadoutKind mKind;
  bool mTravelArc;
  bool mWideReadout;
};

// ---------------------------------------------------------------------------
// A group of keys bound to one stepped parameter: a column (RATIO, METER) or
// a row sharing a track (REVISION, OVERSAMPLING, COLOR BOX). The first
// `numChoices` keys select a value; any further key is an extra the subclass
// handles. A click lands on the nearest key, so the gaps between keys and the
// padding up to the minimum click size all belong to a key.
// ---------------------------------------------------------------------------
class KeyBankControl : public IControl
{
public:
  // `reversed`: the first key is the highest parameter value.
  KeyBankControl(std::vector<IRECT> keys, const gen::Rect& pad, int paramIdx, int numChoices, bool reversed,
                 const IBitmap& litPlate, const IBitmap& hoverPlate, const char* tooltip)
  : IControl(IRECT(), paramIdx)
  , mKeys(std::move(keys))
  , mPad(pad)
  , mNumChoices(numChoices)
  , mReversed(reversed)
  , mLitPlate(litPlate)
  , mHoverPlate(hoverPlate)
  {
    IRECT all = mKeys.front();
    for (const IRECT& key : mKeys)
      all = all.Union(key);
    mRECT = IRECT(all.L - pad.l, all.T - pad.t, all.R + pad.r, all.B + pad.b);
    mTargetRECT = HitRect(all);
    mHorizontal = mKeys.size() > 1 && mKeys[1].L > mKeys[0].L;
    SetTooltip(tooltip);
  }

  void OnRescale() override
  {
    mLitPlate = GetUI()->GetScaledBitmap(mLitPlate);
    mHoverPlate = GetUI()->GetScaledBitmap(mHoverPlate);
  }

  void OnMouseDown(float x, float y, const IMouseMod& mod) override
  {
    const int key = KeyAt(x, y);
    if (key >= mNumChoices)
      OnExtraKey(key);
    else if (key >= 0)
      SetValueFromUserInput(NormForKey(key));
  }

  void OnMouseOver(float x, float y, const IMouseMod& mod) override
  {
    IControl::OnMouseOver(x, y, mod);
    const int key = KeyAt(x, y);
    if (key != mHoverKey)
    {
      mHoverKey = key;
      SetDirty(false);
    }
    if (GetUI())
      GetUI()->SetMouseCursor(ECursor::HAND);
  }

  void OnMouseOut() override
  {
    IControl::OnMouseOut();
    mHoverKey = -1;
    mWheel = 0.f;
    SetDirty(false);
    if (GetUI())
      GetUI()->SetMouseCursor();
  }

  // Trackpads send many small deltas; one key per full notch keeps it steerable.
  void OnMouseWheel(float x, float y, const IMouseMod& mod, float d) override
  {
    mWheel += d;
    if (std::fabs(mWheel) < 1.f)
      return;
    const bool up = mWheel > 0.f;
    mWheel = 0.f;
    StepKey(up == mHorizontal ? 1 : -1);
  }

  bool OnKeyDown(float x, float y, const IKeyPress& key) override
  {
    if (key.VK == kVK_UP)
      StepKey(mHorizontal ? 1 : -1);
    else if (key.VK == kVK_DOWN)
      StepKey(mHorizontal ? -1 : 1);
    else if (key.VK == kVK_LEFT && mHorizontal)
      StepKey(-1);
    else if (key.VK == kVK_RIGHT && mHorizontal)
      StepKey(1);
    else
      return false;
    return true;
  }

  void Draw(IGraphics& g) override
  {
    for (int i = 0; i < static_cast<int>(mKeys.size()); ++i)
    {
      const IRECT& key = mKeys[static_cast<size_t>(i)];
      const IRECT region(key.L - mPad.l, key.T - mPad.t, key.R + mPad.r, key.B + mPad.b);
      if (IsLit(i))
        BlitRegion(g, mLitPlate, region);
      else if (i == mHoverKey)
        BlitRegion(g, mHoverPlate, region);
    }
  }

protected:
  virtual bool IsLit(int key) const { return key == SelectedKey(); }
  virtual void OnExtraKey(int key) {}

  int SelectedKey() const
  {
    const int idx = static_cast<int>(std::lround(GetValue() * (mNumChoices - 1)));
    return mReversed ? mNumChoices - 1 - idx : idx;
  }

private:
  double NormForKey(int key) const
  {
    const int idx = mReversed ? mNumChoices - 1 - key : key;
    return static_cast<double>(idx) / static_cast<double>(mNumChoices - 1);
  }

  void StepKey(int delta)
  {
    const int current = SelectedKey();
    const int next = std::clamp(current + delta, 0, mNumChoices - 1);
    if (next != current)
      SetValueFromKeyboard(*this, NormForKey(next));
  }

  int KeyAt(float x, float y) const
  {
    int best = -1;
    float bestDist = 0.f;
    for (int i = 0; i < static_cast<int>(mKeys.size()); ++i)
    {
      const IRECT& key = mKeys[static_cast<size_t>(i)];
      const float dx = std::max({key.L - x, 0.f, x - key.R});
      const float dy = std::max({key.T - y, 0.f, y - key.B});
      const float dist = dx * dx + dy * dy;
      if (best < 0 || dist < bestDist)
      {
        best = i;
        bestDist = dist;
      }
    }
    return best;
  }

  std::vector<IRECT> mKeys;
  gen::Rect mPad;
  int mNumChoices;
  bool mReversed;
  bool mHorizontal = false;
  IBitmap mLitPlate;
  IBitmap mHoverPlate;
  int mHoverKey = -1;
  float mWheel = 0.f;
};

template <size_t N>
inline std::vector<IRECT> KeyRects(const gen::Rect (&keys)[N])
{
  std::vector<IRECT> out;
  for (const gen::Rect& key : keys)
    out.push_back(ToIRECT(key));
  return out;
}

// ---------------------------------------------------------------------------
// RATIO column plus the ALL key. Hardware order is 20/12/8/4 top to bottom;
// the stable parameter order is 4/8/12/20, so the column is reversed. All
// Buttons In is its own parameter: the ALL key or a Shift-click toggles it
// through the callback, and every ratio key lights while it is on.
// ---------------------------------------------------------------------------
class RatioKeysControl : public KeyBankControl
{
public:
  RatioKeysControl(int paramIdx, const IBitmap& litPlate, const IBitmap& hoverPlate,
                   std::function<void(bool)> onAllButtonsChanged)
  : KeyBankControl(WithAllKey(), gen::kKeyPad, paramIdx, 4, true, litPlate, hoverPlate,
                   "Ratio. ALL or Shift-click: all buttons in.")
  , mOnAllButtonsChanged(std::move(onAllButtonsChanged))
  {}

  void OnMouseDown(float x, float y, const IMouseMod& mod) override
  {
    if (mod.S)
      OnExtraKey(4);
    else
      KeyBankControl::OnMouseDown(x, y, mod);
  }

  void SetAllButtonsIn(bool enabled)
  {
    if (mAllButtonsIn != enabled)
    {
      mAllButtonsIn = enabled;
      SetDirty(false);
    }
  }

protected:
  bool IsLit(int key) const override { return mAllButtonsIn || (key < 4 && key == SelectedKey()); }

  void OnExtraKey(int key) override
  {
    mAllButtonsIn = !mAllButtonsIn;
    if (mOnAllButtonsChanged)
      mOnAllButtonsChanged(mAllButtonsIn);
    SetDirty(false);
  }

private:
  static std::vector<IRECT> WithAllKey()
  {
    std::vector<IRECT> keys = KeyRects(gen::kRatioKeys);
    keys.push_back(ToIRECT(gen::kRatioAll));
    return keys;
  }

  bool mAllButtonsIn = false;
  std::function<void(bool)> mOnAllButtonsChanged;
};

// ---------------------------------------------------------------------------
// Piecewise-linear map from dB on the printed scale {-20,-10,-7,-5,-3,0,+1,+2,+3}
// to arc position t = i / 8 so the needle and the peak marker meet every tick.
// ---------------------------------------------------------------------------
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

// ---------------------------------------------------------------------------
// The GR / VU meter. Bezel, dial and scale are in the faceplate bitmap; this
// draws the mode text, the peak marker and the needle, then lays the baked
// movement cover and glass on top. The needle is a standard VU movement
// (ui/NeedleSpring.h) stepped by real elapsed time, so it moves the same at
// any frame rate and keeps settling after the audio stops.
// ---------------------------------------------------------------------------
class VuMeterControl : public IControl
{
public:
  VuMeterControl(const IRECT& bounds, int meterModeParamIdx, const IBitmap& topPlate)
  : IControl(bounds, meterModeParamIdx), mTopPlate(topPlate)
  {
    mIgnoreMouse = true;
    mPeakOut.value = kSilenceDb;
  }

  void OnRescale() override { mTopPlate = GetUI()->GetScaledBitmap(mTopPlate); }

  void OnMsgFromDelegate(int msgTag, int dataSize, const void* pData) override
  {
    if (msgTag == ISender<2>::kUpdateMessage && dataSize == static_cast<int>(sizeof(ISenderData<2, float>)))
    {
      const auto* pTyped = reinterpret_cast<const ISenderData<2, float>*>(pData);
      mGrDb = std::fabs(pTyped->vals[0]);
      mOutputDb = pTyped->vals[1];
      SetDirty(false);
    }
  }

  bool IsDirty() override { return mMoving || IControl::IsDirty(); }

  void Draw(IGraphics& g) override
  {
    constexpr float kPi = 3.14159265358979323846f;
    const int mode = static_cast<int>(std::round(GetValue() * 3.0));
    const bool grMode = mode == 0;
    const bool meterOff = mode == 3;
    const float referenceDb = mode == 1 ? -14.f : -18.f;

    // An unpowered movement rests at the left stop.
    const float target = meterOff ? 0.f : grMode ? VuScaleToFrac(-mGrDb) : VuScaleToFrac(mOutputDb - referenceDb);
    Advance(target);

    const IRECT face = ToIRECT(gen::kMeterFace);
    const float px = gen::kMeterPivot.x;
    const float py = gen::kMeterPivot.y;
    const float sweep = gen::kMeterSweepDeg * (kPi / 180.f);
    const IColor ink = ToIColor(gen::kMeterInk);
    char buf[16];

    if (!meterOff)
    {
      g.DrawText(IText(gen::kTypeLabel, ink, type::kPanelBold, EAlign::Near, EVAlign::Middle), grMode ? "GR" : "VU",
                 IRECT(face.L + 12.f, face.B - 20.f, face.L + 60.f, face.B - 4.f));

      if (grMode)
      {
        if (mGrDb < 0.05f)
          std::snprintf(buf, sizeof(buf), "0.0 dB");
        else
          std::snprintf(buf, sizeof(buf), "-%.1f dB", static_cast<double>(mGrDb));
      }
      else if (mOutputDb <= kSilenceDb)
        std::snprintf(buf, sizeof(buf), "-inf dB");
      else
        std::snprintf(buf, sizeof(buf), "%.1f dB", static_cast<double>(mOutputDb));
      g.DrawText(IText(gen::kTypeLabel, ink, type::kPanelBold, EAlign::Far, EVAlign::Middle),
                 buf, IRECT(face.R - 80.f, face.B - 20.f, face.R - 12.f, face.B - 4.f));

      // Peak marker just inside the arc, when compression or signal is present.
      if ((grMode && mPeakGr.value > 0.2f) || (!grMode && mPeakOut.value > -60.f))
      {
        const float peakFrac = grMode ? VuScaleToFrac(-mPeakGr.value) : VuScaleToFrac(mPeakOut.value - referenceDb);
        const float rad = -sweep + 2.f * sweep * peakFrac;
        const float r = gen::kMeterArcR - 6.f;
        // Under the needle the marker is only a smudge.
        if (std::fabs(peakFrac - mSpring.position) > 0.03f)
          g.FillCircle(ToIColor(gen::kDanger, 220), px + r * std::sin(rad), py - r * std::cos(rad), 2.2f);
      }

      if (!grMode && mOutputDb - referenceDb > 0.f)
        g.FillCircle(ToIColor(gen::kDanger), face.R - 12.f, face.T + 12.f, 3.2f);
    }
    else
    {
      g.DrawText(IText(gen::kTypeLabel, ink, type::kPanelBold, EAlign::Near, EVAlign::Middle), "OFF",
                 IRECT(face.L + 12.f, face.B - 20.f, face.L + 60.f, face.B - 4.f));
    }

    // The pivot sits below the window, so the needle is clipped to the dial.
    const float frac = Clip(mSpring.position, -0.04f, 1.04f);
    const float rad = -sweep + 2.f * sweep * frac;
    const float tipX = px + gen::kMeterNeedleLen * std::sin(rad);
    const float tipY = py - gen::kMeterNeedleLen * std::cos(rad);
    g.PathClipRegion(face);
    g.DrawLine(IColor(70, 0, 0, 0), px + 3.f, py + 4.f, tipX + 3.f, tipY + 4.f, nullptr, 2.4f);
    g.DrawLine(IColor(255, 26, 18, 13), px, py, tipX, tipY, nullptr, 1.5f);
    g.PathClipRegion();

    if (meterOff)
      g.FillRoundRect(IColor(125, 16, 14, 12), face, 3.f);

    g.DrawBitmap(mTopPlate, mRECT, 0, 0);
  }

private:
  static constexpr float kSilenceDb = -120.f;

  void Advance(float target)
  {
    const auto now = std::chrono::steady_clock::now();
    if (!mStarted)
    {
      mStarted = true;
      mSpring.Snap(target);
    }
    else
    {
      // Capped so a window that was hidden for a while does not fling the needle.
      const float dt = std::min(std::chrono::duration<float>(now - mLastDraw).count(), 0.25f);
      mSpring.Step(target, dt);
      mPeakGr.Step(mGrDb, dt);
      mPeakOut.Step(mOutputDb, dt);
    }
    mLastDraw = now;
    mMoving = std::fabs(mSpring.position - target) > 5.0e-4f || std::fabs(mSpring.velocity) > 5.0e-4f ||
              mPeakGr.value - mGrDb > 0.05f || mPeakOut.value - mOutputDb > 0.05f;
  }

  IBitmap mTopPlate;
  NeedleSpring mSpring;
  PeakHold mPeakGr;
  PeakHold mPeakOut;
  float mGrDb = 0.f;
  float mOutputDb = kSilenceDb;
  std::chrono::steady_clock::time_point mLastDraw;
  bool mStarted = false;
  bool mMoving = false;
};

// ---------------------------------------------------------------------------
// Toolbar drop-down (presets, window scale). The key and its chevron are in
// the faceplate bitmap; this draws the current item and opens the menu.
// ---------------------------------------------------------------------------
class DropdownControl : public IControl
{
public:
  DropdownControl(const gen::Rect& bounds, const IBitmap& hoverPlate, const char* placeholder,
                  std::vector<std::string> items, std::function<void(int)> onSelect, const char* tooltip)
  : IControl(Padded(bounds, gen::kKeyPad))
  , mKey(ToIRECT(bounds))
  , mHoverPlate(hoverPlate)
  , mPlaceholder(placeholder)
  , mItems(std::move(items))
  , mOnSelect(std::move(onSelect))
  {
    mTargetRECT = HitRect(mKey);
    SetTooltip(tooltip);
  }

  void OnRescale() override { mHoverPlate = GetUI()->GetScaledBitmap(mHoverPlate); }

  void SetCurrent(int idx)
  {
    if (idx == mCurrentIdx)
      return;
    mCurrentIdx = idx;
    SetDirty(false);
  }

  void Draw(IGraphics& g) override
  {
    if (mMouseIsOver)
      BlitRegion(g, mHoverPlate, mRECT);

    const bool valid = mCurrentIdx >= 0 && mCurrentIdx < static_cast<int>(mItems.size());
    const char* label = valid ? mItems[static_cast<size_t>(mCurrentIdx)].c_str() : mPlaceholder.c_str();
    g.DrawText(IText(gen::kTypeLabel, ToIColor(gen::kText), type::kPanelBold, EAlign::Near, EVAlign::Middle), label,
               IRECT(mKey.L + 10.f, mKey.T, mKey.R - 22.f, mKey.B));
  }

  void OnMouseOver(float x, float y, const IMouseMod& mod) override
  {
    IControl::OnMouseOver(x, y, mod);
    if (GetUI())
      GetUI()->SetMouseCursor(ECursor::HAND);
  }

  void OnMouseOut() override
  {
    IControl::OnMouseOut();
    if (GetUI())
      GetUI()->SetMouseCursor();
  }

  void OnMouseDown(float x, float y, const IMouseMod& mod) override
  {
    mMenu.Clear();
    for (const auto& item : mItems)
      mMenu.AddItem(item.c_str());
    if (mCurrentIdx >= 0 && mCurrentIdx < static_cast<int>(mItems.size()))
      mMenu.CheckItemAlone(mCurrentIdx);

    if (auto* pUI = GetUI())
      pUI->CreatePopupMenu(*this, mMenu, mKey);
  }

  void OnPopupMenuSelection(IPopupMenu* pSelectedMenu, int /*valIdx*/) override
  {
    if (!pSelectedMenu)
      return;
    const int idx = pSelectedMenu->GetChosenItemIdx();
    if (idx < 0)
      return;
    SetCurrent(idx);
    if (mOnSelect)
      mOnSelect(idx);
  }

private:
  IRECT mKey;
  IBitmap mHoverPlate;
  std::string mPlaceholder;
  std::vector<std::string> mItems;
  std::function<void(int)> mOnSelect;
  int mCurrentIdx = -1;
  // A member because macOS opens the menu asynchronously, after OnMouseDown() has returned.
  IPopupMenu mMenu;
};

} // namespace ds
} // namespace eon
