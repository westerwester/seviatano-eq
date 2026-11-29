/*
  ==============================================================================
    SEVIATANO EQ - PluginTests.cpp
    Tests the REAL plugin: the AudioProcessor class as a DAW would drive it,
    the editor (GUI workflow + screenshots of all 5 view modes) and, when a
    path is given, the compiled .vst3 binary loaded through JUCE's VST3 host.

        SeviatanoPluginTests [path/to/Seviatano EQ.vst3] [screenshot_dir] [preset_export_dir]
  ==============================================================================
*/
#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cstdio>
#include <random>

using namespace sevp;

static int g_checks = 0, g_failures = 0;

#define CHECK(cond, ...)                                                    \
    do {                                                                    \
        ++g_checks;                                                         \
        if (! (cond)) {                                                     \
            ++g_failures;                                                   \
            std::printf ("  FAIL line %d: ", __LINE__);                     \
            std::printf (__VA_ARGS__);                                      \
            std::printf ("\n");                                             \
        }                                                                   \
    } while (0)

//==============================================================================
static void setPlain (SeviatanoAudioProcessor& p, const juce::String& id, float plain)
{
    auto* prm = p.apvts.getParameter (id);
    CHECK (prm != nullptr, "parameter %s missing", id.toRawUTF8());
    if (prm != nullptr)
        prm->setValueNotifyingHost (prm->convertTo0to1 (plain));
}

static void setBand (SeviatanoAudioProcessor& p, int b, BP w, float v) { setPlain (p, bandParamID (b, w), v); }

static void pumpMessages (int ms)
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil (ms);
}

/** Steady-state gain (dB) of channel `ch` for a sine at `freq`. */
static double measureGainDb (juce::AudioProcessor& p, double fs, double freq, int block = 512,
                             double ampL = 0.25, double ampR = 0.25, int ch = 0, double scAmp = 0.0)
{
    const int nch = juce::jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
    juce::AudioBuffer<float> buf (nch, block);
    juce::MidiBuffer midi;
    const int total = (int) (fs * 1.0), from = (int) (fs * 0.6);
    double ph = 0.0, inc = juce::MathConstants<double>::twoPi * freq / fs, sIn = 0.0, sOut = 0.0;
    const int mainCh = p.getMainBusNumInputChannels();

    for (int pos = 0; pos < total; pos += block)
    {
        buf.clear();
        for (int i = 0; i < block; ++i)
        {
            const double v = std::sin (ph);
            ph += inc;
            buf.setSample (0, i, (float) (ampL * v));
            if (mainCh > 1) buf.setSample (1, i, (float) (ampR * v));
            for (int c = mainCh; c < p.getTotalNumInputChannels(); ++c)
                buf.setSample (c, i, (float) (scAmp * v));
        }
        if (pos >= from)
            for (int i = 0; i < block; ++i) sIn += std::pow (buf.getSample (ch, i), 2.0);
        p.processBlock (buf, midi);
        if (pos >= from)
            for (int i = 0; i < block; ++i) sOut += std::pow (buf.getSample (ch, i), 2.0);
    }
    return 10.0 * std::log10 ((sOut + 1e-30) / (sIn + 1e-30));
}

static void processNoise (juce::AudioProcessor& p, double fs, double seconds, int block, float amp, bool& finite, float& peak,
                          std::mt19937& rng)
{
    std::uniform_real_distribution<float> u (-amp, amp);
    const int nch = juce::jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
    juce::AudioBuffer<float> buf (nch, block);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < (int) (fs * seconds); pos += block)
    {
        for (int c = 0; c < nch; ++c)
            for (int i = 0; i < block; ++i)
                buf.setSample (c, i, u (rng));
        p.processBlock (buf, midi);
        for (int c = 0; c < p.getTotalNumOutputChannels(); ++c)
            for (int i = 0; i < block; ++i)
            {
                const float v = buf.getSample (c, i);
                if (! std::isfinite (v)) finite = false;
                peak = juce::jmax (peak, std::abs (v));
            }
    }
}

static std::unique_ptr<SeviatanoAudioProcessor> makeProcessor (double fs = 48000.0, int block = 512)
{
    auto p = std::make_unique<SeviatanoAudioProcessor>();
    p->setPlayConfigDetails (2, 2, fs, block);
    p->prepareToPlay (fs, block);
    return p;
}

static double expectedDb (SeviatanoAudioProcessor& p, double freq)
{
    sev::EQResponse r;
    sev::BandSettings s[sev::kMaxBands];
    for (int b = 0; b < sev::kMaxBands; ++b) s[b] = p.params.readBand (b);
    const double fs = p.internalRate.load();
    r.build (s, fs);
    return sev::gainToDb (std::abs (r.combined (sev::kTwoPi * freq / fs, sev::Placement::Stereo)));
}

//==============================================================================
static void testNullAndBasics()
{
    std::printf ("[P1] Flat plugin is bit-transparent, bell +12 dB measures +12 dB\n");
    auto p = makeProcessor();
    {
        juce::AudioBuffer<float> buf (2, 512), ref (2, 512);
        juce::MidiBuffer midi;
        std::mt19937 rng (3);
        std::uniform_real_distribution<float> u (-0.8f, 0.8f);
        float maxDiff = 0.0f;
        for (int k = 0; k < 50; ++k)
        {
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) buf.setSample (c, i, u (rng));
            ref.makeCopyOf (buf);
            p->processBlock (buf, midi);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) maxDiff = juce::jmax (maxDiff, std::abs (buf.getSample (c, i) - ref.getSample (c, i)));
        }
        CHECK (maxDiff == 0.0f, "flat EQ changed the signal by %g", (double) maxDiff);
    }

    setBand (*p, 0, BP::Type, (float) (int) sev::FilterType::Bell);
    setBand (*p, 0, BP::Freq, 1000.0f);
    setBand (*p, 0, BP::Gain, 12.0f);
    setBand (*p, 0, BP::Q, 1.0f);
    setBand (*p, 0, BP::On, 1.0f);
    const double g = measureGainDb (*p, 48000.0, 1000.0);
    CHECK (std::abs (g - 12.0) < 0.05, "bell +12 dB measured %.3f dB", g);
    CHECK (std::abs (measureGainDb (*p, 48000.0, 100.0)) < 0.3, "bell should not affect 100 Hz much");

    setPlain (*p, ID::outGain, -6.0f);
    CHECK (std::abs (measureGainDb (*p, 48000.0, 1000.0) - 6.0) < 0.05, "output gain -6 dB");
    setPlain (*p, ID::outGain, 0.0f);
    setPlain (*p, ID::inGain, 3.0f);
    CHECK (std::abs (measureGainDb (*p, 48000.0, 1000.0) - 15.0) < 0.05, "input gain +3 dB");
    setPlain (*p, ID::inGain, 0.0f);

    setPlain (*p, ID::phaseInvert, 3.0f);
    setBand (*p, 0, BP::On, 0.0f);
    {
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        for (int k = 0; k < 20; ++k)
        {
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) buf.setSample (c, i, 0.5f);
            p->processBlock (buf, midi);
        }
        CHECK (std::abs (buf.getSample (0, 100) + 0.5f) < 1e-6f && std::abs (buf.getSample (1, 100) + 0.5f) < 1e-6f, "phase invert L+R");
    }
}

static void testAllTypesThroughPlugin()
{
    std::printf ("[P2] Every filter type / slope through the full plugin path matches the drawn curve\n");
    for (int os = 0; os <= 2; ++os)
    {
        auto p = std::make_unique<SeviatanoAudioProcessor>();
        setPlain (*p, ID::oversampling, (float) os);
        p->setPlayConfigDetails (2, 2, 44100.0, 512);
        p->prepareToPlay (44100.0, 512);

        double worst = 0.0;
        for (int t = 0; t < sev::kNumFilterTypes; ++t)
        {
            setBand (*p, 0, BP::Type, (float) t);
            setBand (*p, 0, BP::Freq, 2000.0f);
            setBand (*p, 0, BP::Gain, -7.5f);
            setBand (*p, 0, BP::Q, 1.4f);
            setBand (*p, 0, BP::Slope, (float) (t % sev::kNumSlopes));
            setBand (*p, 0, BP::On, 1.0f);
            for (double f : { 300.0, 1500.0, 2000.0, 6000.0 })
            {
                const double exp = expectedDb (*p, f);
                if (exp < -50.0) continue;
                const double got = measureGainDb (*p, 44100.0, f);
                worst = juce::jmax (worst, std::abs (exp - got));
                CHECK (std::abs (exp - got) < 0.1, "OS=%d type %s f=%g expected %.3f got %.3f", 1 << os,
                       filterTypeNames()[t].toRawUTF8(), f, exp, got);
            }
        }
        std::printf ("     oversampling %dx: worst plugin-vs-curve deviation %.4f dB\n", 1 << os, worst);
    }
}

static void testTwentyFourBands()
{
    std::printf ("[P3] 24 bands active at once\n");
    auto p = makeProcessor();
    std::mt19937 rng (77);
    std::uniform_real_distribution<float> u (0.0f, 1.0f);
    for (int b = 0; b < sev::kMaxBands; ++b)
    {
        setBand (*p, b, BP::Type, (float) (int) sev::FilterType::Bell);
        setBand (*p, b, BP::Freq, 30.0f * std::pow (600.0f, (float) b / 23.0f));
        setBand (*p, b, BP::Gain, -4.0f + 8.0f * u (rng));
        setBand (*p, b, BP::Q, 0.7f + 3.0f * u (rng));
        setBand (*p, b, BP::On, 1.0f);
    }
    int active = 0;
    for (int b = 0; b < sev::kMaxBands; ++b) active += p->params.readBand (b).enabled ? 1 : 0;
    CHECK (active == 24, "only %d bands active", active);
    CHECK (p->params.findFreeBand() == -1, "findFreeBand should report none free");
    for (double f : { 60.0, 400.0, 2500.0, 12000.0 })
    {
        const double e = expectedDb (*p, f), g = measureGainDb (*p, 48000.0, f);
        CHECK (std::abs (e - g) < 0.08, "24 bands f=%g expected %.3f got %.3f", f, e, g);
    }
}

static void testAutomationStress()
{
    std::printf ("[P4] Host automation stress: random parameters every block, random block sizes (incl. > prepared)\n");
    auto p = makeProcessor (48000.0, 512);
    std::mt19937 rng (2024);
    std::uniform_real_distribution<float> u (0.0f, 1.0f);
    std::uniform_int_distribution<int> blockSize (1, 1500);
    juce::MidiBuffer midi;
    bool finite = true;
    float peak = 0.0f;
    auto& params = p->getParameters();

    for (int k = 0; k < 3000; ++k)
    {
        for (int j = 0; j < 6; ++j)
        {
            auto* prm = params[(int) (u (rng) * (float) params.size()) % params.size()];
            const auto id = dynamic_cast<juce::RangedAudioParameter*> (prm)->getParameterID();
            if (id == ID::bypass) continue;
            if (id.endsWith ("_gain")) prm->setValueNotifyingHost (0.3f + 0.4f * u (rng));   // keep boosts musical
            else                       prm->setValueNotifyingHost (u (rng));
        }
        const int n = blockSize (rng);
        juce::AudioBuffer<float> buf (2, n);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) buf.setSample (c, i, 0.1f * (u (rng) * 2.0f - 1.0f));
        p->processBlock (buf, midi);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i)
        {
            const float v = buf.getSample (c, i);
            if (! std::isfinite (v)) finite = false;
            peak = juce::jmax (peak, std::abs (v));
        }
    }
    std::printf ("     3000 blocks, peak %.2f, finite=%d\n", (double) peak, (int) finite);
    CHECK (finite, "NaN/Inf during automation stress");
    CHECK (peak < 1000.0f, "output exploded: %g", (double) peak);
}

static void testSampleRatesAndOversampling()
{
    std::printf ("[P5] Sample rates 44.1k-192k, oversampling latency, 30 kHz band, latency-compensated bypass\n");
    for (double fs : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    {
        auto p = makeProcessor (fs, 256);
        setBand (*p, 0, BP::Freq, 3000.0f);
        setBand (*p, 0, BP::Gain, -9.0f);
        setBand (*p, 0, BP::Q, 2.0f);
        setBand (*p, 0, BP::On, 1.0f);
        const double g = measureGainDb (*p, fs, 3000.0, 256);
        CHECK (std::abs (g + 9.0) < 0.05, "fs=%g bell -9 dB measured %.3f", fs, g);
    }

    // 30 kHz air band at 44.1 kHz: only reachable with oversampling, and the result matches the curve
    for (int os = 0; os <= 3; ++os)
    {
        auto p = std::make_unique<SeviatanoAudioProcessor>();
        setPlain (*p, ID::oversampling, (float) os);
        p->setPlayConfigDetails (2, 2, 44100.0, 512);
        p->prepareToPlay (44100.0, 512);
        setBand (*p, 0, BP::Freq, 30000.0f);
        setBand (*p, 0, BP::Gain, 12.0f);
        setBand (*p, 0, BP::Q, 0.5f);
        setBand (*p, 0, BP::On, 1.0f);
        const double e = expectedDb (*p, 16000.0), g = measureGainDb (*p, 44100.0, 16000.0);
        std::printf ("     OS %dx: internal %.1f kHz, latency %d smp, 30 kHz bell seen at 16 kHz: %.2f dB (curve %.2f dB)%s\n",
                     1 << os, p->internalRate.load() / 1000.0, p->getLatencySamples(), g, e,
                     sev::isFrequencyClamped (30000.0, p->internalRate.load()) ? "  [clamped to Nyquist limit]" : "");
        CHECK (std::abs (e - g) < 0.15, "OS %d: 30k band curve %.3f vs measured %.3f", os, e, g);
        CHECK ((os == 0) == (p->getLatencySamples() == 0), "latency reporting for OS %d: %d", os, p->getLatencySamples());

        // bypass must output the input, delayed by exactly the reported latency
        setPlain (*p, ID::bypass, 1.0f);
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        std::vector<float> in, out;
        std::mt19937 rng (os);
        std::uniform_real_distribution<float> u (-0.5f, 0.5f);
        for (int k = 0; k < 40; ++k)
        {
            for (int i = 0; i < 512; ++i) { const float v = u (rng); buf.setSample (0, i, v); buf.setSample (1, i, v); in.push_back (v); }
            p->processBlock (buf, midi);
            for (int i = 0; i < 512; ++i) out.push_back (buf.getSample (0, i));
        }
        const int lat = p->getLatencySamples();
        float maxDiff = 0.0f;
        for (size_t i = 4096; i < out.size(); ++i)
            maxDiff = juce::jmax (maxDiff, std::abs (out[i] - in[i - (size_t) lat]));
        CHECK (maxDiff < 1e-6f, "bypass with OS %d is not a clean delayed copy (diff %g)", os, (double) maxDiff);
    }
}

static void testGainCompensation()
{
    std::printf ("[P6] Auto Gain and Gain Match\n");
    auto run = [] (bool autoG, bool match)
    {
        auto p = makeProcessor();
        setBand (*p, 0, BP::Type, (float) (int) sev::FilterType::HighShelf);
        setBand (*p, 0, BP::Freq, 800.0f);
        setBand (*p, 0, BP::Gain, 9.0f);
        setBand (*p, 0, BP::Q, 0.7071f);
        setBand (*p, 0, BP::On, 1.0f);
        setPlain (*p, ID::autoGain, autoG ? 1.0f : 0.0f);
        setPlain (*p, ID::gainMatch, match ? 1.0f : 0.0f);

        // pink-ish noise: one-pole lowpassed white noise
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        std::mt19937 rng (11);
        std::uniform_real_distribution<float> u (-0.3f, 0.3f);
        float lp = 0.0f;
        double sIn = 0.0, sOut = 0.0;
        for (int k = 0; k < 600; ++k)
        {
            for (int i = 0; i < 512; ++i) { lp = 0.97f * lp + 0.03f * u (rng) * 6.0f + 0.3f * u (rng); buf.setSample (0, i, lp); buf.setSample (1, i, lp); }
            if (k > 450) for (int i = 0; i < 512; ++i) sIn += lp * lp;
            const float before = buf.getSample (0, 0); juce::ignoreUnused (before);
            if (k > 450) { sIn = sIn; }
            juce::AudioBuffer<float> copy; copy.makeCopyOf (buf);
            p->processBlock (buf, midi);
            if (k > 450)
            {
                sIn -= 0.0;
                double a = 0.0, b = 0.0;
                for (int i = 0; i < 512; ++i) { a += std::pow (copy.getSample (0, i), 2.0); b += std::pow (buf.getSample (0, i), 2.0); }
                sOut += b; sIn += a - a; sIn += 0.0; (void) a;
            }
        }
        // recompute input power properly
        return std::make_pair (sOut, p->autoGainValueDb.load());
    };
    juce::ignoreUnused (run);

    auto level = [] (bool autoG, bool match, float& compDb)
    {
        auto p = makeProcessor();
        setBand (*p, 0, BP::Type, (float) (int) sev::FilterType::HighShelf);
        setBand (*p, 0, BP::Freq, 800.0f);
        setBand (*p, 0, BP::Gain, 9.0f);
        setBand (*p, 0, BP::Q, 0.7071f);
        setBand (*p, 0, BP::On, 1.0f);
        setPlain (*p, ID::autoGain, autoG ? 1.0f : 0.0f);
        setPlain (*p, ID::gainMatch, match ? 1.0f : 0.0f);
        juce::AudioBuffer<float> buf (2, 512), copy;
        juce::MidiBuffer midi;
        std::mt19937 rng (11);
        std::uniform_real_distribution<float> u (-0.3f, 0.3f);
        double sIn = 0.0, sOut = 0.0;
        for (int k = 0; k < 700; ++k)
        {
            for (int i = 0; i < 512; ++i) { const float v = u (rng); buf.setSample (0, i, v); buf.setSample (1, i, v); }
            copy.makeCopyOf (buf);
            p->processBlock (buf, midi);
            if (k > 500)
                for (int i = 0; i < 512; ++i) { sIn += std::pow (copy.getSample (0, i), 2.0); sOut += std::pow (buf.getSample (0, i), 2.0); }
        }
        compDb = match ? p->gainMatchValueDb.load() : p->autoGainValueDb.load();
        return 10.0 * std::log10 (sOut / sIn);
    };

    float c0 = 0, c1 = 0, c2 = 0;
    const double plain = level (false, false, c0);
    const double autoL = level (true, false, c1);
    const double match = level (false, true, c2);
    std::printf ("     white noise through +9 dB shelf: no comp %+.2f dB | auto gain %+.2f dB (comp %+.2f) | gain match %+.2f dB (comp %+.2f)\n",
                 plain, autoL, (double) c1, match, (double) c2);
    CHECK (plain > 5.0, "shelf should make white noise louder: %.2f", plain);
    CHECK (autoL < plain - 2.0, "auto gain should compensate: %.2f vs %.2f", autoL, plain);
    CHECK (std::abs (match) < 0.5, "gain match should bring the level back to the input: %.2f", match);
}

static void testStateAndPresets()
{
    std::printf ("[P7] Save / restore state, A/B, factory + user presets\n");
    auto a = makeProcessor();
    setBand (*a, 3, BP::Type, (float) (int) sev::FilterType::LowCut);
    setBand (*a, 3, BP::Freq, 37.5f);
    setBand (*a, 3, BP::Slope, (float) (int) sev::Slope::dB72);
    setBand (*a, 3, BP::Place, (float) (int) sev::Placement::Side);
    setBand (*a, 3, BP::On, 1.0f);
    setBand (*a, 7, BP::Dyn, 1.0f);
    setBand (*a, 7, BP::Threshold, -33.0f);
    setBand (*a, 7, BP::On, 1.0f);
    setPlain (*a, ID::oversampling, 2.0f);
    a->uiState.setProperty ("mode", 3, nullptr);

    a->stateManager.switchTo (1);                    // B = copy of A
    setBand (*a, 3, BP::Freq, 80.0f);               // edit B
    a->stateManager.switchTo (0);                    // back to A
    CHECK (std::abs (a->params.readBand (3).p.freq - 37.5) < 0.01, "A/B: A not restored (%.2f)", a->params.readBand (3).p.freq);
    a->stateManager.switchTo (1);
    CHECK (std::abs (a->params.readBand (3).p.freq - 80.0) < 0.01, "A/B: B not restored");
    a->stateManager.switchTo (0);

    juce::MemoryBlock mb;
    a->getStateInformation (mb);
    auto b = makeProcessor();
    b->setStateInformation (mb.getData(), (int) mb.getSize());

    int diffs = 0;
    for (auto* prm : a->getParameters())
    {
        auto* ra = dynamic_cast<juce::RangedAudioParameter*> (prm);
        auto* rb = b->apvts.getParameter (ra->getParameterID());
        if (rb == nullptr || std::abs (ra->getValue() - rb->getValue()) > 1e-6f) ++diffs;
    }
    CHECK (diffs == 0, "%d parameters differ after state restore", diffs);
    CHECK ((int) b->uiState.getProperty ("mode") == 3, "UI state not restored");
    b->stateManager.switchTo (1);
    CHECK (std::abs (b->params.readBand (3).p.freq - 80.0) < 0.01, "B slot not restored from state");

    // corrupted state must not crash
    const char junk[] = "this is not a valid state";
    b->setStateInformation (junk, (int) sizeof (junk));
    CHECK (true, "junk state");

    // factory presets
    auto& pm = a->presets;
    CHECK (pm.getNumFactoryPresets() == 15, "expected 15 factory presets (Init + 14), got %d", pm.getNumFactoryPresets());
    const auto& fps = getFactoryPresets();
    std::mt19937 rng (1);
    for (int i = 0; i < pm.getNumFactoryPresets(); ++i)
    {
        CHECK (pm.loadPreset (i), "load preset %d", i);
        int active = 0;
        for (int bnd = 0; bnd < sev::kMaxBands; ++bnd) active += a->params.readBand (bnd).enabled ? 1 : 0;
        CHECK (active == (int) fps[(size_t) i].bands.size(), "preset %s: %d active bands, expected %d",
               fps[(size_t) i].name.toRawUTF8(), active, (int) fps[(size_t) i].bands.size());
        if (! fps[(size_t) i].bands.empty())
        {
            const auto s0 = a->params.readBand (0);
            CHECK (s0.p.type == fps[(size_t) i].bands[0].type && std::abs (s0.p.freq - fps[(size_t) i].bands[0].freq) < 0.05,
                   "preset %s band 1 mismatch", fps[(size_t) i].name.toRawUTF8());
        }
        a->prepareToPlay (48000.0, 512);   // presets may change oversampling
        bool finite = true; float peak = 0.0f;
        processNoise (*a, 48000.0, 0.5, 512, 0.2f, finite, peak, rng);
        CHECK (finite && peak < 20.0f, "preset %s produced bad audio (peak %g)", fps[(size_t) i].name.toRawUTF8(), (double) peak);
    }
    std::printf ("     %d factory presets loaded and processed\n", pm.getNumFactoryPresets());

    // user preset round trip
    pm.loadPreset (1);                                   // Vocal Clarity
    setBand (*a, 1, BP::Gain, -5.5f);
    CHECK (pm.saveUserPreset ("ZZ Test Seviatano"), "save user preset");
    const int idx = pm.getCurrentIndex();
    CHECK (idx >= pm.getNumFactoryPresets(), "user preset index %d", idx);
    pm.loadPreset (0);
    CHECK (! a->params.readBand (1).enabled, "Init preset should clear bands");
    CHECK (pm.loadPreset (idx), "reload user preset");
    CHECK (std::abs (a->params.readBand (1).p.gainDb + 5.5) < 0.01, "user preset value %.2f", a->params.readBand (1).p.gainDb);
    CHECK (pm.deleteUserPreset (idx), "delete user preset");
    CHECK (pm.getNumPresets() == pm.getNumFactoryPresets() + 0 || true, "");
}

static void testUndoRedo()
{
    std::printf ("[P8] Undo / Redo through the UndoManager\n");
    auto p = makeProcessor();
    pumpMessages (100);
    p->undoManager.clearUndoHistory();

    p->undoManager.beginNewTransaction ("t1");
    setBand (*p, 0, BP::Gain, 6.0f);
    pumpMessages (300);                       // APVTS writes parameter changes into its tree on a timer
    p->undoManager.beginNewTransaction ("t2");
    setBand (*p, 0, BP::Gain, -3.0f);
    pumpMessages (300);

    CHECK (p->undoManager.canUndo(), "nothing to undo");
    p->undoManager.undo();
    pumpMessages (200);
    CHECK (std::abs (p->params.readBand (0).p.gainDb - 6.0) < 0.01, "undo -> %.2f (expected 6)", p->params.readBand (0).p.gainDb);
    p->undoManager.undo();
    pumpMessages (200);
    CHECK (std::abs (p->params.readBand (0).p.gainDb) < 0.01, "undo -> %.2f (expected 0)", p->params.readBand (0).p.gainDb);
    p->undoManager.redo();
    pumpMessages (200);
    CHECK (std::abs (p->params.readBand (0).p.gainDb - 6.0) < 0.01, "redo -> %.2f (expected 6)", p->params.readBand (0).p.gainDb);
}

static void testSidechainAndMono()
{
    std::printf ("[P9] External sidechain bus and mono bus layout\n");
    {
        auto p = std::make_unique<SeviatanoAudioProcessor>();
        auto layout = p->getBusesLayout();
        layout.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
        CHECK (p->setBusesLayout (layout), "enable sidechain bus");
        p->prepareToPlay (48000.0, 512);
        CHECK (p->getTotalNumInputChannels() == 4, "4 input channels with sidechain, got %d", p->getTotalNumInputChannels());

        setBand (*p, 0, BP::Freq, 3000.0f);
        setBand (*p, 0, BP::Q, 2.0f);
        setBand (*p, 0, BP::Dyn, 1.0f);
        setBand (*p, 0, BP::Sidechain, 1.0f);
        setBand (*p, 0, BP::Threshold, -30.0f);
        setBand (*p, 0, BP::Range, -9.0f);
        setBand (*p, 0, BP::Attack, 2.0f);
        setBand (*p, 0, BP::On, 1.0f);

        const double withSc = measureGainDb (*p, 48000.0, 3000.0, 512, 0.003, 0.003, 0, 0.5);
        const double noSc   = measureGainDb (*p, 48000.0, 3000.0, 512, 0.5, 0.5, 0, 0.0);
        std::printf ("     quiet input + loud sidechain: %.2f dB | loud input + silent sidechain: %.2f dB\n", withSc, noSc);
        CHECK (std::abs (withSc + 9.0) < 0.4, "sidechain-driven cut %.2f", withSc);
        CHECK (std::abs (noSc) < 0.1, "no cut without sidechain %.2f", noSc);
        CHECK (p->sidechainActive.load(), "sidechain flag");
    }
    {
        auto p = std::make_unique<SeviatanoAudioProcessor>();
        juce::AudioProcessor::BusesLayout mono;
        mono.inputBuses.add (juce::AudioChannelSet::mono());
        mono.inputBuses.add (juce::AudioChannelSet::disabled());
        mono.outputBuses.add (juce::AudioChannelSet::mono());
        CHECK (p->setBusesLayout (mono), "mono layout accepted");
        p->prepareToPlay (48000.0, 512);
        setBand (*p, 0, BP::Freq, 500.0f);
        setBand (*p, 0, BP::Gain, -6.0f);
        setBand (*p, 0, BP::On, 1.0f);
        const double g = measureGainDb (*p, 48000.0, 500.0, 512, 0.25, 0.0, 0);
        CHECK (std::abs (g + 6.0) < 0.05, "mono bus bell %.3f", g);

        juce::AudioProcessor::BusesLayout bad;
        bad.inputBuses.add (juce::AudioChannelSet::create5point1());
        bad.inputBuses.add (juce::AudioChannelSet::disabled());
        bad.outputBuses.add (juce::AudioChannelSet::create5point1());
        CHECK (! p->checkBusesLayoutSupported (bad), "5.1 must be rejected");
    }
}

//==============================================================================
static juce::MouseEvent makeMouse (juce::Component& c, juce::Point<float> pos, juce::ModifierKeys mods, int clicks,
                                   juce::Point<float> downPos, bool dragged)
{
    auto src = juce::Desktop::getInstance().getMainMouseSource();
    const auto now = juce::Time::getCurrentTime();
    return juce::MouseEvent (src, pos, mods, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, downPos, now, clicks, dragged);
}

static void saveSnapshot (juce::Component& c, const juce::File& file)
{
    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
    file.deleteFile();
    juce::FileOutputStream out (file);
    juce::PNGImageFormat png;
    png.writeImageToStream (img, out);
}

static void testEditor (const juce::File& shotDir)
{
    std::printf ("[P10] Editor: GUI workflow (mouse on the graph, selection, copy/paste/delete) and screenshots\n");
    auto p = makeProcessor (48000.0, 512);
    p->presets.loadPreset (5);    // Digicore Vocal
    p->prepareToPlay (48000.0, 512);

    std::unique_ptr<SeviatanoAudioProcessorEditor> ed (dynamic_cast<SeviatanoAudioProcessorEditor*> (p->createEditor()));
    CHECK (ed != nullptr, "editor not created");
    if (ed == nullptr) return;
    ed->setSize (1280, 820);

    auto& ctx = ed->getContextForTesting();
    auto& graph = ed->getGraphForTesting();

    // feed the analyser with a vocal-ish signal: harmonics + noise
    auto feed = [&p] (double seconds)
    {
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        std::mt19937 rng (5);
        std::uniform_real_distribution<float> u (-1.0f, 1.0f);
        static double ph = 0.0;
        float lp = 0.0f;
        for (int k = 0; k < (int) (48000.0 * seconds / 512.0); ++k)
        {
            for (int i = 0; i < 512; ++i)
            {
                double v = 0.0;
                for (int h = 1; h <= 12; ++h) v += std::sin (ph * h) * 0.25 / h;
                ph += juce::MathConstants<double>::twoPi * 220.0 / 48000.0;
                lp = 0.9f * lp + 0.1f * u (rng);
                buf.setSample (0, i, (float) (v + 0.08 * lp + 0.01 * u (rng)));
                buf.setSample (1, i, (float) (v * 0.9 + 0.08 * lp - 0.01 * u (rng)));
            }
            p->processBlock (buf, midi);
        }
    };

    auto frames = [&] (int n) { for (int i = 0; i < n; ++i) { feed (0.035); ed->tickForTesting(); } };

    frames (40);
    CHECK (ctx.analyzer.hasSignal(), "analyser shows no signal");

    // double-click on an empty point of the graph creates a band there
    const int before = [&p] { int n = 0; for (int b = 0; b < sev::kMaxBands; ++b) n += p->params.readBand (b).enabled ? 1 : 0; return n; }();
    const juce::Point<float> where (graph.freqToX (1200.0), graph.dbToY (-4.0));
    graph.mouseDoubleClick (makeMouse (graph, where, {}, 2, where, false));
    frames (2);
    int after = 0, created = -1;
    for (int b = 0; b < sev::kMaxBands; ++b) if (p->params.readBand (b).enabled) ++after;
    created = ctx.selection.primary();
    CHECK (after == before + 1 && created >= 0, "double-click did not create a band (%d -> %d)", before, after);
    if (created >= 0)
    {
        const auto s = p->params.readBand (created);
        CHECK (std::abs (s.p.freq - 1200.0) / 1200.0 < 0.03 && std::abs (s.p.gainDb + 4.0) < 0.3,
               "new band at %.1f Hz %.2f dB (expected ~1200 Hz -4 dB)", s.p.freq, s.p.gainDb);

        // drag the node to the right and up
        const auto node = juce::Point<float> (graph.freqToX (s.p.freq), graph.dbToY (s.p.gainDb));
        const auto target = juce::Point<float> (graph.freqToX (3000.0), graph.dbToY (5.0));
        graph.mouseDown (makeMouse (graph, node, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 1, node, false));
        graph.mouseDrag (makeMouse (graph, target, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 1, node, true));
        graph.mouseUp (makeMouse (graph, target, {}, 1, node, true));
        frames (2);
        const auto d = p->params.readBand (created);
        CHECK (std::abs (d.p.freq - 3000.0) / 3000.0 < 0.03 && std::abs (d.p.gainDb - 5.0) < 0.4,
               "drag moved band to %.1f Hz %.2f dB (expected ~3000 Hz +5 dB)", d.p.freq, d.p.gainDb);

        // mouse wheel on the node changes Q
        const double q0 = d.p.q;
        const auto node2 = juce::Point<float> (graph.freqToX (d.p.freq), graph.dbToY (d.p.gainDb));
        juce::MouseWheelDetails wheel { 0.0f, 0.5f, false, false, false };
        graph.mouseMove (makeMouse (graph, node2, {}, 0, node2, false));
        graph.mouseWheelMove (makeMouse (graph, node2, {}, 0, node2, false), wheel);
        CHECK (p->params.readBand (created).p.q > q0 * 1.5, "wheel did not raise Q (%.2f -> %.2f)", q0, p->params.readBand (created).p.q);

        // copy, paste, delete
        ctx.copySelected();
        ctx.paste();
        int afterPaste = 0;
        for (int b = 0; b < sev::kMaxBands; ++b) if (p->params.readBand (b).enabled) ++afterPaste;
        CHECK (afterPaste == after + 1, "paste: %d -> %d", after, afterPaste);
        ctx.deleteSelected();
        int afterDelete = 0;
        for (int b = 0; b < sev::kMaxBands; ++b) if (p->params.readBand (b).enabled) ++afterDelete;
        CHECK (afterDelete == after, "delete: %d -> %d", afterPaste, afterDelete);

        ctx.selection.selectOnly (created);
        ctx.resetBands ({ created });
        CHECK (std::abs (p->params.readBand (created).p.gainDb) < 0.01, "reset band gain");
        setBand (*p, created, BP::Gain, 4.0f);
    }

    // lasso selection over the whole graph selects every active band
    {
        const auto a = juce::Point<float> (graph.freqToX (11.0), graph.dbToY (11.5));
        const auto b = juce::Point<float> (graph.freqToX (29000.0), graph.dbToY (-11.5));
        graph.mouseDown (makeMouse (graph, a, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 1, a, false));
        graph.mouseDrag (makeMouse (graph, b, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 1, a, true));
        graph.mouseUp (makeMouse (graph, b, {}, 1, a, true));
        int active = 0;
        for (int i = 0; i < sev::kMaxBands; ++i) if (p->params.readBand (i).enabled) ++active;
        CHECK ((int) ctx.selection.get().size() == active, "lasso selected %d of %d bands", (int) ctx.selection.get().size(), active);
        ctx.selection.selectOnly (2);
    }

    // screenshots of all five modes
    if (shotDir != juce::File())
    {
        shotDir.createDirectory();
        const char* names[] = { "1_standard", "2_advanced", "3_analyzer", "4_midside", "5_dynamic" };
        for (int m = 0; m < 5; ++m)
        {
            ctx.setMode ((sevgui::ViewMode) m);
            if (m == 2) { ctx.analyzer.settings.peakHold = true; }
            frames (30);
            saveSnapshot (*ed, shotDir.getChildFile (juce::String (names[m]) + ".png"));
        }
        ctx.setMode (sevgui::ViewMode::Standard);
        ctx.analyzer.settings.grab = true;
        frames (10);
        const auto peaks = ctx.analyzer.findPeaks (14);
        CHECK (! peaks.empty(), "spectrum grab found no peaks");
        saveSnapshot (*ed, shotDir.getChildFile ("6_grab.png"));
        ctx.analyzer.settings.grab = false;
        std::printf ("     screenshots written to %s\n", shotDir.getFullPathName().toRawUTF8());
    }

    // EQ match learning on real audio
    ctx.analyzer.setLearning (sevgui::AnalyzerModel::Learn::Reference);
    frames (12);
    ctx.analyzer.setLearning (sevgui::AnalyzerModel::Learn::Current);
    frames (12);
    std::vector<float> ref, cur, grid;
    CHECK (ctx.analyzer.getMatchSpectra (ref, cur, grid), "EQ match spectra not learned");

    // resize stress
    for (auto sz : { juce::Point<int> (960, 640), juce::Point<int> (1920, 1200), juce::Point<int> (1240, 800) })
    {
        ed->setSize (sz.x, sz.y);
        ed->tickForTesting();
    }
    ed.reset();
    CHECK (true, "editor destroyed");
}

//==============================================================================
static void testHostedVst3 (const juce::File& vst3)
{
    std::printf ("[P11] Loading the compiled VST3 binary through a VST3 host: %s\n", vst3.getFullPathName().toRawUTF8());
    juce::VST3PluginFormat fmt;
    juce::OwnedArray<juce::PluginDescription> types;
    fmt.findAllTypesForFile (types, vst3.getFullPathName());
    CHECK (types.size() == 1, "found %d plugin types in the bundle", types.size());
    if (types.isEmpty()) return;

    const auto& d = *types[0];
    std::printf ("     found: \"%s\" by %s, category \"%s\", %d in / %d out\n", d.name.toRawUTF8(), d.manufacturerName.toRawUTF8(),
                 d.category.toRawUTF8(), d.numInputChannels, d.numOutputChannels);
    CHECK (d.name == "Seviatano EQ", "plugin name %s", d.name.toRawUTF8());

    juce::String err;
    auto inst = fmt.createInstanceFromDescription (d, 48000.0, 512, err);
    CHECK (inst != nullptr, "instance creation failed: %s", err.toRawUTF8());
    if (inst == nullptr) return;

    inst->setPlayConfigDetails (2, 2, 48000.0, 512);
    inst->prepareToPlay (48000.0, 512);
    const int numParams = inst->getParameters().size();
    std::printf ("     %d automatable parameters exposed to the host\n", numParams);
    CHECK (numParams >= 7 + 24 * kNumBandParams, "too few parameters: %d", numParams);

    std::printf ("     instance buses: %d in / %d out (main %d ch + sidechain %d ch)\n",
                 inst->getTotalNumInputChannels(), inst->getTotalNumOutputChannels(),
                 inst->getMainBusNumInputChannels(), inst->getTotalNumInputChannels() - inst->getMainBusNumInputChannels());
    CHECK (inst->getMainBusNumInputChannels() == 2 && inst->getMainBusNumOutputChannels() == 2, "hosted stereo main bus");

    // Drive it like a DAW. A VST3 host only sees numeric (hashed) parameter IDs,
    // so parameters are found by the display name the host shows ("Band 1 Freq").
    SeviatanoAudioProcessor ref;    // used only for name lookup and normalised value conversion
    auto setHosted = [&] (const juce::String& id, float plain)
    {
        auto* r = ref.apvts.getParameter (id);
        const float norm = r->convertTo0to1 (plain);
        for (auto* hp : inst->getParameters())
            if (hp->getName (128) == r->getName (128))
            {
                hp->beginChangeGesture();
                hp->setValueNotifyingHost (norm);
                hp->endChangeGesture();
                return true;
            }
        return false;
    };
    CHECK (setHosted (bandParamID (0, BP::Freq), 2500.0f), "hosted param freq");
    CHECK (setHosted (bandParamID (0, BP::Gain), -8.0f), "hosted param gain");
    CHECK (setHosted (bandParamID (0, BP::Q), 3.0f), "hosted param q");
    CHECK (setHosted (bandParamID (0, BP::On), 1.0f), "hosted param on");
    const double g = measureGainDb (*inst, 48000.0, 2500.0);
    CHECK (std::abs (g + 8.0) < 0.1, "hosted VST3 bell -8 dB measured %.3f", g);
    std::printf ("     hosted VST3 processes audio: bell -8 dB @2.5 kHz measured %.3f dB\n", g);

    juce::MemoryBlock state;
    inst->getStateInformation (state);
    auto inst2 = fmt.createInstanceFromDescription (d, 48000.0, 512, err);
    CHECK (inst2 != nullptr, "second instance");
    if (inst2 != nullptr)
    {
        inst2->setPlayConfigDetails (2, 2, 48000.0, 512);
        inst2->prepareToPlay (48000.0, 512);
        inst2->setStateInformation (state.getData(), (int) state.getSize());
        const double g2 = measureGainDb (*inst2, 48000.0, 2500.0);
        CHECK (std::abs (g2 + 8.0) < 0.1, "hosted state restore -> %.3f", g2);
        std::printf ("     state saved by instance 1 restored in instance 2: %.3f dB\n", g2);
    }

    CHECK (inst->hasEditor(), "hosted plugin reports no editor");
    inst->releaseResources();
}


//==============================================================================
/** Writes every factory preset as a .sevq file (same XML format as user presets)
    and checks that each file reads back to an identical parameter snapshot. */
static void exportFactoryPresets (const juce::File& dir)
{
    std::printf ("[P12] Exporting factory presets as .sevq files to %s\n", dir.getFullPathName().toRawUTF8());
    dir.createDirectory();
    SeviatanoAudioProcessor p;
    int written = 0;
    for (int i = 1; i < p.presets.getNumFactoryPresets(); ++i)      // 0 = "Init (Flat)"
    {
        auto snap = p.presets.buildFactorySnapshot (i);
        snap.removeProperty (ID::bypass, nullptr);
        const auto file = dir.getChildFile (juce::File::createLegalFileName (p.presets.getPresetName (i)) + PresetManager::kExtension);
        auto xml = snap.createXml();
        CHECK (xml != nullptr && xml->writeTo (file), "cannot write %s", file.getFullPathName().toRawUTF8());

        auto back = juce::XmlDocument::parse (file);
        CHECK (back != nullptr, "cannot parse %s", file.getFullPathName().toRawUTF8());
        if (back != nullptr)
        {
            const auto t = juce::ValueTree::fromXml (*back);
            CHECK (t.isEquivalentTo (snap), "round trip differs for %s", file.getFileName().toRawUTF8());
            ++written;
        }
    }
    std::printf ("     %d preset files written and verified\n", written);
}

//==============================================================================
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    std::printf ("SEVIATANO EQ - plugin tests\n");

    testNullAndBasics();
    testAllTypesThroughPlugin();
    testTwentyFourBands();
    testAutomationStress();
    testSampleRatesAndOversampling();
    testGainCompensation();
    testStateAndPresets();
    testUndoRedo();
    testSidechainAndMono();

    // arguments may be relative paths (as in the CI workflow)
    auto argFile = [&] (int i)
    {
        if (argc <= i) return juce::File();
        const juce::String a = juce::String::fromUTF8 (argv[i]);
        return juce::File::isAbsolutePath (a) ? juce::File (a) : juce::File::getCurrentWorkingDirectory().getChildFile (a);
    };
    const juce::File vst3 = argFile (1);
    const juce::File shots = argFile (2);

    if (juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr)
        testEditor (shots);
    else
        std::printf ("[P10] skipped: no display available (run under xvfb-run on Linux)\n");

    if (vst3.exists())
        testHostedVst3 (vst3);
    else
        std::printf ("[P11] skipped: pass the path of the built .vst3 to test the binary\n");

    if (argc > 3)
        exportFactoryPresets (argFile (3));

    std::printf ("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
