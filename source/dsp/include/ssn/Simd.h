// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

/** Loop hints for vectorisable loops and reductions without -ffast-math. GCC/Clang honour
    them with -fopenmp-simd (no OpenMP runtime needed); other compilers ignore them. */
#if defined(__GNUC__) || defined(__clang__)
 #define SSN_PRAGMA_(x) _Pragma (#x)
 #define SSN_SIMD_REDUCE(...) SSN_PRAGMA_ (omp simd reduction(+ : __VA_ARGS__))
 #define SSN_SIMD_REDUCE_MAX(var) SSN_PRAGMA_ (omp simd reduction(max : var))
 #define SSN_SIMD SSN_PRAGMA_ (omp simd)
#else
 #define SSN_SIMD_REDUCE(...)
 #define SSN_SIMD_REDUCE_MAX(var)
 #define SSN_SIMD
#endif

/** Compiles a hot function twice on x86-64 GCC/Clang (AVX2+FMA and baseline) and picks one
    at load time. Elsewhere a no-op. */
#if (defined(__GNUC__) || defined(__clang__)) && defined(__x86_64__) && defined(__ELF__)
 #define SSN_HOT_CLONES __attribute__ ((target_clones ("arch=x86-64-v3", "default")))
#else
 #define SSN_HOT_CLONES
#endif
