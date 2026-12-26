#include "AlignView.h"
#include "Controls.h"
#include "NameBubble.h"
#include "Report.h"
#include "RowParts.h"
#include "StemList.h"
#include <cmath>

using namespace mixprep;
using juce::Graphics;
using juce::Rectangle;
using juce::String;

namespace
{
    String minus()                          { return juce::CharPointer_UTF8 ("\xe2\x88\x92"); }
    String letterO()                        { return juce::CharPointer_UTF8 ("\xc3\x98"); }

    constexpr int laneGap = 10, toolHeight = 40, stripHeight = 32, rulerHeight = 26;
    constexpr double closeUp = 12.0;                // samples for each pixel: from here on, the wave is a line
    constexpr double movesFrom = 0.001;             // seconds for each pixel: from here on, dragging moves the sound

    void key (Graphics& g, Rectangle<int> r, const String& text, bool on, juce::Colour colour)
    {
        look::clay (g, r, 11.0f, on ? colour : look::theme().key, on, 0.5f);
        g.setFont (look::font (14.0f, true));
        g.setColour (on ? look::ink : look::theme().text);
        g.drawText (text, r, juce::Justification::centred, false);
    }

    /** A colour for lines over a lane that is light or dark, just as the theme. */
    juce::Colour lineOnGlass()              { return look::theme().dark ? juce::Colours::white : look::ink; }
}

//==============================================================================
/** The names on the left, and next to them what each file sounds like where it is heard. */
struct AlignTimeline::Lanes final : public juce::Component,
                                    public juce::SettableTooltipClient
{
    enum class Part { none, name, state, solo, flip, wave };

    explicit Lanes (AlignTimeline& v) : view (v)
    {
        setPaintingIsUnclipped (true);
        setMouseClickGrabsKeyboardFocus (false);
    }

    int laneHeight() const              { return height; }
    Rectangle<int> laneArea (int i) const   { return { 0, i * (height + laneGap), getWidth(), height }; }
    Rectangle<int> waveArea (int i) const   { return laneArea (i).withTrimmedLeft (view.namesWidth()); }
    int laneAt (int y) const
    {
        const auto i = y / juce::jmax (1, height + laneGap);
        return y >= 0 && i < (int) view.shown.size() ? i : -1;
    }

    struct Names { Rectangle<int> name, state, solo, flip; };
    Names names (int i) const
    {
        auto r = laneArea (i).withWidth (view.namesWidth() - 10);
        r = r.withSizeKeepingCentre (r.getWidth(), juce::jmin (r.getHeight() - 4, 80));
        if (height > 160)
            r.setY (laneArea (i).getY() + 14);
        Names n;
        n.name = r.removeFromTop (23);
        n.state = r.removeFromTop (20);
        r.removeFromTop (6);
        auto keys = r.removeFromTop (26);
        n.solo = keys.removeFromLeft (34);
        keys.removeFromLeft (6);
        n.flip = keys.removeFromLeft (34);
        return n;
    }

    Part partAt (juce::Point<int> p) const
    {
        const auto i = laneAt (p.y);
        if (i < 0)
            return Part::none;
        const auto n = names (i);
        return waveArea (i).contains (p) ? Part::wave : n.solo.contains (p) ? Part::solo : n.flip.contains (p) ? Part::flip
             : n.state.contains (p) ? Part::state : n.name.contains (p) ? Part::name : Part::none;
    }

    const StemFile& stem (int file) const   { return view.session->files[(size_t) file]; }

    //==============================================================================
    void paint (Graphics& g) override
    {
        if (view.session == nullptr)
            return;
        const auto lines = view.grid();
        for (int i = 0; i < (int) view.shown.size(); ++i)
        {
            const auto area = laneArea (i);
            if (! g.clipRegionIntersects (area.expanded (0, laneGap)))
                continue;
            if (g.clipRegionIntersects (area.withWidth (view.namesWidth())))
                paintNames (g, i);
            if (g.clipRegionIntersects (waveArea (i).expanded (0, 8)))
                paintLane (g, i, lines);
        }
        paintMark (g);
        if (view.playhead >= 0 && view.seen.contains (view.playhead) && ! view.shown.empty())
            look::songLine (g, (float) view.xOf (view.playhead), Rectangle<int> (0, 0, getWidth(), (int) view.shown.size() * (height + laneGap) - laneGap).toFloat());
    }

    void paintNames (Graphics& g, int i)
    {
        const auto file = view.shown[(size_t) i];
        const auto n = names (i);
        const auto lane = view.laneOf ? view.laneOf (file) : Lane();
        const bool chosen = file == view.selected && view.shown.size() > 2;
        if (chosen)
        {
            g.setColour (look::theme().selection);
            g.fillRoundedRectangle (laneArea (i).withWidth (view.namesWidth() - 6).withTrimmedTop (1).withTrimmedBottom (1).toFloat(), 14.0f);
        }
        const int inset = 8;
        g.setFont (look::font (16.0f, true));
        look::embossedText (g, stem (file).name.cleanName, n.name.withTrimmedLeft (inset), juce::Justification::centredLeft, look::theme().text, 0.6f, 1, 0.75f);
        g.setFont (look::font (14.0f));
        g.setColour (look::colourFor (lane.tone));
        g.drawFittedText (lane.text, n.state.withTrimmedLeft (inset), juce::Justification::centredLeft, 1, 0.75f);
        key (g, n.solo.translated (inset, 0), "S", view.isSoloed && view.isSoloed (file), look::sun);
        key (g, n.flip.translated (inset, 0), letterO(), stem (file).mix.flipLeft, look::mint);
    }

    //==============================================================================
    /** The lowest and highest value of what is heard in this part of the song. */
    juce::Range<float> range (const StemFile& s, int file, double from, double to) const
    {
        const auto rate = s.audio.sampleRate;
        const auto length = s.audio.lengthInSamples;
        const auto first = juce::jlimit ((juce::int64) 0, length, (juce::int64) std::floor (from * rate)), last = juce::jlimit (first, length, (juce::int64) std::ceil (to * rate));
        if (first >= last)
            return {};
        const auto perPeak = (juce::int64) WaveTiles::perPeak, size = (juce::int64) WaveTiles::size;
        juce::Range<float> all;
        bool any = false, whole = view.needsTiles (s);
        for (auto t = first / size; whole && t <= (last - 1) / size; ++t)
        {
            const auto tile = tileFor (file, t, false);
            if (tile == nullptr)
            {
                whole = false;
                break;
            }
            const auto start = t * size;
            const auto from2 = (size_t) (juce::jmax ((juce::int64) 0, first - start) / perPeak), to2 = (size_t) ((juce::jmin (size, last - start) - 1) / perPeak);
            for (auto k = from2; k <= to2 && k < tile->peaks.size(); ++k)
            {
                all = any ? all.getUnionWith (tile->peaks[k]) : tile->peaks[k];
                any = true;
            }
        }
        if (whole)
            return all;
        // What is known of every file until its samples were read.
        const auto& overview = s.audio.overview;
        if (overview.empty())
            return {};
        const auto per = (double) overview.size() / s.audio.seconds();
        const auto a = (size_t) juce::jlimit (0.0, (double) overview.size() - 1, from * per), b = (size_t) juce::jlimit ((double) a, (double) overview.size() - 1, to * per - 0.001);
        all = overview[a];
        for (auto k = a + 1; k <= b; ++k)
            all = all.getUnionWith (overview[k]);
        return all;
    }

    std::shared_ptr<const WaveTiles::Tile> tileFor (int file, juce::int64 tile, bool samples) const
    {
        // The same few again and again while one lane is painted.
        if (kept.file != file || kept.tile != tile || kept.samples != samples || keptTile == nullptr)
        {
            kept = { file, tile, samples };
            keptTile = view.tiles.find (kept);
        }
        return keptTile;
    }

    /** False when these samples aren't there yet. Outside the file there is silence. */
    bool fetch (const StemFile& s, int file, juce::int64 first, std::vector<float>& out) const
    {
        const auto size = (juce::int64) WaveTiles::size;
        std::fill (out.begin(), out.end(), 0.0f);
        const auto from = juce::jmax ((juce::int64) 0, first), to = juce::jmin (s.audio.lengthInSamples, first + (juce::int64) out.size());
        for (auto at = from; at < to;)
        {
            const auto tile = tileFor (file, at / size, true);
            if (tile == nullptr)
                return false;
            const auto end = juce::jmin (to, (at / size + 1) * size);
            for (auto k = at; k < end; ++k)
                if (const auto in = (size_t) (k % size); in < tile->samples.size())
                    out[(size_t) (k - first)] = tile->samples[in];
            at = end;
        }
        return true;
    }

    /** The wave as a line, with its sound moved by this much. Empty when it wasn't read yet. */
    juce::Path lineFor (const StemFile& s, int file, int shift, Rectangle<float> area, float scale, float fromX, float toX) const
    {
        juce::Path line;
        const auto rate = s.audio.sampleRate;
        const auto perPixel = view.secondsPerPixel() * rate;
        const auto first = (juce::int64) std::floor (view.secondsAt (fromX) * rate) - 2, last = (juce::int64) std::ceil (view.secondsAt (toX) * rate) + 2;
        if (last <= first || last - first > 200000)
            return line;
        std::vector<float> samples ((size_t) (last - first));
        if (! fetch (s, file, first - shift, samples))
            return line;
        const auto y = [&] (float v) { return area.getCentreY() - v * scale; };
        const auto x = [&] (double sample) { return (float) view.xOf (sample / rate); };
        bool started = false;
        const auto go = [&] (float px, float py)
        {
            started ? line.lineTo (px, py) : line.startNewSubPath (px, py);
            started = true;
        };
        const auto step = (size_t) juce::jmax (1.0, std::floor (perPixel * 0.75));
        for (size_t i = 0; i < samples.size(); i += step)
        {
            const auto end = juce::jmin (samples.size(), i + step);
            if (step == 1)
            {
                go (x ((double) first + (double) i), y (samples[i]));
                continue;
            }
            const auto low = std::min_element (samples.begin() + (std::ptrdiff_t) i, samples.begin() + (std::ptrdiff_t) end), high = std::max_element (samples.begin() + (std::ptrdiff_t) i, samples.begin() + (std::ptrdiff_t) end);
            for (auto it : { juce::jmin (low, high), juce::jmax (low, high) })
                go (x ((double) first + (double) std::distance (samples.begin(), it)), y (*it));
        }
        return line;
    }

    //==============================================================================
    void paintLane (Graphics& g, int i, const std::vector<GridLine>& lines)
    {
        const auto file = view.shown[(size_t) i];
        const auto& s = stem (file);
        const auto& t = look::theme();
        const auto colours = StemList::colourOf (s);
        const auto wave = waveArea (i);
        const auto area = wave.toFloat();
        const bool close = view.secondsPerPixel() * s.audio.sampleRate < closeUp;
        const auto shift = view.shiftOf (file);
        const auto by = s.audio.sampleRate > 0 ? shift / s.audio.sampleRate : 0.0;
        const bool heard = ! view.isSoloed || view.isSoloed (file) || std::none_of (view.shown.begin(), view.shown.end(), [this] (int f) { return view.isSoloed (f); });

        look::well (g, wave, 14.0f, t.groove);
        Graphics::ScopedSaveState state (g);
        juce::Path rounded;
        rounded.addRoundedRectangle (area, 14.0f);
        g.reduceClipRegion (rounded);

        // The file keeps its start and its length, wherever its sound is.
        const auto left = (float) juce::jmax ((double) area.getX() - 40.0, view.xOf (0)), right = (float) juce::jmin ((double) area.getRight() + 40.0, view.xOf (s.audio.seconds()));
        const auto body = Rectangle<float>::leftTopRightBottom (left, area.getY(), juce::jmax (left, right), area.getBottom());
        if (! body.isEmpty())
        {
            if (! heard)
                g.setOpacity (0.45f);
            if (close)
            {
                g.setColour (t.dark ? juce::Colour (0x26dee2ff) : juce::Colour (0xb8fbfaff));
                g.fillRect (body);
            }
            else
            {
                if (! heard)
                    g.beginTransparencyLayer (0.45f);
                look::clay (g, body.toNearestInt(), 14.0f, colours.clay, false, 0.4f);
                if (! heard)
                    g.endTransparencyLayer();
            }
        }

        const auto line = close ? lineOnGlass() : colours.ink;
        for (auto& l : lines)
        {
            const auto x = (float) view.xOf (l.seconds);
            g.setColour (line.withAlpha (l.level == 0 ? 0.42f : l.level == 1 ? 0.2f : 0.1f));
            const auto w = l.level == 0 ? 2.0f : 1.0f;
            g.fillRect (x - w / 2, area.getY(), w, area.getHeight());
        }

        float peak = 0.02f;
        for (auto& r : s.audio.overview)
            peak = juce::jmax (peak, std::abs (r.getStart()), std::abs (r.getEnd()));
        const auto scale = area.getHeight() * 0.44f / peak * (view.isFlipped (file) ? -1.0f : 1.0f);
        const auto clip = g.getClipBounds().toFloat();
        const auto fromX = juce::jmax (area.getX(), clip.getX() - 2.0f), toX = juce::jmin (area.getRight(), clip.getRight() + 2.0f);
        const auto ink = colours.ink.withMultipliedAlpha (heard ? 0.92f : 0.4f);
        juce::Path path;
        if (close && s.audio.readable)
            path = lineFor (s, file, shift, area, scale, fromX, toX);
        if (! path.isEmpty())
        {
            const auto stroke = t.dark ? colours.clay.interpolatedWith (juce::Colours::white, 0.45f) : colours.ink;
            auto filled = path;
            const auto end = path.getCurrentPosition();
            filled.lineTo (end.x, area.getCentreY());
            filled.lineTo (path.getBounds().getX(), area.getCentreY());
            filled.closeSubPath();
            g.setColour (colours.clay.withAlpha (heard ? (t.dark ? 0.55f : 0.8f) : 0.25f));
            g.fillPath (filled);
            if (shift != 0)
            {
                const auto before = lineFor (s, file, 0, area, scale, fromX, toX);
                juce::Path dashed;
                const float dashes[] = { 5.0f, 5.0f };
                juce::PathStrokeType (1.6f).createDashedStroke (dashed, before, dashes, 2);
                g.setColour (stroke.withAlpha (0.55f));
                g.fillPath (dashed);
            }
            g.setColour (stroke.withMultipliedAlpha (heard ? 1.0f : 0.45f));
            g.strokePath (path, juce::PathStrokeType (view.secondsPerPixel() * s.audio.sampleRate > 1.5 ? 1.5f : 2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            if (view.secondsPerPixel() * s.audio.sampleRate < 0.16)     // every sample can be seen
                for (auto k = (juce::int64) std::floor (view.secondsAt (fromX) * s.audio.sampleRate); k <= (juce::int64) (view.secondsAt (toX) * s.audio.sampleRate) + 1; ++k)
                {
                    std::vector<float> one (1);
                    if (fetch (s, file, k - shift, one))
                        g.fillEllipse (Rectangle<float> (6.0f, 6.0f).withCentre ({ (float) view.xOf ((double) k / s.audio.sampleRate), area.getCentreY() - one[0] * scale }));
                }
        }
        else if (s.audio.readable)
        {
            g.setColour (close && t.dark ? colours.clay.withMultipliedAlpha (heard ? 0.9f : 0.4f) : ink);
            const auto each = view.secondsPerPixel();
            for (auto x = std::floor (fromX); x < toX; x += 1.0f)
            {
                const auto from = view.secondsAt (x) - by;
                if (from + each < 0 || from > s.audio.seconds())
                    continue;
                const auto r = range (s, file, from, from + each);
                const auto a = area.getCentreY() - r.getEnd() * scale, b = area.getCentreY() - r.getStart() * scale;
                const auto top = juce::jmin (a, b), bottom = juce::jmax (a, b, top + 1.2f);
                g.fillRect (x, top, 1.0f, bottom - top);
            }
        }

        // What a cut takes away.
        if (! s.parts.empty())
        {
            auto from = 0.0;
            g.setColour (t.dark ? juce::Colour (0xa8141430) : juce::Colour (0xb8dfe0f6));
            const auto gone = [&] (double a, double b)
            {
                const auto x1 = (float) juce::jmax ((double) area.getX(), view.xOf (a)), x2 = (float) juce::jmin ((double) area.getRight(), view.xOf (b));
                if (x2 > x1)
                    g.fillRect (x1, area.getY(), x2 - x1, area.getHeight());
            };
            for (auto& p : partsInSong (s))
            {
                gone (from, p.getStart());
                from = p.getEnd();
            }
            gone (from, s.audio.seconds());
        }

        if (close && shift != 0 && height > 120)
        {
            g.setFont (look::font (13.0f));
            g.setColour (t.text.withAlpha (0.85f));
            g.drawText ("- - -  where it was", wave.reduced (14, 8), juce::Justification::bottomRight, false);
        }
    }

    /** Where the hit is that both have, and the way that the other one went to it. */
    void paintMark (Graphics& g)
    {
        if (! view.mark || view.shown.size() != 2)
            return;
        const auto x = view.xOf (*view.mark);
        const auto all = waveArea (0).getUnion (waveArea (1));
        if (x < all.getX() || x > all.getRight() || view.secondsPerPixel() > movesFrom)
            return;
        g.setColour (look::theme().accent);
        const juce::Line<float> line ((float) x, (float) all.getY(), (float) x, (float) all.getBottom());
        const float dashes[] = { 7.0f, 5.0f };
        g.drawDashedLine (line, dashes, 2, 2.5f);

        for (int i = 0; i < 2; ++i)
        {
            const auto file = view.shown[(size_t) i];
            const auto shift = view.shiftOf (file);
            if (shift == 0 || (view.laneOf && ! view.laneOf (file).moves))
                continue;
            const auto by = shift / stem (file).audio.sampleRate;
            const auto was = view.xOf (view.markWas), now = view.xOf (view.markWas + by);
            const auto wave = waveArea (i);
            const auto y = (float) wave.getY() + 26.0f;
            const auto text = shiftText (shift, stem (file).audio.sampleRate);
            const auto font = look::font (15.0f, true);
            const auto width = 28 + (int) std::ceil (juce::GlyphArrangement::getStringWidth (font, text));
            // The words are where it came from, so that they are never in the way of the hit.
            auto bubble = Rectangle<int> (width, 32).withCentre ({ 0, (int) y });
            bubble.setX (shift < 0 ? (int) was + 12 : (int) was - 12 - width);
            bubble.setX (juce::jlimit (wave.getX() + 6, juce::jmax (wave.getX() + 6, wave.getRight() - 6 - width), bubble.getX()));
            if (std::abs (now - was) > 12 && was > wave.getX() && was < wave.getRight() && now > wave.getX() && now < wave.getRight())
            {
                juce::Path arrow;
                const auto way = now < was ? 1.0f : -1.0f;
                arrow.startNewSubPath ((float) was + way * 4.0f, y);
                arrow.lineTo ((float) now + way * 3.0f, y);
                arrow.startNewSubPath ((float) now + way * 10.0f, y - 6.0f);
                arrow.lineTo ((float) now + way * 3.0f, y);
                arrow.lineTo ((float) now + way * 10.0f, y + 6.0f);
                g.setColour (look::theme().text);
                g.strokePath (arrow, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            look::clay (g, bubble, 16.0f, look::theme().key, false, 0.6f);
            g.setFont (font);
            g.setColour (look::theme().text);
            g.drawText (text, bubble, juce::Justification::centred, false);
        }
    }

    //==============================================================================
    bool canDrag (int file) const
    {
        return stem (file).audio.readable && ! view.asRecorded && view.secondsPerPixel() <= movesFrom && (! view.laneOf || view.laneOf (file).moves);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        drag = Way::none;
        dragLane = laneAt (e.y);
        const auto part = partAt (e.getPosition());
        if (dragLane < 0 || view.session == nullptr)
            return;
        const auto file = view.shown[(size_t) dragLane];
        if (part == Part::solo && view.onSolo)
            view.onSolo (file);
        else if (part == Part::flip && view.onFlip)
            view.onFlip (file);
        else if (part == Part::name || part == Part::state)
            view.onSelect (file);
        else if (part == Part::wave && (e.mods.isLeftButtonDown() || e.mods.isMiddleButtonDown()))
        {
            drag = Way::waiting;
            dragFrom = view.seen;
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (drag == Way::none || dragLane >= (int) view.shown.size())
            return;
        const auto file = view.shown[(size_t) dragLane];
        if (drag == Way::waiting)
        {
            if (std::abs (e.getDistanceFromDragStartX()) < 3)
                return;
            drag = e.mods.isLeftButtonDown() && canDrag (file) ? Way::sound : Way::view;
            if (drag == Way::sound)
            {
                view.onSelect (file);
                view.onDragStart (file);
                dragSamples = view.session->files[(size_t) file].shift;
                lastX = (float) e.getMouseDownX();
            }
            setMouseCursor (drag == Way::sound ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::DraggingHandCursor);
        }
        if (drag == Way::sound)
        {
            const auto rate = stem (file).audio.sampleRate;
            // With Shift every few pixels are one sample, however far it is zoomed in.
            dragSamples += (e.position.x - lastX) * (e.mods.isShiftDown() ? juce::jmin (0.25, view.secondsPerPixel() * rate) : view.secondsPerPixel() * rate);
            lastX = e.position.x;
            const auto most = (double) mostShiftOf (stem (file));
            dragSamples = juce::jlimit (-most, most, dragSamples);
            view.onDrag (file, juce::roundToInt (dragSamples));
        }
        else
            view.show (dragFrom - e.getDistanceFromDragStartX() * view.secondsPerPixel());
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        const auto was = std::exchange (drag, Way::none);
        if (was == Way::sound)
            view.onDragEnd();
        else if (was == Way::waiting && dragLane < (int) view.shown.size())
        {
            view.onSelect (view.shown[(size_t) dragLane]);
            view.onSeek (juce::jlimit (0.0, view.length, view.secondsAt (e.x)));
        }
        mouseMove (e);
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const auto i = laneAt (e.y);
        if (i >= 0 && partAt (e.getPosition()) == Part::state)
            view.onReset (view.shown[(size_t) i]);
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override  { view.mouseWheelMove (e.getEventRelativeTo (&view), wheel); }
    void mouseMagnify (const juce::MouseEvent& e, float factor) override                            { view.mouseMagnify (e.getEventRelativeTo (&view), factor); }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto part = partAt (e.getPosition());
        const auto i = laneAt (e.y);
        String text;
        auto pointer = juce::MouseCursor::NormalCursor;
        if (i >= 0 && view.session != nullptr)
        {
            const auto file = view.shown[(size_t) i];
            if (part == Part::wave)
                pointer = canDrag (file) ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::PointingHandCursor;
            else if (part == Part::solo || part == Part::flip)
                pointer = juce::MouseCursor::PointingHandCursor;
            text = part == Part::name ? stem (file).relativePath
                 : part == Part::state && stem (file).shift != 0 ? String ("Double-click to put it back to where it was recorded")
                 : part == Part::solo ? String ("Solo. Only for listening.")
                 : part == Part::flip ? String ("Turns the polarity around")
                 : String();
        }
        setTooltip (text);
        setMouseCursor (pointer);
    }

    AlignTimeline& view;
    int height = 100;

private:
    enum class Way { none, waiting, sound, view } drag = Way::none;
    int dragLane = -1;
    double dragSamples = 0;
    float lastX = 0;
    juce::Range<double> dragFrom;
    mutable WaveTiles::Want kept { -1, 0, false };
    mutable std::shared_ptr<const WaveTiles::Tile> keptTile;

public:
    void forgetTile()       { kept.file = -1; keptTile = nullptr; }
};

//==============================================================================
/** Bars or time above the lanes. Dragging across it chooses what to loop. */
struct AlignTimeline::Ruler final : public juce::Component,
                                    public juce::SettableTooltipClient
{
    explicit Ruler (AlignTimeline& v) : view (v)
    {
        setMouseClickGrabsKeyboardFocus (false);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTooltip ("Click to listen from there. Drag to choose what to loop.");
    }

    void paint (Graphics& g) override
    {
        const auto left = view.namesWidth();
        auto area = getLocalBounds().withTrimmedLeft (left);
        Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (area.expanded (3, 0).withRight (getWidth()));
        const auto& t = look::theme();
        if (const auto shown = choosing.isEmpty() ? view.loop : choosing; ! shown.isEmpty())
        {
            const auto a = (float) juce::jmax ((double) left - 20, view.xOf (shown.getStart())), b = (float) juce::jmin ((double) getWidth() + 20, view.xOf (shown.getEnd()));
            if (b > a)
            {
                g.setColour (t.accent.withAlpha (view.looping || ! choosing.isEmpty() ? 0.75f : 0.25f));
                g.fillRoundedRectangle (a, (float) getHeight() - 7.0f, juce::jmax (3.0f, b - a), 6.0f, 3.0f);
            }
        }
        for (auto& l : view.grid())
        {
            const auto x = (float) view.xOf (l.seconds);
            if (l.text.isEmpty() || x < (float) left - 1.0f)
                continue;
            const bool strong = l.level == 0;
            g.setFont (look::font (14.0f, strong));
            if (x + juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), l.text) > (float) getWidth() + 2.0f)
                continue;
            g.setColour (t.text.withAlpha (strong ? 1.0f : 0.8f));
            g.fillRect (x - 1.0f, (float) getHeight() - 7.0f, strong ? 2.0f : 1.0f, 7.0f);
            g.drawText (l.text, juce::roundToInt (x) - 1, 0, 100, getHeight() - 7, juce::Justification::centredLeft, false);
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.getDistanceFromDragStart() < 4 && choosing.isEmpty())
            return;
        const auto at = [this] (int x) { return juce::jlimit (0.0, view.length, view.secondsAt (juce::jlimit (view.namesWidth(), getWidth(), x))); };
        choosing = juce::Range<double>::between (at (e.getMouseDownX()), at (e.x));
        repaint();
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        const auto wanted = std::exchange (choosing, {});
        repaint();
        if (wanted.isEmpty())
        {
            if (e.x >= view.namesWidth() - 4)
                view.onSeek (juce::jlimit (0.0, view.length, view.secondsAt (e.x)));
        }
        else
            view.onLoop (wanted);
    }

    AlignTimeline& view;
    juce::Range<double> choosing;
};

//==============================================================================
/** The whole song, with a frame around what is seen below it. */
struct AlignTimeline::Strip final : public juce::Component,
                                    public juce::SettableTooltipClient
{
    explicit Strip (AlignTimeline& v) : view (v)
    {
        setMouseClickGrabsKeyboardFocus (false);
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        setTooltip ("The whole song. Drag the frame to what you want to see.");
    }

    void update()
    {
        columns.clear();
        if (view.session == nullptr || view.length <= 0)
            return;
        columns.resize ((size_t) juce::jmax (1, getWidth() / 3));
        for (auto f : view.shown)
        {
            const auto& a = view.session->files[(size_t) f].audio;
            if (a.overview.empty() || a.seconds() <= 0)
                continue;
            const auto step = view.length / (double) columns.size() / a.seconds() * (double) a.overview.size();
            for (size_t i = 0; i < columns.size(); ++i)
                for (auto k = (size_t) ((double) i * step); k < juce::jmin (a.overview.size(), juce::jmax ((size_t) ((double) i * step) + 1, (size_t) ((double) (i + 1) * step))); ++k)
                    columns[i] = juce::jmax (columns[i], std::abs (a.overview[k].getStart()), std::abs (a.overview[k].getEnd()));
        }
        const auto most = std::max_element (columns.begin(), columns.end());
        if (const auto peak = most != columns.end() ? *most : 0.0f; peak > 0)
            for (auto& c : columns)
                c /= peak;
        repaint();
    }

    Rectangle<float> frame() const
    {
        const auto area = getLocalBounds().toFloat().reduced (1.5f);
        const auto per = view.length > 0 ? area.getWidth() / (float) view.length : 0.0f;
        const auto width = juce::jmax (12.0f, (float) view.seen.getLength() * per);
        const auto middle = area.getX() + (float) (view.seen.getStart() + view.seen.getLength() / 2) * per;
        return { juce::jlimit (area.getX(), juce::jmax (area.getX(), area.getRight() - width), middle - width / 2), area.getY(), juce::jmin (area.getWidth(), width), area.getHeight() };
    }

    void paint (Graphics& g) override
    {
        const auto& t = look::theme();
        look::well (g, getLocalBounds().reduced (0, 3), 10.0f, t.groove);
        g.setColour (t.text.withAlpha (0.6f));
        const auto middle = (float) getHeight() / 2, half = middle - 7.0f;
        for (size_t i = 0; i < columns.size(); ++i)
            g.fillRect ((float) i * 3.0f + 0.5f, middle - juce::jmax (0.7f, columns[i] * half), 2.0f, 2.0f * juce::jmax (0.7f, columns[i] * half));
        if (view.playhead >= 0 && view.length > 0)
        {
            g.setColour (t.text);
            g.fillRect ((float) (view.playhead / view.length) * (float) getWidth() - 1.0f, 3.0f, 2.0f, (float) getHeight() - 6.0f);
        }
        g.setColour (t.accent);
        g.drawRoundedRectangle (frame(), 7.0f, 3.0f);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto f = frame().expanded (4.0f, 0.0f);
        offset = f.contains (e.position) ? e.position.x - f.getCentreX() : 0.0f;
        mouseDrag (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const auto middle = (double) (e.position.x - offset) / juce::jmax (1, getWidth()) * view.length;
        view.show (view.seen + (middle - (view.seen.getStart() + view.seen.getLength() / 2)));
    }

    AlignTimeline& view;
    std::vector<float> columns;
    float offset = 0;
};

struct AlignTimeline::ZoomSlider final : public juce::Slider
{
    ZoomSlider()
    {
        setSliderStyle (LinearHorizontal);
        setTextBoxStyle (NoTextBox, true, 0, 0);
        setRange (0.0, 1.0);
        setWantsKeyboardFocus (false);
        setMouseClickGrabsKeyboardFocus (false);
        setScrollWheelEnabled (false);
        setTitle ("Zoom");
        setTooltip ("Zoom. Ctrl and the mouse wheel do the same.");
        setPaintingIsUnclipped (true);
    }

    void paint (Graphics& g) override
    {
        const auto middle = getHeight() / 2;
        look::well (g, { 4, middle - 3, getWidth() - 8, 6 }, 3.0f, look::theme().groove);
        look::clay (g, Rectangle<int> (20, 20).withCentre ({ juce::roundToInt (getPositionOfValue (getValue())), middle }), 10.0f, look::theme().accent, isMouseButtonDown(), 0.6f);
    }
};

//==============================================================================
AlignTimeline::AlignTimeline()
{
    setTitle ("Stems on a timeline");
    setWantsKeyboardFocus (true);
    tiles.mayRead = [this] { return ! mayRead || mayRead(); };
    tiles.onReady = [this]
    {
        lanes->forgetTile();
        lanes->repaint();
        if (onLoaded)
            onLoaded();
    };
    for (auto* b : { &barsButton, &timeButton, &tempoButton, &tapButton, &outButton, &inButton, &allButton })
    {
        b->setMouseClickGrabsKeyboardFocus (false);
        b->setPaintingIsUnclipped (true);
        addAndMakeVisible (b);
    }
    for (auto* b : { &barsButton, &timeButton })
    {
        b->getProperties().set ("tab", true);
        b->setRadioGroupId (1);
        b->setClickingTogglesState (true);
        b->onClick = [this, b]
        {
            // The one that goes off is told as well, and before the other one is on.
            if (! b->getToggleState())
                return;
            if (! showsTime() && session != nullptr && ! session->tempo.isKnown())
            {
                setTimeGrid (true);
                return chooseTempo();
            }
            repaint();
            if (onGrid)
                onGrid();
        };
    }
    barsButton.setTooltip ("Lines at bars and beats");
    timeButton.setTooltip ("Lines at seconds and milliseconds");
    timeButton.setToggleState (true, juce::dontSendNotification);
    tempoButton.setTooltip ("The tempo and the time signature. They also go into the song file.");
    tempoButton.onClick = [this] { chooseTempo(); };
    tapButton.setTooltip ("Click along with the beat, four times or more (T)");
    tapButton.setTriggeredOnMouseDown (true);
    tapButton.onClick = [this] { tap(); };
    outButton.setButtonText (minus());
    outButton.setTitle ("Zoom out");
    inButton.setTitle ("Zoom in");
    outButton.onClick = [this] { zoom (0.5); };
    inButton.onClick = [this] { zoom (2.0); };
    allButton.setTooltip ("The whole song, with every stem");
    allButton.onClick = [this] { onAll(); };
    slider = std::make_unique<ZoomSlider>();
    slider->onValueChange = [this]
    {
        const auto wanted = length * std::pow (shortestView() / juce::jmax (shortestView(), length), slider->getValue());
        zoom (seen.getLength() / wanted);
    };
    addAndMakeVisible (*slider);
    strip = std::make_unique<Strip> (*this);
    ruler = std::make_unique<Ruler> (*this);
    addAndMakeVisible (*strip);
    addAndMakeVisible (*ruler);
    lanes = std::make_unique<Lanes> (*this);
    viewport.setViewedComponent (lanes.get(), false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (12);
    viewport.setWantsKeyboardFocus (false);
    viewport.onMove = [this] { askForTiles(); };
    addAndMakeVisible (viewport);
}

AlignTimeline::~AlignTimeline() = default;

void AlignTimeline::glided()
{
    if (juce::Time::getMillisecondCounterHiRes() - gliding.start > 340)
    {
        gliding.file = -1;
        glideTimer.stopTimer();
    }
    lanes->repaint();
}

void AlignTimeline::setSession (Session* s)
{
    session = s;
    shown.clear();
    selected = -1;
    length = 0;
    playhead = -1;
    loop = {};
    mark = {};
    asRecorded = false;
    gliding.file = -1;
    taps.clear();
    tiles.ask ({});
    if (session != nullptr)
    {
        std::vector<juce::File> files;
        for (auto& f : session->files)
        {
            files.push_back (f.file);
            if (f.audio.readable)
                length = juce::jmax (length, f.audio.seconds());
        }
        tiles.setFiles (std::move (files));
    }
    else
        tiles.setFiles ({});        // frees the memory
    lanes->forgetTile();
    seen = { 0, length };
    updateTools();
}

void AlignTimeline::setShown (std::vector<int> files)
{
    shown = std::move (files);
    viewport.setViewPosition (0, 0);
    layOutLanes();
    scrollToSelected();
    strip->update();
    askForTiles();
    lanes->repaint();
}

void AlignTimeline::setSelected (int file)
{
    if (std::exchange (selected, file) == file)
        return;
    scrollToSelected();
    askForTiles();
    lanes->repaint();
}

void AlignTimeline::scrollToSelected()
{
    for (int i = 0; i < (int) shown.size(); ++i)
        if (shown[(size_t) i] == selected)
        {
            const auto row = lanes->laneArea (i);
            const auto area = viewport.getViewArea();
            if (row.getY() < area.getY() || row.getBottom() > area.getBottom())
                viewport.setViewPosition (0, row.getY() < area.getY() ? row.getY() : row.getBottom() - area.getHeight());
        }
}

void AlignTimeline::update (bool recorded)
{
    asRecorded = recorded;
    updateTools();
    askForTiles();
    lanes->repaint();
}

void AlignTimeline::glide (int file, int fromShift)
{
    gliding.file = file;
    gliding.from = fromShift;
    gliding.start = juce::Time::getMillisecondCounterHiRes();
    glideTimer.startTimerHz (60);
}

int AlignTimeline::shiftOf (int file) const
{
    if (asRecorded)
        return 0;
    const auto now = session->files[(size_t) file].shift;
    if (file != gliding.file)
        return now;
    const auto t = juce::jlimit (0.0, 1.0, (juce::Time::getMillisecondCounterHiRes() - gliding.start) / 320.0), soft = t * t * (3.0 - 2.0 * t);
    return juce::roundToInt (gliding.from + (now - gliding.from) * soft);
}

bool AlignTimeline::isFlipped (int file) const  { return ! asRecorded && session->files[(size_t) file].mix.flipLeft; }

void AlignTimeline::setPlayhead (double seconds, bool playing)
{
    if (session == nullptr || juce::approximatelyEqual (seconds, playhead))
        return;
    const auto refresh = [this]
    {
        if (playhead < 0)
            return;
        if (seen.contains (playhead))
            lanes->repaint (juce::roundToInt (xOf (playhead)) - 5, 0, 10, lanes->getHeight());
        if (length > 0)
            strip->repaint (juce::roundToInt (playhead / length * strip->getWidth()) - 3, 0, 6, strip->getHeight());
    };
    refresh();
    const bool wasSeen = playhead >= 0 && seen.contains (playhead);
    playhead = seconds;
    refresh();
    // It goes on to the next page, but only when the one who looks was looking at it.
    if (playing && wasSeen && ! seen.contains (seconds) && seen.getLength() >= 2.0 && ! juce::Component::isMouseButtonDownAnywhere())
        show (seen.movedToStartAt (seconds - seen.getLength() * 0.03));
}

void AlignTimeline::setLoop (juce::Range<double> l, bool on)
{
    if (l == loop && on == looping)
        return;
    loop = l;
    looping = on;
    ruler->repaint();
}

void AlignTimeline::setMark (std::optional<double> hit, double was)
{
    mark = hit;
    markWas = was;
    lanes->repaint();
}

//==============================================================================
double AlignTimeline::secondsPerPixel() const   { return seen.getLength() / juce::jmax (1, lanes->getWidth() - namesWidth()); }
double AlignTimeline::xOf (double s) const      { return namesWidth() + (s - seen.getStart()) / juce::jmax (1.0e-9, secondsPerPixel()); }
double AlignTimeline::secondsAt (double x) const    { return seen.getStart() + (x - namesWidth()) * secondsPerPixel(); }
double AlignTimeline::shortestView() const      { return juce::jmin (length, 0.001); }

std::vector<GridLine> AlignTimeline::grid() const
{
    // Closer than the smallest part of a beat, only time says something.
    const auto* tempo = session != nullptr && ! showsTime() && session->tempo.isKnown() && seen.getLength() > 60.0 / session->tempo.bpm / 8.0 ? &session->tempo : nullptr;
    return gridFor (seen, lanes->getWidth() - namesWidth(), tempo);
}

void AlignTimeline::show (juce::Range<double> wanted)
{
    if (length <= 0)
        return;
    const auto size = juce::jlimit (shortestView(), length, wanted.getLength());
    if (! juce::approximatelyEqual (size, wanted.getLength()))
        wanted = juce::Range<double>::withStartAndLength (wanted.getStart() + (wanted.getLength() - size) / 2, size);
    wanted = juce::Range<double> (0, length).constrainRange (wanted);
    if (wanted == seen)
        return;
    seen = wanted;
    lanes->repaint();
    ruler->repaint();
    strip->repaint();
    updateTools();
    askForTiles();
}

void AlignTimeline::showAll()               { show ({ 0, length }); }

/** Around the middle, or the playhead when it can be seen. */
void AlignTimeline::zoom (double factor, std::optional<double> around)
{
    if (length <= 0)
        return;
    const auto place = around ? *around : mark && shown.size() == 2 && seen.contains (*mark) ? *mark : playhead > 0 && seen.contains (playhead) ? playhead : seen.getStart() + seen.getLength() / 2;
    const auto size = juce::jlimit (shortestView(), length, seen.getLength() / factor);
    const auto share = (place - seen.getStart()) / seen.getLength();
    show (juce::Range<double>::withStartAndLength (place - share * size, size));
}

bool AlignTimeline::needsTiles (const StemFile& s) const
{
    return s.audio.overview.empty() || secondsPerPixel() < 0.9 * s.audio.seconds() / (double) s.audio.overview.size();
}

void AlignTimeline::askForTiles()
{
    std::vector<WaveTiles::Want> wants;
    if (session != nullptr && isVisible())
    {
        const auto area = viewport.getViewArea();
        for (int pass = 0; pass < 2; ++pass)
            for (int i = 0; i < (int) shown.size(); ++i)
            {
                const auto file = shown[(size_t) i];
                const auto& s = session->files[(size_t) file];
                if ((pass == 0) != (file == selected || shown.size() == 2) || ! lanes->laneArea (i).intersects (area) || ! s.audio.readable || ! needsTiles (s))
                    continue;
                const bool close = secondsPerPixel() * s.audio.sampleRate < closeUp;
                const auto room = std::abs (s.shift) + (close ? 256 : 0);
                const auto last = (s.audio.lengthInSamples - 1) / WaveTiles::size;
                const auto from = juce::jlimit ((juce::int64) 0, last, ((juce::int64) (seen.getStart() * s.audio.sampleRate) - room) / WaveTiles::size),
                           to = juce::jlimit (from, last, ((juce::int64) (seen.getEnd() * s.audio.sampleRate) + room) / WaveTiles::size);
                for (auto t = from; t <= to; ++t)
                    wants.push_back ({ file, t, close });
            }
        for (auto& w : alsoWanted)
            wants.push_back (w);
    }
    tiles.ask (std::move (wants));
}

std::optional<float> AlignTimeline::peakIn (int file, juce::int64 first, int num)
{
    const auto& s = session->files[(size_t) file];
    const auto from = juce::jmax ((juce::int64) 0, first), to = juce::jmin (s.audio.lengthInSamples, first + num);
    float most = 0;
    alsoWanted.clear();
    for (auto t = from / WaveTiles::size; from < to && t <= (to - 1) / WaveTiles::size; ++t)
    {
        const WaveTiles::Want want { file, t, true };
        const auto tile = tiles.find (want);
        if (tile == nullptr)
        {
            alsoWanted.push_back (want);
            continue;
        }
        const auto start = t * WaveTiles::size;
        for (auto k = juce::jmax (from, start); k < juce::jmin (to, start + (juce::int64) tile->samples.size()); ++k)
            most = juce::jmax (most, std::abs (tile->samples[(size_t) (k - start)]));
    }
    if (alsoWanted.empty())
        return most;
    askForTiles();
    return {};
}

//==============================================================================
void AlignTimeline::setTempo (Tempo t)
{
    if (session == nullptr)
        return;
    session->tempo = legalTempo (t);
    setTimeGrid (false);
    updateTools();
    repaint();
    if (session->tempo.isKnown() && onGrid)
        onGrid();
    if (onTempo)
        onTempo();
}

void AlignTimeline::chooseTempo()
{
    if (session == nullptr)
        return;
    const SafePointer<AlignTimeline> safe (this);
    const auto type = [safe]
    {
        if (safe == nullptr || safe->session == nullptr)
            return;
        const auto& now = safe->session->tempo;
        NameBubble::show (*safe->getTopLevelComponent(), safe->tempoButton.getScreenBounds().reduced (8, 6), "Beats per minute", now.isKnown() ? tempoText (now.bpm) : String ("120"), "Set",
                          [safe] (const String& text)
        {
            if (safe == nullptr || safe->session == nullptr)
                return;
            auto tempo = safe->session->tempo;
            tempo.bpm = text.replaceCharacter (',', '.').retainCharacters ("0123456789.").getDoubleValue();
            if (legalTempo (tempo).isKnown())
                safe->setTempo (tempo);
        });
    };
    const auto now = session->tempo;
    if (! now.isKnown())
        return type();

    juce::PopupMenu menu;
    const auto item = [&menu, safe] (const String& name, bool ticked, Tempo tempo, bool enabled = true)
    {
        menu.addItem (name, enabled, ticked, [safe, tempo] { if (safe != nullptr) safe->setTempo (tempo); });
    };
    menu.addItem ("Type the tempo...", type);
    const auto with = [now] (double bpm) { return Tempo { bpm, now.beats, now.unit }; };
    item ("Half as fast, " + tempoText (now.bpm / 2), false, with (now.bpm / 2), now.bpm / 2 >= slowestTempo);
    item ("Twice as fast, " + tempoText (now.bpm * 2), false, with (now.bpm * 2), now.bpm * 2 <= fastestTempo);
    menu.addSeparator();
    static constexpr int signatures[][2] = { { 2, 4 }, { 3, 4 }, { 4, 4 }, { 5, 4 }, { 6, 8 }, { 7, 8 }, { 12, 8 } };
    for (auto& s : signatures)
        item (String (s[0]) + "/" + String (s[1]), now.beats == s[0] && now.unit == s[1], { now.bpm, s[0], s[1] });
    menu.addSeparator();
    item ("Forget the tempo", false, {});
    menu.showMenuAsync (look::menuOptions (*this).withTargetComponent (tempoButton).withStandardItemHeight (32));
}

void AlignTimeline::tap()
{
    const auto now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
    if (! taps.empty() && now - taps.back() > 2.5)
        taps.clear();
    taps.push_back (now);
    if (taps.size() > 24)
        taps.erase (taps.begin());
    if (const auto bpm = tempoFromTaps (taps); bpm > 0 && session != nullptr)
        setTempo ({ bpm, session->tempo.beats, session->tempo.unit });
    else
        updateTools();
}

void AlignTimeline::setHint (const String& text)
{
    if (hint != text)
    {
        hint = text;
        repaint (hintArea);
    }
}

/** Bars need a tempo. */
void AlignTimeline::setTimeGrid (bool time)     { (time || session == nullptr || ! session->tempo.isKnown() ? timeButton : barsButton).setToggleState (true, juce::dontSendNotification); }

void AlignTimeline::updateTools()
{
    const auto tempo = session != nullptr ? session->tempo : Tempo();
    tempoButton.setButtonText (tempo.isKnown() ? tempoText (tempo.bpm) + (tempo.beats == 4 && tempo.unit == 4 ? String (" BPM") : "  " + String (tempo.beats) + "/" + String (tempo.unit)) : String ("Set tempo"));
    const auto shortest = shortestView();
    if (length > shortest && shortest > 0)
        slider->setValue (juce::jlimit (0.0, 1.0, std::log (length / seen.getLength()) / std::log (length / shortest)), juce::dontSendNotification);
    slider->repaint();
    outButton.setEnabled (! isAll());
    inButton.setEnabled (length > 0 && seen.getLength() > shortest * 1.001);
    setHint (seen.getLength() < 1.0 ? "Drag a wave to move its sound. With Shift it goes sample by sample." : "Click to listen from there. Zoom with Ctrl and the wheel.");
}

//==============================================================================
void AlignTimeline::resized()
{
    auto area = getLocalBounds();
    auto tools = area.removeFromTop (toolHeight);
    const bool narrow = getWidth() < 700, tight = getHeight() < 540;
    gridWord = narrow ? Rectangle<int>() : tools.removeFromLeft (44).withTrimmedLeft (4);
    gridTabs = tools.removeFromLeft (narrow ? 132 : 164).withSizeKeepingCentre (narrow ? 132 : 164, 38);
    auto inTabs = gridTabs.reduced (3, 0);
    const auto half = inTabs.getWidth() / 2;
    placeClay (barsButton, inTabs.removeFromLeft (half).reduced (0, 3));
    placeClay (timeButton, inTabs.reduced (0, 3));
    tools.removeFromLeft (narrow ? 8 : 14);
    placeClay (tempoButton, tools.removeFromLeft (narrow ? 92 : 108).reduced (0, 3));
    tools.removeFromLeft (8);
    placeClay (tapButton, tools.removeFromLeft (52).reduced (0, 3));
    placeClay (allButton, tools.removeFromRight (narrow ? 50 : 72).reduced (0, 3));
    tools.removeFromRight (10);
    placeClay (inButton, tools.removeFromRight (34).reduced (0, 3));
    tools.removeFromRight (4);
    const auto room = juce::jmin (170, tools.getWidth() - 34 - 4 - 8);
    slider->setVisible (room >= 60);
    if (slider->isVisible())
        slider->setBounds (tools.removeFromRight (room).withSizeKeepingCentre (room, 28));
    tools.removeFromRight (4);
    placeClay (outButton, tools.removeFromRight (34).reduced (0, 3));
    zoomWord = tools.getWidth() >= 62 ? tools.removeFromRight (56) : Rectangle<int>();

    area.removeFromTop (tight ? 6 : 10);
    strip->setBounds (area.removeFromTop (stripHeight));
    area.removeFromTop (tight ? 4 : 10);
    ruler->setBounds (area.removeFromTop (rulerHeight));
    hintArea = area.removeFromBottom (24);
    area.removeFromBottom (4);
    viewport.setBounds (area.withTrimmedTop (2));
    layOutLanes();
    viewport.setViewPosition (0, 0);
    scrollToSelected();
    strip->update();
    updateTools();
    askForTiles();
}

void AlignTimeline::layOutLanes()
{
    const auto n = juce::jmax (1, (int) shown.size());
    const auto room = (viewport.getHeight() - (n - 1) * laneGap) / n;
    lanes->height = n <= 2 ? juce::jlimit (80, 300, room) : juce::jlimit (88, 118, room);
    const auto all = n * (lanes->height + laneGap) - laneGap;
    lanes->setSize (viewport.getWidth() - (all > viewport.getHeight() ? viewport.getScrollBarThickness() + 4 : 0), all);
    ruler->setSize (lanes->getWidth(), ruler->getHeight());
}

void AlignTimeline::paint (Graphics& g)
{
    look::well (g, gridTabs, 19.0f, look::theme().groove);
    g.setFont (look::font (15.0f));
    g.setColour (look::theme().soft);
    g.drawText ("Grid", gridWord, juce::Justification::centredLeft, false);
    if (! zoomWord.isEmpty())
        g.drawText ("Zoom", zoomWord, juce::Justification::centred, false);
    g.setFont (look::font (14.0f));
    g.drawFittedText (hint, hintArea.withTrimmedLeft (namesWidth()), juce::Justification::centred, 1, 0.75f);
}

void AlignTimeline::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const auto at = e.getEventRelativeTo (lanes.get()).position.x;
    const auto sideways = std::abs (wheel.deltaX) > std::abs (wheel.deltaY) ? wheel.deltaX : e.mods.isShiftDown() || lanes->getHeight() <= viewport.getHeight() ? wheel.deltaY : 0.0f;
    if (e.mods.isCommandDown() || e.mods.isCtrlDown())
        zoom (std::pow (2.0, juce::jlimit (-1.0f, 1.0f, wheel.deltaY) * 2.5), at >= (float) namesWidth() ? std::optional<double> (secondsAt (at)) : std::nullopt);
    else if (! juce::exactlyEqual (sideways, 0.0f))
        show (seen - (double) sideways * seen.getLength() * 0.7);
    else
        viewport.setViewPosition (0, viewport.getViewPositionY() - juce::roundToInt (wheel.deltaY * 260.0f));
}

void AlignTimeline::mouseMagnify (const juce::MouseEvent& e, float factor)
{
    if (factor > 0)
        zoom (factor, secondsAt (e.getEventRelativeTo (lanes.get()).position.x));
}

bool AlignTimeline::keyPressed (const juce::KeyPress& k)
{
    const auto c = k.getTextCharacter();
    const auto code = k.getKeyCode();
    if (c == '+' || c == '=')
        zoom (2.0);
    else if (c == '-' || c == '_')
        zoom (0.5);
    else if (c == '0')
        onAll();
    else if (c == 't' || c == 'T')
        tap();
    else if ((code == juce::KeyPress::pageDownKey || code == juce::KeyPress::pageUpKey) && ! isAll())
        show (seen + seen.getLength() * (code == juce::KeyPress::pageDownKey ? 0.8 : -0.8));
    else if ((code == juce::KeyPress::upKey || code == juce::KeyPress::downKey) && ! shown.empty())
    {
        const auto at = std::find (shown.begin(), shown.end(), selected);
        const auto i = at == shown.end() ? 0 : (int) std::distance (shown.begin(), at) + (code == juce::KeyPress::downKey ? 1 : -1);
        onSelect (shown[(size_t) juce::jlimit (0, (int) shown.size() - 1, i)]);
    }
    else
        return false;
    return true;
}
