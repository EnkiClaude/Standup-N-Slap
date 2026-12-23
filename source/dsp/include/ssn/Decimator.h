// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <array>
#include <cmath>

namespace ssn
{
/** Windowed-sinc FIR decimator by an integer factor (1 = passthrough), several channels.
    primeDelta() shifts a channel's history by a constant so a step in a slowly-built-up
    signal (e.g. the static bridge force of a pulled string) does not ring through the FIR. */
template <int Channels, int Taps = 31>
class Decimator
{
public:
    static constexpr int kTaps = Taps;
    void prepare (int factor) noexcept
    {
        ratio = factor < 1 ? 1 : factor;
        const double fc = 0.45 / ratio; // cycles per input sample
        double sum = 0.0;
        for (int n = 0; n < Taps; ++n)
        {
            const double t = n - (Taps - 1) / 2.0;
            const double x = 2.0 * fc * t;
            const double sinc = std::abs (t) < 1e-9 ? 1.0 : std::sin (3.141592653589793 * x) / (3.141592653589793 * x);
            const double w = 0.42 - 0.5 * std::cos (2 * 3.141592653589793 * n / (Taps - 1))
                             + 0.08 * std::cos (4 * 3.141592653589793 * n / (Taps - 1));
            coef[(size_t) n] = (float) (2.0 * fc * sinc * w);
            sum += 2.0 * fc * sinc * w;
        }
        for (auto& c : coef)
            c = (float) (c / sum);
        reset();
    }

    void reset() noexcept
    {
        for (auto& h : hist)
            h.fill (0.0f);
        pos = 0;
    }

    /** History is stored twice (pos and pos + Taps) so the FIR reads one contiguous span. */
    void push (const std::array<float, (size_t) Channels>& x) noexcept
    {
        pos = pos == 0 ? Taps - 1 : pos - 1;
        for (int c = 0; c < Channels; ++c)
            hist[(size_t) c][(size_t) pos] = hist[(size_t) c][(size_t) (pos + Taps)] = x[(size_t) c];
    }

    /** Output after the latest push (call once per `ratio` pushes). */
    float output (int channel) const noexcept
    {
        const float* hp = hist[(size_t) channel].data() + pos; // hp[0] = newest
        if (ratio == 1)
            return hp[0];
        float acc = 0.0f;
        for (int n = 0; n < Taps; ++n)
            acc += coef[(size_t) n] * hp[n];
        return acc;
    }

    void primeDelta (int channel, float delta) noexcept
    {
        for (auto& h : hist[(size_t) channel])
            h += delta;
    }

    int getRatio() const noexcept { return ratio; }
    int getDelay() const noexcept { return ratio == 1 ? 0 : (Taps - 1) / 2; }

private:
    std::array<float, (size_t) Taps> coef {};
    std::array<std::array<float, (size_t) (2 * Taps)>, (size_t) Channels> hist {};
    int pos = 0, ratio = 1;
};
} // namespace ssn
