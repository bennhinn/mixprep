#include "WaveView.h"
#include "Report.h"

namespace
{
    constexpr int barHeight = 13, reachOfEnds = 6;
}

WaveView::WaveView()
{
    setPaintingIsUnclipped (true);      // its shadow
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setTooltip ("Click to listen from there. Drag across a part to loop it.");
    setTitle ("Waveform");
}

void WaveView::show (const std::vector<juce::Range<float>>& newOverview, look::GroupColour newColours, const juce::String& newId)
{
    if (id == newId && colours.clay == newColours.clay)
        return;
    overview = newOverview;
    colours = newColours;
    id = newId;
    repaint();
}

void WaveView::setPlayhead (double where)
{
    if (! juce::approximatelyEqual (std::exchange (playhead, where), where))
        repaint();
}

void WaveView::setLoop (juce::Range<double> section, bool on)
{
    if (dragging || (loop == section && looping == on))
        return;
    loop = section;
    looping = on;
    repaint();
}

void WaveView::paint (juce::Graphics& g)
{
    const auto radius = juce::jmin (22.0f, (float) getHeight() / 2);
    const auto area = getLocalBounds().toFloat();
    look::clip (g, getLocalBounds(), radius, colours, overview, "big" + id);

    if (! loop.isEmpty())
    {
        juce::Graphics::ScopedSaveState state (g);
        juce::Path shape;
        shape.addRoundedRectangle (area, radius);
        g.reduceClipRegion (shape);
        const auto section = juce::Rectangle<float>::leftTopRightBottom (xOf (loop.getStart()), 0, juce::jmax (xOf (loop.getEnd()), xOf (loop.getStart()) + 2.0f), area.getBottom());
        const bool lit = looping || dragging;
        if (lit)
        {
            g.setColour (look::ink.withAlpha (0.42f));
            g.fillRect (area.withRight (section.getX()));
            g.fillRect (area.withLeft (section.getRight()));
        }
        const auto bar = section.withHeight (lit ? 9.0f : 5.0f).withTop (-6.0f);
        const float ends[] = { section.getX(), section.getRight() - 3.0f };
        if (lit)        // a dark rim, so it stands out on any colour of clay
        {
            g.setColour (look::ink);
            g.fillRoundedRectangle (bar.expanded (1.0f), 5.0f);
            for (auto x : ends)
                g.fillRect (x - 1.0f, 0.0f, 5.0f, area.getBottom());
        }
        g.setColour (lit ? look::theme().accent : look::ink.withAlpha (0.45f));
        g.fillRoundedRectangle (bar, 4.0f);
        for (auto x : ends)
            g.fillRect (x, 0.0f, 3.0f, area.getBottom());
        if (dragging && length > 0)
        {
            const auto from = loop.getStart() * length, to = loop.getEnd() * length;
            const auto text = mixprep::formatTime (from, true) + " - " + mixprep::formatTime (to, true) + "  (" + juce::String (to - from, 1) + " s)";
            g.setFont (look::font (14.0f, true));
            const auto width = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text) + 20.0f;
            auto label = juce::Rectangle<float> (width, 24.0f).withCentre ({ section.getCentreX(), area.getCentreY() + 3.0f });
            label.setX (juce::jlimit (8.0f, juce::jmax (8.0f, area.getRight() - width - 8.0f), label.getX()));
            g.setColour (look::ink);
            g.fillRoundedRectangle (label, 12.0f);
            g.setColour (look::cream);
            g.drawText (text, label, juce::Justification::centred, false);
        }
    }
    look::playhead (g, area, radius, playhead);
}

WaveView::Part WaveView::partAt (juce::Point<int> p) const
{
    if (loop.isEmpty())
        return Part::wave;
    const auto toStart = (float) p.x - xOf (loop.getStart()), toEnd = (float) p.x - xOf (loop.getEnd());
    // In a short section the ends mostly count from the outside, so its bar can still be reached.
    const auto inside = juce::jmin ((float) reachOfEnds, (toStart - toEnd) / 4.0f);
    if (toStart >= -(float) reachOfEnds && toStart <= inside)
        return Part::start;
    if (toEnd <= (float) reachOfEnds && toEnd >= -inside)
        return Part::end;
    return p.y < barHeight && toStart > 0 && toEnd < 0 ? Part::bar : Part::wave;
}

void WaveView::mouseMove (const juce::MouseEvent& e)
{
    const auto over = partAt (e.getPosition());
    setMouseCursor (over == Part::wave ? juce::MouseCursor::PointingHandCursor
                    : over == Part::bar ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::LeftRightResizeCursor);
}

void WaveView::mouseDown (const juce::MouseEvent& e)
{
    part = partAt (e.getPosition());
    before = loop;
    dragging = false;
}

void WaveView::mouseDrag (const juce::MouseEvent& e)
{
    if (! isEnabled() || ! e.mods.isLeftButtonDown() || onLoop == nullptr || (! dragging && std::abs (e.getDistanceFromDragStartX()) < 4))
        return;
    dragging = true;
    const auto now = whereAt (e.x), from = whereAt (e.getMouseDownX());
    const auto shortest = length > 0 ? juce::jmin (1.0, 0.1 / length) : 0.0;
    if (part == Part::wave)
        loop = juce::Range<double>::between (from, now);
    else if (part == Part::start)
        loop = { juce::jlimit (0.0, juce::jmax (0.0, before.getEnd() - shortest), before.getStart() + now - from), before.getEnd() };
    else if (part == Part::end)
        loop = { before.getStart(), juce::jlimit (juce::jmin (1.0, before.getStart() + shortest), 1.0, before.getEnd() + now - from) };
    else
        loop = before.movedToStartAt (juce::jlimit (0.0, juce::jmax (0.0, 1.0 - before.getLength()), before.getStart() + now - from));
    repaint();
}

void WaveView::mouseUp (const juce::MouseEvent& e)
{
    if (std::exchange (dragging, false))
    {
        repaint();
        const auto chosen = std::exchange (loop, before);
        if (chosen.getLength() * length >= 0.1)
            onLoop (chosen);
    }
    else if (isEnabled() && onSeek && e.mods.isLeftButtonDown())
        onSeek (whereAt (e.x));
}
