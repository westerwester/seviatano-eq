/*
  ==============================================================================
    SEVIATANO EQ - PresetManager.h
    Factory presets (built in code, always available) + user presets saved as
    .sevq files (XML) in  Documents/Seviatano EQ/Presets.
  ==============================================================================
*/
#pragma once

#include "StateManager.h"
#include "../dsp/DspCommon.h"
#include <vector>

namespace sevp
{
struct FactoryBand
{
    sev::FilterType type;
    float freq, gain, q;
    sev::Slope slope = sev::Slope::dB24;
    sev::Placement place = sev::Placement::Stereo;
    sev::BellShape shape = sev::BellShape::Clean;
    bool  dyn = false;
    float threshold = -24.0f, range = -6.0f, attack = 10.0f, release = 150.0f;
};

struct FactoryPreset
{
    juce::String name;
    std::vector<FactoryBand> bands;
    float outGain = 0.0f;
    int   oversampling = 0;     // 0 = off, 1 = 2x ...
};

const std::vector<FactoryPreset>& getFactoryPresets();

class PresetManager
{
public:
    static constexpr const char* kExtension = ".sevq";

    explicit PresetManager (StateManager& stateManager);

    int  getNumPresets() const;
    int  getNumFactoryPresets() const;
    bool isFactory (int index) const { return index >= 0 && index < getNumFactoryPresets(); }
    juce::String getPresetName (int index) const;

    bool loadPreset (int index);
    bool loadNext();
    bool loadPrevious();

    /** Saves the current state as a user preset (overwrites a user preset with the same name). */
    bool saveUserPreset (const juce::String& name);
    bool deleteUserPreset (int index);
    void refreshUserPresets();

    juce::File getUserPresetFolder() const;
    juce::String getCurrentPresetName() const { return currentName; }
    int getCurrentIndex() const { return currentIndex; }
    void setCurrentPresetName (const juce::String& n) { currentName = n; currentIndex = indexOf (n); }

    /** Snapshot (PARAMS tree) of a factory preset. */
    juce::ValueTree buildFactorySnapshot (int factoryIndex) const;

private:
    int indexOf (const juce::String& name) const;

    StateManager& state;
    juce::Array<juce::File> userFiles;
    juce::String currentName { "Init (Flat)" };
    int currentIndex = 0;
};

} // namespace sevp
