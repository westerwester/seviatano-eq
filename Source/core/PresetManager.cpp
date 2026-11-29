/*
  ==============================================================================
    SEVIATANO EQ - PresetManager.cpp
  ==============================================================================
*/
#include "PresetManager.h"
#include "ParameterManager.h"

namespace sevp
{
using T  = sev::FilterType;
using S  = sev::Slope;
using PL = sev::Placement;
using SH = sev::BellShape;

static FactoryBand band (T t, float f, float g, float q, S s = S::dB24, PL p = PL::Stereo, SH sh = SH::Clean)
{
    FactoryBand b { t, f, g, q };
    b.slope = s; b.place = p; b.shape = sh;
    return b;
}

static FactoryBand dynBell (float f, float q, float thr, float range, float att, float rel, float staticGain = 0.0f)
{
    FactoryBand b { T::Bell, f, staticGain, q };
    b.dyn = true; b.threshold = thr; b.range = range; b.attack = att; b.release = rel;
    return b;
}

const std::vector<FactoryPreset>& getFactoryPresets()
{
    static const std::vector<FactoryPreset> presets = {
        { "Init (Flat)", {}, 0.0f, 0 },

        { "Vocal Clarity", {
            band (T::LowCut,   90.0f,  0.0f, 0.7071f, S::dB24),
            band (T::Bell,    280.0f, -2.5f, 1.3f),
            band (T::Bell,   3200.0f,  2.0f, 1.0f),
            band (T::HighShelf, 12000.0f, 2.0f, 0.7071f) }, 0.0f, 0 },

        { "Vocal Warmth", {
            band (T::LowCut,   70.0f,  0.0f, 0.7071f, S::dB18),
            band (T::LowShelf, 180.0f, 2.0f, 0.7071f),
            band (T::Bell,    450.0f,  1.0f, 0.8f, S::dB24, PL::Stereo, SH::Proportional),
            band (T::Bell,   2600.0f, -1.2f, 1.4f),
            band (T::HighShelf, 10000.0f, -1.5f, 0.7071f) }, 0.0f, 0 },

        { "Vocal Presence", {
            band (T::LowCut,  100.0f,  0.0f, 0.7071f, S::dB24),
            band (T::Bell,    350.0f, -2.0f, 1.4f),
            band (T::Bell,   1200.0f,  1.0f, 1.0f),
            band (T::Bell,   4500.0f,  3.0f, 1.4f, S::dB24, PL::Stereo, SH::Proportional),
            band (T::HighShelf, 14000.0f, 1.0f, 0.7071f) }, 0.0f, 0 },

        { "Hyperpop Vocal", {
            band (T::LowCut,  160.0f,  0.0f, 0.7071f, S::dB36),
            band (T::Bell,    320.0f, -3.5f, 1.2f),
            band (T::Bell,   1000.0f, -1.5f, 1.0f),
            band (T::Bell,   2800.0f,  3.5f, 1.1f),
            dynBell (6500.0f, 3.0f, -28.0f, -5.0f, 1.0f, 60.0f),
            band (T::HighShelf, 13000.0f, 5.0f, 0.6f) }, -1.0f, 1 },

        { "Digicore Vocal", {
            band (T::LowCut,  190.0f,  0.0f, 0.7071f, S::dB48),
            band (T::Bell,    500.0f, -3.0f, 1.0f),
            band (T::Bell,   3500.0f,  4.0f, 0.9f),
            dynBell (7500.0f, 3.5f, -30.0f, -6.0f, 0.5f, 50.0f),
            band (T::HighShelf, 16000.0f, 6.0f, 0.6f),
            band (T::Bell,  26000.0f,  3.0f, 0.7f) }, -1.5f, 1 },

        { "Air Boost", {
            band (T::HighShelf, 15000.0f, 3.5f, 0.5f),
            band (T::Bell,  25000.0f,  2.5f, 0.5f) }, 0.0f, 1 },

        { "Sub Bass Control", {
            band (T::LowCut,   24.0f,  0.0f, 0.7071f, S::dB48),
            dynBell (50.0f, 1.4f, -18.0f, -4.0f, 15.0f, 200.0f),
            band (T::Bell,    110.0f, -1.5f, 1.2f),
            band (T::LowCut,  150.0f,  0.0f, 0.7071f, S::dB24, PL::Side) }, 0.0f, 0 },

        { "Kick Punch", {
            band (T::LowCut,   30.0f,  0.0f, 0.7071f, S::dB24),
            band (T::Bell,     60.0f,  3.0f, 1.2f),
            band (T::Bell,    350.0f, -4.0f, 1.6f),
            band (T::Bell,   3500.0f,  3.0f, 1.6f),
            band (T::HighCut, 16000.0f, 0.0f, 0.7071f, S::dB12) }, 0.0f, 0 },

        { "Snare Presence", {
            band (T::LowCut,   90.0f,  0.0f, 0.7071f, S::dB24),
            band (T::Bell,    200.0f,  2.0f, 1.4f),
            band (T::Bell,    900.0f, -2.5f, 2.0f),
            band (T::Bell,   5000.0f,  3.0f, 1.2f),
            band (T::HighShelf, 10000.0f, 2.0f, 0.7071f) }, 0.0f, 0 },

        { "Harshness Removal", {
            dynBell (2800.0f, 2.5f, -26.0f, -4.0f, 2.0f, 80.0f),
            dynBell (4300.0f, 3.0f, -28.0f, -5.0f, 2.0f, 80.0f),
            dynBell (7200.0f, 3.0f, -30.0f, -5.0f, 2.0f, 80.0f),
            dynBell (11000.0f, 2.0f, -32.0f, -3.0f, 2.0f, 80.0f) }, 0.0f, 0 },

        { "Mix Bus Clean", {
            band (T::LowCut,   25.0f,  0.0f, 0.7071f, S::dB24),
            band (T::LowShelf,  70.0f, 0.5f, 0.7071f),
            band (T::Bell,    300.0f, -1.0f, 0.8f),
            band (T::Bell,   2500.0f, -0.6f, 1.0f),
            band (T::HighShelf, 12000.0f, 1.0f, 0.7071f) }, 0.0f, 0 },

        { "Mastering Gentle", {
            band (T::LowCut,   18.0f,  0.0f, 0.7071f, S::dB12),
            band (T::LowShelf,  80.0f, 0.8f, 0.6f),
            band (T::Bell,    350.0f, -0.6f, 0.7f),
            band (T::Bell,   3000.0f,  0.4f, 0.6f),
            band (T::HighShelf, 11000.0f, 1.0f, 0.5f) }, 0.0f, 1 },

        { "Low End Tight", {
            band (T::LowCut,   30.0f,  0.0f, 0.7071f, S::dB36),
            band (T::Bell,     55.0f,  1.5f, 1.0f),
            dynBell (200.0f, 1.2f, -22.0f, -3.0f, 10.0f, 150.0f),
            band (T::LowCut,  120.0f,  0.0f, 0.7071f, S::dB24, PL::Side) }, 0.0f, 0 },

        { "Bright Master", {
            band (T::LowCut,   20.0f,  0.0f, 0.7071f, S::dB12),
            band (T::TiltShelf, 1000.0f, 1.5f, 0.5f),
            band (T::Bell,   3000.0f,  0.6f, 0.5f),
            band (T::HighShelf, 9000.0f, 1.5f, 0.6f),
            band (T::HighShelf, 8000.0f, 1.5f, 0.6f, S::dB24, PL::Side) }, -0.5f, 1 },
    };
    return presets;
}

//==============================================================================
PresetManager::PresetManager (StateManager& s) : state (s)
{
    refreshUserPresets();
}

juce::File PresetManager::getUserPresetFolder() const
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
               .getChildFile ("Seviatano EQ").getChildFile ("Presets");
}

void PresetManager::refreshUserPresets()
{
    userFiles.clear();
    auto dir = getUserPresetFolder();
    if (dir.isDirectory())
    {
        userFiles = dir.findChildFiles (juce::File::findFiles, false, juce::String ("*") + kExtension);
        userFiles.sort();
    }
}

int PresetManager::getNumFactoryPresets() const { return (int) getFactoryPresets().size(); }
int PresetManager::getNumPresets() const        { return getNumFactoryPresets() + userFiles.size(); }

juce::String PresetManager::getPresetName (int index) const
{
    if (isFactory (index))
        return getFactoryPresets()[(size_t) index].name;
    const int u = index - getNumFactoryPresets();
    return juce::isPositiveAndBelow (u, userFiles.size()) ? userFiles[u].getFileNameWithoutExtension() : juce::String();
}

int PresetManager::indexOf (const juce::String& name) const
{
    for (int i = 0; i < getNumPresets(); ++i)
        if (getPresetName (i) == name)
            return i;
    return -1;
}

juce::ValueTree PresetManager::buildFactorySnapshot (int factoryIndex) const
{
    auto snap = state.defaultParams();
    const auto& fp = getFactoryPresets()[(size_t) factoryIndex];

    snap.setProperty (ID::outGain, fp.outGain, nullptr);
    snap.setProperty (ID::oversampling, fp.oversampling, nullptr);

    for (size_t i = 0; i < fp.bands.size() && (int) i < sev::kMaxBands; ++i)
    {
        const auto& b = fp.bands[i];
        const int bi = (int) i;
        auto set = [&] (BP w, float v) { snap.setProperty (bandParamID (bi, w), v, nullptr); };
        set (BP::On, 1.0f);
        set (BP::Type, (float) (int) b.type);
        set (BP::Freq, b.freq);
        set (BP::Gain, b.gain);
        set (BP::Q, b.q);
        set (BP::Slope, (float) (int) b.slope);
        set (BP::Shape, (float) (int) b.shape);
        set (BP::Place, (float) (int) b.place);
        set (BP::Dyn, b.dyn ? 1.0f : 0.0f);
        set (BP::Threshold, b.threshold);
        set (BP::Range, b.range);
        set (BP::Attack, b.attack);
        set (BP::Release, b.release);
    }
    return snap;
}

bool PresetManager::loadPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPresets()))
        return false;

    juce::ValueTree snap;
    if (isFactory (index))
    {
        snap = buildFactorySnapshot (index);
    }
    else
    {
        const auto file = userFiles[index - getNumFactoryPresets()];
        if (auto xml = juce::XmlDocument::parse (file))
            snap = juce::ValueTree::fromXml (*xml);
        if (! snap.isValid() || snap.getType().toString() != "PARAMS")
            return false;
    }

    state.applyParams (snap, "Preset: " + getPresetName (index));
    currentIndex = index;
    currentName = getPresetName (index);
    return true;
}

bool PresetManager::loadNext()
{
    const int n = getNumPresets();
    return n > 0 && loadPreset ((currentIndex + 1 + n) % n);
}

bool PresetManager::loadPrevious()
{
    const int n = getNumPresets();
    return n > 0 && loadPreset ((currentIndex - 1 + n) % n);
}

bool PresetManager::saveUserPreset (const juce::String& rawName)
{
    const auto name = juce::File::createLegalFileName (rawName.trim());
    if (name.isEmpty())
        return false;

    auto dir = getUserPresetFolder();
    if (! dir.isDirectory() && ! dir.createDirectory())
        return false;

    auto snap = state.captureParams();
    snap.removeProperty (ID::bypass, nullptr);
    auto xml = snap.createXml();
    if (xml == nullptr || ! xml->writeTo (dir.getChildFile (name + kExtension)))
        return false;

    refreshUserPresets();
    currentName = name;
    currentIndex = indexOf (name);
    return true;
}

bool PresetManager::deleteUserPreset (int index)
{
    if (isFactory (index) || ! juce::isPositiveAndBelow (index, getNumPresets()))
        return false;
    const bool ok = userFiles[index - getNumFactoryPresets()].deleteFile();
    refreshUserPresets();
    if (ok && index == currentIndex)
    {
        currentIndex = -1;          // the sound is unchanged, it just has no preset name any more
        currentName = {};
    }
    else
    {
        currentIndex = indexOf (currentName);
    }
    return ok;
}

} // namespace sevp
