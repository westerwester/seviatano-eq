/*
  ==============================================================================
    SEVIATANO EQ - Biquad.h
    Second-order section coefficients, state (Transposed Direct Form II in
    double precision) and cascades of up to kMaxSections sections.
  ==============================================================================
*/
#pragma once

#include "DspCommon.h"

namespace sev
{
/** Normalised biquad: H(z) = (b0 + b1 z^-1 + b2 z^-2) / (1 + a1 z^-1 + a2 z^-2) */
struct Biquad
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;

    static Biquad identity() noexcept { return {}; }

    /** Complex response at normalised angular frequency w (rad/sample). */
    std::complex<double> response (double w) const noexcept
    {
        const std::complex<double> z1 = std::polar (1.0, -w);
        const std::complex<double> z2 = z1 * z1;
        return (b0 + b1 * z1 + b2 * z2) / (1.0 + a1 * z1 + a2 * z2);
    }

    void scale (double g) noexcept { b0 *= g; b1 *= g; b2 *= g; }

    bool isFinite() const noexcept
    {
        return std::isfinite (b0) && std::isfinite (b1) && std::isfinite (b2)
            && std::isfinite (a1) && std::isfinite (a2);
    }

    /** Both poles strictly inside the unit circle (Jury criterion). */
    bool isStable() const noexcept
    {
        return std::abs (a2) < 1.0 && std::abs (a1) < 1.0 + a2;
    }
};

/** TDF-II state. Double precision keeps low-frequency / high-Q filters clean. */
struct BiquadState
{
    double s1 = 0.0, s2 = 0.0;

    inline double process (double x, const Biquad& c) noexcept
    {
        const double y = c.b0 * x + s1;
        s1 = c.b1 * x - c.a1 * y + s2;
        s2 = c.b2 * x - c.a2 * y;
        return y;
    }

    void reset() noexcept { s1 = s2 = 0.0; }

    bool isSane() const noexcept
    {
        return std::isfinite (s1) && std::isfinite (s2)
            && std::abs (s1) < 1.0e8 && std::abs (s2) < 1.0e8;
    }
};

/** A band's complete filter: up to kMaxSections biquads in series. */
struct Cascade
{
    int    numSections = 0;            // 0 = identity
    Biquad sections[kMaxSections];

    void clear() noexcept { numSections = 0; }

    void add (const Biquad& b) noexcept
    {
        if (numSections < kMaxSections)
            sections[numSections++] = b;
    }

    std::complex<double> response (double w) const noexcept
    {
        std::complex<double> h (1.0, 0.0);
        for (int i = 0; i < numSections; ++i)
            h *= sections[i].response (w);
        return h;
    }

    /** Magnitude in dB at a physical frequency (Hz) for sample rate fs. */
    double magnitudeDb (double freqHz, double fs) const noexcept
    {
        const double w = kTwoPi * std::min (freqHz, 0.5 * fs) / fs;
        return gainToDb (std::abs (response (w)), -400.0);
    }

    bool isFinite() const noexcept
    {
        for (int i = 0; i < numSections; ++i)
            if (! sections[i].isFinite())
                return false;
        return true;
    }

    bool isStable() const noexcept
    {
        for (int i = 0; i < numSections; ++i)
            if (! sections[i].isStable())
                return false;
        return true;
    }
};

struct CascadeState
{
    BiquadState s[kMaxSections];

    inline double process (double x, const Cascade& c) noexcept
    {
        for (int i = 0; i < c.numSections; ++i)
            x = s[i].process (x, c.sections[i]);
        return x;
    }

    void reset() noexcept
    {
        for (auto& st : s)
            st.reset();
    }

    bool isSane() const noexcept
    {
        for (auto& st : s)
            if (! st.isSane())
                return false;
        return true;
    }
};

} // namespace sev
