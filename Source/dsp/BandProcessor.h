/*
  ==============================================================================
    SEVIATANO EQ - BandProcessor.h
    One EQ band running on the audio thread:
      * parameter smoothing (log-frequency, dB gain, log-Q) -> no zipper noise
      * coefficients recomputed every kSubBlock samples while moving
      * click-free crossfade when the filter structure changes
        (type, slope, shape, enable, bypass, mute)
      * dynamic EQ: band-limited detector (internal or external sidechain),
        attack/release envelope, threshold, soft knee, +/- range
    No allocation, no locks, no system calls.
  ==============================================================================
*/
#pragma once

#include "FilterDesign.h"
#include <atomic>

namespace sev
{
class BandProcessor
{
public:
    static constexpr int    kSubBlock        = 16;     // coefficient update interval (samples)
    static constexpr double kSmoothingMs     = 18.0;   // parameter smoothing time constant
    static constexpr double kCrossfadeMs     = 12.0;   // structural crossfade length
    static constexpr double kKneeDb          = 6.0;    // dynamic EQ soft knee width

    BandProcessor() = default;

    void prepare (double sampleRate) noexcept;
    void reset() noexcept;

    /** Sets the new target (call once per block from the audio thread). */
    void setTarget (const BandSettings& s) noexcept;

    /** Processes 1 or 2 channels in place. det = optional external detector
        channels (sidechain, already in the band's domain), nullptr = internal. */
    void process (float* const* ch, int numCh, const float* const* det, int numDet, int n) noexcept;

    /** True if the band currently does anything (incl. a running fade). */
    bool needsProcessing() const noexcept;

    /** Current (smoothed) parameters, used by the engine for Solo. */
    BandParams currentParams() const noexcept;

    double dynamicOffsetDb() const noexcept { return dynOffsetDb; }

private:
    struct Slot
    {
        BandResponse::Mode mode = BandResponse::Mode::Identity;
        Cascade            cascade;
        Biquad             audition;
        CascadeState       st[2];
        BiquadState        aud[2];
        int                key = -1;

        void resetStates() noexcept
        {
            for (auto& s : st)  s.reset();
            for (auto& a : aud) a.reset();
        }

        inline double run (int c, double x) noexcept
        {
            switch (mode)
            {
                case BandResponse::Mode::Filter: return st[c].process (x, cascade);
                case BandResponse::Mode::Mute:   return x - aud[c].process (x, audition);
                case BandResponse::Mode::Identity:
                default:                         return x;
            }
        }
    };

    static int  structuralKey (const BandSettings& s) noexcept;
    static BandResponse::Mode modeFor (const BandSettings& s) noexcept;

    void rebuildCurrentSlot() noexcept;
    void rebuildDetector() noexcept;
    bool advanceSmoothing (int numSamples) noexcept;
    void updateDynamics (const float* const* src, int numSrc, int offset, int m) noexcept;

    double fs = 48000.0;
    BandSettings target;
    bool  hasTarget = false;

    // smoothed values
    double curLogF = std::log (1000.0), curGain = 0.0, curLogQ = std::log (0.7071);
    double tgtLogF = curLogF,           tgtGain = 0.0, tgtLogQ = curLogQ;
    bool   smoothing = false;

    Slot slots[2];
    int  cur = 0;
    int  fadeRemaining = 0, fadeLength = 1;

    // dynamics
    Biquad      detCoeffs;
    BiquadState detSt[2];
    double env = 0.0, atkCoef = 0.0, relCoef = 0.0;
    double dynOffsetDb = 0.0, appliedOffsetDb = 0.0;
    bool   lastUsedSidechain = false;
};

} // namespace sev
