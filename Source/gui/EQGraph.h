/*
  ==============================================================================
    SEVIATANO EQ - EQGraph.h
    The big central display: log/linear frequency grid 10 Hz - 30 kHz, spectrum
    analyser (pre / post / sidechain / peak hold / Mid-Side), the real EQ curve
    (computed from the very coefficients the audio engine runs), per-band
    fills, dynamic-EQ curve, Nyquist limits and interactive band nodes.

    Mouse: double-click empty = new band, drag node = freq/gain (Alt = Q,
    Ctrl/Cmd = fine), wheel on node = Q, shift-click / lasso = multi-select,
    double-click node = type exact values, right-click = band menu.
  ==============================================================================
*/
#pragma once

#include "EditorContext.h"

namespace sevgui
{
class EQGraph : public juce::Component
{
public:
    explicit EQGraph (EditorContext& context);

    void paint (juce::Graphics&) override;
    void resized() override;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    /** Called by the editor timer: refreshes curves/analyser and repaints. */
    void refresh();

    // coordinate mapping
    float  freqToX (double f) const noexcept;
    double xToFreq (float x) const noexcept;
    float  dbToY (double db) const noexcept;
    double yToDb (float y) const noexcept;
    float  specToY (float db) const noexcept;

private:
    struct DragInfo { int band; double freq, gain, q; };

    void rebuildPoints();
    bool readBands();
    void recomputeStatic();
    void recomputeDynamic();
    void sumViews (const std::array<const std::vector<float>*, sev::kMaxBands>& src);

    juce::Point<float> nodePos (int band) const;
    juce::Point<float> requestedPos (int band) const;
    int hitTestNode (juce::Point<float> p) const;

    void drawGrid (juce::Graphics&);
    void drawLimits (juce::Graphics&);
    void drawSpectrum (juce::Graphics&);
    void drawCurves (juce::Graphics&);
    void drawNodes (juce::Graphics&);
    void drawLabels (juce::Graphics&);
    void drawOverlay (juce::Graphics&);
    juce::Path curvePath (const std::vector<float>& db, bool isSpectrum, float baseline = -1.0f) const;

    void beginDrag (const juce::MouseEvent& e);
    void endDrag();
    void setBandValue (int band, sevp::BP which, double plain);

    void showBandMenu (int band);
    void showEmptyMenu (juce::Point<float> pos);
    void showRangeMenu();
    void showValueEditor (int band);

    EditorContext& ctx;
    juce::Rectangle<float> plot, rangeLabelArea;

    std::array<sev::BandSettings, sev::kMaxBands> bands {};
    std::array<double, sev::kMaxBands> dynOffsets {};
    double curveFs = 0.0;
    bool staticDirty = true;

    std::vector<float> freqs;                                    // one per point
    std::array<std::vector<float>, sev::kMaxBands> bandDb, bandDynDb;
    // views: 0 = all-stereo main, 1 = Left, 2 = Right, 3 = Mid, 4 = Side
    std::array<std::vector<float>, 5> viewDb, viewDynDb;
    bool usesLR = false, usesMS = false, anyDynamic = false;

    int hoverBand = -1;
    juce::Point<float> mousePos;
    bool mouseInside = false;

    bool dragging = false, lassoActive = false, dragMoved = false;
    juce::Point<float> dragStart;
    std::vector<DragInfo> dragInfos;
    std::set<int> lassoBase;
    juce::Rectangle<float> lassoRect;
    juce::uint32 lastWheelTime = 0;

    std::vector<juce::Point<float>> grabPeaks;
    int hoverPeak = -1;
};

} // namespace sevgui
