#include "Pictures.h"
#include <cmath>

using juce::Colour;
using juce::Graphics;
using juce::Path;
using juce::Rectangle;
using juce::String;

static const Colour lilac { 0xffe7a2e2 }, lime { 0xffa9d374 };

void pictures::bar (Graphics& g, float x, float y, float w, float h, Colour c)
{
    g.setColour (c);
    g.fillRoundedRectangle (x, y, w, h, juce::jmin (w, h) / 2);
}

void pictures::folder (Graphics& g)
{
    Path back;
    back.addRoundedRectangle (14.0f, 24.0f, 78.0f, 60.0f, 16.0f);
    back.addRoundedRectangle (14.0f, 44.0f, 182.0f, 114.0f, 16.0f);
    g.setColour (Colour (0xffe9a93a));
    g.fillPath (back);
    bar (g, 38, 14, 126, 30, look::coral);
    bar (g, 60, 38, 116, 30, look::mint);
    bar (g, 34, 60, 104, 30, lilac);
    Path front;
    front.addRoundedRectangle (14.0f, 84.0f, 182.0f, 74.0f, 16.0f, 16.0f, false, false, true, true);
    g.setColour (look::sun);
    g.fillPath (front);
    bar (g, 22, 90, 166, 5, Colour (0xffffe3a3));
}

/** What happens in this step, 216 by 150. */
static void picture (Graphics& g, int step)
{
    using pictures::bar;
    const auto card = [&] (float x, float w)
    {
        look::clay (g, Rectangle<float> (x, 10, w, 130).toNearestInt(), 21.0f, look::cream, false, 0.7f);
    };
    if (step == 0)
    {
        card (8, 200);
        bar (g, 26, 28, 150, 18, look::coral);
        bar (g, 26, 53, 110, 18, look::sun);
        bar (g, 26, 78, 164, 18, lime);
        bar (g, 26, 103, 128, 18, lilac);
    }
    else if (step == 1)
    {
        card (8, 200);
        const Colour colours[] { look::coral, look::sun, look::mint, lilac };
        const float heights[] { 52, 74, 44, 86 };
        for (int i = 0; i < 4; ++i)
        {
            const auto x = 38.0f + 44.0f * (float) i;
            bar (g, x, 28, 8, 94, Colour (0xffc5c3e6));
            look::clay (g, Rectangle<float> (x - 13, heights[i], 34, 22).toNearestInt(), 8.0f, colours[i], false, 0.4f);
        }
    }
    else
    {
        card (86, 122);
        const Colour colours[] { look::coral, look::sun, lime, look::mint, lilac };
        for (int i = 0; i < 5; ++i)
            bar (g, 98, 30.0f + 21.0f * (float) i, 98, 13, colours[i]);
        Graphics::ScopedSaveState state (g);
        g.addTransform (juce::AffineTransform::rotation (-0.157f, 52, 76));
        g.setColour (look::ink.withAlpha (0.18f));
        g.fillRoundedRectangle (9, 43, 88, 76, 18);
        g.setColour (look::coral);
        g.fillRoundedRectangle (8, 38, 88, 76, 18);
        for (const auto& [y, w] : { std::pair { 56.0f, 48.0f }, { 72.0f, 34.0f }, { 88.0f, 42.0f } })
            bar (g, 28, y, w, 9, look::cream);
    }
}

void pictures::steps (Graphics& g, Rectangle<int> area)
{
    struct Step { const char* name; const char* text; };
    static const Step steps[] { { "Drop your stems", "MixPrep names them, sorts them into groups and marks what needs a look." },
                                { "Set the mix", "Cut the silence, set levels and panning, and check it all. You hear every change, and nothing moves by itself." },
                                { "Drag it into your DAW", "Folders, colours, buses, faders and pan come along." } };
    const auto& t = look::theme();
    const auto height = (area.getHeight() - 2 * 16) / 3;
    for (int i = 0; i < 3; ++i)
    {
        auto row = area.removeFromTop (height);
        area.removeFromTop (16);
        look::well (g, row, 20.0f, t.groove);
        row = row.reduced (18, 8);
        const auto scale = juce::jmin (1.0f, (float) row.getHeight() / 150.0f, (float) row.getWidth() * 0.36f / 216.0f);
        const auto art = row.removeFromLeft (juce::roundToInt (216.0f * scale)).toFloat();
        {
            Graphics::ScopedSaveState state (g);
            g.addTransform (juce::AffineTransform::scale (scale).translated (art.getX(), art.getCentreY() - 75.0f * scale));
            picture (g, i);
        }
        row.removeFromLeft (24);

        juce::AttributedString explanation (steps[i].text);
        explanation.setFont (look::font (16.0f));
        explanation.setColour (t.text);
        juce::TextLayout layout;
        layout.createLayout (explanation, (float) row.getWidth());
        auto text = row.withSizeKeepingCentre (row.getWidth(), 34 + 8 + (int) std::ceil (layout.getHeight()));
        auto head = text.removeFromTop (34);
        const auto number = head.removeFromLeft (34);
        look::clay (g, number, 17.0f, look::mint, false, 0.5f);
        g.setFont (look::font (17.0f, true));
        g.setColour (look::ink);
        g.drawText (String (i + 1), number, juce::Justification::centred);
        head.removeFromLeft (12);
        g.setFont (look::font (20.0f, true));
        look::embossedText (g, steps[i].name, head, juce::Justification::centredLeft, t.text, 0.6f, 1, 0.8f);
        text.removeFromTop (8);
        layout.draw (g, text.toFloat());
    }
}
