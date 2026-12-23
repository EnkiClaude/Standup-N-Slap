// SPDX-License-Identifier: AGPL-3.0-only
#include "Textures.h"

#include "Theme.h"

#include <array>
#include <cmath>

namespace ssnui::textures
{
namespace
{
    /** 2-D value noise on a 256 × 256 lattice, smoothly interpolated, in [0, 1]. */
    class Noise
    {
    public:
        explicit Noise (juce::uint32 seed)
        {
            juce::Random r ((juce::int64) seed);
            for (auto& v : table)
                v = r.nextFloat();
        }

        float operator() (float x, float y) const noexcept
        {
            const float fx = std::floor (x), fy = std::floor (y);
            const int xi = (int) fx & 255, yi = (int) fy & 255;
            float tx = x - fx, ty = y - fy;
            tx = tx * tx * (3.0f - 2.0f * tx);
            ty = ty * ty * (3.0f - 2.0f * ty);
            const float a = at (xi, yi), b = at (xi + 1, yi), c = at (xi, yi + 1), d = at (xi + 1, yi + 1);
            return a + (b - a) * tx + (c - a) * ty + (a - b - c + d) * tx * ty;
        }

        float fbm (float x, float y, int octaves) const noexcept
        {
            float sum = 0.0f, amp = 0.5f, norm = 0.0f;
            for (int o = 0; o < octaves; ++o)
            {
                sum += amp * (*this) (x, y);
                norm += amp;
                x *= 2.03f;
                y *= 2.03f;
                amp *= 0.5f;
            }
            return sum / norm;
        }

    private:
        float at (int x, int y) const noexcept { return table[(size_t) ((y & 255) * 256 + (x & 255))]; }
        std::array<float, 256 * 256> table {};
    };

    juce::PixelRGB mix (juce::Colour a, juce::Colour b, float t) noexcept
    {
        const auto c = a.interpolatedWith (b, juce::jlimit (0.0f, 1.0f, t));
        juce::PixelRGB p;
        p.setARGB (255, c.getRed(), c.getGreen(), c.getBlue());
        return p;
    }
} // namespace

juce::Image wood (int width, int height, juce::Colour light, juce::Colour dark, float linesPerPixel, bool vertical,
                  juce::uint32 seed, float waviness)
{
    // A software image: its RGB format really is 3 bytes a pixel (the native macOS and Direct2D
    // images store RGB as ARGB, and PixelRGB writes would leave their alpha unset).
    juce::Image img (juce::Image::RGB, width, height, false, juce::SoftwareImageType());
    const Noise n (seed), fibre (seed * 7919u + 13u);
    juce::Image::BitmapData data (img, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
        {
            // u runs across the grain, v along it.
            const float u = vertical ? (float) x : (float) y, v = vertical ? (float) y : (float) x;
            const float warp = 14.0f * n.fbm (u * 0.004f, v * 0.0012f, 3) + 3.0f * n (u * 0.03f, v * 0.006f);
            const float phase = (u + 40.0f * waviness * warp) * linesPerPixel * juce::MathConstants<float>::twoPi;
            float ring = 0.5f + 0.5f * std::sin (phase);
            ring = std::pow (ring, 3.0f); // thin dark late-wood lines
            const float figure = n.fbm (u * 0.01f, v * 0.002f, 2);
            const float fib = fibre (u * 0.9f, v * 0.04f);
            const float t = 0.55f * ring + 0.25f * figure + 0.2f * fib;
            *reinterpret_cast<juce::PixelRGB*> (data.getPixelPointer (x, y)) = mix (light, dark, t);
        }
    return img;
}

juce::Image brushedMetal (int width, int height, juce::Colour base, juce::uint32 seed)
{
    // A software image: its RGB format really is 3 bytes a pixel (the native macOS and Direct2D
    // images store RGB as ARGB, and PixelRGB writes would leave their alpha unset).
    juce::Image img (juce::Image::RGB, width, height, false, juce::SoftwareImageType());
    const Noise n (seed);
    juce::Image::BitmapData data (img, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
        {
            const float streak = n ((float) x * 0.01f, (float) y * 0.9f) * 0.7f + n ((float) x * 0.002f, (float) y * 0.35f) * 0.3f;
            const float speck = n ((float) x * 0.7f, (float) y * 0.7f);
            const float t = (streak - 0.5f) * 0.16f + (speck - 0.5f) * 0.05f;
            const auto c = t >= 0.0f ? base.brighter (t * 2.2f) : base.darker (-t * 2.2f);
            juce::PixelRGB p;
            p.setARGB (255, c.getRed(), c.getGreen(), c.getBlue());
            *reinterpret_cast<juce::PixelRGB*> (data.getPixelPointer (x, y)) = p;
        }
    return img;
}

juce::Image leather (int width, int height, juce::Colour base, juce::uint32 seed)
{
    // A software image: its RGB format really is 3 bytes a pixel (the native macOS and Direct2D
    // images store RGB as ARGB, and PixelRGB writes would leave their alpha unset).
    juce::Image img (juce::Image::RGB, width, height, false, juce::SoftwareImageType());
    const Noise n (seed);
    juce::Image::BitmapData data (img, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
        {
            // Pebbled grain: cells from a high-frequency noise, with a little slow variation.
            const float cell = n ((float) x * 0.35f, (float) y * 0.35f);
            const float pebble = std::abs (cell - 0.5f) * 2.0f;
            const float slow = n.fbm ((float) x * 0.004f, (float) y * 0.004f, 3);
            const float t = (0.5f - pebble) * 0.12f + (slow - 0.5f) * 0.18f;
            const auto c = t >= 0.0f ? base.brighter (t * 1.6f) : base.darker (-t * 1.6f);
            juce::PixelRGB p;
            p.setARGB (255, c.getRed(), c.getGreen(), c.getBlue());
            *reinterpret_cast<juce::PixelRGB*> (data.getPixelPointer (x, y)) = p;
        }
    return img;
}

Shared::Shared()
{
    background = leather (2 * kDesignWidth, 2 * kDesignHeight, colours::background, 11);
    panel = brushedMetal (2 * kDesignWidth, 2 * kDesignHeight, colours::panel, 23);
    header = wood (2 * kDesignWidth, 2 * kHeaderHeight, colours::walnutLight, colours::walnutDark, 0.03f, false, 37, 0.45f);
}
} // namespace ssnui::textures
