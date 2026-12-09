cmake_minimum_required(VERSION 3.25)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
project(StandupNSlap VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(SSN_BUILD_PLUGIN "Build the VST3/AU/CLAP plugin (fetches JUCE)" ON)
option(SSN_BUILD_TESTS  "Build unit tests (fetches Catch2)" ON)

include(FetchContent)

# Framework-agnostic DSP library: no JUCE types allowed in here.
add_subdirectory(source/dsp)
add_subdirectory(tools)

if(SSN_BUILD_PLUGIN)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        9.0.7
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)

    FetchContent_Declare(clap_juce_extensions
        GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions.git
        GIT_TAG        1a1f724153f7fe9960804b045d8d708f3eb29ac3
        GIT_SUBMODULES_RECURSE TRUE)
    FetchContent_MakeAvailable(clap_juce_extensions)

    add_subdirectory(source/plugin)
endif()

if(SSN_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
