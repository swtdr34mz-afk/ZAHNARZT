# ZAHNARZT: the plugin (VST3, AU on the Mac, LV2 on Linux) and the standalone app, with JUCE 8.
#   cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release
# JUCE comes from GitHub (or -DFX_JUCE_DIR=/path/to/JUCE).
cmake_minimum_required(VERSION 3.22)

# this plugin (all the rest is the same for every plugin of the D4WN COLLECTION)
set(FX_FILE  "ZAHNARZT")
set(FX_SLUG  "zahnarzt")
set(FX_CODE  "Zahn")
set(FX_KIND  "Fx EQ")

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
    if(NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    endif()
endif()
# Windows: build the MSVC runtime into the plugin (no MSVCP140.dll needed). Must be set before project(),
# and MSVC is not known yet there, so check WIN32. Otherwise hosts with an older runtime DLL fail to scan it.
if(WIN32)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# the version: the release's own number (VERSION), also the one the DAW shows in the plugin's info
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" PLUGIN_VERSION LIMIT_COUNT 1)
string(STRIP "${PLUGIN_VERSION}" PLUGIN_VERSION)
project(${FX_FILE} VERSION ${PLUGIN_VERSION} LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(FX_JUCE_DIR "" CACHE PATH "a JUCE checkout (empty: from GitHub)")
if(FX_JUCE_DIR)
    add_subdirectory(${FX_JUCE_DIR} juce)
else()
    include(FetchContent)
    FetchContent_Declare(juce
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.15
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)
endif()

set(FX_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND FX_FORMATS AU)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    list(APPEND FX_FORMATS LV2)
endif()

juce_add_plugin(Plugin
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/res/icon.png"
    PRODUCT_NAME "${FX_FILE}"
    COMPANY_NAME "swtdr34mz"
    BUNDLE_ID "com.swtdr34mz.${FX_SLUG}"
    LV2URI "https://github.com/swtdr34mz-afk/${FX_FILE}"
    PLUGIN_MANUFACTURER_CODE Swtd
    PLUGIN_CODE ${FX_CODE}
    FORMATS ${FX_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES ${FX_KIND}
    AU_MAIN_TYPE kAudioUnitType_MusicEffect
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "${FX_FILE} works on your audio input."
    # the standalone's Audio/MIDI settings have a "Bluetooth MIDI" button; without this text macOS kills the app
    BLUETOOTH_PERMISSION_ENABLED TRUE
    BLUETOOTH_PERMISSION_TEXT "${FX_FILE} uses Bluetooth to connect Bluetooth MIDI keyboards and controllers.")

file(GLOB FX_PICTURES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/res/big*.png" "${CMAKE_CURRENT_SOURCE_DIR}/res/small*.png")
juce_add_binary_data(FxData SOURCES
    fonts/ChakraPetch-Medium.ttf fonts/ChakraPetch-SemiBold.ttf fonts/ChakraPetch-Bold.ttf
    res/panel.jpg res/tag.png ${FX_PICTURES})

set(FX_SOURCES fx/FxProcessor.cpp fx/FxEditor.cpp plugin/Plugin.cpp plugin/Display.cpp)
set(FX_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_REPORT_APP_USAGE=0)
target_sources(Plugin PRIVATE ${FX_SOURCES})
target_include_directories(Plugin PRIVATE fx plugin)
target_compile_definitions(Plugin PUBLIC ${FX_DEFS})
target_link_libraries(Plugin
    PRIVATE FxData juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# a picture of the editor without a window, and the panel's checks (tools/snapshot.cpp): -DFX_SNAPSHOT=ON
option(FX_SNAPSHOT "build FxShot" OFF)
if(FX_SNAPSHOT)
    juce_add_console_app(FxShot PRODUCT_NAME "FxShot")
    target_sources(FxShot PRIVATE tools/snapshot.cpp ${FX_SOURCES})
    target_include_directories(FxShot PRIVATE fx plugin)
    target_compile_definitions(FxShot PRIVATE ${FX_DEFS} JUCE_STANDALONE_APPLICATION=1 JucePlugin_Build_Standalone=0)
    target_link_libraries(FxShot PRIVATE FxData juce::juce_audio_utils juce::juce_recommended_config_flags)
endif()
