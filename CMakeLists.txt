cmake_minimum_required(VERSION 3.22)
if(APPLE)
    project(DRM3R VERSION 1.1.0 LANGUAGES C CXX OBJC OBJCXX)
else()
    project(DRM3R VERSION 1.1.0 LANGUAGES C CXX)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(DRM3R_PLUGIN "Build the plugin" ON)
option(DRM3R_TESTS "Build the engine tests" OFF)

file(GLOB ENGINE CONFIGURE_DEPENDS Source/engine/*.cpp Source/engine/content/*.cpp)

if(DRM3R_PLUGIN)
    if(DEFINED JUCE_DIR_LOCAL)
        add_subdirectory(${JUCE_DIR_LOCAL} juce)
    else()
        include(FetchContent)
        FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.7 GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(JUCE)
    endif()

    if(IOS)
        set(FORMATS AUv3 Standalone)
    else()
        set(FORMATS Standalone)     # desktop build is only for previewing the screen while developing
    endif()

    juce_add_plugin(DRM3R
        COMPANY_NAME "maxxpower18"
        BUNDLE_ID "com.maxxpower18.drm3r"
        PLUGIN_MANUFACTURER_CODE Mxpw
        PLUGIN_CODE Drm3
        PRODUCT_NAME "DRM3R"
        FORMATS ${FORMATS}
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT TRUE
        IS_MIDI_EFFECT TRUE
        AU_MAIN_TYPE kAudioUnitType_MIDIProcessor
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        MICROPHONE_PERMISSION_ENABLED FALSE
        REQUIRES_FULL_SCREEN FALSE
        BACKGROUND_AUDIO_ENABLED TRUE
        TARGETED_DEVICE_FAMILY "1,2"
        IPAD_SCREEN_ORIENTATIONS UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight UIInterfaceOrientationPortrait UIInterfaceOrientationPortraitUpsideDown
        ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/AppIcon.png")

    juce_add_binary_data(DRM3RAssets SOURCES
        Assets/BigShoulders-Black.ttf Assets/Barlow-Medium.ttf Assets/Barlow-Bold.ttf)

    target_sources(DRM3R PRIVATE ${ENGINE}
        Source/plugin/Processor.cpp
        Source/plugin/Editor.cpp
        Source/plugin/PreviewKit.cpp
        Source/plugin/Presets.cpp)
    if(IOS)
        target_sources(DRM3R PRIVATE Source/plugin/MidiDrag.mm)
        set_source_files_properties(Source/plugin/MidiDrag.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
        target_link_libraries(DRM3R PRIVATE "-framework UIKit" "-framework UniformTypeIdentifiers")
    else()
        target_sources(DRM3R PRIVATE Source/plugin/MidiDrag.cpp)
    endif()

    target_compile_definitions(DRM3R PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0 $<$<BOOL:${DRM3R_SCREENS}>:JUCE_MODAL_LOOPS_PERMITTED=1>)
    target_link_libraries(DRM3R
        PRIVATE DRM3RAssets juce::juce_audio_utils juce::juce_audio_processors juce::juce_gui_extra
        PUBLIC juce::juce_recommended_config_flags)
endif()

if(DRM3R_TESTS)
    enable_testing()
    add_executable(EngineTests tests/EngineTests.cpp ${ENGINE})
    add_test(NAME EngineTests COMMAND EngineTests)
endif()

option(DRM3R_SCREENS "Build the screenshot tool" OFF)
if(DRM3R_SCREENS)
    foreach(tool Screens PluginCheck)
        juce_add_console_app(${tool})
        target_sources(${tool} PRIVATE tools/${tool}.cpp)
        target_include_directories(${tool} PRIVATE $<TARGET_PROPERTY:DRM3R,INCLUDE_DIRECTORIES>)
        target_compile_definitions(${tool} PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1 $<TARGET_PROPERTY:DRM3R,COMPILE_DEFINITIONS>)
        target_link_libraries(${tool} PRIVATE DRM3R DRM3RAssets)
    endforeach()
endif()
