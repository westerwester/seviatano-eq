/*
  ==============================================================================
    SEVIATANO EQ - AnalyzerModel.h
    GUI-thread side of the spectrum analyser: pulls samples from the audio
    thread FIFOs, runs the FFT, applies tilt / smoothing / peak hold / freeze
    and accumulates long-term spectra for EQ Match. The audio thread only
    copies samples into lock-free ring buffers, so the analyser costs it
    almost nothing.
  ==============================================================================
*/
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../dsp/Analysis.h"
#include <vector>

class SeviatanoAudioProcessor;

namespace sevgui
{
struct AnalyzerSettings
{
    bool  showPre  = true;
    bool  showPost = true;
    bool  showSc   = false;
    int   fftOrder = 13;          // 11..15  (2048 .. 32768 points)
    float smoothing = 0.78f;      // 0 = no release smoothing, 0.97 = very slow
    float tiltDbPerOct = 4.5f;    // display tilt around 1 kHz (makes pink noise flat)
    bool  peakHold = false;
    bool  freeze = false;
    int   channel = 0;            // 0 Stereo, 1 Left, 2 Right, 3 Mid, 4 Side
    float floorDb = -90.0f;
    bool  grab = false;           // Spectrum Grab mode
};

class AnalyzerModel
{
public:
    explicit AnalyzerModel (SeviatanoAudioProcessor& p);

    AnalyzerSettings settings;
    bool msView = false;          // Mid/Side view: also compute post Mid and Side curves

    /** Frequencies (Hz) of the display points, one per graph column. */
    void setPointFrequencies (const std::vector<float>& f);
    const std::vector<float>& getPointFrequencies() const noexcept { return freqs; }

    /** Called by the editor timer (~30 Hz). */
    void update();

    const std::vector<float>& pre()  const noexcept { return preCurve; }
    const std::vector<float>& post() const noexcept { return postCurve; }
    const std::vector<float>& sc()   const noexcept { return scCurve; }
    const std::vector<float>& peak() const noexcept { return peakCurve; }
    const std::vector<float>& mid()  const noexcept { return midCurve; }
    const std::vector<float>& side() const noexcept { return sideCurve; }
    bool hasSignal() const noexcept { return signalPresent; }
    void resetPeakHold();

    //== EQ Match =============================================================
    enum class Learn { None, Reference, Current };
    void setLearning (Learn l);
    Learn getLearning() const noexcept { return learning; }
    int  referenceFrames() const noexcept { return refFrames; }
    int  currentFrames() const noexcept { return curFrames; }
    bool referenceFromSidechain() const noexcept { return refFromSc; }
    void clearMatch();
    /** Long-term averaged spectra on a fixed 20 Hz - 20 kHz grid. */
    bool getMatchSpectra (std::vector<float>& ref, std::vector<float>& cur, std::vector<float>& grid) const;

    /** Strongest spectral peaks of the visible spectrum (for Spectrum Grab): x = Hz, y = dB. */
    std::vector<juce::Point<float>> findPeaks (int maxPeaks) const;

    void saveTo (juce::ValueTree& t) const;
    void loadFrom (const juce::ValueTree& t);

private:
    /** mode: 0 stereo (power average), 1 L, 2 R, 3 Mid, 4 Side. Returns false if no new audio. */
    bool computeBins (const sev::AnalyzerFifo& l, const sev::AnalyzerFifo& r, int mode, uint64_t& lastCount);
    void binsToDisplay (std::vector<float>& curve, bool hasNewData);
    void accumulate (std::vector<double>& acc, int& frames);

    SeviatanoAudioProcessor& proc;
    sev::SpectrumProcessor spectrum { 13 };
    int currentOrder = 13;

    std::vector<float> freqs, timeA, timeB, mixBuf, bins, binsB, pts;
    std::vector<float> preCurve, postCurve, scCurve, peakCurve, midCurve, sideCurve;
    uint64_t lastPre = 0, lastPost = 0, lastSc = 0, lastMid = 0, lastSide = 0, lastLearn = 0;
    bool signalPresent = false;

    Learn learning = Learn::None;
    bool  refFromSc = false;
    std::vector<float>  matchGrid;
    std::vector<double> refAcc, curAcc;
    int refFrames = 0, curFrames = 0;
};

} // namespace sevgui
