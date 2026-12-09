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
    FORMATS                    VST3 AU)

clap_juce_extensions_plugin(TARGET StandupNSlap
    CLAP_ID       "com.standupnslap.bass"
    CLAP_FEATURES instrument synthesizer mono)

target_sources(StandupNSlap PRIVATE
    PluginProcessor.cpp
    PluginEditor.cpp)

target_compile_definitions(StandupNSlap PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(StandupNSlap
    PRIVATE
        ssn_dsp
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
