#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Engine.h"

class TalkTubeProcessor : public juce::AudioProcessor
{
public:
    TalkTubeProcessor();
    ~TalkTubeProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.05; }
    juce::AudioProcessorParameter* getBypassParameter() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override { return juce::jmax (0, currentProgram); }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- the vowel lane (message thread only)
    const tt::Lane& getLane() const { return lane; }
    void setLane (const tt::Lane&);
    int laneVersion() const { return laneRevision; }

    // ---- presets (factory + user files)
    void loadFactoryPreset (int index);
    bool loadUserPreset (const juce::File&);
    bool saveUserPreset (const juce::String& name);
    juce::Array<juce::File> userPresets() const;
    static juce::File userPresetFolder();
    juce::String getPresetName() const { return presetName; }
    void stepPreset (int delta);

    // ---- UI state saved with the session
    int themeIndex = 0;
    float uiScale = 1.0f;

    const tt::Engine& getEngine() const { return engine; }
    double getTempo() const { return lastTempo.load(); }
    bool isHostPlaying() const { return lastPlaying.load(); }
    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    void applyValues (const std::array<float, tt::NumParams>&);

    tt::Engine engine;
    tt::Lane lane;
    int laneRevision = 0;
    std::array<std::atomic<float>*, tt::NumParams> raw {};
    std::vector<float> scratchL, scratchR;
    std::atomic<double> lastTempo { 120.0 };
    std::atomic<bool> lastPlaying { false };
    int currentProgram = 0;
    juce::String presetName { "Wah-Yeah Lead" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TalkTubeProcessor)
};
