/*
  ==============================================================================
    SEVIATANO EQ - PluginEditor.cpp
  ==============================================================================
*/
#include "PluginEditor.h"

using namespace sevgui;

SeviatanoAudioProcessorEditor::SeviatanoAudioProcessorEditor (SeviatanoAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p), ctx (p),
      topBar (ctx), modeBar (ctx), graph (ctx),
      bandPanel (ctx), globalPanel (ctx), analyzerPanel (ctx), dynMeters (ctx), advTable (ctx)
{
    ctx.lnf = &lnf;
    setLookAndFeel (&lnf);

    for (auto* c : std::initializer_list<juce::Component*> { &topBar, &modeBar, &graph, &inMeter, &outMeter, &bandPanel,
                                                           &globalPanel, &analyzerPanel, &dynMeters, &advTable })
        addAndMakeVisible (c);

    ctx.modeListeners.push_back ([safe = juce::Component::SafePointer<SeviatanoAudioProcessorEditor> (this)]
    {
        if (safe != nullptr)
        {
            safe->resized();
            safe->graph.resized();
            safe->repaint();
        }
    });

    setWantsKeyboardFocus (true);
    setResizable (true, true);
    setResizeLimits (960, 640, 2560, 1600);
    const int w = (int) proc.uiState.getProperty ("width", 1240);
    const int h = (int) proc.uiState.getProperty ("height", 800);
    setSize (juce::jlimit (960, 2560, w), juce::jlimit (640, 1600, h));

    startTimerHz (30);
}

SeviatanoAudioProcessorEditor::~SeviatanoAudioProcessorEditor()
{
    stopTimer();
    ctx.modeListeners.clear();
    ctx.selection.listeners.clear();
    setLookAndFeel (nullptr);
}

void SeviatanoAudioProcessorEditor::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (Pal::bg0, 0.0f, 0.0f, Pal::bg1, 0.0f, b.getBottom(), false));
    g.fillAll();

    // soft kawaii light blobs
    auto blob = [&g] (float x, float y, float r, juce::Colour c)
    {
        g.setGradientFill (juce::ColourGradient (c.withAlpha (0.35f), x, y, c.withAlpha (0.0f), x + r, y, true));
        g.fillEllipse (x - r, y - r, r * 2.0f, r * 2.0f);
    };
    blob (b.getWidth() * 0.08f, b.getHeight() * 0.95f, 260.0f, Pal::pastel);
    blob (b.getWidth() * 0.92f, b.getHeight() * 0.10f, 220.0f, Pal::lilac);
    blob (b.getWidth() * 0.55f, b.getHeight() * 1.05f, 300.0f, Pal::confetto);
}

void SeviatanoAudioProcessorEditor::resized()
{
    proc.uiState.setProperty ("width", getWidth(), nullptr);
    proc.uiState.setProperty ("height", getHeight(), nullptr);

    auto r = getLocalBounds().reduced (10);
    topBar.setBounds (r.removeFromTop (60));
    r.removeFromTop (6);
    modeBar.setBounds (r.removeFromTop (32));
    r.removeFromTop (6);

    const auto mode = ctx.mode;
    int lowerH = 0;
    switch (mode)
    {
        case ViewMode::Standard:
        case ViewMode::MidSide:  lowerH = juce::jlimit (170, 230, r.getHeight() * 30 / 100); break;
        case ViewMode::Advanced: lowerH = juce::jlimit (240, 520, r.getHeight() * 48 / 100); break;
        case ViewMode::Analyzer: lowerH = juce::jlimit (150, 190, r.getHeight() * 22 / 100); break;
        case ViewMode::Dynamic:  lowerH = juce::jlimit (300, 380, r.getHeight() * 44 / 100); break;
    }

    auto lower = r.removeFromBottom (lowerH);
    r.removeFromBottom (8);

    auto meters = r.removeFromRight (78);
    inMeter.setBounds (meters.removeFromLeft (37).reduced (2, 6));
    meters.removeFromLeft (4);
    outMeter.setBounds (meters.reduced (2, 6));
    r.removeFromRight (6);
    graph.setBounds (r);

    globalPanel.setBounds (lower.removeFromRight (juce::jlimit (230, 290, lower.getWidth() / 4)));
    lower.removeFromRight (8);

    bandPanel.setVisible (mode == ViewMode::Standard || mode == ViewMode::MidSide || mode == ViewMode::Dynamic);
    advTable.setVisible (mode == ViewMode::Advanced);
    analyzerPanel.setVisible (mode == ViewMode::Analyzer);
    dynMeters.setVisible (mode == ViewMode::Dynamic);

    if (mode == ViewMode::Dynamic)
    {
        dynMeters.setBounds (lower.removeFromTop (lower.getHeight() * 40 / 100));
        lower.removeFromTop (8);
        bandPanel.setBounds (lower);
    }
    else
    {
        bandPanel.setBounds (lower);
        advTable.setBounds (lower);
        analyzerPanel.setBounds (lower);
    }
}

bool SeviatanoAudioProcessorEditor::keyPressed (const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    const int code = key.getKeyCode();

    if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey)
    {
        if (ctx.selection.empty()) return false;
        ctx.deleteSelected();
        return true;
    }
    if (code == juce::KeyPress::escapeKey)
    {
        ctx.selection.clear();
        return true;
    }
    if (mods.isCommandDown())
    {
        const auto ch = juce::CharacterFunctions::toLowerCase (key.getTextCharacter() != 0 ? key.getTextCharacter() : (juce::juce_wchar) code);
        if (ch == 'z' && ! mods.isShiftDown()) { proc.undoManager.undo(); return true; }
        if ((ch == 'z' && mods.isShiftDown()) || ch == 'y') { proc.undoManager.redo(); return true; }
        if (ch == 'c') { ctx.copySelected(); return true; }
        if (ch == 'v') { ctx.paste(); return true; }
        if (ch == 'a') { ctx.selectAllActive(); return true; }
    }
    return false;
}

void SeviatanoAudioProcessorEditor::timerCallback()
{
    ++tick;
    ctx.analyzer.update();
    graph.refresh();

    inMeter.setLevels (proc.inPeak[0].load(), proc.inPeak[1].load());
    outMeter.setLevels (proc.outPeak[0].load(), proc.outPeak[1].load());
    topBar.getMascot().setLevel (juce::jmax (proc.outPeak[0].load(), proc.outPeak[1].load()));

    topBar.refresh();
    modeBar.refresh();
    globalPanel.refresh();
    if (bandPanel.isVisible())     bandPanel.refresh();
    if (analyzerPanel.isVisible()) analyzerPanel.refresh();
    if (dynMeters.isVisible())     dynMeters.repaint();
    if (advTable.isVisible() && tick % 4 == 0) advTable.refresh();
}
