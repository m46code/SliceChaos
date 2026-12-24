#pragma once

#include <functional>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "LookAndFeel.h"
#include "PluginProcessor.h"

class SliceDisplayComponent : public juce::Component {
public:
    std::function<void(int)> onSelectSlot;
    std::function<void(int, int)> onSwapSlices;
    std::function<void(int, uint32_t)> onToggleFxBit;
    std::function<void(int, SliceChaos::FilterMode)> onSetFilterMode;
    std::function<void(int, float)> onSetSlicePitch;
    std::function<void(int, bool)> onSetSliceReversed;
    std::function<void(int)> onRequestEditRegion;
    std::function<void(int)> onRequestDeleteSlice;

    void updateSnapshot(const SliceChaos::DisplaySnapshot& snap) {
        snapshot_ = snap;
        if (selectedSlot_ >= snapshot_.numSlices) {
            selectedSlot_ = juce::jmax(0, snapshot_.numSlices - 1);
        }
        repaint();
    }

    void setSelectedSlot(int slot) {
        selectedSlot_ = juce::jlimit(0, juce::jmax(0, snapshot_.numSlices - 1), slot);
        repaint();
    }

    int getSelectedSlot() const { return selectedSlot_; }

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
    void showMultiFxPopup(int slot);
    void showSliceContextMenu(int slot);

    SliceChaos::DisplaySnapshot snapshot_;
    int selectedSlot_ = 0;
    int hoveredSlot_ = -1;
    int dragSourceSlot_ = -1;
    int dragTargetSlot_ = -1;
    DragMode dragMode_ = DragMode::None;
    float pitchDragStartY_ = 0.0f;
    float pitchDragStartValue_ = 0.0f;
};

/**
 * Interactive modal overlay for picking a custom waveform region [start, end]
 * when adding a new custom slice or editing an existing slice's region.
 */
class RegionPickerOverlay : public juce::Component {
public:
    std::function<void(float, float, bool)> onConfirm; // (startNorm, endNorm, isAddMode)

    RegionPickerOverlay();

    void open(const SliceChaos::DisplaySnapshot& snap, int targetSlot, bool addMode);
    void updateWaveform(const SliceChaos::DisplaySnapshot& snap) {
        waveform_ = snap.waveform;
        repaint();
    }

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

private:
    enum class Handle { None, Start, End, DrawNew };

    juce::Rectangle<float> getWaveArea() const;
    float xToNorm(float x) const;

    std::array<float, SliceChaos::DisplaySnapshot::kWaveformPoints> waveform_{};
    float startNorm_ = 0.0f;
    float endNorm_ = 0.25f;
    bool addMode_ = true;
    int targetSlot_ = 0;
    Handle dragHandle_ = Handle::None;
    float drawAnchorNorm_ = 0.0f;

    juce::Label titleLabel_;
    juce::Label infoLabel_;
    juce::TextButton confirmButton_{ "ADD SLICE" };
    juce::TextButton cancelButton_{ "CANCEL" };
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
    void configureInspectorSlider(juce::Slider& slider, juce::Label& label,
                                  const juce::String& text, double minV, double maxV, double step);
    void syncInspectorFromSnapshot(const SliceChaos::DisplaySnapshot& snap);

    SliceChaosAudioProcessor& processor_;
    SliceChaosLookAndFeel lookAndFeel_;
    SliceDisplayComponent sliceDisplay_;
    RegionPickerOverlay regionPicker_;

    bool updatingInspector_ = false;
    int selectedSlot_ = 0;

    // Header buttons & readouts
    juce::TextButton syncButton_     { "HOST SYNC" };
    juce::TextButton freezeButton_   { "FREEZE" };
    juce::TextButton randomizeButton_{ "RANDOMIZE SEED" };
    juce::TextButton reshuffleButton_{ "RESHUFFLE" };
    juce::Label bpmReadout_, seedReadout_;

    // Selected-slice Inspector controls
    juce::Label inspSlotLabel_;
    juce::TextButton addSliceButton_ { "+ SLICE" };
    juce::TextButton editRegionButton_ { "REGION" };
    juce::TextButton deleteSliceButton_ { "DEL" };
    juce::TextButton revToggleButton_ { "REV" };

    juce::TextButton fxFoldBtn_ { "FLD" };
    juce::TextButton fxBitBtn_  { "BIT" };
    juce::TextButton fxFltBtn_  { "FLT" };
    juce::TextButton fxRingBtn_ { "RNG" };
    juce::TextButton fxCombBtn_ { "CMB" };
    juce::ComboBox inspFilterModeBox_;

    juce::Slider inspGainSlider_, inspLenSlider_, inspFxIntSlider_, inspPitchSlider_;
    juce::Label  inspGainLabel_,  inspLenLabel_,  inspFxIntLabel_,  inspPitchLabel_;

    // Global controls
    juce::ComboBox divisionBox_, loopLengthBox_, pitchScaleBox_;
    juce::Label divisionLabel_, loopLengthLabel_, pitchScaleLabel_;

    juce::Slider bpmSlider_, shuffleSlider_, repeatSlider_, reverseSlider_;
    juce::Slider pitchRangeSlider_, pitchChanceSlider_;
    juce::Slider fxChanceSlider_, fxIntensitySlider_;
    juce::Slider declickSlider_, dryWetSlider_, outputSlider_;

    juce::Label bpmLabel_, shuffleLabel_, repeatLabel_, reverseLabel_;
    juce::Label pitchRangeLabel_, pitchChanceLabel_;
    juce::Label fxChanceLabel_, fxIntensityLabel_;
    juce::Label declickLabel_, dryWetLabel_, outputLabel_;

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
