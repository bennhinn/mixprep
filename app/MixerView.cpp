#include "MixerView.h"
#include "Buses.h"
#include "RowParts.h"
#include "StemList.h"
#include <cmath>

using namespace mixprep;
using juce::Graphics;
using juce::Rectangle;
using juce::String;

namespace
{
    constexpr int tightHeight = 390, groupGap = 10, headingHeight = 30;

    /** Faders and meters share one scale, as on Studio Pro's mixer: most of the way is for the levels that matter. */
    constexpr struct { float decibels, place; } scale[] = { { 10, 0 }, { 6, 0.08f }, { 0, 0.22f }, { -6, 0.36f }, { -12, 0.48f }, { -24, 0.62f },
                                                           { -36, 0.76f }, { -48, 0.86f }, { -72, 0.95f }, { faderOff, 1 } };

    /** From 0 at the top to 1 at the bottom. */
    float placeOf (float decibels)
    {
        for (size_t i = 1; i < std::size (scale); ++i)
            if (decibels >= scale[i].decibels)
                return juce::jmap (juce::jmin (decibels, scale[0].decibels), scale[i].decibels, scale[i - 1].decibels, scale[i].place, scale[i - 1].place);
        return 1;
    }

    float decibelsAt (float place)
    {
        for (size_t i = 1; i < std::size (scale); ++i)
            if (place <= scale[i].place)
                return juce::jmap (juce::jmax (0.0f, place), scale[i - 1].place, scale[i].place, scale[i - 1].decibels, scale[i].decibels);
        return faderOff;
    }

    String inDecibels (float d)
    {
        if (d <= faderOff)
            return "Off";
        const auto rounded = std::round (d * 10.0f) / 10.0f;
        return (rounded > 0 ? "+" : rounded < 0 ? String (juce::CharPointer_UTF8 ("\xe2\x88\x92")) : String()) + String (std::abs (rounded), 1);
    }

    float decibelsOf (double squared)  { return squared > 1.0e-10 ? (float) (10.0 * std::log10 (squared)) : -100.0f; }

    String letterO()  { return juce::CharPointer_UTF8 ("\xc3\x98"); }
}

void MixerView::Meter::add (const SongMixer::Level& l)
{
    // About 0.3 s to follow, like a VU meter; the calls come 30 times a second.
    average += (l.average() - average) * 0.14;
    peak = juce::jmax (l.peak, peak * 0.8f);
    if (l.peak >= held || --holding <= 0)
    {
        held = l.peak >= held ? l.peak : held * 0.85f;
        holding = l.peak >= held ? 45 : 0;
    }
    highest = juce::jmax (highest, l.peak);
}

//==============================================================================
/** One channel. With a file it is a stem, with a bus a group, and with neither the main output. */
struct MixerView::Strip final : public juce::Component,
                                public juce::SettableTooltipClient,
                                private juce::TextEditor::Listener
{
    enum class Kind { stem, bus, main };

    Strip (MixerView& v, Kind k, int i) : view (v), kind (k), index (i)
    {
        setPaintingIsUnclipped (true);
        setTitle (nameOf());
    }

    StemFile& stem() const          { return view.session->files[(size_t) index]; }
    String group() const            { return index < view.session->groups.size() ? view.session->groups[index] : String(); }
    BusSettings bus() const
    {
        const auto found = view.session->buses.find (group());
        return found != view.session->buses.end() ? found->second : BusSettings();
    }
    String nameOf() const           { return kind == Kind::stem ? stem().name.cleanName : kind == Kind::bus ? busName (*view.session, group()) : String ("Main"); }
    bool isStereo() const           { return kind == Kind::stem && stem().audio.channels == 2; }
    float faderValue() const        { return kind == Kind::stem ? stem().mix.fader : kind == Kind::bus ? bus().fader : view.session->mainFader; }
    float panValue() const          { return kind == Kind::stem ? stem().mix.pan : kind == Kind::bus ? bus().pan : 0.0f; }
    look::GroupColour colours() const
    {
        return kind == Kind::main ? look::GroupColour { look::cream, look::ink } : kind == Kind::stem ? StemList::colourOf (stem()) : look::groupColour (group(), true);
    }
    std::vector<int> filesOfGroup() const
    {
        std::vector<int> files;
        for (int i = 0; i < (int) view.session->files.size(); ++i)
            if (view.session->files[(size_t) i].audio.readable && busOf (*view.session, view.session->files[(size_t) i]) == index)
                files.push_back (i);
        return files;
    }

    //==============================================================================
    struct Places { Rectangle<int> trim, flipLeft, flipRight, pan, mute, solo, value, lane, meter, name, fold; };

    bool isSlim() const             { return getWidth() < 72; }

    Places places() const
    {
        Places p;
        const bool tight = getHeight() < tightHeight;      // in a low window the faders get the room
        auto r = getLocalBounds().reduced (6, tight ? 4 : 6);
        p.name = r.removeFromBottom (tight ? 30 : 34).expanded (isSlim() ? 4 : 0, 0);
        auto inputs = r.removeFromTop (30);
        p.trim = inputs;
        if (kind == Kind::bus && ! filesOfGroup().empty())
            p.fold = inputs.withSizeKeepingCentre (juce::jmin (inputs.getWidth(), 76), 26);
        r.removeFromTop (tight ? 3 : 6);
        auto flips = r.removeFromTop (tight ? 21 : 24);
        if (isStereo())
        {
            p.flipLeft = flips.removeFromLeft (flips.getWidth() / 2 - 2);
            p.flipRight = flips.withTrimmedLeft (4);
        }
        else
            p.flipLeft = flips;
        r.removeFromTop (tight ? 6 : 8);
        p.pan = r.removeFromTop (tight ? 12 : 30);
        r.removeFromTop (6);
        auto buttons = r.removeFromTop (tight ? 21 : 24);
        p.mute = buttons.removeFromLeft (buttons.getWidth() / 2 - 2);
        p.solo = buttons.withTrimmedLeft (4);
        r.removeFromTop (4);
        p.value = r.removeFromTop (20);
        r.removeFromTop (12);           // half a fader's cap
        r.removeFromBottom (14);
        p.lane = r.withSizeKeepingCentre (juce::jmin (r.getWidth(), 96), r.getHeight());
        p.meter = isSlim() ? p.lane.withTrimmedLeft (1).withWidth (9)
                           : p.lane.withTrimmedLeft (19).withWidth (12 + juce::jlimit (0, 6, (r.getWidth() - 84) / 4));
        if (kind != Kind::stem)
            p.trim = p.flipLeft = p.flipRight = {};
        if (kind == Kind::main)
            p.pan = p.mute = p.solo = {};
        return p;
    }

    int middleOfLane (Rectangle<int> lane) const        { return lane.getRight() - (isSlim() ? 13 : 19); }

    /** Between the strips is where their width is changed. */
    bool hitTest (int x, int) override                  { return kind == Kind::main || (x >= 4 && x < getWidth() - 4); }

    Rectangle<int> cap (const Places& p) const
    {
        const auto y = p.lane.getY() + juce::roundToInt (placeOf (faderValue()) * (float) p.lane.getHeight());
        const auto width = isSlim() ? 24 : 36;
        return { middleOfLane (p.lane) - width / 2, y - 12, width, 24 };
    }

    Part partAt (juce::Point<int> at) const
    {
        const auto p = places();
        if (p.fold.expanded (1, 2).contains (at))       return Part::fold;
        if (p.trim.contains (at))                       return Part::trim;
        if (p.flipLeft.expanded (1, 3).contains (at))   return Part::flipLeft;
        if (p.flipRight.expanded (1, 3).contains (at))  return Part::flipRight;
        if (p.pan.contains (at))                        return Part::pan;
        if (p.mute.expanded (2, 3).contains (at))       return Part::mute;
        if (p.solo.expanded (2, 3).contains (at))       return Part::solo;
        if (p.value.contains (at))                      return Part::value;
        if (cap (p).expanded (2, 4).contains (at))      return Part::fader;
        if (kind != Kind::main && p.name.contains (at)) return Part::name;
        return Part::none;
    }

    //==============================================================================
    void knob (Graphics& g, Rectangle<int> area, float turn, bool changed) const
    {
        look::clay (g, area, (float) area.getHeight() / 2, changed ? look::mint : look::theme().key, false, 0.4f);
        const auto c = area.toFloat().getCentre();
        const auto radius = (float) area.getWidth() / 2;
        const auto angle = turn * juce::MathConstants<float>::pi * 0.75f;
        g.setColour (changed ? look::ink : look::theme().text);
        g.drawLine ({ c.getPointOnCircumference (radius * 0.35f, angle), c.getPointOnCircumference (radius * 0.78f, angle) }, 3.0f);
    }

    static void button (Graphics& g, Rectangle<int> area, const String& text, bool on, juce::Colour colour)
    {
        look::clay (g, area, 10.0f, on ? colour : look::theme().key, on, 0.3f);
        g.setFont (look::font (14.0f, true));
        g.setColour (on ? look::ink : look::theme().text.withAlpha (0.85f));
        g.drawText (text, area, juce::Justification::centred);
    }

    void paint (Graphics& g) override
    {
        if (view.session == nullptr)
            return;
        const auto p = places();
        const bool chosen = kind == Kind::stem && std::find (view.selected.begin(), view.selected.end(), index) != view.selected.end();
        const bool marked = kind == Kind::stem && view.highlighted.contains (stem().relativePath);
        const auto body = getLocalBounds().reduced (2, 1).toFloat();
        const auto& theme = look::theme();
        if (kind != Kind::main)
        {
            g.setColour (marked ? look::sun.withAlpha (theme.dark ? 0.45f : 0.75f) : colours().clay.withAlpha (kind == Kind::bus ? 0.34f : 0.16f));
            g.fillRoundedRectangle (body, 14.0f);
        }
        if (marked && ! chosen)
        {
            g.setColour (look::sun);
            g.drawRoundedRectangle (body.reduced (1.5f), 12.5f, 3.0f);
        }
        if (chosen)
        {
            g.setColour (theme.text.withAlpha (0.75f));
            g.drawRoundedRectangle (body.reduced (1.0f), 13.0f, 2.0f);
        }

        const auto small = look::font (13.0f);
        if (kind == Kind::stem)
        {
            const auto& m = stem().mix;
            auto trim = p.trim.withSizeKeepingCentre (isSlim() ? 28 : juce::jmin (p.trim.getWidth(), 84), p.trim.getHeight());
            knob (g, trim.removeFromLeft (28).withSizeKeepingCentre (28, 28), m.trim / mostTrim, ! juce::exactlyEqual (m.trim, 0.0f));
            g.setFont (small);
            g.setColour (theme.text);
            g.drawText (inDecibels (m.trim), trim.withTrimmedLeft (2), juce::Justification::centred);
            button (g, p.flipLeft, letterO(), m.flipLeft, look::mint);
            if (! p.flipRight.isEmpty())
                button (g, p.flipRight, letterO(), m.flipRight, look::mint);
        }
        if (! p.fold.isEmpty())
            paintFold (g, p.fold);
        if (kind != Kind::main)
        {
            const auto bar = p.pan.withHeight (12).toFloat();
            g.setColour (theme.groove);
            g.fillRoundedRectangle (bar, 6.0f);
            const auto middle = bar.getCentreX(), x = middle + panValue() * (bar.getWidth() / 2 - 5.0f);
            g.setColour (look::mint);
            g.fillRect (juce::jmin (middle, x), bar.getY() + 4.0f, std::abs (x - middle), 4.0f);
            g.setColour (theme.text);
            g.fillRoundedRectangle (x - 2.5f, bar.getY(), 5.0f, bar.getHeight(), 2.5f);
            g.setFont (small);
            if (p.pan.getHeight() > 20)
                g.drawText (panText (panValue()) + (isSlim() ? String() : widthText()), p.pan.withTrimmedTop (13).expanded (3, 0), juce::Justification::centred);
        }
        if (kind != Kind::main)
        {
            const auto files = kind == Kind::bus ? filesOfGroup() : std::vector<int> { index };
            const bool solo = view.isSoloed && ! files.empty() && std::all_of (files.begin(), files.end(), [&] (int f) { return view.isSoloed (view.session->files[(size_t) f]); });
            button (g, p.mute, "M", kind == Kind::stem ? stem().mix.mute : bus().mute, look::coral);
            button (g, p.solo, "S", solo, look::sun);
        }

        const bool silent = kind == Kind::stem && view.isHeard && ! view.isHeard (stem());
        if (editor == nullptr)
        {
            g.setFont (look::font (14.0f, true));
            g.setColour (theme.text);
            g.drawText (inDecibels (faderValue()), p.value, juce::Justification::centred);
        }
        paintLane (g, p, silent);

        // The label is a piece of clay in the group's colour, as the clips are.
        const auto c = colours();
        look::clay (g, p.name, 11.0f, c.clay, false, 0.3f);
        g.setFont (look::font (isSlim() ? 11.5f : 13.0f, true));
        g.setColour (c.ink);
        g.drawFittedText (nameOf(), p.name.reduced (isSlim() ? 1 : 4, 1), juce::Justification::centred, 2, isSlim() ? 0.7f : 0.8f);
    }

    /** How many stems are behind it, or an arrow to put them there. */
    void paintFold (Graphics& g, Rectangle<int> area) const
    {
        const bool folded = view.isFolded (group());
        look::clay (g, area, 10.0f, folded ? colours().clay : look::theme().key, false, 0.3f);
        const auto colour = folded ? colours().ink : look::theme().text.withAlpha (0.85f);
        g.setColour (colour);
        auto text = area.reduced (isSlim() ? 5 : 8, 0);
        const auto sign = text.removeFromRight (7).toFloat().withSizeKeepingCentre (5.0f, 10.0f);
        juce::Path arrow;
        arrow.startNewSubPath (folded ? sign.getTopLeft() : sign.getTopRight());
        arrow.lineTo (folded ? sign.getRight() : sign.getX(), sign.getCentreY());
        arrow.lineTo (folded ? sign.getBottomLeft() : sign.getBottomRight());
        g.strokePath (arrow, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setFont (look::font (13.0f, true));
        const auto count = (int) filesOfGroup().size();
        g.drawFittedText (isSlim() ? String (count) : folded ? String (count) + (count == 1 ? " stem" : " stems") : String ("Fold"), text.withTrimmedRight (1), juce::Justification::centredLeft, 1, 0.8f);
    }

    void paintLane (Graphics& g, const Places& p, bool silent) const
    {
        const auto& theme = look::theme();
        const auto at = [&] (float decibels) { return (float) p.lane.getY() + placeOf (decibels) * (float) p.lane.getHeight(); };
        const auto x = middleOfLane (p.lane);

        g.setFont (look::font (13.0f));
        for (auto mark : p.lane.getHeight() >= 130 ? std::vector<int> { 10, 0, -6, -12, -24, -48 } : p.lane.getHeight() >= 100 ? std::vector<int> { 10, 0, -12, -24, -48 } : std::vector<int> { 0, -24 })
        {
            const auto y = at ((float) mark);
            g.setColour (theme.soft);
            if (! isSlim())
                g.drawText (String (std::abs (mark)), Rectangle<float> ((float) p.lane.getX() - 4, y - 8, 20, 16), juce::Justification::centredRight);
            g.setColour (theme.soft.withAlpha (0.4f));
            const auto half = isSlim() ? 9.0f : 13.0f;
            g.fillRect ((float) x - half, y - 0.5f, 2 * half, mark == 0 ? 2.0f : 1.0f);
        }

        look::well (g, { x - 3, p.lane.getY(), 6, p.lane.getHeight() }, 3.0f, theme.groove);
        look::well (g, p.meter, 6.0f, theme.groove);
        {
            const auto level = decibelsOf (meter.average), peak = juce::Decibels::gainToDecibels (meter.held, -100.0f);
            Graphics::ScopedSaveState state (g);
            juce::Path shape;
            shape.addRoundedRectangle (p.meter.toFloat(), 6.0f);
            g.reduceClipRegion (shape);
            const auto bar = [&] (float from, float to, juce::Colour colour)
            {
                if (level > from)
                {
                    const auto top = at (juce::jmin (level, to));
                    g.setColour (colour);
                    g.fillRect (Rectangle<float>::leftTopRightBottom ((float) p.meter.getX(), top, (float) p.meter.getRight(), at (from)));
                }
            };
            bar (faderOff, -12.0f, look::mint);
            bar (-12.0f, -3.0f, look::sun);
            bar (-3.0f, 10.0f, juce::Colour (0xffe2492f));
            if (peak > -72.0f)
            {
                g.setColour (peak > 0 ? juce::Colour (0xffe2492f) : theme.text);
                g.fillRect ((float) p.meter.getX(), at (peak) - 1.0f, (float) p.meter.getWidth(), 2.0f);
            }
        }
        if (kind == Kind::stem)     // where the average should be
        {
            const auto y = at (view.targetOf (stem()) + juce::jmax (-60.0f, faderValue()));      // where it reads when its trim is right
            juce::Path arrow;
            arrow.addTriangle ((float) p.meter.getRight() + 6, y - 4, (float) p.meter.getRight() + 6, y + 4, (float) p.meter.getRight(), y);
            g.setColour (theme.text);
            g.fillPath (arrow);
        }

        if (silent)
            g.setOpacity (0.5f);
        const auto c = cap (p);
        look::clay (g, c, 9.0f, kind == Kind::stem ? look::cream : kind == Kind::bus ? colours().clay : look::theme().accent, dragging == Part::fader, 0.6f);
        g.setColour ((kind == Kind::stem ? look::ink : kind == Kind::bus ? colours().ink : look::theme().accentInk).withAlpha (0.8f));
        g.fillRect (c.getX() + 6, c.getCentreY() - 1, c.getWidth() - 12, 2);
    }

    //==============================================================================
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (view.session == nullptr)
            return;
        view.grabKeyboardFocus();
        const auto part = partAt (e.getPosition());
        const bool control = part != Part::none && part != Part::value && part != Part::name;
        const bool among = kind == Kind::stem && std::find (view.selected.begin(), view.selected.end(), index) != view.selected.end();
        const bool rightClick = e.mods.isPopupMenu();
        const bool mayCarry = part == Part::name && ! e.mods.isShiftDown() && ! e.mods.isCommandDown();       // all that are selected
        if (kind == Kind::stem && ! (among && (control || rightClick || mayCarry)))
            view.select (index, control || rightClick ? juce::ModifierKeys() : e.mods);
        dragging = Part::none;
        if (! view.editable)
            return;
        if (rightClick)
        {
            if (kind == Kind::stem)
                view.showStemMenu (index, localAreaToGlobal (places().name));
            else if (kind == Kind::bus && view.onGroupMenu)
                view.onGroupMenu (group(), localAreaToGlobal (places().name));
            return;
        }
        if (! e.mods.isLeftButtonDown())
            return;
        if (part == Part::fold)
            return view.setFolded (group(), ! view.isFolded (group()));
        if (mayCarry)
        {
            dragging = part;
            moved = false;
            onlyThis = among;
            return;
        }

        const auto files = kind == Kind::stem ? view.targetsFor (index) : filesOfGroup();
        if (part == Part::solo)
        {
            if (view.onSolo)
                view.onSolo (files);
        }
        else if (part == Part::mute || part == Part::flipLeft || part == Part::flipRight)
        {
            view.change ([&]
            {
                if (kind == Kind::bus)
                {
                    auto& b = view.session->buses[group()];
                    b.mute = ! b.mute;
                    return;
                }
                const auto value = [part] (MixSettings& m) -> bool& { return part == Part::mute ? m.mute : part == Part::flipLeft ? m.flipLeft : m.flipRight; };
                const bool on = ! value (stem().mix);
                for (auto f : files)
                    value (view.session->files[(size_t) f].mix) = on;
            });
        }
        else if (control)
        {
            dragging = part;
            before.clear();
            for (auto f : kind == Kind::stem ? files : std::vector<int>())
                before.push_back ({ f, view.session->files[(size_t) f].mix });
            faderBefore = faderValue();
            panBefore = panValue();
            moved = false;
            lastY = e.position.y;
            lastX = e.position.x;
            way = 0;
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragging == Part::none || view.session == nullptr || ! view.editable)
            return;
        if (dragging == Part::name)
        {
            if (! moved && e.getDistanceFromDragStart() > 6 && (kind == Kind::stem || group().isNotEmpty()))      // unsorted stays last
            {
                moved = true;
                beginDragAutoRepeat (40);       // keeps the strips scrolling while the mouse rests at an edge
                view.carry (kind == Kind::stem ? view.targetsFor (index) : std::vector<int>(), group(), kind == Kind::bus);
            }
            if (moved)
                view.carryTo (e.getScreenPosition());
            return;
        }
        // With Shift everything moves slowly.
        const auto up = lastY - e.position.y, right = e.position.x - lastX;
        lastY = e.position.y;
        lastX = e.position.x;
        way += (dragging == Part::pan ? right + up : up) * (e.mods.isShiftDown() ? 0.15f : 1.0f);
        if (! moved && std::abs (way) < 1.0f)
            return;
        if (! std::exchange (moved, true) && view.onStart)
            view.onStart();

        const auto tenth = [] (float d) { return std::round (d * 10.0f) / 10.0f; };
        const auto height = (float) juce::jmax (1, places().lane.getHeight());
        if (dragging == Part::fader)
        {
            auto now = decibelsAt (juce::jlimit (0.0f, 1.0f, placeOf (faderBefore) - way / height));
            now = now < -90.0f ? faderOff : tenth (now);
            if (kind == Kind::stem)
                setFaders (now);
            else
                setOwnFader (now);
        }
        else if (kind == Kind::bus)
            view.session->buses[group()].pan = juce::jlimit (-1.0f, 1.0f, std::round ((panBefore + way * 0.01f) * 100.0f) / 100.0f);
        else
        {
            const auto own = std::find_if (before.begin(), before.end(), [this] (auto& b) { return b.first == index; });
            if (own == before.end())
                return;
            for (auto& [f, was] : before)
            {
                auto& m = view.session->files[(size_t) f].mix;
                if (dragging == Part::trim)
                    m.trim = juce::jlimit (-mostTrim, mostTrim, tenth (was.trim + way * 0.15f));
                else
                    m.pan = juce::jlimit (-1.0f, 1.0f, std::round ((was.pan + way * 0.01f) * 100.0f) / 100.0f);
            }
        }
        step();
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        const bool changed = dragging != Part::none && moved;
        const auto was = std::exchange (dragging, Part::none);
        moved = false;
        repaint();
        if (was == Part::name)
        {
            if (changed)
                view.drop();
            else if (kind == Kind::stem && onlyThis && view.selected.size() > 1)
                view.select (index, {});
            return;
        }
        if (changed && view.onEnd)
            view.onEnd();
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (view.session == nullptr || ! view.editable)
            return;
        const auto part = partAt (e.getPosition());
        if (part == Part::value)
            return edit();
        if (part == Part::name)
            return kind == Kind::stem ? (view.onRenameStem ? view.onRenameStem (index, localAreaToGlobal (places().name)) : void())
                                      : (view.onRenameGroup ? view.onRenameGroup (group(), localAreaToGlobal (places().name)) : void());
        if (part != Part::trim && part != Part::pan && part != Part::fader)
            return;
        dragging = Part::none;
        view.change ([&]
        {
            if (kind == Kind::stem)
                for (auto f : view.targetsFor (index))
                {
                    auto& m = view.session->files[(size_t) f].mix;
                    (part == Part::trim ? m.trim : part == Part::pan ? m.pan : m.fader) = 0;
                }
            else if (part == Part::pan)
                view.session->buses[group()].pan = 0;
            else
                setOwnFader (0);
        });
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto part = partAt (e.getPosition());
        const String both ("Drag up or down, with Shift for small steps. Double-click for 0 dB.");
        const auto count = part == Part::fold ? (int) filesOfGroup().size() : 0;
        setTooltip (part == Part::fold      ? (view.isFolded (group()) ? "Show " + (count == 1 ? String ("its stem") : "its " + String (count) + " stems") : String ("Show only the bus, without its stems"))
                    : part == Part::trim    ? "Trim" + (isSlim() ? " " + inDecibels (stem().mix.trim) + " dB" : String()) + ", for gain staging. It goes into the exported file.\n" + both
                    : part == Part::flipLeft || part == Part::flipRight
                                            ? String ("Polarity") + (isStereo() ? (part == Part::flipLeft ? " of the left side" : " of the right side") : "") + ". It goes into the exported file."
                    : part == Part::pan     ? "Pan: " + panText (panValue()) + ". Double-click for the middle."
                                                  + (widthText().isEmpty() ? String() : "\nStereo width:" + widthText() + ". Set panning changes it.")
                    : part == Part::mute    ? String ("Mute (M). Also muted in the song file.")
                    : part == Part::solo    ? String ("Solo (S). Only for listening.")
                    : part == Part::fader   ? both
                    : part == Part::value   ? String ("Double-click to type a level")
                    : kind == Kind::stem    ? nameOf() + "\nAverage " + inDecibels (stem().audio.average + stem().mix.trim) + " dB, peak "
                                                  + inDecibels (juce::Decibels::gainToDecibels (stem().audio.peak) + stem().mix.trim) + " dB, after trim\n"
                                                  + (part == Part::name ? "Double-click to rename it, drag it to another bus, or right-click for more" : "Right-click for its bus, name and colour")
                    : kind == Kind::bus     ? nameOf() + (part == Part::name ? "\nDouble-click to rename it, drag it to another place, or right-click for more" : "\nRight-click for its name, colour and more")
                                            : String());
    }

    /** Only when it isn't as it was recorded. */
    String widthText() const
    {
        if (kind != Kind::stem)
            return {};
        const auto width = stem().mix.width;
        return stem().audio.channels != 2 || juce::exactlyEqual (width, 1.0f) ? String() : "  " + String (juce::roundToInt (width * 100.0f)) + "%";
    }

    void setFaders (float now)
    {
        for (auto& [f, was] : before)
        {
            auto& m = view.session->files[(size_t) f].mix;
            if (f == index)
                m.fader = now;
            else if (was.fader > faderOff)      // the others keep their distance
                m.fader = now <= faderOff ? faderOff : juce::jlimit (faderOff, faderTop, was.fader + now - juce::jmax (faderBefore, -90.0f));
        }
    }

    void setOwnFader (float now)
    {
        (kind == Kind::bus ? view.session->buses[group()].fader : view.session->mainFader) = now;
    }

    void step()
    {
        if (view.onStep)
            view.onStep();
        view.repaint();
    }

    //==============================================================================
    void edit()
    {
        editor = std::make_unique<juce::TextEditor>();
        editor->setFont (look::font (14.0f, true));
        editor->setJustification (juce::Justification::centred);
        editor->setIndents (0, 2);
        editor->setInputRestrictions (6, "0123456789.,-+");
        editor->setText (String (faderValue() <= faderOff ? -90.0f : faderValue(), 1), false);
        editor->setBounds (places().value.expanded (0, 2));
        editor->addListener (this);
        addAndMakeVisible (*editor);
        editor->selectAll();
        editor->grabKeyboardFocus();
        repaint();
    }

    void finishEditing (bool keep)
    {
        if (editor == nullptr)
            return;
        const auto held = std::move (editor);
        held->removeListener (this);
        const auto text = held->getText().replaceCharacter (',', '.').trim();
        if (keep && view.session != nullptr && view.editable && text.containsAnyOf ("0123456789"))
        {
            const auto typed = text.getFloatValue();
            const auto now = typed <= -90.0f ? faderOff : juce::jlimit (-90.0f, faderTop, typed);
            view.change ([&]
            {
                if (kind == Kind::stem)
                    stem().mix.fader = now;
                else
                    setOwnFader (now);
            });
        }
        repaint();
    }

    void textEditorReturnKeyPressed (juce::TextEditor&) override    { later (true); }
    void textEditorEscapeKeyPressed (juce::TextEditor&) override    { later (false); }
    void textEditorFocusLost (juce::TextEditor&) override           { later (true); }
    void later (bool keep)
    {
        // Not right away, because the editor is still busy with this.
        juce::MessageManager::callAsync ([safe = SafePointer<Strip> (this), keep] { if (safe != nullptr) safe->finishEditing (keep); });
    }

    MixerView& view;
    const Kind kind;
    const int index;
    Meter meter;
    std::unique_ptr<juce::TextEditor> editor;

    Part dragging = Part::none;
    std::vector<std::pair<int, MixSettings>> before;
    float faderBefore = 0, panBefore = 0, lastX = 0, lastY = 0, way = 0;
    bool moved = false, onlyThis = false;
};

//==============================================================================
/** All the strips next to each other, with a heading over every group. */
struct MixerView::Strips final : public juce::Component,
                                 public juce::SettableTooltipClient
{
    explicit Strips (MixerView& v) : view (v)  { setPaintingIsUnclipped (true); }

    struct Group { int bus = 0; Rectangle<int> area; };

    void rebuild()
    {
        stems.clear();
        buses.clear();
        groups.clear();
        if (view.session == nullptr)
            return;
        for (auto& group : shownGroups (*view.session))
        {
            const auto bus = group.isEmpty() ? view.session->groups.size() : view.session->groups.indexOf (group);
            groups.push_back ({ bus, {} });
            buses.push_back (std::make_unique<Strip> (view, Strip::Kind::bus, bus));
            addAndMakeVisible (*buses.back());
        }
        for (int i = 0; i < (int) view.session->files.size(); ++i)
            if (view.session->files[(size_t) i].audio.readable)
            {
                stems.push_back (std::make_unique<Strip> (view, Strip::Kind::stem, i));
                addAndMakeVisible (*stems.back());
            }
    }

    void layOut (int height)
    {
        int x = 0;
        for (size_t g = 0; g < groups.size(); ++g)
        {
            const auto from = x += g > 0 ? groupGap : 0;
            const auto width = view.widthOf (idOf (groups[g]));
            const bool folded = view.isFolded (idOf (groups[g]));
            const auto place = [&] (Strip& s, bool shown)
            {
                s.setVisible (shown);
                s.setBounds (x, headingHeight, shown ? width : 0, height - headingHeight);
                x += shown ? width : 0;
            };
            place (*buses[g], true);
            for (auto& s : stems)
                if (busOf (*view.session, s->stem()) == groups[g].bus)
                    place (*s, ! folded);
            groups[g].area = { from, 0, x - from, headingHeight - 4 };
        }
        setSize (juce::jmax (1, x), height);
    }

    String idOf (const Group& g) const      { return g.bus < view.session->groups.size() ? view.session->groups[g.bus] : String(); }

    const Group* groupAt (juce::Point<int> at) const
    {
        const auto found = std::find_if (groups.begin(), groups.end(), [&] (auto& x) { return x.area.contains (at); });
        return found != groups.end() ? &*found : nullptr;
    }

    /** The right side of a strip, by its group and its place in there from 1. */
    struct Edge { int group = -1, place = 0; };
    Edge edgeAt (juce::Point<int> at) const
    {
        if (at.y >= headingHeight)
            for (size_t g = 0; g < groups.size(); ++g)
            {
                const auto width = buses[g]->getWidth(), x = at.x - groups[g].area.getX();
                const auto place = juce::roundToInt ((float) x / (float) juce::jmax (1, width));
                if (place >= 1 && place * width <= groups[g].area.getWidth() && std::abs (x - place * width) <= 6)
                    return { (int) g, place };
            }
        return {};
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto* over = groupAt (e.getPosition());
        const bool edge = edgeAt (e.getPosition()).group >= 0;
        setMouseCursor (over != nullptr ? juce::MouseCursor::PointingHandCursor : edge ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
        setTooltip (over != nullptr ? "Click for its name, colour and more. Drag it to another place."
                    : edge ? "Drag to make this bus wider or narrower, or all of them with Shift.\nDouble-click for the usual width." : "");
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (const auto edge = edgeAt (e.getPosition()); edge.group >= 0 && view.session != nullptr)
        {
            if (e.mods.isShiftDown())
                view.setAllWidths (normalWidth);
            else
                view.setWidth (idOf (groups[(size_t) edge.group]), 0);
        }
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        if (e.mods.isCommandDown() && view.session != nullptr)
            view.zoomAt (e.getEventRelativeTo (this).x, std::exp (wheel.deltaY * (wheel.isReversed ? -0.5f : 0.5f)));
        else
            Component::mouseWheelMove (e, wheel);
    }

    void mouseMagnify (const juce::MouseEvent& e, float factor) override
    {
        if (view.session != nullptr)
            view.zoomAt (e.getEventRelativeTo (this).x, factor);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        resizing = e.mods.isLeftButtonDown() && view.session != nullptr ? edgeAt (e.getPosition()) : Edge();
        widthBefore = resizing.group >= 0 ? buses[(size_t) resizing.group]->getWidth() : 0;
        const auto* over = groupAt (e.getPosition());
        pressed = over != nullptr && view.editable ? (int) (over - groups.data()) : -1;
        carrying = false;
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (resizing.group >= 0 && resizing.group < (int) groups.size() && view.session != nullptr)
        {
            // From where the mouse is on the screen, because the strips may move under it.
            const auto width = widthBefore + juce::roundToInt ((float) (e.getScreenX() - e.getMouseDownScreenX()) / (float) resizing.place);
            const auto left = [&] { return groups[(size_t) resizing.group].area.getX() - view.viewport.getViewPositionX(); };
            const auto was = left();
            if (e.mods.isShiftDown())
                view.setAllWidths (width);
            else if (e.getDistanceFromDragStartX() != 0 || buses[(size_t) resizing.group]->getWidth() != widthBefore)
                view.setWidth (idOf (groups[(size_t) resizing.group]), juce::jmax (1, width));
            view.viewport.setViewPosition (view.viewport.getViewPositionX() + left() - was, 0);
            return;
        }
        if (pressed < 0 || view.session == nullptr || ! e.mods.isLeftButtonDown())
            return;
        if (! carrying && e.getDistanceFromDragStart() > 6 && idOf (groups[(size_t) pressed]).isNotEmpty())
        {
            carrying = true;
            beginDragAutoRepeat (40);
            view.carry ({}, idOf (groups[(size_t) pressed]), true);
        }
        if (carrying)
            view.carryTo (e.getScreenPosition());
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        resizing = {};
        const auto was = std::exchange (pressed, -1);
        if (std::exchange (carrying, false))
            view.drop();
        else if (was >= 0 && was < (int) groups.size() && view.session != nullptr && view.onGroupMenu)
            view.onGroupMenu (idOf (groups[(size_t) was]), localAreaToGlobal (groups[(size_t) was].area.withWidth (juce::jmin (normalWidth, groups[(size_t) was].area.getWidth()))));
    }

    //==============================================================================
    /** Where stems or a bus land when the mouse lets go here. */
    void find (juce::Point<int> at)
    {
        auto& c = *view.carried;
        c.at = at;
        c.group = c.before = {};
        c.file = -1;
        c.mark = {};
        c.found = false;
        const auto line = [&] (int x) { return Rectangle<int> (x - 2, headingHeight, 4, getHeight() - headingHeight); };
        if (c.isBus)
        {
            const Group* last = nullptr;
            for (auto& g : groups)
                if (const auto id = idOf (g); id.isNotEmpty())
                {
                    last = &g;
                    if (at.x < g.area.getCentreX())
                    {
                        c.before = id;
                        c.mark = line (g.area.getX() - groupGap / 2);
                        break;
                    }
                }
            if (last != nullptr && c.before.isEmpty())
                c.mark = line (last->area.getRight() + groupGap / 2);
            c.found = last != nullptr && c.bus.isNotEmpty() && c.before != c.bus;
            return;
        }
        const Group* nearest = nullptr;
        for (auto& g : groups)
            if (nearest == nullptr || g.area.getHorizontalRange().clipValue (at.x) - at.x == 0
                || std::abs (g.area.getHorizontalRange().clipValue (at.x) - at.x) < std::abs (nearest->area.getHorizontalRange().clipValue (at.x) - at.x))
                nearest = &g;
        if (nearest == nullptr)
            return;
        c.group = idOf (*nearest);
        c.found = true;
        const auto& bus = *buses[(size_t) (nearest - groups.data())];
        c.mark = bus.getBounds();
        if (at.x < bus.getRight() || view.isFolded (c.group))
            return;         // on the bus itself: at its end
        for (auto& s : stems)
            if (busOf (*view.session, s->stem()) == nearest->bus)
            {
                const bool after = at.x >= s->getBounds().getCentreX();
                c.file = s->index + (after ? 1 : 0);
                c.mark = line (after ? s->getRight() : s->getX());
                if (! after)
                    break;
            }
    }

    void paintOverChildren (Graphics& g) override
    {
        if (view.carried == nullptr || view.session == nullptr)
            return;
        const auto& c = *view.carried;
        if (c.found)
        {
            g.setColour (look::theme().accent);
            if (c.mark.getWidth() > 10)
                g.drawRoundedRectangle (c.mark.toFloat().reduced (2.0f), 13.0f, 4.0f);
            else
                g.fillRoundedRectangle (c.mark.toFloat(), 2.0f);
        }
        const auto label = Rectangle<int> (normalWidth + 26, 34).withCentre ({ c.at.x, juce::jlimit (20, juce::jmax (20, getHeight() - 24), c.at.y - 8) });
        g.setOpacity (0.9f);
        look::clay (g, label, 12.0f, c.colour.clay, false, 0.8f);
        g.setFont (look::font (14.0f, true));
        g.setColour (c.colour.ink);
        g.drawFittedText (c.name, label.reduced (8, 1), juce::Justification::centred, 2, 0.8f);
    }

    void paint (Graphics& g) override
    {
        if (view.session == nullptr)
            return;
        const auto seen = view.viewport.getViewArea();
        for (size_t i = 0; i < groups.size(); ++i)
        {
            const auto area = groups[i].area;
            const auto name = buses[i]->group();
            const auto c = look::groupColour (name, true);
            look::clay (g, area, (float) area.getHeight() / 2, c.clay, false, 0.4f);
            // The name stays in view while its group is.
            const bool slim = area.getWidth() < 90;
            const auto shown = area.getIntersection (area.withX (seen.getX()).withWidth (seen.getWidth())).reduced (slim ? 4 : 12, 0);
            g.setFont (look::font (slim ? 13.0f : 15.0f, true));
            if (shown.getWidth() > 20)
                look::embossedText (g, groupName (*view.session, name), shown, slim ? juce::Justification::centred : juce::Justification::centredLeft, c.ink, 0.5f, 1, slim ? 0.65f : 1.0f);
        }
    }

    MixerView& view;
    std::vector<std::unique_ptr<Strip>> stems, buses;
    std::vector<Group> groups;
    int pressed = -1, widthBefore = 0;
    bool carrying = false;
    Edge resizing;
};

//==============================================================================
MixerView::MixerView()
{
    strips = std::make_unique<Strips> (*this);
    mainStrip = std::make_unique<Strip> (*this, Strip::Kind::main, -1);
    viewport.setViewedComponent (strips.get(), false);
    viewport.setScrollBarsShown (false, true, false, true);
    viewport.setScrollBarThickness (12);
    viewport.setWantsKeyboardFocus (false);
    addAndMakeVisible (viewport);
    addAndMakeVisible (*mainStrip);
    setWantsKeyboardFocus (true);
    setTitle ("Mixer");
}

MixerView::~MixerView() = default;

void MixerView::setSession (Session* s, const std::vector<int>& selectedFiles)
{
    if (isTimerRunning())
        timerCallback();
    session = s;
    selected = s != nullptr ? selectedFiles : std::vector<int>();
    forgetHidden();
    anchor = selected.empty() ? -1 : selected.front();
    carried = nullptr;
    strips->rebuild();
    resized();
    repaint();
}

void MixerView::setEditable (bool e)  { editable = e; }

void MixerView::setHighlighted (const juce::StringArray& paths)
{
    highlighted = paths;
    repaint();
}

bool MixerView::isTooLoud() const    { return mainStrip->meter.highest > 1.0f; }

void MixerView::forgetPeak()
{
    mainStrip->meter.highest = 0;
    repaint();
}

//==============================================================================
int MixerView::widthOf (const String& group) const
{
    const auto found = session->groupViews.find (group);
    return found != session->groupViews.end() && found->second.width > 0 ? found->second.width : usualWidth;
}

bool MixerView::hasOwnWidth (const String& group) const
{
    if (session == nullptr)
        return false;
    const auto found = session->groupViews.find (group);
    return found != session->groupViews.end() && found->second.width > 0;
}

bool MixerView::isFolded (const String& group) const
{
    if (session == nullptr)
        return false;
    const auto found = session->groupViews.find (group);
    return found != session->groupViews.end() && found->second.folded;
}

/** A stem that can't be seen isn't changed by a key either. */
void MixerView::forgetHidden()
{
    if (session != nullptr)
        selected.erase (std::remove_if (selected.begin(), selected.end(), [this] (int f) { return isFolded (session->files[(size_t) f].name.group); }), selected.end());
}

void MixerView::viewChanged()
{
    const auto had = selected.size();
    forgetHidden();
    resized();
    repaint();
    startTimer (400);
    if (selected.size() != had && onSelectionChange)
        onSelectionChange();
}

void MixerView::timerCallback()
{
    stopTimer();
    exactWidth = 0;
    if (session != nullptr && onView)
        onView();
}

void MixerView::setFolded (const String& group, bool on)
{
    if (session == nullptr || isFolded (group) == on)
        return;
    session->groupViews[group].folded = on;
    viewChanged();
    scrollToGroup (group);
}

bool MixerView::isAnyUnfolded() const
{
    if (session == nullptr)
        return false;
    return std::any_of (session->files.begin(), session->files.end(), [this] (auto& s) { return s.audio.readable && ! isFolded (s.name.group); });
}

void MixerView::setAllFolded (bool on)
{
    if (session == nullptr)
        return;
    for (auto& group : shownGroups (*session))
        session->groupViews[group].folded = on;
    viewChanged();
}

void MixerView::setUsualWidth (int width)
{
    usualWidth = juce::jlimit (narrowestStrip, widestStrip, width);
    resized();
}

void MixerView::setWidth (const String& group, int width)
{
    if (session == nullptr)
        return;
    session->groupViews[group].width = width == 0 ? 0 : juce::jlimit (narrowestStrip, widestStrip, width);
    viewChanged();
}

void MixerView::setAllWidths (int width)
{
    if (session == nullptr)
        return;
    usualWidth = juce::jlimit (narrowestStrip, widestStrip, width);
    for (auto& [group, view] : session->groupViews)
        view.width = 0;
    viewChanged();
}

/** Makes all strips wider or narrower, while what is at this place of the strips stays under the mouse. */
void MixerView::zoomAt (int x, float factor)
{
    if (exactWidth <= 0)
        exactWidth = (float) usualWidth;
    exactWidth = juce::jlimit ((float) narrowestStrip, (float) widestStrip, exactWidth * factor);
    // By the strip that it is on, as the space between the buses doesn't grow.
    const auto* at = strips->getComponentAt (juce::jlimit (0, juce::jmax (0, strips->getWidth() - 1), x), headingHeight + 60);
    const auto* strip = dynamic_cast<const Strip*> (at);
    const auto onScreen = x - viewport.getViewPositionX();
    const auto part = strip != nullptr ? (float) (x - strip->getX()) / (float) strip->getWidth() : 0.0f;
    setAllWidths (juce::roundToInt (exactWidth));
    if (strip != nullptr)
        viewport.setViewPosition (strip->getX() + juce::roundToInt (part * (float) strip->getWidth()) - onScreen, 0);
}

void MixerView::scrollTo (int file, bool unfold)
{
    if (session == nullptr || file < 0 || file >= (int) session->files.size())
        return;
    if (const auto& group = session->files[(size_t) file].name.group; isFolded (group))
    {
        if (! unfold)
            return scrollToGroup (group);
        setFolded (group, false);
    }
    for (auto& s : strips->stems)
        if (s->index == file)
        {
            const auto view = viewport.getViewArea();
            const auto area = s->getBounds();
            if (area.getX() < view.getX() || area.getRight() > view.getRight())
                viewport.setViewPosition (juce::jlimit (0, juce::jmax (0, strips->getWidth() - view.getWidth()), area.getCentreX() - view.getWidth() / 2), 0);
        }
}

void MixerView::scrollToGroup (const String& group)
{
    for (size_t i = 0; i < strips->groups.size(); ++i)
        if (strips->idOf (strips->groups[i]) == group)
        {
            const auto view = viewport.getViewArea();
            const auto area = strips->buses[i]->getBounds();
            if (area.getX() < view.getX() || area.getRight() > view.getRight())
                viewport.setViewPosition (juce::jlimit (0, juce::jmax (0, strips->getWidth() - view.getWidth()), area.getCentreX() - view.getWidth() / 2), 0);
        }
}

void MixerView::showStemMenu (int file, Rectangle<int> at)
{
    const auto files = targetsFor (file);
    const auto name = session->files[(size_t) file].name;
    juce::PopupMenu menu;
    const juce::Component::SafePointer<MixerView> safe (this);
    menu.addItem ("Rename...", files.size() == 1, false, [safe, file, at] { if (safe != nullptr && safe->editable && safe->onRenameStem) safe->onRenameStem (file, at); });
    menu.addItem ("Colour...", [safe, files, group = name.group, at] { if (safe != nullptr && safe->editable && safe->onColour) safe->onColour (files, group, false, at); });
    rowparts::addGroups (menu, *session, files, true,
                         [safe, files] (const String& group) { if (safe != nullptr && safe->editable && safe->onMove) safe->onMove (files, group, -1); },
                         [safe, files, at] { if (safe != nullptr && safe->editable && safe->onNewBus) safe->onNewBus (files, at); });
    menu.showMenuAsync (look::menuOptions (*this).withMousePosition());
}

//==============================================================================
void MixerView::carry (std::vector<int> files, const String& bus, bool isBus)
{
    carried = std::make_unique<Carried>();
    carried->isBus = isBus;
    carried->bus = isBus ? bus : String();
    if (isBus)
    {
        carried->name = busName (*session, bus);
        carried->colour = look::groupColour (bus, true);
    }
    else if (! files.empty())
    {
        const auto& first = session->files[(size_t) files.front()];
        carried->name = files.size() == 1 ? first.name.cleanName : String ((int) files.size()) + " stems";
        carried->colour = StemList::colourOf (first);
    }
    carried->files = std::move (files);
}

void MixerView::carryTo (juce::Point<int> onScreen)
{
    if (carried == nullptr || session == nullptr)
        return;
    const auto p = viewport.getLocalPoint (nullptr, onScreen);
    viewport.autoScroll (p.x, p.y, 40, 14);
    strips->find (strips->getLocalPoint (nullptr, onScreen));
    strips->repaint();
}

void MixerView::drop()
{
    const auto c = std::shared_ptr<Carried> (std::move (carried));
    strips->repaint();
    if (c == nullptr || ! c->found || session == nullptr || ! editable)
        return;
    // Not right away, because the strip that was dragged goes away with this.
    juce::MessageManager::callAsync ([safe = SafePointer<MixerView> (this), c]
    {
        if (safe == nullptr || safe->session == nullptr || ! safe->editable)
            return;
        if (c->isBus && safe->onMoveGroup)
            safe->onMoveGroup (c->bus, c->before);
        else if (! c->isBus && safe->onMove)
            safe->onMove (c->files, c->group, c->file);
    });
}

void MixerView::setLevels (const SongMixer::Levels& levels)
{
    const auto show = [] (Strip& s, const SongMixer::Level& l)
    {
        s.meter.add (l);
        s.repaint (s.places().lane.expanded (4, 14));
    };
    // The stems were given to the mixer in the order they have here.
    for (size_t i = 0; i < strips->stems.size(); ++i)
        show (*strips->stems[i], i < levels.stems.size() ? levels.stems[i] : SongMixer::Level());
    for (auto& b : strips->buses)
    {
        const auto place = session != nullptr ? (size_t) playerBus (*session, b->group()) : levels.buses.size();
        show (*b, place < levels.buses.size() ? levels.buses[place] : SongMixer::Level());
    }
    show (*mainStrip, levels.main);
    repaint (mainStrip->getBounds().removeFromTop (76).expanded (10, 0));
}

bool MixerView::rest()
{
    if (mainStrip->meter.average < 1.0e-9 && mainStrip->meter.held < 1.0e-4f)
        return false;
    setLevels ({});
    return true;
}

void MixerView::change (const std::function<void()>& what)
{
    if (session == nullptr || ! editable)
        return;
    if (onStart)
        onStart();
    what();
    if (onStep)
        onStep();
    if (onEnd)
        onEnd();
    repaint();
}

std::vector<int> MixerView::targetsFor (int file) const
{
    return std::find (selected.begin(), selected.end(), file) != selected.end() ? selected : std::vector<int> { file };
}

void MixerView::select (int file, juce::ModifierKeys mods)
{
    const auto found = std::find (selected.begin(), selected.end(), file);
    if (mods.isShiftDown() && anchor >= 0)
    {
        selected.clear();
        for (int i = juce::jmin (anchor, file); i <= juce::jmax (anchor, file); ++i)
            if (session->files[(size_t) i].audio.readable)
                selected.push_back (i);
        forgetHidden();
    }
    else if (mods.isCommandDown())
    {
        if (found != selected.end())
            selected.erase (found);
        else
            selected.push_back (file);
        anchor = file;
    }
    else
    {
        selected = { file };
        anchor = file;
    }
    std::sort (selected.begin(), selected.end());
    if (onSelectionChange)
        onSelectionChange();
    repaint();
}

bool MixerView::keyPressed (const juce::KeyPress& key)
{
    if (session == nullptr || strips->stems.empty())
        return false;
    const auto code = key.getKeyCode();
    const auto& all = strips->stems;
    if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey)
    {
        std::vector<int> shown;
        for (auto& s : all)
            if (s->isVisible())
                shown.push_back (s->index);
        if (shown.empty())
            return true;
        const auto at = std::find_if (shown.begin(), shown.end(), [this] (int f) { return ! selected.empty() && f == selected.front(); });
        const auto now = at == shown.end() ? 0 : (int) (at - shown.begin()) + (code == juce::KeyPress::rightKey ? 1 : -1);
        const auto file = shown[(size_t) juce::jlimit (0, (int) shown.size() - 1, now)];
        select (file, {});
        scrollTo (file);
        return true;
    }
    if (key == juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0))
    {
        selected.clear();
        for (auto& s : all)
            if (s->isVisible())
                selected.push_back (s->index);
        std::sort (selected.begin(), selected.end());
        if (onSelectionChange)
            onSelectionChange();
        repaint();
        return true;
    }
    if (key.getModifiers().isCommandDown() && ! key.getModifiers().isAltDown())
    {
        const auto sign = key.getTextCharacter();
        const bool more = sign == '+' || sign == '=' || code == '+' || code == '=' || code == juce::KeyPress::numberPadAdd;
        const bool less = sign == '-' || code == '-' || code == juce::KeyPress::numberPadSubtract;
        if (more || less || code == '0' || code == juce::KeyPress::numberPad0)
        {
            if (more || less)
                setAllWidths (usualWidth + (more ? 12 : -12));
            else
                setAllWidths (normalWidth);
            return true;
        }
    }
    if (selected.empty() || ! editable)
        return false;
    if (key == juce::KeyPress::F2Key)
    {
        for (auto& s : all)
            if (selected.size() == 1 && s->index == selected.front() && onRenameStem)
                onRenameStem (s->index, s->localAreaToGlobal (s->places().name));
        return true;
    }
    if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey)
    {
        const auto amount = (key.getModifiers().isShiftDown() ? 0.1f : 1.0f) * (code == juce::KeyPress::upKey ? 1.0f : -1.0f);
        change ([&]
        {
            for (auto f : selected)
                if (auto& m = session->files[(size_t) f].mix; m.fader > faderOff || amount > 0)
                    m.fader = m.fader <= faderOff ? -72.0f : m.fader + amount < -90.0f ? faderOff : juce::jmin (faderTop, std::round ((m.fader + amount) * 10.0f) / 10.0f);
        });
        return true;
    }
    const auto letter = key.getModifiers().isAnyModifierKeyDown() ? 0 : juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) code);
    if (letter == 'm')
        change ([&]
        {
            const bool on = ! session->files[(size_t) selected.front()].mix.mute;
            for (auto f : selected)
                session->files[(size_t) f].mix.mute = on;
        });
    else if (letter == 's' && onSolo)
        onSolo (selected);
    else
        return false;
    return true;
}

void MixerView::resized()
{
    auto area = getLocalBounds();
    mainStrip->setBounds (area.removeFromRight (mainWidth).reduced (14, 0).withTrimmedTop (headingHeight).withTrimmedBottom (14));
    area.removeFromRight (28 + room);
    viewport.setBounds (area);
    if (session != nullptr)
        strips->layOut (juce::jmax (300, area.getHeight() - 14));
}

void MixerView::paint (Graphics& g)
{
    if (session == nullptr)
        return;
    // How much room there is before the main output clips, from the loudest moment so far.
    const auto highest = juce::Decibels::gainToDecibels (mainStrip->meter.highest, -100.0f);
    const auto area = mainStrip->getBounds().removeFromTop (76).expanded (10, 0);
    g.setFont (look::font (14.0f, highest > 0));
    g.setColour (look::theme().soft);
    if (highest > 0)
    {
        g.setColour (juce::Colour (0xffc8322b));       // the same in every theme
        g.fillRoundedRectangle (area.withSizeKeepingCentre (area.getWidth(), 48).toFloat(), 14.0f);
        g.setColour (juce::Colours::white);
    }
    g.drawFittedText (highest <= -90.0f ? String ("Play to see the level") : highest > 0 ? "Too loud by\n" + String (juce::jmax (0.1f, highest), 1) + " dB" : "Room left\n" + String (-highest, 1) + " dB",
                      area, juce::Justification::centred, 3, 0.9f);
}
