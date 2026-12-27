// 창 배율 설정: 메뉴 4단계로 맞춰지고, 파일이 없거나 깨져도 100%로 열린다.
#include "ui/UiScale.h"

#include <cstdio>
#include <filesystem>
#include <fstream>

using namespace eon::ds;

static int failures = 0;

static void Check(bool ok, const char* what, double got)
{
  std::printf("  [%s] %s (%.3f)\n", ok ? "PASS" : "FAIL", what, got);
  if (!ok)
    ++failures;
}

int main()
{
  std::printf("ui_scale_test\n");

  Check(NearestUiScaleIdx(1.f) == 1, "100% is index 1", NearestUiScaleIdx(1.f));
  Check(NearestUiScaleIdx(0.1f) == 0, "tiny scale clamps to 75%", NearestUiScaleIdx(0.1f));
  Check(NearestUiScaleIdx(1.3f) == 2, "1.3 snaps to 125%", NearestUiScaleIdx(1.3f));
  Check(NearestUiScaleIdx(9.f) == 3, "huge scale clamps to 150%", NearestUiScaleIdx(9.f));

  const std::filesystem::path dir = std::filesystem::temp_directory_path() / "ee1176-ui-scale-test";
  std::filesystem::remove_all(dir);
  const std::string file = (dir / "nested" / "ui-scale.txt").string();

  Check(LoadUiScale(file) == 1.f, "missing file loads 100%", LoadUiScale(file));
  Check(SaveUiScale(file, 1.25f), "save creates the folder", 1.0);
  Check(LoadUiScale(file) == 1.25f, "saved scale loads back", LoadUiScale(file));
  SaveUiScale(file, 1.5f);
  Check(LoadUiScale(file) == 1.5f, "second save overwrites", LoadUiScale(file));

  {
    std::ofstream out(file, std::ios::trunc);
    out << "not a number";
  }
  Check(LoadUiScale(file) == 1.f, "garbage loads 100%", LoadUiScale(file));
  {
    std::ofstream out(file, std::ios::trunc);
    out << "-3";
  }
  Check(LoadUiScale(file) == 1.f, "negative loads 100%", LoadUiScale(file));

  std::filesystem::remove_all(dir);
  std::printf(failures == 0 ? "PASS\n" : "FAIL (%d)\n", failures);
  return failures == 0 ? 0 : 1;
}
