#include "ColourPicker.h"
#include <cmath>

using juce::Colour;
using juce::Graphics;
using juce::Rectangle;

namespace
{
    constexpr int columns = 9, step = 34, margin = 14;
    constexpr struct { const char* name; juce::uint32 colour; } ready[] = {
        { "Coral", 0xffff8f73 }, { "Orange", 0xfff9ae6e }, { "Yellow", 0xffffc857 }, { "Lime", 0xffa9d374 }, { "Teal", 0xff6fd0c7 },
        { "Sky", 0xff82c4ee }, { "Lilac", 0xffaeb4f2 }, { "Orchid", 0xffe7a2e2 }, { "Rose", 0xfff29db0 },
        { "Red", 0xffd9534f }, { "Brown", 0xffb07a4f }, { "Olive", 0xffa8983a }, { "Green", 0xff4fa565 }, { "Petrol", 0xff2f8f8b },
        { "Blue", 0xff4f7fd9 }, { "Purple", 0xff8a6bd1 }, { "Pink", 0xffc85fb0 }, { "Grey", 0xff9aa0a8 } };

    void ring (Graphics& g, Rectangle<float> around, float thickness)
    {
        g.setColour (look::theme().text);
        g.drawEllipse (around, thickness);
    }
}

//==============================================================================
ColourDot::ColourDot (const juce::String& name) : Button (name)
{
    setMouseClickGrabsKeyboardFocus (false);
    setPaintingIsUnclipped (true);
}

void ColourDot::setColour (Colour c)
{
    if (std::exchange (colour, c) != c)
        repaint();
}

void ColourDot::paintButton (Graphics& g, bool over, bool down)
{
    const auto area = getLocalBounds().withSizeKeepingCentre (juce::jmin (getWidth(), getHeight()), juce::jmin (getWidth(), getHeight()));
    const auto clay = palette ? look::theme().key : colour;
    if (! isEnabled())
        g.beginTransparencyLayer (0.45f);
    look::clay (g, area, (float) area.getHeight() / 2, over && ! down ? clay.interpolatedWith (juce::Colours::white, 0.2f) : clay, down, 0.5f);
    if (palette)
    {
        const auto r = (float) area.getWidth() / 2;
        const Colour drops[] = { look::theme().accent, look::sun, look::mint, look::groupColour ("Vocals", true).clay };
        for (int i = 0; i < 4; ++i)
        {
            g.setColour (drops[i]);
            g.fillEllipse (Rectangle<float> (r * 0.52f, r * 0.52f).withCentre (area.toFloat().getCentre().getPointOnCircumference (r * 0.46f, juce::MathConstants<float>::pi * (0.25f + 0.5f * (float) i))));
        }
    }
    if (! isEnabled())
        g.endTransparencyLayer();
    if (hasKeyboardFocus (false))
        ring (g, area.toFloat().expanded (2.0f), 2.0f);
}

//==============================================================================
struct ColourPicker::Swatch final : public juce::Button
{
    Swatch (const char* name, Colour c) : Button (name), colour (c)
    {
        setTooltip (name);
        setPaintingIsUnclipped (true);
    }

    void paintButton (Graphics& g, bool over, bool down) override
    {
        const auto area = getLocalBounds().reduced (4);
        look::clay (g, area, (float) area.getHeight() / 2, over && ! down ? colour.interpolatedWith (juce::Colours::white, 0.2f) : colour, down, 0.4f);
        if (getToggleState() || hasKeyboardFocus (false))
            ring (g, area.toFloat().expanded (2.5f), getToggleState() ? 2.5f : 1.5f);
    }

    const Colour colour;
};

//==============================================================================
/** Every colour there is: how strong and how bright in the square, and which one in the strip under it. */
struct ColourPicker::Field final : public juce::Component
{
    explicit Field (ColourPicker& p) : picker (p)
    {
        setTitle ("Any colour");
        setMouseCursor (juce::MouseCursor::CrosshairCursor);
    }

    void show (Colour c)
    {
        if (dragging || c == colour())
            return;
        // Greys have no hue of their own, so the strip stays where it was.
        if (c.getSaturation() > 0.0f)
            hue = c.getHue();
        saturation = c.getSaturation();
        brightness = c.getBrightness();
        repaint();
    }

    Colour colour() const               { return Colour (hue, saturation, brightness, 1.0f); }
    Rectangle<int> square() const       { return getLocalBounds().withTrimmedBottom (26); }
    Rectangle<int> strip() const        { return getLocalBounds().removeFromBottom (16); }

    void paint (Graphics& g) override
    {
        const auto a = square().toFloat(), b = strip().toFloat();
        {
            Graphics::ScopedSaveState state (g);
            juce::Path shape;
            shape.addRoundedRectangle (a, 12.0f);
            shape.addRoundedRectangle (b, 8.0f);
            g.reduceClipRegion (shape);
            g.setGradientFill (juce::ColourGradient::horizontal (juce::Colours::white, a.getX(), Colour (hue, 1.0f, 1.0f, 1.0f), a.getRight()));
            g.fillRect (a);
            g.setGradientFill (juce::ColourGradient::vertical (juce::Colours::transparentBlack, a.getY(), juce::Colours::black, a.getBottom()));
            g.fillRect (a);
            juce::ColourGradient hues (juce::Colours::red, b.getX(), 0, juce::Colours::red, b.getRight(), 0, false);
            for (int i = 1; i < 12; ++i)
                hues.addColour (i / 12.0, Colour ((float) i / 12.0f, 1.0f, 1.0f, 1.0f));
            g.setGradientFill (hues);
            g.fillRect (b);
        }
        const auto knob = [&] (juce::Point<float> at, float size, Colour c)
        {
            const auto r = Rectangle<float> (size, size).withCentre (at);
            g.setColour (look::ink.withAlpha (0.6f));
            g.fillEllipse (r.expanded (1.0f));
            g.setColour (juce::Colours::white);
            g.fillEllipse (r);
            g.setColour (c);
            g.fillEllipse (r.reduced (3.0f));
        };
        knob ({ a.getX() + 8 + saturation * (a.getWidth() - 16), a.getBottom() - 8 - brightness * (a.getHeight() - 16) }, 16.0f, colour());
        knob ({ b.getX() + 8 + hue * (b.getWidth() - 16), b.getCentreY() }, 16.0f, Colour (hue, 1.0f, 1.0f, 1.0f));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        inStrip = e.y >= strip().getY() - 5;
        dragging = true;
        move (e, false);
    }
    void mouseDrag (const juce::MouseEvent& e) override     { move (e, false); }
    void mouseUp (const juce::MouseEvent& e) override       { move (e, true); }

    void move (const juce::MouseEvent& e, bool done)
    {
        const auto part = [] (float at, int from, int length) { return juce::jlimit (0.0f, 1.0f, (at - (float) from - 8.0f) / (float) juce::jmax (1, length - 16)); };
        const auto a = square(), b = strip();
        if (inStrip)
        {
            hue = juce::jmin (0.999f, part (e.position.x, b.getX(), b.getWidth()));
            if (saturation < 0.05f)         // the strip should do something for greys too
                saturation = 0.5f;
        }
        else
        {
            saturation = part (e.position.x, a.getX(), a.getWidth());
            brightness = 1.0f - part (e.position.y, a.getY(), a.getHeight());
        }
        repaint();
        dragging = ! done;
        picker.pick (colour(), done);
    }

    ColourPicker& picker;
    float hue = 0, saturation = 0.5f, brightness = 1;
    bool dragging = false, inStrip = false;
};

//==============================================================================
ColourPicker::ColourPicker (std::vector<Subject> s, int first) : subjects (std::move (s))
{
    if (subjects.size() > 1)
        for (int i = 0; i < (int) subjects.size(); ++i)
        {
            auto* t = tabs.add (new juce::TextButton (subjects[(size_t) i].name));
            t->getProperties().set ("tab", true);
            t->setRadioGroupId (1);
            t->setClickingTogglesState (true);
            t->setPaintingIsUnclipped (true);
            t->onClick = [this, i] { choose (i); };
            addAndMakeVisible (t);
        }
    for (auto& r : ready)
    {
        auto* b = swatches.add (new Swatch (r.name, Colour (r.colour)));
        b->onClick = [this, b] { pick (b->colour, true); };
        addAndMakeVisible (b);
    }
    field = std::make_unique<Field> (*this);
    addAndMakeVisible (*field);

    code.setTitle ("Colour code");
    code.setTooltip ("The colour as a code, such as #4f7fd9");
    code.setFont (look::font (14.0f));
    code.setIndents (12, 6);
    code.setInputRestrictions (7, "#0123456789abcdefABCDEF");
    code.setSelectAllWhenFocused (true);
    code.onReturnKey = [this]
    {
        const auto text = code.getText().removeCharacters ("#");
        if (text.length() == 6)
            pick (Colour ((juce::uint32) text.getHexValue32() | 0xff000000u), true);
        else
            showNow();
    };
    addAndMakeVisible (code);
    usualButton.setPaintingIsUnclipped (true);
    usualButton.setMouseClickGrabsKeyboardFocus (false);
    usualButton.setTooltip ("Goes back to the colour MixPrep gives it");
    usualButton.onClick = [this] { pick ({}, true); };
    addAndMakeVisible (usualButton);

    setTitle ("Colours");
    setSize (columns * step + 2 * margin, 2 * margin + 32 + 10 + 2 * step + 10 + 126 + 10 + 34);
    choose (juce::jlimit (0, (int) subjects.size() - 1, first));

    // The keyboard starts at what is chosen already.
    if (! tabs.isEmpty())
        tabs[current]->setExplicitFocusOrder (1);
    else
        for (auto* b : swatches)
            if (b->getToggleState())
                b->setExplicitFocusOrder (1);
}

void ColourPicker::show (juce::Component& parent, Rectangle<int> at, std::vector<Subject> subjects, int first)
{
    juce::CallOutBox::launchAsynchronously (std::make_unique<ColourPicker> (std::move (subjects), first), at, &parent);
}

void ColourPicker::choose (int subject)
{
    current = subject;
    if (! tabs.isEmpty())
        tabs[subject]->setToggleState (true, juce::dontSendNotification);
    showNow();
}

void ColourPicker::pick (std::optional<Colour> c, bool done)
{
    auto& s = subjects[(size_t) current];
    s.now = s.onPick (c, done);
    s.usual = ! c.has_value();
    showNow();
}

void ColourPicker::showNow()
{
    const auto& s = subjects[(size_t) current];
    for (auto* b : swatches)
        b->setToggleState (b->colour == s.now, juce::dontSendNotification);
    field->show (s.now);
    code.setText ("#" + s.now.toDisplayString (false).toLowerCase(), false);
    usualButton.setEnabled (! s.usual);
}

/** The app's own colour can change while this is open. */
void ColourPicker::lookAndFeelChanged()
{
    code.applyColourToAllText (look::theme().text);
}

void ColourPicker::resized()
{
    auto area = getLocalBounds().reduced (margin);
    tabArea = area.removeFromTop (32);
    if (! tabs.isEmpty())
    {
        auto row = tabArea;
        for (int i = 0; i < tabs.size(); ++i)
            tabs[i]->setBounds (row.removeFromLeft (row.getWidth() / (tabs.size() - i)).withTrimmedBottom (-2));
    }
    area.removeFromTop (10);
    for (int i = 0; i < swatches.size(); ++i)
        swatches[i]->setBounds (area.getX() + i % columns * step, area.getY() + i / columns * step, step, step);
    area.removeFromTop (2 * step + 10);
    field->setBounds (area.removeFromTop (126));
    area.removeFromTop (10);
    code.setBounds (area.removeFromLeft (100).reduced (0, 1));
    usualButton.setBounds (area.removeFromRight (140).expanded (6, 6).withTrimmedBottom (-3));
}

void ColourPicker::paint (Graphics& g)
{
    if (! tabs.isEmpty())
        return look::well (g, tabArea, 16.0f, look::theme().groove);
    g.setFont (look::font (17.0f, true));
    look::embossedText (g, subjects.front().name, tabArea, juce::Justification::centredLeft);
}
