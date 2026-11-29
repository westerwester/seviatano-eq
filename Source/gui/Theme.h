/*
  ==============================================================================
    SEVIATANO EQ - Theme.h
    Pink palette, Poppins fonts and the custom LookAndFeel.
  ==============================================================================
*/
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace sevgui
{
namespace Pal
{
    const juce::Colour bg0        { 0xFFFFF5FA };   // almost white pink
    const juce::Colour bg1        { 0xFFFFE3F0 };   // confetto
    const juce::Colour panel      { 0xFFFFFFFF };
    const juce::Colour panelEdge  { 0xFFF4C3D9 };
    const juce::Colour pastel     { 0xFFFFC1DC };   // rosa pastello
    const juce::Colour shocking   { 0xFFFF1E8C };   // rosa shocking
    const juce::Colour neon       { 0xFFFF4FD8 };   // rosa neon
    const juce::Colour confetto   { 0xFFFFD6E8 };   // rosa confetto
    const juce::Colour lilac      { 0xFFC9B3FF };   // accento viola delicato
    const juce::Colour violet     { 0xFF9E7BFF };
    const juce::Colour greyLight  { 0xFFF5EFF3 };   // grigio chiarissimo
    const juce::Colour text       { 0xFF4A2340 };   // plum: high contrast on pink/white
    const juce::Colour textDim    { 0xFF96698A };
    const juce::Colour grid       { 0xFFF5D3E3 };
    const juce::Colour gridStrong { 0xFFEBB2CC };
    const juce::Colour warn       { 0xFFFF7A59 };

    juce::Colour band (int index);
}

namespace Fonts
{
    juce::Font regular (float height);
    juce::Font medium  (float height);
    juce::Font bold    (float height);
    juce::Typeface::Ptr regularTypeface();
    juce::Typeface::Ptr mediumTypeface();
    juce::Typeface::Ptr boldTypeface();
}

/** Soft drop shadow + rounded white panel. */
void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, float corner, bool withShadow = true);
void drawGlowPath (juce::Graphics& g, const juce::Path& p, juce::Colour c, float width, int layers = 4);

class SevLookAndFeel : public juce::LookAndFeel_V4
{
public:
    SevLookAndFeel();

    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float sliderPos,
                           float minSliderPos, float maxSliderPos, juce::Slider::SliderStyle, juce::Slider&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;

    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                            bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& text,
                            const juce::String& shortcutKeyText, const juce::Drawable* icon,
                            const juce::Colour* textColour) override;

    juce::Font getAlertWindowTitleFont() override   { return Fonts::bold (17.0f); }
    juce::Font getAlertWindowMessageFont() override { return Fonts::regular (14.0f); }
    juce::Font getAlertWindowFont() override        { return Fonts::regular (13.0f); }
};

} // namespace sevgui
