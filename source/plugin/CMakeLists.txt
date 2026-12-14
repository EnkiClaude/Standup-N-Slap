juce_add_plugin(StandupNSlap
    COMPANY_NAME               "Standup-N-Slap"
    BUNDLE_ID                  "com.standupnslap.bass"
    PRODUCT_NAME               "Standup-N-Slap"
    PLUGIN_MANUFACTURER_CODE   Snsl
    PLUGIN_CODE                Ssb1
    IS_SYNTH                   TRUE
    NEEDS_MIDI_INPUT           TRUE
    NEEDS_MIDI_OUTPUT          FALSE
    IS_MIDI_EFFECT             FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD    FALSE
    VST3_CATEGORIES            Instrument Synth
    AU_MAIN_TYPE               kAudioUnitType_MusicDevice
    FORMATS                    VST3 AU Standalone)

clap_juce_extensions_plugin(TARGET StandupNSlap
    CLAP_ID       "com.standupnslap.bass"
    CLAP_FEATURES instrument synthesizer mono)

target_sources(StandupNSlap PRIVATE
    PluginProcessor.cpp
    PluginEditor.cpp
    ui/Theme.cpp
    ui/Textures.cpp
    ui/Controls.cpp
    ui/BassView.cpp)

target_compile_definitions(StandupNSlap PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

# Embedded typefaces (SIL Open Font License, see resources/fonts/OFL-*.txt).
juce_add_binary_data(StandupNSlapFonts
    HEADER_NAME SSNFonts.h
    NAMESPACE SSNFonts
    SOURCES
        ../../resources/fonts/Oswald-Regular.ttf
        ../../resources/fonts/Oswald-SemiBold.ttf
        ../../resources/fonts/PlayfairDisplay-Black.ttf)

target_link_libraries(StandupNSlap
    PRIVATE
        ssn_dsp
        StandupNSlapFonts
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Headless editor snapshots (development aid): hosts the built VST3 and saves PNGs.
option(SSN_BUILD_UI_SNAPSHOT "Build the ssn_ui_snapshot tool" OFF)
if(SSN_BUILD_UI_SNAPSHOT)
    juce_add_console_app(ssn_ui_snapshot PRODUCT_NAME "ssn_ui_snapshot")
    target_sources(ssn_ui_snapshot PRIVATE tools/ui_snapshot.cpp)
    target_compile_definitions(ssn_ui_snapshot PRIVATE
        JUCE_PLUGINHOST_VST3=1
        JUCE_MODAL_LOOPS_PERMITTED=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)
    target_link_libraries(ssn_ui_snapshot PRIVATE
        juce::juce_audio_processors
        juce::juce_gui_basics
        juce::juce_recommended_config_flags)
endif()
