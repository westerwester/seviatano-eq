/*
  ==============================================================================
    SEVIATANO EQ - PluginProcessor.h
    Audio entry point: buses (main + optional sidechain), oversampling,
    input/output gain, auto gain, gain match, phase, latency-compensated
    bypass, meters and analyser taps. All DSP lives in sev::EQEngine.
  ==============================================================================
*/
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "dsp/EQEngine.h"
#include "dsp/Analysis.h"
#include "core/ParameterManager.h"
#include "core/StateManager.h"
#include "core/PresetManager.h"

class SeviatanoAudioProcessor : public juce::AudioProcessor,
                                private juce::AsyncUpdater
{
public:
    SeviatanoAudioProcessor();
    ~SeviatanoAudioProcessor() override;

    //==========================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;
    using juce::AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Seviatano EQ"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override;

    //== shared with the editor ================================================
    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState apvts;
    sevp::ParameterManager params;
    sevp::StateManager stateManager;
    sevp::PresetManager presets;
    juce::ValueTree uiState { "UI" };       // view mode, analyser settings, window size...

    struct Taps
    {
        sev::AnalyzerFifo preL, preR, postL, postR, scL, scR;
    } taps;

    std::atomic<double> hostRate { 48000.0 }, internalRate { 48000.0 };
    std::atomic<int>    osFactor { 1 };
    std::atomic<int>    latencySamples { 0 };
    std::atomic<float>  inPeak[2] {}, outPeak[2] {}, scPeak { 0.0f };
    std::array<std::atomic<float>, sev::kMaxBands> dynOffsetDb {};
    std::atomic<float>  autoGainValueDb { 0.0f }, gainMatchValueDb { 0.0f };
    std::atomic<bool>   sidechainActive { false };
    std::atomic<int>    soloBand { -1 };

    bool isSidechainBusEnabled() const;

private:
    void handleAsyncUpdate() override;
    void applyOversamplingChange (int index) noexcept;
    void processChunk (juce::AudioBuffer<float>& buffer, bool forceBypass) noexcept;
    static bool sameBand (const sev::BandSettings& a, const sev::BandSettings& b) noexcept;

    sev::EQEngine engine;
    std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, 4> oversamplers;
    int activeOs = 0;
    int maxBlock = 512;
    bool prepared = false;

    juce::AudioBuffer<float> scUp, dryBuffer;
    static constexpr int kDelaySize = 8192;
    juce::AudioBuffer<float> dryDelay;
    int delayWrite = 0;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> inGainSm, outGainSm, compSm;
    juce::SmoothedValue<float> bypassMix;

    std::array<sev::BandSettings, sev::kMaxBands> lastSettings {};
    double autoGainDb = 0.0, inPow = 0.0, outPow = 0.0, matchDb = 0.0;
    bool settingsDirty = true;
    int autoGainCounter = 0, autoGainInterval = 1440;   // auto gain is re-estimated at most every ~30 ms

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SeviatanoAudioProcessor)
};
