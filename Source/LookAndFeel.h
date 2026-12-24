#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace SliceChaos::Theme {
    inline const juce::Colour bg          { 0xFF0E1014 };
    inline const juce::Colour panel       { 0xFF151921 };
    inline const juce::Colour panelBorder { 0xFF252B37 };
    inline const juce::Colour accent      { 0xFFA6FF00 }; // Neon acid green
    inline const juce::Colour violet      { 0xFF9D5CFF }; // Electric violet
    inline const juce::Colour cyan        { 0xFF00E5FF };
    inline const juce::Colour amber       { 0xFFFFB020 };
    inline const juce::Colour textPrimary { 0xFFEAEFF7 };
    inline const juce::Colour textMuted   { 0xFF8390A3 };
    inline const juce::Colour knobTrack   { 0xFF222833 };
}

class SliceChaosLookAndFeel : public juce::LookAndFeel_V4 {
public:
    SliceChaosLookAndFeel() {
        setColour(juce::ResizableWindow::backgroundColourId, SliceChaos::Theme::bg);
        setColour(juce::Label::textColourId, SliceChaos::Theme::textPrimary);
        setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xFF1B202A));
        setColour(juce::ComboBox::outlineColourId, SliceChaos::Theme::panelBorder);
        setColour(juce::ComboBox::textColourId, SliceChaos::Theme::textPrimary);
        setColour(juce::ComboBox::arrowColourId, SliceChaos::Theme::accent);
        setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xFF161A22));
        setColour(juce::PopupMenu::textColourId, SliceChaos::Theme::textPrimary);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, SliceChaos::Theme::accent);
        setColour(juce::PopupMenu::highlightedTextColourId, juce::Colour(0xFF0A0C0F));
        setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF1D222D));
        setColour(juce::TextButton::buttonOnColourId, SliceChaos::Theme::accent);
        setColour(juce::TextButton::textColourOffId, SliceChaos::Theme::textPrimary);
        setColour(juce::TextButton::textColourOnId, juce::Colour(0xFF090B0E));
    }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                          juce::Slider& slider) override {
        const auto bounds = juce::Rectangle<int>(x, y, width, height).toFloat().reduced(4.0f);
        const float radius = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const float cx = bounds.getCentreX();
        const float cy = bounds.getCentreY();
        const float rx = cx - radius;
        const float ry = cy - radius;
        const float rw = radius * 2.0f;
        const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

        const bool isViolet = slider.getProperties().contains("accentViolet");
        const auto activeCol = isViolet ? SliceChaos::Theme::violet : SliceChaos::Theme::accent;

        // Track arc
        juce::Path track;
        track.addCentredArc(cx, cy, radius - 2.0f, radius - 2.0f, 0.0f,
                            rotaryStartAngle, rotaryEndAngle, true);
        g.setColour(SliceChaos::Theme::knobTrack);
        g.strokePath(track, juce::PathStrokeType(3.5f, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));

        // Active value arc
        juce::Path valueArc;
        valueArc.addCentredArc(cx, cy, radius - 2.0f, radius - 2.0f, 0.0f,
                               rotaryStartAngle, angle, true);
        g.setColour(activeCol);
        g.strokePath(valueArc, juce::PathStrokeType(3.5f, juce::PathStrokeType::curved,
                                                    juce::PathStrokeType::rounded));

        // Inner knob body
        const float innerR = radius * 0.68f;
        g.setColour(juce::Colour(0xFF1A1E27));
        g.fillEllipse(cx - innerR, cy - innerR, innerR * 2.0f, innerR * 2.0f);
        g.setColour(SliceChaos::Theme::panelBorder);
        g.drawEllipse(cx - innerR, cy - innerR, innerR * 2.0f, innerR * 2.0f, 1.0f);

        // Pointer tick
        juce::Path pointer;
        const float pLen = innerR * 0.62f;
        pointer.addRoundedRectangle(-1.4f, -innerR + 3.0f, 2.8f, pLen, 1.2f);
        pointer.applyTransform(juce::AffineTransform::rotation(angle).translated(cx, cy));
        g.setColour(activeCol);
        g.fillPath(pointer);

        juce::ignoreUnused(rx, ry, rw);
    }

    void drawButtonBackground(juce::Graphics& g, juce::Button& button,
                              const juce::Colour& backgroundColour,
                              bool isHighlighted, bool isDown) override {
        auto bounds = button.getLocalBounds().toFloat().reduced(1.0f);
        auto col = button.getToggleState()
                       ? findColour(juce::TextButton::buttonOnColourId)
                       : backgroundColour;
        if (isDown) col = col.darker(0.18f);
        else if (isHighlighted) col = col.brighter(0.10f);

        g.setColour(col);
        g.fillRoundedRectangle(bounds, 5.0f);
        g.setColour(button.getToggleState() ? col.brighter(0.25f) : SliceChaos::Theme::panelBorder);
        g.drawRoundedRectangle(bounds, 5.0f, 1.0f);
    }
};
