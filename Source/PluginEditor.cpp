#include "PluginEditor.h"

namespace {
    constexpr float kFxBarHeight = 22.0f;
    constexpr float kPitchZoneTopOffset = 40.0f; // from bottom of display
}

int SliceDisplayComponent::slotAtPosition(juce::Point<int> pos) const {
    const auto area = getLocalBounds().toFloat().reduced(1.0f);
    if (!area.contains(pos.toFloat())) return -1;

    const int numSlices = juce::jmax(1, snapshot_.numSlices);
    const float relX = (static_cast<float>(pos.x) - area.getX()) / area.getWidth();
    return juce::jlimit(0, numSlices - 1, static_cast<int>(relX * static_cast<float>(numSlices)));
}

bool SliceDisplayComponent::isInFxBar(juce::Point<int> pos) const {
    const auto area = getLocalBounds().toFloat().reduced(1.0f);
    return pos.toFloat().y >= (area.getBottom() - kFxBarHeight);
}

bool SliceDisplayComponent::isInPitchZone(juce::Point<int> pos) const {
    const auto area = getLocalBounds().toFloat().reduced(1.0f);
    const float y = pos.toFloat().y;
    return y >= (area.getBottom() - kPitchZoneTopOffset) && y < (area.getBottom() - kFxBarHeight);
}

void SliceDisplayComponent::showFxPopup(int slot) {
    if (slot < 0 || slot >= snapshot_.numSlices || !onSetSliceFx) return;

    const auto currentFx = snapshot_.slices[static_cast<size_t>(slot)].fxType;
    juce::PopupMenu menu;
    menu.addSectionHeader("Slice #" + juce::String(slot + 1) + " FX");
    menu.addItem(1, "None (Dry)",          true, currentFx == SliceChaos::SliceFXType::None);
    menu.addItem(2, "Foldback / Dist (FLD)", true, currentFx == SliceChaos::SliceFXType::DistortionFold);
    menu.addItem(3, "Bitcrusher (BIT)",    true, currentFx == SliceChaos::SliceFXType::Bitcrush);
    menu.addItem(4, "Lowpass Filter (LPF)", true, currentFx == SliceChaos::SliceFXType::FilterLP);
    menu.addItem(5, "Bandpass Filter (BPF)", true, currentFx == SliceChaos::SliceFXType::FilterBP);
    menu.addItem(6, "Notch Filter (NTC)",  true, currentFx == SliceChaos::SliceFXType::FilterNotch);
    menu.addItem(7, "Ring Mod (RNG)",      true, currentFx == SliceChaos::SliceFXType::RingMod);
    menu.addItem(8, "Comb Delay (CMB)",    true, currentFx == SliceChaos::SliceFXType::CombDelay);

    menu.showMenuAsync(juce::PopupMenu::Options(), [this, slot](int result) {
        if (result >= 1 && result <= 8 && onSetSliceFx) {
            onSetSliceFx(slot, static_cast<SliceChaos::SliceFXType>(result - 1));
        }
    });
}

void SliceDisplayComponent::showSliceContextMenu(int slot) {
    if (slot < 0 || slot >= snapshot_.numSlices) return;

    const auto& sl = snapshot_.slices[static_cast<size_t>(slot)];
    juce::PopupMenu menu;
    menu.addSectionHeader("Slice #" + juce::String(slot + 1) + "  (src #" + juce::String(sl.sourceSlice + 1) + ")");

    // Reverse toggle
    menu.addItem(100, "Reverse", true, sl.reversed);
    menu.addSeparator();

    // FX submenu
    juce::PopupMenu fxMenu;
    fxMenu.addItem(1, "None (Dry)",           true, sl.fxType == SliceChaos::SliceFXType::None);
    fxMenu.addItem(2, "Foldback / Dist (FLD)", true, sl.fxType == SliceChaos::SliceFXType::DistortionFold);
    fxMenu.addItem(3, "Bitcrusher (BIT)",     true, sl.fxType == SliceChaos::SliceFXType::Bitcrush);
    fxMenu.addItem(4, "Lowpass Filter (LPF)", true, sl.fxType == SliceChaos::SliceFXType::FilterLP);
    fxMenu.addItem(5, "Bandpass Filter (BPF)", true, sl.fxType == SliceChaos::SliceFXType::FilterBP);
    fxMenu.addItem(6, "Notch Filter (NTC)",   true, sl.fxType == SliceChaos::SliceFXType::FilterNotch);
    fxMenu.addItem(7, "Ring Mod (RNG)",       true, sl.fxType == SliceChaos::SliceFXType::RingMod);
    fxMenu.addItem(8, "Comb Delay (CMB)",     true, sl.fxType == SliceChaos::SliceFXType::CombDelay);
    menu.addSubMenu("Set FX", fxMenu);

    // Quick pitch submenu
    juce::PopupMenu pitchMenu;
    static constexpr int kPitchChoices[] = { -24, -12, -7, -5, 0, 5, 7, 12, 24 };
    for (int i = 0; i < 9; ++i) {
        const int st = kPitchChoices[i];
        const juce::String label = (st > 0 ? "+" : "") + juce::String(st) + " st";
        const bool ticked = (static_cast<int>(std::lround(sl.pitchSemitones)) == st);
        pitchMenu.addItem(200 + i, label, true, ticked);
    }
    menu.addSubMenu("Set Pitch", pitchMenu);

    const bool currentlyReversed = sl.reversed;
    menu.showMenuAsync(juce::PopupMenu::Options(), [this, slot, currentlyReversed](int result) {
        if (result >= 1 && result <= 8 && onSetSliceFx) {
            onSetSliceFx(slot, static_cast<SliceChaos::SliceFXType>(result - 1));
        } else if (result == 100 && onSetSliceReversed) {
            onSetSliceReversed(slot, !currentlyReversed);
        } else if (result >= 200 && result < 209 && onSetSlicePitch) {
            static constexpr int kPitchChoices[] = { -24, -12, -7, -5, 0, 5, 7, 12, 24 };
            onSetSlicePitch(slot, static_cast<float>(kPitchChoices[result - 200]));
        }
    });
}

void SliceDisplayComponent::mouseDown(const juce::MouseEvent& e) {
    const int slot = slotAtPosition(e.getPosition());
    if (slot < 0) return;

    if (e.mods.isRightButtonDown()) {
        showSliceContextMenu(slot);
        return;
    }

    if (isInFxBar(e.getPosition())) {
        showFxPopup(slot);
        return;
    }

    if (isInPitchZone(e.getPosition())) {
        dragMode_ = DragMode::PitchVertical;
        dragSourceSlot_ = slot;
        pitchDragStartY_ = static_cast<float>(e.y);
        pitchDragStartValue_ = snapshot_.slices[static_cast<size_t>(slot)].pitchSemitones;
        return;
    }

    // Begin drag-and-drop tile swap
    dragMode_ = DragMode::SwapTile;
    dragSourceSlot_ = slot;
    dragTargetSlot_ = slot;
    repaint();
}

void SliceDisplayComponent::mouseDrag(const juce::MouseEvent& e) {
    if (dragMode_ == DragMode::PitchVertical && dragSourceSlot_ >= 0 && onSetSlicePitch) {
        const float deltaY = pitchDragStartY_ - static_cast<float>(e.y);
        const float step = e.mods.isShiftDown() ? 0.1f : 1.0f;
        const float rawPitch = pitchDragStartValue_ + (deltaY / 4.5f) * step;
        const float snapped = (step >= 1.0f) ? std::round(rawPitch) : rawPitch;
        onSetSlicePitch(dragSourceSlot_, juce::jlimit(-24.0f, 24.0f, snapped));
        return;
    }

    if (dragMode_ == DragMode::SwapTile && dragSourceSlot_ >= 0) {
        const int target = slotAtPosition(e.getPosition());
        if (target != dragTargetSlot_) {
            dragTargetSlot_ = target;
            repaint();
        }
    }
}

void SliceDisplayComponent::mouseUp(const juce::MouseEvent&) {
    if (dragMode_ == DragMode::SwapTile &&
        dragSourceSlot_ >= 0 && dragTargetSlot_ >= 0 &&
        dragSourceSlot_ != dragTargetSlot_ && onSwapSlices) {
        onSwapSlices(dragSourceSlot_, dragTargetSlot_);
    }

    dragMode_ = DragMode::None;
    dragSourceSlot_ = -1;
    dragTargetSlot_ = -1;
    repaint();
}

void SliceDisplayComponent::mouseMove(const juce::MouseEvent& e) {
    const int slot = slotAtPosition(e.getPosition());
    if (slot != hoveredSlot_) {
        hoveredSlot_ = slot;
        repaint();
    }

    if (isInFxBar(e.getPosition())) {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    } else if (isInPitchZone(e.getPosition())) {
        setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
    } else if (slot >= 0) {
        setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    } else {
        setMouseCursor(juce::MouseCursor::NormalCursor);
    }
}

void SliceDisplayComponent::mouseExit(const juce::MouseEvent&) {
    hoveredSlot_ = -1;
    setMouseCursor(juce::MouseCursor::NormalCursor);
    repaint();
}

void SliceDisplayComponent::mouseDoubleClick(const juce::MouseEvent& e) {
    const int slot = slotAtPosition(e.getPosition());
    if (slot < 0 || isInFxBar(e.getPosition())) return;

    if (onSetSliceReversed) {
        const bool curRev = snapshot_.slices[static_cast<size_t>(slot)].reversed;
        onSetSliceReversed(slot, !curRev);
    }
}

void SliceDisplayComponent::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) {
    const int slot = slotAtPosition(e.getPosition());
    if (slot < 0 || !onSetSlicePitch) return;

    const float delta = (wheel.deltaY > 0.0f) ? 1.0f : (wheel.deltaY < 0.0f ? -1.0f : 0.0f);
    if (delta == 0.0f) return;

    const float step = e.mods.isShiftDown() ? 12.0f : 1.0f;
    const float current = snapshot_.slices[static_cast<size_t>(slot)].pitchSemitones;
    const float next = juce::jlimit(-24.0f, 24.0f, std::round(current + delta * step));
    onSetSlicePitch(slot, next);
}

void SliceDisplayComponent::paint(juce::Graphics& g) {
    auto area = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(juce::Colour(0xFF0B0D11));
    g.fillRoundedRectangle(area, 6.0f);

    const int numSlices = juce::jmax(1, snapshot_.numSlices);
    const float sliceW = area.getWidth() / static_cast<float>(numSlices);

    // Highlight currently playing slice
    const int activeStep = juce::jlimit(0, numSlices - 1, snapshot_.currentStep);
    const juce::Rectangle<float> activeRect(
        area.getX() + static_cast<float>(activeStep) * sliceW,
        area.getY(), sliceW, area.getHeight());
    g.setColour(snapshot_.frozen ? SliceChaos::Theme::cyan.withAlpha(0.16f)
                                 : SliceChaos::Theme::accent.withAlpha(0.16f));
    g.fillRect(activeRect);

    // Subtle hover, FX bar tint, and drag highlights
    for (int i = 0; i < numSlices; ++i) {
        const auto& sl = snapshot_.slices[static_cast<size_t>(i)];
        const float sx = area.getX() + static_cast<float>(i) * sliceW;

        if (i == hoveredSlot_ && dragMode_ == DragMode::None) {
            g.setColour(juce::Colours::white.withAlpha(0.05f));
            g.fillRect(sx, area.getY(), sliceW, area.getHeight());
        }

        if (sl.fxType != SliceChaos::SliceFXType::None) {
            g.setColour(SliceChaos::Theme::violet.withAlpha(0.32f));
            g.fillRect(sx, area.getBottom() - kFxBarHeight, sliceW - 1.0f, kFxBarHeight);
        }

        if (i > 0) {
            g.setColour(SliceChaos::Theme::panelBorder.withAlpha(0.85f));
            g.drawVerticalLine(static_cast<int>(sx), area.getY(), area.getBottom());
        }
    }

    // Center line
    const float midY = area.getCentreY() - 8.0f;
    g.setColour(SliceChaos::Theme::panelBorder.withAlpha(0.55f));
    g.drawHorizontalLine(static_cast<int>(midY), area.getX(), area.getRight());

    // Draw captured waveform bars
    const int pts = SliceChaos::DisplaySnapshot::kWaveformPoints;
    const float barW = area.getWidth() / static_cast<float>(pts);
    const float maxAmpH = area.getHeight() * 0.34f;

    for (int i = 0; i < pts; ++i) {
        const float amp = juce::jlimit(0.0f, 1.0f, snapshot_.waveform[static_cast<size_t>(i)]);
        const float h = juce::jmax(2.0f, amp * maxAmpH * 2.0f);
        const float bx = area.getX() + static_cast<float>(i) * barW;
        const int sliceOfBar = juce::jlimit(0, numSlices - 1, (i * numSlices) / pts);
        g.setColour(sliceOfBar == activeStep
                        ? (snapshot_.frozen ? SliceChaos::Theme::cyan : SliceChaos::Theme::accent)
                        : SliceChaos::Theme::accent.withAlpha(0.42f));
        g.fillRect(bx, midY - h * 0.5f, juce::jmax(1.0f, barW - 1.0f), h);
    }

    // Draw per-slice badges (source index, pitch, REV, FX)
    if (sliceW >= 24.0f) {
        g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
        for (int i = 0; i < numSlices; ++i) {
            const auto& sl = snapshot_.slices[static_cast<size_t>(i)];
            const float sx = area.getX() + static_cast<float>(i) * sliceW;

            // Source slice index badge at top
            juce::String topText = "#" + juce::String(sl.sourceSlice + 1);
            if (sl.reversed) topText += "R";
            g.setColour(i == activeStep ? SliceChaos::Theme::accent : SliceChaos::Theme::textPrimary);
            g.drawText(topText, static_cast<int>(sx + 2), static_cast<int>(area.getY() + 3),
                       static_cast<int>(sliceW - 4), 14, juce::Justification::centredLeft, false);

            // Pitch offset badge above FX bar (show "0" lightly on hover so users discover drag/scroll)
            const int st = static_cast<int>(std::lround(sl.pitchSemitones));
            if (st != 0 || i == hoveredSlot_ || (dragMode_ == DragMode::PitchVertical && i == dragSourceSlot_)) {
                const juce::String pText = (st > 0 ? "+" : "") + juce::String(st);
                g.setColour(st == 0 ? SliceChaos::Theme::textMuted.withAlpha(0.8f)
                                    : SliceChaos::Theme::amber);
                g.drawText(pText, static_cast<int>(sx + 2), static_cast<int>(area.getBottom() - 38),
                           static_cast<int>(sliceW - 4), 14, juce::Justification::centred, false);
            }

            // FX short code badge at bottom
            const char* fxName = SliceChaos::fxTypeShortName(sl.fxType);
            g.setColour(sl.fxType == SliceChaos::SliceFXType::None
                            ? SliceChaos::Theme::textMuted.withAlpha(0.55f)
                            : juce::Colour(0xFFE7DAFF));
            g.drawText(fxName, static_cast<int>(sx + 1), static_cast<int>(area.getBottom() - 20),
                       static_cast<int>(sliceW - 2), 18, juce::Justification::centred, false);
        }
    }

    // Highlight active drag-and-drop swap source & target tiles
    if (dragMode_ == DragMode::SwapTile && dragSourceSlot_ >= 0) {
        const float srcX = area.getX() + static_cast<float>(dragSourceSlot_) * sliceW;
        g.setColour(SliceChaos::Theme::amber.withAlpha(0.22f));
        g.fillRect(srcX, area.getY(), sliceW, area.getHeight());
        g.setColour(SliceChaos::Theme::amber);
        g.drawRect(srcX, area.getY(), sliceW, area.getHeight(), 2.0f);

        if (dragTargetSlot_ >= 0 && dragTargetSlot_ != dragSourceSlot_) {
            const float dstX = area.getX() + static_cast<float>(dragTargetSlot_) * sliceW;
            g.setColour(SliceChaos::Theme::accent.withAlpha(0.24f));
            g.fillRect(dstX, area.getY(), sliceW, area.getHeight());
            g.setColour(SliceChaos::Theme::accent);
            g.drawRect(dstX, area.getY(), sliceW, area.getHeight(), 2.5f);
        }
    }

    // Border
    g.setColour(snapshot_.frozen ? SliceChaos::Theme::cyan : SliceChaos::Theme::panelBorder);
    g.drawRoundedRectangle(area, 6.0f, snapshot_.frozen ? 1.8f : 1.0f);
}

SliceChaosAudioProcessorEditor::SliceChaosAudioProcessorEditor(SliceChaosAudioProcessor& p)
    : AudioProcessorEditor(&p), processor_(p) {
    setLookAndFeel(&lookAndFeel_);

    // Wire manual per-slice editing callbacks directly to processor (lock-free)
    sliceDisplay_.onSwapSlices = [this](int a, int b) {
        processor_.swapSlices(a, b);
    };
    sliceDisplay_.onSetSliceFx = [this](int slot, SliceChaos::SliceFXType fx) {
        processor_.setSliceFx(slot, fx);
    };
    sliceDisplay_.onSetSlicePitch = [this](int slot, float st) {
        processor_.setSlicePitchSemitones(slot, st);
    };
    sliceDisplay_.onSetSliceReversed = [this](int slot, bool rev) {
        processor_.setSliceReversed(slot, rev);
    };
    addAndMakeVisible(sliceDisplay_);

    // Action buttons
    syncButton_.setClickingTogglesState(true);
    freezeButton_.setClickingTogglesState(true);
    addAndMakeVisible(syncButton_);
    addAndMakeVisible(freezeButton_);
    addAndMakeVisible(randomizeButton_);
    addAndMakeVisible(reshuffleButton_);

    randomizeButton_.onClick = [this] { processor_.randomizeSeed(); };
    reshuffleButton_.onClick = [this] { processor_.triggerReshuffle(); };

    // ComboBoxes
    divisionBox_.addItemList({ "1/2", "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" }, 1);
    loopLengthBox_.addItemList({ "1 Beat", "2 Beats", "1 Bar (4)" }, 1);
    pitchScaleBox_.addItemList({ "Chromatic", "Oct / 5th", "Min Pent", "Free" }, 1);

    for (auto* box : { &divisionBox_, &loopLengthBox_, &pitchScaleBox_ }) {
        addAndMakeVisible(*box);
    }

    auto setupSmallLabel = [this](juce::Label& lbl, const juce::String& text) {
        lbl.setText(text, juce::dontSendNotification);
        lbl.setJustificationType(juce::Justification::centredLeft);
        lbl.setColour(juce::Label::textColourId, SliceChaos::Theme::textMuted);
        lbl.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        addAndMakeVisible(lbl);
    };

    setupSmallLabel(divisionLabel_, "SLICE DIV");
    setupSmallLabel(loopLengthLabel_, "LOOP LENGTH");
    setupSmallLabel(pitchScaleLabel_, "PITCH SCALE");

    hintLabel_.setText("Drag tile = Swap   |   Click FX = Change   |   Wheel / Drag pitch = ±st   |   Dbl-click = Rev   |   Right-click = Menu",
                       juce::dontSendNotification);
    hintLabel_.setJustificationType(juce::Justification::centredLeft);
    hintLabel_.setColour(juce::Label::textColourId, SliceChaos::Theme::textMuted.withAlpha(0.75f));
    hintLabel_.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::plain)));
    addAndMakeVisible(hintLabel_);

    bpmReadout_.setJustificationType(juce::Justification::centredRight);
    bpmReadout_.setColour(juce::Label::textColourId, SliceChaos::Theme::accent);
    bpmReadout_.setFont(juce::Font(juce::FontOptions(13.0f, juce::Font::bold)));
    addAndMakeVisible(bpmReadout_);

    seedReadout_.setJustificationType(juce::Justification::centredRight);
    seedReadout_.setColour(juce::Label::textColourId, SliceChaos::Theme::violet);
    seedReadout_.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
    addAndMakeVisible(seedReadout_);

    // Configure rotary knobs
    configureKnob(bpmSlider_,         bpmLabel_,         "INT BPM");
    configureKnob(shuffleSlider_,     shuffleLabel_,     "SHUFFLE");
    configureKnob(repeatSlider_,      repeatLabel_,      "REPEAT");
    configureKnob(reverseSlider_,     reverseLabel_,     "REVERSE");
    configureKnob(pitchRangeSlider_,  pitchRangeLabel_,  "PITCH ST", true);
    configureKnob(pitchChanceSlider_, pitchChanceLabel_, "PITCH %", true);
    configureKnob(fxChanceSlider_,    fxChanceLabel_,    "FX %", true);
    configureKnob(fxIntensitySlider_, fxIntensityLabel_, "FX AMT", true);
    configureKnob(declickSlider_,     declickLabel_,     "DECLICK");
    configureKnob(dryWetSlider_,      dryWetLabel_,      "MIX");
    configureKnob(outputSlider_,      outputLabel_,      "OUTPUT");

    // APVTS attachments
    auto& apvts = processor_.getAPVTS();
    syncAttach_       = std::make_unique<ButtonAttach>(apvts, SliceChaos::ParamIDs::syncToHost, syncButton_);
    freezeAttach_     = std::make_unique<ButtonAttach>(apvts, SliceChaos::ParamIDs::freeze, freezeButton_);
    divisionAttach_   = std::make_unique<ComboAttach>(apvts, SliceChaos::ParamIDs::division, divisionBox_);
    loopLengthAttach_ = std::make_unique<ComboAttach>(apvts, SliceChaos::ParamIDs::loopLength, loopLengthBox_);
    pitchScaleAttach_ = std::make_unique<ComboAttach>(apvts, SliceChaos::ParamIDs::pitchScale, pitchScaleBox_);

    bpmAttach_         = std::make_unique<SliderAttach>(apvts, SliceChaos::ParamIDs::internalBpm, bpmSlider_);
    shuffleAttach_     = std::make_unique<SliderAttach>(apvts, SliceChaos::ParamIDs::shuffle, shuffleSlider_);
    repeatAttach_      = std::make_unique<SliderAttach>(apvts, SliceChaos::ParamIDs::repeat, repeatSlider_);
    reverseAttach_     = std::make_unique<SliderAttach>(apvts, SliceChaos::ParamIDs::reverse, reverseSlider_);
    pitchRangeAttach_  = std::make_unique<SliderAttach>(apvts, SliceChaos::ParamIDs::pitchRange, pitchRangeSlider_);
    pitchChanceAttach_ = std::make_unique<SliderAttach>(apvts, SliceChaos::ParamIDs::pitchChance, pitchChanceSlider_);
    fxChanceAttach_    = std::make_unique<SliderAttach>(apvts, SliceChaos::ParamIDs::fxChance, fxChanceSlider_);
    fxIntensityAttach_ = std::make_unique<SliderAttach>(apvts, SliceChaos::ParamIDs::fxIntensity, fxIntensitySlider_);
    declickAttach_     = std::make_unique<SliderAttach>(apvts, SliceChaos::ParamIDs::declickMs, declickSlider_);
    dryWetAttach_      = std::make_unique<SliderAttach>(apvts, SliceChaos::ParamIDs::dryWet, dryWetSlider_);
    outputAttach_      = std::make_unique<SliderAttach>(apvts, SliceChaos::ParamIDs::outputGain, outputSlider_);

    setSize(860, 456);
    startTimerHz(30);
}

SliceChaosAudioProcessorEditor::~SliceChaosAudioProcessorEditor() {
    stopTimer();
    setLookAndFeel(nullptr);
}

void SliceChaosAudioProcessorEditor::configureKnob(
    juce::Slider& slider, juce::Label& label,
    const juce::String& text, bool violetAccent) {
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 56, 16);
    slider.setColour(juce::Slider::textBoxTextColourId, SliceChaos::Theme::textPrimary);
    slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    if (violetAccent) {
        slider.getProperties().set("accentViolet", true);
    }
    addAndMakeVisible(slider);

    label.setText(text, juce::dontSendNotification);
    label.setJustificationType(juce::Justification::centred);
    label.setColour(juce::Label::textColourId, SliceChaos::Theme::textMuted);
    label.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
    addAndMakeVisible(label);
}

void SliceChaosAudioProcessorEditor::timerCallback() {
    const auto snap = processor_.getDisplaySnapshot();
    sliceDisplay_.updateSnapshot(snap);
    bpmReadout_.setText(juce::String(snap.currentBpm, 1) + " BPM", juce::dontSendNotification);
    seedReadout_.setText(snap.manualMode ? ("CUSTOM #" + juce::String(snap.activeSeed))
                                         : ("SEED #" + juce::String(snap.activeSeed)),
                         juce::dontSendNotification);
}

void SliceChaosAudioProcessorEditor::paint(juce::Graphics& g) {
    g.fillAll(SliceChaos::Theme::bg);

    // Header bar
    g.setColour(SliceChaos::Theme::panel);
    g.fillRect(0, 0, getWidth(), 54);
    g.setColour(SliceChaos::Theme::panelBorder);
    g.drawHorizontalLine(54, 0.0f, static_cast<float>(getWidth()));

    // Title
    g.setColour(SliceChaos::Theme::accent);
    g.setFont(juce::Font(juce::FontOptions(22.0f, juce::Font::bold)));
    g.drawText("SLICECHAOS", 18, 10, 175, 24, juce::Justification::centredLeft);

    g.setColour(SliceChaos::Theme::textMuted);
    g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::plain)));
    g.drawText("DUBSTEP BASS SLICER / PITCH / FX", 18, 33, 220, 14, juce::Justification::centredLeft);

    // Controls container panel
    const juce::Rectangle<float> ctrlPanel(16.0f, 242.0f, static_cast<float>(getWidth() - 32), 196.0f);
    g.setColour(SliceChaos::Theme::panel);
    g.fillRoundedRectangle(ctrlPanel, 8.0f);
    g.setColour(SliceChaos::Theme::panelBorder);
    g.drawRoundedRectangle(ctrlPanel, 8.0f, 1.0f);
}

void SliceChaosAudioProcessorEditor::resized() {
    // Header controls
    bpmReadout_.setBounds(getWidth() - 134, 10, 118, 18);
    seedReadout_.setBounds(getWidth() - 134, 28, 118, 16);

    randomizeButton_.setBounds(250, 12, 134, 30);
    reshuffleButton_.setBounds(392, 12, 102, 30);
    freezeButton_.setBounds(502, 12, 92, 30);
    syncButton_.setBounds(602, 12, 102, 30);

    // Waveform / Slice display + interaction hint strip
    sliceDisplay_.setBounds(16, 66, getWidth() - 32, 148);
    hintLabel_.setBounds(20, 218, getWidth() - 40, 18);

    // Top row selectors inside panel
    const int py = 256;
    divisionLabel_.setBounds(32, py, 100, 14);
    divisionBox_.setBounds(32, py + 16, 120, 26);

    loopLengthLabel_.setBounds(170, py, 110, 14);
    loopLengthBox_.setBounds(170, py + 16, 130, 26);

    pitchScaleLabel_.setBounds(318, py, 110, 14);
    pitchScaleBox_.setBounds(318, py + 16, 135, 26);

    // Rotary knobs row with balanced 25px left/right margins
    auto placeKnob = [](juce::Slider& s, juce::Label& l, int x, int y, int w, int h) {
        l.setBounds(x, y, w, 14);
        s.setBounds(x, y + 14, w, h - 14);
    };

    const int knobW = 70;
    const int knobH = 88;
    const int gap = 4;
    const int startX = 25;
    const int rowY1 = 320;

    placeKnob(bpmSlider_,         bpmLabel_,         startX + 0 * (knobW + gap),  rowY1, knobW, knobH);
    placeKnob(shuffleSlider_,     shuffleLabel_,     startX + 1 * (knobW + gap),  rowY1, knobW, knobH);
    placeKnob(repeatSlider_,      repeatLabel_,      startX + 2 * (knobW + gap),  rowY1, knobW, knobH);
    placeKnob(reverseSlider_,     reverseLabel_,     startX + 3 * (knobW + gap),  rowY1, knobW, knobH);

    placeKnob(pitchRangeSlider_,  pitchRangeLabel_,  startX + 4 * (knobW + gap),  rowY1, knobW, knobH);
    placeKnob(pitchChanceSlider_, pitchChanceLabel_, startX + 5 * (knobW + gap),  rowY1, knobW, knobH);
    placeKnob(fxChanceSlider_,    fxChanceLabel_,    startX + 6 * (knobW + gap),  rowY1, knobW, knobH);
    placeKnob(fxIntensitySlider_, fxIntensityLabel_, startX + 7 * (knobW + gap),  rowY1, knobW, knobH);

    placeKnob(declickSlider_,     declickLabel_,     startX + 8 * (knobW + gap),  rowY1, knobW, knobH);
    placeKnob(dryWetSlider_,      dryWetLabel_,      startX + 9 * (knobW + gap),  rowY1, knobW, knobH);
    placeKnob(outputSlider_,      outputLabel_,      startX + 10 * (knobW + gap), rowY1, knobW, knobH);
}
