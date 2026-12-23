#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "LookAndFeel.h"
#include "PluginProcessor.h"

class SliceDisplayComponent : public juce::Component {
public:
    void updateSnapshot(const SliceChaos::DisplaySnapshot& snap) {
        snapshot_ = snap;
        repaint();
    }

    void paint(juce::Graphics& g) override;

private:
    SliceChaos::DisplaySnapshot snapshot_;
};

class SliceChaosAudioProcessorEditor : public juce::AudioProcessorEditor,
                                       private juce::Timer {
public:
    explicit SliceChaosAudioProcessorEditor(SliceChaosAudioProcessor&);
    ~SliceChaosAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void configureKnob(juce::Slider& slider, juce::Label& label,
                       const juce::String& text, bool violetAccent = false);

    SliceChaosAudioProcessor& processor_;
    SliceChaosLookAndFeel lookAndFeel_;
    SliceDisplayComponent sliceDisplay_;

    // Buttons & selectors
    juce::TextButton syncButton_     { "HOST SYNC" };
    juce::TextButton freezeButton_   { "FREEZE" };
    juce::TextButton randomizeButton_{ "RANDOMIZE SEED" };
    juce::TextButton reshuffleButton_{ "RESHUFFLE" };

    juce::ComboBox divisionBox_;
    juce::ComboBox loopLengthBox_;
    juce::ComboBox pitchScaleBox_;

    juce::Label divisionLabel_, loopLengthLabel_, pitchScaleLabel_;
    juce::Label bpmReadout_, seedReadout_;

    // Knobs
    juce::Slider bpmSlider_, shuffleSlider_, repeatSlider_, reverseSlider_;
    juce::Slider pitchRangeSlider_, pitchChanceSlider_;
    juce::Slider fxChanceSlider_, fxIntensitySlider_;
    juce::Slider declickSlider_, dryWetSlider_, outputSlider_;

    juce::Label bpmLabel_, shuffleLabel_, repeatLabel_, reverseLabel_;
    juce::Label pitchRangeLabel_, pitchChanceLabel_;
    juce::Label fxChanceLabel_, fxIntensityLabel_;
    juce::Label declickLabel_, dryWetLabel_, outputLabel_;

    // APVTS attachments
    using SliderAttach = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAttach  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttach = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<ButtonAttach> syncAttach_, freezeAttach_;
    std::unique_ptr<ComboAttach>  divisionAttach_, loopLengthAttach_, pitchScaleAttach_;
    std::unique_ptr<SliderAttach> bpmAttach_, shuffleAttach_, repeatAttach_, reverseAttach_;
    std::unique_ptr<SliderAttach> pitchRangeAttach_, pitchChanceAttach_;
    std::unique_ptr<SliderAttach> fxChanceAttach_, fxIntensityAttach_;
    std::unique_ptr<SliderAttach> declickAttach_, dryWetAttach_, outputAttach_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SliceChaosAudioProcessorEditor)
};
