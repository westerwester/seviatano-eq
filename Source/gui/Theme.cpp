/*
  ==============================================================================
    SEVIATANO EQ - Theme.cpp
  ==============================================================================
*/
#include "Theme.h"
#include "BinaryData.h"

namespace sevgui
{
juce::Colour Pal::band (int index)
{
    static const juce::Colour cols[] = {
        juce::Colour (0xFFFF1E8C), juce::Colour (0xFFB06CFF), juce::Colour (0xFFFF5FA8), juce::Colour (0xFFE03FD0),
        juce::Colour (0xFF8D7BFF), juce::Colour (0xFFFF7FBF), juce::Colour (0xFFD0459E), juce::Colour (0xFFC98BFF)
    };
    return cols[(size_t) (std::abs (index) % 8)];
}

//==============================================================================
juce::Typeface::Ptr Fonts::regularTypeface()
{
    static auto tf = juce::Typeface::createSystemTypefaceFor (BinaryData::PoppinsRegular_ttf, (size_t) BinaryData::PoppinsRegular_ttfSize);
    return tf;
}

juce::Typeface::Ptr Fonts::mediumTypeface()
{
    static auto tf = juce::Typeface::createSystemTypefaceFor (BinaryData::PoppinsMedium_ttf, (size_t) BinaryData::PoppinsMedium_ttfSize);
    return tf;
}

juce::Typeface::Ptr Fonts::boldTypeface()
{
    static auto tf = juce::Typeface::createSystemTypefaceFor (BinaryData::PoppinsBold_ttf, (size_t) BinaryData::PoppinsBold_ttfSize);
    return tf;
}

juce::Font Fonts::regular (float h) { return juce::Font (juce::FontOptions (regularTypeface()).withHeight (h)); }
juce::Font Fonts::medium (float h)  { return juce::Font (juce::FontOptions (mediumTypeface()).withHeight (h)); }
juce::Font Fonts::bold (float h)    { return juce::Font (juce::FontOptions (boldTypeface()).withHeight (h)); }

//==============================================================================
void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, float corner, bool withShadow)
{
    juce::Path p;
    p.addRoundedRectangle (r, corner);
    if (withShadow)
        juce::DropShadow (juce::Colour (0x33FF5FA8), 16, { 0, 4 }).drawForPath (g, p);

    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.97f), r.getX(), r.getY(),
                                             Pal::bg0.withAlpha (0.97f), r.getX(), r.getBottom(), false));
    g.fillPath (p);
    g.setColour (Pal::panelEdge.withAlpha (0.75f));
    g.strokePath (p, juce::PathStrokeType (1.0f));
}

void drawGlowPath (juce::Graphics& g, const juce::Path& p, juce::Colour c, float width, int layers)
{
    for (int i = layers; i > 0; --i)
    {
        g.setColour (c.withAlpha (0.06f * (float) (layers - i + 1)));
        g.strokePath (p, juce::PathStrokeType (width + 2.5f * (float) i, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setColour (c);
    g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

//==============================================================================
SevLookAndFeel::SevLookAndFeel()
{
    setDefaultSansSerifTypeface (Fonts::regularTypeface());

    setColour (juce::ResizableWindow::backgroundColourId, Pal::bg0);
    setColour (juce::Label::textColourId, Pal::text);
    setColour (juce::Label::textWhenEditingColourId, Pal::text);
    setColour (juce::Label::backgroundWhenEditingColourId, juce::Colours::white);
    setColour (juce::Label::outlineWhenEditingColourId, Pal::shocking);

    setColour (juce::TextButton::buttonColourId, juce::Colours::white);
    setColour (juce::TextButton::buttonOnColourId, Pal::shocking);
    setColour (juce::TextButton::textColourOffId, Pal::text);
    setColour (juce::TextButton::textColourOnId, juce::Colours::white);

    setColour (juce::ComboBox::backgroundColourId, juce::Colours::white);
    setColour (juce::ComboBox::textColourId, Pal::text);
    setColour (juce::ComboBox::outlineColourId, Pal::pastel);
    setColour (juce::ComboBox::arrowColourId, Pal::shocking);
    setColour (juce::ComboBox::focusedOutlineColourId, Pal::shocking);

    setColour (juce::PopupMenu::backgroundColourId, juce::Colours::white);
    setColour (juce::PopupMenu::textColourId, Pal::text);
    setColour (juce::PopupMenu::headerTextColourId, Pal::textDim);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Pal::confetto);
    setColour (juce::PopupMenu::highlightedTextColourId, Pal::shocking);

    setColour (juce::TextEditor::backgroundColourId, juce::Colours::white);
    setColour (juce::TextEditor::textColourId, Pal::text);
    setColour (juce::TextEditor::highlightColourId, Pal::pastel);
    setColour (juce::TextEditor::highlightedTextColourId, Pal::text);
    setColour (juce::TextEditor::outlineColourId, Pal::pastel);
    setColour (juce::TextEditor::focusedOutlineColourId, Pal::shocking);
    setColour (juce::CaretComponent::caretColourId, Pal::shocking);

    setColour (juce::Slider::textBoxTextColourId, Pal::text);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentWhite);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentWhite);
    setColour (juce::Slider::textBoxHighlightColourId, Pal::pastel);
    setColour (juce::Slider::thumbColourId, Pal::shocking);
    setColour (juce::Slider::trackColourId, Pal::pastel);
    setColour (juce::Slider::backgroundColourId, Pal::greyLight);

    setColour (juce::AlertWindow::backgroundColourId, Pal::bg0);
    setColour (juce::AlertWindow::textColourId, Pal::text);
    setColour (juce::AlertWindow::outlineColourId, Pal::pastel);

    setColour (juce::TooltipWindow::backgroundColourId, juce::Colours::white);
    setColour (juce::TooltipWindow::textColourId, Pal::text);
    setColour (juce::TooltipWindow::outlineColourId, Pal::pastel);

    setColour (juce::ScrollBar::thumbColourId, Pal::pastel);
    setColour (juce::ScrollBar::trackColourId, Pal::bg1);
}

juce::Typeface::Ptr SevLookAndFeel::getTypefaceForFont (const juce::Font& f)
{
    if (f.isBold())
        return Fonts::boldTypeface();
    return Fonts::regularTypeface();
}

//==============================================================================
void SevLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                       float startAngle, float endAngle, juce::Slider& s)
{
    const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const float alpha = s.isEnabled() ? 1.0f : 0.4f;
    const bool bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);
    const float angle = startAngle + pos * (endAngle - startAngle);
    const float trackW = juce::jmax (3.0f, radius * 0.14f);
    const float arcR = radius - trackW * 0.5f;

    // track
    juce::Path track;
    track.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour (Pal::confetto.withAlpha (alpha));
    g.strokePath (track, juce::PathStrokeType (trackW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // value arc
    const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
    if (std::abs (angle - from) > 0.01f)
    {
        juce::Path value;
        value.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
        g.setColour (Pal::neon.withAlpha (0.25f * alpha));
        g.strokePath (value, juce::PathStrokeType (trackW + 4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setGradientFill (juce::ColourGradient (Pal::shocking.withAlpha (alpha), bounds.getX(), bounds.getBottom(),
                                                 Pal::neon.withAlpha (alpha), bounds.getRight(), bounds.getY(), false));
        g.strokePath (value, juce::PathStrokeType (trackW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // face
    const float faceR = radius - trackW - 3.0f;
    juce::Path face;
    face.addEllipse (centre.x - faceR, centre.y - faceR, faceR * 2.0f, faceR * 2.0f);
    juce::DropShadow (juce::Colour (0x40E0609A).withMultipliedAlpha (alpha), 8, { 0, 2 }).drawForPath (g, face);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white, centre.x, centre.y - faceR,
                                             Pal::bg1, centre.x, centre.y + faceR, false));
    g.fillPath (face);
    g.setColour (Pal::panelEdge.withAlpha (alpha));
    g.strokePath (face, juce::PathStrokeType (1.0f));

    // pointer dot
    const float dotR = juce::jmax (2.2f, faceR * 0.14f);
    const auto dot = centre.getPointOnCircumference (faceR * 0.66f, angle);
    g.setColour (Pal::neon.withAlpha (0.35f * alpha));
    g.fillEllipse (dot.x - dotR * 2.0f, dot.y - dotR * 2.0f, dotR * 4.0f, dotR * 4.0f);
    g.setColour (Pal::shocking.withAlpha (alpha));
    g.fillEllipse (dot.x - dotR, dot.y - dotR, dotR * 2.0f, dotR * 2.0f);
}

void SevLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos,
                                       float minSliderPos, float maxSliderPos, juce::Slider::SliderStyle style, juce::Slider& s)
{
    if (style != juce::Slider::LinearBar)
    {
        LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sliderPos, minSliderPos, maxSliderPos, style, s);
        return;
    }

    const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (0.5f, 2.0f);
    const float alpha = s.isEnabled() ? 1.0f : 0.45f;
    g.setColour (Pal::greyLight.withAlpha (alpha));
    g.fillRoundedRectangle (r, 5.0f);

    const bool bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);
    const float zeroX = bipolar ? (float) x + (float) w * 0.5f : r.getX();
    auto fill = juce::Rectangle<float>::leftTopRightBottom (juce::jmin (zeroX, sliderPos), r.getY(), juce::jmax (zeroX, sliderPos), r.getBottom());
    g.setGradientFill (juce::ColourGradient (Pal::pastel.withAlpha (alpha), r.getX(), 0.0f, Pal::shocking.withAlpha (0.75f * alpha), r.getRight(), 0.0f, false));
    g.fillRoundedRectangle (fill, 5.0f);
    g.setColour (Pal::panelEdge.withAlpha (alpha));
    g.drawRoundedRectangle (r, 5.0f, 1.0f);
}

//==============================================================================
void SevLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                                           bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.5f);
    const float corner = juce::jmin (r.getHeight() * 0.5f, 12.0f);
    const bool on = b.getToggleState();
    const float alpha = b.isEnabled() ? 1.0f : 0.45f;

    juce::Colour accent = Pal::shocking;
    if (b.getProperties().contains ("accent"))
        accent = juce::Colour ((juce::uint32) (juce::int64) b.getProperties()["accent"]);

    juce::Path p;
    p.addRoundedRectangle (r, corner);

    if (on)
    {
        juce::DropShadow (accent.withAlpha (0.45f * alpha), 10, { 0, 2 }).drawForPath (g, p);
        g.setGradientFill (juce::ColourGradient (accent.withAlpha (alpha), r.getX(), r.getY(),
                                                 accent.interpolatedWith (Pal::neon, 0.55f).withAlpha (alpha), r.getRight(), r.getBottom(), false));
        g.fillPath (p);
        g.setColour (juce::Colours::white.withAlpha (0.35f * alpha));
        g.strokePath (p, juce::PathStrokeType (1.0f));
    }
    else
    {
        g.setColour ((down ? Pal::pastel : highlighted ? Pal::confetto : juce::Colours::white).withAlpha (alpha));
        g.fillPath (p);
        g.setColour ((highlighted ? accent.withAlpha (0.7f) : Pal::pastel).withMultipliedAlpha (alpha));
        g.strokePath (p, juce::PathStrokeType (1.2f));
    }
}

juce::Font SevLookAndFeel::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    return Fonts::medium (juce::jlimit (10.0f, 14.5f, (float) buttonHeight * 0.48f));
}

void SevLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const bool on = b.getToggleState();
    const float alpha = b.isEnabled() ? 1.0f : 0.45f;
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.setColour ((on ? juce::Colours::white : Pal::text).withAlpha (alpha));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (6, 1), juce::Justification::centred, 1, 0.8f);
}

//==============================================================================
void SevLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool isButtonDown,
                                   int, int, int, int, juce::ComboBox& box)
{
    const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (1.0f);
    const float alpha = box.isEnabled() ? 1.0f : 0.45f;
    g.setColour ((isButtonDown ? Pal::confetto : juce::Colours::white).withAlpha (alpha));
    g.fillRoundedRectangle (r, 7.0f);
    g.setColour ((box.hasKeyboardFocus (true) ? Pal::shocking : Pal::pastel).withAlpha (alpha));
    g.drawRoundedRectangle (r, 7.0f, 1.2f);

    const float ax = r.getRight() - 13.0f, ay = r.getCentreY();
    juce::Path arrow;
    arrow.startNewSubPath (ax - 4.0f, ay - 2.0f);
    arrow.lineTo (ax, ay + 2.5f);
    arrow.lineTo (ax + 4.0f, ay - 2.0f);
    g.setColour (Pal::shocking.withAlpha (alpha));
    g.strokePath (arrow, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

juce::Font SevLookAndFeel::getComboBoxFont (juce::ComboBox& box)
{
    return Fonts::medium (juce::jlimit (10.0f, 14.0f, (float) box.getHeight() * 0.48f));
}

void SevLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (6, 1, box.getWidth() - 24, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
    label.setJustificationType (juce::Justification::centredLeft);
}

juce::Font SevLookAndFeel::getPopupMenuFont() { return Fonts::regular (14.0f); }

void SevLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    g.fillAll (juce::Colours::white);
    g.setColour (Pal::pastel);
    g.drawRect (0, 0, width, height, 1);
}

void SevLookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                                        bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& text,
                                        const juce::String& shortcutKeyText, const juce::Drawable*, const juce::Colour* textColour)
{
    if (isSeparator)
    {
        g.setColour (Pal::confetto);
        g.fillRect (area.reduced (8, 0).withHeight (1).withY (area.getCentreY()));
        return;
    }

    auto r = area.reduced (3, 1);
    if (isHighlighted && isActive)
    {
        g.setColour (Pal::confetto);
        g.fillRoundedRectangle (r.toFloat(), 5.0f);
    }

    auto col = textColour != nullptr ? *textColour : Pal::text;
    if (isHighlighted && isActive) col = Pal::shocking;
    if (! isActive) col = col.withAlpha (0.4f);

    if (isTicked)
    {
        g.setColour (Pal::shocking);
        g.fillEllipse ((float) r.getX() + 6.0f, (float) r.getCentreY() - 3.5f, 7.0f, 7.0f);
    }

    g.setColour (col);
    g.setFont (getPopupMenuFont());
    g.drawFittedText (text, r.withTrimmedLeft (20).withTrimmedRight (hasSubMenu ? 20 : 8), juce::Justification::centredLeft, 1);

    if (shortcutKeyText.isNotEmpty())
    {
        g.setColour (Pal::textDim);
        g.setFont (Fonts::regular (12.0f));
        g.drawText (shortcutKeyText, r.withTrimmedRight (8), juce::Justification::centredRight);
    }

    if (hasSubMenu)
    {
        const float ax = (float) r.getRight() - 10.0f, ay = (float) r.getCentreY();
        juce::Path arrow;
        arrow.startNewSubPath (ax - 2.5f, ay - 4.0f);
        arrow.lineTo (ax + 1.5f, ay);
        arrow.lineTo (ax - 2.5f, ay + 4.0f);
        g.setColour (Pal::shocking);
        g.strokePath (arrow, juce::PathStrokeType (1.5f));
    }
}

} // namespace sevgui
