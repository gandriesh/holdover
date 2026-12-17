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
    std::atomic<int> maskStyle { 0 }; // emblem: 0 armoured stag, 1 circuit stag, 2 glyph stag (saved with the project)

    // ---- tape machines: loop recordings of one knob each ------------------------
    static constexpr int numTapes = 6;
    static constexpr int tapeRate = 100;          // points per second
    static constexpr float tapeMaxSeconds = 10.0f;
    static constexpr int maxParams = 256;
    enum TapeState { tapeEmpty = 0, tapeArmed, tapeRecording, tapePlaying };
    struct TapeInfo { int state = 0; int param = -1; float lengthSec = 0, phaseSec = 0, recSec = 0; };
    TapeInfo getTapeInfo (int i) const;
    void tapeClick (int i);                                  // message thread
    void tapeGestureStart (int paramIndex, float norm);      // message thread
    void tapeGestureValue (int paramIndex, float norm);
    void tapeGestureEnd (int paramIndex);
    bool loopDrives (int paramIndex) const;                  // a loop is currently moving this knob
    float loopValue (int paramIndex) const;                  // normalised

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void parameterChanged (const juce::String& id, float newValue) override;
    void timerCallback() override;

    holdover::Engine engine;

    struct Tape
    {
        std::atomic<int> state { tapeEmpty };
        int param = -1;
        std::vector<float> data;
        int len = 0;
        double phase = 0;           // seconds (audio thread)
        std::atomic<float> uiPhase { 0 };
        double recStartMs = 0;
        std::vector<std::pair<double, float>> events;
    };
    Tape tapes[numTapes];
    juce::SpinLock tapeLock;
    std::atomic<float> loopVal[maxParams];
    std::atomic<bool> loopOn[maxParams];
    std::atomic<bool> held[maxParams];
    void finishRecording (Tape&);
    void clearTape (Tape&);
    void runTapes (int numSamples);
    void saveTapes (juce::ValueTree&) const;
    void loadTapes (const juce::ValueTree&);
    double sampleRateForTapes = 48000.0;
    std::atomic<int> editBandShown { -1 };
    std::atomic<bool> syncingBandParams { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HoldoverProcessor)
};
