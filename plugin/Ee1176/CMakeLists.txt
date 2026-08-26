cmake_minimum_required(VERSION 3.14)

# Universal Binary 기본값. project() 이전에 설정해야 컴파일러 감지 단계부터 반영된다.
# 커맨드라인에서 -DCMAKE_OSX_ARCHITECTURES=... 로 넘기면 그 값이 우선한다.
if(APPLE AND NOT DEFINED CMAKE_OSX_ARCHITECTURES)
  set(CMAKE_OSX_ARCHITECTURES "x86_64;arm64" CACHE STRING "Build architectures for macOS" FORCE)
endif()

project(Ee1176 VERSION 1.0.0)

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

# Build all formats except AUv3 (AUv3 is opt-in)
# To include AUv3: FORMATS ALL_AUV3
# To select specific formats: FORMATS APP VST3 AU
iplug_add_plugin(${PROJECT_NAME}
  SOURCES
    Ee1176.cpp
    Ee1176.h
    FET1176Processor.hpp
    resources/resource.h
  RESOURCES
    resources/fonts/Roboto-Regular.ttf
)

# VST3_PRESET_LIST는 opt-in 플래그다(IPlugVST3_ControllerBase.h 참고) — 이게
# 없으면 IUnitInfo가 항상 "programCount=0"을 보고해서 호스트의 프리셋
# 드롭다운에 팩토리 프리셋이 아예 안 뜬다. VST3 타겟이 있을 때만 정의한다.
if(TARGET ${PROJECT_NAME}-vst3)
  target_compile_definitions(${PROJECT_NAME}-vst3 PRIVATE VST3_PRESET_LIST)
endif()
