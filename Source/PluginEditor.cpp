#include "PluginEditor.h"

namespace {
    constexpr float kFxBarHeight = 22.0f;
    constexpr float kPitchZoneTopOffset = 40.0f;
}

// ============================================================================
// SliceDisplayComponent
// ============================================================================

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

void SliceDisplayComponent::showMultiFxPopup(int slot) {
    if (slot < 0 || slot >= snapshot_.numSlices || !onToggleFxBit) return;

    const auto& sl = snapshot_.slices[static_cast<size_t>(slot)];
    const uint32_t mask = sl.fxMask;

    juce::PopupMenu menu;
    menu.addSectionHeader("Slice #" + juce::String(slot + 1) + " Multi-FX (stack any)");
    menu.addItem(1, "Foldback / Dist (FLD)", true, (mask & SliceChaos::FXBit::Fold) != 0);
    menu.addItem(2, "Bitcrusher (BIT)",      true, (mask & SliceChaos::FXBit::Bitcrush) != 0);
    menu.addItem(3, "Resonant Filter (FLT)", true, (mask & SliceChaos::FXBit::Filter) != 0);
    menu.addItem(4, "Ring Mod (RNG)",        true, (mask & SliceChaos::FXBit::RingMod) != 0);
    menu.addItem(5, "Comb Delay (CMB)",      true, (mask & SliceChaos::FXBit::CombDelay) != 0);
    menu.addSeparator();

    juce::PopupMenu fltMenu;
    fltMenu.addItem(10, "Lowpass (LPF)",  true, sl.filterMode == SliceChaos::FilterMode::LP);
    fltMenu.addItem(11, "Bandpass (BPF)", true, sl.filterMode == SliceChaos::FilterMode::BP);
    fltMenu.addItem(12, "Notch (NTC)",    true, sl.filterMode == SliceChaos::FilterMode::Notch);
    menu.addSubMenu("Filter Mode", fltMenu);

    menu.showMenuAsync(juce::PopupMenu::Options(), [this, slot](int result) {
        if (result == 1 && onToggleFxBit)      onToggleFxBit(slot, SliceChaos::FXBit::Fold);
        else if (result == 2 && onToggleFxBit) onToggleFxBit(slot, SliceChaos::FXBit::Bitcrush);
        else if (result == 3 && onToggleFxBit) onToggleFxBit(slot, SliceChaos::FXBit::Filter);
        else if (result == 4 && onToggleFxBit) onToggleFxBit(slot, SliceChaos::FXBit::RingMod);
        else if (result == 5 && onToggleFxBit) onToggleFxBit(slot, SliceChaos::FXBit::CombDelay);
        else if (result >= 10 && result <= 12 && onSetFilterMode) {
            onSetFilterMode(slot, static_cast<SliceChaos::FilterMode>(result - 10));
        }
    });
}

void SliceDisplayComponent::showSliceContextMenu(int slot) {
    if (slot < 0 || slot >= snapshot_.numSlices) return;

    const auto& sl = snapshot_.slices[static_cast<size_t>(slot)];
    const uint32_t mask = sl.fxMask;

    juce::PopupMenu menu;
    menu.addSectionHeader("Slice #" + juce::String(slot + 1)
                          + (sl.useCustomRegion ? " [Custom Region]" : (" (src #" + juce::String(sl.sourceSlice + 1) + ")")));

    menu.addItem(100, "Reverse", true, sl.reversed);
    menu.addItem(101, "Edit Waveform Region...", true, false);
    menu.addItem(102, "Delete Slice", snapshot_.numSlices > 1, false);
    menu.addSeparator();

    juce::PopupMenu fxMenu;
    fxMenu.addItem(1, "Foldback / Dist (FLD)", true, (mask & SliceChaos::FXBit::Fold) != 0);
    fxMenu.addItem(2, "Bitcrusher (BIT)",      true, (mask & SliceChaos::FXBit::Bitcrush) != 0);
    fxMenu.addItem(3, "Resonant Filter (FLT)", true, (mask & SliceChaos::FXBit::Filter) != 0);
    fxMenu.addItem(4, "Ring Mod (RNG)",        true, (mask & SliceChaos::FXBit::RingMod) != 0);
    fxMenu.addItem(5, "Comb Delay (CMB)",      true, (mask & SliceChaos::FXBit::CombDelay) != 0);
    menu.addSubMenu("Toggle Multi-FX", fxMenu);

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
        if (result == 1 && onToggleFxBit)      onToggleFxBit(slot, SliceChaos::FXBit::Fold);
        else if (result == 2 && onToggleFxBit) onToggleFxBit(slot, SliceChaos::FXBit::Bitcrush);
        else if (result == 3 && onToggleFxBit) onToggleFxBit(slot, SliceChaos::FXBit::Filter);
        else if (result == 4 && onToggleFxBit) onToggleFxBit(slot, SliceChaos::FXBit::RingMod);
        else if (result == 5 && onToggleFxBit) onToggleFxBit(slot, SliceChaos::FXBit::CombDelay);
        else if (result == 100 && onSetSliceReversed) onSetSliceReversed(slot, !currentlyReversed);
        else if (result == 101 && onRequestEditRegion) onRequestEditRegion(slot);
        else if (result == 102 && onRequestDeleteSlice) onRequestDeleteSlice(slot);
        else if (result >= 200 && result < 209 && onSetSlicePitch) {
            static constexpr int kPitchChoices[] = { -24, -12, -7, -5, 0, 5, 7, 12, 24 };
            onSetSlicePitch(slot, static_cast<float>(kPitchChoices[result - 200]));
        }
    });
}

void SliceDisplayComponent::mouseDown(const juce::MouseEvent& e) {
    const int slot = slotAtPosition(e.getPosition());
    if (slot < 0) return;

    selectedSlot_ = slot;
    if (onSelectSlot) onSelectSlot(slot);

    if (e.mods.isRightButtonDown()) {
        showSliceContextMenu(slot);
        return;
    }

    if (isInFxBar(e.getPosition())) {
        showMultiFxPopup(slot);
        return;
    }

    if (isInPitchZone(e.getPosition())) {
        dragMode_ = DragMode::PitchVertical;
        dragSourceSlot_ = slot;
        pitchDragStartY_ = static_cast<float>(e.y);
        pitchDragStartValue_ = snapshot_.slices[static_cast<size_t>(slot)].pitchSemitones;
        return;
    }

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
        selectedSlot_ = dragTargetSlot_;
        if (onSelectSlot) onSelectSlot(selectedSlot_);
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

    // Active playhead highlight
    const int activeStep = juce::jlimit(0, numSlices - 1, snapshot_.currentStep);
    g.setColour(snapshot_.frozen ? SliceChaos::Theme::cyan.withAlpha(0.14f)
                                 : SliceChaos::Theme::accent.withAlpha(0.14f));
    g.fillRect(area.getX() + static_cast<float>(activeStep) * sliceW,
               area.getY(), sliceW, area.getHeight());

    // Per-slice hover, length-trim shade, gain indicator bar, FX bar tint
    for (int i = 0; i < numSlices; ++i) {
        const auto& sl = snapshot_.slices[static_cast<size_t>(i)];
        const float sx = area.getX() + static_cast<float>(i) * sliceW;

        if (i == hoveredSlot_ && dragMode_ == DragMode::None) {
            g.setColour(juce::Colours::white.withAlpha(0.05f));
            g.fillRect(sx, area.getY(), sliceW, area.getHeight());
        }

        // Visual trim mask when slice is shortened (lengthRatio < 0.99)
        if (sl.lengthRatio < 0.99f) {
            const float activeW = sliceW * juce::jlimit(0.05f, 1.0f, sl.lengthRatio);
            g.setColour(juce::Colours::black.withAlpha(0.55f));
            g.fillRect(sx + activeW, area.getY(), sliceW - activeW, area.getHeight() - kFxBarHeight);
        }

        // Subtle top volume bar (gain 0..2.0)
        const float gainNorm = juce::jlimit(0.0f, 1.0f, sl.gain * 0.5f);
        g.setColour(sl.gain > 1.05f ? SliceChaos::Theme::amber.withAlpha(0.85f)
                                    : SliceChaos::Theme::cyan.withAlpha(0.75f));
        g.fillRect(sx + 1.0f, area.getY() + 1.0f, (sliceW - 2.0f) * gainNorm, 2.5f);

        // Multi-FX bottom bar tint
        if (sl.fxMask != SliceChaos::FXBit::None) {
            const int fxCount = SliceChaos::countActiveFx(sl.fxMask);
            g.setColour(SliceChaos::Theme::violet.withAlpha(fxCount > 1 ? 0.48f : 0.30f));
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

    // Waveform bars
    const int pts = SliceChaos::DisplaySnapshot::kWaveformPoints;
    const float barW = area.getWidth() / static_cast<float>(pts);
    const float maxAmpH = area.getHeight() * 0.33f;

    for (int i = 0; i < pts; ++i) {
        const float amp = juce::jlimit(0.0f, 1.0f, snapshot_.waveform[static_cast<size_t>(i)]);
        const float h = juce::jmax(2.0f, amp * maxAmpH * 2.0f);
        const float bx = area.getX() + static_cast<float>(i) * barW;
        const int sliceOfBar = juce::jlimit(0, numSlices - 1, (i * numSlices) / pts);
        g.setColour(sliceOfBar == activeStep
                        ? (snapshot_.frozen ? SliceChaos::Theme::cyan : SliceChaos::Theme::accent)
                        : SliceChaos::Theme::accent.withAlpha(0.40f));
        g.fillRect(bx, midY - h * 0.5f, juce::jmax(1.0f, barW - 1.0f), h);
    }

    // Per-slice badges
    if (sliceW >= 22.0f) {
        g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
        for (int i = 0; i < numSlices; ++i) {
            const auto& sl = snapshot_.slices[static_cast<size_t>(i)];
            const float sx = area.getX() + static_cast<float>(i) * sliceW;

            juce::String topText = sl.useCustomRegion ? "C" : ("#" + juce::String(sl.sourceSlice + 1));
            if (sl.reversed) topText += "R";
            g.setColour(sl.useCustomRegion ? SliceChaos::Theme::cyan
                                           : (i == activeStep ? SliceChaos::Theme::accent : SliceChaos::Theme::textPrimary));
            g.drawText(topText, static_cast<int>(sx + 2), static_cast<int>(area.getY() + 5),
                       static_cast<int>(sliceW - 4), 13, juce::Justification::centredLeft, false);

            const int st = static_cast<int>(std::lround(sl.pitchSemitones));
            if (st != 0 || i == hoveredSlot_ || (dragMode_ == DragMode::PitchVertical && i == dragSourceSlot_)) {
                const juce::String pText = (st > 0 ? "+" : "") + juce::String(st);
                g.setColour(st == 0 ? SliceChaos::Theme::textMuted.withAlpha(0.75f)
                                    : SliceChaos::Theme::amber);
                g.drawText(pText, static_cast<int>(sx + 1), static_cast<int>(area.getBottom() - 38),
                           static_cast<int>(sliceW - 2), 14, juce::Justification::centred, false);
            }

            const std::string fxStr = SliceChaos::fxMaskShortLabel(sl.fxMask, sl.filterMode);
            g.setColour(sl.fxMask == SliceChaos::FXBit::None
                            ? SliceChaos::Theme::textMuted.withAlpha(0.55f)
                            : juce::Colour(0xFFF0E6FF));
            g.drawText(juce::String(fxStr), static_cast<int>(sx + 1), static_cast<int>(area.getBottom() - 20),
                       static_cast<int>(sliceW - 2), 18, juce::Justification::centred, false);
        }
    }

    // Selected slice crisp outline
    if (selectedSlot_ >= 0 && selectedSlot_ < numSlices) {
        const float sx = area.getX() + static_cast<float>(selectedSlot_) * sliceW;
        g.setColour(SliceChaos::Theme::cyan.withAlpha(0.95f));
        g.drawRect(sx + 0.5f, area.getY() + 0.5f, sliceW - 1.0f, area.getHeight() - 1.0f, 1.8f);
    }

    // Drag-and-drop swap highlight
    if (dragMode_ == DragMode::SwapTile && dragSourceSlot_ >= 0) {
        const float srcX = area.getX() + static_cast<float>(dragSourceSlot_) * sliceW;
        g.setColour(SliceChaos::Theme::amber.withAlpha(0.22f));
        g.fillRect(srcX, area.getY(), sliceW, area.getHeight());
        g.setColour(SliceChaos::Theme::amber);
        g.drawRect(srcX, area.getY(), sliceW, area.getHeight(), 2.0f);

        if (dragTargetSlot_ >= 0 && dragTargetSlot_ != dragSourceSlot_) {
            const float dstX = area.getX() + static_cast<float>(dragTargetSlot_) * sliceW;
            g.setColour(SliceChaos::Theme::accent.withAlpha(0.25f));
            g.fillRect(dstX, area.getY(), sliceW, area.getHeight());
            g.setColour(SliceChaos::Theme::accent);
            g.drawRect(dstX, area.getY(), sliceW, area.getHeight(), 2.5f);
        }
    }

    g.setColour(snapshot_.frozen ? SliceChaos::Theme::cyan : SliceChaos::Theme::panelBorder);
    g.drawRoundedRectangle(area, 6.0f, snapshot_.frozen ? 1.8f : 1.0f);
}

// ============================================================================
// RegionPickerOverlay
// ============================================================================

RegionPickerOverlay::RegionPickerOverlay() {
    titleLabel_.setText("SELECT WAVEFORM REGION", juce::dontSendNotification);
    titleLabel_.setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::bold)));
    titleLabel_.setColour(juce::Label::textColourId, SliceChaos::Theme::accent);
    addAndMakeVisible(titleLabel_);

    infoLabel_.setJustificationType(juce::Justification::centredRight);
    infoLabel_.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::bold)));
    infoLabel_.setColour(juce::Label::textColourId, SliceChaos::Theme::textPrimary);
    addAndMakeVisible(infoLabel_);

    confirmButton_.onClick = [this] {
        setVisible(false);
        if (onConfirm) onConfirm(startNorm_, endNorm_, addMode_);
    };
    cancelButton_.onClick = [this] {
        setVisible(false);
    };

    addAndMakeVisible(confirmButton_);
    addAndMakeVisible(cancelButton_);
}

void RegionPickerOverlay::open(const SliceChaos::DisplaySnapshot& snap, int targetSlot, bool addMode) {
    waveform_ = snap.waveform;
    targetSlot_ = targetSlot;
    addMode_ = addMode;

    if (!addMode && targetSlot >= 0 && targetSlot < snap.numSlices) {
        const auto& sl = snap.slices[static_cast<size_t>(targetSlot)];
        if (sl.useCustomRegion) {
            startNorm_ = sl.regionStart;
            endNorm_ = sl.regionEnd;
        } else {
            const float n = static_cast<float>(juce::jmax(1, snap.numSlices));
            startNorm_ = static_cast<float>(sl.sourceSlice) / n;
            endNorm_ = static_cast<float>(sl.sourceSlice + 1) / n;
        }
        titleLabel_.setText("EDIT SLICE #" + juce::String(targetSlot + 1) + " REGION", juce::dontSendNotification);
        confirmButton_.setButtonText("APPLY REGION");
    } else {
        startNorm_ = 0.0f;
        endNorm_ = 0.25f;
        titleLabel_.setText("ADD CUSTOM SLICE — DRAG REGION", juce::dontSendNotification);
        confirmButton_.setButtonText("ADD SLICE");
    }

    setVisible(true);
    toFront(true);
    repaint();
}

juce::Rectangle<float> RegionPickerOverlay::getWaveArea() const {
    return juce::Rectangle<float>(24.0f, 54.0f, static_cast<float>(getWidth() - 48), static_cast<float>(getHeight() - 116));
}

float RegionPickerOverlay::xToNorm(float x) const {
    const auto wa = getWaveArea();
    return juce::jlimit(0.0f, 1.0f, (x - wa.getX()) / juce::jmax(1.0f, wa.getWidth()));
}

void RegionPickerOverlay::mouseDown(const juce::MouseEvent& e) {
    const auto wa = getWaveArea();
    if (!wa.contains(e.position)) return;

    const float sx = wa.getX() + startNorm_ * wa.getWidth();
    const float ex = wa.getX() + endNorm_ * wa.getWidth();

    if (std::abs(e.position.x - sx) < 10.0f) {
        dragHandle_ = Handle::Start;
    } else if (std::abs(e.position.x - ex) < 10.0f) {
        dragHandle_ = Handle::End;
    } else {
        dragHandle_ = Handle::DrawNew;
        drawAnchorNorm_ = xToNorm(e.position.x);
        startNorm_ = drawAnchorNorm_;
        endNorm_ = juce::jmin(1.0f, drawAnchorNorm_ + 0.02f);
    }
    repaint();
}

void RegionPickerOverlay::mouseDrag(const juce::MouseEvent& e) {
    const float n = xToNorm(e.position.x);
    if (dragHandle_ == Handle::Start) {
        startNorm_ = juce::jlimit(0.0f, endNorm_ - 0.02f, n);
    } else if (dragHandle_ == Handle::End) {
        endNorm_ = juce::jlimit(startNorm_ + 0.02f, 1.0f, n);
    } else if (dragHandle_ == Handle::DrawNew) {
        startNorm_ = juce::jmin(drawAnchorNorm_, n);
        endNorm_ = juce::jmax(drawAnchorNorm_, n);
        if (endNorm_ - startNorm_ < 0.02f) {
            endNorm_ = juce::jmin(1.0f, startNorm_ + 0.02f);
        }
    }
    repaint();
}

void RegionPickerOverlay::mouseUp(const juce::MouseEvent&) {
    dragHandle_ = Handle::None;
}

void RegionPickerOverlay::paint(juce::Graphics& g) {
    // Modal dark backdrop
    g.fillAll(juce::Colours::black.withAlpha(0.72f));

    auto box = getLocalBounds().toFloat().reduced(2.0f);
    g.setColour(juce::Colour(0xFF131720));
    g.fillRoundedRectangle(box, 10.0f);
    g.setColour(SliceChaos::Theme::cyan);
    g.drawRoundedRectangle(box, 10.0f, 1.6f);

    const auto wa = getWaveArea();
    g.setColour(juce::Colour(0xFF0A0C10));
    g.fillRoundedRectangle(wa, 6.0f);

    // Waveform bars
    const int pts = SliceChaos::DisplaySnapshot::kWaveformPoints;
    const float barW = wa.getWidth() / static_cast<float>(pts);
    const float midY = wa.getCentreY();
    const float maxH = wa.getHeight() * 0.44f;

    for (int i = 0; i < pts; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(pts);
        const bool inside = (t >= startNorm_ && t <= endNorm_);
        const float amp = juce::jlimit(0.0f, 1.0f, waveform_[static_cast<size_t>(i)]);
        const float h = juce::jmax(2.0f, amp * maxH * 2.0f);
        g.setColour(inside ? SliceChaos::Theme::accent : SliceChaos::Theme::textMuted.withAlpha(0.32f));
        g.fillRect(wa.getX() + static_cast<float>(i) * barW, midY - h * 0.5f, juce::jmax(1.0f, barW - 1.0f), h);
    }

    // Selected region tint & draggable handles
    const float sx = wa.getX() + startNorm_ * wa.getWidth();
    const float ex = wa.getX() + endNorm_ * wa.getWidth();
    g.setColour(SliceChaos::Theme::cyan.withAlpha(0.16f));
    g.fillRect(sx, wa.getY(), ex - sx, wa.getHeight());
    g.setColour(SliceChaos::Theme::cyan);
    g.drawVerticalLine(static_cast<int>(sx), wa.getY(), wa.getBottom());
    g.drawVerticalLine(static_cast<int>(ex), wa.getY(), wa.getBottom());
    g.fillRect(sx - 3.0f, wa.getY(), 6.0f, 18.0f);
    g.fillRect(ex - 3.0f, wa.getY(), 6.0f, 18.0f);

    g.setColour(SliceChaos::Theme::panelBorder);
    g.drawRoundedRectangle(wa, 6.0f, 1.0f);

    const int sPct = static_cast<int>(std::lround(startNorm_ * 100.0f));
    const int ePct = static_cast<int>(std::lround(endNorm_ * 100.0f));
    infoLabel_.setText("START " + juce::String(sPct) + "%   |   END " + juce::String(ePct)
                       + "%   |   LEN " + juce::String(ePct - sPct) + "%",
                       juce::dontSendNotification);
}

void RegionPickerOverlay::resized() {
    titleLabel_.setBounds(24, 16, 360, 26);
    infoLabel_.setBounds(getWidth() - 320, 18, 296, 22);
    confirmButton_.setBounds(getWidth() - 252, getHeight() - 48, 122, 32);
    cancelButton_.setBounds(getWidth() - 122, getHeight() - 48, 98, 32);
}

// ============================================================================
// SliceChaosAudioProcessorEditor
// ============================================================================

SliceChaosAudioProcessorEditor::SliceChaosAudioProcessorEditor(SliceChaosAudioProcessor& p)
    : AudioProcessorEditor(&p), processor_(p) {
    setLookAndFeel(&lookAndFeel_);

    // Wire display interactions
    sliceDisplay_.onSelectSlot = [this](int slot) {
        selectedSlot_ = slot;
        syncInspectorFromSnapshot(processor_.getDisplaySnapshot());
    };
    sliceDisplay_.onSwapSlices = [this](int a, int b) {
        processor_.swapSlices(a, b);
    };
    sliceDisplay_.onToggleFxBit = [this](int slot, uint32_t bit) {
        processor_.toggleSliceFxBit(slot, bit);
    };
    sliceDisplay_.onSetFilterMode = [this](int slot, SliceChaos::FilterMode m) {
        processor_.setSliceFilterMode(slot, m);
    };
    sliceDisplay_.onSetSlicePitch = [this](int slot, float st) {
        processor_.setSlicePitchSemitones(slot, st);
    };
    sliceDisplay_.onSetSliceReversed = [this](int slot, bool rev) {
        processor_.setSliceReversed(slot, rev);
    };
    sliceDisplay_.onRequestEditRegion = [this](int slot) {
        selectedSlot_ = slot;
        regionPicker_.open(processor_.getDisplaySnapshot(), slot, false);
    };
    sliceDisplay_.onRequestDeleteSlice = [this](int slot) {
        processor_.removeSlice(slot);
        selectedSlot_ = juce::jmax(0, selectedSlot_ - 1);
    };
    addAndMakeVisible(sliceDisplay_);

    // Header buttons
    syncButton_.setClickingTogglesState(true);
    freezeButton_.setClickingTogglesState(true);
    addAndMakeVisible(syncButton_);
    addAndMakeVisible(freezeButton_);
    addAndMakeVisible(randomizeButton_);
    addAndMakeVisible(reshuffleButton_);

    randomizeButton_.onClick = [this] { processor_.randomizeSeed(); };
    reshuffleButton_.onClick = [this] { processor_.triggerReshuffle(); };

    // Selected-slice Inspector controls
    inspSlotLabel_.setText("SLICE #1", juce::dontSendNotification);
    inspSlotLabel_.setColour(juce::Label::textColourId, SliceChaos::Theme::cyan);
    inspSlotLabel_.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
    addAndMakeVisible(inspSlotLabel_);

    addSliceButton_.onClick = [this] {
        regionPicker_.open(processor_.getDisplaySnapshot(), selectedSlot_, true);
    };
    editRegionButton_.onClick = [this] {
        regionPicker_.open(processor_.getDisplaySnapshot(), selectedSlot_, false);
    };
    deleteSliceButton_.onClick = [this] {
        processor_.removeSlice(selectedSlot_);
        selectedSlot_ = juce::jmax(0, selectedSlot_ - 1);
    };
    revToggleButton_.setClickingTogglesState(true);
    revToggleButton_.onClick = [this] {
        if (!updatingInspector_) processor_.setSliceReversed(selectedSlot_, revToggleButton_.getToggleState());
    };

    addAndMakeVisible(addSliceButton_);
    addAndMakeVisible(editRegionButton_);
    addAndMakeVisible(deleteSliceButton_);
    addAndMakeVisible(revToggleButton_);

    // Multi-FX chip toggle buttons
    auto setupFxChip = [this](juce::TextButton& btn, uint32_t bit) {
        btn.setClickingTogglesState(true);
        btn.setColour(juce::TextButton::buttonOnColourId, SliceChaos::Theme::violet);
        btn.setColour(juce::TextButton::textColourOnId, juce::Colours::white);
        btn.onClick = [this, bit] {
            if (!updatingInspector_) processor_.toggleSliceFxBit(selectedSlot_, bit);
        };
        addAndMakeVisible(btn);
    };
    setupFxChip(fxFoldBtn_, SliceChaos::FXBit::Fold);
    setupFxChip(fxBitBtn_,  SliceChaos::FXBit::Bitcrush);
    setupFxChip(fxFltBtn_,  SliceChaos::FXBit::Filter);
    setupFxChip(fxRingBtn_, SliceChaos::FXBit::RingMod);
    setupFxChip(fxCombBtn_, SliceChaos::FXBit::CombDelay);

    inspFilterModeBox_.addItemList({ "LPF", "BPF", "NTC" }, 1);
    inspFilterModeBox_.onChange = [this] {
        if (!updatingInspector_) {
            const int idx = juce::jlimit(0, 2, inspFilterModeBox_.getSelectedItemIndex());
            processor_.setSliceFilterMode(selectedSlot_, static_cast<SliceChaos::FilterMode>(idx));
        }
    };
    addAndMakeVisible(inspFilterModeBox_);

    // Inspector horizontal sliders
    configureInspectorSlider(inspGainSlider_,  inspGainLabel_,  "GAIN",  0.0, 2.0, 0.01);
    configureInspectorSlider(inspLenSlider_,   inspLenLabel_,   "LEN %", 5.0, 100.0, 1.0);
    configureInspectorSlider(inspFxIntSlider_, inspFxIntLabel_, "FX %",  0.0, 100.0, 1.0);
    configureInspectorSlider(inspPitchSlider_, inspPitchLabel_, "PITCH", -24.0, 24.0, 1.0);

    inspGainSlider_.onValueChange = [this] {
        if (!updatingInspector_) processor_.setSliceGain(selectedSlot_, static_cast<float>(inspGainSlider_.getValue()));
    };
    inspLenSlider_.onValueChange = [this] {
        if (!updatingInspector_) processor_.setSliceLength(selectedSlot_, static_cast<float>(inspLenSlider_.getValue()) * 0.01f);
    };
    inspFxIntSlider_.onValueChange = [this] {
        if (!updatingInspector_) processor_.setSliceFxIntensity(selectedSlot_, static_cast<float>(inspFxIntSlider_.getValue()) * 0.01f);
    };
    inspPitchSlider_.onValueChange = [this] {
        if (!updatingInspector_) processor_.setSlicePitchSemitones(selectedSlot_, static_cast<float>(inspPitchSlider_.getValue()));
    };

    // Global selectors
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

    bpmReadout_.setJustificationType(juce::Justification::centredRight);
    bpmReadout_.setColour(juce::Label::textColourId, SliceChaos::Theme::accent);
    bpmReadout_.setFont(juce::Font(juce::FontOptions(13.0f, juce::Font::bold)));
    addAndMakeVisible(bpmReadout_);

    seedReadout_.setJustificationType(juce::Justification::centredRight);
    seedReadout_.setColour(juce::Label::textColourId, SliceChaos::Theme::violet);
    seedReadout_.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
    addAndMakeVisible(seedReadout_);

    // Global rotary knobs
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

    // Region Picker modal overlay
    regionPicker_.onConfirm = [this](float startNorm, float endNorm, bool isAddMode) {
        if (isAddMode) {
            const int added = processor_.addCustomSlice(startNorm, endNorm);
            if (added >= 0) {
                selectedSlot_ = added;
                sliceDisplay_.setSelectedSlot(added);
            }
        } else {
            processor_.setSliceCustomRegion(selectedSlot_, startNorm, endNorm);
        }
    };
    addChildComponent(regionPicker_);

    setSize(880, 534);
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
    if (violetAccent) slider.getProperties().set("accentViolet", true);
    addAndMakeVisible(slider);

    label.setText(text, juce::dontSendNotification);
    label.setJustificationType(juce::Justification::centred);
    label.setColour(juce::Label::textColourId, SliceChaos::Theme::textMuted);
    label.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
    addAndMakeVisible(label);
}

void SliceChaosAudioProcessorEditor::configureInspectorSlider(
    juce::Slider& slider, juce::Label& label,
    const juce::String& text, double minV, double maxV, double step) {
    slider.setSliderStyle(juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 46, 20);
    slider.setRange(minV, maxV, step);
    slider.setColour(juce::Slider::thumbColourId, SliceChaos::Theme::accent);
    slider.setColour(juce::Slider::trackColourId, SliceChaos::Theme::cyan);
    slider.setColour(juce::Slider::textBoxTextColourId, SliceChaos::Theme::textPrimary);
    slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    addAndMakeVisible(slider);

    label.setText(text, juce::dontSendNotification);
    label.setJustificationType(juce::Justification::centredRight);
    label.setColour(juce::Label::textColourId, SliceChaos::Theme::textMuted);
    label.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
    addAndMakeVisible(label);
}

void SliceChaosAudioProcessorEditor::syncInspectorFromSnapshot(const SliceChaos::DisplaySnapshot& snap) {
    if (snap.numSlices <= 0) return;
    selectedSlot_ = juce::jlimit(0, snap.numSlices - 1, selectedSlot_);
    const auto& sl = snap.slices[static_cast<size_t>(selectedSlot_)];

    updatingInspector_ = true;
    inspSlotLabel_.setText("SLICE #" + juce::String(selectedSlot_ + 1)
                           + (sl.useCustomRegion ? " [C]" : ""),
                           juce::dontSendNotification);

    revToggleButton_.setToggleState(sl.reversed, juce::dontSendNotification);
    fxFoldBtn_.setToggleState((sl.fxMask & SliceChaos::FXBit::Fold) != 0, juce::dontSendNotification);
    fxBitBtn_.setToggleState((sl.fxMask & SliceChaos::FXBit::Bitcrush) != 0, juce::dontSendNotification);
    fxFltBtn_.setToggleState((sl.fxMask & SliceChaos::FXBit::Filter) != 0, juce::dontSendNotification);
    fxRingBtn_.setToggleState((sl.fxMask & SliceChaos::FXBit::RingMod) != 0, juce::dontSendNotification);
    fxCombBtn_.setToggleState((sl.fxMask & SliceChaos::FXBit::CombDelay) != 0, juce::dontSendNotification);
    inspFilterModeBox_.setSelectedItemIndex(static_cast<int>(sl.filterMode), juce::dontSendNotification);

    inspGainSlider_.setValue(sl.gain, juce::dontSendNotification);
    inspLenSlider_.setValue(sl.lengthRatio * 100.0, juce::dontSendNotification);
    inspFxIntSlider_.setValue(sl.fxIntensity * 100.0, juce::dontSendNotification);
    inspPitchSlider_.setValue(sl.pitchSemitones, juce::dontSendNotification);
    updatingInspector_ = false;
}

void SliceChaosAudioProcessorEditor::timerCallback() {
    const auto snap = processor_.getDisplaySnapshot();
    sliceDisplay_.updateSnapshot(snap);
    syncInspectorFromSnapshot(snap);
    if (regionPicker_.isVisible()) {
        regionPicker_.updateWaveform(snap);
    }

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

    g.setColour(SliceChaos::Theme::accent);
    g.setFont(juce::Font(juce::FontOptions(22.0f, juce::Font::bold)));
    g.drawText("SLICECHAOS", 18, 10, 175, 24, juce::Justification::centredLeft);

    g.setColour(SliceChaos::Theme::textMuted);
    g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::plain)));
    g.drawText("DUBSTEP BASS SLICER / MULTI-FX", 18, 33, 220, 14, juce::Justification::centredLeft);

    // Inspector panel
    const juce::Rectangle<float> inspPanel(16.0f, 224.0f, static_cast<float>(getWidth() - 32), 92.0f);
    g.setColour(SliceChaos::Theme::panel);
    g.fillRoundedRectangle(inspPanel, 8.0f);
    g.setColour(SliceChaos::Theme::cyan.withAlpha(0.45f));
    g.drawRoundedRectangle(inspPanel, 8.0f, 1.0f);

    // Global controls panel
    const juce::Rectangle<float> ctrlPanel(16.0f, 326.0f, static_cast<float>(getWidth() - 32), 192.0f);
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

    // Waveform / Slice display
    sliceDisplay_.setBounds(16, 64, getWidth() - 32, 152);

    // Selected-slice Inspector Row 1: actions + multi-FX chips
    const int iy1 = 236;
    inspSlotLabel_.setBounds(28, iy1, 88, 24);
    addSliceButton_.setBounds(118, iy1, 68, 24);
    editRegionButton_.setBounds(192, iy1, 66, 24);
    deleteSliceButton_.setBounds(264, iy1, 46, 24);
    revToggleButton_.setBounds(318, iy1, 46, 24);

    // Multi-FX chips
    fxFoldBtn_.setBounds(388, iy1, 48, 24);
    fxBitBtn_.setBounds(440, iy1, 48, 24);
    fxFltBtn_.setBounds(492, iy1, 48, 24);
    fxRingBtn_.setBounds(544, iy1, 48, 24);
    fxCombBtn_.setBounds(596, iy1, 48, 24);
    inspFilterModeBox_.setBounds(652, iy1, 70, 24);

    // Selected-slice Inspector Row 2: Gain / Len% / FX% / Pitch sliders
    const int iy2 = 276;
    const int sw = 152;
    const int lw = 44;

    inspGainLabel_.setBounds(24, iy2, lw, 24);
    inspGainSlider_.setBounds(70, iy2, sw, 24);

    inspLenLabel_.setBounds(232, iy2, lw, 24);
    inspLenSlider_.setBounds(278, iy2, sw, 24);

    inspFxIntLabel_.setBounds(440, iy2, lw, 24);
    inspFxIntSlider_.setBounds(486, iy2, sw, 24);

    inspPitchLabel_.setBounds(648, iy2, lw, 24);
    inspPitchSlider_.setBounds(694, iy2, sw, 24);

    // Global selectors
    const int py = 338;
    divisionLabel_.setBounds(32, py, 100, 14);
    divisionBox_.setBounds(32, py + 16, 120, 26);

    loopLengthLabel_.setBounds(170, py, 110, 14);
    loopLengthBox_.setBounds(170, py + 16, 130, 26);

    pitchScaleLabel_.setBounds(318, py, 110, 14);
    pitchScaleBox_.setBounds(318, py + 16, 135, 26);

    // Global rotary knobs row
    auto placeKnob = [](juce::Slider& s, juce::Label& l, int x, int y, int w, int h) {
        l.setBounds(x, y, w, 14);
        s.setBounds(x, y + 14, w, h - 14);
    };

    const int knobW = 72;
    const int knobH = 88;
    const int gap = 4;
    const int startX = 24;
    const int rowY1 = 402;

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

    // Region Picker modal overlay centered
    regionPicker_.setBounds(70, 96, getWidth() - 140, 290);
}
