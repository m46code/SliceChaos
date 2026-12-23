#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "DSP/SliceChaosEngine.h"

namespace SliceChaos::ParamIDs {
    inline constexpr const char* syncToHost   = "syncToHost";
    inline constexpr const char* internalBpm  = "internalBpm";
    inline constexpr const char* division     = "division";
    inline constexpr const char* loopLength   = "loopLength";

    inline constexpr const char* shuffle      = "shuffle";
    inline constexpr const char* repeat       = "repeat";
    inline constexpr const char* reverse      = "reverse";

    inline constexpr const char* pitchRange   = "pitchRange";
    inline constexpr const char* pitchChance  = "pitchChance";
    inline constexpr const char* pitchScale   = "pitchScale";

    inline constexpr const char* fxChance     = "fxChance";
    inline constexpr const char* fxIntensity  = "fxIntensity";

    inline constexpr const char* declickMs    = "declickMs";
    inline constexpr const char* dryWet       = "dryWet";
    inline constexpr const char* outputGain   = "outputGain";

    inline constexpr const char* seed         = "seed";
    inline constexpr const char* freeze       = "freeze";
}

namespace SliceChaos {

inline juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // Tempo & Sync
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ ParamIDs::syncToHost, 1 }, "Host Sync", true));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamIDs::internalBpm, 1 }, "Internal BPM",
        juce::NormalisableRange<float>(70.0f, 200.0f, 0.1f), 140.0f,
        juce::AudioParameterFloatAttributes().withLabel("BPM")));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ ParamIDs::division, 1 }, "Slice Div",
        juce::StringArray{ "1/2", "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" }, 4)); // default 1/16

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ ParamIDs::loopLength, 1 }, "Loop Length",
        juce::StringArray{ "1 Beat", "2 Beats", "1 Bar (4)" }, 2)); // default 4 beats

    // Slicer / Shuffler
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamIDs::shuffle, 1 }, "Shuffle",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 65.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamIDs::repeat, 1 }, "Repeat",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 25.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamIDs::reverse, 1 }, "Reverse",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 20.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    // Pitch Shifter
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamIDs::pitchRange, 1 }, "Pitch Range",
        juce::NormalisableRange<float>(0.0f, 24.0f, 1.0f), 12.0f,
        juce::AudioParameterFloatAttributes().withLabel("st")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamIDs::pitchChance, 1 }, "Pitch Chance",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 60.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ ParamIDs::pitchScale, 1 }, "Pitch Scale",
        juce::StringArray{ "Chromatic", "Oct / 5th", "Min Pent", "Free" }, 1)); // default Oct/5th

    // Dubstep FX
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamIDs::fxChance, 1 }, "FX Chance",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 55.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamIDs::fxIntensity, 1 }, "FX Intensity",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 70.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    // Global / Mix
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamIDs::declickMs, 1 }, "Declick",
        juce::NormalisableRange<float>(2.0f, 20.0f, 0.1f), 6.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamIDs::dryWet, 1 }, "Dry / Wet",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 100.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamIDs::outputGain, 1 }, "Output",
        juce::NormalisableRange<float>(-24.0f, 12.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    // Pattern Seed & Freeze
    layout.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{ ParamIDs::seed, 1 }, "Seed", 1, 99999, 46140));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ ParamIDs::freeze, 1 }, "Freeze", false));

    return layout;
}

} // namespace SliceChaos
