/*
  ==============================================================================
    SEVIATANO EQ - EditorContext.cpp
  ==============================================================================
*/
#include "EditorContext.h"

namespace sevgui
{
using sevp::BP;

//==============================================================================
void Selection::selectOnly (int b) { bands.clear(); if (b >= 0) bands.insert (b); main = b; notify(); }
void Selection::toggle (int b)
{
    if (contains (b)) { bands.erase (b); if (main == b) main = bands.empty() ? -1 : *bands.begin(); }
    else              { bands.insert (b); main = b; }
    notify();
}
void Selection::add (int b) { bands.insert (b); main = b; notify(); }
void Selection::set (const std::set<int>& s, int newPrimary)
{
    if (s == bands && newPrimary == main) return;
    bands = s;
    main = s.count (newPrimary) ? newPrimary : (s.empty() ? -1 : *s.begin());
    notify();
}
void Selection::clear() { if (bands.empty() && main < 0) return; bands.clear(); main = -1; notify(); }
void Selection::removeInvalid (const std::function<bool (int)>& isValid)
{
    bool changed = false;
    for (auto it = bands.begin(); it != bands.end();)
    {
        if (! isValid (*it)) { it = bands.erase (it); changed = true; }
        else ++it;
    }
    if (main >= 0 && ! isValid (main)) { main = bands.empty() ? -1 : *bands.begin(); changed = true; }
    if (changed) notify();
}

//==============================================================================
EditorContext::EditorContext (SeviatanoAudioProcessor& p)
    : proc (p), params (p.params), analyzer (p)
{
    loadUiState();
}

void EditorContext::setMode (ViewMode m)
{
    if (m == mode) return;
    mode = m;
    analyzer.msView = (m == ViewMode::MidSide);
    for (auto& l : modeListeners) if (l) l();
    saveUiState();
}

bool EditorContext::isBandActive (int b) const
{
    return b >= 0 && b < sev::kMaxBands && params.readBand (b).enabled;
}

int EditorContext::createBand (sev::FilterType type, double freq, double gainDb, double q)
{
    const int idx = params.findFreeBand();
    if (idx < 0)
    {
        showMessage ("Tutte le 24 bande sono in uso");
        return -1;
    }

    beginTransaction ("Nuova banda");
    auto s = sevp::defaultBandSettings (idx);
    s.enabled = true;
    s.p.type = type;
    s.p.freq = juce::jlimit (sev::kMinFreq, sev::kMaxFreq, freq);
    s.p.gainDb = sev::typeUsesGain (type) ? juce::jlimit (sev::kMinGainDb, sev::kMaxGainDb, gainDb) : 0.0;
    s.p.q = q > 0.0 ? q : (sev::typeUsesSlope (type) ? 0.7071 : 1.0);
    if (mode == ViewMode::MidSide && selection.primary() >= 0)
        s.placement = params.readBand (selection.primary()).placement;
    params.writeBand (idx, s);
    selection.selectOnly (idx);
    return idx;
}

void EditorContext::deleteBands (const std::set<int>& b)
{
    if (b.empty()) return;
    beginTransaction ("Elimina banda");
    for (int i : b)
    {
        params.setBand (i, BP::Solo, 0.0f);
        params.setBand (i, BP::On, 0.0f);
    }
    selection.clear();
}

void EditorContext::copySelected()
{
    clipboard.clear();
    for (int b : selection.get())
        if (isBandActive (b))
            clipboard.push_back (params.readBand (b));
    if (! clipboard.empty())
        showMessage (clipboard.size() == 1 ? juce::String ("Copiata 1 banda") : "Copiate " + juce::String ((int) clipboard.size()) + " bande");
}

void EditorContext::paste()
{
    if (clipboard.empty()) return;
    beginTransaction ("Incolla bande");
    std::set<int> pasted;
    for (auto s : clipboard)
    {
        const int idx = params.findFreeBand();
        if (idx < 0) { showMessage ("Spazio esaurito: 24 bande in uso"); break; }
        s.enabled = true;
        s.solo = false;
        params.writeBand (idx, s);
        pasted.insert (idx);
    }
    if (! pasted.empty())
        selection.set (pasted, *pasted.begin());
}

void EditorContext::resetBands (const std::set<int>& b)
{
    if (b.empty()) return;
    beginTransaction ("Reset banda");
    for (int i : b)
        params.resetBand (i);
}

void EditorContext::selectAllActive()
{
    std::set<int> all;
    for (int b = 0; b < sev::kMaxBands; ++b)
        if (isBandActive (b)) all.insert (b);
    selection.set (all, all.empty() ? -1 : *all.begin());
}

void EditorContext::applyToSelection (const std::function<void (int)>& fn, const juce::String& undoName)
{
    beginTransaction (undoName);
    for (int b : selection.get())
        fn (b);
}

void EditorContext::showMessage (const juce::String& text)
{
    message = text;
    messageTime = juce::Time::getMillisecondCounter();
}

juce::String EditorContext::currentMessage() const
{
    if (message.isEmpty() || juce::Time::getMillisecondCounter() - messageTime > 2600)
        return {};
    return message;
}

void EditorContext::saveUiState()
{
    auto& ui = proc.uiState;
    ui.setProperty ("mode", (int) mode, nullptr);
    ui.setProperty ("eqRange", eqRangeDb, nullptr);
    ui.setProperty ("linearFreq", linearFrequency, nullptr);
    analyzer.saveTo (ui);
}

void EditorContext::loadUiState()
{
    const auto& ui = proc.uiState;
    mode = (ViewMode) juce::jlimit (0, 4, (int) ui.getProperty ("mode", 0));
    eqRangeDb = (int) ui.getProperty ("eqRange", 12);
    linearFrequency = (bool) ui.getProperty ("linearFreq", false);
    analyzer.loadFrom (ui);
    analyzer.msView = (mode == ViewMode::MidSide);
}

} // namespace sevgui
