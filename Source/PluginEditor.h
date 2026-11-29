/*
  ==============================================================================
    SEVIATANO EQ - PluginEditor.h
    Resizable pink editor with 5 view modes:
      Standard  - graph + selected band + global section
      Advanced  - graph + table of all 24 bands
      Analyzer  - big analyser + FFT settings + EQ Match
      Mid/Side  - separate Mid and Side curves and spectra
      Dynamic   - live dynamic-EQ curve and per-band activity meters
  ==============================================================================
*/
#pragma once

#include "PluginProcessor.h"
#include "gui/Theme.h"
#include "gui/EditorContext.h"
#include "gui/EQGraph.h"
#include "gui/Panels.h"
#include "gui/Bars.h"

class SeviatanoAudioProcessorEditor : public juce::AudioProcessorEditor,
                                      private juce::Timer
{
public:
    explicit SeviatanoAudioProcessorEditor (SeviatanoAudioProcessor&);
    ~SeviatanoAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    /** Test hooks (used by tests/PluginTests.cpp for GUI workflow tests and screenshots). */
    void tickForTesting() { timerCallback(); }
    sevgui::EditorContext& getContextForTesting() noexcept { return ctx; }
    sevgui::EQGraph& getGraphForTesting() noexcept { return graph; }

private:
    void timerCallback() override;

    SeviatanoAudioProcessor& proc;
    sevgui::SevLookAndFeel lnf;
    sevgui::EditorContext ctx;

    sevgui::TopBar topBar;
    sevgui::ModeBar modeBar;
    sevgui::EQGraph graph;
    sevgui::LevelMeter inMeter { "IN" }, outMeter { "OUT" };
    sevgui::BandPanel bandPanel;
    sevgui::GlobalPanel globalPanel;
    sevgui::AnalyzerPanel analyzerPanel;
    sevgui::DynamicMeters dynMeters;
    sevgui::AdvancedTable advTable;
    juce::TooltipWindow tooltips { this, 700 };

    int tick = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SeviatanoAudioProcessorEditor)
};
