add_library(ssn_dsp STATIC
    src/WaveguideString.cpp
    src/BowedWaveguide.cpp
    src/StringAllocator.cpp
    src/Performer.cpp
    src/BassEngine.cpp
    src/ModalString.cpp
    src/FdtdString.cpp
    src/HybridString.cpp
    src/BodyModel.cpp
    src/Parameters.cpp
    src/Presets.cpp)
target_include_directories(ssn_dsp PUBLIC include)
target_compile_features(ssn_dsp PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(ssn_dsp PRIVATE /W4)
else()
    target_compile_options(ssn_dsp PRIVATE -Wall -Wextra -Wpedantic)
    # -fopenmp-simd: honour `omp simd` hints (no OpenMP runtime is linked). PUBLIC: some
    # vectorised loops live in headers (BiquadBank, Sympathetic) and inline into the plugin.
    target_compile_options(ssn_dsp PUBLIC -fopenmp-simd)
endif()
