/*
  ==============================================================================
    SEVIATANO EQ - Analysis.h
    FFT, lock-free analyser FIFO, spectrum computation, EQ-curve helpers,
    auto-gain estimate and EQ Match fitting. Plain C++17, no JUCE.

    Threading:
      AnalyzerFifo::push*  -> audio thread (wait-free, no allocation)
      everything else      -> GUI / message thread
  ==============================================================================
*/
#pragma once

#include "FilterDesign.h"
#include <atomic>
#include <vector>

namespace sev
{
//==============================================================================
/** Iterative radix-2 complex FFT. */
class FFT
{
public:
    explicit FFT (int order = 12);
    void setOrder (int order);               // allocates
    int  getSize() const noexcept { return n; }
    int  getOrder() const noexcept { return ord; }
    void forward (std::complex<float>* data) const noexcept;

private:
    int n = 0, ord = 0;
    std::vector<std::complex<float>> twiddles;
    std::vector<int> bitrev;
};

//==============================================================================
/** Single-producer ring buffer that always holds the most recent samples. */
class AnalyzerFifo
{
public:
    static constexpr int kCapacity = 1 << 16;   // 65536 samples, fixed: never reallocated

    AnalyzerFifo() : buffer ((size_t) kCapacity, 0.0f) {}

    /** Audio thread. out = ga*a + gb*b (b may be nullptr). */
    void push (const float* a, const float* b, float ga, float gb, int n) noexcept
    {
        auto w = written.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i)
        {
            const float v = b != nullptr ? ga * a[i] + gb * b[i] : ga * a[i];
            buffer[(size_t) ((w + (uint64_t) i) & (uint64_t) (kCapacity - 1))] = v;
        }
        written.store (w + (uint64_t) n, std::memory_order_release);
    }

    /** GUI thread: copies the latest n samples (n <= kCapacity / 2). */
    void readLatest (float* dest, int n) const noexcept
    {
        const auto w = written.load (std::memory_order_acquire);
        const uint64_t start = w >= (uint64_t) n ? w - (uint64_t) n : 0;
        for (int i = 0; i < n; ++i)
        {
            const uint64_t idx = start + (uint64_t) i;
            dest[i] = idx < w ? buffer[(size_t) (idx & (uint64_t) (kCapacity - 1))] : 0.0f;
        }
    }

    uint64_t totalWritten() const noexcept { return written.load (std::memory_order_acquire); }

private:
    std::vector<float> buffer;
    std::atomic<uint64_t> written { 0 };
};

//==============================================================================
/** Windowed FFT -> dB per bin (0 dBFS = full-scale sine). */
class SpectrumProcessor
{
public:
    explicit SpectrumProcessor (int order = 12) { setOrder (order); }
    void setOrder (int order);
    int  getSize() const noexcept { return fft.getSize(); }
    int  getNumBins() const noexcept { return fft.getSize() / 2 + 1; }

    /** samples: getSize() values. outDb: getNumBins() values. */
    void compute (const float* samples, float* outDb);

private:
    FFT fft;
    std::vector<float> window;
    std::vector<std::complex<float>> work;
    float normalisation = 1.0f;
};

/** Maps FFT bins onto display points (max over bins when several fall on one point,
    linear interpolation in dB when the point lies between bins). */
void binsToPoints (const float* binDb, int numBins, double fs, int fftSize,
                   const float* pointFreqs, int numPoints, float* outDb) noexcept;

/** Fractional-octave smoothing on a log-spaced grid (width in octaves, 0 = off). */
void smoothOctave (const float* inDb, const float* freqs, int n, double widthOct, float* outDb);

//==============================================================================
/** Responses of all bands for display / auto gain (exactly what the engine runs). */
struct EQResponse
{
    BandResponse bands[kMaxBands];
    Placement    placement[kMaxBands] {};
    bool         active[kMaxBands] {};

    void build (const BandSettings* settings, double fs, const double* dynOffsetsDb = nullptr) noexcept;

    std::complex<double> band (int i, double w) const noexcept { return bands[i].at (w); }

    /** Product of all bands that act on the given placement view
        (Stereo bands act on every view). */
    std::complex<double> combined (double w, Placement view) const noexcept;

    /** True if any active band uses the placement. */
    bool usesPlacement (Placement p) const noexcept;
};

/** Gain (dB) that compensates the loudness change of the static EQ curve,
    estimated as the inverse of the average power gain over a pink (log-uniform)
    spectrum between 20 Hz and min(20 kHz, 0.45*hostRate). */
double computeAutoGainDb (const BandSettings* settings, double internalFs, double hostFs) noexcept;

//==============================================================================
struct MatchBand
{
    double freq = 1000.0, gainDb = 0.0, q = 1.0;
};

/** Fits up to maxBands bell filters so that "current" sounds like "reference".
    Spectra are dB values on the log-spaced frequency grid freqs[n] (long-term
    averages). Returns the number of bands written to out. */
int computeEqMatch (const float* refDb, const float* curDb, const float* freqs, int n,
                    int maxBands, double maxGainDb, MatchBand* out);

} // namespace sev
