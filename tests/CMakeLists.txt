FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG        v3.7.1
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(Catch2)

add_executable(ssn_tests
    test_StringAllocator.cpp
    test_WaveguideString.cpp
    test_BassEngine.cpp
    test_StringCores.cpp
    test_HybridString.cpp
    test_RealtimeSafety.cpp
    test_Slap.cpp
    test_Body.cpp
    test_Performance.cpp
    test_Presets.cpp
    test_Stems.cpp
    test_Arco.cpp
    test_Harmonics.cpp)
target_link_libraries(ssn_tests PRIVATE ssn_dsp Catch2::Catch2WithMain)
# Golden data (tests/golden) is read from the source tree.
target_compile_definitions(ssn_tests PRIVATE SSN_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}")

include(Catch)
catch_discover_tests(ssn_tests)
