#include "Controls.h"
#include <algorithm>
#include <cmath>

using juce::Graphics;
using juce::Rectangle;
using juce::String;

static void focusRing (Graphics& g, Rectangle<int> area, float radius)
{
    g.setColour (look::theme().text);
    g.drawRoundedRectangle (area.toFloat().reduced (1.0f), radius, 2.0f);
}

void ringAround (Graphics& g, Rectangle<float> area, float radius)
{
    g.setColour (look::theme().text);
    g.drawRoundedRectangle (area.expanded (3.0f), radius + 3.0f, 2.0f);
}

void stepWithin (juce::Component& page, const juce::KeyPress& key)
{
    if (! key.isKeyCode (juce::KeyPress::tabKey))
        return;
    if (const auto all = page.createKeyboardFocusTraverser()->getAllComponents (&page); ! all.empty())
    {
        const auto num = (int) all.size(), now = (int) (std::find (all.begin(), all.end(), juce::Component::getCurrentlyFocusedComponent()) - all.begin());
        const bool back = key.getModifiers().isShiftDown();
        all[(size_t) (now == num ? (back ? num - 1 : 0) : (now + (back ? num - 1 : 1)) % num)]->grabKeyboardFocus();
    }
}

void placeClay (juce::Button& b, Rectangle<int> area)
{
    if (dynamic_cast<juce::TextButton*> (&b) != nullptr)
        b.setBounds (area.getX() - 6, area.getY() - 5, area.getWidth() + 12, area.getHeight() + 13);
    else
        b.setBounds (area.expanded (6));
}

void DawTile::paintButton (Graphics& g, bool over, bool down)
{
    const auto& t = look::theme();
    const bool on = getToggleState();
    const auto area = getLocalBounds().reduced (6);         // the rest is for its shadow
    const auto clay = on ? look::mint : over ? t.key.interpolatedWith (juce::Colours::white, t.dark ? 0.12f : 0.3f) : t.key;
    look::clay (g, area, 20.0f, clay, on || down, 0.8f);

    const bool detailed = *daw.detail != 0;
    const auto lines = detailed ? 34 : 19;
    auto inside = area.reduced (4, 0).withSizeKeepingCentre (area.getWidth() - 8, juce::jmin (area.getHeight() - 8, 50 + 5 + lines));
    const auto chip = inside.removeFromTop (inside.getHeight() - lines - 4);
    icons.drawChip (g, chip.withSizeKeepingCentre (juce::roundToInt ((float) chip.getHeight() * 1.2f), chip.getHeight()), daw.id);
    inside.removeFromTop (4);
    g.setColour (on ? look::ink : t.text);
    g.setFont (look::font (14.0f, true));
    g.drawFittedText (daw.name, inside.removeFromTop (18), juce::Justification::centred, 1, 0.8f);
    if (detailed)
    {
        g.setFont (look::font (12.0f));
        g.setColour (on ? look::ink.withAlpha (0.85f) : t.soft);
        g.drawFittedText (daw.detail, inside, juce::Justification::centredTop, 1, 0.8f);
    }
    if (hasKeyboardFocus (false))
        focusRing (g, area, 19.0f);
}

void FoldButton::paintButton (Graphics& g, bool over, bool down)
{
    const auto& t = look::theme();
    const auto area = getLocalBounds().reduced (6);
    look::clay (g, area, (float) area.getHeight() / 2, over ? t.key.interpolatedWith (juce::Colours::white, t.dark ? 0.12f : 0.3f) : t.key, down, 0.6f);
    const auto sign = area.toFloat().withSizeKeepingCentre (12.0f, 6.0f);
    const bool up = getToggleState();
    juce::Path arrow;
    arrow.startNewSubPath (up ? sign.getBottomLeft() : sign.getTopLeft());
    arrow.lineTo (sign.getCentreX(), up ? sign.getY() : sign.getBottom());
    arrow.lineTo (up ? sign.getBottomRight() : sign.getTopRight());
    g.setColour (t.text);
    g.strokePath (arrow, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (hasKeyboardFocus (false))
        focusRing (g, area, (float) area.getHeight() / 2);
}

/** Eight teeth around a hole, from one line that goes in and out. */
const char* const SignButton::gear = "M10.3 3.6h3.4l.5 2.3 1.7.7 2-1.3 2.4 2.4-1.3 2 .7 1.7 2.3.5v3.4l-2.3.5-.7 1.7 1.3 2-2.4 2.4-2-1.3-1.7.7-.5 2.3h-3.4l-.5-2.3-1.7-.7-2 1.3-2.4-2.4 1.3-2-.7-1.7-2.3-.5v-3.4l2.3-.5.7-1.7-1.3-2 2.4-2.4 2 1.3 1.7-.7z"
                                     "M15.2 13.6a3.2 3.2 0 1 1-6.4 0a3.2 3.2 0 1 1 6.4 0z";

const char* const SignButton::question = "M8.2 8.8a3.9 3.9 0 1 1 5.7 3.4c-1.3.8-1.9 1.5-1.9 2.9M12 19.2v.1";

SignButton::SignButton (const String& name, const char* drawing) : Button (name), icon (juce::Drawable::parseSVGPath (drawing))
{
    setMouseClickGrabsKeyboardFocus (false);
    setPaintingIsUnclipped (true);
}

void SignButton::paintButton (Graphics& g, bool over, bool down)
{
    const auto& t = look::theme();
    const auto area = getLocalBounds().reduced (6);         // the rest is for its shadow
    const auto radius = (float) area.getHeight() / 2;
    look::clay (g, area, radius, over && ! down ? t.key.interpolatedWith (juce::Colours::white, t.dark ? 0.12f : 0.3f) : t.key, down, 0.8f);
    const auto font = look::font (15.0f, true);
    const auto width = (int) std::ceil (juce::GlyphArrangement::getStringWidth (font, getName()));
    auto inside = area.withSizeKeepingCentre (juce::jmin (area.getWidth() - 16, 20 + 9 + width), area.getHeight()).translated (0, down ? 1 : 0);
    const auto place = inside.removeFromLeft (20).withSizeKeepingCentre (20, 20).toFloat();
    g.setColour (t.text);
    g.strokePath (icon, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), icon.getTransformToScaleToFit (place.reduced (1.0f), true));
    inside.removeFromLeft (9);
    g.setFont (font);
    g.drawFittedText (getName(), inside, juce::Justification::centredLeft, 1, 0.8f);
    if (hasKeyboardFocus (false))
        focusRing (g, area, radius - 1.0f);
}

void Switch::paintButton (Graphics& g, bool, bool)
{
    auto area = getLocalBounds();
    const auto track = area.removeFromLeft (52).withSizeKeepingCentre (52, 28);
    const bool on = getToggleState();
    Graphics::ScopedSaveState state (g);
    if (! isEnabled())
        g.beginTransparencyLayer (0.5f);
    look::well (g, track, 14.0f, on ? look::mint : look::theme().off);
    look::clay (g, Rectangle<int> (22, 22).withPosition (on ? track.getRight() - 25 : track.getX() + 3, track.getY() + 3), 11.0f, look::cream, false, 0.4f);
    area.removeFromLeft (14);
    area = area.withSizeKeepingCentre (area.getWidth(), juce::jmin (area.getHeight(), 40));
    g.setColour (look::theme().text);
    g.setFont (look::font (15.0f, true));
    g.drawFittedText (getName(), area.removeFromTop (area.getHeight() / 2), juce::Justification::centredLeft, 1, 0.8f);
    g.setColour (look::theme().soft);
    g.setFont (look::font (13.0f));
    g.drawFittedText (detail, area, juce::Justification::centredLeft, 1, 0.8f);
    if (! isEnabled())
        g.endTransparencyLayer();
    if (hasKeyboardFocus (false))
        focusRing (g, track, 13.0f);
}

void Choice::setDetail (const String& text)
{
    if (std::exchange (detail, text) == text)
        return;
    setDescription (text);
    repaint();
}

void Choice::paintButton (Graphics& g, bool over, bool down)
{
    const auto& t = look::theme();
    const bool on = getToggleState();
    const auto area = getLocalBounds().reduced (6);         // the rest is for its shadow
    const auto clay = on ? look::mint : over ? t.key.interpolatedWith (juce::Colours::white, t.dark ? 0.12f : 0.3f) : t.key;
    look::clay (g, area, 19.0f, clay, on || down, 0.8f);
    auto inside = area.reduced (20, 0).withTrimmedRight (room);
    const auto dot = inside.removeFromLeft (24).withSizeKeepingCentre (24, 24).toFloat();
    g.setColour (on ? look::ink : t.soft);
    g.drawEllipse (dot.reduced (on ? 3.5f : 1.25f), on ? 7.0f : 2.5f);
    inside.removeFromLeft (14);
    inside = inside.withSizeKeepingCentre (inside.getWidth(), 42);
    g.setFont (look::font (16.0f, true));
    g.setColour (on ? look::ink : t.text);
    g.drawFittedText (getName(), inside.removeFromTop (22), juce::Justification::centredLeft, 1, 0.8f);
    g.setFont (look::font (14.0f));
    g.setColour (on ? look::ink.withAlpha (0.9f) : t.soft);
    g.drawFittedText (detail, inside, juce::Justification::centredLeft, 1, 0.75f);
    if (hasKeyboardFocus (false))
        focusRing (g, area, 18.0f);
}
