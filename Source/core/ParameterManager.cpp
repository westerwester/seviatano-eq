/*
  ==============================================================================
    SEVIATANO EQ - ParameterManager.cpp
  ==============================================================================
*/
#include "ParameterManager.h"

namespace sevp
{
using sev::FilterType;

//==============================================================================
juce::String bandParamSuffix (BP which)
{
    static const char* names[kNumBandParams] = {
        "on", "type", "freq", "gain", "q", "slope", "shape", "place", "byp", "solo", "mute",
        "dyn", "thr", "att", "rel", "range", "sc"
    };
    return names[(int) which];
}

juce::String bandParamID (int band, BP which)
{
    return "b" + juce::String (band + 1) + "_" + bandParamSuffix (which);
}

juce::StringArray filterTypeNames()
{
    return { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch",
             "Band Pass", "Tilt Shelf", "High Pass", "Low Pass", "All Pass" };
}

juce::StringArray slopeNames()       { return { "6 dB/oct", "12 dB/oct", "18 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct", "72 dB/oct", "96 dB/oct" }; }
juce::StringArray shapeNames()       { return { "Clean", "Proportional Q" }; }
juce::StringArray placementNames()   { return { "Stereo", "Left", "Right", "Mid", "Side" }; }
juce::StringArray oversamplingNames(){ return { "Off", "2x", "4x", "8x" }; }
juce::StringArray phaseNames()       { return { "Normal", "Invert L", "Invert R", "Invert L+R" }; }

juce::String formatFrequency (double hz, bool withUnit)
{
    if (hz >= 1000.0)
    {
        const double k = hz / 1000.0;
        return juce::String (k, k >= 10.0 ? 1 : 2) + (withUnit ? " kHz" : "k");
    }
    return (hz < 100.0 ? juce::String (hz, 1) : juce::String (juce::roundToInt (hz))) + (withUnit ? " Hz" : "");
}

juce::String formatGain (double db)
{
    const double r = std::round (db * 10.0) / 10.0;          // avoid "-0.0 dB"
    return (r > 0.0 ? "+" : "") + juce::String (std::abs (r) < 1.0e-9 ? 0.0 : r, 1) + " dB";
}

static float parseFrequency (const juce::String& text)
{
    auto t = text.trim().toLowerCase();
    const bool kilo = t.containsChar ('k');
    const double v = t.retainCharacters ("0123456789.,-").replaceCharacter (',', '.').getDoubleValue();
    return (float) (kilo ? v * 1000.0 : v);
}

static float parseNumber (const juce::String& text)
{
    return (float) text.trim().retainCharacters ("0123456789.,-+").replaceCharacter (',', '.').getDoubleValue();
}

sev::BandSettings defaultBandSettings (int band)
{
    sev::BandSettings s;
    s.enabled = false;
    s.p.type = FilterType::Bell;
    s.p.freq = 40.0 * std::pow (16000.0 / 40.0, band / (double) (sev::kMaxBands - 1));
    s.p.gainDb = 0.0;
    s.p.q = 1.0;
    s.p.slope = sev::Slope::dB24;
    s.p.shape = sev::BellShape::Clean;
    s.placement = sev::Placement::Stereo;
    s.dynOn = false;
    s.useSidechain = false;
    s.thresholdDb = -24.0;
    s.attackMs = 10.0;
    s.releaseMs = 150.0;
    s.rangeDb = -6.0;
    return s;
}

//==============================================================================
static juce::NormalisableRange<float> logRange (float minV, float maxV)
{
    return { minV, maxV,
             [] (float start, float end, float norm)  { return start * std::pow (end / start, norm); },
             [] (float start, float end, float value) { return std::log (value / start) / std::log (end / start); },
             [] (float start, float end, float value) { return juce::jlimit (start, end, value); } };
}

juce::AudioProcessorValueTreeState::ParameterLayout ParameterManager::createLayout()
{
    using APF = juce::AudioParameterFloat;
    using APB = juce::AudioParameterBool;
    using APC = juce::AudioParameterChoice;

    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto dbAttr = juce::AudioParameterFloatAttributes()
                      .withLabel ("dB")
                      .withStringFromValueFunction ([] (float v, int) { return formatGain (v); })
                      .withValueFromStringFunction ([] (const juce::String& t) { return parseNumber (t); });

    auto global = std::make_unique<juce::AudioProcessorParameterGroup> ("global", "Global", "|");
    global->addChild (std::make_unique<APF> (juce::ParameterID { ID::inGain, 1 }, "Input Gain",
                                             juce::NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f, dbAttr));
    global->addChild (std::make_unique<APF> (juce::ParameterID { ID::outGain, 1 }, "Output Gain",
                                             juce::NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f, dbAttr));
    global->addChild (std::make_unique<APB> (juce::ParameterID { ID::bypass, 1 }, "Bypass", false));
    global->addChild (std::make_unique<APC> (juce::ParameterID { ID::oversampling, 1 }, "Oversampling", oversamplingNames(), 0));
    global->addChild (std::make_unique<APB> (juce::ParameterID { ID::autoGain, 1 }, "Auto Gain", false));
    global->addChild (std::make_unique<APB> (juce::ParameterID { ID::gainMatch, 1 }, "Gain Match", false));
    global->addChild (std::make_unique<APC> (juce::ParameterID { ID::phaseInvert, 1 }, "Phase Invert", phaseNames(), 0));
    layout.add (std::move (global));

    for (int b = 0; b < sev::kMaxBands; ++b)
    {
        const auto d = defaultBandSettings (b);
        const juce::String pre = "Band " + juce::String (b + 1) + " ";
        auto id = [b] (BP w) { return juce::ParameterID { bandParamID (b, w), 1 }; };

        auto group = std::make_unique<juce::AudioProcessorParameterGroup> ("band" + juce::String (b + 1), "Band " + juce::String (b + 1), "|");

        group->addChild (std::make_unique<APB> (id (BP::On), pre + "On", d.enabled));
        group->addChild (std::make_unique<APC> (id (BP::Type), pre + "Type", filterTypeNames(), (int) d.p.type));
        group->addChild (std::make_unique<APF> (id (BP::Freq), pre + "Frequency", logRange ((float) sev::kMinFreq, (float) sev::kMaxFreq), (float) d.p.freq,
                         juce::AudioParameterFloatAttributes().withLabel ("Hz")
                             .withStringFromValueFunction ([] (float v, int) { return formatFrequency (v); })
                             .withValueFromStringFunction ([] (const juce::String& t) { return parseFrequency (t); })));
        group->addChild (std::make_unique<APF> (id (BP::Gain), pre + "Gain",
                         juce::NormalisableRange<float> ((float) sev::kMinGainDb, (float) sev::kMaxGainDb, 0.01f), (float) d.p.gainDb, dbAttr));
        group->addChild (std::make_unique<APF> (id (BP::Q), pre + "Q", logRange ((float) sev::kMinQ, (float) sev::kMaxQ), (float) d.p.q,
                         juce::AudioParameterFloatAttributes()
                             .withStringFromValueFunction ([] (float v, int) { return juce::String (v, v < 1.0f ? 3 : 2); })
                             .withValueFromStringFunction ([] (const juce::String& t) { return parseNumber (t); })));
        group->addChild (std::make_unique<APC> (id (BP::Slope), pre + "Slope", slopeNames(), (int) d.p.slope));
        group->addChild (std::make_unique<APC> (id (BP::Shape), pre + "Shape", shapeNames(), (int) d.p.shape));
        group->addChild (std::make_unique<APC> (id (BP::Place), pre + "Placement", placementNames(), (int) d.placement));
        group->addChild (std::make_unique<APB> (id (BP::Bypass), pre + "Bypass", false));
        group->addChild (std::make_unique<APB> (id (BP::Solo), pre + "Solo", false));
        group->addChild (std::make_unique<APB> (id (BP::Mute), pre + "Mute", false));
        group->addChild (std::make_unique<APB> (id (BP::Dyn), pre + "Dynamic", d.dynOn));
        group->addChild (std::make_unique<APF> (id (BP::Threshold), pre + "Threshold",
                         juce::NormalisableRange<float> (-80.0f, 0.0f, 0.1f), (float) d.thresholdDb, dbAttr));
        group->addChild (std::make_unique<APF> (id (BP::Attack), pre + "Attack", logRange (0.1f, 500.0f), (float) d.attackMs,
                         juce::AudioParameterFloatAttributes().withLabel ("ms")
                             .withStringFromValueFunction ([] (float v, int) { return (v < 10.0f ? juce::String (v, 1) : juce::String (juce::roundToInt (v))) + " ms"; })
                             .withValueFromStringFunction ([] (const juce::String& t) { return parseNumber (t); })));
        group->addChild (std::make_unique<APF> (id (BP::Release), pre + "Release", logRange (5.0f, 5000.0f), (float) d.releaseMs,
                         juce::AudioParameterFloatAttributes().withLabel ("ms")
                             .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " ms"; })
                             .withValueFromStringFunction ([] (const juce::String& t) { return parseNumber (t); })));
        group->addChild (std::make_unique<APF> (id (BP::Range), pre + "Dynamic Range",
                         juce::NormalisableRange<float> (-30.0f, 30.0f, 0.01f), (float) d.rangeDb, dbAttr));
        group->addChild (std::make_unique<APB> (id (BP::Sidechain), pre + "External Sidechain", false));

        layout.add (std::move (group));
    }

    return layout;
}

//==============================================================================
ParameterManager::ParameterManager (juce::AudioProcessorValueTreeState& state) : apvts (state)
{
    for (int b = 0; b < sev::kMaxBands; ++b)
        for (int w = 0; w < kNumBandParams; ++w)
        {
            const auto pid = bandParamID (b, (BP) w);
            bands[(size_t) b].raw[(size_t) w]   = apvts.getRawParameterValue (pid);
            bands[(size_t) b].param[(size_t) w] = apvts.getParameter (pid);
            jassert (bands[(size_t) b].raw[(size_t) w] != nullptr && bands[(size_t) b].param[(size_t) w] != nullptr);
        }

    globals.inGain       = apvts.getRawParameterValue (ID::inGain);
    globals.outGain      = apvts.getRawParameterValue (ID::outGain);
    globals.bypass       = apvts.getRawParameterValue (ID::bypass);
    globals.oversampling = apvts.getRawParameterValue (ID::oversampling);
    globals.autoGain     = apvts.getRawParameterValue (ID::autoGain);
    globals.gainMatch    = apvts.getRawParameterValue (ID::gainMatch);
    globals.phase        = apvts.getRawParameterValue (ID::phaseInvert);
}

sev::BandSettings ParameterManager::readBand (int band) const noexcept
{
    const auto& r = bands[(size_t) band].raw;
    auto get  = [&r] (BP w) { return r[(size_t) w]->load (std::memory_order_relaxed); };
    auto flag = [&] (BP w)  { return get (w) > 0.5f; };
    auto idx  = [&] (BP w, int maxIdx) { return juce::jlimit (0, maxIdx, juce::roundToInt (get (w))); };

    sev::BandSettings s;
    s.enabled      = flag (BP::On);
    s.p.type       = (sev::FilterType) idx (BP::Type, sev::kNumFilterTypes - 1);
    s.p.freq       = get (BP::Freq);
    s.p.gainDb     = get (BP::Gain);
    s.p.q          = get (BP::Q);
    s.p.slope      = (sev::Slope) idx (BP::Slope, sev::kNumSlopes - 1);
    s.p.shape      = (sev::BellShape) idx (BP::Shape, sev::kNumBellShapes - 1);
    s.placement    = (sev::Placement) idx (BP::Place, sev::kNumPlacements - 1);
    s.bypass       = flag (BP::Bypass);
    s.solo         = flag (BP::Solo);
    s.mute         = flag (BP::Mute);
    s.dynOn        = flag (BP::Dyn);
    s.thresholdDb  = get (BP::Threshold);
    s.attackMs     = get (BP::Attack);
    s.releaseMs    = get (BP::Release);
    s.rangeDb      = get (BP::Range);
    s.useSidechain = flag (BP::Sidechain);
    return s;
}

juce::RangedAudioParameter* ParameterManager::bandParam (int band, BP which) const noexcept
{
    if (band < 0 || band >= sev::kMaxBands)
        return nullptr;
    return bands[(size_t) band].param[(size_t) which];
}

juce::RangedAudioParameter* ParameterManager::globalParam (const char* id) const noexcept
{
    return apvts.getParameter (id);
}

void ParameterManager::setBand (int band, BP which, float plainValue, bool asGesture)
{
    if (auto* p = bandParam (band, which))
    {
        const float norm = p->convertTo0to1 (p->getNormalisableRange().snapToLegalValue (plainValue));
        if (asGesture) p->beginChangeGesture();
        p->setValueNotifyingHost (norm);
        if (asGesture) p->endChangeGesture();
    }
}

void ParameterManager::writeBand (int band, const sev::BandSettings& s)
{
    setBand (band, BP::Type,      (float) (int) s.p.type);
    setBand (band, BP::Freq,      (float) s.p.freq);
    setBand (band, BP::Gain,      (float) s.p.gainDb);
    setBand (band, BP::Q,         (float) s.p.q);
    setBand (band, BP::Slope,     (float) (int) s.p.slope);
    setBand (band, BP::Shape,     (float) (int) s.p.shape);
    setBand (band, BP::Place,     (float) (int) s.placement);
    setBand (band, BP::Bypass,    s.bypass ? 1.0f : 0.0f);
    setBand (band, BP::Solo,      s.solo ? 1.0f : 0.0f);
    setBand (band, BP::Mute,      s.mute ? 1.0f : 0.0f);
    setBand (band, BP::Dyn,       s.dynOn ? 1.0f : 0.0f);
    setBand (band, BP::Threshold, (float) s.thresholdDb);
    setBand (band, BP::Attack,    (float) s.attackMs);
    setBand (band, BP::Release,   (float) s.releaseMs);
    setBand (band, BP::Range,     (float) s.rangeDb);
    setBand (band, BP::Sidechain, s.useSidechain ? 1.0f : 0.0f);
    setBand (band, BP::On,        s.enabled ? 1.0f : 0.0f);   // last: band appears fully configured
}

void ParameterManager::resetBand (int band)
{
    auto s = readBand (band);
    const auto d = defaultBandSettings (band);
    s.p.gainDb = 0.0;
    s.p.q = sev::typeUsesSlope (s.p.type) ? 0.7071 : d.p.q;
    s.p.slope = d.p.slope;
    s.p.shape = d.p.shape;
    s.bypass = s.solo = s.mute = false;
    s.dynOn = false;
    s.useSidechain = false;
    s.thresholdDb = d.thresholdDb;
    s.attackMs = d.attackMs;
    s.releaseMs = d.releaseMs;
    s.rangeDb = d.rangeDb;
    writeBand (band, s);
}

int ParameterManager::findFreeBand() const noexcept
{
    for (int b = 0; b < sev::kMaxBands; ++b)
        if (bands[(size_t) b].raw[(size_t) BP::On]->load() < 0.5f)
            return b;
    return -1;
}

} // namespace sevp
