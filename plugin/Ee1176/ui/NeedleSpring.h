#pragma once

/*
============================================================================
 EE-1176 VU needle — second-order spring with an exact closed-form step.

 Ported from plugin/ee1176-ui/src/meter.rs. The step is exact for a constant
 target over dt, so the motion is the same at any frame rate. No iPlug2
 includes: dsp-tests/ui_needle_spring_test.cpp compiles this header alone.
============================================================================
*/

#include <algorithm>
#include <cmath>

namespace eon {
namespace ds {

// zeta 0.80 / omega 13.13 rad/s: 99 % in 300 ms with 1.5 % overshoot.
constexpr float kNeedleZeta = 0.80f;
constexpr float kNeedleOmega = 13.13f;

struct NeedleSpring
{
  float position = 0.f;
  float velocity = 0.f;
  float omega = kNeedleOmega;
  float zeta = kNeedleZeta;

  void Snap(float value)
  {
    position = value;
    velocity = 0.f;
  }

  void Step(float target, float dt)
  {
    if (dt <= 0.f)
      return;

    const float decay = zeta * omega;
    const float wd = omega * std::sqrt(std::max(1.f - zeta * zeta, 0.f));
    const float e0 = position - target;
    const float v0 = velocity;
    const float ex = std::exp(-decay * dt);

    if (wd > 1.0e-6f)
    {
      const float b = (v0 + decay * e0) / wd;
      const float s = std::sin(wd * dt);
      const float c = std::cos(wd * dt);
      position = target + ex * (e0 * c + b * s);
      velocity = ex * ((-decay * e0 + wd * b) * c + (-decay * b - wd * e0) * s);
    }
    else
    {
      // critically damped limit
      const float k = v0 + decay * e0;
      position = target + ex * (e0 + k * dt);
      velocity = ex * (v0 - decay * k * dt);
    }
  }
};

// Peak marker: holds the highest value, then falls back exponentially.
// Timed in seconds so it behaves the same at any frame rate.
struct PeakHold
{
  float value = 0.f;
  float holdLeft = 0.f;
  float holdSec = 1.5f;
  float fallTau = 1.0f;

  void Step(float input, float dt)
  {
    if (input >= value)
    {
      value = input;
      holdLeft = holdSec;
    }
    else if (holdLeft > 0.f)
    {
      holdLeft -= dt;
    }
    else if (dt > 0.f)
    {
      value = input + (value - input) * std::exp(-dt / fallTau);
    }
  }
};

} // namespace ds
} // namespace eon
