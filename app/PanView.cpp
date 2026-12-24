#include "PanView.h"
#include "Mix.h"
#include "RowParts.h"
#include <cmath>

using namespace mixprep;
using juce::Graphics;
using juce::Rectangle;
using juce::String;

namespace
{
    using rowparts::rowHeight;

    String placeText (float pan)
    {
        const auto amount = juce::roundToInt (std::abs (pan) * 100.0f);
        return amount == 0 ? String ("C") : (pan < 0 ? "L" : "R") + String (amount);
    }

    String percent (float x)    { return String (juce::roundToInt (x * 100.0f)) + "%"; }

    /** The same for the headings and every row. */
    struct Columns
    {
        Rectangle<int> use, name, instrument, lane, place, width, solo, notes;

        explicit Columns (Rectangle<int> r)
        {
            const bool narrow = r.getWidth() < 960;
            const auto next = [&r] (int w, int gap = 6) { auto c = r.removeFromLeft (w); r.removeFromLeft (gap); return c; };
            use = next (28);
            name = next (narrow ? 132 : 176, 8);
            instrument = next (narrow ? 138 : 196, 10);
            lane = next (narrow ? 176 : 270, 8);
            place = next (58);
            width = next (64);
            solo = next (32, 10);
            notes = r;
        }
    };
}

//==============================================================================
struct PanView::Row final : public juce::Component,
                            public juce::SettableTooltipClient
{
    enum class Part { none, use, name, instrument, lane, place, width, solo, notes };

    Row (PanView& v, size_t i) : view (v), index (i)    { setPaintingIsUnclipped (true); }

    PanAdvice& own() const          { return view.advice[index]; }
    StemFile& stem() const          { return view.session->files[(size_t) own().file]; }
    bool takesPart() const          { return view.left.count (own().file) == 0; }
    Columns columns() const         { return Columns (getLocalBounds()); }
    /** Where the knob goes between fully left and fully right. */
    static Rectangle<float> track (Rectangle<int> lane)     { return lane.toFloat().reduced (13.0f, 0.0f); }

    Part partAt (juce::Point<int> p) const
    {
        const auto c = columns();
        return c.use.contains (p) ? Part::use : c.name.contains (p) ? Part::name : c.instrument.contains (p) ? Part::instrument
             : own().silent ? Part::none : c.lane.contains (p) ? Part::lane : c.place.contains (p) ? Part::place
             : c.width.contains (p) ? Part::width : c.solo.contains (p) ? Part::solo : c.notes.contains (p) ? Part::notes : Part::none;
    }

    void paint (Graphics& g) override
    {
        const auto c = columns();
        const auto& t = look::theme();
        const auto& a = own();
        const bool on = takesPart() && ! a.silent;

        rowparts::tickBox (g, c.use, on);
        juce::Graphics::ScopedSaveState state (g);
        if (! on)
            g.beginTransparencyLayer (0.5f);
        rowparts::namePill (g, c.name, stem());
        rowparts::choice (g, c.instrument, instrumentationOf (a.instrument.id).label);

        if (! a.silent)
        {
            const auto lane = c.lane.withSizeKeepingCentre (c.lane.getWidth(), 22);
            look::well (g, lane, 11.0f, t.groove);
            const auto way = track (lane);
            const auto at = [&] (float pan) { return way.getCentreX() + juce::jlimit (-1.0f, 1.0f, pan) * way.getWidth() / 2; };
            g.setColour (t.soft.withMultipliedAlpha (0.5f));
            g.fillRect (way.getCentreX() - 0.75f, way.getY() + 5.0f, 1.5f, way.getHeight() - 10.0f);
            const auto colour = rowparts::clayOf (stem());
            if (a.stereo)           // how far its sides reach
            {
                const auto from = at (a.pan - a.width) - 5.0f, to = at (a.pan + a.width) + 5.0f;
                g.setColour (colour.withAlpha (0.55f));
                g.fillRoundedRectangle (from, way.getCentreY() - 5.0f, to - from, 10.0f, 5.0f);
            }
            look::clay (g, Rectangle<int> (26, 26).withCentre ({ juce::roundToInt (at (a.pan)), lane.getCentreY() }), 13.0f, colour, dragging == Part::lane, 0.7f);

            value (g, c.place, placeText (a.pan), view.ownPans.count (a.file) > 0, dragging == Part::place);
            if (a.stereo)
                value (g, c.width, percent (a.width), view.ownWidths.count (a.file) > 0, dragging == Part::width);
            else
            {
                g.setFont (look::font (13.0f));
                g.setColour (t.soft);
                g.drawText ("Mono", c.width, juce::Justification::centred, false);
            }
            rowparts::soloKey (g, c.solo, view.isSoloed && view.isSoloed (a.file));
        }

        // Words, never only colours.
        juce::StringArray words;
        const auto loss = a.stereo ? monoLoss (stem(), a.width) : 0.0;
        const bool warns = ! a.instrument.sure || loss > muchMonoLoss;
        if (a.silent)
            words.add ("Silent");
        if (view.ownWidths.count (a.file) > 0 && loss > muchMonoLoss)
            words.add (String (loss, 1) + " dB quieter in mono");
        if (view.ownPans.count (a.file) + view.ownWidths.count (a.file) > 0)
            words.add ("Set by you");
        if (! a.instrument.sure)
            words.add ("Please check the instrument");
        for (auto& n : a.notes)
            if (view.ownWidths.count (a.file) == 0 || ! n.brief.contains ("mono"))      // that was about the width before
                words.add (n.brief);
        g.setFont (look::font (13.0f));
        g.setColour (warns ? t.warning : t.soft);
        g.drawText (words.joinIntoString (", "), c.notes, juce::Justification::centredLeft, true);
        if (! on)
            g.endTransparencyLayer();
    }

    void value (Graphics& g, Rectangle<int> area, const String& text, bool manual, bool pressed) const
    {
        look::clay (g, area.reduced (0, 5), 12.0f, manual ? look::sun : look::cream, pressed, 0.6f);
        g.setFont (look::font (15.0f, true));
        g.setColour (look::ink);
        g.drawText (text, area, juce::Justification::centred, false);
    }

    //==============================================================================
    void mouseDown (const juce::MouseEvent& e) override
    {
        dragging = Part::none;
        const auto part = partAt (e.getPosition());
        const auto file = own().file;
        if (part == Part::instrument || e.mods.isPopupMenu())
            showMenu();
        else if (part == Part::use && ! own().silent)
        {
            if (! view.left.erase (file))
                view.left.insert (file);
            view.changed();
        }
        else if (part == Part::solo && view.onSolo)
        {
            view.onSolo (file);
            view.repaint();
        }
        else if (part == Part::lane || part == Part::place || (part == Part::width && own().stereo))
        {
            dragging = part;
            last = e.position;
            from = part == Part::width ? own().width : own().pan;
            way = 0;
            // Next to the knob, the stem jumps there; on it, it is picked up as it is.
            const auto lane = track (columns().lane);
            if (const auto knob = lane.getCentreX() + own().pan * lane.getWidth() / 2; part == Part::lane && e.getNumberOfClicks() < 2 && std::abs (e.position.x - knob) > 14.0f)
            {
                from = (e.position.x - lane.getCentreX()) / (lane.getWidth() / 2);
                move (e);
            }
            repaint();
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragging == Part::none)
            return;
        const auto d = e.position - last;
        last = e.position;
        const auto fine = e.mods.isShiftDown() ? 0.15f : 1.0f;
        if (dragging == Part::lane)
            way += d.x / (track (columns().lane).getWidth() / 2) * fine;
        else
            way += (dragging == Part::place ? d.x - d.y : -d.y) * 0.01f * fine;
        if (std::abs (way) >= 0.01f)
            move (e);
    }

    void move (const juce::MouseEvent& e)
    {
        const auto now = std::round ((from + way) * 100.0f) / 100.0f;
        if (dragging == Part::width)
            setWidth (juce::jlimit (0.0f, mostWidth, now));
        else
            setPan (std::abs (now) <= 0.03f && ! e.mods.isShiftDown() ? 0.0f : juce::jlimit (-1.0f, 1.0f, now), e.mods.isCommandDown());
        view.changed();
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        dragging = Part::none;
        repaint();
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const auto part = partAt (e.getPosition());
        if (part == Part::lane || part == Part::place)
            setPan ({}, e.mods.isCommandDown());
        else if (part == Part::width)
            setWidth ({});
        else
            return;
        dragging = Part::none;
        view.changed();
    }

    /** The other side of this one, when both can be moved like that. */
    int mirror() const
    {
        const auto other = otherSideOf (*view.session, own().file);
        return own().stereo || other < 0 || hasSides (view.session->files[(size_t) other]) || view.left.count (other) > 0 ? -1 : other;
    }

    /** The two sides of one thing move opposite each other, and stems that are linked move along. */
    void setPan (std::optional<float> pan, bool alone)
    {
        const auto other = mirror();
        for (auto& a : view.advice)
        {
            const bool linked = other < 0 && stem().link > 0 && ! a.stereo && view.session->files[(size_t) a.file].link == stem().link;
            if (a.file != own().file && (alone || (a.file != other && ! linked)))
                continue;
            if (pan)
                view.ownPans[a.file] = a.file == other ? -*pan : *pan;
            else
                view.ownPans.erase (a.file);
        }
    }

    void setWidth (std::optional<float> width)
    {
        if (! own().stereo)
            return;
        if (width)
            view.ownWidths[own().file] = *width;
        else
            view.ownWidths.erase (own().file);
    }

    void showMenu()
    {
        const auto file = own().file;
        const auto safe = SafePointer<PanView> (&view);
        rowparts::showInstrumentMenu (view, localAreaToGlobal (columns().instrument.reduced (0, 6)), *view.session, file, own().instrument.id, "Belongs together with",
                                      [safe, file] (const String& id)
        {
            if (safe == nullptr || safe->session == nullptr)
                return;
            safe->session->files[(size_t) file].instrument = id;
            safe->ownPans.erase (file);
            safe->changed();
        }, [safe, file] (int other, bool linked)
        {
            if (safe == nullptr || safe->session == nullptr)
                return;
            if (linked)
                unlinkLevels (*safe->session, other);
            else
                linkLevels (*safe->session, file, other);
            safe->changed();
        });
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto part = partAt (e.getPosition());
        String text;
        if (part == Part::use)
            text = "Untick it to leave this stem as it is";
        else if (part == Part::name)
            text = stem().relativePath + (stem().link > 0 ? "\nBelongs together with " + rowparts::partnersOf (*view.session, stem()) : String());
        else if (part == Part::instrument)
            text = "Choose what this is, or which stems it belongs together with";
        else if (part == Part::lane || part == Part::place)
            text = String ("Where you hear it. Drag it, with Shift for small steps. Double-click for the suggestion.")
                   + (mirror() >= 0 ? "\n" + view.session->files[(size_t) mirror()].name.cleanName + " moves the other way. Hold Ctrl to move only this one." : String());
        else if (part == Part::width)
            text = own().stereo ? "How wide its two sides are: 0% is mono, 100% as it was recorded. It goes into the exported file.\nIn mono it gets " + String (monoLoss (stem(), own().width), 1)
                                      + " dB quieter. Drag up or down, double-click for the suggestion."
                                : stem().audio.channels == 2 ? String ("Both sides of this file are the same, so there is no width to change")
                                                             : String ("A mono file has no width. Panning is what it needs, or a stereo effect in your DAW.");
        else if (part == Part::solo)
            text = "Solo. Only for listening.";
        else if (part == Part::notes)
        {
            juce::StringArray lines;
            for (auto& n : own().notes)
                lines.add (n.text);
            text = lines.joinIntoString ("\n");
        }
        setTooltip (text);
        setMouseCursor (part == Part::lane || part == Part::place ? juce::MouseCursor::LeftRightResizeCursor
                        : part == Part::width && own().stereo ? juce::MouseCursor::UpDownResizeCursor
                        : part == Part::use || part == Part::instrument || part == Part::solo ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    }

    PanView& view;
    size_t index;
    Part dragging = Part::none;
    juce::Point<float> last;
    float way = 0, from = 0;
};

struct PanView::Rows final : public juce::Component
{
    Rows()  { setPaintingIsUnclipped (true); }
    void resized() override
    {
        for (int i = 0; i < all.size(); ++i)
            all[i]->setBounds (0, i * rowHeight, getWidth(), rowHeight);
    }
    juce::OwnedArray<Row> all;
};

//==============================================================================
PanView::PanView()
{
    rows = std::make_unique<Rows>();
    viewport.setViewedComponent (rows.get(), false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (12);
    viewport.setWantsKeyboardFocus (false);
    addAndMakeVisible (viewport);

    views[0].setButtonText ("Drummer");
    views[0].setTooltip ("The drums as the drummer hears them: the hi-hat on the left");
    views[1].setButtonText ("Audience");
    views[1].setTooltip ("The drums as you see them from the front: the hi-hat on the right");
    styles[0].setButtonText ("Gradual");
    styles[0].setTooltip ("Places everywhere between left and right");
    styles[1].setButtonText ("L C R");
    styles[1].setTooltip ("Only fully left, the middle and fully right");
    for (int i = 0; i < 2; ++i)
    {
        views[i].onClick = [this, i]
        {
            style.audience = i == 1;
            changed();
        };
        styles[i].onClick = [this, i]
        {
            style.hard = i == 1;
            changed();
        };
        views[i].setRadioGroupId (4);
        styles[i].setRadioGroupId (5);
        for (auto* b : { &views[i], &styles[i] })
        {
            b->getProperties().set ("tab", true);
            b->setClickingTogglesState (true);
        }
    }
    monoButton.setClickingTogglesState (true);
    monoButton.setTooltip ("Listen in mono, as on a phone or a club system, to check that nothing disappears");
    monoButton.onClick = [this] { if (onMono) onMono (monoButton.getToggleState()); };
    beforeButton.setClickingTogglesState (true);
    beforeButton.setTooltip ("Hear the mix as it was");
    beforeButton.onClick = [this] { changed(); };
    cancelButton.onClick = [this] { if (onCancel) onCancel(); };
    useButton.onClick = [this] { if (onUse) onUse(); };
    for (auto* b : std::initializer_list<juce::Button*> { &views[0], &views[1], &styles[0], &styles[1], &monoButton, &beforeButton, &cancelButton, &useButton })
    {
        b->setMouseClickGrabsKeyboardFocus (false);
        b->setPaintingIsUnclipped (true);
        addAndMakeVisible (b);
    }
    setTitle ("Set panning");
    lookAndFeelChanged();
    forgetLevels();
}

PanView::~PanView() = default;

void PanView::setSession (Session* s, const std::vector<int>& stems, Genre g)
{
    session = s;
    genre = g;
    left.clear();
    ownPans.clear();
    ownWidths.clear();
    hearAfter();
    rows->all.clear();
    advice.clear();
    forgetLevels();
    if (session != nullptr)
    {
        advice = advisePanning (*session, style, genre);
        for (size_t i = 0; i < advice.size(); ++i)
        {
            const auto& a = advice[i];
            if (! stems.empty() && std::find (stems.begin(), stems.end(), a.file) == stems.end())
                left.insert (a.file);
            // Only what the user has moved; a stem that was never touched gets the suggestion.
            const auto& m = session->files[(size_t) a.file].mix;
            if (! juce::exactlyEqual (m.pan, 0.0f) && std::abs (m.pan - a.pan) >= 0.005f)
                ownPans[a.file] = m.pan;
            if (a.stereo && ! juce::exactlyEqual (m.width, 1.0f) && std::abs (m.width - a.width) >= 0.005f)
                ownWidths[a.file] = m.width;
            rows->addAndMakeVisible (rows->all.add (new Row (*this, i)));
        }
        update();
    }
    viewport.setViewPosition (0, 0);
    resized();
}

void PanView::setStyle (PanStyle s)
{
    style = s;
    views[s.audience ? 1 : 0].setToggleState (true, juce::dontSendNotification);
    styles[s.hard ? 1 : 0].setToggleState (true, juce::dontSendNotification);
}

void PanView::update()
{
    advice = advisePanning (*session, style, genre);
    for (auto& a : advice)
    {
        if (const auto found = ownPans.find (a.file); found != ownPans.end())
            a.pan = found->second;
        if (const auto found = ownWidths.find (a.file); found != ownWidths.end())
            a.width = found->second;
    }
    repaint();
}

void PanView::changed()
{
    if (session == nullptr)
        return;
    update();
    if (onChange)
        onChange();
}

int PanView::apply (Session& to) const
{
    int count = 0;
    for (auto& a : advice)
        if (! a.silent && left.count (a.file) == 0)
        {
            auto& m = to.files[(size_t) a.file].mix;
            m.pan = a.pan;
            if (a.stereo)
                m.width = a.width;
            ++count;
        }
    return count;
}

//==============================================================================
void PanView::forgetLevels()
{
    heardLeft = heardRight = heardShared = 0;
    sinceText = 0;
    balanceText = "Play to see how the whole mix sits";
    monoText = {};
    monoWarns = false;
    repaint (footer);
}

void PanView::addLevels (const SongMixer::Levels& levels)
{
    // About the last three seconds; the calls come 30 times a second.
    for (auto [sum, now] : { std::pair { &heardLeft, levels.left }, std::pair { &heardRight, levels.right }, std::pair { &heardShared, levels.shared } })
        *sum = *sum * 0.99 + now;
    if (++sinceText < 10 || heardLeft + heardRight < 1.0e-6)
        return;
    sinceText = 0;
    const auto difference = 10.0 * std::log10 ((heardRight + 1.0e-9) / (heardLeft + 1.0e-9));
    const auto loss = monoLoss (heardLeft, heardRight, heardShared);
    balanceText = std::abs (difference) < 0.75 ? String ("Left and right are even")
                                               : String (difference < 0 ? "Left is " : "Right is ") + String (juce::jmin (40.0, std::abs (difference)), 1) + " dB louder";
    monoText = loss < 0.25 ? String ("Almost the same in mono") : "In mono it gets " + String (loss, 1) + " dB quieter";
    monoWarns = loss > muchMonoLoss;
    repaint (footer);
}

void PanView::lookAndFeelChanged()
{
    useButton.setColour (juce::TextButton::buttonColourId, look::theme().accent);
    useButton.setColour (juce::TextButton::textColourOffId, look::theme().accentInk);
}

void PanView::resized()
{
    auto area = getLocalBounds();
    auto top = area.removeFromTop (headerHeight).withHeight (52);
    const bool narrow = getWidth() < 960;
    top.removeFromRight (6);        // for the shadow of the last button
    const auto pair = [&] (juce::TextButton (&buttons)[2], Rectangle<int>& around, int width, int first)
    {
        around = top.removeFromLeft (width).withSizeKeepingCentre (width, 42);
        auto inside = around;
        buttons[0].setBounds (inside.removeFromLeft (first).withTrimmedBottom (-2));
        buttons[1].setBounds (inside.withTrimmedBottom (-2));
        top.removeFromLeft (narrow ? 6 : 12);
    };
    pair (views, viewArea, narrow ? 182 : 196, narrow ? 92 : 98);
    pair (styles, styleArea, narrow ? 146 : 166, narrow ? 88 : 96);
    monoButton.setBounds (top.removeFromLeft (narrow ? 62 : 76).expanded (6, 0));
    top.removeFromLeft (narrow ? 4 : 10);
    beforeButton.setBounds (top.removeFromLeft (narrow ? 108 : 120).expanded (6, 0));
    useButton.setBounds (top.removeFromRight (narrow ? 150 : 170).expanded (6, 0));
    top.removeFromRight (narrow ? 4 : 10);
    cancelButton.setBounds (top.removeFromRight (narrow ? 72 : 90).expanded (6, 0));

    area = area.reduced (12, 8);
    headings = area.removeFromTop (22);
    footer = area.removeFromBottom (30);
    viewport.setBounds (area);
    rows->setSize (area.getWidth() - 14, juce::jmax (1, rows->all.size() * rowHeight));
}

void PanView::paint (Graphics& g)
{
    const auto& t = look::theme();
    look::well (g, viewArea, 21.0f, t.groove);
    look::well (g, styleArea, 21.0f, t.groove);
    const Columns c (headings.withTrimmedRight (14));
    g.setFont (look::font (12.0f, true));
    g.setColour (t.soft);
    g.drawText ("Stem", c.name, juce::Justification::centredLeft, false);
    g.drawText ("Instrument", c.instrument, juce::Justification::centredLeft, false);
    g.drawText ("Left", c.lane.withTrimmedLeft (6), juce::Justification::centredLeft, false);
    g.drawText ("Right", c.lane.withTrimmedRight (6), juce::Justification::centredRight, false);
    g.drawText ("Place", c.place, juce::Justification::centred, false);
    g.drawText ("Width", c.width, juce::Justification::centred, false);

    auto words = footer.withTrimmedTop (6).withTrimmedLeft (8);
    g.setFont (look::font (14.0f, true));
    g.setColour (t.text);
    const auto width = (int) std::ceil (juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), balanceText)) + 28;
    g.drawText (balanceText, words.removeFromLeft (width), juce::Justification::centredLeft, false);
    g.setColour (monoWarns ? t.warning : t.text);
    g.drawText (monoText, words, juce::Justification::centredLeft, true);
}
