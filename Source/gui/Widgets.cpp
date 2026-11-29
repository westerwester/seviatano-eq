/*
  ==============================================================================
    SEVIATANO EQ - Widgets.cpp
  ==============================================================================
*/
#include "Widgets.h"
#include "BinaryData.h"

namespace sevgui
{
//==============================================================================
ValueKnob::ValueKnob (const juce::String& t, bool bipolar) : title (t)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.setDoubleClickReturnValue (false, 0.0);
    slider.setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    slider.getProperties().set ("bipolar", bipolar);
    slider.onValueChange = [this] { refreshText(); };
    slider.onDoubleClick = [this] { value.showEditor(); };
    addAndMakeVisible (slider);

    value.setEditable (false, true, false);
    value.setJustificationType (juce::Justification::centred);
    value.setFont (Fonts::medium (13.0f));
    value.setColour (juce::Label::textColourId, Pal::text);
    value.setTooltip ("Doppio clic per scrivere il valore");
    value.onTextChange = [this]
    {
        slider.setValue (slider.getValueFromText (value.getText()), juce::sendNotificationSync);
        refreshText();
    };
    addAndMakeVisible (value);
}

void ValueKnob::refreshText()
{
    value.setText (slider.getTextFromValue (slider.getValue()), juce::dontSendNotification);
}

void ValueKnob::resized()
{
    auto r = getLocalBounds();
    r.removeFromTop (15);
    value.setBounds (r.removeFromBottom (18));
    slider.setBounds (r);
}

void ValueKnob::paint (juce::Graphics& g)
{
    g.setColour (isEnabled() ? Pal::textDim : Pal::textDim.withAlpha (0.4f));
    g.setFont (Fonts::medium (11.0f));
    g.drawText (title.toUpperCase(), getLocalBounds().removeFromTop (15), juce::Justification::centred);
}

//==============================================================================
ValueBar::ValueBar (bool bipolar)
{
    slider.setSliderStyle (juce::Slider::LinearBar);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setDoubleClickReturnValue (false, 0.0);
    slider.getProperties().set ("bipolar", bipolar);
    slider.onValueChange = [this] { refreshText(); };
    slider.onDoubleClick = [this] { value.showEditor(); };
    slider.setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    addAndMakeVisible (slider);

    value.setEditable (false, false, false);
    value.setInterceptsMouseClicks (false, false);
    value.setJustificationType (juce::Justification::centred);
    value.setFont (Fonts::medium (12.0f));
    value.onTextChange = [this]
    {
        slider.setValue (slider.getValueFromText (value.getText()), juce::sendNotificationSync);
        refreshText();
    };
    addAndMakeVisible (value);
}

void ValueBar::refreshText()
{
    value.setText (slider.getTextFromValue (slider.getValue()), juce::dontSendNotification);
}

void ValueBar::resized()
{
    slider.setBounds (getLocalBounds());
    value.setBounds (getLocalBounds());
}

//==============================================================================
IconButton::IconButton (Icon i, const juce::String& tip) : juce::Button (tip), icon (i)
{
    setTooltip (tip);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void IconButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const float alpha = isEnabled() ? 1.0f : 0.35f;

    g.setColour ((down ? Pal::pastel : highlighted ? Pal::confetto : juce::Colours::white).withAlpha (alpha));
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (Pal::pastel.withAlpha (alpha));
    g.drawRoundedRectangle (r, 8.0f, 1.1f);

    const float s = juce::jmin (r.getWidth(), r.getHeight());
    const auto c = r.getCentre();
    const float u = s * 0.30f;
    juce::Path p;
    bool fill = false;

    auto arrowArc = [&] (bool mirrored)
    {
        const float a0 = -2.3f, a1 = 1.5f;
        p.addCentredArc (c.x, c.y + u * 0.1f, u, u, 0.0f, a0, a1, true);
        const auto start = juce::Point<float> (c.x + u * std::sin (a0), c.y + u * 0.1f - u * std::cos (a0));
        const juce::Point<float> back (-std::cos (a0), -std::sin (a0));      // counter-clockwise direction
        const juce::Point<float> perp (-back.y, back.x);
        const float h = u * 0.55f;
        p.startNewSubPath (start + back * h * 0.2f + perp * h * 0.75f);
        p.lineTo (start + back * h);
        p.lineTo (start - perp * h * 0.75f + back * h * 0.2f);
        if (mirrored)
            p.applyTransform (juce::AffineTransform::scale (-1.0f, 1.0f, c.x, c.y));
    };

    switch (icon)
    {
        case Icon::Undo:  arrowArc (false); break;
        case Icon::Redo:  arrowArc (true);  break;
        case Icon::Reset: arrowArc (false); break;
        case Icon::Prev:
            p.startNewSubPath (c.x + u * 0.35f, c.y - u * 0.8f);
            p.lineTo (c.x - u * 0.45f, c.y);
            p.lineTo (c.x + u * 0.35f, c.y + u * 0.8f);
            break;
        case Icon::Next:
            p.startNewSubPath (c.x - u * 0.35f, c.y - u * 0.8f);
            p.lineTo (c.x + u * 0.45f, c.y);
            p.lineTo (c.x - u * 0.35f, c.y + u * 0.8f);
            break;
        case Icon::Save:
            p.startNewSubPath (c.x, c.y - u);
            p.lineTo (c.x, c.y + u * 0.35f);
            p.startNewSubPath (c.x - u * 0.5f, c.y - u * 0.1f);
            p.lineTo (c.x, c.y + u * 0.4f);
            p.lineTo (c.x + u * 0.5f, c.y - u * 0.1f);
            p.startNewSubPath (c.x - u, c.y + u * 0.3f);
            p.lineTo (c.x - u, c.y + u);
            p.lineTo (c.x + u, c.y + u);
            p.lineTo (c.x + u, c.y + u * 0.3f);
            break;
        case Icon::Trash:
            p.startNewSubPath (c.x - u, c.y - u * 0.6f);
            p.lineTo (c.x + u, c.y - u * 0.6f);
            p.startNewSubPath (c.x - u * 0.35f, c.y - u * 0.6f);
            p.lineTo (c.x - u * 0.35f, c.y - u);
            p.lineTo (c.x + u * 0.35f, c.y - u);
            p.lineTo (c.x + u * 0.35f, c.y - u * 0.6f);
            p.startNewSubPath (c.x - u * 0.7f, c.y - u * 0.45f);
            p.lineTo (c.x - u * 0.55f, c.y + u);
            p.lineTo (c.x + u * 0.55f, c.y + u);
            p.lineTo (c.x + u * 0.7f, c.y - u * 0.45f);
            break;
        case Icon::Copy:
            p.addRoundedRectangle (c.x - u, c.y - u * 0.55f, u * 1.3f, u * 1.55f, 2.0f);
            p.addRoundedRectangle (c.x - u * 0.3f, c.y - u, u * 1.3f, u * 1.55f, 2.0f);
            break;
        case Icon::Paste:
            p.addRoundedRectangle (c.x - u * 0.8f, c.y - u * 0.75f, u * 1.6f, u * 1.8f, 2.0f);
            p.addRoundedRectangle (c.x - u * 0.4f, c.y - u, u * 0.8f, u * 0.45f, 1.5f);
            break;
        case Icon::Folder:
            p.startNewSubPath (c.x - u, c.y + u * 0.8f);
            p.lineTo (c.x - u, c.y - u * 0.8f);
            p.lineTo (c.x - u * 0.2f, c.y - u * 0.8f);
            p.lineTo (c.x, c.y - u * 0.45f);
            p.lineTo (c.x + u, c.y - u * 0.45f);
            p.lineTo (c.x + u, c.y + u * 0.8f);
            p.closeSubPath();
            break;
        case Icon::Plus:
            p.startNewSubPath (c.x - u, c.y); p.lineTo (c.x + u, c.y);
            p.startNewSubPath (c.x, c.y - u); p.lineTo (c.x, c.y + u);
            break;
    }

    g.setColour ((highlighted ? Pal::shocking : Pal::text).withAlpha (alpha));
    if (fill) g.fillPath (p);
    else      g.strokePath (p, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

//==============================================================================
void LevelMeter::setLevels (float l, float r)
{
    const float in[2] = { l, r };
    for (int c = 0; c < 2; ++c)
    {
        lev[c] = juce::jmax (in[c], lev[c] * 0.82f);
        if (lev[c] >= hold[c]) { hold[c] = lev[c]; holdTimer[c] = 45; }
        else if (--holdTimer[c] <= 0) hold[c] *= 0.92f;
    }
    repaint();
}

void LevelMeter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    auto labelArea = r.removeFromBottom (16.0f);
    g.setColour (Pal::textDim);
    g.setFont (Fonts::medium (10.5f));
    g.drawText (name, labelArea, juce::Justification::centred);

    auto toY = [&r] (float lin)
    {
        const float db = lin > 0.001f ? 20.0f * std::log10 (lin) : -60.0f;
        return juce::jmap (juce::jlimit (-60.0f, 6.0f, db), -60.0f, 6.0f, r.getBottom(), r.getY());
    };

    const float barW = (r.getWidth() - 4.0f) * 0.5f;
    for (int c = 0; c < 2; ++c)
    {
        auto bar = juce::Rectangle<float> (r.getX() + (float) c * (barW + 4.0f), r.getY(), barW, r.getHeight());
        g.setColour (Pal::greyLight);
        g.fillRoundedRectangle (bar, 3.0f);

        const float y = toY (lev[c]);
        auto fillR = bar.withTop (y);
        g.setGradientFill (juce::ColourGradient (Pal::pastel, 0.0f, bar.getBottom(), Pal::neon, 0.0f, bar.getY(), false));
        g.fillRoundedRectangle (fillR, 3.0f);

        if (hold[c] > 0.0005f)
        {
            const float hy = toY (hold[c]);
            g.setColour (hold[c] > 1.0f ? Pal::warn : Pal::shocking);
            g.fillRect (bar.getX(), hy - 1.0f, bar.getWidth(), 2.0f);
        }
    }

    // 0 dBFS tick
    g.setColour (Pal::text.withAlpha (0.35f));
    g.fillRect (r.getX(), toY (1.0f), r.getWidth(), 1.0f);
}

//==============================================================================
MascotBadge::MascotBadge()
{
    image = juce::ImageCache::getFromMemory (BinaryData::mascot_png, BinaryData::mascot_pngSize);
    setTooltip ("Seviatano EQ");
    setInterceptsMouseClicks (true, false);
}

void MascotBadge::setLevel (float linearPeak)
{
    level = juce::jmax (juce::jlimit (0.0f, 1.0f, linearPeak), level * 0.86f);
    phase += 0.07f;
    repaint();
}

void MascotBadge::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (5.0f);
    const float bob = std::sin (phase) * 1.2f;
    const float scale = 1.0f + 0.06f * level;
    const float d = juce::jmin (r.getWidth(), r.getHeight()) * scale;
    auto circle = juce::Rectangle<float> (d, d).withCentre (r.getCentre().translated (0.0f, bob));

    // glow ring (brighter with the music)
    for (int i = 4; i > 0; --i)
    {
        g.setColour (Pal::neon.withAlpha ((0.05f + 0.12f * level) * (float) (5 - i) / 4.0f));
        g.fillEllipse (circle.expanded ((float) i * 1.6f));
    }

    juce::Path clip;
    clip.addEllipse (circle);
    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (clip);
        g.setOpacity (1.0f);    // the glow above left a ~5% alpha colour: draw the mascot fully opaque
        if (image.isValid())
            g.drawImage (image, circle, juce::RectanglePlacement::centred | juce::RectanglePlacement::fillDestination);
        else
            g.fillAll (Pal::pastel);
    }

    g.setGradientFill (juce::ColourGradient (Pal::shocking, circle.getX(), circle.getY(), Pal::lilac, circle.getRight(), circle.getBottom(), false));
    g.drawEllipse (circle, 2.5f);

    // little sparkles when it gets loud
    if (level > 0.25f)
    {
        g.setColour (juce::Colours::white.withAlpha (juce::jlimit (0.0f, 1.0f, (level - 0.25f) * 2.0f)));
        for (int i = 0; i < 3; ++i)
        {
            const float a = phase * 0.6f + (float) i * 2.1f;
            const auto pt = circle.getCentre().getPointOnCircumference (circle.getWidth() * 0.55f, a);
            juce::Path star;
            star.addStar (pt, 4, 1.2f, 3.6f, a);
            g.fillPath (star);
        }
    }
}

juce::Image getFishLogo()
{
    return juce::ImageCache::getFromMemory (BinaryData::fish_logo_png, BinaryData::fish_logo_pngSize);
}

} // namespace sevgui
