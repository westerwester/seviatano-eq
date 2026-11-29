/*
  ==============================================================================
    SEVIATANO EQ - EQGraph.cpp
  ==============================================================================
*/
#include "EQGraph.h"

namespace sevgui
{
using sevp::BP;
using sev::FilterType;

static const double kLogMin = std::log (sev::kMinFreq);
static const double kLogMax = std::log (sev::kMaxFreq);
static constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();

static bool sameCurve (const sev::BandSettings& a, const sev::BandSettings& b)
{
    return a.enabled == b.enabled && a.bypass == b.bypass && a.mute == b.mute && a.solo == b.solo
        && a.placement == b.placement && a.p.type == b.p.type && a.p.freq == b.p.freq
        && a.p.gainDb == b.p.gainDb && a.p.q == b.p.q && a.p.slope == b.p.slope && a.p.shape == b.p.shape
        && a.dynOn == b.dynOn && a.rangeDb == b.rangeDb;
}

EQGraph::EQGraph (EditorContext& c) : ctx (c)
{
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (true);
}

//==============================================================================
float EQGraph::freqToX (double f) const noexcept
{
    f = juce::jlimit (sev::kMinFreq, sev::kMaxFreq, f);
    const double t = ctx.linearFrequency ? (f - sev::kMinFreq) / (sev::kMaxFreq - sev::kMinFreq)
                                         : (std::log (f) - kLogMin) / (kLogMax - kLogMin);
    return plot.getX() + (float) t * plot.getWidth();
}

double EQGraph::xToFreq (float x) const noexcept
{
    const double t = juce::jlimit (0.0, 1.0, (double) ((x - plot.getX()) / juce::jmax (1.0f, plot.getWidth())));
    return ctx.linearFrequency ? sev::kMinFreq + t * (sev::kMaxFreq - sev::kMinFreq)
                               : std::exp (kLogMin + t * (kLogMax - kLogMin));
}

float EQGraph::dbToY (double db) const noexcept
{
    const auto r = plot.reduced (0.0f, 10.0f);
    const double R = (double) ctx.eqRangeDb;
    return r.getY() + (float) ((R - db) / (2.0 * R)) * r.getHeight();
}

double EQGraph::yToDb (float y) const noexcept
{
    const auto r = plot.reduced (0.0f, 10.0f);
    const double R = (double) ctx.eqRangeDb;
    return R - 2.0 * R * (double) ((y - r.getY()) / juce::jmax (1.0f, r.getHeight()));
}

float EQGraph::specToY (float db) const noexcept
{
    const float top = 6.0f, floor = ctx.analyzer.settings.floorDb;
    return plot.getY() + (top - juce::jlimit (floor, top + 6.0f, db)) / (top - floor) * plot.getHeight();
}

//==============================================================================
void EQGraph::resized()
{
    plot = getLocalBounds().toFloat().reduced (2.0f);
    plot.removeFromLeft (30.0f);
    plot.removeFromRight (34.0f);
    plot.removeFromTop (8.0f);
    plot.removeFromBottom (24.0f);
    rangeLabelArea = juce::Rectangle<float> (plot.getRight() - 70.0f, plot.getY() + 6.0f, 64.0f, 20.0f);
    rebuildPoints();
}

void EQGraph::rebuildPoints()
{
    const int np = juce::jmax (64, (int) (plot.getWidth() / 2.0f));
    freqs.resize ((size_t) np);
    for (int i = 0; i < np; ++i)
        freqs[(size_t) i] = (float) xToFreq (plot.getX() + plot.getWidth() * (float) i / (float) (np - 1));
    ctx.analyzer.setPointFrequencies (freqs);
    staticDirty = true;
}

bool EQGraph::readBands()
{
    bool changed = false;
    for (int b = 0; b < sev::kMaxBands; ++b)
    {
        const auto s = ctx.params.readBand (b);
        if (! sameCurve (s, bands[(size_t) b]))
            changed = true;
        bands[(size_t) b] = s;
        dynOffsets[(size_t) b] = ctx.proc.dynOffsetDb[(size_t) b].load();
    }
    const double fs = ctx.proc.internalRate.load();
    if (fs != curveFs) { curveFs = fs; changed = true; }
    return changed;
}

void EQGraph::recomputeStatic()
{
    const size_t np = freqs.size();
    usesLR = usesMS = false;

    for (int b = 0; b < sev::kMaxBands; ++b)
    {
        auto& out = bandDb[(size_t) b];
        const auto& s = bands[(size_t) b];
        if (! s.enabled) { out.clear(); continue; }

        if (s.placement == sev::Placement::Left || s.placement == sev::Placement::Right) usesLR = true;
        if (s.placement == sev::Placement::Mid  || s.placement == sev::Placement::Side)  usesMS = true;

        sev::BandResponse r;
        r.build (s, curveFs);
        out.resize (np);
        for (size_t i = 0; i < np; ++i)
        {
            const double f = freqs[i];
            if (f >= 0.5 * curveFs) { out[i] = kNaN; continue; }
            out[i] = (float) sev::gainToDb (std::abs (r.at (sev::kTwoPi * f / curveFs)), -200.0);
        }
    }

    std::array<const std::vector<float>*, sev::kMaxBands> src {};
    for (int b = 0; b < sev::kMaxBands; ++b) src[(size_t) b] = &bandDb[(size_t) b];
    sumViews (src);
    viewDb = viewDynDb;           // sumViews writes into viewDynDb; keep the static copy
}

void EQGraph::sumViews (const std::array<const std::vector<float>*, sev::kMaxBands>& src)
{
    const size_t np = freqs.size();
    for (auto& v : viewDynDb)
        v.assign (np, 0.0f);

    for (int b = 0; b < sev::kMaxBands; ++b)
    {
        const auto& s = bands[(size_t) b];
        const auto* d = src[(size_t) b];
        if (! s.enabled || d == nullptr || d->size() != np)
            continue;

        for (size_t i = 0; i < np; ++i)
        {
            const float v = (*d)[i];
            switch (s.placement)
            {
                case sev::Placement::Stereo: for (auto& view : viewDynDb) view[i] += v; break;
                case sev::Placement::Left:   viewDynDb[1][i] += v; break;
                case sev::Placement::Right:  viewDynDb[2][i] += v; break;
                case sev::Placement::Mid:    viewDynDb[3][i] += v; break;
                case sev::Placement::Side:   viewDynDb[4][i] += v; break;
            }
        }
    }
}

void EQGraph::recomputeDynamic()
{
    anyDynamic = false;
    std::array<const std::vector<float>*, sev::kMaxBands> src {};
    const size_t np = freqs.size();

    for (int b = 0; b < sev::kMaxBands; ++b)
    {
        const auto& s = bands[(size_t) b];
        src[(size_t) b] = &bandDb[(size_t) b];
        if (! s.isDynamic())
            continue;
        anyDynamic = true;

        const double off = dynOffsets[(size_t) b];
        if (std::abs (off) < 0.02)
            continue;

        sev::BandResponse r;
        r.build (s, curveFs, off);
        auto& out = bandDynDb[(size_t) b];
        out.resize (np);
        for (size_t i = 0; i < np; ++i)
        {
            const double f = freqs[i];
            out[i] = f >= 0.5 * curveFs ? kNaN
                                        : (float) sev::gainToDb (std::abs (r.at (sev::kTwoPi * f / curveFs)), -200.0);
        }
        src[(size_t) b] = &out;
    }

    if (anyDynamic)
        sumViews (src);
}

void EQGraph::refresh()
{
    if (readBands())
        staticDirty = true;
    if (staticDirty)
    {
        recomputeStatic();
        staticDirty = false;
    }
    recomputeDynamic();

    grabPeaks.clear();
    if (ctx.analyzer.settings.grab)
        grabPeaks = ctx.analyzer.findPeaks (14);

    ctx.selection.removeInvalid ([this] (int b) { return b >= 0 && b < sev::kMaxBands && bands[(size_t) b].enabled; });
    repaint();
}

//==============================================================================
juce::Point<float> EQGraph::requestedPos (int b) const
{
    const auto& s = bands[(size_t) b];
    const float x = freqToX (s.p.freq);
    const float y = sev::typeUsesGain (s.p.type) ? dbToY (s.p.gainDb) : dbToY (0.0);
    return { x, juce::jlimit (plot.getY() + 4.0f, plot.getBottom() - 4.0f, y) };
}

juce::Point<float> EQGraph::nodePos (int b) const
{
    const auto& s = bands[(size_t) b];
    auto p = requestedPos (b);
    if (curveFs > 0.0)
        p.x = freqToX (sev::clampDesignFrequency (s.p.freq, curveFs));
    return p;
}

int EQGraph::hitTestNode (juce::Point<float> p) const
{
    int best = -1;
    float bestD = 14.0f;
    for (int b = 0; b < sev::kMaxBands; ++b)
    {
        if (! bands[(size_t) b].enabled) continue;
        float d = nodePos (b).getDistanceFrom (p);
        if (ctx.selection.primary() == b) d -= 1.5f;   // prefer the selected band on overlaps
        if (d < bestD) { bestD = d; best = b; }
    }
    return best;
}

//==============================================================================
juce::Path EQGraph::curvePath (const std::vector<float>& db, bool isSpectrum, float) const
{
    juce::Path p;
    bool started = false;
    const size_t n = juce::jmin (db.size(), freqs.size());
    for (size_t i = 0; i < n; ++i)
    {
        const float v = db[i];
        if (std::isnan (v)) { if (started) break; continue; }
        const float x = plot.getX() + plot.getWidth() * (float) i / (float) (n - 1);
        const float y = isSpectrum ? specToY (v) : juce::jlimit (plot.getY() - 40.0f, plot.getBottom() + 40.0f, dbToY (v));
        if (! started) { p.startNewSubPath (x, y); started = true; }
        else p.lineTo (x, y);
    }
    return p;
}

void EQGraph::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat().reduced (2.0f), 14.0f);

    {
        juce::Graphics::ScopedSaveState save (g);
        juce::Path clip;
        clip.addRoundedRectangle (plot, 8.0f);
        g.reduceClipRegion (clip);

        g.setGradientFill (juce::ColourGradient (juce::Colours::white, plot.getX(), plot.getY(),
                                                 Pal::bg1.withAlpha (0.55f), plot.getX(), plot.getBottom(), false));
        g.fillRect (plot);

        drawGrid (g);
        drawLimits (g);
        drawSpectrum (g);
        drawCurves (g);
    }

    drawLabels (g);
    drawNodes (g);
    drawOverlay (g);
}

void EQGraph::drawGrid (juce::Graphics& g)
{
    for (double decade : { 10.0, 100.0, 1000.0, 10000.0 })
        for (int m = 1; m <= 9; ++m)
        {
            const double f = decade * m;
            if (f > sev::kMaxFreq) break;
            const bool major = (m == 1 || m == 2 || m == 5);
            g.setColour (major ? Pal::gridStrong.withAlpha (0.55f) : Pal::grid.withAlpha (0.55f));
            g.drawVerticalLine (juce::roundToInt (freqToX (f)), plot.getY(), plot.getBottom());
        }
    g.setColour (Pal::gridStrong.withAlpha (0.55f));
    g.drawVerticalLine (juce::roundToInt (freqToX (30000.0)) - 1, plot.getY(), plot.getBottom());

    const int R = ctx.eqRangeDb;
    const int step = R <= 3 ? 1 : R <= 6 ? 2 : R <= 12 ? 3 : R <= 18 ? 6 : 10;
    for (int db = -R; db <= R; db += step)
    {
        g.setColour (db == 0 ? Pal::gridStrong : Pal::grid.withAlpha (0.7f));
        const float y = dbToY (db);
        if (db == 0) g.fillRect (plot.getX(), y - 0.5f, plot.getWidth(), 1.3f);
        else         g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
    }
}

void EQGraph::drawLimits (juce::Graphics& g)
{
    const double hostNyq = 0.5 * ctx.proc.hostRate.load();
    if (hostNyq < sev::kMaxFreq)
    {
        const float x = freqToX (hostNyq);
        auto region = plot.withLeft (x);
        g.setColour (Pal::greyLight.withAlpha (0.85f));
        g.fillRect (region);
        g.setColour (Pal::pastel.withAlpha (0.45f));
        for (float k = region.getX() - region.getHeight(); k < region.getRight(); k += 9.0f)
            g.drawLine (k, region.getBottom(), k + region.getHeight(), region.getY(), 1.0f);
        g.setColour (Pal::textDim.withAlpha (0.7f));
        g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
    }

    if (curveFs > 0.0)
    {
        const double limit = sev::maxDesignFrequency (curveFs);
        if (limit < sev::kMaxFreq - 1.0)
        {
            const float x = freqToX (limit);
            juce::Path line;
            line.startNewSubPath (x, plot.getY());
            line.lineTo (x, plot.getBottom());
            juce::Path dashed;
            const float dashes[] = { 4.0f, 4.0f };
            juce::PathStrokeType (1.2f).createDashedStroke (dashed, line, dashes, 2);
            g.setColour (Pal::violet.withAlpha (0.75f));
            g.fillPath (dashed);
        }
    }
}

void EQGraph::drawSpectrum (juce::Graphics& g)
{
    const auto& an = ctx.analyzer;
    const auto& s = an.settings;

    auto fillUnder = [this] (const juce::Path& p)
    {
        juce::Path f (p);
        if (! f.isEmpty())
        {
            const auto b = f.getBounds();
            f.lineTo (b.getRight(), plot.getBottom() + 2.0f);
            f.lineTo (b.getX(), plot.getBottom() + 2.0f);
            f.closeSubPath();
        }
        return f;
    };

    if (s.showPre)
    {
        const auto p = curvePath (an.pre(), true);
        g.setColour (Pal::lilac.withAlpha (0.16f));
        g.fillPath (fillUnder (p));
        g.setColour (Pal::violet.withAlpha (0.45f));
        g.strokePath (p, juce::PathStrokeType (1.0f));
    }

    if (ctx.mode == ViewMode::MidSide)
    {
        const auto pm = curvePath (an.mid(), true);
        const auto ps = curvePath (an.side(), true);
        g.setColour (Pal::pastel.withAlpha (0.30f));
        g.fillPath (fillUnder (pm));
        g.setColour (Pal::shocking.withAlpha (0.65f));
        g.strokePath (pm, juce::PathStrokeType (1.2f));
        g.setColour (Pal::lilac.withAlpha (0.25f));
        g.fillPath (fillUnder (ps));
        g.setColour (Pal::violet.withAlpha (0.8f));
        g.strokePath (ps, juce::PathStrokeType (1.2f));
    }
    else if (s.showPost)
    {
        const auto p = curvePath (an.post(), true);
        g.setGradientFill (juce::ColourGradient (Pal::pastel.withAlpha (0.55f), 0.0f, plot.getY(),
                                                 Pal::confetto.withAlpha (0.12f), 0.0f, plot.getBottom(), false));
        g.fillPath (fillUnder (p));
        g.setColour (Pal::neon.withAlpha (0.55f));
        g.strokePath (p, juce::PathStrokeType (1.2f));
    }

    if (s.showSc && ctx.proc.sidechainActive.load())
    {
        const auto p = curvePath (an.sc(), true);
        juce::Path dashed;
        const float dashes[] = { 3.0f, 3.0f };
        juce::PathStrokeType (1.2f).createDashedStroke (dashed, p, dashes, 2);
        g.setColour (Pal::violet.withAlpha (0.8f));
        g.fillPath (dashed);
    }

    if (s.peakHold)
    {
        g.setColour (Pal::shocking.withAlpha (0.55f));
        g.strokePath (curvePath (an.peak(), true), juce::PathStrokeType (0.9f));
    }
}

void EQGraph::drawCurves (juce::Graphics& g)
{
    const float y0 = dbToY (0.0);

    // per-band fills
    for (int b = 0; b < sev::kMaxBands; ++b)
    {
        const auto& s = bands[(size_t) b];
        if (! s.enabled || bandDb[(size_t) b].empty() || s.bypass)
            continue;
        const bool hi = ctx.selection.contains (b) || hoverBand == b;
        auto p = curvePath (bandDb[(size_t) b], false);
        if (p.isEmpty()) continue;
        juce::Path f (p);
        const auto bb = p.getBounds();
        f.lineTo (bb.getRight(), y0);
        f.lineTo (bb.getX(), y0);
        f.closeSubPath();
        g.setColour (Pal::band (b).withAlpha (hi ? 0.20f : 0.07f));
        g.fillPath (f);
        if (hi)
        {
            g.setColour (Pal::band (b).withAlpha (0.75f));
            g.strokePath (p, juce::PathStrokeType (1.1f));
        }
    }

    struct ViewDraw { int idx; juce::Colour col; const char* label; };
    std::vector<ViewDraw> views;
    if (ctx.mode == ViewMode::MidSide)
    {
        views.push_back ({ 3, Pal::shocking, "MID" });
        views.push_back ({ 4, Pal::violet, "SIDE" });
        if (usesLR) { views.push_back ({ 1, Pal::neon, "L" }); views.push_back ({ 2, Pal::lilac.darker (0.3f), "R" }); }
    }
    else if (! usesLR && ! usesMS)
    {
        views.push_back ({ 0, Pal::shocking, "" });
    }
    else
    {
        if (usesLR) { views.push_back ({ 1, Pal::shocking, "L" }); views.push_back ({ 2, Pal::violet, "R" }); }
        if (usesMS) { views.push_back ({ 3, Pal::neon, "MID" }); views.push_back ({ 4, Pal::lilac.darker (0.35f), "SIDE" }); }
    }

    for (auto& v : views)
    {
        const auto p = curvePath (viewDb[(size_t) v.idx], false);
        drawGlowPath (g, p, v.col, v.idx == 0 ? 2.6f : 2.1f, 4);

        if (anyDynamic)
        {
            const auto pd = curvePath (viewDynDb[(size_t) v.idx], false);
            if (ctx.mode == ViewMode::Dynamic && ! pd.isEmpty())
            {
                // area between static and dynamic curve
                juce::Path area (pd);
                const auto& st = viewDb[(size_t) v.idx];
                const size_t n = juce::jmin (st.size(), freqs.size());
                for (size_t k = n; k-- > 0;)
                {
                    if (std::isnan (st[k])) continue;
                    area.lineTo (plot.getX() + plot.getWidth() * (float) k / (float) (n - 1), dbToY (st[k]));
                }
                area.closeSubPath();
                g.setColour (Pal::neon.withAlpha (0.16f));
                g.fillPath (area);
            }
            juce::Path dashed;
            const float dashes[] = { 5.0f, 3.0f };
            juce::PathStrokeType (1.7f).createDashedStroke (dashed, pd, dashes, 2);
            g.setColour (Pal::neon.withAlpha (0.95f));
            g.fillPath (dashed);
        }
    }

    // legend
    if (views.size() > 1)
    {
        float x = plot.getX() + 10.0f;
        const float y = plot.getY() + 8.0f;
        g.setFont (Fonts::bold (11.0f));
        for (auto& v : views)
        {
            g.setColour (v.col);
            g.fillEllipse (x, y + 3.0f, 9.0f, 9.0f);
            g.setColour (Pal::text);
            g.drawText (v.label, juce::Rectangle<float> (x + 12.0f, y, 40.0f, 15.0f), juce::Justification::centredLeft);
            x += 22.0f + (float) juce::String (v.label).length() * 8.0f;
        }
    }
}

void EQGraph::drawNodes (juce::Graphics& g)
{
    for (int b = 0; b < sev::kMaxBands; ++b)
    {
        const auto& s = bands[(size_t) b];
        if (! s.enabled) continue;

        const auto pos = nodePos (b);
        const auto req = requestedPos (b);
        const auto col = Pal::band (b);
        const bool sel = ctx.selection.contains (b);
        const bool hov = hoverBand == b;
        const float r = (sel ? 10.5f : 9.0f) + (hov ? 1.5f : 0.0f);

        if (std::abs (req.x - pos.x) > 1.0f)
        {
            // requested frequency is above what this sample rate can realise
            juce::Path line;
            line.startNewSubPath (pos);
            line.lineTo (req);
            juce::Path dashed;
            const float dashes[] = { 3.0f, 3.0f };
            juce::PathStrokeType (1.0f).createDashedStroke (dashed, line, dashes, 2);
            g.setColour (col.withAlpha (0.6f));
            g.fillPath (dashed);
            g.drawEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre (req), 1.2f);
        }

        auto circle = juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (pos);

        if (sel)
        {
            g.setColour (col.withAlpha (0.28f));
            g.drawEllipse (circle.expanded (4.0f), 2.0f);
        }

        if (s.bypass)
        {
            g.setColour (juce::Colours::white);
            g.fillEllipse (circle);
            g.setColour (col.withAlpha (0.55f));
            g.drawEllipse (circle, 1.8f);
        }
        else
        {
            g.setColour (col.withAlpha (0.30f));
            g.fillEllipse (circle.expanded (3.0f));
            g.setGradientFill (juce::ColourGradient (col.brighter (0.25f), circle.getX(), circle.getY(),
                                                     col, circle.getRight(), circle.getBottom(), false));
            g.fillEllipse (circle);
            g.setColour (juce::Colours::white);
            g.drawEllipse (circle, 2.0f);
        }

        g.setColour (s.bypass ? col : juce::Colours::white);
        g.setFont (Fonts::bold (b >= 9 ? 10.0f : 11.0f));
        g.drawText (juce::String (b + 1), circle.translated (0.0f, 0.5f), juce::Justification::centred);

        // dynamic EQ activity ring
        if (s.isDynamic())
        {
            const double off = dynOffsets[(size_t) b];
            const double frac = juce::jlimit (0.0, 1.0, std::abs (off) / juce::jmax (0.5, std::abs (s.rangeDb)));
            juce::Path arc;
            arc.addCentredArc (pos.x, pos.y, r + 6.0f, r + 6.0f, 0.0f, 0.0f,
                               (float) (frac * juce::MathConstants<double>::twoPi) * (off < 0 ? -1.0f : 1.0f), true);
            g.setColour (Pal::lilac.withAlpha (0.6f));
            g.drawEllipse (circle.expanded (6.0f), 1.0f);
            g.setColour (Pal::neon);
            g.strokePath (arc, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        auto badge = [&] (const char* t, juce::Colour c, float dx)
        {
            auto br = juce::Rectangle<float> (13.0f, 13.0f).withCentre (pos.translated (dx, -r - 4.0f));
            g.setColour (c);
            g.fillEllipse (br);
            g.setColour (juce::Colours::white);
            g.setFont (Fonts::bold (9.0f));
            g.drawText (t, br, juce::Justification::centred);
        };
        if (s.solo) badge ("S", Pal::neon, r * 0.7f);
        if (s.mute) badge ("M", Pal::textDim, -r * 0.7f);
    }
}

void EQGraph::drawLabels (juce::Graphics& g)
{
    // frequency labels
    struct Tick { double f; const char* t; };
    static const Tick ticks[] = { { 10, "10" }, { 20, "20" }, { 50, "50" }, { 100, "100" }, { 200, "200" }, { 500, "500" },
                                  { 1000, "1k" }, { 2000, "2k" }, { 5000, "5k" }, { 10000, "10k" }, { 20000, "20k" }, { 30000, "30k" } };
    g.setFont (Fonts::medium (11.0f));
    float lastX = -100.0f;
    for (auto& t : ticks)
    {
        const float x = freqToX (t.f);
        if (x - lastX < 26.0f) continue;
        lastX = x;
        g.setColour (t.f >= 30000.0 ? Pal::shocking : Pal::textDim);
        g.drawText (t.t, juce::Rectangle<float> (x - 20.0f, plot.getBottom() + 4.0f, 40.0f, 16.0f), juce::Justification::centred);
    }

    // EQ gain labels (right)
    const int R = ctx.eqRangeDb;
    const int step = R <= 3 ? 1 : R <= 6 ? 2 : R <= 12 ? 3 : R <= 18 ? 6 : 10;
    g.setFont (Fonts::medium (10.5f));
    for (int db = -R; db <= R; db += step)
    {
        g.setColour (db == 0 ? Pal::text : Pal::textDim);
        g.drawText ((db > 0 ? "+" : "") + juce::String (db), juce::Rectangle<float> (plot.getRight() + 3.0f, dbToY (db) - 7.0f, 30.0f, 14.0f),
                    juce::Justification::centredLeft);
    }

    // analyser level labels (left)
    g.setFont (Fonts::regular (9.5f));
    g.setColour (Pal::violet.withAlpha (0.75f));
    for (int db = 0; db >= (int) ctx.analyzer.settings.floorDb; db -= 20)
        g.drawText (juce::String (db), juce::Rectangle<float> (2.0f, specToY ((float) db) - 6.0f, 26.0f, 12.0f), juce::Justification::centredRight);

    // EQ range pill
    g.setColour (juce::Colours::white.withAlpha (0.9f));
    g.fillRoundedRectangle (rangeLabelArea, 9.0f);
    g.setColour (Pal::pastel);
    g.drawRoundedRectangle (rangeLabelArea, 9.0f, 1.0f);
    g.setColour (Pal::text);
    g.setFont (Fonts::medium (11.0f));
    g.drawText (juce::String::fromUTF8 ("\xc2\xb1") + juce::String (R) + " dB", rangeLabelArea, juce::Justification::centred);

    // Nyquist / filter-limit captions
    const double hostRate = ctx.proc.hostRate.load();
    const double hostNyq = 0.5 * hostRate;
    g.setFont (Fonts::medium (10.0f));
    if (hostNyq < sev::kMaxFreq)
    {
        const float x = freqToX (hostNyq);
        if (plot.getRight() - x > 26.0f)
        {
            juce::Graphics::ScopedSaveState s (g);
            g.addTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi, x + 11.0f, plot.getBottom() - 8.0f));
            g.setColour (Pal::textDim);
            g.drawText ("oltre Nyquist (fs/2 = " + sevp::formatFrequency (hostNyq) + ")",
                        juce::Rectangle<float> (x + 11.0f, plot.getBottom() - 8.0f - 7.0f, 220.0f, 14.0f), juce::Justification::centredLeft);
        }
    }
    if (curveFs > 0.0)
    {
        const double limit = sev::maxDesignFrequency (curveFs);
        if (limit < sev::kMaxFreq - 1.0)
        {
            const float x = freqToX (limit);
            g.setColour (Pal::violet);
            const juce::String txt = "limite filtri " + sevp::formatFrequency (limit, false)
                                   + (ctx.proc.osFactor.load() == 1 ? juce::String ("  |  OS 2x = 30k") : juce::String());
            g.drawText (txt, juce::Rectangle<float> (x - 230.0f, plot.getBottom() - 18.0f, 226.0f, 14.0f), juce::Justification::centredRight);
        }
    }
}

void EQGraph::drawOverlay (juce::Graphics& g)
{
    // spectrum grab peak markers
    for (size_t i = 0; i < grabPeaks.size(); ++i)
    {
        const auto& pk = grabPeaks[i];
        const juce::Point<float> c (freqToX (pk.x), specToY (pk.y));
        const bool hot = (int) i == hoverPeak;
        g.setColour (hot ? Pal::shocking : Pal::violet.withAlpha (0.8f));
        g.drawEllipse (juce::Rectangle<float> (hot ? 16.0f : 11.0f, hot ? 16.0f : 11.0f).withCentre (c), hot ? 2.0f : 1.4f);
        if (hot)
        {
            g.setFont (Fonts::medium (11.0f));
            g.drawText ("grab " + sevp::formatFrequency (pk.x), juce::Rectangle<float> (c.x - 50.0f, c.y - 26.0f, 100.0f, 14.0f), juce::Justification::centred);
        }
    }

    if (lassoActive && ! lassoRect.isEmpty())
    {
        g.setColour (Pal::confetto.withAlpha (0.35f));
        g.fillRect (lassoRect);
        g.setColour (Pal::shocking.withAlpha (0.7f));
        g.drawRect (lassoRect, 1.0f);
    }

    // empty-state hint
    bool any = false;
    for (auto& s : bands) any = any || s.enabled;
    if (! any)
    {
        g.setColour (Pal::textDim.withAlpha (0.8f));
        g.setFont (Fonts::medium (15.0f));
        g.drawText ("Doppio clic sul grafico per creare una banda", plot.withTrimmedBottom (plot.getHeight() * 0.25f), juce::Justification::centred);
    }

    // solo badge
    const int solo = ctx.proc.soloBand.load();
    if (solo >= 0)
    {
        auto r = juce::Rectangle<float> (plot.getCentreX() - 70.0f, plot.getY() + 6.0f, 140.0f, 22.0f);
        g.setColour (Pal::neon);
        g.fillRoundedRectangle (r, 11.0f);
        g.setColour (juce::Colours::white);
        g.setFont (Fonts::bold (12.0f));
        g.drawText ("SOLO  banda " + juce::String (solo + 1), r, juce::Justification::centred);
    }

    // hover tooltip
    const int tipBand = dragging && ! dragInfos.empty() ? dragInfos.front().band : hoverBand;
    if (tipBand >= 0 && bands[(size_t) tipBand].enabled)
    {
        const auto& s = bands[(size_t) tipBand];
        const auto pos = nodePos (tipBand);
        juce::StringArray lines;
        lines.add (juce::String (tipBand + 1) + "  " + sevp::filterTypeNames()[(int) s.p.type]
                   + "  -  " + sevp::placementNames()[(int) s.placement]);
        juce::String l2 = sevp::formatFrequency (s.p.freq);
        if (sev::typeUsesGain (s.p.type)) l2 << "   " << sevp::formatGain (s.p.gainDb);
        if (sev::typeUsesQ (s.p.type, s.p.slope)) l2 << "   Q " << juce::String (s.p.q, 2);
        if (sev::typeUsesSlope (s.p.type)) l2 << "   " << sevp::slopeNames()[(int) s.p.slope];
        lines.add (l2);
        if (s.isDynamic())
            lines.add ("Dinamica: " + sevp::formatGain (dynOffsets[(size_t) tipBand]));
        if (curveFs > 0.0 && sev::isFrequencyClamped (s.p.freq, curveFs))
            lines.add ("Limitata a " + sevp::formatFrequency (sev::maxDesignFrequency (curveFs)) + " (Nyquist)");

        const float w = 210.0f, h = 10.0f + 16.0f * (float) lines.size();
        auto box = juce::Rectangle<float> (w, h).withPosition (pos.x + 16.0f, pos.y - h - 10.0f);
        if (box.getRight() > plot.getRight()) box.setX (pos.x - w - 16.0f);
        if (box.getY() < plot.getY()) box.setY (pos.y + 16.0f);

        juce::Path bp;
        bp.addRoundedRectangle (box, 8.0f);
        juce::DropShadow (juce::Colour (0x30C04080), 10, { 0, 2 }).drawForPath (g, bp);
        g.setColour (juce::Colours::white.withAlpha (0.97f));
        g.fillPath (bp);
        g.setColour (Pal::band (tipBand));
        g.strokePath (bp, juce::PathStrokeType (1.2f));

        auto lr = box.reduced (9.0f, 5.0f);
        for (int i = 0; i < lines.size(); ++i)
        {
            g.setFont (i == 0 ? Fonts::bold (12.0f) : Fonts::medium (11.5f));
            g.setColour (i == 0 ? Pal::band (tipBand) : Pal::text);
            g.drawText (lines[i], lr.removeFromTop (16.0f), juce::Justification::centredLeft);
        }
    }

    // transient message
    const auto msg = ctx.currentMessage();
    if (msg.isNotEmpty())
    {
        auto r = juce::Rectangle<float> (300.0f, 30.0f).withCentre ({ plot.getCentreX(), plot.getY() + 44.0f });
        juce::Path p;
        p.addRoundedRectangle (r, 15.0f);
        juce::DropShadow (juce::Colour (0x40FF1E8C), 12, { 0, 2 }).drawForPath (g, p);
        g.setColour (juce::Colours::white);
        g.fillPath (p);
        g.setColour (Pal::shocking);
        g.strokePath (p, juce::PathStrokeType (1.3f));
        g.setFont (Fonts::medium (13.0f));
        g.drawText (msg, r, juce::Justification::centred);
    }
}

//==============================================================================
void EQGraph::setBandValue (int band, BP which, double plain)
{
    if (auto* p = ctx.params.bandParam (band, which))
        p->setValueNotifyingHost (p->convertTo0to1 (p->getNormalisableRange().snapToLegalValue ((float) plain)));
}

void EQGraph::beginDrag (const juce::MouseEvent& e)
{
    dragInfos.clear();
    for (int b : ctx.selection.get())
    {
        if (! bands[(size_t) b].enabled) continue;
        const auto& s = bands[(size_t) b];
        dragInfos.push_back ({ b, s.p.freq, s.p.gainDb, s.p.q });
        for (auto w : { BP::Freq, BP::Gain, BP::Q })
            ctx.params.bandParam (b, w)->beginChangeGesture();
    }
    dragStart = e.position;
    dragMoved = false;
    dragging = ! dragInfos.empty();
}

void EQGraph::endDrag()
{
    for (auto& d : dragInfos)
        for (auto w : { BP::Freq, BP::Gain, BP::Q })
            ctx.params.bandParam (d.band, w)->endChangeGesture();
    dragInfos.clear();
    dragging = false;
}

void EQGraph::mouseMove (const juce::MouseEvent& e)
{
    mousePos = e.position;
    mouseInside = true;
    hoverBand = hitTestNode (e.position);

    hoverPeak = -1;
    float best = 14.0f;
    for (size_t i = 0; i < grabPeaks.size(); ++i)
    {
        const float d = juce::Point<float> (freqToX (grabPeaks[i].x), specToY (grabPeaks[i].y)).getDistanceFrom (e.position);
        if (d < best) { best = d; hoverPeak = (int) i; }
    }

    setMouseCursor (hoverBand >= 0 || hoverPeak >= 0 ? juce::MouseCursor::DraggingHandCursor
                    : rangeLabelArea.contains (e.position) ? juce::MouseCursor::PointingHandCursor
                    : juce::MouseCursor::CrosshairCursor);
    repaint();
}

void EQGraph::mouseExit (const juce::MouseEvent&)
{
    mouseInside = false;
    hoverBand = -1;
    hoverPeak = -1;
    repaint();
}

void EQGraph::mouseDown (const juce::MouseEvent& e)
{
    mousePos = e.position;
    grabKeyboardFocus();

    if (rangeLabelArea.contains (e.position))
    {
        showRangeMenu();
        return;
    }

    const int hit = hitTestNode (e.position);

    if (e.mods.isPopupMenu())
    {
        if (hit >= 0)
        {
            if (! ctx.selection.contains (hit)) ctx.selection.selectOnly (hit);
            showBandMenu (hit);
        }
        else
        {
            showEmptyMenu (e.position);
        }
        return;
    }

    if (ctx.analyzer.settings.grab && hit < 0 && hoverPeak >= 0 && hoverPeak < (int) grabPeaks.size())
    {
        // Spectrum Grab: create a bell on the grabbed peak and keep dragging it
        const auto pk = grabPeaks[(size_t) hoverPeak];
        const int b = ctx.createBand (FilterType::Bell, pk.x, 0.0, 4.0);
        if (b >= 0)
        {
            readBands();
            beginDrag (e);
        }
        return;
    }

    if (hit >= 0)
    {
        if (e.mods.isShiftDown())                ctx.selection.toggle (hit);
        else if (! ctx.selection.contains (hit)) ctx.selection.selectOnly (hit);
        else                                     ctx.selection.add (hit);

        if (ctx.selection.contains (hit))
        {
            ctx.beginTransaction ("Modifica banda");
            beginDrag (e);
        }
        return;
    }

    lassoActive = true;
    dragMoved = false;
    dragStart = e.position;
    lassoBase = e.mods.isShiftDown() ? ctx.selection.get() : std::set<int>();
    lassoRect = {};
}

void EQGraph::mouseDrag (const juce::MouseEvent& e)
{
    mousePos = e.position;
    const auto delta = e.position - dragStart;
    if (delta.getDistanceFromOrigin() > 2.0f)
        dragMoved = true;

    if (dragging)
    {
        const float fine = e.mods.isCommandDown() ? 0.15f : 1.0f;
        const auto usable = plot.reduced (0.0f, 10.0f);
        const double dbPerPixel = 2.0 * ctx.eqRangeDb / juce::jmax (1.0f, usable.getHeight());

        for (auto& d : dragInfos)
        {
            const auto& s = bands[(size_t) d.band];
            if (e.mods.isAltDown())
            {
                setBandValue (d.band, BP::Q, d.q * std::exp (-delta.y * 0.012 * fine));
            }
            else
            {
                setBandValue (d.band, BP::Freq, xToFreq (freqToX (d.freq) + delta.x * fine));
                if (sev::typeUsesGain (s.p.type))
                    setBandValue (d.band, BP::Gain, d.gain - delta.y * fine * dbPerPixel);
            }
        }
        readBands();
        recomputeStatic();
        repaint();
        return;
    }

    if (lassoActive)
    {
        lassoRect = juce::Rectangle<float> (dragStart, e.position);
        std::set<int> sel = lassoBase;
        for (int b = 0; b < sev::kMaxBands; ++b)
            if (bands[(size_t) b].enabled && lassoRect.contains (nodePos (b)))
                sel.insert (b);
        ctx.selection.set (sel, ctx.selection.primary());
        repaint();
    }
}

void EQGraph::mouseUp (const juce::MouseEvent& e)
{
    if (dragging)
        endDrag();

    if (lassoActive)
    {
        if (! dragMoved && ! e.mods.isShiftDown())
            ctx.selection.clear();
        lassoActive = false;
        lassoRect = {};
    }
    repaint();
}

void EQGraph::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int hit = hitTestNode (e.position);
    if (hit >= 0)
    {
        showValueEditor (hit);
        return;
    }
    if (! plot.contains (e.position) || rangeLabelArea.contains (e.position))
        return;

    const double f = xToFreq (e.position.x);
    const FilterType t = f < 25.0 ? FilterType::LowCut : (f > 21000.0 ? FilterType::HighCut : FilterType::Bell);
    const double gain = juce::jlimit (-(double) ctx.eqRangeDb, (double) ctx.eqRangeDb, yToDb (e.position.y));
    ctx.createBand (t, f, std::round (gain * 10.0) / 10.0);
}

void EQGraph::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int b = hitTestNode (e.position);
    if (b < 0)
    {
        juce::Component::mouseWheelMove (e, w);
        return;
    }

    const auto now = juce::Time::getMillisecondCounter();
    if (now - lastWheelTime > 700)
        ctx.beginTransaction ("Q");
    lastWheelTime = now;

    const float dir = w.isReversed ? -1.0f : 1.0f;
    const double factor = std::exp ((double) (w.deltaY * dir) * 1.4);
    auto* p = ctx.params.bandParam (b, BP::Q);
    const double q = juce::jlimit (sev::kMinQ, sev::kMaxQ, bands[(size_t) b].p.q * factor);
    p->beginChangeGesture();
    setBandValue (b, BP::Q, q);
    p->endChangeGesture();
    bands[(size_t) b].p.q = q;
    staticDirty = true;
}

//==============================================================================
void EQGraph::showRangeMenu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (ctx.lnf);
    m.addSectionHeader ("Scala EQ");
    const int ranges[] = { 3, 6, 12, 18, 30 };
    for (int i = 0; i < 5; ++i)
        m.addItem (900 + i, juce::String::fromUTF8 ("\xc2\xb1") + juce::String (ranges[i]) + " dB", true, ctx.eqRangeDb == ranges[i]);

    juce::Component::SafePointer<EQGraph> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe, ranges] (int r)
    {
        if (safe == nullptr || r < 900) return;
        safe->ctx.eqRangeDb = ranges[r - 900];
        safe->ctx.saveUiState();
        safe->repaint();
    });
}

void EQGraph::showBandMenu (int band)
{
    const auto s = bands[(size_t) band];
    juce::PopupMenu m, types, slopes, shapes, places;
    m.setLookAndFeel (ctx.lnf);

    const auto tn = sevp::filterTypeNames();
    for (int i = 0; i < tn.size(); ++i)   types.addItem (100 + i, tn[i], true, (int) s.p.type == i);
    const auto sn = sevp::slopeNames();
    for (int i = 0; i < sn.size(); ++i)   slopes.addItem (200 + i, sn[i], true, (int) s.p.slope == i);
    const auto hn = sevp::shapeNames();
    for (int i = 0; i < hn.size(); ++i)   shapes.addItem (300 + i, hn[i], true, (int) s.p.shape == i);
    const auto pn = sevp::placementNames();
    for (int i = 0; i < pn.size(); ++i)   places.addItem (400 + i, pn[i], true, (int) s.placement == i);

    const int nSel = (int) ctx.selection.get().size();
    m.addSectionHeader (nSel > 1 ? juce::String (nSel) + " bande selezionate" : "Banda " + juce::String (band + 1));
    m.addSubMenu ("Tipo filtro", types);
    m.addSubMenu ("Pendenza", slopes, sev::typeUsesSlope (s.p.type));
    m.addSubMenu ("Forma campana", shapes, s.p.type == FilterType::Bell);
    m.addSubMenu ("Canali (Stereo/L/R/M/S)", places);
    m.addSeparator();
    m.addItem (501, "Bypass", true, s.bypass);
    m.addItem (502, "Solo", true, s.solo);
    m.addItem (503, "Mute", true, s.mute);
    m.addItem (504, "Dynamic EQ", sev::typeSupportsDynamics (s.p.type), s.dynOn);
    m.addItem (505, "Sidechain esterno", s.dynOn, s.useSidechain);
    m.addSeparator();
    m.addItem (601, "Inserisci valori...");
    m.addItem (602, "Reset banda");
    m.addItem (603, "Copia", true, false);
    m.addItem (604, "Incolla", ctx.hasClipboard());
    m.addItem (605, "Elimina");

    juce::Component::SafePointer<EQGraph> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe, band, s] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& c = safe->ctx;
        auto& pm = c.params;

        if (r >= 100 && r < 111)
            c.applyToSelection ([&pm, r] (int b) { pm.setBand (b, BP::Type, (float) (r - 100)); }, "Tipo filtro");
        else if (r >= 200 && r < 208)
            c.applyToSelection ([&pm, r] (int b) { pm.setBand (b, BP::Slope, (float) (r - 200)); }, "Pendenza");
        else if (r >= 300 && r < 302)
            c.applyToSelection ([&pm, r] (int b) { pm.setBand (b, BP::Shape, (float) (r - 300)); }, "Forma");
        else if (r >= 400 && r < 405)
            c.applyToSelection ([&pm, r] (int b) { pm.setBand (b, BP::Place, (float) (r - 400)); }, "Canali");
        else if (r == 501) c.applyToSelection ([&pm, s] (int b) { pm.setBand (b, BP::Bypass, s.bypass ? 0.0f : 1.0f); }, "Bypass");
        else if (r == 502) c.applyToSelection ([&pm, s] (int b) { pm.setBand (b, BP::Solo, s.solo ? 0.0f : 1.0f); }, "Solo");
        else if (r == 503) c.applyToSelection ([&pm, s] (int b) { pm.setBand (b, BP::Mute, s.mute ? 0.0f : 1.0f); }, "Mute");
        else if (r == 504) c.applyToSelection ([&pm, s] (int b) { pm.setBand (b, BP::Dyn, s.dynOn ? 0.0f : 1.0f); }, "Dynamic");
        else if (r == 505) c.applyToSelection ([&pm, s] (int b) { pm.setBand (b, BP::Sidechain, s.useSidechain ? 0.0f : 1.0f); }, "Sidechain");
        else if (r == 601) safe->showValueEditor (band);
        else if (r == 602) c.resetBands (c.selection.get());
        else if (r == 603) c.copySelected();
        else if (r == 604) c.paste();
        else if (r == 605) c.deleteSelected();
    });
}

void EQGraph::showEmptyMenu (juce::Point<float> pos)
{
    juce::PopupMenu m, types;
    m.setLookAndFeel (ctx.lnf);
    const auto tn = sevp::filterTypeNames();
    for (int i = 0; i < tn.size(); ++i)
        types.addItem (700 + i, tn[i]);

    m.addSubMenu ("Nuova banda qui", types);
    m.addItem (801, "Incolla", ctx.hasClipboard());
    m.addItem (802, "Seleziona tutte");
    m.addItem (803, "Deseleziona", ! ctx.selection.empty());

    const double f = xToFreq (pos.x);
    const double gain = juce::jlimit (-(double) ctx.eqRangeDb, (double) ctx.eqRangeDb, yToDb (pos.y));

    juce::Component::SafePointer<EQGraph> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe, f, gain] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& c = safe->ctx;
        if (r >= 700 && r < 711) c.createBand ((FilterType) (r - 700), f, std::round (gain * 10.0) / 10.0);
        else if (r == 801) c.paste();
        else if (r == 802) c.selectAllActive();
        else if (r == 803) c.selection.clear();
    });
}

void EQGraph::showValueEditor (int band)
{
    const auto s = ctx.params.readBand (band);
    auto* w = new juce::AlertWindow ("Banda " + juce::String (band + 1),
                                     "Scrivi i valori esatti (es. 2.5k, -3.5, 0.9)", juce::MessageBoxIconType::NoIcon, this);
    if (ctx.lnf != nullptr) w->setLookAndFeel (ctx.lnf);

    auto* fp = ctx.params.bandParam (band, BP::Freq);
    auto* gp = ctx.params.bandParam (band, BP::Gain);
    auto* qp = ctx.params.bandParam (band, BP::Q);
    w->addTextEditor ("freq", fp->getCurrentValueAsText(), "Frequenza (Hz, 10 - 30k)");
    if (sev::typeUsesGain (s.p.type))
        w->addTextEditor ("gain", juce::String (s.p.gainDb, 2), "Gain (dB)");
    if (sev::typeUsesQ (s.p.type, s.p.slope))
        w->addTextEditor ("q", juce::String (s.p.q, 3), "Q");
    w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Annulla", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<EQGraph> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, band, fp, gp, qp] (int result)
    {
        if (result != 1 || safe == nullptr) return;
        safe->ctx.beginTransaction ("Valori banda");
        auto apply = [w] (const char* id, juce::RangedAudioParameter* p)
        {
            if (auto* ed = w->getTextEditor (id))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (p->getValueForText (ed->getText()));
                p->endChangeGesture();
            }
        };
        apply ("freq", fp);
        apply ("gain", gp);
        apply ("q", qp);
        juce::ignoreUnused (band);
    }), true);
}

} // namespace sevgui
