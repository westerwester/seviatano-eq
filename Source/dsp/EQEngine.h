/*
  ==============================================================================
    SEVIATANO EQ - EQEngine.h
    The complete equaliser: 24 BandProcessors in series with per-band channel
    placement (Stereo / Left / Right / Mid / Side), band Solo audition and a
    final numerical safety check. Runs at the internal (oversampled) rate.
  ==============================================================================
*/
#pragma once

#include "BandProcessor.h"
#include <array>
#include <vector>

namespace sev
{
class EQEngine
{
public:
    EQEngine();

    /** Allocates scratch memory. Message thread / prepareToPlay only. */
    void prepare (double sampleRate, int maxBlockSize);

    /** Changes the processing rate without allocating (oversampling switch). */
    void setSampleRate (double sampleRate) noexcept;

    void reset() noexcept;

    void setBandSettings (int index, const BandSettings& s) noexcept;
    const BandSettings& getBandSettings (int index) const noexcept { return settings[(size_t) index]; }

    /** In-place processing of 1 or 2 channels. sc = optional sidechain (1 or 2 ch). */
    void process (float* const* ch, int numCh, int n, const float* const* sc, int numSc) noexcept;

    double getSampleRate() const noexcept { return fs; }
    double getDynamicOffsetDb (int index) const noexcept { return bands[(size_t) index].dynamicOffsetDb(); }
    int    getSoloBand() const noexcept { return soloBand; }
    bool   lastBlockWasSilencedForSafety() const noexcept { return safetyTripped; }

    /** Which bands affect a given output "view" - used by display & auto gain. */
    static bool placementAffects (Placement p, Placement view) noexcept;

private:
    enum class Domain { LR, MS };

    static void toMS (float* l, float* r, int n) noexcept;
    static void toLR (float* m, float* s, int n) noexcept;
    void processSolo (float* const* ch, int numCh, int n, Domain& dom) noexcept;

    double fs = 48000.0;
    std::array<BandProcessor, kMaxBands> bands;
    std::array<BandSettings,  kMaxBands> settings;

    std::vector<float> scMid, scSide;
    int maxBlock = 0;

    // Solo audition
    Biquad      soloCoeffs;
    BiquadState soloSt[2];
    int         soloBand = -1, lastSoloBand = -1;
    double      soloMix = 0.0;

    bool safetyTripped = false;
};

} // namespace sev
