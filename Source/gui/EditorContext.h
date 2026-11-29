/*
  ==============================================================================
    SEVIATANO EQ - EditorContext.h
    State shared by all GUI components: band selection, view mode, clipboard,
    analyser model and the band actions (create / delete / copy / paste /
    reset) used by the graph, the panels, the menus and the keyboard.
  ==============================================================================
*/
#pragma once

#include "../PluginProcessor.h"
#include "AnalyzerModel.h"
#include "Theme.h"
#include <functional>
#include <set>

namespace sevgui
{
enum class ViewMode { Standard = 0, Advanced, Analyzer, MidSide, Dynamic };

class Selection
{
public:
    const std::set<int>& get() const noexcept { return bands; }
    int  primary() const noexcept { return main; }
    bool contains (int b) const noexcept { return bands.count (b) > 0; }
    bool empty() const noexcept { return bands.empty(); }

    void selectOnly (int b);
    void toggle (int b);
    void add (int b);
    void set (const std::set<int>& s, int newPrimary);
    void clear();
    void removeInvalid (const std::function<bool (int)>& isValid);

    std::vector<std::function<void()>> listeners;

private:
    void notify() { for (auto& l : listeners) if (l) l(); }
    std::set<int> bands;
    int main = -1;
};

class EditorContext
{
public:
    explicit EditorContext (SeviatanoAudioProcessor& p);

    SeviatanoAudioProcessor& proc;
    sevp::ParameterManager& params;
    Selection selection;
    AnalyzerModel analyzer;
    SevLookAndFeel* lnf = nullptr;

    ViewMode mode = ViewMode::Standard;
    int  eqRangeDb = 12;
    bool linearFrequency = false;

    std::vector<std::function<void()>> modeListeners;
    void setMode (ViewMode m);

    //== band actions (all undoable) ===========================================
    int  createBand (sev::FilterType type, double freq, double gainDb, double q = -1.0);
    void deleteBands (const std::set<int>& b);
    void deleteSelected() { deleteBands (selection.get()); }
    void copySelected();
    void paste();
    void resetBands (const std::set<int>& b);
    void selectAllActive();
    void applyToSelection (const std::function<void (int band)>& fn, const juce::String& undoName);
    bool hasClipboard() const noexcept { return ! clipboard.empty(); }

    bool isBandActive (int b) const;
    sev::BandSettings band (int b) const { return params.readBand (b); }

    void beginTransaction (const juce::String& name) { proc.undoManager.beginNewTransaction (name); }

    //== transient messages shown on the graph =================================
    void showMessage (const juce::String& text);
    juce::String currentMessage() const;

    void saveUiState();
    void loadUiState();

private:
    std::vector<sev::BandSettings> clipboard;
    juce::String message;
    juce::uint32 messageTime = 0;
};

} // namespace sevgui
