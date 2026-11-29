/*
  ==============================================================================
    SEVIATANO EQ - Bars.h
    Top bar (logo, presets, A/B, undo/redo, oversampling, mascot) and the
    mode bar (5 view modes + analyser quick toggles + engine info).
  ==============================================================================
*/
#pragma once

#include "EditorContext.h"
#include "Widgets.h"

namespace sevgui
{
class TopBar : public juce::Component
{
public:
    explicit TopBar (EditorContext& c);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    MascotBadge& getMascot() noexcept { return mascot; }

private:
    void showPresetMenu();
    void showSaveDialog();
    void confirmDelete();

    EditorContext& ctx;
    juce::Image logo;
    juce::Rectangle<int> titleArea;

    IconButton prevBtn   { IconButton::Icon::Prev,  "Preset precedente" };
    IconButton nextBtn   { IconButton::Icon::Next,  "Preset successivo" };
    IconButton saveBtn   { IconButton::Icon::Save,  "Salva preset utente" };
    IconButton deleteBtn { IconButton::Icon::Trash, "Elimina preset utente" };
    IconButton undoBtn   { IconButton::Icon::Undo,  "Annulla (Ctrl+Z)" };
    IconButton redoBtn   { IconButton::Icon::Redo,  "Ripeti (Ctrl+Y)" };
    juce::TextButton presetButton;
    PillButton aButton { "A", false }, bButton { "B", false }, copyAB { "A > B", false };
    juce::ComboBox osBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> osAtt;
    MascotBadge mascot;
};

class ModeBar : public juce::Component
{
public:
    explicit ModeBar (EditorContext& c);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();

private:
    EditorContext& ctx;
    PillButton tabs[5] { PillButton ("STANDARD", false), PillButton ("ADVANCED", false), PillButton ("ANALYZER", false),
                         PillButton ("MID/SIDE", false), PillButton ("DYNAMIC", false) };
    PillButton pre { "PRE" }, post { "POST" }, sc { "SC" }, hold { "HOLD" }, freeze { "FREEZE" }, grab { "GRAB" };
    juce::Label info;
};

} // namespace sevgui
