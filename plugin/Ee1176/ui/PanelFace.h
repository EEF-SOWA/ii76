#pragma once

/*
============================================================================
 EE-1176 panel face — layout geometry + the aged faceplate painter.

 Every rectangle on the panel is computed here so the faceplate drawing and
 the control placement can never disagree. Proportions follow the measured
 reference grids in quality/ui-hardware-2026-09-30/ (a photograph of a real
 1176-family unit overlaid with a measuring grid); the materials come from
 ui/DesignSystem.h.

 The faceplate is drawn ONCE into a cached IGraphics layer by
 FaceplateControl — the crackle/wear passes cost too much to run per frame.
============================================================================
*/

#include "ui/DesignSystem.h"

namespace eon {
namespace ds {

// ---------------------------------------------------------------------------
// Panel geometry
// ---------------------------------------------------------------------------
struct PanelLayout
{
  IRECT bounds, leftEar, rightEar, face, main, modern, meterBay, badge;
  IRECT inputKnob, outputKnob, attackKnob, releaseKnob, meter, meterSwitch;
  IRECT ratioSwitch, ratioLabels, ratioButtons;
  IRECT meterModeSlot, meterModeLabels;
  IRECT mixKnob, headroomKnob, tiltKnob, colorSwitch, osSwitch, revisionSwitch, presetBtn;
  IRECT ratioDivider, meterDivider;
  std::string buildInfo;
};

inline PanelLayout MakePanelLayout(const IRECT& bounds)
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

  const IRECT inputCol = Col(0.014f, 0.162f);
  const IRECT outputCol = Col(0.168f, 0.316f);
  const IRECT timingCol = Col(0.324f, 0.422f);
  const IRECT ratioCol = Col(0.430f, 0.530f);
  L.meterBay = Col(0.542f, 0.788f);
  const IRECT meterModeCol = Col(0.794f, 0.866f);
  const IRECT identityCol = Col(0.872f, 0.986f);

  // Input/Output are the primary hero knobs; sized so adjacent 48..0 scale
  // rings maintain a clear gap and leave room below for legends and readouts.
  const float bigSize = std::min(inputCol.W() * 0.80f, L.main.H() * 0.50f);
  const float smallSize = std::min(timingCol.W() * 0.72f, L.main.H() * 0.28f);
  L.inputKnob = inputCol.GetCentredInside(bigSize).GetVShifted(-18.f);
  L.outputKnob = outputCol.GetCentredInside(bigSize).GetVShifted(-18.f);
  L.attackKnob = timingCol.GetFromTop(L.main.H() * 0.50f).GetCentredInside(smallSize).GetVShifted(2.f);
  L.releaseKnob = timingCol.GetFromBottom(L.main.H() * 0.50f).GetCentredInside(smallSize).GetVShifted(-2.f);

  {
    const IRECT ratioBox(ratioCol.L, L.main.T + 30.f, ratioCol.R, L.main.T + 214.f);
    const float labelW = std::max(ratioBox.W() * 0.36f, 30.f);
    L.ratioLabels = IRECT(ratioBox.L, ratioBox.T, ratioBox.L + labelW, ratioBox.B);
    L.ratioButtons = ratioBox.GetReducedFromLeft(labelW);
    L.ratioSwitch = IRECT(ratioBox.L, ratioBox.T, ratioBox.R, ratioBox.B + 32.f);
  }
  {
    const float meterW = std::min(246.f, L.meterBay.W() * 0.90f);
    const float meterH = 148.f;
    const float meterL = L.meterBay.MW() - meterW * 0.5f;
    L.meter = IRECT(meterL, L.main.T + 26.f, meterL + meterW, L.main.T + 26.f + meterH);
  }
  {
    const IRECT box(meterModeCol.L, L.main.T + 30.f, meterModeCol.R, L.main.T + 214.f);
    const float slotW = std::max(L.main.W() * 0.022f, 20.f);
    const float labelGap = 8.f;
    const float labelW = std::max(box.W() - slotW - labelGap, 32.f);
    L.meterModeSlot = IRECT(box.L + 2.f, box.T, box.L + 2.f + slotW, box.B);
    L.meterModeLabels = IRECT(L.meterModeSlot.R + labelGap, box.T,
                              L.meterModeSlot.R + labelGap + labelW, box.B);
    L.meterSwitch = IRECT(L.meterModeSlot.L, box.T, L.meterModeLabels.R, box.B);
  }
  L.badge = IRECT(identityCol.L + 8.f, L.main.T + 36.f, identityCol.R - 8.f, L.main.T + 150.f);
  L.revisionSwitch = IRECT(identityCol.L + 10.f, L.main.T + 194.f, identityCol.R - 10.f, L.main.T + 224.f);

  // Modern strip: top 18 px holds section labels cleanly inside the strip,
  // bottom 40 px holds equal-pitch knobs with inline readouts and switches.
  const float ctrlTop = L.modern.T + 20.f;
  const float modernKnob = 36.f;
  const float modernPitch = 136.f;
  const float mixX = L.modern.L + 92.f;
  L.mixKnob = IRECT(mixX, ctrlTop, mixX + modernKnob, ctrlTop + modernKnob);
  L.headroomKnob = IRECT(mixX + modernPitch, ctrlTop, mixX + modernPitch + modernKnob, ctrlTop + modernKnob);
  L.tiltKnob = IRECT(mixX + modernPitch * 2.f, ctrlTop, mixX + modernPitch * 2.f + modernKnob, ctrlTop + modernKnob);
  L.colorSwitch = IRECT(L.modern.L + 506.f, ctrlTop + 3.f, L.modern.L + 610.f, ctrlTop + 33.f);
  L.osSwitch = IRECT(L.modern.L + 634.f, ctrlTop + 3.f, L.modern.L + 766.f, ctrlTop + 33.f);
  L.presetBtn = IRECT(L.modern.R - 178.f, L.modern.T + 12.f, L.modern.R - 16.f, L.modern.T + 42.f);

  L.ratioDivider = IRECT(ratioCol.R + 6.f, L.main.T + 14.f, ratioCol.R + 6.f, L.main.B - 14.f);
  L.meterDivider = IRECT(Col(0.869f, 0.869f).L, L.main.T + 14.f, Col(0.869f, 0.869f).L, L.main.B - 14.f);
  return L;
}

// ---------------------------------------------------------------------------
// Knob scale rings. The hardware prints its scale as a ring of numerals with
// small round DOTS between them — tick strokes are what generic software
// knobs use, and they read as software at a glance.
// ---------------------------------------------------------------------------
inline void DrawPanelScaleRing(IGraphics& g, const IRECT& knobR,
                               const std::vector<const char*>& labels, bool smallKnob)
{
  using namespace color;
  using namespace type;
  const float cx = knobR.MW();
  const float cy = knobR.MH();
  const float W = knobR.W();
  const float rDot = W * (smallKnob ? 0.44f : 0.435f);
  const float rNum = W * (smallKnob ? 0.55f : 0.535f);
  const int n = static_cast<int>(labels.size());

  IText numStyle(smallKnob ? kScaleNum : kScaleNum + 0.5f, kInkDim, kPanel, EAlign::Center, EVAlign::Middle);

  for (int i = 0; i < n; ++i)
  {
    const float t = static_cast<float>(i) / static_cast<float>(n - 1);
    const float ang = (knob::kMinAngle + t * (knob::kMaxAngle - knob::kMinAngle)) * (3.14159265358979323846f / 180.f);
    const float s = std::sin(ang);
    const float c = std::cos(ang);
    const bool major = labels[static_cast<size_t>(i)][0] != '\0';
    if (major)
    {
      const float dx = cx + rNum * s;
      const float dy = cy - rNum * c;
      g.DrawText(numStyle, labels[static_cast<size_t>(i)],
                 IRECT(dx - 11.f, dy - 8.f, dx + 11.f, dy + 8.f));
    }
    else
    {
      // Dot marker: printed ink on the panel, with a one-pixel highlight on
      // its upper edge implying the ink sits proud of the lacquer.
      const float dx = cx + rDot * s;
      const float dy = cy - rDot * c;
      g.FillCircle(IColor(110, 0, 0, 0), dx + 0.4f, dy + 0.6f, 1.6f);
      g.FillCircle(IColor(255, kInkDim.R, kInkDim.G, kInkDim.B), dx, dy, 1.5f);
      g.FillCircle(IColor(90, 255, 255, 255), dx - 0.4f, dy - 0.5f, 0.6f);
    }
  }
}

// The hardware prints an infinity mark in the open sector at the bottom of
// the Input/Output scales.
inline void DrawInfinityMark(IGraphics& g, const IRECT& knobR)
{
  using namespace color;
  using namespace type;
  const float cx = knobR.MW();
  const float cy = knobR.MH();
  const float rad = (knob::kMinAngle - 14.f) * (3.14159265358979323846f / 180.f);
  const float rInf = knobR.W() * 0.535f;
  const float ix = cx + rInf * std::sin(rad);
  const float iy = cy - rInf * std::cos(rad);
  g.DrawText(IText(kScaleNum, kInkDim, kPanel, EAlign::Center), "\xE2\x88\x9E",
             IRECT(ix - 9.f, iy - 7.f, ix + 9.f, iy + 7.f));
}

// ---------------------------------------------------------------------------
// The polished-aluminium dome knob. Measured off a real 1176: the Input and
// Output controls are bright metal DOMES sitting straight on the panel with a
// fine fluted rim, not black mouldings with a separate cap. The pointer is a
// thin dark radial line engraved across the dome.
// ---------------------------------------------------------------------------
inline void DrawDomeKnobBody(IGraphics& g, const IRECT& r, bool smallKnob)
{
  using namespace color;
  using namespace mat;
  const float cx = r.MW();
  const float cy = r.MH();
  const float rBody = r.W() * (smallKnob ? 0.375f : 0.38f);

  ContactShadow(g, cx, cy, rBody, smallKnob ? 6.f : 8.f);

  // Seat: a dark ring where the dome meets the panel — the panel's own
  // occlusion shadow, and the strongest single depth cue on the part.
  g.FillCircle(IColor(255, kKnobDeep.R, kKnobDeep.G, kKnobDeep.B), cx, cy + rBody * 0.06f, rBody * 1.045f);

  // Fluted rim. Fine machined teeth ring the dome's base.
  // 홈을 얇게: 안쪽 반경을 0.94로 올려 플루트 띠 폭을 줄인다. UAD 돔에서
  // 홈은 "질감"으로만 읽히고 형태를 나누지 않는다.
  KnurlRing(g, cx, cy, rBody * 0.94f, rBody * 1.02f, smallKnob ? 56 : 72);

  // The dome itself. Radial shading aimed up-left reads as a convex metal
  // surface; the far side falls to near-black where it turns away.
  g.PathEllipse(cx, cy, rBody, rBody);
  g.PathFill(IPattern::CreateRadialGradient(cx - rBody * 0.34f, cy - rBody * 0.40f, rBody * 1.55f,
    // UAD 돔은 상단이 거의 순백에 가깝고, 어두운 쪽도 뭉개지지 않는다.
    // 중간 정지점을 뒤로 밀어 밝은 면적을 넓힌다.
    {{IColor(255, kKnobHi.R, kKnobHi.G, kKnobHi.B), 0.f},
     {IColor(255, kKnobHi.R, kKnobHi.G, kKnobHi.B), 0.18f},
     {IColor(255, kKnobMid.R, kKnobMid.G, kKnobMid.B), 0.50f},
     {IColor(255, kKnobLo.R, kKnobLo.G, kKnobLo.B), 0.82f},
     {IColor(255, kKnobDeep.R, kKnobDeep.G, kKnobDeep.B), 1.f}}));
  g.DrawCircle(IColor(255, 74, 72, 68), cx, cy, rBody, nullptr, 1.f);

  // A broad sheen across the shoulder of the dome, running along the arc —
  // the radial fill above cannot produce this, the shoulder is its own
  // surface and needs its own highlight.
  constexpr float kPi = 3.14159265358979323846f;
  const int sheen = smallKnob ? 10 : 14;
  for (int i = 0; i < sheen; ++i)
  {
    const float t = static_cast<float>(i) / static_cast<float>(sheen - 1);
    const float a = (-155.f + t * 95.f) * (kPi / 180.f);
    const int alpha = static_cast<int>(34.f * (1.f - std::fabs(t * 2.f - 1.f)));
    if (alpha <= 1)
      continue;
    g.DrawLine(IColor(alpha, 240, 238, 232),
               cx + rBody * 0.72f * std::sin(a), cy - rBody * 0.72f * std::cos(a),
               cx + rBody * 0.97f * std::sin(a), cy - rBody * 0.97f * std::cos(a), nullptr, 2.f);
  }

  // Crisp specular rim on the lit shoulder, and a faint bounce on the dark
  // side from light coming back off the faceplate.
  SpecularRim(g, cx, cy, rBody * 0.985f, rBody * 0.10f, 0.75f, -125.f, 130.f);
  SpecularRim(g, cx, cy, rBody * 0.985f, rBody * 0.08f, 0.20f, 70.f, 70.f);

  // Age: a few micro scratches across the dome, deterministic so they never
  // move. A polished knob that has spent decades in racks is not pristine.
  unsigned seed = smallKnob ? 0x51ABu : 0xC0DEu;
  const int nScratch = smallKnob ? 3 : 5;
  for (int i = 0; i < nScratch; ++i)
  {
    const float a0 = RandRange(seed, 0.f, 6.28318f);
    const float r0 = RandRange(seed, rBody * 0.25f, rBody * 0.9f);
    const float len = RandRange(seed, rBody * 0.10f, rBody * 0.3f);
    g.DrawLine(IColor(26, 255, 255, 252),
               cx + r0 * std::sin(a0), cy - r0 * std::cos(a0),
               cx + (r0 + len) * std::sin(a0), cy - (r0 + len) * std::cos(a0), nullptr, 0.7f);
  }
}

inline void DrawDomeKnobPointer(IGraphics& g, const IRECT& r, float angDeg, bool smallKnob = false, bool hovered = false)
{
  using namespace color;
  constexpr float kPi = 3.14159265358979323846f;
  const float cx = r.MW();
  const float cy = r.MH();
  const float rBody = r.W() * (smallKnob ? 0.375f : 0.38f);
  const float ang = angDeg * (kPi / 180.f);
  const float s = std::sin(ang);
  const float c = std::cos(ang);

  if (hovered)
    g.DrawCircle(IColor(145, kLampAmber.R, kLampAmber.G, kLampAmber.B), cx, cy, rBody + 1.5f, nullptr, 1.4f);

  // Engraved radial pointer: a dark groove with a hairline of light along one
  // flank. On the real dome this reads as a scribed index line.
  const float rIn = rBody * 0.24f;
  const float rOut = rBody * 0.93f;
  g.DrawLine(IColor(220, 26, 24, 21),
             cx + rIn * s, cy - rIn * c, cx + rOut * s, cy - rOut * c, nullptr, smallKnob ? 2.1f : 2.6f);
  g.DrawLine(IColor(160, 255, 255, 252),
             cx + rIn * s - c * 0.9f, cy - rIn * c - s * 0.9f,
             cx + rOut * s - c * 0.9f, cy - rOut * c - s * 0.9f, nullptr, 0.7f);
  // A small dark hub where the line is deepest.
  g.FillCircle(IColor(175, 30, 28, 25), cx + rIn * s * 0.9f, cy - rIn * c * 0.9f, rBody * 0.055f);
}

// ---------------------------------------------------------------------------
// Rack ear: brushed aluminium flange with fasteners and age.
// ---------------------------------------------------------------------------
inline void DrawRackEar(IGraphics& g, const IRECT& ear, bool rightSide, unsigned seed)
{
  using namespace color;
  using namespace mat;
  using namespace type;

  g.PathRect(ear);
  g.PathFill(IPattern::CreateLinearGradient(ear, EDirection::Horizontal,
    {{kAluHi, 0.f}, {kAluMid, 0.45f}, {kAluLo, 1.f}}));
  BrushedAluminium(g, ear, seed);

  // Occlusion where the ear meets the faceplate.
  g.DrawLine(IColor(255, 0, 0, 0), rightSide ? ear.L : ear.R, ear.T, rightSide ? ear.L : ear.R, ear.B, nullptr, 2.f);

  for (float cy : {ear.T + ear.H() * 0.20f, ear.B - ear.H() * 0.20f})
  {
    const float cx = ear.MW();
    const float rr = std::min(ear.W(), ear.H()) * 0.13f;
    ContactShadow(g, cx, cy, rr, 1.6f);
    g.FillCircle(kScrewHead, cx, cy, rr);
    g.DrawCircle(kScrewHi, cx, cy, rr, nullptr, 1.f);
    // Phillips cross, slightly worn.
    g.DrawLine(IColor(150, 26, 25, 23), cx - rr * 0.66f, cy, cx + rr * 0.66f, cy, nullptr, 1.1f);
    g.DrawLine(IColor(150, 26, 25, 23), cx, cy - rr * 0.66f, cx, cy + rr * 0.66f, nullptr, 1.1f);
    SpecularRim(g, cx, cy, rr * 0.9f, rr * 0.24f, 0.5f, -125.f, 120.f);
    // A fleck of oxidation at the slot.
    g.FillCircle(IColor(90, kRust.R, kRust.G, kRust.B), cx + rr * 0.5f, cy + rr * 0.3f, rr * 0.18f);
  }
  EdgeWear(g, ear, seed, 22);
}

// ---------------------------------------------------------------------------
// The aged faceplate. Cached once into a layer by FaceplateControl.
// ---------------------------------------------------------------------------
inline void DrawPanel(IGraphics& g, const PanelLayout& L, bool revA)
{
  using namespace color;
  using namespace mat;
  using namespace type;

  DrawRackEar(g, L.leftEar, false, 0xA17Cu);
  DrawRackEar(g, L.rightEar, true, 0xB33Du);

  // Face stock. Rev E is the blackface crackle lacquer; Rev A carries the
  // same lacquer with a warmer cast.
  FillGradient(g, IPattern::CreateLinearGradient(L.face, EDirection::Vertical,
    {{revA ? kFaceWarm : kFaceTop, 0.f}, {kFaceMid, 0.34f}, {kFaceBot, 1.f}}), L.face);

  unsigned seed = 0x1176u;
  CracklePaint(g, L.face, seed, 620, 340);
  Patina(g, L.face, seed, 16, kPatina);
  Scratches(g, L.face, seed, 70);
  Dust(g, L.face, seed, 240, 40);
  EdgeWear(g, L.face, seed, 90);

  // A single broad sheen sweeping the upper face, as the one light source
  // reflects off the lacquer.
  FillGradient(g, IPattern::CreateLinearGradient(L.face, EDirection::Vertical,
    {{IColor(0, 255, 255, 255), 0.f}, {IColor(14, 226, 232, 240), 0.20f},
     {IColor(0, 255, 255, 255), 0.46f}}), L.face);

  // Meter bay: Rev E Blackface uses recessed dark slate charcoal so the warm
  // amber VU meter is the undisputed hero; Rev A Bluestripe wears the aged
  // ultramarine stripe.
  if (revA)
  {
    FillGradient(g, IPattern::CreateLinearGradient(L.meterBay, EDirection::Vertical,
      {{kStripeHi, 0.f}, {kStripeLo, 1.f}}), L.meterBay);
    Patina(g, L.meterBay, seed, 6, kPatina);
    Scratches(g, L.meterBay, seed, 18);
    g.DrawLine(kStripeEdge, L.meterBay.L, L.meterBay.T, L.meterBay.L, L.meterBay.B, nullptr, 2.f);
    g.DrawLine(kStripeEdge, L.meterBay.R, L.meterBay.T, L.meterBay.R, L.meterBay.B, nullptr, 2.f);
  }
  else
  {
    FillGradient(g, IPattern::CreateLinearGradient(L.meterBay, EDirection::Vertical,
      {{IColor(255, 31, 32, 36), 0.f}, {IColor(255, 19, 20, 23), 1.f}}), L.meterBay);
    g.DrawLine(IColor(90, 0, 0, 0), L.meterBay.L, L.meterBay.T, L.meterBay.L, L.meterBay.B, nullptr, 1.5f);
    g.DrawLine(IColor(90, 0, 0, 0), L.meterBay.R, L.meterBay.T, L.meterBay.R, L.meterBay.B, nullptr, 1.5f);
    g.DrawLine(IColor(28, 255, 255, 255), L.meterBay.L + 1.5f, L.meterBay.T, L.meterBay.L + 1.5f, L.meterBay.B, nullptr, 1.f);
  }
  Dust(g, L.meterBay, seed, 50, 24);

  // Modern extension strip: a milled inset rail so it reads as part of the
  // same chassis rather than a web footer.
  FillGradient(g, IPattern::CreateLinearGradient(L.modern, EDirection::Vertical,
    {{IColor(255, 16, 17, 20), 0.f}, {IColor(255, 9, 10, 13), 1.f}}), L.modern);
  g.DrawLine(IColor(52, 255, 255, 255), L.modern.L, L.modern.T, L.modern.R, L.modern.T, nullptr, 1.f);
  g.DrawLine(IColor(130, 0, 0, 0), L.modern.L, L.modern.T + 1.f, L.modern.R, L.modern.T + 1.f, nullptr, 1.f);
  Dust(g, L.modern, seed, 60, 26);

  g.DrawLine(kInkFaint, L.ratioDivider.L, L.ratioDivider.T, L.ratioDivider.R, L.ratioDivider.B, nullptr, 1.f);
  g.DrawLine(kInkFaint, L.meterDivider.L, L.meterDivider.T, L.meterDivider.R, L.meterDivider.B, nullptr, 1.f);

  // Printed scales: numerals with round dot markers, exactly as the hardware
  // panel does for every one of its four knobs.
  DrawPanelScaleRing(g, L.inputKnob, {"48", "", "36", "", "30", "", "24", "", "18", "", "12", "", "6", "", "0"}, false);
  DrawPanelScaleRing(g, L.outputKnob, {"48", "", "36", "", "30", "", "24", "", "18", "", "12", "", "6", "", "0"}, false);
  DrawInfinityMark(g, L.inputKnob);
  DrawInfinityMark(g, L.outputKnob);
  DrawPanelScaleRing(g, L.attackKnob, {"1", "", "", "3", "", "", "5", "", "", "7"}, true);
  DrawPanelScaleRing(g, L.releaseKnob, {"1", "", "", "3", "", "", "5", "", "", "7"}, true);

  // Silkscreen legends — placed in clean bands with zero overlap.
  const IText legend(kLegend, kInk, kPanelBold, EAlign::Center, EVAlign::Middle);
  const IText section(kSection, kInkDim, kPanelBold, EAlign::Center, EVAlign::Middle);
  const IText micro(kMicro, kInkDim, kPanel, EAlign::Center, EVAlign::Middle);
  const IText badgeSub(kScaleNum, kInkDim, kPanel, EAlign::Center, EVAlign::Middle);

  SilkscreenText(g, legend, "INPUT", IRECT(L.inputKnob.L, L.inputKnob.B + 14.f, L.inputKnob.R, L.inputKnob.B + 32.f));
  SilkscreenText(g, legend, "OUTPUT", IRECT(L.outputKnob.L, L.outputKnob.B + 14.f, L.outputKnob.R, L.outputKnob.B + 32.f));
  SilkscreenText(g, section, "ATTACK", IRECT(L.attackKnob.L - 12.f, L.main.T + 8.f, L.attackKnob.R + 12.f, L.main.T + 22.f));
  SilkscreenText(g, section, "RELEASE", IRECT(L.releaseKnob.L - 12.f, L.main.T + 136.f, L.releaseKnob.R + 12.f, L.main.T + 150.f));
  SilkscreenText(g, micro, "SLO", IRECT(L.attackKnob.L, L.attackKnob.B - 5.f, L.attackKnob.R, L.attackKnob.B + 6.f));
  SilkscreenText(g, section, "RATIO", IRECT(L.ratioSwitch.L, L.main.T + 8.f, L.ratioSwitch.R, L.main.T + 22.f));
  SilkscreenText(g, section, "METER", IRECT(L.meterSwitch.L, L.main.T + 8.f, L.meterSwitch.R, L.main.T + 22.f));

  // Identity badge — the project's own mark, no third-party trade dress.
  const IRECT diamond = IRECT(L.badge.MW() - 25.f, L.badge.T + 18.f, L.badge.MW() + 25.f, L.badge.T + 50.f);
  g.PathMoveTo(diamond.MW(), diamond.T);
  g.PathLineTo(diamond.R, diamond.MH());
  g.PathLineTo(diamond.MW(), diamond.B);
  g.PathLineTo(diamond.L, diamond.MH());
  g.PathClose();
  g.PathStroke(kInkDim, 1.5f);
  SilkscreenText(g, IText(17.f, kInk, kPanelBold, EAlign::Center, EVAlign::Middle), "E", diamond);
  SilkscreenText(g, badgeSub, revA ? "REV A  BLUESTRIPE" : "REV E  BLACKFACE",
                 IRECT(L.badge.L - 6.f, diamond.B + 16.f, L.badge.R + 6.f, diamond.B + 32.f));
  SilkscreenText(g, section, "REVISION",
                 IRECT(L.revisionSwitch.L, L.revisionSwitch.T - 18.f, L.revisionSwitch.R, L.revisionSwitch.T - 4.f));

  SilkscreenText(g, IText(kProduct, revA ? IColor(255, 206, 220, 244) : kInkDim, kPanel, EAlign::Center, EVAlign::Middle),
                 "1176 FET LIMITING AMPLIFIER", IRECT(L.meterBay.L, L.meter.B + 14.f, L.meterBay.R, L.meter.B + 28.f));
  SilkscreenText(g, IText(kBrand, kInk, kPanelBold, EAlign::Center, EVAlign::Middle), "EON Audio",
                 IRECT(L.meterBay.L, L.meter.B + 30.f, L.meterBay.R, L.meter.B + 58.f));

  // Modern strip legends — all sit cleanly inside L.modern (y >= L.modern.T + 5).
  const float mLabelT = L.modern.T + 5.f;
  const float mLabelB = L.modern.T + 18.f;
  const IText modernTag(kScaleNum, kInkFaint, kPanelBold, EAlign::Near, EVAlign::Middle);
  const IText modernLbl(kScaleNum, kInkDim, kPanelBold, EAlign::Center, EVAlign::Middle);
  SilkscreenText(g, modernTag, "MODERN", IRECT(L.modern.L + 14.f, L.modern.T, L.modern.L + 84.f, L.modern.B));
  SilkscreenText(g, modernLbl, "MIX", IRECT(L.mixKnob.L - 4.f, mLabelT, L.mixKnob.R + 36.f, mLabelB));
  SilkscreenText(g, modernLbl, "HEADROOM", IRECT(L.headroomKnob.L - 4.f, mLabelT, L.headroomKnob.R + 40.f, mLabelB));
  SilkscreenText(g, modernLbl, "SC TILT", IRECT(L.tiltKnob.L - 4.f, mLabelT, L.tiltKnob.R + 34.f, mLabelB));
  SilkscreenText(g, modernLbl, "COLOR BOX", IRECT(L.colorSwitch.L, mLabelT, L.colorSwitch.R, mLabelB));
  SilkscreenText(g, modernLbl, "OVERSAMPLING", IRECT(L.osSwitch.L, mLabelT, L.osSwitch.R, mLabelB));
  g.DrawText(IText(kMicro, kInkFaint, kPanel, EAlign::Far, EVAlign::Middle), L.buildInfo.c_str(),
             IRECT(L.modern.R - 260.f, L.modern.B - 15.f, L.modern.R - 16.f, L.modern.B - 3.f));
}

// ---------------------------------------------------------------------------
// Faceplate control. Renders the panel into a cached layer once; only the
// revision parameter invalidates it.
// ---------------------------------------------------------------------------
class FaceplateControl : public IControl
{
public:
  FaceplateControl(const IRECT& bounds, PanelLayout layout, int revisionParamIdx)
  : IControl(bounds, revisionParamIdx), mLayout(layout)
  {
    mIgnoreMouse = true;
  }

  void Draw(IGraphics& g) override
  {
    if (!g.CheckLayer(mLayer) || mCachedRev != GetValue())
    {
      mCachedRev = GetValue();
      g.StartLayer(this, mRECT);
      DrawPanel(g, mLayout, mCachedRev >= 0.5);
      mLayer = g.EndLayer();
    }
    g.DrawLayer(mLayer);
  }

private:
  PanelLayout mLayout;
  ILayerPtr mLayer;
  double mCachedRev = -1.0;
};

} // namespace ds
} // namespace eon
