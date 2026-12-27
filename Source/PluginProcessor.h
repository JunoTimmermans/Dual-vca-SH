#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "CompressorCore.h"

class TweespanProcessor final : public juce::AudioProcessor
{
public:
    TweespanProcessor();

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    juce::AudioProcessorParameter* getBypassParameter() const override { return state.getParameter ("bypass"); }

    const juce::String getName() const override { return "Dual Vca"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::StringArray presetNames();
    void applyPreset (int index);

    juce::AudioProcessorValueTreeState state;
    std::atomic<float> reductionA { 0 }, reductionB { 0 }, inputPeak { 0 }, outputPeak { 0 };

private:
    // Settings whose change would click; the wet path fades out around them.
    struct Config { int routing = 0, colour = 1, oversampling = 1; bool operator== (const Config&) const = default; };

    struct Delay
    {
        void prepare (int len) { data.assign ((size_t) len + 1, 0.0f); pos = 0; }
        void clear() { std::fill (data.begin(), data.end(), 0.0f); }
        float process (float x, int delay)
        {
            data[pos] = x;
            const auto size = data.size();
            const float y = data[(pos + size - (size_t) delay) % size];
            pos = (pos + 1) % size;
            return y;
        }
        std::vector<float> data;
        size_t pos = 0;
    };

    float get (const char* id) const { return state.getRawParameterValue (id)->load (std::memory_order_relaxed); }
    tweespan::StageParams stageParams (bool second) const;
    Config readConfig() const;
    void applyConfig (Config);
    void processChunk (juce::AudioBuffer<float>&, int start, int n);

    tweespan::DualCompressor core;
    tweespan::Transformer colour;
    tweespan::AutoGain autoGain;
    tweespan::Smoothed mix, output, active, link;
    std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, 4> oversamplers; // [0] unused: 1x
    std::array<int, 4> latency {};
    std::array<Delay, 2> dryDelay, wetDelay;
    juce::AudioBuffer<float> wet, dry, listen;
    Config config;
    double sampleRate = 48000;
    int maxLatency = 0, maxBlock = 0, hold = 0;
    float duck = 1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TweespanProcessor)
};
