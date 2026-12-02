cmake_minimum_required(VERSION 3.24)
project(MeChoir VERSION 3.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "macOS 10.15+")
set(CMAKE_OSX_ARCHITECTURES "x86_64" CACHE STRING "Intel only")

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    message(FATAL_ERROR "JUCE no está presente. El workflow descarga JUCE antes de configurar CMake.")
endif()
add_subdirectory(JUCE)

include(FetchContent)
FetchContent_Declare(
    signalsmith-stretch
    GIT_REPOSITORY https://github.com/Signalsmith-Audio/signalsmith-stretch.git
    GIT_TAG main
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(signalsmith-stretch)

juce_add_plugin(MeChoir
    COMPANY_NAME "EC Studio"
    BUNDLE_ID "com.ecstudio.ec-gospel-choir"
    PLUGIN_MANUFACTURER_CODE EcSt
    PLUGIN_CODE EcGc
    FORMATS VST3 AU Standalone
    PRODUCT_NAME "EC Gospel Choir"
    COPY_PLUGIN_AFTER_BUILD TRUE
    VST3_CATEGORIES "Fx" "Vocal"
    AU_MAIN_TYPE "kAudioUnitType_Effect"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
)
juce_generate_juce_header(MeChoir)
juce_add_binary_data(MeChoirData SOURCES UI/index.html)
target_sources(MeChoir PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(MeChoir PRIVATE JUCE_WEB_BROWSER=1 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(MeChoir PRIVATE
    MeChoirData
    signalsmith-stretch
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)
set_target_properties(MeChoir PROPERTIES OSX_ARCHITECTURES "x86_64" MACOSX_DEPLOYMENT_TARGET "10.15")