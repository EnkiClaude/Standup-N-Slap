add_library(ssn_dsp STATIC
    src/WaveguideString.cpp
    src/StringAllocator.cpp
    src/Performer.cpp
    src/BassEngine.cpp
    src/ModalString.cpp
    src/FdtdString.cpp
    src/HybridString.cpp
    src/BodyModel.cpp)
target_include_directories(ssn_dsp PUBLIC include)
target_compile_features(ssn_dsp PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(ssn_dsp PRIVATE /W4)
else()
    # -fopenmp-simd: honour `omp simd` hints (no OpenMP runtime is linked)
    target_compile_options(ssn_dsp PRIVATE -Wall -Wextra -Wpedantic -fopenmp-simd)
endif()
