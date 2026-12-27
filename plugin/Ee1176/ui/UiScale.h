#pragma once

/*
============================================================================
 EE-1176 window scale — the four menu steps and the per-user settings file
 that remembers the last one. Kept out of the session state on purpose, so a
 project never carries someone else's window size. No iPlug2 includes:
 dsp-tests/ui_scale_test.cpp compiles this header alone.
============================================================================
*/

#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace eon {
namespace ds {

constexpr int kNumUiScales = 4;
constexpr float kUiScales[kNumUiScales] = {0.75f, 1.f, 1.25f, 1.5f};
constexpr const char* kUiScaleLabels[kNumUiScales] = {"75%", "100%", "125%", "150%"};

inline int NearestUiScaleIdx(float scale)
{
  int best = 1;
  for (int i = 0; i < kNumUiScales; ++i)
    if (std::fabs(kUiScales[i] - scale) < std::fabs(kUiScales[best] - scale))
      best = i;
  return best;
}

// A missing or unreadable file means 100 %.
inline float LoadUiScale(const std::string& file)
{
  std::ifstream in(file);
  float scale = 0.f;
  if (!(in >> scale) || !(scale > 0.f))
    return 1.f;
  return kUiScales[NearestUiScaleIdx(scale)];
}

inline bool SaveUiScale(const std::string& file, float scale)
{
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(file).parent_path(), ec);
  std::ofstream out(file, std::ios::trunc);
  out << kUiScales[NearestUiScaleIdx(scale)] << "\n";
  return static_cast<bool>(out);
}

} // namespace ds
} // namespace eon
