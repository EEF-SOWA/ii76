cmake_minimum_required(VERSION 3.14)

# 로컬 빌드는 네이티브 아키텍처로만 빌드한다. 배포용 Universal Binary는
# 릴리스 빌드에서만 명시한다:
#   cmake -DCMAKE_OSX_ARCHITECTURES="x86_64;arm64" ...

project(Ee1176 VERSION 1.0.0)

# eon_dsp(third_party) 헤더는 C++20을 요구한다(Dsp/Stages.h의 std::numbers).
# iPlug2는 이 변수를 기본 17로 두므로 include 전에 올려준다.
if(NOT DEFINED IPLUG2_CXX_STANDARD)
  set(IPLUG2_CXX_STANDARD 20)
endif()

# Discover IPLUG2_DIR if not already set (for independent builds)
if(NOT DEFINED IPLUG2_DIR)
  set(IPLUG2_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../iPlug2" CACHE PATH "iPlug2 root directory")
endif()

# Include iPlug2 CMake configuration
include(${IPLUG2_DIR}/iPlug2.cmake)

# IGraphics backend/renderer can be set via command line:
#   cmake -DIGRAPHICS_BACKEND=SKIA -DIGRAPHICS_RENDERER=GL3 ..
# Defaults: NANOVG/METAL on macOS, NANOVG/GL2 on Windows
# See iPlug2/Scripts/cmake/IGraphics.cmake for all options

find_package(iPlug2 REQUIRED)

# Phase D opt-in: ship FetCircuitEngine (fetcomp-dsp port, recalibrated to
# the local UADx — FCE-PHASEC-2026-10-15.md) instead of FET1176Processor.
# OFF keeps the proven engine; ON swaps DSP only, params/UI unchanged.
option(EE1176_ENABLE_CIRCUIT_ENGINE "Use FetCircuitEngine as the DSP core" OFF)
if(EE1176_ENABLE_CIRCUIT_ENGINE)
  add_compile_definitions(EE1176_ENABLE_CIRCUIT_ENGINE=1)
endif()

# eon_dsp — 프레임워크 비의존 공용 DSP 코어(헤더 온리). third_party/eon_dsp/REVISION
# 에 고정된 리비전을 사용하며, #include "Dsp/Adaa.h" 형태로 접근한다.
add_library(eon_dsp INTERFACE)
add_library(eon::dsp ALIAS eon_dsp)
target_include_directories(eon_dsp INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/eon_dsp")
target_compile_features(eon_dsp INTERFACE cxx_std_20)

# Build all formats except AUv3 (AUv3 is opt-in)
# To include AUv3: FORMATS ALL_AUV3
# To select specific formats: FORMATS APP VST3 AU
iplug_add_plugin(${PROJECT_NAME}
  SOURCES
    Ee1176.cpp
    Ee1176.h
    FET1176Processor.hpp
    ui/DesignSystem.h
    ui/PanelFace.h
    ui/HardwareParts.h
    ui/GeneratedLayout.h
    ui/NeedleSpring.h
    ui/UiScale.h
    resources/resource.h
  RESOURCES
    resources/fonts/Roboto-Regular.ttf
    resources/fonts/RobotoCondensed-Regular.ttf
    resources/fonts/RobotoCondensed-Bold.ttf
    resources/img/ee-panel.png
    resources/img/ee-panel@2x.png
    resources/img/ee-keys-on.png
    resources/img/ee-keys-on@2x.png
    resources/img/ee-keys-hover.png
    resources/img/ee-keys-hover@2x.png
    resources/img/ee-meter-top.png
    resources/img/ee-meter-top@2x.png
  LINK eon::dsp
)

# VST3_PRESET_LIST는 opt-in 플래그다(IPlugVST3_ControllerBase.h 참고) — 이게
# 없으면 IUnitInfo가 항상 "programCount=0"을 보고해서 호스트의 프리셋
# 드롭다운에 팩토리 프리셋이 아예 안 뜬다. VST3 타겟이 있을 때만 정의한다.
if(TARGET ${PROJECT_NAME}-vst3)
  target_compile_definitions(${PROJECT_NAME}-vst3 PRIVATE VST3_PRESET_LIST)
endif()
