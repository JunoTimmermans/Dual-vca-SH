cmake_minimum_required(VERSION 3.22)
# Must come before project(), or it is ignored.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
project(Tweespan VERSION 0.1.0 LANGUAGES C CXX)
if(APPLE)
    enable_language(OBJCXX)
endif()
# Windows: no separate Visual C++ runtime needed on the user's machine.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(TWEESPAN_INSTALL "Copy the plug-ins to ~/Library/Audio/Plug-Ins after building" OFF)

add_subdirectory(External/JUCE)

add_library(TweespanCode INTERFACE)
target_sources(TweespanCode INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/PluginProcessor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/PluginEditor.cpp)
target_include_directories(TweespanCode INTERFACE Source)
target_compile_definitions(TweespanCode INTERFACE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(TweespanCode INTERFACE
    juce::juce_audio_utils juce::juce_dsp
    juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

set(TWEESPAN_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND TWEESPAN_FORMATS AU)
endif()

juce_add_plugin(Tweespan
    COMPANY_NAME "Dual Vca Audio"
    BUNDLE_ID nl.tweespan.compressor
    # Keep these codes: hosts use them to find the plug-in in saved projects.
    PLUGIN_MANUFACTURER_CODE Twsp
    PLUGIN_CODE Tws1
    FORMATS ${TWEESPAN_FORMATS}
    PRODUCT_NAME "Dual Vca"
    VST3_CATEGORIES Fx Dynamics
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD ${TWEESPAN_INSTALL})
target_link_libraries(Tweespan PRIVATE TweespanCode)

juce_add_console_app(TweespanTests)
target_sources(TweespanTests PRIVATE Tests/PluginTests.cpp)
target_link_libraries(TweespanTests PRIVATE TweespanCode)
