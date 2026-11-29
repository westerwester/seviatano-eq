/*
  ==============================================================================
    SEVIATANO EQ - Widgets.h
    Reusable controls: knob with double-click value entry, pill buttons,
    vector icon buttons, level meters and the animated mascot badge.
  ==============================================================================
*/
#pragma once

#include "Theme.h"
#include <functional>

namespace sevgui
{
//==============================================================================
/** Slider that opens text entry on double-click and resets on Alt/Cmd-click. */
class EntrySlider : public juce::Slider
{
public:
    std::function<void()> onDoubleClick;
    double resetValue = 0.0;
    bool   hasResetValue = false;

    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        if (onDoubleClick) onDoubleClick();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (hasResetValue && (e.mods.isAltDown() || e.mods.isCommandDown()))
        {
            setValue (resetValue, juce::sendNotificationSync);
            return;
        }
        juce::Slider::mouseDown (e);
    }
};

//==============================================================================
/** Rotary knob + title + value label (double-click label or knob to type a value). */
class ValueKnob : public juce::Component
{
public:
    explicit ValueKnob (const juce::String& title, bool bipolar = false);

    EntrySlider& getSlider() noexcept { return slider; }
    void setTitle (const juce::String& t) { title = t; repaint(); }
    void refreshText();
    void setResetValue (double v) { slider.resetValue = v; slider.hasResetValue = true; }

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    EntrySlider slider;
    juce::Label value;
    juce::String title;
};

//==============================================================================
/** Compact horizontal value bar (used in the Advanced table). */
class ValueBar : public juce::Component
{
public:
    explicit ValueBar (bool bipolar = false);
    EntrySlider& getSlider() noexcept { return slider; }
    void refreshText();
    void setResetValue (double v) { slider.resetValue = v; slider.hasResetValue = true; }
    void resized() override;

private:
    EntrySlider slider;
    juce::Label value;
};

//==============================================================================
/** Pill-shaped toggle/text button. */
class PillButton : public juce::TextButton
{
public:
    explicit PillButton (const juce::String& buttonText, bool toggle = true)
        : juce::TextButton (buttonText)
    {
        setClickingTogglesState (toggle);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void setAccent (juce::Colour c)
    {
        getProperties().set ("accent", (juce::int64) c.getARGB());
        repaint();
    }
};

//==============================================================================
class IconButton : public juce::Button
{
public:
    enum class Icon { Undo, Redo, Prev, Next, Save, Trash, Copy, Paste, Folder, Reset, Plus };

    IconButton (Icon i, const juce::String& tooltip);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    Icon icon;
};

//==============================================================================
/** Vertical peak meter fed from atomics (polled by the editor timer). */
class LevelMeter : public juce::Component
{
public:
    explicit LevelMeter (const juce::String& label) : name (label) {}
    void setLevels (float left, float right);
    void paint (juce::Graphics&) override;

private:
    juce::String name;
    float lev[2] { 0.0f, 0.0f }, hold[2] { 0.0f, 0.0f };
    int holdTimer[2] { 0, 0 };
};

//==============================================================================
/** Round mascot avatar that bounces with the output level. Purely decorative. */
class MascotBadge : public juce::Component, public juce::SettableTooltipClient
{
public:
    MascotBadge();
    void setLevel (float linearPeak);
    void paint (juce::Graphics&) override;

private:
    juce::Image image;
    float level = 0.0f, phase = 0.0f;
};

/** Pink tinted fish logo loaded from BinaryData. */
juce::Image getFishLogo();

} // namespace sevgui
