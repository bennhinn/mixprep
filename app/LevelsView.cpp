#include "LevelsView.h"
#include "Mix.h"
#include "StemList.h"
#include <cmath>

using namespace mixprep;
using juce::Graphics;
using juce::Rectangle;
using juce::String;

namespace
{
    constexpr int rowHeight = 40;

    String inDecibels (float d, bool withPlus = false)
    {
        const auto rounded = std::round (d * 10.0f) / 10.0f;
        return (rounded < 0 ? String (juce::CharPointer_UTF8 ("\xe2\x88\x92")) : withPlus && rounded > 0 ? String ("+") : String()) + String (std::abs (rounded), 1);
    }

    /** The same for the headings and every row. */
    struct Columns
    {
        Rectangle<int> use, name, instrument, level, target, trim, after, solo, notes;

        explicit Columns (Rectangle<int> r)
        {
            const bool narrow = r.getWidth() < 960;
            const auto next = [&r] (int width, int gap = 6) { auto c = r.removeFromLeft (width); r.removeFromLeft (gap); return c; };
            use = next (28);
            name = next (narrow ? 138 : 176, 8);
            instrument = next (narrow ? 158 : 210);
            level = next (54);
            target = next (62);
            trim = next (78);
            after = next (54);
            solo = next (32, 10);
            notes = r;
        }
    };
}

//==============================================================================
struct LevelsView::Row final : public juce::Component,
                               public juce::SettableTooltipClient
{
    enum class Part { none, use, name, instrument, target, trim, solo, notes };

    Row (LevelsView& v, size_t i) : view (v), index (i)     { setPaintingIsUnclipped (true); }

    LevelAdvice& own() const        { return view.advice[index]; }
    StemFile& stem() const          { return view.session->files[(size_t) own().file]; }
    bool takesPart() const          { return view.left.count (own().file) == 0; }
    bool isManual() const           { return view.ownTrims.count (own().file) > 0; }
    Columns columns() const         { return Columns (getLocalBounds()); }

    Part partAt (juce::Point<int> p) const
    {
        const auto c = columns();
        return c.use.contains (p) ? Part::use : c.name.contains (p) ? Part::name : c.instrument.contains (p) ? Part::instrument
             : own().silent ? Part::none : c.target.contains (p) ? Part::target : c.trim.contains (p) ? Part::trim
             : c.solo.contains (p) ? Part::solo : c.notes.contains (p) ? Part::notes : Part::none;
    }

    /** Another stem that looks like the other side of this one, when they aren't linked yet. */
    int suggestion() const          { return stem().link > 0 ? -1 : otherSideOf (*view.session, own().file); }

    void paint (Graphics& g) override
    {
        const auto c = columns();
        const auto& t = look::theme();
        const auto& a = own();
        const auto& kind = instrumentationOf (a.instrument.id);
        const bool on = takesPart() && ! a.silent;

        const auto box = Rectangle<int> (20, 20).withCentre (c.use.getCentre());
        look::well (g, box, 7.0f, on ? look::mint : t.off);
        if (on)
        {
            juce::Path tick;
            tick.startNewSubPath (-4.5f, 0.5f);
            tick.lineTo (-1.2f, 3.8f);
            tick.lineTo (4.8f, -3.6f);
            g.setColour (look::ink);
            g.strokePath (tick, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                          juce::AffineTransform::translation (box.toFloat().getCentre()));
        }
        juce::Graphics::ScopedSaveState state (g);
        if (! on)
            g.beginTransparencyLayer (0.5f);

        const auto colours = StemList::colourOf (stem());
        const auto pill = c.name.reduced (0, 5);
        look::clay (g, pill, 13.0f, colours.clay, false, 0.5f);
        g.setFont (look::font (14.0f, true));
        look::embossedText (g, stem().name.cleanName, pill.reduced (10, 0), juce::Justification::centredLeft, colours.ink, 0.5f, 1, 0.8f);

        const auto choice = c.instrument.reduced (0, 6);
        look::clay (g, choice, 12.0f, t.key, false, 0.5f);
        g.setFont (look::font (13.0f));
        g.setColour (t.text);
        g.drawFittedText (kind.label, choice.withTrimmedLeft (10).withTrimmedRight (22), juce::Justification::centredLeft, 1, 0.75f);
        juce::Path arrow;
        arrow.addTriangle (-4.0f, -2.0f, 4.0f, -2.0f, 0.0f, 3.0f);
        g.fillPath (arrow, juce::AffineTransform::translation ((float) choice.getRight() - 13.0f, (float) choice.getCentreY()));

        if (! a.silent)
        {
            g.setFont (look::font (14.0f));
            g.setColour (t.text);
            g.drawText (inDecibels (a.level), c.level, juce::Justification::centred, false);
            g.drawText (inDecibels (a.level + a.trim), c.after, juce::Justification::centred, false);
            look::well (g, c.target.reduced (2, 8), 9.0f, t.groove);
            g.setFont (look::font (14.0f, view.targets.isOwn (a.instrument.id)));
            g.setColour (t.text);
            g.drawText (inDecibels (a.target), c.target, juce::Justification::centred, false);

            look::clay (g, c.trim.reduced (0, 4), 13.0f, isManual() ? look::sun : look::cream, dragging == Part::trim, 0.6f);
            g.setFont (look::font (18.0f, true));
            g.setColour (look::ink);
            g.drawText (inDecibels (a.trim, true), c.trim, juce::Justification::centred, false);

            const bool soloed = view.isSoloed && view.isSoloed (a.file);
            const auto s = c.solo.withSizeKeepingCentre (30, 24);
            look::clay (g, s, 11.0f, soloed ? look::sun : t.key, soloed, 0.5f);
            g.setFont (look::font (13.0f, true));
            g.setColour (soloed ? look::ink : t.text);
            g.drawText ("S", s, juce::Justification::centred, false);
        }

        // Words, never only colours.
        auto notes = c.notes;
        g.setFont (look::font (13.0f, true));
        const auto chip = [&] (const String& text, juce::Colour back, juce::Colour ink)
        {
            const auto width = juce::jmin (notes.getWidth(), (int) std::ceil (juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text)) + 18);
            const auto r = notes.removeFromLeft (width).withSizeKeepingCentre (width, 24);
            look::clay (g, r, 11.0f, back, false, 0.4f);
            g.setColour (ink);
            g.drawFittedText (text, r.reduced (6, 0), juce::Justification::centred, 1, 0.7f);
            notes.removeFromLeft (8);
        };
        linkChip = {};
        const auto before = notes;
        if (stem().link > 0)
            chip ("Linked", look::mint, look::ink);
        else if (suggestion() >= 0)
            chip ("Link L + R?", t.key, t.text);
        if (before != notes)
            linkChip = before.withRight (notes.getX() - 8);

        juce::StringArray words;
        if (! a.instrument.sure)
            words.add ("Please check the instrument");
        for (auto& n : a.notes)
            words.add (n.brief);
        if (a.silent)
            words.add ("Silent");
        else if (isManual())
            words.insert (0, "Set by you");
        else if (juce::exactlyEqual (a.trim, 0.0f))
            words.insert (0, "Good");
        g.setFont (look::font (13.0f));
        g.setColour (a.instrument.sure && std::none_of (a.notes.begin(), a.notes.end(), [] (auto& n) { return n.warning; }) ? t.soft : t.warning);
        g.drawText (words.joinIntoString (", "), notes, juce::Justification::centredLeft, true);
        if (! on)
            g.endTransparencyLayer();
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
        else if (part == Part::notes && linkChip.contains (e.getPosition()))
        {
            if (stem().link > 0)
                unlinkLevels (*view.session, file);
            else if (const auto other = suggestion(); other >= 0)
                linkLevels (*view.session, file, other);
            view.changed();
        }
        else if (part == Part::trim || part == Part::target)
        {
            dragging = part;
            lastY = e.position.y;
            from = part == Part::trim ? own().trim : own().target;
            way = 0;
            repaint();
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragging == Part::none)
            return;
        way += (lastY - e.position.y) * (e.mods.isShiftDown() ? 0.15f : 1.0f);
        lastY = e.position.y;
        if (std::abs (way) < 1.0f)
            return;
        const auto now = std::round ((from + way * 0.1f) * 10.0f) / 10.0f;
        if (dragging == Part::trim)
            setTrim (juce::jlimit (-mostTrim, mostTrim, now));
        else
            view.targets.set (own().instrument.id, now);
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
        if (part == Part::trim)
            setTrim ({});
        else if (part == Part::target)
            view.targets.set (own().instrument.id, {});
        else
            return;
        view.changed();
    }

    /** Linked stems move together. */
    void setTrim (std::optional<float> trim)
    {
        for (auto& a : view.advice)
            if (a.file == own().file || (stem().link > 0 && view.session->files[(size_t) a.file].link == stem().link))
            {
                if (trim)
                    view.ownTrims[a.file] = *trim;
                else
                    view.ownTrims.erase (a.file);
            }
    }

    void showMenu()
    {
        juce::PopupMenu menu, link;
        const auto file = own().file;
        const auto safe = SafePointer<LevelsView> (&view);
        for (auto& kind : instrumentations())
        {
            const String id (kind.id);
            menu.addItem (kind.label, true, id == own().instrument.id, [safe, file, id]
            {
                if (safe == nullptr || safe->session == nullptr)
                    return;
                safe->session->files[(size_t) file].instrument = id;
                safe->ownTrims.erase (file);
                safe->changed();
            });
        }
        for (auto& a : view.advice)
        {
            const auto other = a.file;
            auto& s = view.session->files[(size_t) other];
            if (other == file || s.name.group != stem().name.group)
                continue;
            const bool linked = stem().link > 0 && s.link == stem().link;
            link.addItem (s.name.cleanName, true, linked, [safe, file, other, linked]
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
        menu.addSeparator();
        menu.addSubMenu ("Keep its balance with", link, link.getNumItems() > 0);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (columns().instrument.reduced (0, 6))).withDeletionCheck (view));
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto part = partAt (e.getPosition());
        const auto& kind = instrumentationOf (own().instrument.id);
        String text;
        if (part == Part::use)
            text = "Untick it to leave this stem as it is";
        else if (part == Part::name)
            text = stem().relativePath + (own().silent ? String() : String (kind.byHits ? "\nMost of its hits reach " : "\nOn average it is at ") + inDecibels (own().level) + " dB, its highest peak at "
                                                                         + inDecibels (juce::Decibels::gainToDecibels (stem().audio.peak)) + " dB");
        else if (part == Part::instrument)
            text = "Choose what this is, or which stems it keeps its balance with";
        else if (part == Part::target)
            text = String (kind.byHits ? "Where most of its hits should reach" : "Where its average should be") + ", for every stem of this kind. A starting point, not a rule.\nDrag up or down. Double-click for the usual "
                   + inDecibels (view.targets.usual (own().instrument.id)) + " dB.";
        else if (part == Part::trim)
            text = "How much it is turned up or down, before any plug-in.\nDrag to set your own. Double-click for the suggestion.";
        else if (part == Part::solo)
            text = "Solo. Only for listening.";
        else if (linkChip.contains (e.getPosition()))
            text = stem().link > 0 ? "Gets the same trim as " + partners() + ", so their balance stays. Click to unlink." : String ("These look like two sides of one thing. Click to give both the same trim.");
        else if (part == Part::notes || own().silent)
        {
            juce::StringArray lines;
            for (auto& n : own().notes)
                lines.add (n.text);
            text = lines.joinIntoString ("\n");
        }
        setTooltip (text);
        setMouseCursor (part == Part::target || part == Part::trim ? juce::MouseCursor::UpDownResizeCursor
                        : part == Part::use || part == Part::instrument || part == Part::solo || linkChip.contains (e.getPosition()) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    }

    String partners() const
    {
        juce::StringArray names;
        for (auto& s : view.session->files)
            if (&s != &stem() && s.link == stem().link)
                names.add (s.name.cleanName);
        return names.joinIntoString (", ");
    }

    LevelsView& view;
    size_t index;
    Part dragging = Part::none;
    float lastY = 0, way = 0, from = 0;
    Rectangle<int> linkChip;
};

struct LevelsView::Rows final : public juce::Component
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
LevelsView::LevelsView()
{
    rows = std::make_unique<Rows>();
    viewport.setViewedComponent (rows.get(), false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (12);
    viewport.setWantsKeyboardFocus (false);
    addAndMakeVisible (viewport);

    const char* names[] = { "Gospel", "Metal", "Rock", "Pop" };
    for (int i = 0; i < 4; ++i)
    {
        auto& b = genres[i];
        b.setButtonText (names[i]);
        b.getProperties().set ("tab", true);
        b.setRadioGroupId (3);
        b.setClickingTogglesState (true);
        b.setTooltip ("Starting points for this kind of music");
        b.onClick = [this, i]
        {
            targets.genre = (Genre) i;
            changed();
        };
    }
    beforeButton.setClickingTogglesState (true);
    beforeButton.setTooltip ("Hear the mix as it was.\nLouder often sounds better. This is about healthy levels, not loudness.");
    beforeButton.onClick = [this] { changed(); };
    keepButton.setTooltip ("On: every fader goes the other way, so you hear the same mix, and only the level into your plug-ins changes.\nOff: the faders stay, so these levels become a new starting balance.");
    keepButton.onClick = [this]
    {
        showBeforeButton();
        changed();
    };
    cancelButton.onClick = [this] { if (onCancel) onCancel(); };
    useButton.onClick = [this] { if (onUse) onUse(); };
    for (auto* b : std::initializer_list<juce::Button*> { &genres[0], &genres[1], &genres[2], &genres[3], &keepButton, &beforeButton, &cancelButton, &useButton })
    {
        b->setMouseClickGrabsKeyboardFocus (false);
        b->setPaintingIsUnclipped (true);
        addAndMakeVisible (b);
    }
    setTitle ("Set levels");
    lookAndFeelChanged();
}

LevelsView::~LevelsView() = default;

void LevelsView::setSession (Session* s, const std::vector<int>& stems)
{
    session = s;
    left.clear();
    ownTrims.clear();
    hearAfter();
    rows->all.clear();
    advice.clear();
    if (session != nullptr)
    {
        advice = adviseLevels (*session, targets);
        for (size_t i = 0; i < advice.size(); ++i)
        {
            if (! stems.empty() && std::find (stems.begin(), stems.end(), advice[i].file) == stems.end())
                left.insert (advice[i].file);
            rows->addAndMakeVisible (rows->all.add (new Row (*this, i)));
        }
        update();
    }
    viewport.setViewPosition (0, 0);
    resized();
}

void LevelsView::setTargets (const LevelTargets& t)
{
    targets = t;
    genres[(int) t.genre].setToggleState (true, juce::dontSendNotification);
}

/** With the balance kept, before and after sound the same. */
void LevelsView::showBeforeButton()
{
    beforeButton.setVisible (! keepsBalance());
    if (keepsBalance())
        hearAfter();
}

void LevelsView::update()
{
    advice = adviseLevels (*session, targets);
    for (auto& a : advice)
        if (const auto found = ownTrims.find (a.file); found != ownTrims.end() && ! a.silent)
            a.trim = found->second;
    repaint();
}

void LevelsView::changed()
{
    if (session == nullptr)
        return;
    update();
    if (onChange)
        onChange();
}

std::vector<std::pair<int, float>> LevelsView::getTrims() const
{
    std::vector<std::pair<int, float>> trims;
    for (auto& a : advice)
        if (! a.silent && left.count (a.file) == 0)
            trims.push_back ({ a.file, a.trim });
    return trims;
}

void LevelsView::lookAndFeelChanged()
{
    useButton.setColour (juce::TextButton::buttonColourId, look::theme().accent);
    useButton.setColour (juce::TextButton::textColourOffId, look::theme().accentInk);
}

void LevelsView::resized()
{
    auto area = getLocalBounds();
    auto top = area.removeFromTop (headerHeight).withHeight (52);
    const bool narrow = getWidth() < 960;
    top.removeFromRight (6);        // for the shadow of the last button
    genreArea = top.removeFromLeft (narrow ? 260 : 300).withSizeKeepingCentre (narrow ? 260 : 300, 42);
    auto inside = genreArea;
    for (auto& b : genres)
        b.setBounds (inside.removeFromLeft (genreArea.getWidth() / 4 + (&b == genres ? 12 : -4)).withTrimmedBottom (-2));
    top.removeFromLeft (narrow ? 8 : 18);
    keepButton.setBounds (top.removeFromLeft (188).withSizeKeepingCentre (188, 36));
    top.removeFromLeft (narrow ? 4 : 12);
    useButton.setBounds (top.removeFromRight (narrow ? 146 : 170).expanded (6, 0));
    top.removeFromRight (narrow ? 4 : 10);
    cancelButton.setBounds (top.removeFromRight (narrow ? 76 : 90).expanded (6, 0));
    beforeButton.setBounds (top.removeFromLeft (juce::jmin (120, top.getWidth())).expanded (6, 0));

    area = area.reduced (12, 8);
    headings = area.removeFromTop (22);
    viewport.setBounds (area);
    rows->setSize (area.getWidth() - 14, juce::jmax (1, rows->all.size() * rowHeight));
}

void LevelsView::paint (Graphics& g)
{
    look::well (g, genreArea, 21.0f, look::theme().groove);
    const Columns c (headings.withTrimmedRight (14));
    g.setFont (look::font (12.0f, true));
    g.setColour (look::theme().soft);
    g.drawText ("Stem", c.name, juce::Justification::centredLeft, false);
    g.drawText ("Instrument", c.instrument, juce::Justification::centredLeft, false);
    g.drawText ("Level", c.level, juce::Justification::centred, false);
    g.drawText ("Target", c.target, juce::Justification::centred, false);
    g.drawText ("Trim", c.trim, juce::Justification::centred, false);
    g.drawText ("After", c.after, juce::Justification::centred, false);
}
