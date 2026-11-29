/*
  ==============================================================================
    SEVIATANO EQ - FilterDesign.h
    Turns a BandParams description into real digital coefficients.

    Design strategy (all filters are true IIR biquads):
      * Every filter is first described as one or more ANALOG prototype sections
        (Bell, shelves, 1st/2nd-order LP/HP, BP, notch, all-pass).
      * Every section above 0.005*fs (220 Hz at 44.1 kHz) uses a
        "magnitude-matched" design: poles by impulse invariance (always stable,
        |p| = e^(-zeta*w) < 1) and zeros solved so that the digital magnitude
        equals the analog one at DC, at Nyquist and at the centre frequency.
        This removes the classic bilinear "cramping" near Nyquist, so a 16 kHz
        bell at 44.1 kHz keeps its analog shape.
        Cuts (bell/shelf) are the exact inverse of the mirrored boost, so boost
        and cut are perfectly symmetric.
      * Very low frequencies use the bilinear transform with pre-warping (exact
        centre and gain; warping is negligible there and it is better
        conditioned numerically).
      * The SAME functions are used by the audio engine and by the GUI curve,
        so the drawn curve is the real response of the running filters.
  ==============================================================================
*/
#pragma once

#include "Biquad.h"

namespace sev
{
namespace FilterDesign
{
    /** Above this normalised frequency (rad/sample) matched designs are used. */
    constexpr double kMatchedMinW = 0.01 * kPi;   // = 0.005 * fs

    enum class Method { Auto, Bilinear, Matched };

    /** Q actually used by the filter (Proportional bell shape narrows with gain). */
    double effectiveQ (const BandParams& p) noexcept;

    /** Full band filter. Frequency is clamped to the Nyquist-safe range of fs. */
    void design (const BandParams& p, double fs, Cascade& out, Method m = Method::Auto) noexcept;

    /** Region filter used for Solo, Mute and as the dynamic-EQ detector. */
    Biquad designAudition (const BandParams& p, double fs) noexcept;

    /** Ideal continuous-time response (reference for tests and EQ-match). */
    std::complex<double> analogResponse (const BandParams& p, double freqHz) noexcept;

    /** Butterworth section Qs for order n (exposed for tests). Returns count of 2nd-order sections. */
    int butterworthQs (int order, double* qsOut) noexcept;
}

/** How one band contributes to the signal - shared by engine and display. */
struct BandResponse
{
    enum class Mode { Identity, Filter, Mute };

    Mode    mode = Mode::Identity;
    Cascade cascade;
    Biquad  audition;

    /** Builds the response for the settings. dynOffsetDb is added to the gain (dynamic EQ). */
    void build (const BandSettings& s, double fs, double dynOffsetDb = 0.0) noexcept;

    std::complex<double> at (double w) const noexcept
    {
        switch (mode)
        {
            case Mode::Filter:   return cascade.response (w);
            case Mode::Mute:     return std::complex<double> (1.0, 0.0) - audition.response (w);
            case Mode::Identity:
            default:             return { 1.0, 0.0 };
        }
    }
};

} // namespace sev
