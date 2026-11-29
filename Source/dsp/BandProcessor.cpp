/*
  ==============================================================================
    SEVIATANO EQ - BandProcessor.cpp
  ==============================================================================
*/
#include "BandProcessor.h"

namespace sev
{
void BandProcessor::prepare (double sampleRate) noexcept
{
    fs = sampleRate > 0.0 ? sampleRate : 48000.0;
    fadeLength = std::max (1, (int) std::lround (kCrossfadeMs * 0.001 * fs));
    reset();
}

void BandProcessor::reset() noexcept
{
    for (auto& s : slots)
        s.resetStates();

    for (auto& d : detSt)
        d.reset();

    fadeRemaining   = 0;
    env             = 0.0;
    dynOffsetDb     = 0.0;
    appliedOffsetDb = 0.0;

    curLogF = tgtLogF;
    curGain = tgtGain;
    curLogQ = tgtLogQ;
    smoothing = false;

    if (hasTarget)
    {
        rebuildCurrentSlot();
        rebuildDetector();
    }
}

BandResponse::Mode BandProcessor::modeFor (const BandSettings& s) noexcept
{
    if (! s.enabled) return BandResponse::Mode::Identity;
    if (s.mute)      return BandResponse::Mode::Mute;
    if (s.bypass)    return BandResponse::Mode::Identity;
    return BandResponse::Mode::Filter;
}

int BandProcessor::structuralKey (const BandSettings& s) noexcept
{
    const auto m = modeFor (s);
    if (m == BandResponse::Mode::Identity)
        return 0;
    if (m == BandResponse::Mode::Mute)
        return 1 | ((int) s.p.type << 2);
    return 2 | ((int) s.p.type << 2) | ((int) s.p.slope << 6) | ((int) s.p.shape << 10);
}

BandParams BandProcessor::currentParams() const noexcept
{
    BandParams p = target.p;
    p.freq   = std::exp (curLogF);
    p.gainDb = curGain;
    p.q      = std::exp (curLogQ);
    return p;
}

bool BandProcessor::needsProcessing() const noexcept
{
    return hasTarget && (slots[cur].mode != BandResponse::Mode::Identity || fadeRemaining > 0);
}

void BandProcessor::setTarget (const BandSettings& s) noexcept
{
    const bool wasDynamic = target.isDynamic();
    target = s;

    tgtLogF = std::log (std::clamp (s.p.freq, kMinFreq, kMaxFreq));
    tgtGain = std::clamp (s.p.gainDb, kMinGainDb, kMaxGainDb);
    tgtLogQ = std::log (std::clamp (s.p.q, kMinQ, kMaxQ));

    atkCoef = std::exp (-1.0 / (std::max (0.05, s.attackMs)  * 0.001 * fs));
    relCoef = std::exp (-1.0 / (std::max (1.0,  s.releaseMs) * 0.001 * fs));

    const int key = structuralKey (s);

    if (! hasTarget)
    {
        hasTarget = true;
        curLogF = tgtLogF; curGain = tgtGain; curLogQ = tgtLogQ;
        slots[cur].key  = key;
        slots[cur].mode = modeFor (s);
        slots[cur].resetStates();
        rebuildCurrentSlot();
        rebuildDetector();
        return;
    }

    const bool moved = std::abs (tgtLogF - curLogF) > 1.0e-6
                    || std::abs (tgtGain - curGain) > 1.0e-6
                    || std::abs (tgtLogQ - curLogQ) > 1.0e-6;

    if (key != slots[cur].key)
    {
        const int old = cur;
        cur = 1 - cur;
        slots[cur].key  = key;
        slots[cur].mode = modeFor (s);
        slots[cur].resetStates();

        const bool bothSilent = slots[old].mode == BandResponse::Mode::Identity
                             && slots[cur].mode == BandResponse::Mode::Identity;
        fadeRemaining = bothSilent ? 0 : fadeLength;

        if (slots[old].mode == BandResponse::Mode::Identity && fadeRemaining == 0)
            smoothing = false;

        rebuildCurrentSlot();
        rebuildDetector();
    }

    if (moved)
    {
        // A silent band just jumps to its new values; an audible one glides.
        if (slots[cur].mode == BandResponse::Mode::Identity && fadeRemaining == 0)
        {
            curLogF = tgtLogF; curGain = tgtGain; curLogQ = tgtLogQ;
            smoothing = false;
            rebuildCurrentSlot();
            rebuildDetector();
        }
        else
        {
            smoothing = true;
        }
    }

    if (! target.isDynamic())
    {
        env = 0.0;
        dynOffsetDb = 0.0;
    }
    else if (! wasDynamic)
    {
        env = 0.0;
        for (auto& d : detSt) d.reset();
    }

    if (s.useSidechain != lastUsedSidechain)
    {
        lastUsedSidechain = s.useSidechain;
        for (auto& d : detSt) d.reset();
    }
}

void BandProcessor::rebuildCurrentSlot() noexcept
{
    BandSettings s = target;
    s.p.freq   = std::exp (curLogF);
    s.p.gainDb = curGain;
    s.p.q      = std::exp (curLogQ);

    BandResponse r;
    r.build (s, fs, appliedOffsetDb);

    auto& slot = slots[cur];
    slot.cascade  = r.cascade;
    slot.audition = r.audition;
}

void BandProcessor::rebuildDetector() noexcept
{
    detCoeffs = FilterDesign::designAudition (currentParams(), fs);
}

bool BandProcessor::advanceSmoothing (int numSamples) noexcept
{
    if (! smoothing)
        return false;

    const double k = 1.0 - std::exp (-(double) numSamples / (kSmoothingMs * 0.001 * fs));
    curLogF += (tgtLogF - curLogF) * k;
    curGain += (tgtGain - curGain) * k;
    curLogQ += (tgtLogQ - curLogQ) * k;

    if (std::abs (tgtLogF - curLogF) < 2.0e-5
        && std::abs (tgtGain - curGain) < 2.0e-4
        && std::abs (tgtLogQ - curLogQ) < 2.0e-5)
    {
        curLogF = tgtLogF; curGain = tgtGain; curLogQ = tgtLogQ;
        smoothing = false;
    }
    return true;
}

void BandProcessor::updateDynamics (const float* const* src, int numSrc, int offset, int m) noexcept
{
    const int nc = std::min (numSrc, 2);

    for (int i = 0; i < m; ++i)
    {
        double level = 0.0;
        for (int c = 0; c < nc; ++c)
            level = std::max (level, std::abs (detSt[c].process ((double) src[c][offset + i], detCoeffs)));

        const double coef = level > env ? atkCoef : relCoef;
        env = level + coef * (env - level);
    }

    if (! std::isfinite (env))
    {
        env = 0.0;
        for (auto& d : detSt) d.reset();
    }

    const double over = gainToDb (env, -150.0) - target.thresholdDb;
    const double half = 0.5 * kKneeDb;
    double amount;
    if (over <= -half)     amount = 0.0;
    else if (over >= half) amount = over;
    else                   amount = (over + half) * (over + half) / (2.0 * kKneeDb);

    const double range = std::clamp (target.rangeDb, -30.0, 30.0);
    dynOffsetDb = (range >= 0.0 ? 1.0 : -1.0) * std::min (std::abs (range), amount);
}

void BandProcessor::process (float* const* ch, int numCh, const float* const* det, int numDet, int n) noexcept
{
    if (! needsProcessing() || numCh <= 0 || n <= 0)
        return;

    numCh = std::min (numCh, 2);
    const bool dyn    = target.isDynamic();
    const bool useExt = dyn && target.useSidechain && det != nullptr && numDet > 0;

    for (int start = 0; start < n; start += kSubBlock)
    {
        const int m = std::min (kSubBlock, n - start);

        bool changed = advanceSmoothing (m);
        if (changed)
            rebuildDetector();

        if (dyn)
        {
            if (useExt) updateDynamics (det, numDet, start, m);
            else        updateDynamics (ch,  numCh,  start, m);

            if (std::abs (dynOffsetDb - appliedOffsetDb) > 0.01)
                changed = true;
        }
        else if (appliedOffsetDb != 0.0)
        {
            dynOffsetDb = 0.0;
            changed = true;
        }

        if (changed)
        {
            appliedOffsetDb = dynOffsetDb;
            rebuildCurrentSlot();
        }

        auto& a = slots[cur];

        if (fadeRemaining > 0)
        {
            auto& b = slots[1 - cur];
            const double inv = 1.0 / (double) fadeLength;

            for (int c = 0; c < numCh; ++c)
            {
                float* d = ch[c] + start;
                for (int i = 0; i < m; ++i)
                {
                    const double x  = d[i];
                    const double gOld = std::max (0, fadeRemaining - i) * inv;
                    const double ya = a.run (c, x);
                    const double yb = b.run (c, x);
                    d[i] = (float) (ya + (yb - ya) * gOld);
                }
            }

            fadeRemaining = std::max (0, fadeRemaining - m);
            if (fadeRemaining == 0)
                b.resetStates();
        }
        else if (a.mode != BandResponse::Mode::Identity)
        {
            for (int c = 0; c < numCh; ++c)
            {
                float* d = ch[c] + start;
                for (int i = 0; i < m; ++i)
                    d[i] = (float) a.run (c, (double) d[i]);
            }
        }
    }

    // Numerical safety net: a corrupted state is reset instead of exploding.
    for (auto& s : slots)
        for (int c = 0; c < 2; ++c)
            if (! s.st[c].isSane() || ! s.aud[c].isSane())
                s.resetStates();
}

} // namespace sev
