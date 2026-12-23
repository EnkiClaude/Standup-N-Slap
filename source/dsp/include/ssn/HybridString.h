// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "ssn/FdtdString.h"
#include "ssn/ModalString.h"

namespace ssn
{
/** One string of the Standard engine (docs/design/string-core.md): the vertical
    polarisation (towards the fingerboard) is an FDTD string with the distributed barrier,
    the horizontal one a modal string. They share Kirchhoff–Carrier tension modulation.

    Level of detail: once the vertical motion has stayed well clear of the board for a while,
    its state is projected onto modes and it continues as a (much cheaper) modal string,
    cross-faded over a few ms. A pluck or palm force moves it back onto the grid. */
class HybridString
{
public:
    void prepare (double sampleRate) noexcept;
    void reset() noexcept;

    /** Moves the stopping finger. glideSeconds > 0 slides there (legato), else jumps. */
    void setStop (const StringSetup& setup, float glideSeconds) noexcept;

    void pluck (const PluckParams& p, float gain) noexcept;

    /** Expressive pitch offset in semitones on top of the stop (pitch bend, vibrato, MPE).
        Applied at the slide update rate (every kGlideInterval samples), so it can change
        every sample without cost. */
    void setPitchOffset (float semitones) noexcept { pitchOffset = semitones; }
    float getPitchOffset() const noexcept { return pitchOffset; }
    /** The sounding pitch (stop + slide + offset) in semitones above the open string. */
    float soundingSemitones() const noexcept { return setup.semitones + appliedOffset; }
    bool isSliding() const noexcept { return glideStep > 0.0f || glideStep < 0.0f; }

    /** Palm / external force on the vertical polarisation (see FdtdString). */
    void setExternalForce (float position, float width, float newtons) noexcept;

    /** The bow on the horizontal polarisation (ModalString::setBowContact / setBow): contact
        point (m from the bridge) and hair width (m), normal force (N, 0 = off the string),
        signed bow velocity (m/s) and rosin noise. */
    void setBow (float position, float width, float force, float velocity, float noise) noexcept
    {
        horiz.setBowContact (position, width);
        horiz.setBow (force, velocity, noise);
    }
    bool isBowed() const noexcept { return horiz.isBowed(); }

    /** Light left-hand touch for harmonics (ModalString::setTouch) on both polarisations:
        position (m from the bridge), finger width (m), resistance (kg/s; 0 = lifted). */
    void setTouch (float position, float width, float resistance) noexcept
    {
        horiz.setTouch (position, width, resistance);
        vertModal.setTouch (position, width, resistance);
        vert.setTouch (position, width, resistance);
    }
    bool isTouched() const noexcept { return horiz.isTouched(); }
    float touchPosition() const noexcept { return horiz.touchPosition(); } ///< from the bridge (m)

    /** Left hand lifts / damps: adds decay of rate sigma (1/s); 0 removes it. */
    void setMute (float sigma) noexcept;

    /** Advances one sample. */
    void tick() noexcept;

    /** Bridge drive for the body: vertical + coupling × horizontal force (N). */
    float bridgeDrive() const noexcept { return drive; }
    float contactForce() const noexcept { return contact; }
    /** String velocity at the magnetic pickup (0.2 m from the bridge), m/s: the vertical
        polarisation (facing the coil) plus a little of the horizontal. */
    float pickupVelocity() const noexcept { return pickup; }
    /** Bridge drive implied by the current static displacement (for filter priming). */
    float staticBridgeDrive() const noexcept;
    /** Brings the vertical polarisation onto the grid (as pluck() does), so the static drive
        read before a pluck is on the same footing as the one read after it. */
    void prepareExcitation() noexcept { moveToGrid(); }

    bool isActive() const noexcept { return vert.isActive() || vertModal.isActive() || horiz.isActive(); }
    bool isVerticalOnGrid() const noexcept { return onGrid; }
    float currentSemitones() const noexcept { return setup.semitones; }
    /** New string settings (material, action, tuning …) at the current stop; a slide in
        progress carries on to its target. */
    void restring (StringSetup s) noexcept
    {
        s.semitones = setup.semitones;
        setup = s;
        applySetup (isSliding());
    }

    /** Disables the grid→modal hand-off (for tests and HQ renders). */
    void setLevelOfDetail (bool enabled) noexcept { lodEnabled = enabled; }

    static constexpr float kHorizontalCoupling = 0.6f;
    static constexpr float kPickupHorizontal = 0.3f;

    ModalString& horizontal() noexcept { return horiz; }
    FdtdString& vertical() noexcept { return vert; }

private:
    void applySetup (bool glide) noexcept;
    void applyOffset() noexcept;
    void moveToGrid() noexcept;
    void moveToModes() noexcept;

    ModalString horiz, vertModal;
    FdtdString vert;
    StringSetup setup;
    double fs = 48000.0;
    float targetSemis = 0.0f, glideStep = 0.0f, drive = 0.0f, contact = 0.0f, pickup = 0.0f;
    int glideCounter = 0;
    float pitchOffset = 0.0f, appliedOffset = 0.0f, baseOffset = 0.0f, muteSigma = 0.0f;
    /** Offsets within this many semitones of the last full configure use the cheap retune. */
    static constexpr float kRetuneRange = FdtdString::kRetuneSemitones;
    static constexpr int kGlideInterval = 64; // samples between re-configurations during a slide

    bool onGrid = true, lodEnabled = true, vertStale = false;
    int lodCounter = 0, clearSamples = 0, sinceExcite = 0;
    int fadeLength = 480, fadePos = -1; // ≥ 0 while cross-fading grid → modes
    static constexpr int kLodInterval = 128;
};
} // namespace ssn
