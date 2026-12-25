#include "CutView.h"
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
    using rowparts::rowHeight;

    String minus()                          { return juce::CharPointer_UTF8 ("\xe2\x88\x92"); }
    String inDecibels (float level)         { return (level < 0 ? minus() : String()) + String (juce::roundToInt (std::abs (level))) + " dB"; }
    String clipsText (int count)            { return String (count) + (count == 1 ? " clip" : " clips"); }
}

/** The same for the headings and every row. */
struct CutView::Columns
{
    Rectangle<int> use, name, clip, count, below, solo;

    Columns (Rectangle<int> r, bool withSolo)
    {
        const bool narrow = r.getWidth() < 640;
        use = r.removeFromLeft (28);
        r.removeFromLeft (6);
        name = r.removeFromLeft (narrow ? 132 : 184);
        r.removeFromLeft (12);
        if (withSolo)
        {
            solo = r.removeFromRight (32);
            r.removeFromRight (8);
        }
        below = r.removeFromRight (74);
        r.removeFromRight (6);
        count = r.removeFromRight (58);
        r.removeFromRight (6);
        clip = r;
    }
};

//==============================================================================
struct CutView::Row final : public juce::Component,
                            public juce::SettableTooltipClient
{
    enum class Part { none, use, name, clip, below, solo };

    Row (CutView& v, int f) : view (v), file (f)
    {
        setPaintingIsUnclipped (true);
        setMouseClickGrabsKeyboardFocus (false);
        setTitle (stem().name.cleanName);
    }

    StemFile& stem() const          { return view.session->files[(size_t) file]; }
    Columns columns() const         { return Columns (getLocalBounds(), view.wholeSong); }
    Rectangle<int> clipArea() const
    {
        const auto lane = columns().clip.withSizeKeepingCentre (columns().clip.getWidth(), 30);
        const auto share = view.length > 0 ? stem().audio.seconds() / view.length : 1.0;
        return lane.withWidth (juce::jlimit (juce::jmin (30, lane.getWidth()), lane.getWidth(), juce::roundToInt (share * lane.getWidth())));
    }
    float xOf (double seconds) const    { return (float) clipArea().getX() + (float) (seconds / juce::jmax (0.001, stem().audio.seconds())) * (float) clipArea().getWidth(); }

    Part partAt (juce::Point<int> p) const
    {
        const auto c = columns();
        return c.name.contains (p) ? Part::name : c.clip.contains (p) ? Part::clip
             : ! canCut (stem()) ? Part::none : c.use.contains (p) ? Part::use : c.below.contains (p) ? Part::below
             : c.solo.contains (p) ? Part::solo : Part::none;
    }

    void paint (Graphics& g) override
    {
        const auto c = columns();
        const auto& t = look::theme();
        const auto& s = stem();
        const bool usable = canCut (s), on = usable && s.cut.on;

        if (view.selected == file)
        {
            g.setColour (t.selection);
            g.fillRoundedRectangle (getLocalBounds().reduced (0, 1).toFloat(), (float) getHeight() / 2 - 1.0f);
        }
        rowparts::tickBox (g, c.use, on);
        rowparts::namePill (g, c.name, s);

        const auto clip = clipArea();
        if (clip.getWidth() < c.clip.getWidth() - 2 || ! s.parts.empty())
            look::well (g, c.clip.withSizeKeepingCentre (c.clip.getWidth(), 30), 15.0f, t.groove);
        const bool heard = ! view.wholeSong || ! view.isSoloed || ! view.isAnySoloed() || view.isSoloed (file);
        if (! heard)
            g.beginTransparencyLayer (0.4f);
        look::clip (g, clip, 15.0f, StemList::colourOf (s), s.audio.overview, String::toHexString ((juce::int64) s.audio.audioHash), StemList::partsOf (s));
        if (! heard)
            g.endTransparencyLayer();
        if (view.playhead >= 0 && view.playhead <= s.audio.seconds() && (view.wholeSong || view.selected == file))
            look::playhead (g, clip.toFloat(), 15.0f, view.playhead / juce::jmax (0.001, s.audio.seconds()));

        g.setFont (look::font (13.0f));
        g.setColour (s.parts.empty() ? t.soft : t.text);
        g.drawFittedText (! s.audio.readable ? String ("Can't use") : s.audio.isSilent() ? String ("Silent") : s.parts.empty() ? String ("Whole") : clipsText ((int) s.parts.size()),
                          c.count, juce::Justification::centred, 1, 0.8f);
        if (! usable)
            return;

        if (! on)
            g.beginTransparencyLayer (0.45f);
        look::clay (g, c.below.reduced (0, 5), 12.0f, s.cut.own ? look::sun : look::cream, dragging, 0.6f);
        g.setFont (look::font (15.0f, true));
        g.setColour (look::ink);
        g.drawText (inDecibels (s.cut.below), c.below, juce::Justification::centred, false);
        if (! on)
            g.endTransparencyLayer();
        if (view.wholeSong)
            rowparts::soloKey (g, c.solo, view.isSoloed && view.isSoloed (file));
    }

    //==============================================================================
    void mouseDown (const juce::MouseEvent& e) override
    {
        dragging = false;
        pressed = partAt (e.getPosition());
        if (pressed == Part::use)
        {
            if (stem().cut.on)
                stem().cut.on = false;
            else
                cutSilence (*view.session, { file });
            view.changed ({ file });
        }
        else if (pressed == Part::solo && view.onSolo)
        {
            view.onSolo (file);
            view.repaint();
        }
        else if (pressed == Part::clip && view.onListen && e.mods.isLeftButtonDown())
        {
            view.select (file, true);
            const auto clip = clipArea();
            view.onListen (file, juce::jlimit (0.0, 1.0, (e.x - clip.getX()) / (double) juce::jmax (1, clip.getWidth())) * stem().audio.seconds());
        }
        else if (pressed == Part::name)
            view.select (file, true);
        else if (pressed == Part::below && stem().cut.on)
        {
            view.select (file, true);
            dragging = true;
            lastY = e.position.y;
            from = stem().cut.below;
            way = 0;
            repaint();
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging)
            return;
        way += (lastY - e.position.y) * (e.mods.isShiftDown() ? 0.15f : 1.0f);
        lastY = e.position.y;
        const auto now = juce::jlimit (lowestSilence, highestSilence, std::round (from + way * 0.25f));
        if (juce::exactlyEqual (now, stem().cut.below))
            return;
        stem().cut.below = now;
        stem().cut.own = true;
        view.changed ({ file });
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        dragging = false;
        repaint();
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (partAt (e.getPosition()) != Part::below || ! stem().cut.on)
            return;
        stem().cut.own = false;
        stem().cut.below = suggestSilence (stem().audio);
        view.changed ({ file });
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto part = partAt (e.getPosition());
        const auto& s = stem();
        String text;
        if (part == Part::use)
            text = s.cut.on ? "Untick it to leave this stem whole" : "Tick it to cut the silence out";
        else if (part == Part::name)
            text = s.relativePath;
        else if (part == Part::clip)
            text = "Click to listen from there. What is dim goes.";
        else if (part == Part::below)
            text = ! s.cut.on ? String()
                              : "What is quieter than this counts as silence.\nDrag up to cut more, down to cut less. Double-click for the suggested " + inDecibels (suggestSilence (s.audio)) + ".";
        else if (part == Part::solo)
            text = "Solo. Only for listening.";
        setTooltip (text);
        setMouseCursor (part == Part::below && s.cut.on ? juce::MouseCursor::UpDownResizeCursor
                        : part == Part::use || part == Part::clip || part == Part::solo ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    }

    CutView& view;
    const int file;
    Part pressed = Part::none;
    bool dragging = false;
    float lastY = 0, way = 0, from = 0;
};

struct CutView::Rows final : public juce::Component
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
CutView::CutView()
{
    rows = std::make_unique<Rows>();
    viewport.setViewedComponent (rows.get(), false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (12);
    viewport.setWantsKeyboardFocus (false);
    addAndMakeVisible (viewport);
    setTitle ("Cut the silence");
    setWantsKeyboardFocus (true);
}

CutView::~CutView() = default;

bool CutView::isAnySoloed() const
{
    for (auto* r : rows->all)
        if (isSoloed && isSoloed (r->file))
            return true;
    return false;
}

void CutView::setSession (Session* s)
{
    session = s;
    rows->all.clear();
    length = 0;
    selected = -1;
    if (session != nullptr)
        for (int i = 0; i < (int) session->files.size(); ++i)
            if (const auto& f = session->files[(size_t) i]; f.audio.readable)
            {
                length = juce::jmax (length, f.audio.seconds());
                rows->addAndMakeVisible (rows->all.add (new Row (*this, i)));
            }
    viewport.setViewPosition (0, 0);
    resized();
    repaint();
}

void CutView::setWholeSong (bool shouldBe)
{
    if (std::exchange (wholeSong, shouldBe) != shouldBe)
        repaint();
}

void CutView::setSelected (int file)    { select (file, false); }

void CutView::select (int file, bool tell)
{
    if (file == selected)
        return;
    selected = file;
    for (auto* r : rows->all)
        if (r->file == file)
        {
            const auto view = viewport.getViewArea();
            if (r->getY() < view.getY() || r->getBottom() > view.getBottom())
                viewport.setViewPosition (0, r->getY() < view.getY() ? r->getY() : r->getBottom() - view.getHeight());
        }
    rows->repaint();
    if (tell && onSelect)
        onSelect (file);
}

void CutView::setPlayhead (double seconds)
{
    if (session == nullptr || juce::approximatelyEqual (seconds, playhead))
        return;
    const auto refresh = [this]
    {
        if (playhead >= 0)
            for (auto* r : rows->all)
                if (wholeSong || r->file == selected)
                    r->repaint (juce::roundToInt (r->xOf (playhead)) - 6, 0, 12, r->getHeight());
    };
    refresh();
    playhead = seconds;
    refresh();
}

void CutView::changed (const std::vector<int>& files)
{
    for (auto f : files)
        updateParts (session->files[(size_t) f], session->cutting);
    repaint();
    if (onChange)
        onChange();
}

std::vector<int> CutView::usable() const
{
    std::vector<int> files;
    for (auto* r : rows->all)
        if (canCut (r->stem()))
            files.push_back (r->file);
    return files;
}

bool CutView::areAllOn() const
{
    const auto files = usable();
    return ! files.empty() && std::all_of (files.begin(), files.end(), [this] (int f) { return session->files[(size_t) f].cut.on; });
}

bool CutView::keyPressed (const juce::KeyPress& key)
{
    const bool up = key == juce::KeyPress::upKey, down = key == juce::KeyPress::downKey;
    if ((! up && ! down) || rows->all.isEmpty())
        return false;
    int now = -1;
    for (int i = 0; i < rows->all.size(); ++i)
        if (rows->all[i]->file == selected)
            now = i;
    select (rows->all[now < 0 ? 0 : juce::jlimit (0, rows->all.size() - 1, now + (up ? -1 : 1))]->file, true);
    return true;
}

/** The box above the others is for all of them. */
void CutView::mouseUp (const juce::MouseEvent& e)
{
    if (session == nullptr || ! Columns (headings.withTrimmedRight (14), wholeSong).use.expanded (0, 6).contains (e.getPosition()))
        return;
    const auto files = usable();
    const bool on = ! areAllOn();
    if (on)
        cutSilence (*session, files);
    for (auto f : files)
        session->files[(size_t) f].cut.on = on;
    if (! files.empty())
        changed (files);
}

void CutView::mouseMove (const juce::MouseEvent& e)
{
    const bool over = Columns (headings.withTrimmedRight (14), wholeSong).use.expanded (0, 6).contains (e.getPosition());
    setMouseCursor (over ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void CutView::resized()
{
    auto area = getLocalBounds();
    headings = area.removeFromTop (30);
    area.removeFromTop (4);
    viewport.setBounds (area);
    rows->setSize (area.getWidth() - 14, juce::jmax (1, rows->all.size() * rowHeight));
}

void CutView::paint (Graphics& g)
{
    if (session == nullptr)
        return;
    const Columns c (headings.withTrimmedRight (14), wholeSong);
    rowparts::tickBox (g, c.use, areAllOn());
    g.setFont (look::font (12.0f, true));
    g.setColour (look::theme().soft);
    g.drawText ("Cut", c.name, juce::Justification::centredLeft, false);
    g.drawText ("What stays", c.clip, juce::Justification::centredLeft, false);
    g.drawText ("Clips", c.count, juce::Justification::centred, false);
    g.drawFittedText ("Silence below", c.below.expanded (8, 0), juce::Justification::centred, 1, 0.8f);
}

//==============================================================================
/** A number to drag, with its name above it. */
struct CutPanel::Value final : public juce::Component,
                               public juce::SettableTooltipClient
{
    Value (CutPanel& p, const String& n, double& v, double low, double high, double s) : panel (p), name (n), value (v), usual (v), lowest (low), highest (high), step (s)
    {
        setPaintingIsUnclipped (true);
        setMouseClickGrabsKeyboardFocus (false);
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        setTitle (n);
    }

    void paint (Graphics& g) override
    {
        auto area = getLocalBounds();
        g.setFont (look::font (12.0f, true));
        g.setColour (look::theme().soft);
        g.drawFittedText (name, area.removeFromTop (18), juce::Justification::centred, 1, 0.8f);
        look::clay (g, area, 13.0f, juce::approximatelyEqual (value, usual) ? look::cream : look::sun, dragging, 0.6f);
        g.setFont (look::font (16.0f, true));
        g.setColour (look::ink);
        g.drawText (String (value, step < 0.1 ? 2 : 1) + " s", area, juce::Justification::centred, false);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragging = true;
        lastY = e.position.y;
        from = value;
        way = 0;
        repaint();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        way += (lastY - e.position.y) * (e.mods.isShiftDown() ? 0.15 : 1.0);
        lastY = e.position.y;
        set (from + std::round (way * 0.25) * step);
    }
    void mouseUp (const juce::MouseEvent&) override             { dragging = false; repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override    { set (usual); }

    void set (double to)
    {
        to = std::round (juce::jlimit (lowest, highest, to) / step) * step;
        if (juce::approximatelyEqual (to, value))
            return;
        value = to;
        repaint();
        if (panel.onSettings)
            panel.onSettings();
    }

    CutPanel& panel;
    const String name;
    double& value;
    const double usual, lowest, highest, step;
    double way = 0, from = 0;
    float lastY = 0;
    bool dragging = false;
};

CutPanel::CutPanel()
{
    setPaintingIsUnclipped (true);      // the shadows of what is at its edges
    pause = std::make_unique<Value> (*this, "Shortest pause", settings.pause, shortestPause, longestPause, 0.1);
    before = std::make_unique<Value> (*this, "Room before", settings.before, 0.0, mostBefore, 0.05);
    after = std::make_unique<Value> (*this, "Room after", settings.after, 0.0, mostAfter, 0.05);
    pause->setTooltip ("Pauses that are shorter stay in, so a phrase or a beat stays in one piece.\nDrag up or down. Double-click for the usual 1.5 s.");
    before->setTooltip ("Left before every part, for breaths and pick noise.\nDrag up or down. Double-click for the usual 0.10 s.");
    after->setTooltip ("Left after every part, for the end of a note or its reverb.\nDrag up or down. Double-click for the usual 0.30 s.");
    for (auto* v : { pause.get(), before.get(), after.get() })
        addAndMakeVisible (v);
    gapsButton.setTooltip ("Plays only what is cut away, to check that nothing you need is in there");
    gapsButton.onClick = [this] { if (onHear) onHear(); };
    cancelButton.onClick = [this] { if (onCancel) onCancel(); };
    useButton.onClick = [this] { if (onUse) onUse(); };
    useButton.setTooltip ("The cuts go into the song file as clips. The audio files stay whole, so in your DAW you can drag the end of a clip to get more of it back.");
    for (auto* b : std::initializer_list<juce::Button*> { &gapsButton, &cancelButton, &useButton })
    {
        b->setMouseClickGrabsKeyboardFocus (false);
        b->setPaintingIsUnclipped (true);
        addAndMakeVisible (b);
    }
    words.setFont (look::font (14.0f));
    words.setBorderSize ({});
    words.setJustificationType (juce::Justification::centred);
    words.setMinimumHorizontalScale (0.85f);
    addAndMakeVisible (words);
    lookAndFeelChanged();
}

CutPanel::~CutPanel() = default;

void CutPanel::setSettings (const CutSettings& s)
{
    settings = s;
    repaint();
}

void CutPanel::setText (const String& text)     { words.setText (text, juce::dontSendNotification); }

void CutPanel::lookAndFeelChanged()
{
    useButton.setColour (juce::TextButton::buttonColourId, look::theme().accent);
    useButton.setColour (juce::TextButton::textColourOffId, look::theme().accentInk);
}

void CutPanel::resized()
{
    auto area = getLocalBounds();
    const int gap = area.getHeight() < 190 ? 4 : 8;
    auto values = area.removeFromTop (54);
    const auto width = (values.getWidth() - 2 * 10) / 3;
    pause->setBounds (values.removeFromLeft (width));
    values.removeFromLeft (10);
    before->setBounds (values.removeFromLeft (width));
    after->setBounds (values.removeFromRight (width));
    area.removeFromTop (gap);
    gapsButton.setBounds (area.removeFromTop (32));
    auto buttons = area.removeFromBottom (54);
    cancelButton.setBounds (buttons.removeFromLeft (buttons.proportionOfWidth (0.36f)).withTrimmedRight (5).expanded (6, 0));
    useButton.setBounds (buttons.withTrimmedLeft (5).expanded (6, 0));
    words.setBounds (area);
}
