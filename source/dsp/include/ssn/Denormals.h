// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#if defined(__SSE__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 1)
 #include <xmmintrin.h>
 #define SSN_HAS_SSE 1
#endif

#include <cstdint>

namespace ssn
{
/** Enables flush-to-zero / denormals-are-zero for the current scope. Fast-decaying upper
    partials otherwise drift into the denormal range and cost several × CPU. */
class ScopedFlushDenormals
{
public:
    ScopedFlushDenormals() noexcept
    {
#if SSN_HAS_SSE
        saved = _mm_getcsr();
        _mm_setcsr (saved | 0x8040u); // FTZ | DAZ
#elif defined(__aarch64__)
        asm volatile ("mrs %0, fpcr" : "=r"(saved));
        asm volatile ("msr fpcr, %0" : : "r"(saved | (1ull << 24)));
#endif
    }
    ~ScopedFlushDenormals()
    {
#if SSN_HAS_SSE
        _mm_setcsr (saved);
#elif defined(__aarch64__)
        asm volatile ("msr fpcr, %0" : : "r"(saved));
#endif
    }
    ScopedFlushDenormals (const ScopedFlushDenormals&) = delete;
    ScopedFlushDenormals& operator= (const ScopedFlushDenormals&) = delete;

private:
#if SSN_HAS_SSE
    unsigned int saved = 0;
#else
    std::uint64_t saved = 0;
#endif
};
} // namespace ssn
