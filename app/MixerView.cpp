#include "MixerView.h"
#include "StemList.h"
#include <cmath>

using namespace mixprep;
using juce::Graphics;
using juce::Rectangle;
using juce::String;

namespace
{
    constexpr int stripWidth = 84, tightHeight = 390, groupGap = 10, headingHeight = 30;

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

    String panText (float pan)
    {
        const auto amount = juce::roundToInt (std::abs (pan) * 100.0f);
        return amount == 0 ? String ("C") : (pan < 0 ? "L" : "R") + String (amount);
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
    String nameOf() const           { return kind == Kind::stem ? stem().name.cleanName : kind == Kind::bus ? busName (group()) : String ("Main"); }
    bool isStereo() const           { return kind == Kind::stem && stem().audio.channels == 2; }
    float faderValue() const        { return kind == Kind::stem ? stem().mix.fader : kind == Kind::bus ? bus().fader : view.session->mainFader; }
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
    struct Places { Rectangle<int> trim, flipLeft, flipRight, pan, mute, solo, value, lane, meter, name; };

    Places places() const
    {
        Places p;
        const bool tight = getHeight() < tightHeight;      // in a low window the faders get the room
        auto r = getLocalBounds().reduced (6, tight ? 4 : 6);
        p.name = r.removeFromBottom (tight ? 30 : 34);
        auto inputs = r.removeFromTop (30);
        p.trim = inputs;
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
        p.lane = r;
        p.meter = r.withTrimmedLeft (19).withWidth (12);
        if (kind != Kind::stem)
            p.trim = p.flipLeft = p.flipRight = p.pan = {};
        if (kind == Kind::main)
            p.mute = p.solo = {};
        return p;
    }

    static int middleOfLane (Rectangle<int> lane)       { return lane.getRight() - 19; }

    Rectangle<int> cap (const Places& p) const
    {
        const auto y = p.lane.getY() + juce::roundToInt (placeOf (faderValue()) * (float) p.lane.getHeight());
        return { middleOfLane (p.lane) - 18, y - 12, 36, 24 };
    }

    Part partAt (juce::Point<int> at) const
    {
        const auto p = places();
        if (p.trim.contains (at))                       return Part::trim;
        if (p.flipLeft.expanded (1, 3).contains (at))   return Part::flipLeft;
        if (p.flipRight.expanded (1, 3).contains (at))  return Part::flipRight;
        if (p.pan.contains (at))                        return Part::pan;
        if (p.mute.expanded (2, 3).contains (at))       return Part::mute;
        if (p.solo.expanded (2, 3).contains (at))       return Part::solo;
        if (p.value.contains (at))                      return Part::value;
        if (cap (p).expanded (2, 4).contains (at))      return Part::fader;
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
            auto trim = p.trim;
            knob (g, trim.removeFromLeft (28).withSizeKeepingCentre (28, 28), m.trim / mostTrim, ! juce::exactlyEqual (m.trim, 0.0f));
            g.setFont (small);
            g.setColour (theme.text);
            g.drawText (inDecibels (m.trim), trim.withTrimmedLeft (2), juce::Justification::centred);
            button (g, p.flipLeft, letterO(), m.flipLeft, look::mint);
            if (! p.flipRight.isEmpty())
                button (g, p.flipRight, letterO(), m.flipRight, look::mint);

            const auto bar = p.pan.withHeight (12).toFloat();
            g.setColour (theme.groove);
            g.fillRoundedRectangle (bar, 6.0f);
            const auto middle = bar.getCentreX(), x = middle + m.pan * (bar.getWidth() / 2 - 5.0f);
            g.setColour (look::mint);
            g.fillRect (juce::jmin (middle, x), bar.getY() + 4.0f, std::abs (x - middle), 4.0f);
            g.setColour (theme.text);
            g.fillRoundedRectangle (x - 2.5f, bar.getY(), 5.0f, bar.getHeight(), 2.5f);
            g.setFont (small);
            if (p.pan.getHeight() > 20)
                g.drawText (panText (m.pan) + widthText(), p.pan.withTrimmedTop (13), juce::Justification::centred);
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
        g.setFont (look::font (13.0f, true));
        g.setColour (c.ink);
        g.drawFittedText (nameOf(), p.name.reduced (4, 1), juce::Justification::centred, 2, 0.8f);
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
            g.drawText (String (std::abs (mark)), Rectangle<float> ((float) p.lane.getX() - 4, y - 8, 20, 16), juce::Justification::centredRight);
            g.setColour (theme.soft.withAlpha (0.4f));
            g.fillRect ((float) x - 13, y - 0.5f, 26.0f, mark == 0 ? 2.0f : 1.0f);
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
        const bool control = part != Part::none && part != Part::value;
        const bool among = kind == Kind::stem && std::find (view.selected.begin(), view.selected.end(), index) != view.selected.end();
        const bool rightClick = e.mods.isPopupMenu();
        if (kind == Kind::stem && ! (among && (control || rightClick)))
            view.select (index, control || rightClick ? juce::ModifierKeys() : e.mods);
        dragging = Part::none;
        if (rightClick && kind != Kind::main && view.editable && view.onColour)
            view.onColour (kind == Kind::stem ? view.targetsFor (index) : filesOfGroup(), kind == Kind::stem ? stem().name.group : group(), kind == Kind::bus,
                           Rectangle<int> (e.getScreenPosition(), e.getScreenPosition()).expanded (4));
        if (! view.editable || ! e.mods.isLeftButtonDown())
            return;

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
        dragging = Part::none;
        moved = false;
        repaint();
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
            else
                setOwnFader (0);
        });
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto part = partAt (e.getPosition());
        const String both ("Drag up or down, with Shift for small steps. Double-click for 0 dB.");
        setTooltip (part == Part::trim      ? "Trim, for gain staging. It goes into the exported file.\n" + both
                    : part == Part::flipLeft || part == Part::flipRight
                                            ? String ("Polarity") + (isStereo() ? (part == Part::flipLeft ? " of the left side" : " of the right side") : "") + ". It goes into the exported file."
                    : part == Part::pan     ? "Pan: " + panText (stem().mix.pan) + ". Double-click for the middle."
                                                  + (widthText().isEmpty() ? String() : "\nStereo width:" + widthText() + ". Set panning changes it.")
                    : part == Part::mute    ? String ("Mute (M). Also muted in the song file.")
                    : part == Part::solo    ? String ("Solo (S). Only for listening.")
                    : part == Part::fader   ? both
                    : part == Part::value   ? String ("Double-click to type a level")
                    : kind == Kind::stem    ? nameOf() + "\nAverage " + inDecibels (stem().audio.average + stem().mix.trim) + " dB, peak "
                                                  + inDecibels (juce::Decibels::gainToDecibels (stem().audio.peak) + stem().mix.trim) + " dB, after trim\nRight-click to choose a colour"
                    : kind == Kind::bus     ? String ("Right-click to choose a colour")
                                            : String());
    }

    /** Only when it isn't as it was recorded. */
    String widthText() const
    {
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
    float faderBefore = 0, lastX = 0, lastY = 0, way = 0;
    bool moved = false;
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
        for (int i = 0; i < (int) view.session->files.size(); ++i)
        {
            const auto& s = view.session->files[(size_t) i];
            if (! s.audio.readable)
                continue;
            const auto bus = busOf (*view.session, s);
            if (groups.empty() || groups.back().bus != bus)
            {
                groups.push_back ({ bus, {} });
                buses.push_back (std::make_unique<Strip> (view, Strip::Kind::bus, bus));
                addAndMakeVisible (*buses.back());
            }
            stems.push_back (std::make_unique<Strip> (view, Strip::Kind::stem, i));
            addAndMakeVisible (*stems.back());
        }
    }

    void layOut (int height)
    {
        int x = 0;
        size_t g = 0;
        int last = -1;
        for (auto& s : stems)
        {
            const auto bus = busOf (*view.session, s->stem());
            if (bus != last)
            {
                if (last >= 0)
                {
                    groups[g].area.setRight (x);
                    ++g;
                    x += groupGap;
                }
                last = bus;
                groups[g].area = { x, 0, 0, headingHeight - 4 };
                buses[g]->setBounds (x, headingHeight, stripWidth, height - headingHeight);
                x += stripWidth;
            }
            s->setBounds (x, headingHeight, stripWidth, height - headingHeight);
            x += stripWidth;
        }
        if (! groups.empty())
            groups[g].area.setRight (x);
        setSize (juce::jmax (1, x), height);
    }

    const Group* groupAt (juce::Point<int> at) const
    {
        const auto found = std::find_if (groups.begin(), groups.end(), [&] (auto& x) { return x.area.contains (at); });
        return found != groups.end() ? &*found : nullptr;
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto* over = groupAt (e.getPosition());
        setMouseCursor (over != nullptr ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        setTooltip (over != nullptr ? "Click to choose a colour for the whole group" : "");
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        const auto* over = groupAt (e.getPosition());
        if (over == nullptr || e.mouseWasDraggedSinceMouseDown() || ! view.editable || ! view.onColour)
            return;
        const auto& bus = *buses[(size_t) (over - groups.data())];
        view.onColour (bus.filesOfGroup(), bus.group(), true, Rectangle<int> (e.getScreenPosition(), e.getScreenPosition()).expanded (4));
    }

    void paint (Graphics& g) override
    {
        const auto seen = view.viewport.getViewArea();
        for (size_t i = 0; i < groups.size(); ++i)
        {
            const auto area = groups[i].area;
            const auto name = buses[i]->group();
            const auto c = look::groupColour (name, true);
            look::clay (g, area, (float) area.getHeight() / 2, c.clay, false, 0.4f);
            // The name stays in view while its group is.
            const auto shown = area.getIntersection (area.withX (seen.getX()).withWidth (seen.getWidth())).reduced (12, 0);
            g.setFont (look::font (15.0f, true));
            look::embossedText (g, name.isEmpty() ? String ("Unsorted") : name, shown, juce::Justification::centredLeft, c.ink, 0.5f);
        }
    }

    MixerView& view;
    std::vector<std::unique_ptr<Strip>> stems, buses;
    std::vector<Group> groups;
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
    session = s;
    selected = s != nullptr ? selectedFiles : std::vector<int>();
    anchor = selected.empty() ? -1 : selected.front();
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

void MixerView::scrollTo (int file)
{
    for (auto& s : strips->stems)
        if (s->index == file)
        {
            const auto view = viewport.getViewArea();
            const auto area = s->getBounds();
            if (area.getX() < view.getX() || area.getRight() > view.getRight())
                viewport.setViewPosition (juce::jlimit (0, juce::jmax (0, strips->getWidth() - view.getWidth()), area.getCentreX() - view.getWidth() / 2), 0);
        }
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
        show (*b, (size_t) b->index < levels.buses.size() ? levels.buses[(size_t) b->index] : SongMixer::Level());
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
        const auto at = std::find_if (all.begin(), all.end(), [this] (auto& s) { return ! selected.empty() && s->index == selected.front(); });
        const auto now = at == all.end() ? 0 : (int) (at - all.begin()) + (code == juce::KeyPress::rightKey ? 1 : -1);
        const auto file = all[(size_t) juce::jlimit (0, (int) all.size() - 1, now)]->index;
        select (file, {});
        scrollTo (file);
        return true;
    }
    if (key == juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0))
    {
        selected.clear();
        for (auto& s : all)
            if (session->files[(size_t) s->index].audio.readable)
                selected.push_back (s->index);
        std::sort (selected.begin(), selected.end());
        if (onSelectionChange)
            onSelectionChange();
        repaint();
        return true;
    }
    if (selected.empty() || ! editable)
        return false;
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
