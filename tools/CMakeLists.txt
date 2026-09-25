cmake_minimum_required(VERSION 3.22)

project(Ee1176Vst3Tools VERSION 1.0.0 LANGUAGES C CXX)

set(EONQC_JUCE_DIR "" CACHE PATH "Path to a JUCE 9 source checkout")
if(NOT EONQC_JUCE_DIR OR NOT EXISTS "${EONQC_JUCE_DIR}/CMakeLists.txt")
  message(FATAL_ERROR "Set EONQC_JUCE_DIR to a JUCE 9 source checkout")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory("${EONQC_JUCE_DIR}" "${CMAKE_BINARY_DIR}/juce")

juce_add_console_app(inspect_vst3 PRODUCT_NAME "inspect_vst3" NEEDS_WEB_BROWSER FALSE NEEDS_CURL FALSE)
target_sources(inspect_vst3 PRIVATE inspect_vst3.cpp)
target_compile_definitions(inspect_vst3 PRIVATE
  JUCE_PLUGINHOST_AU=0
  JUCE_PLUGINHOST_LADSPA=0
  JUCE_PLUGINHOST_LV2=0
  JUCE_PLUGINHOST_VST=0
  JUCE_PLUGINHOST_VST3=1
  JUCE_USE_CURL=0
  JUCE_WEB_BROWSER=0)
target_link_libraries(inspect_vst3 PRIVATE
  juce::juce_audio_processors_headless
  juce::juce_recommended_config_flags
  juce::juce_recommended_warning_flags)
