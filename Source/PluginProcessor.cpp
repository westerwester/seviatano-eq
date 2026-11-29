/*
  ==============================================================================
    SEVIATANO EQ - PluginProcessor.cpp
  ==============================================================================
*/
#include "PluginProcessor.h"
#include "PluginEditor.h"

SeviatanoAudioProcessor::SeviatanoAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",     juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output",    juce::AudioChannelSet::stereo(), true)
                          .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, &undoManager, "SeviatanoParams", sevp::ParameterManager::createLayout()),
      params (apvts),
      stateManager (*this, undoManager),
      presets (stateManager)
{
    for (auto& d : dynOffsetDb)
        d.store (0.0f);
}

SeviatanoAudioProcessor::~SeviatanoAudioProcessor()
{
    cancelPendingUpdate();
}

//==============================================================================
bool SeviatanoAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    if (in != out)
        return false;

    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
}

bool SeviatanoAudioProcessor::isSidechainBusEnabled() const
{
    if (getBusCount (true) < 2)
        return false;
    auto* bus = getBus (true, 1);
    return bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() > 0;
}

void SeviatanoAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    hostRate = sampleRate;
    maxBlock = juce::jmax (16, samplesPerBlock);

    for (int k = 1; k <= 3; ++k)
    {
        oversamplers[(size_t) k] = std::make_unique<juce::dsp::Oversampling<float>> (
            2, (size_t) k, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
        oversamplers[(size_t) k]->initProcessing ((size_t) maxBlock);
    }

    engine.prepare (sampleRate, maxBlock * 8);
    scUp.setSize (2, maxBlock * 8, false, true, false);
    dryBuffer.setSize (2, maxBlock, false, true, false);
    dryDelay.setSize (2, kDelaySize, false, true, false);
    dryDelay.clear();
    delayWrite = 0;

    inGainSm.reset (sampleRate, 0.03);
    outGainSm.reset (sampleRate, 0.03);
    compSm.reset (sampleRate, 0.25);
    bypassMix.reset (sampleRate, 0.015);
    inGainSm.setCurrentAndTargetValue ((float) sev::dbToGain (params.inGainDb()));
    outGainSm.setCurrentAndTargetValue ((float) sev::dbToGain (params.outGainDb()));
    compSm.setCurrentAndTargetValue (1.0f);
    bypassMix.setCurrentAndTargetValue (params.isBypassed() ? 1.0f : 0.0f);

    inPow = outPow = 0.0;
    matchDb = 0.0;
    settingsDirty = true;
    autoGainInterval = juce::jmax (1, (int) (sampleRate * 0.03));
    autoGainCounter = autoGainInterval;    // first estimate right away

    activeOs = -1;
    applyOversamplingChange (params.oversamplingIndex());
    setLatencySamples (latencySamples.load());
    prepared = true;
}

void SeviatanoAudioProcessor::releaseResources()
{
    for (auto& o : oversamplers)
        if (o != nullptr)
            o->reset();
}

void SeviatanoAudioProcessor::applyOversamplingChange (int index) noexcept
{
    index = juce::jlimit (0, 3, index);
    if (index == activeOs)
        return;

    activeOs = index;
    const int factor = 1 << index;
    osFactor = factor;

    int lat = 0;
    if (index > 0 && oversamplers[(size_t) index] != nullptr)
    {
        oversamplers[(size_t) index]->reset();
        lat = (int) std::lround (oversamplers[(size_t) index]->getLatencyInSamples());
    }

    internalRate = hostRate.load() * factor;
    engine.setSampleRate (internalRate.load());
    settingsDirty = true;

    latencySamples = lat;
    triggerAsyncUpdate();     // host latency report happens on the message thread
}

void SeviatanoAudioProcessor::handleAsyncUpdate()
{
    setLatencySamples (latencySamples.load());
}

bool SeviatanoAudioProcessor::sameBand (const sev::BandSettings& a, const sev::BandSettings& b) noexcept
{
    return a.enabled == b.enabled && a.bypass == b.bypass && a.mute == b.mute && a.solo == b.solo
        && a.placement == b.placement && a.p.type == b.p.type && a.p.freq == b.p.freq
        && a.p.gainDb == b.p.gainDb && a.p.q == b.p.q && a.p.slope == b.p.slope && a.p.shape == b.p.shape;
}

//==============================================================================
void SeviatanoAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c)
        buffer.clear (c, 0, buffer.getNumSamples());

    if (! prepared)
        return;

    // Some hosts occasionally send more samples than announced: process in chunks.
    const int total = buffer.getNumSamples();
    for (int start = 0; start < total; start += maxBlock)
    {
        const int len = juce::jmin (maxBlock, total - start);
        juce::AudioBuffer<float> chunk (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), start, len);
        processChunk (chunk, false);
    }
}

void SeviatanoAudioProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (! prepared)
        return;

    const int total = buffer.getNumSamples();
    for (int start = 0; start < total; start += maxBlock)
    {
        const int len = juce::jmin (maxBlock, total - start);
        juce::AudioBuffer<float> chunk (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), start, len);
        processChunk (chunk, true);
    }
}

void SeviatanoAudioProcessor::processChunk (juce::AudioBuffer<float>& buffer, bool forceBypass) noexcept
{
    const int n = buffer.getNumSamples();
    auto mainBus = getBusBuffer (buffer, true, 0);
    const int nc = juce::jmin (2, mainBus.getNumChannels());
    if (nc <= 0 || n <= 0)
        return;

    float* ch[2] = { mainBus.getWritePointer (0), nc > 1 ? mainBus.getWritePointer (1) : nullptr };

    //-- sidechain ------------------------------------------------------------
    const float* sc[2] = { nullptr, nullptr };
    int nsc = 0;
    if (isSidechainBusEnabled())
    {
        auto scBus = getBusBuffer (buffer, true, 1);
        nsc = juce::jmin (2, scBus.getNumChannels());
        for (int c = 0; c < nsc; ++c)
            sc[c] = scBus.getReadPointer (c);
    }
    sidechainActive = nsc > 0;
    if (nsc > 0)
    {
        float pk = 0.0f;
        for (int c = 0; c < nsc; ++c)
            pk = juce::jmax (pk, juce::FloatVectorOperations::findMaximum (sc[c], n),
                             -juce::FloatVectorOperations::findMinimum (sc[c], n));
        scPeak = juce::jmax (pk, scPeak.load() * 0.9f);
        taps.scL.push (sc[0], nullptr, 1.0f, 0.0f, n);
        taps.scR.push (nsc > 1 ? sc[1] : sc[0], nullptr, 1.0f, 0.0f, n);
    }

    //-- parameters -----------------------------------------------------------
    applyOversamplingChange (params.oversamplingIndex());

    for (int i = 0; i < sev::kMaxBands; ++i)
    {
        const auto s = params.readBand (i);
        engine.setBandSettings (i, s);
        if (! sameBand (s, lastSettings[(size_t) i]))
        {
            lastSettings[(size_t) i] = s;
            settingsDirty = true;
        }
    }

    // Auto gain estimate (~85 us worst case): throttled so that continuous host
    // automation with tiny buffers does not re-run it on every block.
    autoGainCounter = juce::jmin (autoGainCounter + n, 1 << 30);
    if (settingsDirty && autoGainCounter >= autoGainInterval)
    {
        autoGainCounter = 0;
        autoGainDb = sev::computeAutoGainDb (lastSettings.data(), internalRate.load(), hostRate.load());
        autoGainValueDb = (float) autoGainDb;
        settingsDirty = false;
    }

    const bool bypassed = forceBypass || params.isBypassed();
    bypassMix.setTargetValue (bypassed ? 1.0f : 0.0f);
    inGainSm.setTargetValue ((float) sev::dbToGain (params.inGainDb()));
    outGainSm.setTargetValue ((float) sev::dbToGain (params.outGainDb()));

    //-- dry copy (for latency-compensated bypass) -----------------------------
    for (int c = 0; c < nc; ++c)
        dryBuffer.copyFrom (c, 0, ch[c], n);

    //-- input gain + input meter + pre-EQ analyser ---------------------------
    for (int i = 0; i < n; ++i)
    {
        const float g = inGainSm.getNextValue();
        for (int c = 0; c < nc; ++c)
            ch[c][i] *= g;
    }

    double blockInPow = 0.0;
    for (int c = 0; c < nc; ++c)
    {
        const auto r = juce::FloatVectorOperations::findMinAndMax (ch[c], n);
        inPeak[c] = juce::jmax (std::abs (r.getStart()), std::abs (r.getEnd()), inPeak[c].load() * 0.9f);
        for (int i = 0; i < n; ++i)
            blockInPow += (double) ch[c][i] * ch[c][i];
    }
    blockInPow /= (double) (n * nc);
    taps.preL.push (ch[0], nullptr, 1.0f, 0.0f, n);
    taps.preR.push (nc > 1 ? ch[1] : ch[0], nullptr, 1.0f, 0.0f, n);

    //-- EQ (optionally oversampled) -------------------------------------------
    const bool runEq = ! (bypassed && ! bypassMix.isSmoothing() && bypassMix.getCurrentValue() >= 1.0f);
    if (runEq)
    {
        if (activeOs == 0)
        {
            engine.process (ch, nc, n, nsc > 0 ? sc : nullptr, nsc);
        }
        else
        {
            auto& os = *oversamplers[(size_t) activeOs];
            juce::dsp::AudioBlock<float> block (ch, (size_t) nc, (size_t) n);
            auto up = os.processSamplesUp (block);
            const int upN = (int) up.getNumSamples();
            const int factor = 1 << activeOs;
            float* upCh[2] = { up.getChannelPointer (0), nc > 1 ? up.getChannelPointer (1) : nullptr };

            const float* scUpPtr[2] = { nullptr, nullptr };
            for (int c = 0; c < nsc; ++c)
            {
                float* dst = scUp.getWritePointer (c);
                for (int i = 0; i < n; ++i)
                {
                    const float a = sc[c][i], b = i + 1 < n ? sc[c][i + 1] : a;
                    for (int k = 0; k < factor; ++k)
                        dst[i * factor + k] = a + (b - a) * (float) k / (float) factor;
                }
                scUpPtr[c] = dst;
            }

            engine.process (upCh, nc, upN, nsc > 0 ? scUpPtr : nullptr, nsc);
            os.processSamplesDown (block);
        }
    }

    //-- gain match / auto gain -------------------------------------------------
    double blockOutPow = 0.0;
    for (int c = 0; c < nc; ++c)
        for (int i = 0; i < n; ++i)
            blockOutPow += (double) ch[c][i] * ch[c][i];
    blockOutPow /= (double) (n * nc);

    const double a = std::exp (-(double) n / (1.5 * hostRate.load()));   // ~1.5 s loudness window
    inPow  = inPow  * a + blockInPow  * (1.0 - a);
    outPow = outPow * a + blockOutPow * (1.0 - a);

    double compDb = 0.0;
    if (params.gainMatchOn())
    {
        if (inPow > 1.0e-7 && outPow > 1.0e-7)       // only adapt while there is signal (> -70 dBFS)
            matchDb = juce::jlimit (-18.0, 18.0, 10.0 * std::log10 (inPow / outPow));
        compDb = matchDb;
    }
    else if (params.autoGainOn())
    {
        compDb = autoGainDb;
    }
    gainMatchValueDb = (float) matchDb;
    compSm.setTargetValue ((float) sev::dbToGain (compDb));

    //-- output gain, phase, bypass crossfade ----------------------------------
    const int phase = params.phaseMode();
    const float sign[2] = { (phase == 1 || phase == 3) ? -1.0f : 1.0f,
                            (phase == 2 || phase == 3) ? -1.0f : 1.0f };
    const int lat = juce::jlimit (0, kDelaySize - 1, latencySamples.load());

    for (int i = 0; i < n; ++i)
    {
        const float g = compSm.getNextValue() * outGainSm.getNextValue();
        const float m = bypassMix.getNextValue();
        const int readPos = (delayWrite - lat + kDelaySize) % kDelaySize;

        for (int c = 0; c < nc; ++c)
        {
            dryDelay.setSample (c, delayWrite, dryBuffer.getSample (c, i));
            const float dry = dryDelay.getSample (c, readPos);
            const float wet = runEq ? ch[c][i] * g * sign[c] : dry;
            ch[c][i] = wet + (dry - wet) * m;
        }
        delayWrite = (delayWrite + 1) % kDelaySize;
    }

    //-- output meter + post analyser + GUI data -------------------------------
    for (int c = 0; c < nc; ++c)
    {
        const auto r = juce::FloatVectorOperations::findMinAndMax (ch[c], n);
        outPeak[c] = juce::jmax (std::abs (r.getStart()), std::abs (r.getEnd()), outPeak[c].load() * 0.9f);
    }
    taps.postL.push (ch[0], nullptr, 1.0f, 0.0f, n);
    taps.postR.push (nc > 1 ? ch[1] : ch[0], nullptr, 1.0f, 0.0f, n);

    for (int i = 0; i < sev::kMaxBands; ++i)
        dynOffsetDb[(size_t) i] = (float) engine.getDynamicOffsetDb (i);
    soloBand = engine.getSoloBand();
}

//==============================================================================
juce::AudioProcessorParameter* SeviatanoAudioProcessor::getBypassParameter() const
{
    return apvts.getParameter (sevp::ID::bypass);
}

juce::AudioProcessorEditor* SeviatanoAudioProcessor::createEditor()
{
    return new SeviatanoAudioProcessorEditor (*this);
}

void SeviatanoAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ValueTree root ("SeviatanoEQState");
    root.setProperty ("version", "1.0.0", nullptr);
    root.appendChild (apvts.copyState(), nullptr);
    root.appendChild (stateManager.toValueTree(), nullptr);

    auto ui = uiState.createCopy();
    ui.setProperty ("presetName", presets.getCurrentPresetName(), nullptr);
    root.appendChild (ui, nullptr);

    if (auto xml = root.createXml())
        copyXmlToBinary (*xml, destData);
}

void SeviatanoAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr)
        return;

    auto root = juce::ValueTree::fromXml (*xml);
    if (! root.hasType ("SeviatanoEQState"))
        return;

    auto p = root.getChildWithName (apvts.state.getType());
    if (p.isValid())
        apvts.replaceState (p);

    stateManager.fromValueTree (root.getChildWithName ("AB"));

    auto ui = root.getChildWithName ("UI");
    if (ui.isValid())
    {
        uiState.copyPropertiesAndChildrenFrom (ui, nullptr);
        presets.setCurrentPresetName (ui.getProperty ("presetName").toString());
    }

    undoManager.clearUndoHistory();
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SeviatanoAudioProcessor();
}
