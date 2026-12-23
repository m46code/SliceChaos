#pragma once

#include <functional>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "LookAndFeel.h"
#include "PluginProcessor.h"

class SliceDisplayComponent : public juce::Component {
public:
    std::function<void(int, int)> onSwapSlices;
    std::function<void(int, SliceChaos::SliceFXType)> onSetSliceFx;
    std::function<void(int, float)> onSetSlicePitch;
    std::function<void(int, bool)> onSetSliceReversed;

    void updateSnapshot(const SliceChaos::DisplaySnapshot& snap) {
        snapshot_ = snap;
        repaint();
    }

    void paint(juce::Graphics& g) override;

    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

private:
    enum class DragMode { None, SwapTile, PitchVertical };

    int slotAtPosition(juce::Point<int> pos) const;
    bool isInFxBar(juce::Point<int> pos) const;
    bool isInPitchZone(juce::Point<int> pos) const;
    void showFxPopup(int slot);
    void showSliceContextMenu(int slot);

    SliceChaos::DisplaySnapshot snapshot_;
    int hoveredSlot_ = -1;
    int dragSourceSlot_ = -1;
    int dragTargetSlot_ = -1;
    DragMode dragMode_ = DragMode::None;
    float pitchDragStartY_ = 0.0f;
    float pitchDragStartValue_ = 0.0f;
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
    juce::Label hintLabel_;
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
