/*
  ==============================================================================
    SEVIATANO EQ - DspCommon.h
    Shared constants, enums and small helpers for the DSP core.

    The whole folder Source/dsp is plain C++17 with NO JUCE dependency, so the
    engine can be unit-tested on its own (see tests/DspTests.cpp).
  ==============================================================================
*/
#pragma once

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>

namespace sev
{
constexpr double kPi      = 3.14159265358979323846;
constexpr double kTwoPi   = 2.0 * kPi;

constexpr int    kMaxBands      = 24;     // independent bands (architecture scales with this constant)
constexpr int    kMaxSections   = 8;      // max biquads per band (16th order = 96 dB/oct)
constexpr double kMinFreq       = 10.0;   // Hz
constexpr double kMaxFreq       = 30000.0;// Hz
constexpr double kMinQ          = 0.025;
constexpr double kMaxQ          = 40.0;
constexpr double kMinGainDb     = -30.0;
constexpr double kMaxGainDb     = 30.0;

// No filter is ever designed above this fraction of the (internal) sample rate.
// 0.47 * fs keeps every pole safely below Nyquist (fs/2). With 44.1 kHz and no
// oversampling the highest usable centre frequency is therefore 20.7 kHz; with
// 2x oversampling (88.2 kHz) the full 30 kHz range is available.
constexpr double kNyquistDesignRatio = 0.47;

enum class FilterType : int
{
    Bell = 0,
    LowShelf,
    HighShelf,
    LowCut,     // Butterworth high-pass family (maximally flat), Q = resonance
    HighCut,    // Butterworth low-pass family (maximally flat), Q = resonance
    Notch,
    BandPass,
    TiltShelf,
    HighPass,   // Linkwitz-Riley high-pass family (-6 dB at cutoff, softer knee), Q = resonance
    LowPass,    // Linkwitz-Riley low-pass family
    AllPass
};
constexpr int kNumFilterTypes = 11;

enum class Slope : int { dB6 = 0, dB12, dB18, dB24, dB36, dB48, dB72, dB96 };
constexpr int kNumSlopes = 8;

enum class Placement : int { Stereo = 0, Left, Right, Mid, Side };
constexpr int kNumPlacements = 5;

enum class BellShape : int { Clean = 0, Proportional };
constexpr int kNumBellShapes = 2;

inline int slopeToOrder (Slope s) noexcept
{
    static constexpr int orders[kNumSlopes] = { 1, 2, 3, 4, 6, 8, 12, 16 };
    return orders[std::clamp ((int) s, 0, kNumSlopes - 1)];
}

inline int slopeToDbPerOct (Slope s) noexcept { return 6 * slopeToOrder (s); }

inline double dbToGain (double db) noexcept     { return std::pow (10.0, db / 20.0); }
inline double gainToDb (double g, double floorDb = -200.0) noexcept
{
    return g > 0.0 ? std::max (floorDb, 20.0 * std::log10 (g)) : floorDb;
}

inline bool typeUsesGain (FilterType t) noexcept
{
    return t == FilterType::Bell || t == FilterType::LowShelf
        || t == FilterType::HighShelf || t == FilterType::TiltShelf;
}

inline bool typeUsesSlope (FilterType t) noexcept
{
    return t == FilterType::LowCut || t == FilterType::HighCut
        || t == FilterType::HighPass || t == FilterType::LowPass;
}

inline bool typeSupportsDynamics (FilterType t) noexcept { return typeUsesGain (t); }

inline bool typeUsesQ (FilterType t, Slope s) noexcept
{
    // A first-order (6 dB/oct) cut has no resonance.
    return ! (typeUsesSlope (t) && s == Slope::dB6);
}

/** Highest centre frequency that can be realised at sample rate fs. */
inline double maxDesignFrequency (double fs) noexcept
{
    return std::min (kMaxFreq, fs * kNyquistDesignRatio);
}

inline double clampDesignFrequency (double f, double fs) noexcept
{
    return std::clamp (f, kMinFreq, std::max (kMinFreq, maxDesignFrequency (fs)));
}

inline bool isFrequencyClamped (double f, double fs) noexcept
{
    return f > maxDesignFrequency (fs) + 1.0e-6;
}

/** Static description of one band's filter (what the user sees). */
struct BandParams
{
    FilterType type  = FilterType::Bell;
    double     freq  = 1000.0;
    double     gainDb = 0.0;
    double     q     = 0.7071;
    Slope      slope = Slope::dB24;
    BellShape  shape = BellShape::Clean;
};

/** Everything the engine needs to know about one band. */
struct BandSettings
{
    bool       enabled   = false;   // band slot in use ("attivata")
    bool       bypass    = false;   // in use but not affecting audio
    bool       solo      = false;   // audition this band's region
    bool       mute      = false;   // remove this band's region
    Placement  placement = Placement::Stereo;
    BandParams p;

    // Dynamic EQ
    bool   dynOn        = false;
    bool   useSidechain = false;
    double thresholdDb  = -24.0;
    double attackMs     = 10.0;
    double releaseMs    = 150.0;
    double rangeDb      = -6.0;     // negative = dynamic cut, positive = dynamic boost

    bool isAudible() const noexcept { return enabled && ! bypass; }
    bool isDynamic() const noexcept { return enabled && ! bypass && dynOn && typeSupportsDynamics (p.type); }
};

} // namespace sev
