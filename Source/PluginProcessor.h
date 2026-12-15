#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "HoldoverEngine.h"

class HoldoverProcessor : public juce::AudioProcessor,
                          private juce::AudioProcessorValueTreeState::Listener,
                          private juce::Timer
{
public:
    HoldoverProcessor();
    ~HoldoverProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Holdover"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 12.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    holdover::Params readParams() const;
    const holdover::Engine& getEngine() const { return engine; }
    std::atomic<int> uiNum { 4 }, uiDen { 4 };
    std::atomic<double> uiBlockTimeMs { 0.0 };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void parameterChanged (const juce::String& id, float newValue) override;
    void timerCallback() override;

    holdover::Engine engine;
    std::atomic<int> editBandShown { -1 };
    std::atomic<bool> syncingBandParams { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HoldoverProcessor)
};
