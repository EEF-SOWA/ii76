#pragma once

/*
============================================================================
 EON HERITAGE — design system for the EE-1176 plug-in UI
============================================================================

 The plug-in ships a single faceplate whose job is to read as a used piece of
 1970s rack hardware, not as a dark web page. This header is the single source
 of truth for how that is achieved:

   ds::color   — every colour on the panel, measured off real hardware
   ds::type    — the typography ramp (condensed silkscreen face + readout face)
   ds::space   — the 4 px spacing rhythm used by the layout
   ds::mat     — procedural material painters: crackle lacquer, brushed
                 aluminium, polished dome knobs, knurling, aged dial stock,
                 glass, and the wear/patina passes that make it read as *used*
   ds::light   — one shared light source so every part casts and catches
                 light in the same direction

 Everything here is deterministic (seeded integer noise, no allocations, no
 <random>) so the wear pattern is identical on every frame and every machine.

 Included only from Ee1176.cpp after the iPlug2 headers, so it relies on the
 igraphics names being in scope.
============================================================================
*/

#include "IControls.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>

namespace eon {
namespace ds {

// ---------------------------------------------------------------------------
// Deterministic noise. xorshift-style integer hash; no allocation, and the
// same seed always produces the same wear pattern, which is what keeps the
// panel stable between frames instead of visibly "boiling".
// ---------------------------------------------------------------------------
inline unsigned HashStep(unsigned s) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
inline float Rand01(unsigned& s) { s = HashStep(s + 0x9E3779B9u); return static_cast<float>(s & 0xFFFFFFu) / 16777215.f; }
inline float RandRange(unsigned& s, float lo, float hi) { return lo + (hi - lo) * Rand01(s); }
inline int RandInt(unsigned& s, int lo, int hi) { return lo + static_cast<int>(Rand01(s) * static_cast<float>(hi - lo + 1)); }

// ---------------------------------------------------------------------------
// ds::light — one light, up and to the left, shared by every painter.
// A panel only reads as hardware when every part agrees on where the light
// comes from; two parts with different light directions read as a collage.
// ---------------------------------------------------------------------------
namespace light
{
  constexpr float kDirX = -0.42f;   // unit vector pointing TOWARD the light
  constexpr float kDirY = -0.78f;
  inline float Lambert(float nx, float ny) { return -(nx * kDirX + ny * kDirY); }
}

// ---------------------------------------------------------------------------
// ds::color — the aged-hardware palette. Measured from photographs of real
// 1176-family units (see docs/DESIGN-SYSTEM.md); nothing here is guessed.
// ---------------------------------------------------------------------------
namespace color
{
  // Faceplate — Rev E "blackface" crackle lacquer
  inline const IColor kFaceTop   (255, 37, 37, 40);
  inline const IColor kFaceMid   (255, 24, 24, 26);
  inline const IColor kFaceBot   (255, 13, 13, 15);
  inline const IColor kFaceWarm  (255, 41, 34, 31);  // Rev A warm cast
  inline const IColor kCrackleLo (90, 0, 0, 0);
  inline const IColor kCrackleHi (46, 255, 255, 255);

  // Blue stripe — chalked ultramarine, uneven with age
  inline const IColor kStripeHi  (255, 41, 76, 160);
  inline const IColor kStripeLo  (255, 15, 32, 90);
  inline const IColor kStripeEdge(255, 7, 16, 46);

  // Rack ears and fasteners — brushed aluminium with oxidation
  inline const IColor kAluHi     (255, 216, 212, 202);
  inline const IColor kAluMid    (255, 170, 165, 156);
  inline const IColor kAluLo     (255, 90, 87, 82);
  inline const IColor kScrewHead (255, 92, 90, 86);
  inline const IColor kScrewHi   (255, 196, 194, 186);
  inline const IColor kRust      (110, 96, 66, 52);

  // Silkscreen ink — warm white, unevenly worn
  inline const IColor kInk       (255, 228, 226, 216);
  inline const IColor kInkDim    (255, 154, 152, 144);
  inline const IColor kInkFaint  (255, 102, 100, 94);
  inline const IColor kInkShadow (120, 0, 0, 0);

  // Polished aluminium knob — the real 1176 knob is a bright metal dome
  inline const IColor kKnobHi    (255, 252, 251, 248);
  inline const IColor kKnobMid   (255, 202, 199, 192);
  inline const IColor kKnobLo    (255, 112, 109, 104);
  inline const IColor kKnobDeep  (255, 44, 43, 41);
  inline const IColor kKnobFlute (110, 0, 0, 0);
  inline const IColor kKnobFluteHi(70, 255, 255, 255);

  // Meter dial — aged cream stock under a warm lamp
  inline const IColor kDialHi    (255, 246, 226, 180);
  inline const IColor kDialMid   (255, 228, 198, 144);
  inline const IColor kDialLo    (255, 178, 140, 92);
  inline const IColor kDialInk   (255, 44, 37, 28);
  inline const IColor kDialRed   (255, 156, 44, 32);
  inline const IColor kDialStain (60, 120, 88, 56);
  inline const IColor kLampAmber (255, 234, 182, 100);
  inline const IColor kGlassDark (255, 26, 24, 22);

  // Wear
  inline const IColor kDust      (52, 210, 202, 186);
  inline const IColor kGrime     (46, 0, 0, 0);
  inline const IColor kScuff     (44, 255, 255, 255);
  inline const IColor kPatina    (34, 26, 22, 18);
}

// ---------------------------------------------------------------------------
// ds::type — the typography ramp. Panel silkscreen uses a condensed grotesque
// (real 1176 legends are set condensed); numeric readouts use the humanist
// face so digits stay legible while dragging.
// ---------------------------------------------------------------------------
namespace type
{
  inline const char* kPanel      = "RobotoCondensed-Regular";
  inline const char* kPanelBold  = "RobotoCondensed-Bold";
  inline const char* kReadoutFace = "Roboto-Regular";

  // UAD 1176 기준: 실물 페이스플레이트의 실크스크린은 화면에서 더 크게 읽힌다.
  // UAD 플러그인은 축소된 사진이 아니라 다시 조판한 라벨이라, 같은 폭에서
  // 하드웨어보다 한 단계 큰 활자를 쓴다. 각 항목 +1.5~2pt.
  constexpr float kBrand    = 20.f;  // "EEF LABs" wordmark
  constexpr float kProduct  = 11.f;  // "1176 FET LIMITING AMPLIFIER"
  constexpr float kLegend   = 13.f;  // INPUT / OUTPUT
  constexpr float kSection  = 11.5f; // ATTACK / RELEASE / RATIO / METER / MODERN
  constexpr float kScaleNum = 10.5f; // printed scale numerals
  constexpr float kMicro    = 8.f;   // SLO / REV badge / build info
  constexpr float kReadout  = 11.f;  // live numeric readouts
  constexpr float kMeterNum = 9.f;   // dial numerals
}

// ---------------------------------------------------------------------------
// ds::space — 4 px base grid; every gap on the panel is a multiple of it.
// ---------------------------------------------------------------------------
namespace space
{
  constexpr float kUnit    = 4.f;
  constexpr float kTight   = 4.f;
  constexpr float kControl = 8.f;
  constexpr float kGroup   = 12.f;
  constexpr float kColumn  = 16.f;
}

// ---------------------------------------------------------------------------
// ds::mat — material painters. Everything is deterministic and allocation
// free so it can run inside the render loop, and the static parts are cached
// into IGraphics layers by the owning controls.
// ---------------------------------------------------------------------------
namespace mat
{
  // ---- shared light helpers ----------------------------------------------

  // Soft contact shadow: three stacked ellipses build a falloff that a single
  // hard shape cannot. `lift` is how far the part stands off the panel.
  inline void ContactShadow(IGraphics& g, float cx, float cy, float r, float lift)
  {
    using namespace light;
    const float dx = -kDirX * lift;
    const float dy = -kDirY * lift;
    const float spread = 1.f + lift * 0.010f;
    for (int i = 3; i >= 1; --i)
    {
      const float f = static_cast<float>(i) / 3.f;
      const float rr = r * spread * (1.f + f * 0.17f);
      const int alpha = static_cast<int>(50.f * (1.f - f) * (1.f - f)) + 4;
      g.FillEllipse(IColor(alpha, 0, 0, 0), cx + dx * f, cy + dy * f, rr, rr * 0.9f);
    }
  }

  // Specular crescent on a curved metal part: a band of light along the edge
  // the source hits, with a raised-cosine falloff so the peak never reads as
  // a painted stripe.
  inline void SpecularRim(IGraphics& g, float cx, float cy, float r, float width,
                          float strength, float aCenterDeg = -120.f, float aSpanDeg = 130.f)
  {
    if (strength <= 0.f || r <= 0.f)
      return;
    constexpr float kPi = 3.14159265358979323846f;
    const int steps = 18;
    const float a0 = (aCenterDeg - aSpanDeg * 0.5f) * (kPi / 180.f);
    const float a1 = (aCenterDeg + aSpanDeg * 0.5f) * (kPi / 180.f);
    for (int i = 0; i < steps; ++i)
    {
      const float t = static_cast<float>(i) / static_cast<float>(steps - 1);
      const float u = t * 2.f - 1.f;
      const float fall = 0.5f * (1.f + std::cos(u * static_cast<float>(kPi)));
      const float a = a0 + (a1 - a0) * t;
      const int alpha = static_cast<int>(195.f * strength * fall);
      if (alpha <= 1)
        continue;
      const float s = std::sin(a);
      const float c = std::cos(a);
      g.DrawLine(IColor(alpha, 255, 255, 255),
                 cx + (r - width) * s, cy - (r - width) * c,
                 cx + r * s, cy - r * c, nullptr, std::max(1.f, width * 0.5f));
    }
  }

  // Machined knurling on a ring: one Lambert term against the shared light
  // makes each ridge catch light on one flank and fall into shadow on the
  // other, which is what gives moulded metal its tooth.
  inline void KnurlRing(IGraphics& g, float cx, float cy, float rIn, float rOut, int teeth)
  {
    constexpr float kPi = 3.14159265358979323846f;
    using namespace light;
    for (int i = 0; i < teeth; ++i)
    {
      const float deg = static_cast<float>(i) * 360.f / static_cast<float>(teeth);
      const float rad = deg * (kPi / 180.f);
      const float s = std::sin(rad);
      const float c = std::cos(rad);
      const float lambert = Lambert(s, -c);
      const int lit = static_cast<int>(std::max(0.f, lambert) * 138.f);
      const int shade = static_cast<int>(std::max(0.f, -lambert) * 104.f);
      const float off = 0.5f / static_cast<float>(teeth) * (kPi / 180.f);
      if (shade > 2)
        g.DrawLine(IColor(shade, 4, 4, 5),
                   cx + rIn * std::sin(rad + off), cy - rIn * std::cos(rad + off),
                   cx + rOut * std::sin(rad + off), cy - rOut * std::cos(rad + off), nullptr, 1.f);
      if (lit > 2)
        g.DrawLine(IColor(lit, 218, 214, 206),
                   cx + rIn * s, cy - rIn * c,
                   cx + rOut * s, cy - rOut * c, nullptr, 1.f);
    }
  }

  // ---- wear passes --------------------------------------------------------

  // Settled dust: fine specks, denser toward the bottom of a region because
  // dust falls. Deterministic from `seed`.
  inline void Dust(IGraphics& g, const IRECT& r, unsigned seed, int count, int alphaMax = 46)
  {
    using namespace color;
    for (int i = 0; i < count; ++i)
    {
      const float fx = Rand01(seed);
      const float fy = Rand01(seed);
      const float fy2 = fy * fy;                    // bias toward the bottom
      const float x = r.L + fx * r.W();
      const float y = r.T + fy2 * r.H();
      const int a = static_cast<int>(RandRange(seed, 6.f, static_cast<float>(alphaMax)));
      g.FillCircle(IColor(a, kDust.R, kDust.G, kDust.B), x, y, RandRange(seed, 0.4f, 1.1f));
    }
  }

  // Micro scratches: hairlines mostly horizontal, the way a panel that has
  // been slid in and out of a rack actually wears.
  inline void Scratches(IGraphics& g, const IRECT& r, unsigned seed, int count)
  {
    using namespace color;
    for (int i = 0; i < count; ++i)
    {
      const float x = RandRange(seed, r.L, r.R);
      const float y = RandRange(seed, r.T, r.B);
      const float len = RandRange(seed, 6.f, 34.f);
      const float slope = RandRange(seed, -0.06f, 0.06f);
      const int a = static_cast<int>(RandRange(seed, 8.f, 30.f));
      g.DrawLine(IColor(a, kScuff.R, kScuff.G, kScuff.B), x, y, x + len, y + len * slope, nullptr, 0.8f);
    }
  }

  // Patina blotches: large soft patches of slightly shifted tone. These are
  // what stop a flat gradient reading as a web page.
  inline void Patina(IGraphics& g, const IRECT& r, unsigned seed, int count, const IColor& tint)
  {
    for (int i = 0; i < count; ++i)
    {
      const float cx = RandRange(seed, r.L, r.R);
      const float cy = RandRange(seed, r.T, r.B);
      const float rr = RandRange(seed, r.W() * 0.05f, r.W() * 0.16f);
      const int a = static_cast<int>(RandRange(seed, 8.f, 26.f));
      g.FillEllipse(IColor(a, tint.R, tint.G, tint.B), cx, cy, rr, rr * RandRange(seed, 0.5f, 1.f));
    }
  }

  // Edge wear: paint rubbed off along the borders, revealing the bare metal
  // underneath. Drawn as a scattering of light chips near the perimeter.
  inline void EdgeWear(IGraphics& g, const IRECT& r, unsigned seed, int count)
  {
    using namespace color;
    for (int i = 0; i < count; ++i)
    {
      const float t = Rand01(seed);
      const float along = Rand01(seed);
      float x, y;
      if (t < 0.35f)      { x = r.L + along * r.W(); y = r.T + RandRange(seed, 0.f, 3.f); }
      else if (t < 0.7f)  { x = r.L + along * r.W(); y = r.B - RandRange(seed, 0.f, 3.f); }
      else if (t < 0.85f) { x = r.L + RandRange(seed, 0.f, 3.f); y = r.T + along * r.H(); }
      else                { x = r.R - RandRange(seed, 0.f, 3.f); y = r.T + along * r.H(); }
      g.FillCircle(IColor(static_cast<int>(RandRange(seed, 10.f, 34.f)), kAluMid.R, kAluMid.G, kAluMid.B),
                   x, y, RandRange(seed, 0.4f, 1.2f));
    }
  }

  // ---- panel stocks -------------------------------------------------------

  // Blackface crackle lacquer: base gradient plus a deterministic web of fine
  // hairline cracks and light specks. The real Rev E face is a wrinkle finish
  // and flat black reads as vinyl.
  inline void CracklePaint(IGraphics& g, const IRECT& r, unsigned seed, int strokes, int specks)
  {
    using namespace color;
    for (int i = 0; i < strokes; ++i)
    {
      const float x = RandRange(seed, r.L, r.R);
      const float y = RandRange(seed, r.T, r.B);
      const float len = RandRange(seed, 2.f, 9.f);
      const float ang = RandRange(seed, 0.f, 6.28318f);
      const int a = static_cast<int>(RandRange(seed, 8.f, 30.f));
      if (Rand01(seed) < 0.62f)
        g.DrawLine(IColor(a, kCrackleLo.R, kCrackleLo.G, kCrackleLo.B), x, y, x + std::cos(ang) * len, y + std::sin(ang) * len, nullptr, 0.9f);
      else
        g.DrawLine(IColor(a, kCrackleHi.R, kCrackleHi.G, kCrackleHi.B), x, y, x + std::cos(ang) * len, y + std::sin(ang) * len, nullptr, 0.7f);
    }
    for (int i = 0; i < specks; ++i)
    {
      const int a = static_cast<int>(RandRange(seed, 6.f, 22.f));
      g.FillCircle(IColor(a, kCrackleHi.R, kCrackleHi.G, kCrackleHi.B),
                   RandRange(seed, r.L, r.R), RandRange(seed, r.T, r.B), RandRange(seed, 0.3f, 0.8f));
    }
  }

  // Brushed aluminium: horizontal grain whose alpha varies per row so the
  // texture is irregular, the way real brushed stock is.
  inline void BrushedAluminium(IGraphics& g, const IRECT& r, unsigned seed)
  {
    using namespace color;
    for (float y = r.T + 1.f; y < r.B; y += 2.5f)
    {
      const int a = static_cast<int>(RandRange(seed, 5.f, 26.f));
      const bool bright = Rand01(seed) < 0.6f;
      const float inset = RandRange(seed, 0.f, 5.f);
      if (bright)
        g.DrawLine(IColor(a, kAluHi.R, kAluHi.G, kAluHi.B), r.L + inset, y, r.R - inset * 0.5f, y, nullptr, 0.8f);
      else
        g.DrawLine(IColor(a, kAluLo.R, kAluLo.G, kAluLo.B), r.L, y, r.R, y, nullptr, 0.8f);
    }
  }

  // ---- silkscreen ---------------------------------------------------------

  // Panel legend: ink with a 1 px shadow pass so the print sits ON the panel
  // rather than floating on it, which is the cheapest possible depth cue and
  // the one hardware silkscreen actually has.
  inline void SilkscreenText(IGraphics& g, const IText& style, const char* str, const IRECT& r)
  {
    using namespace color;
    IText shadow = style;
    shadow.mFGColor = kInkShadow;
    g.DrawText(shadow, str, r.GetTranslated(0.8f, 1.f));
    g.DrawText(style, str, r);
  }
}

// IGraphics has no FillRect(IPattern) overload, so every panel painter routes
// gradients through a path fill.
inline void FillGradient(IGraphics& g, const IPattern& pattern, const IRECT& r, float roundness = 0.f)
{
  if (roundness > 0.f)
    g.PathRoundRect(r, roundness);
  else
    g.PathRect(r);
  g.PathFill(pattern);
}

// ---------------------------------------------------------------------------
// Offscreen capture (debug aid). While the sentinel file /tmp/EE1176_DUMP_UI
// exists, every instrumented control renders its content into a layer, saves
// the raw RGBA plus its rect, and the last one removes the sentinel. A small
// Python compositor reassembles the exact panel image offscreen — useful when
// the plug-in window is buried under other full-screen apps.
// ---------------------------------------------------------------------------
#include "IGraphicsPrivate.h"

inline bool DebugDumpActive()
{
  std::FILE* f = std::fopen("/tmp/EE1176_DUMP_UI", "rb");
  if (!f)
    return false;
  std::fclose(f);
  return true;
}

inline void DebugDumpLayer(IGraphics& g, const ILayerPtr& layer, const char* path)
{
  if (!layer)
    return;
  RawBitmapData data;
  g.GetLayerBitmapData(layer, data);
  const APIBitmap* bmp = layer->GetAPIBitmap();
  if (!bmp)
    return;
  int w = bmp->GetWidth();
  int h = bmp->GetHeight();
  float scale = bmp->GetScale();
  std::FILE* f = std::fopen(path, "wb");
  if (!f)
    return;
  std::fwrite("EEL1", 1, 4, f);
  std::fwrite(&w, sizeof(int), 1, f);
  std::fwrite(&h, sizeof(int), 1, f);
  std::fwrite(&scale, sizeof(float), 1, f);
  if (data.GetSize() > 0)
    std::fwrite(data.Get(), 1, data.GetSize(), f);
  std::fclose(f);
}

inline void DebugDumpClearSentinel()
{
  std::remove("/tmp/EE1176_DUMP_UI");
}

// ---------------------------------------------------------------------------
// ds::time — knob travel constants shared by the DSP mapping and the printed
// scales so the panel and the parameters can never drift apart.
// ---------------------------------------------------------------------------
namespace time
{
  constexpr double kAttackSlowSec = 800.0e-6;
  constexpr double kAttackFastSec = 20.0e-6;
  // The dB-domain release one-pole reaches 63 % of the gain reduction in about
  // half its tau, so the endpoints are set from the measured UADx release
  // matrix (quality/reference-1176) rather than the printed hardware legend.
  constexpr double kReleaseSlowSec = 2.171;
  constexpr double kReleaseFastSec = 0.124;
  // UADx 5-detent 행렬(48k/96k 동일)에 맞춘 지수 제곱 법칙. 선형 보간은 가운데에서
  // 최대 1.3배 느렸다(1450 ms vs 1115 ms). A/B는 timing-law-20261027.json 의 required_fit.
  constexpr double kReleaseTaper = 2.862;

  inline double NormToAttackSec(double norm) { return kAttackSlowSec + (kAttackFastSec - kAttackSlowSec) * norm; }
  inline double NormToReleaseSec(double norm) { return kReleaseSlowSec * std::exp(-kReleaseTaper * norm * norm); }
}

// ---------------------------------------------------------------------------
// ds::knob — 1176 knob travel. The pointer sweeps 300 degrees with the open
// sector at the bottom, where the hardware prints the infinity mark.
// ---------------------------------------------------------------------------
namespace knob
{
  constexpr float kMinAngle = -150.f;
  constexpr float kMaxAngle = 150.f;
  inline float AngleFromNorm(float frac) { return kMinAngle + frac * (kMaxAngle - kMinAngle); }
}

} // namespace ds
} // namespace eon
