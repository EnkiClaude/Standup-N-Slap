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
