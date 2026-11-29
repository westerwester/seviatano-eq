/*
  ==============================================================================
    SEVIATANO EQ - Panels.h
    Lower panels: selected-band controls, global controls, analyser + EQ Match
    settings, dynamic-EQ activity meters and the Advanced 24-band table.
    Every control is attached to a real parameter (or to real analyser state).
  ==============================================================================
*/
#pragma once

#include "EditorContext.h"
#include "Widgets.h"

namespace sevgui
{
using APVTS = juce::AudioProcessorValueTreeState;

//==============================================================================
class BandPanel : public juce::Component
{
public:
    explicit BandPanel (EditorContext& c);
    ~BandPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();                 // timer: enable/disable controls by filter type

private:
    void attachToBand (int band);
    void fillCombo (juce::ComboBox& box, const juce::StringArray& items);

    EditorContext& ctx;
    int band = -1;

    PillButton onButton { "ON" };
    juce::ComboBox typeBox, slopeBox, shapeBox, placeBox;
    ValueKnob freqKnob { "Freq" }, gainKnob { "Gain", true }, qKnob { "Q" };
    PillButton bypassButton { "BYPASS" }, soloButton { "SOLO" }, muteButton { "MUTE" };
    PillButton dynButton { "DYN" }, scButton { "SC" };
    ValueKnob thrKnob { "Threshold" }, attKnob { "Attack" }, relKnob { "Release" }, rangeKnob { "Range", true };
    IconButton copyButton { IconButton::Icon::Copy, "Copia bande selezionate (Ctrl+C)" };
    IconButton pasteButton { IconButton::Icon::Paste, "Incolla (Ctrl+V)" };
    IconButton resetButton { IconButton::Icon::Reset, "Reset banda" };
    IconButton deleteButton { IconButton::Icon::Trash, "Elimina banda (Canc)" };
    juce::Label hint;

    std::vector<std::unique_ptr<APVTS::SliderAttachment>> sliderAtt;
    std::vector<std::unique_ptr<APVTS::ComboBoxAttachment>> comboAtt;
    std::vector<std::unique_ptr<APVTS::ButtonAttachment>> buttonAtt;

    juce::Rectangle<int> dynArea, mainArea;
};

//==============================================================================
class GlobalPanel : public juce::Component
{
public:
    explicit GlobalPanel (EditorContext& c);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();

private:
    EditorContext& ctx;
    ValueKnob inKnob { "Input", true }, outKnob { "Output", true };
    PillButton autoGain { "AUTO GAIN" }, gainMatch { "GAIN MATCH" }, bypass { "BYPASS" };
    juce::ComboBox phaseBox;
    juce::Label compLabel;

    std::unique_ptr<APVTS::SliderAttachment> inAtt, outAtt;
    std::unique_ptr<APVTS::ButtonAttachment> autoAtt, matchAtt, bypassAtt;
    std::unique_ptr<APVTS::ComboBoxAttachment> phaseAtt;
};

//==============================================================================
class AnalyzerPanel : public juce::Component
{
public:
    explicit AnalyzerPanel (EditorContext& c);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();

private:
    void applyMatch();
    void syncFromSettings();

    EditorContext& ctx;
    juce::ComboBox fftBox, tiltBox, floorBox, channelBox, scaleBox, matchBandsBox;
    ValueKnob smoothKnob { "Smoothing" };
    PillButton resetPeaks { "RESET PEAK", false };
    PillButton learnRef { "1. IMPARA RIFERIMENTO" }, learnCur { "2. IMPARA ATTUALE" };
    PillButton applyButton { "3. APPLICA MATCH", false }, clearButton { "AZZERA", false };
    juce::Label matchStatus;
    juce::Rectangle<int> settingsArea, matchArea;
};

//==============================================================================
class DynamicMeters : public juce::Component
{
public:
    explicit DynamicMeters (EditorContext& c) : ctx (c) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    EditorContext& ctx;
    std::vector<std::pair<int, juce::Rectangle<float>>> hitAreas;
};

//==============================================================================
class BandRow : public juce::Component
{
public:
    BandRow (EditorContext& c, int bandIndex);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void refresh();

private:
    EditorContext& ctx;
    const int band;
    PillButton onButton;
    juce::ComboBox typeBox, slopeBox, placeBox;
    ValueBar freq, gain { true }, q;
    PillButton byp { "B" }, solo { "S" }, mute { "M" }, dyn { "D" };

    std::vector<std::unique_ptr<APVTS::SliderAttachment>> sAtt;
    std::vector<std::unique_ptr<APVTS::ComboBoxAttachment>> cAtt;
    std::vector<std::unique_ptr<APVTS::ButtonAttachment>> bAtt;
};

class AdvancedTable : public juce::Component
{
public:
    explicit AdvancedTable (EditorContext& c);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();

    static constexpr int kRowHeight = 30;

private:
    EditorContext& ctx;
    juce::Viewport viewport;
    juce::Component content;
    std::vector<std::unique_ptr<BandRow>> rows;
};

} // namespace sevgui
