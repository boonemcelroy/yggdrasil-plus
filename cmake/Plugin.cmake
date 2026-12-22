# Yggdrasil+ emulation - JUCE plugin targets.

include(FetchContent)
if(DEFINED JUCE_DIR)
  add_subdirectory(${JUCE_DIR} ${CMAKE_BINARY_DIR}/JUCE)
else()
  FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

set(YGGDRASIL_FORMATS VST3 Standalone)
if(APPLE)
  list(APPEND YGGDRASIL_FORMATS AU)
elseif(UNIX)
  list(APPEND YGGDRASIL_FORMATS LV2)
endif()

# The manifest helper has to run on the build machine, so it is skipped when
# cross-compiling.
set(YGGDRASIL_VST3_MANIFEST TRUE)
if(CMAKE_CROSSCOMPILING)
  set(YGGDRASIL_VST3_MANIFEST FALSE)
endif()

juce_add_plugin(YggdrasilPlus
  VST3_AUTO_MANIFEST ${YGGDRASIL_VST3_MANIFEST}
  PRODUCT_NAME "wavRely Yggdrasil Plus"
  COMPANY_NAME "wavRely"
  BUNDLE_ID com.wavrely.yggdrasilplus
  PLUGIN_MANUFACTURER_CODE Wvry
  PLUGIN_CODE Ygg1
  FORMATS ${YGGDRASIL_FORMATS}
  LV2URI "urn:wavrely:yggdrasilplus"
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE
  VST3_CATEGORIES Fx Tools
  AU_MAIN_TYPE kAudioUnitType_Effect)

# The rendered front panel (see faceplate/faceplate.py)
juce_add_binary_data(YggdrasilAssets NAMESPACE Assets SOURCES
  ${CMAKE_SOURCE_DIR}/assets/panel_off.png
  ${CMAKE_SOURCE_DIR}/assets/panel_on.png
  ${CMAKE_SOURCE_DIR}/assets/panel_down.png
  ${CMAKE_SOURCE_DIR}/assets/layout.json)

target_sources(YggdrasilPlus PRIVATE
  src/plugin/PluginProcessor.cpp
  src/plugin/PluginEditor.cpp)

target_compile_definitions(YggdrasilPlus PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(YggdrasilPlus
  PRIVATE
    yggdrasil_dsp
    YggdrasilAssets
    juce::juce_audio_utils
  PUBLIC
    juce::juce_recommended_config_flags
    $<$<NOT:$<BOOL:${CMAKE_CROSSCOMPILING}>>:juce::juce_recommended_lto_flags>
    juce::juce_recommended_warning_flags)

# Loads the built VST3 as a DAW would (see tools/hosttest.cpp).
juce_add_console_app(hosttest PRODUCT_NAME hosttest)
target_sources(hosttest PRIVATE tools/hosttest.cpp)
juce_generate_juce_header(hosttest)
target_compile_definitions(hosttest PRIVATE
  JUCE_PLUGINHOST_VST3=1
  JUCE_MODAL_LOOPS_PERMITTED=1
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0)
target_link_libraries(hosttest PRIVATE
  juce::juce_audio_utils
  juce::juce_audio_processors
  juce::juce_recommended_config_flags)
