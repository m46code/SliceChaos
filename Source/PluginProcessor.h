#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "DSP/SliceChaosEngine.h"
#include "Parameters.h"

class SliceChaosAudioProcessor : public juce::AudioProcessor {
public:
    SliceChaosAudioProcessor();
    ~SliceChaosAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.25; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getAPVTS() { return apvts_; }
    SliceChaos::DisplaySnapshot getDisplaySnapshot() const { return engine_.getDisplaySnapshot(); }

    void randomizeSeed();
    void triggerReshuffle();

    // Lock-free manual per-slice editing API forwarded to engine
    void swapSlices(int slotA, int slotB);
    void setSliceSourceIndex(int slot, int sourceIndex);
    void setSliceFxMask(int slot, uint32_t fxMask);
    void toggleSliceFxBit(int slot, uint32_t fxBit);
    void setSliceFilterMode(int slot, SliceChaos::FilterMode mode);
    void setSliceFxIntensity(int slot, float intensity);
    void setSlicePitchSemitones(int slot, float semitones);
    void setSliceReversed(int slot, bool reversed);
    void setSliceLength(int slot, float lengthRatio);
    void setSliceGain(int slot, float gain);
    void setSliceCustomRegion(int slot, float startNorm, float endNorm);
    void clearSliceCustomRegion(int slot);
    int addCustomSlice(float startNorm, float endNorm);
    bool removeSlice(int slot);

private:
    SliceChaos::EngineParams gatherEngineParams(bool hostPlaying, double hostBpm, double hostPpq) const;

    juce::AudioProcessorValueTreeState apvts_;
    SliceChaos::SliceChaosEngine engine_;
    std::atomic<bool> reshuffleRequested_{false};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SliceChaosAudioProcessor)
};
