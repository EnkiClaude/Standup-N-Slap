// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace ssn::test
{
/** Estimates the period (in samples) via normalised autocorrelation around an
    expected lag, refined by parabolic interpolation. */
inline double estimatePeriod (const std::vector<float>& x, size_t start, size_t length, double expectedLag)
{
    const int lo = (int) (expectedLag * 0.9), hi = (int) (expectedLag * 1.1) + 1;
    std::vector<double> r ((size_t) (hi + 2), 0.0);
    for (int lag = lo - 1; lag <= hi + 1; ++lag)
    {
        double num = 0.0, e0 = 0.0, e1 = 0.0;
        for (size_t i = start; i < start + length; ++i)
        {
            num += (double) x[i] * x[i + (size_t) lag];
            e0 += (double) x[i] * x[i];
            e1 += (double) x[i + (size_t) lag] * x[i + (size_t) lag];
        }
        r[(size_t) lag] = num / std::sqrt (e0 * e1 + 1e-30);
    }
    int best = lo;
    for (int lag = lo; lag <= hi; ++lag)
        if (r[(size_t) lag] > r[(size_t) best])
            best = lag;
    const double a = r[(size_t) best - 1], b = r[(size_t) best], c = r[(size_t) best + 1];
    const double denom = a - 2.0 * b + c;
    return best + (std::abs (denom) > 1e-12 ? 0.5 * (a - c) / denom : 0.0);
}

/** Magnitude of the component at freq over [start, start+length) (Goertzel). */
inline double toneAmplitude (const std::vector<float>& x, size_t start, size_t length, double freq, double fs)
{
    const double w = 2.0 * 3.14159265358979323846 * freq / fs, coeff = 2.0 * std::cos (w);
    double s1 = 0.0, s2 = 0.0;
    for (size_t i = start; i < start + length; ++i)
    {
        const double s0 = x[i] + coeff * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    const double power = s1 * s1 + s2 * s2 - coeff * s1 * s2;
    return 2.0 * std::sqrt (std::max (power, 0.0)) / (double) length;
}

inline double toDb (double a) { return 20.0 * std::log10 (std::max (a, 1e-20)); }
} // namespace ssn::test
