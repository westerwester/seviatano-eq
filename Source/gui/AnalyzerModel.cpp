/*
  ==============================================================================
    SEVIATANO EQ - AnalyzerModel.cpp
  ==============================================================================
*/
#include "AnalyzerModel.h"
#include "../PluginProcessor.h"

namespace sevgui
{
static constexpr int kMatchPoints = 240;

AnalyzerModel::AnalyzerModel (SeviatanoAudioProcessor& p) : proc (p)
{
    matchGrid.resize (kMatchPoints);
    for (int i = 0; i < kMatchPoints; ++i)
        matchGrid[(size_t) i] = (float) (20.0 * std::pow (1000.0, i / (double) (kMatchPoints - 1)));
    refAcc.assign (kMatchPoints, 0.0);
    curAcc.assign (kMatchPoints, 0.0);
}

void AnalyzerModel::setPointFrequencies (const std::vector<float>& f)
{
    if (f == freqs) return;
    freqs = f;
    for (auto* c : { &preCurve, &postCurve, &scCurve, &peakCurve, &midCurve, &sideCurve })
        c->assign (freqs.size(), -200.0f);
}

void AnalyzerModel::resetPeakHold()
{
    std::fill (peakCurve.begin(), peakCurve.end(), -200.0f);
}

bool AnalyzerModel::computeBins (const sev::AnalyzerFifo& l, const sev::AnalyzerFifo& r, int mode, uint64_t& last)
{
    const uint64_t w = l.totalWritten();
    if (w == last)
        return false;
    last = w;

    const int n = spectrum.getSize();
    switch (mode)
    {
        case 1:
            l.readLatest (timeA.data(), n);
            spectrum.compute (timeA.data(), bins.data());
            break;
        case 2:
            r.readLatest (timeA.data(), n);
            spectrum.compute (timeA.data(), bins.data());
            break;
        case 3:
        case 4:
        {
            l.readLatest (timeA.data(), n);
            r.readLatest (timeB.data(), n);
            const float sgn = mode == 3 ? 1.0f : -1.0f;
            for (int i = 0; i < n; ++i)
                mixBuf[(size_t) i] = 0.5f * (timeA[(size_t) i] + sgn * timeB[(size_t) i]);
            spectrum.compute (mixBuf.data(), bins.data());
            break;
        }
        default:
        {
            l.readLatest (timeA.data(), n);
            r.readLatest (timeB.data(), n);
            spectrum.compute (timeA.data(), bins.data());
            spectrum.compute (timeB.data(), binsB.data());
            for (size_t k = 0; k < bins.size(); ++k)
            {
                const double pw = 0.5 * (std::pow (10.0, bins[k] / 10.0) + std::pow (10.0, binsB[k] / 10.0));
                bins[k] = (float) (10.0 * std::log10 (pw + 1.0e-30));
            }
            break;
        }
    }
    return true;
}

void AnalyzerModel::binsToDisplay (std::vector<float>& curve, bool hasNewData)
{
    const size_t np = freqs.size();
    if (np == 0) return;
    if (curve.size() != np) curve.assign (np, -200.0f);
    pts.resize (np);

    if (hasNewData)
        sev::binsToPoints (bins.data(), (int) bins.size(), proc.hostRate.load(), spectrum.getSize(),
                           freqs.data(), (int) np, pts.data());
    else
        std::fill (pts.begin(), pts.end(), -200.0f);

    const float rel = juce::jlimit (0.0f, 0.97f, settings.smoothing);
    for (size_t i = 0; i < np; ++i)
    {
        float v = pts[i];
        if (v > -199.0f)
            v += settings.tiltDbPerOct * std::log2 (freqs[i] / 1000.0f);
        if (v > settings.floorDb + 3.0f)
            signalPresent = true;

        float& old = curve[i];
        old = v > old ? old + (v - old) * 0.85f : old * rel + v * (1.0f - rel);
        old = juce::jmax (-200.0f, old);
    }
}

void AnalyzerModel::accumulate (std::vector<double>& acc, int& frames)
{
    std::vector<float> g ((size_t) kMatchPoints);
    sev::binsToPoints (bins.data(), (int) bins.size(), proc.hostRate.load(), spectrum.getSize(),
                       matchGrid.data(), kMatchPoints, g.data());
    for (int i = 0; i < kMatchPoints; ++i)
        acc[(size_t) i] += std::pow (10.0, g[(size_t) i] / 10.0);
    ++frames;
}

void AnalyzerModel::update()
{
    const int order = juce::jlimit (11, 15, settings.fftOrder);
    if (order != currentOrder || timeA.empty())
    {
        spectrum.setOrder (order);
        currentOrder = order;
        const int n = spectrum.getSize();
        timeA.assign ((size_t) n, 0.0f);
        timeB.assign ((size_t) n, 0.0f);
        mixBuf.assign ((size_t) n, 0.0f);
        bins.assign ((size_t) spectrum.getNumBins(), -200.0f);
        binsB.assign ((size_t) spectrum.getNumBins(), -200.0f);
    }

    auto& t = proc.taps;

    // EQ-match learning keeps running even when the display is frozen
    if (learning != Learn::None)
    {
        const bool useSc = learning == Learn::Reference && proc.sidechainActive.load();
        if (learning == Learn::Reference) refFromSc = useSc;
        const auto& l = useSc ? t.scL : t.preL;
        const auto& r = useSc ? t.scR : t.preR;
        if (computeBins (l, r, 0, lastLearn))
        {
            if (learning == Learn::Reference) accumulate (refAcc, refFrames);
            else                              accumulate (curAcc, curFrames);
        }
    }

    if (settings.freeze)
        return;

    signalPresent = false;
    const int ch = juce::jlimit (0, 4, settings.channel);

    if (settings.showPre)
        binsToDisplay (preCurve, computeBins (t.preL, t.preR, ch, lastPre));

    if (settings.showPost || settings.peakHold || settings.grab)
    {
        binsToDisplay (postCurve, computeBins (t.postL, t.postR, ch, lastPost));
        if (settings.peakHold)
        {
            if (peakCurve.size() != postCurve.size()) peakCurve.assign (postCurve.size(), -200.0f);
            for (size_t i = 0; i < postCurve.size(); ++i)
                peakCurve[i] = juce::jmax (peakCurve[i], postCurve[i]);
        }
    }

    if (settings.showSc && proc.sidechainActive.load())
        binsToDisplay (scCurve, computeBins (t.scL, t.scR, 0, lastSc));
    else
        std::fill (scCurve.begin(), scCurve.end(), -200.0f);

    if (msView)
    {
        binsToDisplay (midCurve,  computeBins (t.postL, t.postR, 3, lastMid));
        binsToDisplay (sideCurve, computeBins (t.postL, t.postR, 4, lastSide));
    }
}

void AnalyzerModel::setLearning (Learn l)
{
    learning = l;
    lastLearn = 0;
}

void AnalyzerModel::clearMatch()
{
    learning = Learn::None;
    std::fill (refAcc.begin(), refAcc.end(), 0.0);
    std::fill (curAcc.begin(), curAcc.end(), 0.0);
    refFrames = curFrames = 0;
}

bool AnalyzerModel::getMatchSpectra (std::vector<float>& ref, std::vector<float>& cur, std::vector<float>& grid) const
{
    if (refFrames < 5 || curFrames < 5)
        return false;
    ref.resize (kMatchPoints);
    cur.resize (kMatchPoints);
    for (int i = 0; i < kMatchPoints; ++i)
    {
        ref[(size_t) i] = (float) (10.0 * std::log10 (refAcc[(size_t) i] / refFrames + 1.0e-30));
        cur[(size_t) i] = (float) (10.0 * std::log10 (curAcc[(size_t) i] / curFrames + 1.0e-30));
    }
    grid = matchGrid;
    return true;
}

std::vector<juce::Point<float>> AnalyzerModel::findPeaks (int maxPeaks) const
{
    const auto& c = settings.showPost ? postCurve : preCurve;
    std::vector<juce::Point<float>> peaks;
    const int n = (int) juce::jmin (c.size(), freqs.size());
    const int span = juce::jmax (3, n / 60);

    for (int i = span; i < n - span; ++i)
    {
        const float v = c[(size_t) i];
        if (v < settings.floorDb + 12.0f || freqs[(size_t) i] < 20.0f || freqs[(size_t) i] > 20000.0f)
            continue;

        bool isMax = true;
        float minAround = v;
        for (int k = -span; k <= span && isMax; ++k)
        {
            if (k == 0) continue;
            const float o = c[(size_t) (i + k)];
            if (o > v || (o == v && k < 0)) isMax = false;
            minAround = juce::jmin (minAround, o);
        }
        if (isMax && v - minAround > 5.0f)
            peaks.push_back ({ freqs[(size_t) i], v });
    }

    std::sort (peaks.begin(), peaks.end(), [] (auto a, auto b) { return a.y > b.y; });
    if ((int) peaks.size() > maxPeaks)
        peaks.resize ((size_t) maxPeaks);
    return peaks;
}

void AnalyzerModel::saveTo (juce::ValueTree& t) const
{
    t.setProperty ("anPre", settings.showPre, nullptr);
    t.setProperty ("anPost", settings.showPost, nullptr);
    t.setProperty ("anSc", settings.showSc, nullptr);
    t.setProperty ("anOrder", settings.fftOrder, nullptr);
    t.setProperty ("anSmooth", settings.smoothing, nullptr);
    t.setProperty ("anTilt", settings.tiltDbPerOct, nullptr);
    t.setProperty ("anHold", settings.peakHold, nullptr);
    t.setProperty ("anChannel", settings.channel, nullptr);
    t.setProperty ("anFloor", settings.floorDb, nullptr);
}

void AnalyzerModel::loadFrom (const juce::ValueTree& t)
{
    settings.showPre      = (bool)  t.getProperty ("anPre", true);
    settings.showPost     = (bool)  t.getProperty ("anPost", true);
    settings.showSc       = (bool)  t.getProperty ("anSc", false);
    settings.fftOrder     = (int)   t.getProperty ("anOrder", 13);
    settings.smoothing    = (float) t.getProperty ("anSmooth", 0.78f);
    settings.tiltDbPerOct = (float) t.getProperty ("anTilt", 4.5f);
    settings.peakHold     = (bool)  t.getProperty ("anHold", false);
    settings.channel      = (int)   t.getProperty ("anChannel", 0);
    settings.floorDb      = (float) t.getProperty ("anFloor", -90.0f);
}

} // namespace sevgui
