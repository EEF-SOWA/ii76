#pragma once

/*
============================================================================
 EE-1176 design system — the C++ side.

 The look lives in baked PNGs: ui/design_tokens.json is the single source,
 `tools/render_design_preview.py bake-plugin` renders the PNGs in resources/img and
 writes ui/GeneratedLayout.h. This header only adapts those generated
 constants to iPlug2 types and keeps the knob travel laws the DSP shares.

 Included only from Ee1176.cpp after the iPlug2 headers, so it relies on the
 igraphics names being in scope.
============================================================================
*/

#include "IControls.h"
#include "ui/GeneratedLayout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace eon {
namespace ds {

inline IRECT ToIRECT(const gen::Rect& r) { return IRECT(r.l, r.t, r.r, r.b); }
inline IRECT Padded(const gen::Rect& r, const gen::Rect& pad) { return IRECT(r.l - pad.l, r.t - pad.t, r.r + pad.r, r.b + pad.b); }
inline IColor ToIColor(const gen::Rgb& c, int alpha = 255) { return IColor(alpha, c.r, c.g, c.b); }

// Grows a rectangle about its centre until it meets the minimum click size.
inline IRECT HitRect(const IRECT& r)
{
  const float growX = std::max(0.f, gen::kHitMin - r.W()) * 0.5f;
  const float growY = std::max(0.f, gen::kHitMin - r.H()) * 0.5f;
  return IRECT(r.L - growX, r.T - growY, r.R + growX, r.B + growY);
}

// The baked plates share the panel's coordinates, so a state is shown by
// copying the same rectangle out of the matching plate.
inline void BlitRegion(IGraphics& g, const IBitmap& plate, const IRECT& r)
{
  g.DrawBitmap(plate, r, static_cast<int>(r.L), static_cast<int>(r.T));
}

// ---------------------------------------------------------------------------
// ds::type — font IDs registered in the layout function.
// ---------------------------------------------------------------------------
namespace type
{
  inline const char* kPanel      = "RobotoCondensed-Regular";
  inline const char* kPanelBold  = "RobotoCondensed-Bold";
  inline const char* kReadoutFace = "Roboto-Regular";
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
// sector at the bottom.
// ---------------------------------------------------------------------------
namespace knob
{
  constexpr float kMinAngle = gen::kKnobMinAngle;
  constexpr float kMaxAngle = gen::kKnobMaxAngle;
  inline float AngleFromNorm(float frac) { return kMinAngle + frac * (kMaxAngle - kMinAngle); }
}

} // namespace ds
} // namespace eon
