cmake_minimum_required(VERSION 3.22)
project(MeChoir VERSION 3.0.0 LANGUAGES C CXX)

set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum macOS version")
set(CMAKE_OSX_ARCHITECTURES "x86_64" CACHE STRING "Build Intel only")

add_subdirectory(JUCE)

juce_add_plugin(MeChoir
    COMPANY_NAME "Me Audio"
    BUNDLE_ID "com.meaudio.me-choir"
    PLUGIN_MANUFACTURER_CODE MeAu
    PLUGIN_CODE MeCh
    FORMATS VST3 AU Standalone
    PRODUCT_NAME "Me Choir"
    COPY_PLUGIN_AFTER_BUILD TRUE
    VST3_CATEGORIES Fx Modulation
    AU_MAIN_TYPE kAudioUnitType_Effect
)

# The repository currently ships a placeholder HTML page. The processor uses
# JUCE's parameter editor until the real artwork/UI is supplied; this avoids
# building an unused WebKit view and keeps every control connected to APVTS.
juce_generate_juce_header(MeChoir)

target_sources(MeChoir PRIVATE Source/PluginProcessor.cpp)
target_compile_definitions(MeChoir PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)
target_link_libraries(MeChoir PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_gui_basics
)

juce_add_binary_data(MeChoirData SOURCES UI/index.html)

set_target_properties(MeChoir PROPERTIES
    OSX_ARCHITECTURES "x86_64"
    MACOSX_DEPLOYMENT_TARGET "10.15"
)
