/*
  ==============================================================================
    SEVIATANO EQ - ParameterManager.h
    Defines every host-automatable parameter (7 global + 24 bands x 17) and
    gives lock-free, allocation-free access to them from the audio thread.
  ==============================================================================
*/
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "../dsp/DspCommon.h"
#include <array>

namespace sevp
{
namespace ID
{
    inline constexpr const char* inGain       = "in_gain";
    inline constexpr const char* outGain      = "out_gain";
    inline constexpr const char* bypass       = "bypass";
    inline constexpr const char* oversampling = "oversampling";
    inline constexpr const char* autoGain     = "auto_gain";
    inline constexpr const char* gainMatch    = "gain_match";
    inline constexpr const char* phaseInvert  = "phase_invert";
}

/** Per-band parameter slots. */
enum class BP : int
{
    On = 0, Type, Freq, Gain, Q, Slope, Shape, Place, Bypass, Solo, Mute,
    Dyn, Threshold, Attack, Release, Range, Sidechain,
    Count
};
constexpr int kNumBandParams = (int) BP::Count;

juce::String bandParamID (int band, BP which);      // e.g. "b3_freq"
juce::String bandParamSuffix (BP which);            // e.g. "freq"

juce::StringArray filterTypeNames();
juce::StringArray slopeNames();
juce::StringArray shapeNames();
juce::StringArray placementNames();
juce::StringArray oversamplingNames();
juce::StringArray phaseNames();

juce::String formatFrequency (double hz, bool withUnit = true);
juce::String formatGain (double db);

/** Default values for a band slot (also used by "reset band"). */
sev::BandSettings defaultBandSettings (int band);

class ParameterManager
{
public:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    explicit ParameterManager (juce::AudioProcessorValueTreeState& state);

    //== audio thread (lock-free reads) ========================================
    sev::BandSettings readBand (int band) const noexcept;
    float  inGainDb() const noexcept       { return globals.inGain->load(); }
    float  outGainDb() const noexcept      { return globals.outGain->load(); }
    bool   isBypassed() const noexcept     { return globals.bypass->load() > 0.5f; }
    int    oversamplingIndex() const noexcept { return (int) globals.oversampling->load(); }
    bool   autoGainOn() const noexcept     { return globals.autoGain->load() > 0.5f; }
    bool   gainMatchOn() const noexcept    { return globals.gainMatch->load() > 0.5f; }
    int    phaseMode() const noexcept      { return (int) globals.phase->load(); }

    //== message thread ========================================================
    juce::RangedAudioParameter* bandParam (int band, BP which) const noexcept;
    juce::RangedAudioParameter* globalParam (const char* id) const noexcept;

    /** Sets a band parameter from a plain (real-world) value, notifying the host. */
    void setBand (int band, BP which, float plainValue, bool asGesture = true);

    /** Writes a full band (paste, presets, EQ match). */
    void writeBand (int band, const sev::BandSettings& s);

    /** Resets a band to neutral gain/Q while keeping it enabled where it is. */
    void resetBand (int band);

    /** First disabled band slot, or -1 if all 24 are in use. */
    int findFreeBand() const noexcept;

    juce::AudioProcessorValueTreeState& getState() noexcept { return apvts; }

private:
    juce::AudioProcessorValueTreeState& apvts;

    struct BandPtrs
    {
        std::array<std::atomic<float>*, kNumBandParams> raw {};
        std::array<juce::RangedAudioParameter*, kNumBandParams> param {};
    };
    std::array<BandPtrs, sev::kMaxBands> bands;

    struct Globals
    {
        std::atomic<float>* inGain = nullptr;
        std::atomic<float>* outGain = nullptr;
        std::atomic<float>* bypass = nullptr;
        std::atomic<float>* oversampling = nullptr;
        std::atomic<float>* autoGain = nullptr;
        std::atomic<float>* gainMatch = nullptr;
        std::atomic<float>* phase = nullptr;
    } globals;
};

} // namespace sevp
