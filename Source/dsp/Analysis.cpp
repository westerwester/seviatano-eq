/*
  ==============================================================================
    SEVIATANO EQ - Analysis.cpp
  ==============================================================================
*/
#include "Analysis.h"
#include "EQEngine.h"

namespace sev
{
//==============================================================================
FFT::FFT (int order) { setOrder (order); }

void FFT::setOrder (int order)
{
    ord = std::clamp (order, 4, 16);
    n = 1 << ord;
    twiddles.resize ((size_t) n / 2);
    for (int k = 0; k < n / 2; ++k)
        twiddles[(size_t) k] = std::polar (1.0f, (float) (-kTwoPi * k / n));

    bitrev.resize ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        int r = 0;
        for (int b = 0; b < ord; ++b)
            if (i & (1 << b))
                r |= 1 << (ord - 1 - b);
        bitrev[(size_t) i] = r;
    }
}

void FFT::forward (std::complex<float>* a) const noexcept
{
    for (int i = 0; i < n; ++i)
    {
        const int j = bitrev[(size_t) i];
        if (j > i)
            std::swap (a[i], a[j]);
    }

    for (int len = 2; len <= n; len <<= 1)
    {
        const int half = len >> 1;
        const int step = n / len;
        for (int i = 0; i < n; i += len)
        {
            for (int j = 0; j < half; ++j)
            {
                const auto u = a[i + j];
                const auto v = a[i + j + half] * twiddles[(size_t) (j * step)];
                a[i + j]        = u + v;
                a[i + j + half] = u - v;
            }
        }
    }
}

//==============================================================================
void SpectrumProcessor::setOrder (int order)
{
    fft.setOrder (order);
    const int n = fft.getSize();
    window.resize ((size_t) n);
    work.resize ((size_t) n);

    double sum = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (kTwoPi * i / (double) n);   // Hann
        window[(size_t) i] = (float) w;
        sum += w;
    }
    normalisation = (float) (2.0 / sum);   // full-scale sine -> 0 dBFS
}

void SpectrumProcessor::compute (const float* samples, float* outDb)
{
    const int n = fft.getSize();
    for (int i = 0; i < n; ++i)
        work[(size_t) i] = { samples[i] * window[(size_t) i], 0.0f };

    fft.forward (work.data());

    for (int k = 0; k <= n / 2; ++k)
    {
        const float mag = std::abs (work[(size_t) k]) * normalisation;
        outDb[k] = 20.0f * std::log10 (mag + 1.0e-12f);
    }
}

void binsToPoints (const float* binDb, int numBins, double fs, int fftSize,
                   const float* pointFreqs, int numPoints, float* outDb) noexcept
{
    const double binPerHz = (double) fftSize / fs;

    for (int j = 0; j < numPoints; ++j)
    {
        const double f   = pointFreqs[j];
        const double fLo = j > 0 ? std::sqrt (f * pointFreqs[j - 1]) : f;
        const double fHi = j < numPoints - 1 ? std::sqrt (f * pointFreqs[j + 1]) : f;
        const double bLo = fLo * binPerHz, bHi = fHi * binPerHz, b = f * binPerHz;

        if (b > numBins - 1)
        {
            outDb[j] = -200.0f;
            continue;
        }

        const int first = (int) std::ceil (bLo);
        const int last  = std::min (numBins - 1, (int) std::floor (bHi));

        if (last >= first && first >= 0)
        {
            float m = -400.0f;
            for (int k = first; k <= last; ++k)
                m = std::max (m, binDb[k]);
            outDb[j] = m;
        }
        else
        {
            const int k0 = std::clamp ((int) std::floor (b), 0, numBins - 1);
            const int k1 = std::min (k0 + 1, numBins - 1);
            const double t = b - k0;
            outDb[j] = (float) (binDb[k0] + (binDb[k1] - binDb[k0]) * t);
        }
    }
}

void smoothOctave (const float* inDb, const float* freqs, int n, double widthOct, float* outDb)
{
    if (widthOct <= 0.0 || n <= 0)
    {
        std::copy (inDb, inDb + n, outDb);
        return;
    }

    const double ratio = std::pow (2.0, 0.5 * widthOct);
    std::vector<double> power ((size_t) n), prefix ((size_t) n + 1, 0.0);
    for (int i = 0; i < n; ++i)
    {
        power[(size_t) i] = std::pow (10.0, inDb[i] / 10.0);
        prefix[(size_t) i + 1] = prefix[(size_t) i] + power[(size_t) i];
    }

    int lo = 0, hi = 0;
    for (int i = 0; i < n; ++i)
    {
        const double fLo = freqs[i] / ratio, fHi = freqs[i] * ratio;
        while (lo < i && freqs[lo] < fLo) ++lo;
        if (hi < i) hi = i;
        while (hi + 1 < n && freqs[hi + 1] <= fHi) ++hi;
        const double mean = (prefix[(size_t) hi + 1] - prefix[(size_t) lo]) / (double) (hi - lo + 1);
        outDb[i] = (float) (10.0 * std::log10 (mean + 1.0e-30));
    }
}

//==============================================================================
void EQResponse::build (const BandSettings* settings, double fs, const double* dynOffsetsDb) noexcept
{
    for (int i = 0; i < kMaxBands; ++i)
    {
        active[i]    = settings[i].enabled;
        placement[i] = settings[i].placement;
        const double off = (dynOffsetsDb != nullptr && settings[i].isDynamic()) ? dynOffsetsDb[i] : 0.0;
        bands[i].build (settings[i], fs, off);
    }
}

std::complex<double> EQResponse::combined (double w, Placement view) const noexcept
{
    std::complex<double> h (1.0, 0.0);
    for (int i = 0; i < kMaxBands; ++i)
        if (active[i] && bands[i].mode != BandResponse::Mode::Identity
            && EQEngine::placementAffects (placement[i], view))
            h *= bands[i].at (w);
    return h;
}

bool EQResponse::usesPlacement (Placement p) const noexcept
{
    for (int i = 0; i < kMaxBands; ++i)
        if (active[i] && placement[i] == p)
            return true;
    return false;
}

double computeAutoGainDb (const BandSettings* settings, double internalFs, double hostFs) noexcept
{
    EQResponse r;
    r.build (settings, internalFs);

    constexpr int kPoints = 64;
    const double fLo = 20.0;
    const double fHi = std::min (20000.0, 0.45 * hostFs);
    double sum = 0.0;

    for (int k = 0; k < kPoints; ++k)
    {
        const double f = fLo * std::pow (fHi / fLo, (k + 0.5) / kPoints);
        const double w = kTwoPi * f / internalFs;

        std::complex<double> hL (1.0, 0.0), hR (1.0, 0.0);
        for (int i = 0; i < kMaxBands; ++i)
        {
            if (! r.active[i] || r.bands[i].mode == BandResponse::Mode::Identity)
                continue;
            const auto h = r.bands[i].at (w);
            switch (r.placement[i])
            {
                case Placement::Stereo:
                case Placement::Mid:   hL *= h; hR *= h; break;
                case Placement::Left:  hL *= h; break;
                case Placement::Right: hR *= h; break;
                case Placement::Side:  break;   // side energy is ignored in this estimate
            }
        }
        sum += 0.5 * (std::norm (hL) + std::norm (hR));
    }

    const double meanPower = sum / kPoints;
    if (meanPower <= 1.0e-12 || ! std::isfinite (meanPower))
        return 0.0;
    return std::clamp (-10.0 * std::log10 (meanPower), -24.0, 24.0);
}

//==============================================================================
namespace
{
    double bellDb (double f, double fc, double gainDb, double q) noexcept
    {
        BandParams p;
        p.type = FilterType::Bell;
        p.freq = fc;
        p.gainDb = gainDb;
        p.q = q;
        return gainToDb (std::abs (FilterDesign::analogResponse (p, f)), -240.0);
    }
}

int computeEqMatch (const float* refDb, const float* curDb, const float* freqs, int n,
                    int maxBands, double maxGainDb, MatchBand* out)
{
    if (n < 8 || maxBands <= 0)
        return 0;

    std::vector<float> diff ((size_t) n, 0.0f), smooth ((size_t) n, 0.0f);
    std::vector<double> residual ((size_t) n, 0.0);

    // 1. raw difference where both spectra carry signal
    for (int i = 0; i < n; ++i)
    {
        const bool valid = refDb[i] > -100.0f && curDb[i] > -100.0f && freqs[i] >= 20.0f && freqs[i] <= 20000.0f;
        diff[(size_t) i] = valid ? refDb[i] - curDb[i] : 0.0f;
    }

    // 2. remove the overall level difference (that is a gain, not an EQ)
    double mean = 0.0;
    int count = 0;
    for (int i = 0; i < n; ++i)
        if (freqs[i] >= 100.0f && freqs[i] <= 10000.0f) { mean += diff[(size_t) i]; ++count; }
    if (count > 0) mean /= count;
    for (int i = 0; i < n; ++i)
        diff[(size_t) i] -= (float) mean;

    // 3. 1/3-octave moving average of the dB difference on the log grid
    {
        const double ratio = std::pow (2.0, 1.0 / 6.0);
        for (int i = 0; i < n; ++i)
        {
            double s = 0.0; int c = 0;
            for (int k = 0; k < n; ++k)
                if (freqs[k] >= freqs[i] / ratio && freqs[k] <= freqs[i] * ratio) { s += diff[(size_t) k]; ++c; }
            smooth[(size_t) i] = (float) (c > 0 ? s / c : 0.0);
        }
    }

    for (int i = 0; i < n; ++i)
        residual[(size_t) i] = std::clamp ((double) smooth[(size_t) i], -maxGainDb, maxGainDb);

    // 4. greedy fit of bells to the residual
    int numOut = 0;
    for (int b = 0; b < maxBands; ++b)
    {
        int best = -1;
        double bestAbs = 0.0;
        for (int i = 0; i < n; ++i)
        {
            if (freqs[i] < 30.0f || freqs[i] > 16000.0f) continue;
            const double a = std::abs (residual[(size_t) i]);
            if (a > bestAbs) { bestAbs = a; best = i; }
        }
        if (best < 0 || bestAbs < 0.5)
            break;

        const double g = residual[(size_t) best];
        int lo = best, hi = best;
        while (lo > 0 && residual[(size_t) lo - 1] * g > 0.0 && std::abs (residual[(size_t) lo - 1]) > 0.5 * std::abs (g)) --lo;
        while (hi < n - 1 && residual[(size_t) hi + 1] * g > 0.0 && std::abs (residual[(size_t) hi + 1]) > 0.5 * std::abs (g)) ++hi;

        const double bwOct = std::clamp (std::log2 ((double) freqs[hi] / (double) freqs[lo]), 0.2, 4.0);
        const double p2 = std::pow (2.0, bwOct);
        const double q  = std::clamp (std::sqrt (p2) / (p2 - 1.0), 0.3, 8.0);

        MatchBand mb { (double) freqs[best], std::clamp (g, -maxGainDb, maxGainDb), q };
        for (int i = 0; i < n; ++i)
            residual[(size_t) i] -= bellDb (freqs[i], mb.freq, mb.gainDb, mb.q);

        out[numOut++] = mb;
    }

    // 5. refinement: nudge each gain towards the remaining error at its centre
    for (int pass = 0; pass < 4; ++pass)
    {
        for (int b = 0; b < numOut; ++b)
        {
            int idx = 0;
            for (int i = 1; i < n; ++i)
                if (std::abs (freqs[i] - out[b].freq) < std::abs (freqs[idx] - out[b].freq)) idx = i;

            const double delta = 0.6 * residual[(size_t) idx];
            const double newGain = std::clamp (out[b].gainDb + delta, -maxGainDb, maxGainDb);
            for (int i = 0; i < n; ++i)
                residual[(size_t) i] += bellDb (freqs[i], out[b].freq, out[b].gainDb, out[b].q)
                                      - bellDb (freqs[i], out[b].freq, newGain, out[b].q);
            out[b].gainDb = newGain;
        }
    }

    return numOut;
}

} // namespace sev
