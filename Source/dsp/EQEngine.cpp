/*
  ==============================================================================
    SEVIATANO EQ - EQEngine.cpp
  ==============================================================================
*/
#include "EQEngine.h"

namespace sev
{
EQEngine::EQEngine()
{
    for (auto& b : bands)
        b.prepare (fs);
}

void EQEngine::prepare (double sampleRate, int maxBlockSize)
{
    maxBlock = std::max (1, maxBlockSize);
    scMid.assign ((size_t) maxBlock, 0.0f);
    scSide.assign ((size_t) maxBlock, 0.0f);
    setSampleRate (sampleRate);
}

void EQEngine::setSampleRate (double sampleRate) noexcept
{
    fs = sampleRate > 0.0 ? sampleRate : 48000.0;
    for (auto& b : bands)
        b.prepare (fs);
    reset();
}

void EQEngine::reset() noexcept
{
    for (auto& b : bands)
        b.reset();
    for (auto& s : soloSt)
        s.reset();
    soloMix = 0.0;
    safetyTripped = false;
}

void EQEngine::setBandSettings (int index, const BandSettings& s) noexcept
{
    if (index < 0 || index >= kMaxBands)
        return;
    settings[(size_t) index] = s;
    bands[(size_t) index].setTarget (s);
}

bool EQEngine::placementAffects (Placement p, Placement view) noexcept
{
    if (p == Placement::Stereo)
        return true;
    return p == view;
}

void EQEngine::toMS (float* l, float* r, int n) noexcept
{
    for (int i = 0; i < n; ++i)
    {
        const float a = l[i], b = r[i];
        l[i] = 0.5f * (a + b);
        r[i] = 0.5f * (a - b);
    }
}

void EQEngine::toLR (float* m, float* s, int n) noexcept
{
    for (int i = 0; i < n; ++i)
    {
        const float a = m[i], b = s[i];
        m[i] = a + b;
        s[i] = a - b;
    }
}

void EQEngine::process (float* const* ch, int numCh, int n, const float* const* sc, int numSc) noexcept
{
    if (numCh <= 0 || n <= 0)
        return;

    numCh = std::min (numCh, 2);
    const bool stereo = numCh == 2;
    const bool haveSc = sc != nullptr && numSc > 0 && n <= maxBlock;
    Domain dom = Domain::LR;

    // Sidechain in the M/S domain, only if some band needs it.
    bool scMsReady = false;

    for (int i = 0; i < kMaxBands; ++i)
    {
        auto& band = bands[(size_t) i];
        if (! band.needsProcessing())
            continue;

        const auto& s = settings[(size_t) i];
        const Placement pl = s.placement;

        float* chans[2] = { nullptr, nullptr };
        int nc = 0;

        if (! stereo)
        {
            // Mono bus: Stereo/Left/Mid act on the single channel, Right/Side have nothing to act on.
            if (pl == Placement::Right || pl == Placement::Side)
                continue;
            chans[nc++] = ch[0];
        }
        else
        {
            const Domain need = (pl == Placement::Mid || pl == Placement::Side) ? Domain::MS : Domain::LR;
            if (need != dom)
            {
                if (need == Domain::MS) toMS (ch[0], ch[1], n);
                else                    toLR (ch[0], ch[1], n);
                dom = need;
            }

            switch (pl)
            {
                case Placement::Stereo: chans[nc++] = ch[0]; chans[nc++] = ch[1]; break;
                case Placement::Left:
                case Placement::Mid:    chans[nc++] = ch[0]; break;
                case Placement::Right:
                case Placement::Side:   chans[nc++] = ch[1]; break;
            }
        }

        // Detector source for external sidechain, mapped to the band's channel(s).
        const float* det[2] = { nullptr, nullptr };
        int nd = 0;
        if (haveSc && s.useSidechain)
        {
            const float* scL = sc[0];
            const float* scR = numSc > 1 ? sc[1] : sc[0];

            if (pl == Placement::Mid || pl == Placement::Side)
            {
                if (! scMsReady)
                {
                    for (int k = 0; k < n; ++k)
                    {
                        scMid[(size_t) k]  = 0.5f * (scL[k] + scR[k]);
                        scSide[(size_t) k] = 0.5f * (scL[k] - scR[k]);
                    }
                    scMsReady = true;
                }
                det[nd++] = (pl == Placement::Mid) ? scMid.data() : scSide.data();
            }
            else if (pl == Placement::Left)  det[nd++] = scL;
            else if (pl == Placement::Right) det[nd++] = scR;
            else                             { det[nd++] = scL; det[nd++] = scR; }
        }

        band.process (chans, nc, nd > 0 ? det : nullptr, nd, n);
    }

    processSolo (ch, numCh, n, dom);

    if (stereo && dom == Domain::MS)
        toLR (ch[0], ch[1], n);

    // Final safety: never output NaN/Inf (protects ears and speakers).
    safetyTripped = false;
    for (int c = 0; c < numCh && ! safetyTripped; ++c)
        for (int k = 0; k < n; ++k)
            if (! std::isfinite (ch[c][k]) || std::abs (ch[c][k]) > 1000.0f)
            {
                safetyTripped = true;
                break;
            }

    if (safetyTripped)
    {
        for (int c = 0; c < numCh; ++c)
            std::fill (ch[c], ch[c] + n, 0.0f);
        reset();
    }
}

void EQEngine::processSolo (float* const* ch, int numCh, int n, Domain& dom) noexcept
{
    int wanted = -1;
    for (int i = 0; i < kMaxBands; ++i)
    {
        const auto& s = settings[(size_t) i];
        if (s.enabled && s.solo)
        {
            if (numCh < 2 && (s.placement == Placement::Right || s.placement == Placement::Side))
                continue;
            wanted = i;
            break;
        }
    }

    if (wanted >= 0)
        soloBand = wanted;

    const double target = wanted >= 0 ? 1.0 : 0.0;
    if (soloMix <= 0.0 && target <= 0.0)
    {
        soloBand = -1;
        return;
    }

    if (soloBand < 0)
        return;

    if (soloBand != lastSoloBand)
    {
        for (auto& s : soloSt) s.reset();
        lastSoloBand = soloBand;
    }

    const auto& s = settings[(size_t) soloBand];
    soloCoeffs = FilterDesign::designAudition (bands[(size_t) soloBand].currentParams(), fs);

    const bool stereo = numCh == 2;
    int active[2] = { -1, -1 };   // channels that carry the auditioned region
    int silent = -1;              // channel muted while soloing (e.g. Side when soloing a Mid band)

    if (! stereo)
    {
        active[0] = 0;
    }
    else
    {
        const Domain need = (s.placement == Placement::Mid || s.placement == Placement::Side) ? Domain::MS : Domain::LR;
        if (need != dom)
        {
            if (need == Domain::MS) toMS (ch[0], ch[1], n);
            else                    toLR (ch[0], ch[1], n);
            dom = need;
        }

        switch (s.placement)
        {
            case Placement::Stereo: active[0] = 0; active[1] = 1; break;
            case Placement::Left:
            case Placement::Mid:    active[0] = 0; silent = 1; break;
            case Placement::Right:
            case Placement::Side:   active[0] = 1; silent = 0; break;
        }
    }

    const double step = 1.0 / std::max (1.0, 0.010 * fs);   // 10 ms fade in/out
    const double mixStart = soloMix;

    for (int a = 0; a < 2; ++a)
    {
        const int c = active[a];
        if (c < 0) continue;
        double mix = mixStart;
        for (int k = 0; k < n; ++k)
        {
            mix = target > mix ? std::min (target, mix + step) : std::max (target, mix - step);
            const double x = ch[c][k];
            const double y = soloSt[a].process (x, soloCoeffs);
            ch[c][k] = (float) (x + (y - x) * mix);
        }
    }

    if (silent >= 0)
    {
        double mix = mixStart;
        for (int k = 0; k < n; ++k)
        {
            mix = target > mix ? std::min (target, mix + step) : std::max (target, mix - step);
            ch[silent][k] = (float) (ch[silent][k] * (1.0 - mix));
        }
    }

    // advance the shared mix value once for the whole block
    double mix = mixStart;
    for (int k = 0; k < n; ++k)
        mix = target > mix ? std::min (target, mix + step) : std::max (target, mix - step);
    soloMix = mix;

    if (soloMix <= 0.0)
    {
        for (auto& st : soloSt) st.reset();
        soloBand = -1;
        lastSoloBand = -1;
    }
}

} // namespace sev
